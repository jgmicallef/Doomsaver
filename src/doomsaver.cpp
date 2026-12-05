// DoomSaver - Windows screensaver wrapper for a Doom source port.
//
// Launches the port (DSDA-Doom, Crispy, Chocolate...) fullscreen, plays demos
// one after another, and kills the port the moment the user touches input.
// Loads on the Primary monitor and blacks out other monitors.
//
//   /s  run the screensaver
//   /c  configure (opens the INI in Notepad)
//   /p  preview (does nothing for now)
//
// Config: %APPDATA%\DoomSaver\doomsaver.ini  (created with defaults on first run)
// Log:    %APPDATA%\DoomSaver\doomsaver.log

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ---------------------------------------------------------------- globals

static bool         g_quit      = false;
static ULONGLONG    g_startTick = 0;
static DWORD        g_baseline  = 0;
static std::wstring g_cfgDir, g_iniPath, g_logPath;

static const wchar_t* kClass   = L"DoomSaverBlack";
static const DWORD    kGraceMs = 1500;   // ignore input right after launch

// ---------------------------------------------------------------- logging

static void Log(const std::wstring& msg)
{
    HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;

    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t ts[40];
    swprintf(ts, 40, L"%04d-%02d-%02d %02d:%02d:%02d  ",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    std::wstring line = std::wstring(ts) + msg + L"\r\n";
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n > 1) {
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, &s[0], n, nullptr, nullptr);
        DWORD w;
        WriteFile(h, s.data(), (DWORD)(n - 1), &w, nullptr);
    }
    CloseHandle(h);
}

// ---------------------------------------------------------------- config

struct Config {
    std::wstring port;
    std::wstring iwad;
    std::wstring demoDir;
    std::wstring extraArgs;
    bool builtinDemos    = true;
    bool shuffle         = true;
    bool blackoutPrimary = true;   // black window behind the port, hides the desktop between demos
    int  maxSeconds      = 600;    // safety cap per demo (0 = no cap)
};

static std::wstring GetStr(const wchar_t* key, const wchar_t* def)
{
    wchar_t buf[2048];
    GetPrivateProfileStringW(L"DoomSaver", key, def, buf, 2048, g_iniPath.c_str());
    return buf;
}

static int GetInt(const wchar_t* key, int def)
{
    return (int)GetPrivateProfileIntW(L"DoomSaver", key, def, g_iniPath.c_str());
}

static void EnsureIni()
{
    std::error_code ec;
    fs::create_directories(g_cfgDir, ec);
    if (fs::exists(g_iniPath, ec)) return;

    auto put = [](const wchar_t* k, const wchar_t* v) {
        WritePrivateProfileStringW(L"DoomSaver", k, v, g_iniPath.c_str());
    };
    put(L"Port",            L"C:\\Doom\\dsda-doom.exe");
    put(L"Iwad",            L"C:\\Doom\\DOOM.WAD");
    put(L"DemoDir",         L"C:\\Doom\\demos");
    put(L"ExtraArgs",       L"-fullscreen -nosound -nomusic -nomouse");
    put(L"BuiltInDemos",    L"1");
    put(L"Shuffle",         L"1");
    put(L"BlackoutPrimary", L"1");
    put(L"MaxSeconds",      L"600");
}

static Config LoadConfig()
{
    Config c;
    c.port            = GetStr(L"Port",      L"C:\\Doom\\dsda-doom.exe");
    c.iwad            = GetStr(L"Iwad",      L"C:\\Doom\\DOOM.WAD");
    c.demoDir         = GetStr(L"DemoDir",   L"C:\\Doom\\demos");
    c.extraArgs       = GetStr(L"ExtraArgs", L"-fullscreen -nosound -nomusic -nomouse");
    c.builtinDemos    = GetInt(L"BuiltInDemos", 1) != 0;
    c.shuffle         = GetInt(L"Shuffle", 1) != 0;
    c.blackoutPrimary = GetInt(L"BlackoutPrimary", 1) != 0;
    c.maxSeconds      = GetInt(L"MaxSeconds", 600);
    return c;
}

// ---------------------------------------------------------------- black windows

static LRESULT CALLBACK BlackProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_SETCURSOR:
        SetCursor(nullptr);
        return TRUE;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        g_quit = true;
        return 0;
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_SCREENSAVE || (w & 0xFFF0) == SC_MONITORPOWER) return 0;
        break;
    }
    return DefWindowProcW(h, m, w, l);
}

struct MonCtx {
    HINSTANCE          inst;
    bool               blackoutPrimary;
    std::vector<HWND>* wins;
};

static BOOL CALLBACK EnumProc(HMONITOR hm, HDC, LPRECT, LPARAM lp)
{
    MonCtx* ctx = (MonCtx*)lp;
    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, &mi)) return TRUE;

    bool primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    if (primary && !ctx->blackoutPrimary) return TRUE;

    // Secondary monitors are topmost. The primary black window is NOT topmost so
    // the port's fullscreen window (created later) sits above it.
    DWORD ex = WS_EX_TOOLWINDOW | (primary ? 0 : WS_EX_TOPMOST);
    RECT r = mi.rcMonitor;
    HWND w = CreateWindowExW(ex, kClass, L"DoomSaver", WS_POPUP,
                             r.left, r.top, r.right - r.left, r.bottom - r.top,
                             nullptr, nullptr, ctx->inst, nullptr);
    if (w) {
        ShowWindow(w, SW_SHOW);
        UpdateWindow(w);
        ctx->wins->push_back(w);
    }
    return TRUE;
}

// ---------------------------------------------------------------- input

static bool InputDetected()
{
    LASTINPUTINFO li{}; li.cbSize = sizeof(li);
    if (!GetLastInputInfo(&li)) return false;

    // During the grace period keep re-baselining, so the click that launched
    // the saver (e.g. "Preview") doesn't immediately kill it.
    if (GetTickCount64() - g_startTick < kGraceMs) {
        g_baseline = li.dwTime;
        return false;
    }
    return li.dwTime != g_baseline;
}

static void Pump()
{
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) g_quit = true;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

// ---------------------------------------------------------------- demo playback

static std::vector<std::wstring> BuildDemoList(const Config& c)
{
    std::vector<std::wstring> list;

    if (c.builtinDemos) {
        // Lump names. demo4 only exists in The Ultimate Doom; if missing the port
        // exits straight away and the loop just moves on.
        for (const wchar_t* d : { L"demo1", L"demo2", L"demo3", L"demo4" })
            list.push_back(d);
    }

    std::error_code ec;
    if (!c.demoDir.empty() && fs::is_directory(c.demoDir, ec)) {
        for (auto& e : fs::directory_iterator(c.demoDir, ec)) {
            if (!e.is_regular_file(ec)) continue;
            std::wstring ext = e.path().extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            if (ext == L".lmp") list.push_back(e.path().wstring());
        }
    }
    return list;
}

// Runs one demo. Returns the number of ms the port was alive.
static ULONGLONG RunDemo(const Config& c, const std::wstring& demo, HANDLE job)
{
    std::wstring cmd = L"\"" + c.port + L"\" -iwad \"" + c.iwad + L"\" " +
                       c.extraArgs + L" -playdemo \"" + demo + L"\"";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    std::wstring dir = fs::path(c.port).parent_path().wstring();

    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr,
                        dir.empty() ? nullptr : dir.c_str(), &si, &pi)) {
        Log(L"CreateProcess failed (" + std::to_wstring(GetLastError()) + L"): " + cmd);
        return 0;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    Log(L"started: " + cmd);

    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        DWORD r = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 100, QS_ALLINPUT);
        Pump();

        if (r == WAIT_OBJECT_0) break;                       // demo finished, port exited

        ULONGLONG elapsed = GetTickCount64() - t0;
        if (g_quit || InputDetected() ||
            (c.maxSeconds > 0 && elapsed > (ULONGLONG)c.maxSeconds * 1000)) {
            if (!g_quit && c.maxSeconds > 0 && elapsed > (ULONGLONG)c.maxSeconds * 1000)
                Log(L"max seconds reached, killing port");
            else
                g_quit = true;
            TerminateProcess(pi.hProcess, 0);
            WaitForSingleObject(pi.hProcess, 2000);
            break;
        }
    }

    ULONGLONG alive = GetTickCount64() - t0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return alive;
}

static int RunSaver(HINSTANCE inst)
{
    Config cfg = LoadConfig();

    std::error_code ec;
    if (!fs::exists(cfg.port, ec)) { Log(L"Port not found: " + cfg.port); return 1; }
    if (!fs::exists(cfg.iwad, ec)) { Log(L"IWAD not found: " + cfg.iwad); return 1; }

    g_startTick = GetTickCount64();
    LASTINPUTINFO li{}; li.cbSize = sizeof(li);
    if (GetLastInputInfo(&li)) g_baseline = li.dwTime;

    // Black windows
    WNDCLASSW wc{};
    wc.lpfnWndProc   = BlackProc;
    wc.hInstance     = inst;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);

    std::vector<HWND> wins;
    MonCtx ctx{ inst, cfg.blackoutPrimary, &wins };
    EnumDisplayMonitors(nullptr, nullptr, EnumProc, (LPARAM)&ctx);

    // Job object: if we die for any reason, the port dies with us.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info));
    }

    std::mt19937 rng((unsigned)(GetTickCount64() ^ GetCurrentProcessId()));
    int consecutiveFails = 0;

    while (!g_quit) {
        auto demos = BuildDemoList(cfg);
        if (demos.empty()) { Log(L"No demos to play"); break; }
        if (cfg.shuffle) std::shuffle(demos.begin(), demos.end(), rng);

        for (auto& d : demos) {
            if (g_quit) break;
            ULONGLONG alive = RunDemo(cfg, d, job);
            if (g_quit) break;

            // A port that dies within 3s means a bad demo / bad args / missing lump.
            consecutiveFails = (alive < 3000) ? consecutiveFails + 1 : 0;
            if (consecutiveFails >= 6) {
                Log(L"Too many consecutive quick exits, giving up. Check the port and ExtraArgs.");
                g_quit = true;
                break;
            }
        }
    }

    if (job) CloseHandle(job);   // kills any straggler
    for (HWND w : wins) DestroyWindow(w);
    return 0;
}

// Main entry point of our executable

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmdLine, int)
{
    SetProcessDPIAware();

    wchar_t appdata[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    g_cfgDir   = std::wstring(appdata) + L"\\DoomSaver";
    g_iniPath  = g_cfgDir + L"\\doomsaver.ini";
    g_logPath  = g_cfgDir + L"\\doomsaver.log";
    EnsureIni();

    // No args = configure, per screensaver convention.
    wchar_t mode = L'c';
    std::wstring a = cmdLine ? cmdLine : L"";
    size_t p = a.find_first_not_of(L" \t");
    if (p != std::wstring::npos && (a[p] == L'/' || a[p] == L'-') && p + 1 < a.size())
        mode = (wchar_t)towlower(a[p + 1]);

    switch (mode) {
    case L's': {
        HANDLE mtx = CreateMutexW(nullptr, FALSE, L"Local\\DoomSaverSingleton");
        if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
        int rc = RunSaver(inst);
        if (mtx) CloseHandle(mtx);
        return rc;
    }
    case L'p':
        return 0;   // TODO: preview in the tiny settings-dialog window
    default:
        ShellExecuteW(nullptr, L"open", L"notepad.exe", g_iniPath.c_str(), nullptr, SW_SHOWNORMAL);
        return 0;
    }
}
