#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <urlmon.h>
#include <tlhelp32.h>
#include <atomic>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>

struct GTheme {
    const char* name;
    COLORREF bg, bar, card, cardAlt, border, accent, accentDark, bgText, bgMuted;
};

static GTheme g_themes[5] = {
    { "Win11 Clean",  RGB(228,232,240), RGB(24,28,40),  RGB(32,37,54), RGB(44,50,72), RGB(72,82,112), RGB(59,130,246), RGB(37,99,235),  RGB(24,28,40),   RGB(92,100,120) },
    { "Roxo Cyber",   RGB(11,13,22),    RGB(16,19,32),  RGB(23,27,45), RGB(30,35,58), RGB(48,55,86),  RGB(147,51,234), RGB(76,29,149),  RGB(245,247,255), RGB(156,163,175) },
    { "Azul Console", RGB(9,15,26),     RGB(13,22,38),  RGB(20,32,54), RGB(28,44,72), RGB(45,68,105), RGB(37,99,235),  RGB(30,58,138),  RGB(245,247,255), RGB(156,163,175) },
    { "Verde Gamer",  RGB(8,18,13),     RGB(12,26,18),  RGB(18,38,27), RGB(24,52,37), RGB(40,82,58),  RGB(22,163,74),  RGB(20,83,45),   RGB(245,247,255), RGB(156,163,175) },
    { "Vermelho Pro", RGB(20,10,14),    RGB(30,14,20),  RGB(44,20,28), RGB(58,26,38), RGB(88,42,58),  RGB(220,38,38),  RGB(127,29,29),  RGB(245,247,255), RGB(156,163,175) }
};
static int g_themeIdx = 0;

#define COL_BG          (g_themes[g_themeIdx].bg)
#define COL_BAR         (g_themes[g_themeIdx].bar)
#define COL_CARD        (g_themes[g_themeIdx].card)
#define COL_CARD_ALT    (g_themes[g_themeIdx].cardAlt)
#define COL_BORDER      (g_themes[g_themeIdx].border)
#define COL_PURPLE      (g_themes[g_themeIdx].accent)
#define COL_PURPLE_DARK (g_themes[g_themeIdx].accentDark)
#define COL_BG_TEXT     (g_themes[g_themeIdx].bgText)
#define COL_BG_MUTED    (g_themes[g_themeIdx].bgMuted)

static const COLORREF COL_BLUE  = RGB(59, 130, 246);
static const COLORREF COL_GREEN = RGB(34, 197, 94);
static const COLORREF COL_RED   = RGB(239, 68, 68);
static const COLORREF COL_TEXT  = RGB(245, 247, 255);
static const COLORREF COL_MUTED = RGB(156, 163, 175);

enum ActionId {
    ACT_NONE = 0, ACT_TAB, ACT_LAUNCH_APP, ACT_ADD_APP, ACT_OPEN_PROFILE,
    ACT_TOGGLE_FAV, ACT_MODAL_CANCEL, ACT_MODAL_SAVE, ACT_MODAL_REMOVE,
    ACT_MODAL_MODE, ACT_MODAL_PRIO, ACT_MODAL_FPS, ACT_MODAL_MINIMIZE,
    ACT_MODAL_PIN, ACT_MODAL_DESKTOP, ACT_PERF_MODE, ACT_OPTIMIZE_RAM,
    ACT_FILE_CLICK, ACT_FILE_UP, ACT_FILE_DRIVE_C, ACT_FILE_DRIVE_D,
    ACT_FILE_REFRESH, ACT_DEV_PROFILE, ACT_CONT_PROFILE, ACT_HUD_TOGGLE,
    ACT_STORE_DL_INPUT, ACT_STORE_DL_ITEM, ACT_STORE_WEB, ACT_CREATE_GBOX_SHORTCUT,
    ACT_TOGGLE_FULLSCREEN, ACT_EXIT_APP, ACT_TOGGLE_START, ACT_CLOSE_START,
    ACT_OPEN_CALC, ACT_CLOSE_CALC, ACT_CALC_BTN, ACT_OPEN_NOTES,
    ACT_CLOSE_NOTES, ACT_SAVE_NOTES, ACT_SET_THEME, ACT_NEXT_THEME
};

struct HitBox { RECT rc; int action; int param; };

struct AppEntry {
    std::string name, path;
    bool favorite = false;
    int mode = 0, priority = 0, fpsTarget = 60;
    bool minimizeOnLaunch = false, pinnedHome = true;
};

struct StoreItem { std::string name, desc, url, localPath; };
struct FileItem { std::string name; bool isDir; unsigned long long sizeBytes; };

struct SysInfoCache {
    std::string cpuName = "CPU Desconhecida", gpuName = "Adaptador Padrao", runtimeName = "Windows Nativo";
    int cpuCores = 0, screenW = 1280, screenH = 720, refreshHz = 60, batteryPct = -1;
    bool isWine = false, hasD = false, onAC = true;
    DWORD memLoad = 0;
    double totalRamGB = 0.0, usedRamGB = 0.0, freeC_GB = 0.0, freeD_GB = 0.0;
};

static HWND g_hwnd = NULL, g_hSearch = NULL, g_hUrlEdit = NULL, g_hNotesEdit = NULL;
static HBRUSH g_hSearchBrush = NULL;
static HFONT g_fTitle = NULL, g_fBold = NULL, g_fNorm = NULL, g_fSmall = NULL;
static int g_tab = 0;
static const char* TAB_NAMES[9] = {
    "Inicio", "Biblioteca", "Conteineres", "Jogos/HUD",
    "Arquivos", "Desempenho", "GPU/Tela", "Perfil/Bat.", "Diagnostico"
};
static std::vector<HitBox> g_hits;
static std::vector<AppEntry> g_apps;
static std::vector<StoreItem> g_store;
static std::string g_searchQuery, g_exeDir;
static SysInfoCache g_sys;
static HANDLE g_runningProc = NULL;
static std::string g_runningName = "Nenhum jogo em execucao";
static bool g_modalOpen = false, g_startMenuOpen = false, g_calcOpen = false, g_notesOpen = false, g_fullscreen = false;
static int g_modalAppIdx = -1;
static AppEntry g_modalDraft;
static WINDOWPLACEMENT g_wpPrev = { sizeof(g_wpPrev) };
static int g_globalPerfMode = 0, g_containerProfile = 0, g_deviceProfile = 0;
static std::string g_ramStatusMsg = "";
static bool g_hudShowBar = true, g_hudAutoPriority = true, g_hudMinimize = false;
static std::string g_curDir = "C:\\";
static std::vector<FileItem> g_files;

static std::atomic<bool> g_dlActive(false);
static std::atomic<int> g_dlPct(0);
static std::atomic<unsigned long> g_dlBytes(0);
static std::string g_dlUrl, g_dlDest, g_dlName, g_dlStatus = "Cole um link direto (.exe) ou escolha abaixo.";

static std::string g_calcDisp = "0";
static double g_calcAcc = 0.0;
static char g_calcOp = 0;
static bool g_calcNewEntry = true;
static std::string ToLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

static std::string BaseNameNoExt(const std::string& path) {
    size_t p = path.find_last_of("\\/");
    std::string f = (p == std::string::npos) ? path : path.substr(p + 1);
    size_t dot = f.find_last_of('.');
    if (dot != std::string::npos) f = f.substr(0, dot);
    return f;
}

static std::string DirNameOf(const std::string& path) {
    size_t p = path.find_last_of("\\/");
    return (p == std::string::npos) ? "." : path.substr(0, p);
}

static void SaveApps() {
    std::ofstream out(g_exeDir + "\\gbox_apps.txt");
    if (!out.is_open()) return;
    for (const auto& a : g_apps) {
        out << a.name << "|" << a.path << "|" << (a.favorite ? 1 : 0) << "|"
            << a.mode << "|" << a.priority << "|" << a.fpsTarget << "|"
            << (a.minimizeOnLaunch ? 1 : 0) << "|" << (a.pinnedHome ? 1 : 0) << "\n";
    }
}

static void LoadApps() {
    g_apps.clear();
    std::ifstream in(g_exeDir + "\\gbox_apps.txt");
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::stringstream ss(line); std::string seg; std::vector<std::string> parts;
            while (std::getline(ss, seg, '|')) parts.push_back(seg);
            if (parts.size() >= 2) {
                AppEntry e; e.name = parts[0]; e.path = parts[1];
                if (parts.size() > 2) e.favorite = (std::stoi(parts[2]) != 0);
                if (parts.size() > 3) e.mode = std::stoi(parts[3]);
                if (parts.size() > 4) e.priority = std::stoi(parts[4]);
                if (parts.size() > 5) e.fpsTarget = std::stoi(parts[5]);
                if (parts.size() > 6) e.minimizeOnLaunch = (std::stoi(parts[6]) != 0);
                if (parts.size() > 7) e.pinnedHome = (std::stoi(parts[7]) != 0);
                g_apps.push_back(e);
            }
        }
    }
    if (g_apps.empty()) {
        g_apps.push_back({ "Bloco de Notas", "C:\\Windows\\System32\\notepad.exe", true, 0, 0, 60, false, true });
        g_apps.push_back({ "Prompt CMD", "C:\\Windows\\System32\\cmd.exe", false, 0, 0, 60, false, true });
        SaveApps();
    }
}

static void SaveStore() {
    std::ofstream out(g_exeDir + "\\gbox_store.txt");
    if (!out.is_open()) return;
    for (const auto& s : g_store) out << s.name << "|" << s.desc << "|" << s.url << "|" << s.localPath << "\n";
}

static void LoadStore() {
    g_store.clear();
    std::ifstream in(g_exeDir + "\\gbox_store.txt");
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::stringstream ss(line); std::string seg; std::vector<std::string> parts;
            while (std::getline(ss, seg, '|')) parts.push_back(seg);
            if (parts.size() >= 3) {
                StoreItem s = { parts[0], parts[1], parts[2], (parts.size() > 3 ? parts[3] : "") };
                g_store.push_back(s);
            }
        }
    }
}

static std::string LoadNotesText() {
    std::ifstream in(g_exeDir + "\\gbox_notes.txt", std::ios::binary);
    if (!in.is_open()) return "Anotacoes do GBOX OS...\r\n";
    std::ostringstream ss; ss << in.rdbuf();
    return ss.str();
}

static void SaveNotesText() {
    if (!g_hNotesEdit) return;
    int len = GetWindowTextLengthA(g_hNotesEdit);
    std::vector<char> buf(len + 1, 0);
    GetWindowTextA(g_hNotesEdit, buf.data(), len + 1);
    std::ofstream out(g_exeDir + "\\gbox_notes.txt", std::ios::binary);
    if (out.is_open()) out << buf.data();
}

static void CreateDesktopShortcut(const std::string& targetPath, const std::string& shortcutName) {
    char desk[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathA(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) {
        MessageBoxA(g_hwnd, "Nao foi possivel achar a pasta Desktop.", "GBOX", MB_OK | MB_ICONERROR);
        return;
    }
    std::string lnkPath = std::string(desk) + "\\" + shortcutName + ".lnk";
    std::string workDir = DirNameOf(targetPath);
    CoInitialize(NULL);
    bool ok = false;
    IShellLinkA* psl = NULL;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLinkA, (void**)&psl))) {
        psl->SetPath(targetPath.c_str()); psl->SetWorkingDirectory(workDir.c_str());
        psl->SetDescription("Atalho GBOX Windows");
        IPersistFile* ppf = NULL;
        if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, (void**)&ppf))) {
            wchar_t wLnk[MAX_PATH] = {};
            MultiByteToWideChar(CP_ACP, 0, lnkPath.c_str(), -1, wLnk, MAX_PATH);
            if (SUCCEEDED(ppf->Save(wLnk, TRUE))) ok = true;
            ppf->Release();
        }
        psl->Release();
    }
    CoUninitialize();
    MessageBoxA(g_hwnd, ok ? ("Atalho criado:\n" + shortcutName + ".lnk").c_str() : "Falha ao criar atalho.", "GBOX", MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
}
class DlCallback : public IBindStatusCallback {
public:
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv) {
        if (riid == IID_IUnknown || riid == IID_IBindStatusCallback) { *ppv = this; return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() { return 1; }
    STDMETHOD_(ULONG, Release)() { return 1; }
    STDMETHOD(OnStartBinding)(DWORD, IBinding*) { return S_OK; }
    STDMETHOD(GetPriority)(LONG*) { return E_NOTIMPL; }
    STDMETHOD(OnLowResource)(DWORD) { return E_NOTIMPL; }
    STDMETHOD(OnProgress)(ULONG ulProg, ULONG ulMax, ULONG, LPCWSTR) {
        g_dlPct = (ulMax > 0) ? (int)((ulProg * 100ULL) / ulMax) : -1;
        g_dlBytes = ulProg;
        return S_OK;
    }
    STDMETHOD(OnStopBinding)(HRESULT, LPCWSTR) { return S_OK; }
    STDMETHOD(GetBindInfo)(DWORD*, BINDINFO*) { return E_NOTIMPL; }
    STDMETHOD(OnDataAvailable)(DWORD, DWORD, FORMATETC*, STGMEDIUM*) { return E_NOTIMPL; }
    STDMETHOD(OnObjectAvailable)(REFIID, IUnknown*) { return E_NOTIMPL; }
};

static DWORD WINAPI DownloadThreadProc(LPVOID) {
    CoInitialize(NULL);
    DlCallback cb;
    HRESULT hr = URLDownloadToFileA(NULL, g_dlUrl.c_str(), g_dlDest.c_str(), 0, &cb);
    CoUninitialize();
    PostMessageA(g_hwnd, WM_APP + 1, (WPARAM)hr, 0);
    return 0;
}

static void StartDownload(const std::string& url, const std::string& customName) {
    if (g_dlActive) return;
    if (url.find("http://") != 0 && url.find("https://") != 0) {
        g_dlStatus = "Link invalido! Precisa comecar com http:// ou https://";
        return;
    }
    std::string gamesDir = g_sys.hasD ? "D:\\GBOX_Games" : (g_exeDir + "\\GBOX_Games");
    CreateDirectoryA(gamesDir.c_str(), NULL);
    std::string fname = customName;
    if (fname.empty()) {
        size_t sl = url.find_last_of('/');
        fname = (sl == std::string::npos) ? "app_baixado.exe" : url.substr(sl + 1);
        size_t q = fname.find('?'); if (q != std::string::npos) fname = fname.substr(0, q);
        if (fname.empty()) fname = "app_baixado.exe";
    }
    if (ToLowerStr(fname).find(".exe") == std::string::npos) fname += ".exe";
    g_dlUrl = url; g_dlDest = gamesDir + "\\" + fname; g_dlName = BaseNameNoExt(fname);
    g_dlPct = 0; g_dlBytes = 0; g_dlActive = true;
    g_dlStatus = "Iniciando download de " + g_dlName + "...";
    HANDLE hT = CreateThread(NULL, 0, DownloadThreadProc, NULL, 0, NULL);
    if (hT) CloseHandle(hT);
}

static void RefreshDynamicStats() {
    MEMORYSTATUSEX ms = {}; ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        g_sys.memLoad = ms.dwMemoryLoad;
        g_sys.totalRamGB = ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
        g_sys.usedRamGB = (ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
    }
    SYSTEM_POWER_STATUS sps = {};
    if (GetSystemPowerStatus(&sps)) {
        g_sys.onAC = (sps.ACLineStatus == 1);
        g_sys.batteryPct = (sps.BatteryFlag == 128 || sps.BatteryLifePercent == 255) ? -1 : (int)sps.BatteryLifePercent;
    }
    if (g_runningProc != NULL && WaitForSingleObject(g_runningProc, 0) != WAIT_TIMEOUT) {
        CloseHandle(g_runningProc); g_runningProc = NULL;
        g_runningName = "Nenhum jogo em execucao";
    }
}

static void DetectStaticHardware() {
    SYSTEM_INFO si = {}; GetNativeSystemInfo(&si);
    g_sys.cpuCores = (int)si.dwNumberOfProcessors;
    HKEY hKey = NULL;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char buf[256] = {}; DWORD sz = sizeof(buf);
        if (RegQueryValueExA(hKey, "ProcessorNameString", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            std::string s = buf; size_t first = s.find_first_not_of(' ');
            if (first != std::string::npos) g_sys.cpuName = s.substr(first);
        }
        RegCloseKey(hKey);
    }
    DISPLAY_DEVICEA dd = {}; dd.cb = sizeof(dd);
    if (EnumDisplayDevicesA(NULL, 0, &dd, 0) && dd.DeviceString[0] != '\0') g_sys.gpuName = dd.DeviceString;
    g_sys.screenW = GetSystemMetrics(SM_CXSCREEN); g_sys.screenH = GetSystemMetrics(SM_CYSCREEN);
    DEVMODEA dm = {}; dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 0) g_sys.refreshHz = (int)dm.dmDisplayFrequency;
    HMODULE hNt = GetModuleHandleA("ntdll.dll");
    if (hNt) {
        typedef const char* (__cdecl *pWineVer)(void);
        pWineVer fn = (pWineVer)GetProcAddress(hNt, "wine_get_version");
        if (fn) { g_sys.isWine = true; g_sys.runtimeName = std::string("Wine / Winlator (v") + fn() + ")"; }
    }
    ULARGE_INTEGER fb = {};
    if (GetDiskFreeSpaceExA("C:\\", &fb, NULL, NULL)) g_sys.freeC_GB = fb.QuadPart / (1024.0 * 1024.0 * 1024.0);
    if (GetDiskFreeSpaceExA("D:\\", &fb, NULL, NULL)) { g_sys.hasD = true; g_sys.freeD_GB = fb.QuadPart / (1024.0 * 1024.0 * 1024.0); }
    RefreshDynamicStats();
}

static void LoadDirectory(const std::string& dir) {
    g_files.clear();
    std::string pat = dir + ((!dir.empty() && dir.back() != '\\') ? "\\*" : "*");
    WIN32_FIND_DATAA fd = {};
    HANDLE hFind = FindFirstFileA(pat.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    std::vector<FileItem> dirs, files;
    do {
        std::string n = fd.cFileName;
        if (n == "." || n == "..") continue;
        FileItem it = { n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow };
        if (it.isDir) dirs.push_back(it); else files.push_back(it);
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);
    for (auto& d : dirs) g_files.push_back(d);
    for (auto& f : files) g_files.push_back(f);
}
static void LaunchPath(const std::string& path, const std::string& name, int prioIdx, bool minimizeWin) {
    STARTUPINFOA si = {}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    DWORD flags = NORMAL_PRIORITY_CLASS;
    if (prioIdx == 1 || g_hudAutoPriority) flags = ABOVE_NORMAL_PRIORITY_CLASS;
    if (prioIdx == 2) flags = HIGH_PRIORITY_CLASS;
    std::string workDir = DirNameOf(path), cmd = "\"" + path + "\"";
    std::vector<char> cmdBuf(cmd.begin(), cmd.end()); cmdBuf.push_back('\0');
    if (CreateProcessA(NULL, cmdBuf.data(), NULL, NULL, FALSE, flags, NULL, workDir.c_str(), &si, &pi)) {
        if (g_runningProc) CloseHandle(g_runningProc);
        g_runningProc = pi.hProcess; CloseHandle(pi.hThread);
        g_runningName = name;
        if (minimizeWin || g_hudMinimize) ShowWindow(g_hwnd, SW_MINIMIZE);
    } else {
        HINSTANCE r = ShellExecuteA(g_hwnd, "open", path.c_str(), NULL, workDir.c_str(), SW_SHOWNORMAL);
        if ((INT_PTR)r <= 32) MessageBoxA(g_hwnd, ("Nao foi possivel abrir:\n" + path).c_str(), "GBOX - Erro", MB_OK | MB_ICONERROR);
        else g_runningName = name;
    }
}

static void LaunchAppByIndex(int idx) {
    if (idx < 0 || idx >= (int)g_apps.size()) return;
    LaunchPath(g_apps[idx].path, g_apps[idx].name, g_apps[idx].priority, g_apps[idx].minimizeOnLaunch);
}

static void OptimizeRamNow() {
    MEMORYSTATUSEX bMs = {}; bMs.dwLength = sizeof(bMs); GlobalMemoryStatusEx(&bMs);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    int trimmed = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe = {}; pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) {
            do {
                HANDLE hP = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
                if (hP) { if (SetProcessWorkingSetSize(hP, (SIZE_T)-1, (SIZE_T)-1)) trimmed++; CloseHandle(hP); }
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
    }
    MEMORYSTATUSEX aMs = {}; aMs.dwLength = sizeof(aMs); GlobalMemoryStatusEx(&aMs);
    long long freedMB = (long long)(aMs.ullAvailPhys - bMs.ullAvailPhys) / (1024 * 1024);
    if (freedMB < 0) freedMB = 0;
    char msg[160]; sprintf(msg, "Otimizado! %d processos limpos (~%lld MB liberados).", trimmed, freedMB);
    g_ramStatusMsg = msg;
    RefreshDynamicStats();
}

static void AddHit(RECT rc, int action, int param = 0) { g_hits.push_back({ rc, action, param }); }

static void FillRoundRect(HDC hdc, RECT rc, int radius, COLORREF fill, COLORREF border, int borderW = 1) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, borderW, border);
    HGDIOBJ oldBr = SelectObject(hdc, br), oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldBr); SelectObject(hdc, oldPen);
    DeleteObject(br); DeleteObject(pen);
}

static void DrawTxt(HDC hdc, const char* txt, RECT rc, HFONT f, COLORREF col, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SelectObject(hdc, f); SetTextColor(hdc, col); SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, txt, -1, &rc, fmt | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static void DrawWin11Wallpaper(HDC hdc, int x0, int y0, int w, int h) {
    int horY = y0 + (int)(h * 0.65);
    HBRUSH lake = CreateSolidBrush(RGB(204, 210, 224));
    FillRect(hdc, &RECT{ x0, horY, x0 + w, y0 + h }, lake);
    DeleteObject(lake);

    int cx = x0 + w / 2, gy = horY + 12;
    HBRUSH gate = CreateSolidBrush(RGB(42, 46, 56));
    FillRect(hdc, &RECT{ cx - 86, gy - 110, cx + 86, gy - 98 }, gate);
    FillRect(hdc, &RECT{ cx - 72, gy - 84,  cx + 72, gy - 75 }, gate);
    FillRect(hdc, &RECT{ cx - 54, gy - 98,  cx - 42, gy }, gate);
    FillRect(hdc, &RECT{ cx + 42, gy - 98,  cx + 54, gy }, gate);
    FillRect(hdc, &RECT{ cx - 5,  gy - 98,  cx + 5,  gy - 84 }, gate);
    DeleteObject(gate);
}

static void ToggleFullscreen() {
    if (!g_hwnd) return;
    DWORD style = GetWindowLongA(g_hwnd, GWL_STYLE);
    if (!g_fullscreen) {
        MONITORINFO mi = { sizeof(mi) };
        if (GetWindowPlacement(g_hwnd, &g_wpPrev) && GetMonitorInfoA(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(g_hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            g_fullscreen = true;
        }
    } else {
        SetWindowLongA(g_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_hwnd, &g_wpPrev);
        SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_fullscreen = false;
    }
}

static void CalcPress(int code) {
    if (code >= 0 && code <= 9) {
        if (g_calcNewEntry || g_calcDisp == "0") { g_calcDisp = std::to_string(code); g_calcNewEntry = false; }
        else if (g_calcDisp.size() < 14) g_calcDisp += std::to_string(code);
        return;
    }
    if (code == 15) { g_calcDisp = "0"; g_calcAcc = 0.0; g_calcOp = 0; g_calcNewEntry = true; return; }
    double cur = atof(g_calcDisp.c_str());
    if (g_calcOp != 0 && !g_calcNewEntry) {
        if (g_calcOp == '+') g_calcAcc += cur;
        else if (g_calcOp == '-') g_calcAcc -= cur;
        else if (g_calcOp == '*') g_calcAcc *= cur;
        else if (g_calcOp == '/') g_calcAcc = (cur != 0.0) ? (g_calcAcc / cur) : 0.0;
        char buf[64]; sprintf(buf, "%.8g", g_calcAcc);
        g_calcDisp = buf;
    } else g_calcAcc = cur;
    g_calcNewEntry = true;
    if (code == 10) g_calcOp = '+';
    else if (code == 11) g_calcOp = '-';
    else if (code == 12) g_calcOp = '*';
    else if (code == 13) g_calcOp = '/';
    else if (code == 14) g_calcOp = 0;
}
static void UpdateControlsLayout() {
    if (!g_hwnd) return;
    RECT rc; GetClientRect(g_hwnd, &rc);
    int w = rc.right, h = rc.bottom, sideW = 74;
    bool blockBg = (g_modalOpen || g_calcOpen || g_notesOpen || g_startMenuOpen);

    if (g_hSearch) {
        if (!blockBg && (g_tab == 0 || g_tab == 1)) {
            int sx = (g_tab == 0) ? 160 : 28;
            int sw = std::max(180, w - sideW - sx - 160);
            int sy = (g_tab == 0) ? 74 : 114;
            MoveWindow(g_hSearch, sx, sy, sw, 26, TRUE);
            ShowWindow(g_hSearch, SW_SHOW);
        } else ShowWindow(g_hSearch, SW_HIDE);
    }
    if (g_hUrlEdit) {
        if (!blockBg && g_tab == 9) {
            MoveWindow(g_hUrlEdit, 32, 118, std::max(200, w - sideW - 210), 28, TRUE);
            ShowWindow(g_hUrlEdit, SW_SHOW);
        } else ShowWindow(g_hUrlEdit, SW_HIDE);
    }
    if (g_hNotesEdit) {
        if (g_notesOpen && !g_modalOpen) {
            int nw = 440, nh = 320, nx = (w - nw) / 2, ny = (h - nh) / 2;
            MoveWindow(g_hNotesEdit, nx + 16, ny + 50, nw - 32, nh - 108, TRUE);
            ShowWindow(g_hNotesEdit, SW_SHOW);
        } else ShowWindow(g_hNotesEdit, SW_HIDE);
    }
}

static void DrawUI(HDC hdc, int w, int h) {
    g_hits.clear();
    HBRUSH bgBr = CreateSolidBrush(COL_BG);
    RECT full = { 0, 0, w, h }; FillRect(hdc, &full, bgBr); DeleteObject(bgBr);

    const int topH = 54, botH = 44, sideW = 74;
    int contentW = w - sideW, contentH = h - topH - botH;

    if (g_themeIdx == 0 && g_tab == 0) DrawWin11Wallpaper(hdc, 0, topH, contentW, contentH);

    HBRUSH barBr = CreateSolidBrush(COL_BAR);
    FillRect(hdc, &RECT{ 0, 0, w, topH }, barBr);

    RECT logoBox = { 14, 12, 42, 40 };
    FillRoundRect(hdc, logoBox, 8, COL_PURPLE, COL_PURPLE);
    DrawTxt(hdc, "G", logoBox, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTxt(hdc, "GBOX OS", { 48, 12, 126, 40 }, g_fBold, COL_TEXT);

    int tx = 130, rightBtnsW = 196;
    int tabW = std::min(92, std::max(60, (w - tx - rightBtnsW) / 9));
    for (int i = 0; i < 9; i++) {
        RECT tRc = { tx + i * tabW, 11, tx + (i + 1) * tabW - 4, 42 };
        bool active = (g_tab == i);
        FillRoundRect(hdc, tRc, 12, active ? COL_PURPLE_DARK : COL_BAR, active ? COL_PURPLE : COL_BAR);
        DrawTxt(hdc, TAB_NAMES[i], tRc, active ? g_fBold : g_fSmall, active ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(tRc, ACT_TAB, i);
    }

    RECT thBtn = { w - 190, 12, w - 128, 40 };
    FillRoundRect(hdc, thBtn, 8, COL_CARD, COL_BORDER);
    DrawTxt(hdc, "Tema", thBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(thBtn, ACT_NEXT_THEME, 0);

    RECT fsBtn = { w - 122, 12, w - 44, 40 };
    FillRoundRect(hdc, fsBtn, 8, g_fullscreen ? COL_PURPLE : COL_CARD, COL_BORDER);
    DrawTxt(hdc, g_fullscreen ? "Janela" : "Tela Cheia", fsBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(fsBtn, ACT_TOGGLE_FULLSCREEN, 0);

    RECT xBtn = { w - 38, 12, w - 10, 40 };
    FillRoundRect(hdc, xBtn, 8, COL_RED, COL_RED);
    DrawTxt(hdc, "X", xBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(xBtn, ACT_EXIT_APP, 0);

    FillRect(hdc, &RECT{ contentW, topH, w, h - botH }, barBr);
    const char* sideLabels[6] = { "Inicio", "Apps", "Loja", "Cont.", "Arq.", "Desemp." };
    int sideTabs[6] = { 0, 1, 9, 2, 4, 5 };
    for (int i = 0; i < 6; i++) {
        RECT sRc = { contentW + 8, topH + 12 + i * 56, w - 8, topH + 58 + i * 56 };
        bool act = (g_tab == sideTabs[i]);
        FillRoundRect(hdc, sRc, 10, act ? COL_CARD_ALT : COL_CARD, act ? COL_PURPLE : COL_BORDER);
        DrawTxt(hdc, sideLabels[i], sRc, g_fSmall, act ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(sRc, ACT_TAB, sideTabs[i]);
    }

    // Barra Inferior (estilo Win11 com Dock centralizado)
    FillRect(hdc, &RECT{ 0, h - botH, w, h }, barBr); DeleteObject(barBr);

    RECT startBtn = { 14, h - botH + 7, 102, h - 7 };
    FillRoundRect(hdc, startBtn, 8, g_startMenuOpen ? COL_PURPLE : COL_CARD_ALT, COL_PURPLE);
    DrawTxt(hdc, "Iniciar", startBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(startBtn, ACT_TOGGLE_START, 0);

    const char* dNames[5] = { "Ini", "Loja", "Arq", "Calc", "Nota" };
    int dActs[5] = { ACT_TAB, ACT_TAB, ACT_TAB, ACT_OPEN_CALC, ACT_OPEN_NOTES };
    int dPrms[5] = { 0, 9, 4, 0, 0 };
    int dockW = 5 * 52, dockX = (w - dockW) / 2;
    for (int i = 0; i < 5; i++) {
        RECT dRc = { dockX + i * 52, h - botH + 6, dockX + i * 52 + 46, h - 6 };
        bool isCur = (dActs[i] == ACT_TAB && g_tab == dPrms[i]);
        FillRoundRect(hdc, dRc, 8, isCur ? COL_PURPLE_DARK : COL_CARD, isCur ? COL_PURPLE : COL_BORDER);
        DrawTxt(hdc, dNames[i], dRc, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(dRc, dActs[i], dPrms[i]);
    }

    time_t now = time(NULL); tm* tmv = localtime(&now);
    char metrics[128];
    if (g_sys.batteryPct >= 0) sprintf(metrics, "RAM %lu%% | Bat %d%% | %02d:%02d", g_sys.memLoad, g_sys.batteryPct, tmv->tm_hour, tmv->tm_min);
    else sprintf(metrics, "RAM %lu%% | %02d:%02d", g_sys.memLoad, tmv->tm_hour, tmv->tm_min);
    DrawTxt(hdc, metrics, { w - 220, h - botH, w - 14, h }, g_fSmall, COL_TEXT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    int cx = 24, cy = topH + 16, cw = contentW - 48;
    std::string qLow = ToLowerStr(g_searchQuery);

    if (g_tab == 0) {
        char clk[16]; sprintf(clk, "%02d:%02d", tmv->tm_hour, tmv->tm_min);
        DrawTxt(hdc, clk, { cx, cy, cx + 110, cy + 38 }, g_fTitle, COL_BG_TEXT);
        FillRoundRect(hdc, { 150, cy + 2, contentW - 150, cy + 36 }, 14, COL_CARD, COL_BORDER);

        int cardW = 104, cardH = 104, gap = 14, cols = std::max(1, (cw + gap) / (cardW + gap)), idxDraw = 0, startY = cy + 60;
        auto drawFixedCard = [&](const char* ic, const char* nm, COLORREF bg, int act, int prm) {
            int r = idxDraw / cols, c = idxDraw % cols, x = cx + c * (cardW + gap), y = startY + r * (cardH + gap);
            if (y + cardH <= topH + contentH - 20) {
                RECT cRc = { x, y, x + cardW, y + cardH };
                FillRoundRect(hdc, cRc, 14, COL_CARD, COL_BORDER);
                RECT iRc = { x + 28, y + 14, x + 76, y + 60 };
                FillRoundRect(hdc, iRc, 12, bg, COL_PURPLE);
                DrawTxt(hdc, ic, iRc, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                DrawTxt(hdc, nm, { x + 6, y + 68, x + cardW - 6, y + 96 }, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                AddHit(cRc, act, prm); idxDraw++;
            }
        };
        drawFixedCard("LOJA", "GBOX Store", COL_BLUE, ACT_TAB, 9);
        drawFixedCard("CALC", "Calculadora", COL_PURPLE_DARK, ACT_OPEN_CALC, 0);
        drawFixedCard("NOTA", "Notas", COL_CARD_ALT, ACT_OPEN_NOTES, 0);
        drawFixedCard("CFG", "Ajustes", COL_CARD_ALT, ACT_TAB, 3);

        for (int i = 0; i < (int)g_apps.size(); i++) {
            if (!g_apps[i].pinnedHome) continue;
            if (!qLow.empty() && ToLowerStr(g_apps[i].name).find(qLow) == std::string::npos) continue;
            int r = idxDraw / cols, c = idxDraw % cols, x = cx + c * (cardW + gap), y = startY + r * (cardH + gap);
            if (y + cardH > topH + contentH - 20) break;
            RECT cRc = { x, y, x + cardW, y + cardH };
            FillRoundRect(hdc, cRc, 14, COL_CARD, COL_BORDER);
            RECT iconRc = { x + 28, y + 14, x + 76, y + 60 };
            FillRoundRect(hdc, iconRc, 12, COL_PURPLE_DARK, COL_PURPLE);
            char initCh[2] = { (char)toupper((unsigned char)g_apps[i].name[0]), 0 };
            DrawTxt(hdc, initCh, iconRc, g_fTitle, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTxt(hdc, g_apps[i].name.c_str(), { x + 6, y + 68, x + cardW - 6, y + 96 }, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(cRc, ACT_LAUNCH_APP, i); idxDraw++;
        }
        int r = idxDraw / cols, c = idxDraw % cols, ax = cx + c * (cardW + gap), ay = startY + r * (cardH + gap);
        if (ay + cardH <= topH + contentH - 10) {
            RECT addRc = { ax, ay, ax + cardW, ay + cardH };
            FillRoundRect(hdc, addRc, 14, COL_CARD_ALT, COL_PURPLE);
            DrawTxt(hdc, "+", { ax + 28, ay + 16, ax + 76, ay + 60 }, g_fTitle, COL_PURPLE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTxt(hdc, "Adicionar", { ax + 6, ay + 68, ax + cardW - 6, ay + 96 }, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(addRc, ACT_ADD_APP, 0);
        }
        DrawTxt(hdc, g_runningName.c_str(), { 24, h - botH - 36, 360, h - botH - 8 }, g_fSmall, COL_BG_MUTED);
    }
    else if (g_tab == 1) {
        DrawTxt(hdc, "Biblioteca de Jogos e Aplicativos (.exe)", { cx, cy, cx + 420, cy + 30 }, g_fTitle, COL_BG_TEXT);
        RECT addBtn = { contentW - 150, cy, contentW - 24, cy + 34 };
        FillRoundRect(hdc, addBtn, 10, COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, "+ Adicionar EXE", addBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(addBtn, ACT_ADD_APP, 0);
        FillRoundRect(hdc, { cx, cy + 40, contentW - 160, cy + 72 }, 12, COL_CARD, COL_BORDER);

        int cardW = 225, cardH = 104, gap = 14, cols = std::max(1, (cw + gap) / (cardW + gap)), idxDraw = 0, sy = cy + 88;
        for (int i = 0; i < (int)g_apps.size(); i++) {
            if (!qLow.empty() && ToLowerStr(g_apps[i].name).find(qLow) == std::string::npos) continue;
            int r = idxDraw / cols, c = idxDraw % cols, x = cx + c * (cardW + gap), y = sy + r * (cardH + gap);
            if (y + cardH > topH + contentH - 10) break;
            FillRoundRect(hdc, { x, y, x + cardW, y + cardH }, 12, COL_CARD, COL_BORDER);
            RECT icRc = { x + 12, y + 14, x + 54, y + 56 };
            FillRoundRect(hdc, icRc, 10, COL_PURPLE_DARK, COL_PURPLE);
            char ch[2] = { (char)toupper((unsigned char)g_apps[i].name[0]), 0 };
            DrawTxt(hdc, ch, icRc, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTxt(hdc, g_apps[i].name.c_str(), { x + 64, y + 12, x + cardW - 64, y + 36 }, g_fBold, COL_TEXT);
            const char* mNames[3] = { "Equilibrado", "Otimizado", "Maximo" };
            char sub[64]; sprintf(sub, "%d FPS - %s", g_apps[i].fpsTarget, mNames[g_apps[i].mode]);
            DrawTxt(hdc, sub, { x + 64, y + 36, x + cardW - 12, y + 56 }, g_fSmall, COL_BLUE);
            RECT openBtn = { x + 12, y + 66, x + 92, y + 92 }; FillRoundRect(hdc, openBtn, 8, COL_PURPLE, COL_PURPLE);
            DrawTxt(hdc, "Abrir", openBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(openBtn, ACT_LAUNCH_APP, i);
            RECT cfgBtn = { x + 100, y + 66, x + 170, y + 92 }; FillRoundRect(hdc, cfgBtn, 8, COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, "Perfil", cfgBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(cfgBtn, ACT_OPEN_PROFILE, i);
            RECT favBtn = { x + cardW - 42, y + 12, x + cardW - 12, y + 38 };
            FillRoundRect(hdc, favBtn, 8, g_apps[i].favorite ? COL_PURPLE_DARK : COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, g_apps[i].favorite ? "*" : "-", favBtn, g_fBold, g_apps[i].favorite ? COL_GREEN : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(favBtn, ACT_TOGGLE_FAV, i); idxDraw++;
        }
}
else if (g_tab == 2) {
        DrawTxt(hdc, "GBOX Emulation & Windows Containers", { cx, cy, cx + 500, cy + 30 }, g_fTitle, COL_BG_TEXT);
        FillRoundRect(hdc, { cx, cy + 44, contentW - 24, cy + 148 }, 12, COL_CARD, COL_GREEN);
        DrawTxt(hdc, "Compatibilidade Real Detectada", { cx + 16, cy + 54, contentW - 40, cy + 78 }, g_fBold, COL_GREEN);
        char hwLine[256]; sprintf(hwLine, "CPU: %s (%d nucleos) | GPU: %s", g_sys.cpuName.c_str(), g_sys.cpuCores, g_sys.gpuName.c_str());
        DrawTxt(hdc, hwLine, { cx + 16, cy + 82, contentW - 40, cy + 106 }, g_fSmall, COL_TEXT);
        DrawTxt(hdc, ("Runtime Atual: " + g_sys.runtimeName).c_str(), { cx + 16, cy + 110, contentW - 40, cy + 136 }, g_fSmall, COL_BLUE);
        DrawTxt(hdc, "Ambiente de Execucao Padrao:", { cx, cy + 168, cx + 320, cy + 194 }, g_fBold, COL_BG_TEXT);
        const char* cNames[3] = { "Container Padrao (Equilibrado)", "Container Gamer (Alta Prioridade)", "Container Compatibilidade (Seguro)" };
        for (int i = 0; i < 3; i++) {
            RECT rBox = { cx, cy + 204 + i * 54, contentW - 24, cy + 248 + i * 54 };
            bool sel = (g_containerProfile == i);
            FillRoundRect(hdc, rBox, 10, sel ? COL_PURPLE_DARK : COL_CARD, sel ? COL_PURPLE : COL_BORDER);
            DrawTxt(hdc, cNames[i], { rBox.left + 16, rBox.top, rBox.right - 16, rBox.bottom }, g_fNorm, COL_TEXT);
            AddHit(rBox, ACT_CONT_PROFILE, i);
        }
    }
    else if (g_tab == 3) {
        DrawTxt(hdc, "Ajustes, Temas e Controles (GBOX OS)", { cx, cy, cx + 520, cy + 30 }, g_fTitle, COL_BG_TEXT);
        const char* opts[3] = {
            "Mostrar Barra Inferior de Monitoramento",
            "Aplicar Prioridade Acima do Normal ao Abrir Jogos",
            "Minimizar GBOX Automaticamente ao Iniciar um Jogo"
        };
        bool vals[3] = { g_hudShowBar, g_hudAutoPriority, g_hudMinimize };
        for (int i = 0; i < 3; i++) {
            RECT rBox = { cx, cy + 44 + i * 52, contentW - 24, cy + 88 + i * 52 };
            FillRoundRect(hdc, rBox, 10, COL_CARD, COL_BORDER);
            DrawTxt(hdc, opts[i], { rBox.left + 16, rBox.top, rBox.right - 100, rBox.bottom }, g_fSmall, COL_TEXT);
            RECT sw = { rBox.right - 84, rBox.top + 8, rBox.right - 14, rBox.bottom - 8 };
            FillRoundRect(hdc, sw, 10, vals[i] ? COL_PURPLE : COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, vals[i] ? "ON" : "OFF", sw, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(rBox, ACT_HUD_TOGGLE, i);
        }

        DrawTxt(hdc, "Tema Visual do Sistema:", { cx, cy + 206, cx + 300, cy + 230 }, g_fBold, COL_BG_TEXT);
        int tw = (cw - 48) / 5;
        for (int i = 0; i < 5; i++) {
            RECT tRc = { cx + i * (tw + 12), cy + 236, cx + i * (tw + 12) + tw, cy + 278 };
            bool sel = (g_themeIdx == i);
            FillRoundRect(hdc, tRc, 10, sel ? g_themes[i].accentDark : COL_CARD, sel ? g_themes[i].accent : COL_BORDER);
            DrawTxt(hdc, g_themes[i].name, tRc, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(tRc, ACT_SET_THEME, i);
        }

        RECT scBtn = { cx, cy + 296, contentW - 24, cy + 340 };
        FillRoundRect(hdc, scBtn, 10, COL_PURPLE_DARK, COL_PURPLE);
        DrawTxt(hdc, "Criar Atalho do GBOX na Area de Trabalho (Desktop)", scBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(scBtn, ACT_CREATE_GBOX_SHORTCUT, 0);
    }
    else if (g_tab == 4) {
        DrawTxt(hdc, "Gerenciador de Arquivos & Executaveis", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_BG_TEXT);
        RECT upBtn = { cx, cy + 40, cx + 90, cy + 72 }; FillRoundRect(hdc, upBtn, 8, COL_CARD_ALT, COL_BORDER);
        DrawTxt(hdc, ".. Voltar", upBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(upBtn, ACT_FILE_UP, 0);
        RECT cBtn = { cx + 98, cy + 40, cx + 158, cy + 72 }; FillRoundRect(hdc, cBtn, 8, COL_CARD_ALT, COL_BORDER);
        DrawTxt(hdc, "C:\\", cBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(cBtn, ACT_FILE_DRIVE_C, 0);
        RECT dBtn = { cx + 166, cy + 40, cx + 226, cy + 72 }; FillRoundRect(hdc, dBtn, 8, COL_CARD_ALT, COL_BORDER);
        DrawTxt(hdc, "D:\\", dBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(dBtn, ACT_FILE_DRIVE_D, 0);
        RECT refBtn = { contentW - 124, cy + 40, contentW - 24, cy + 72 }; FillRoundRect(hdc, refBtn, 8, COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, "Atualizar", refBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(refBtn, ACT_FILE_REFRESH, 0);
        RECT pathRc = { cx + 238, cy + 40, contentW - 134, cy + 72 }; FillRoundRect(hdc, pathRc, 8, COL_CARD, COL_BORDER);
        DrawTxt(hdc, g_curDir.c_str(), { pathRc.left + 10, pathRc.top, pathRc.right - 10, pathRc.bottom }, g_fSmall, COL_BLUE);

        int fy = cy + 84, maxRows = std::max(1, (topH + contentH - fy - 12) / 34), showCount = std::min((int)g_files.size(), maxRows);
        for (int i = 0; i < showCount; i++) {
            RECT row = { cx, fy + i * 34, contentW - 24, fy + i * 34 + 30 };
            FillRoundRect(hdc, row, 6, COL_CARD, COL_BORDER);
            std::string lbl = (g_files[i].isDir ? "[PASTA] " : "  ") + g_files[i].name;
            DrawTxt(hdc, lbl.c_str(), { row.left + 12, row.top, row.right - 120, row.bottom }, g_fSmall, g_files[i].isDir ? COL_BLUE : COL_TEXT);
            if (!g_files[i].isDir) {
                char szBuf[32]; sprintf(szBuf, "%.1f KB", g_files[i].sizeBytes / 1024.0);
                DrawTxt(hdc, szBuf, { row.right - 110, row.top, row.right - 12, row.bottom }, g_fSmall, COL_MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            AddHit(row, ACT_FILE_CLICK, i);
        }
        if (g_files.empty()) DrawTxt(hdc, "Pasta vazia ou sem permissao.", { cx, fy + 20, cx + 300, fy + 46 }, g_fNorm, COL_BG_MUTED);
    }
    else if (g_tab == 5) {
        DrawTxt(hdc, "Otimizacao Extrema e Memoria", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_BG_TEXT);
        const char* modes[3] = { "Modo Equilibrado", "Otimizacao Profunda", "Desempenho Maximo" };
        int bw = (cw - 24) / 3;
        for (int i = 0; i < 3; i++) {
            RECT bRc = { cx + i * (bw + 12), cy + 46, cx + i * (bw + 12) + bw, cy + 92 };
            bool sel = (g_globalPerfMode == i);
            FillRoundRect(hdc, bRc, 10, sel ? COL_PURPLE : COL_CARD, sel ? COL_PURPLE : COL_BORDER);
            DrawTxt(hdc, modes[i], bRc, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(bRc, ACT_PERF_MODE, i);
        }
        RECT optBtn = { cx, cy + 108, contentW - 24, cy + 154 };
        FillRoundRect(hdc, optBtn, 10, COL_PURPLE_DARK, COL_PURPLE);
        DrawTxt(hdc, "Otimizar Memoria RAM e Cache Agora", optBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(optBtn, ACT_OPTIMIZE_RAM, 0);

        FillRoundRect(hdc, { cx, cy + 172, contentW - 24, cy + 286 }, 12, COL_CARD, COL_BORDER);
        char ramTxt[128]; sprintf(ramTxt, "Uso Real de RAM: %lu%% (%.2f GB / %.2f GB)", g_sys.memLoad, g_sys.usedRamGB, g_sys.totalRamGB);
        DrawTxt(hdc, ramTxt, { cx + 16, cy + 184, contentW - 40, cy + 212 }, g_fBold, COL_TEXT);
        RECT barBg = { cx + 16, cy + 222, contentW - 40, cy + 244 }; FillRoundRect(hdc, barBg, 8, COL_BAR, COL_BORDER);
        int fillW = (int)((barBg.right - barBg.left) * (g_sys.memLoad / 100.0));
        if (fillW > 8) FillRoundRect(hdc, { barBg.left, barBg.top, barBg.left + fillW, barBg.bottom }, 8, COL_PURPLE, COL_PURPLE);
        if (!g_ramStatusMsg.empty()) DrawTxt(hdc, g_ramStatusMsg.c_str(), { cx + 16, cy + 252, contentW - 40, cy + 278 }, g_fSmall, COL_GREEN);
    }
    else if (g_tab == 6) {
        DrawTxt(hdc, "GPU e Configuracoes de Tela (Hardware Real)", { cx, cy, cx + 520, cy + 30 }, g_fTitle, COL_BG_TEXT);
        FillRoundRect(hdc, { cx, cy + 48, contentW - 24, cy + 240 }, 12, COL_CARD, COL_BORDER);
        DrawTxt(hdc, ("Renderizador / GPU: " + g_sys.gpuName).c_str(), { cx + 18, cy + 66, contentW - 40, cy + 94 }, g_fBold, COL_TEXT);
        char scr[128]; sprintf(scr, "Resolucao Atual da Tela: %d x %d (%d Hz)", g_sys.screenW, g_sys.screenH, g_sys.refreshHz);
        DrawTxt(hdc, scr, { cx + 18, cy + 104, contentW - 40, cy + 132 }, g_fNorm, COL_BLUE);
        DrawTxt(hdc, ("Camada Grafica / Sistema: " + g_sys.runtimeName).c_str(), { cx + 18, cy + 142, contentW - 40, cy + 170 }, g_fNorm, COL_GREEN);
        DrawTxt(hdc, "Dica Winlator: Snapdragon/Adreno funciona melhor com Turnip + DXVK.", { cx + 18, cy + 186, contentW - 40, cy + 216 }, g_fSmall, COL_MUTED);
}
else if (g_tab == 7) {
        DrawTxt(hdc, "Perfil de Dispositivo e Energia", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_BG_TEXT);
        const char* pNames[3] = { "PC Gamer (Alto FPS)", "Notebook Equilibrado", "Winlator / Portatil" };
        int pw = (cw - 24) / 3;
        for (int i = 0; i < 3; i++) {
            RECT pRc = { cx + i * (pw + 12), cy + 48, cx + i * (pw + 12) + pw, cy + 94 };
            bool sel = (g_deviceProfile == i);
            FillRoundRect(hdc, pRc, 10, sel ? COL_PURPLE_DARK : COL_CARD, sel ? COL_PURPLE : COL_BORDER);
            DrawTxt(hdc, pNames[i], pRc, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(pRc, ACT_DEV_PROFILE, i);
        }
        FillRoundRect(hdc, { cx, cy + 114, contentW - 24, cy + 280 }, 12, COL_CARD, COL_BORDER);
        char b1[256], b2[128], b3[128];
        sprintf(b1, "Processador: %s (%d nucleos)", g_sys.cpuName.c_str(), g_sys.cpuCores);
        sprintf(b2, "Memoria Total: %.2f GB RAM | Tela: %dx%d", g_sys.totalRamGB, g_sys.screenW, g_sys.screenH);
        if (g_sys.batteryPct >= 0) sprintf(b3, "Energia: Bateria em %d%% (%s)", g_sys.batteryPct, g_sys.onAC ? "Carregando" : "Na Bateria");
        else sprintf(b3, "Energia: Conectado na Tomada (AC / Desktop)");
        DrawTxt(hdc, b1, { cx + 16, cy + 130, contentW - 40, cy + 158 }, g_fNorm, COL_TEXT);
        DrawTxt(hdc, b2, { cx + 16, cy + 168, contentW - 40, cy + 196 }, g_fNorm, COL_TEXT);
        DrawTxt(hdc, b3, { cx + 16, cy + 206, contentW - 40, cy + 234 }, g_fNorm, COL_GREEN);
    }
    else if (g_tab == 8) {
        DrawTxt(hdc, "Diagnostico do Sistema", { cx, cy, cx + 400, cy + 30 }, g_fTitle, COL_BG_TEXT);
        char dDisk[128];
        if (g_sys.hasD) sprintf(dDisk, "Disco C:\\ livre: %.1f GB | Disco D:\\ livre: %.1f GB", g_sys.freeC_GB, g_sys.freeD_GB);
        else sprintf(dDisk, "Disco C:\\ livre: %.1f GB", g_sys.freeC_GB);
        const char* titles[4] = { "Arquitetura & Sistema", "Runtime Windows / Wine", "GPU & Display Ativos", "Armazenamento Disponivel" };
        std::string vals[4] = {
            "x86_64 (64 bits) - " + std::to_string(g_sys.cpuCores) + " nucleos logicos", g_sys.runtimeName,
            g_sys.gpuName + " (" + std::to_string(g_sys.screenW) + "x" + std::to_string(g_sys.screenH) + ")", std::string(dDisk)
        };
        for (int i = 0; i < 4; i++) {
            RECT dRc = { cx, cy + 48 + i * 64, contentW - 24, cy + 104 + i * 64 };
            FillRoundRect(hdc, dRc, 10, COL_CARD, COL_BORDER);
            FillRoundRect(hdc, { dRc.left + 14, dRc.top + 18, dRc.left + 32, dRc.top + 36 }, 9, COL_GREEN, COL_GREEN);
            DrawTxt(hdc, titles[i], { dRc.left + 44, dRc.top + 6, dRc.right - 16, dRc.top + 28 }, g_fBold, COL_TEXT);
            DrawTxt(hdc, vals[i].c_str(), { dRc.left + 44, dRc.top + 28, dRc.right - 16, dRc.top + 50 }, g_fSmall, COL_MUTED);
        }
    }
    else if (g_tab == 9) {
        DrawTxt(hdc, "GBOX Store - Baixar Jogos & Apps (.exe)", { cx, cy, cx + 520, cy + 30 }, g_fTitle, COL_BG_TEXT);
        FillRoundRect(hdc, { cx, cy + 42, contentW - 190, cy + 80 }, 10, COL_CARD, COL_BORDER);
        RECT dlBtn = { contentW - 178, cy + 42, contentW - 24, cy + 80 };
        FillRoundRect(hdc, dlBtn, 10, g_dlActive ? COL_CARD_ALT : COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, g_dlActive ? "Baixando..." : "Baixar EXE", dlBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(dlBtn, ACT_STORE_DL_INPUT, 0);

        std::string st = g_dlStatus;
        if (g_dlActive) {
            char pbuf[96];
            if (g_dlPct >= 0) sprintf(pbuf, "Baixando %s... %d%% (%lu KB)", g_dlName.c_str(), (int)g_dlPct, (unsigned long)(g_dlBytes / 1024));
            else sprintf(pbuf, "Baixando %s... %lu KB", g_dlName.c_str(), (unsigned long)(g_dlBytes / 1024));
            st = pbuf;
        }
        DrawTxt(hdc, st.c_str(), { cx, cy + 88, contentW - 24, cy + 114 }, g_fSmall, g_dlActive ? COL_BLUE : COL_GREEN);

        DrawTxt(hdc, "Lojas e Jogos Oficiais (abre no navegador / PC):", { cx, cy + 124, cx + 380, cy + 148 }, g_fBold, COL_BG_TEXT);
        const char* webNames[4] = { "Roblox (PC)", "Minecraft (PC)", "Itch.io Gratis", "Play Store Web" };
        int bw = (cw - 36) / 4;
        for (int i = 0; i < 4; i++) {
            RECT wRc = { cx + i * (bw + 12), cy + 154, cx + i * (bw + 12) + bw, cy + 196 };
            FillRoundRect(hdc, wRc, 10, COL_CARD_ALT, COL_BLUE);
            DrawTxt(hdc, webNames[i], wRc, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(wRc, ACT_STORE_WEB, i);
        }

        DrawTxt(hdc, "Historico de Downloads da Loja:", { cx, cy + 214, cx + 320, cy + 238 }, g_fBold, COL_BG_TEXT);
        int sy = cy + 246;
        if (g_store.empty()) {
            DrawTxt(hdc, "Nenhum item baixado ainda. Cole um link https://.../jogo.exe acima e toque em Baixar EXE.", { cx, sy, contentW - 24, sy + 28 }, g_fSmall, COL_BG_MUTED);
        } else {
            for (int i = 0; i < (int)g_store.size() && sy + i * 44 + 38 < topH + contentH; i++) {
                RECT sRc = { cx, sy + i * 44, contentW - 24, sy + i * 44 + 38 };
                FillRoundRect(hdc, sRc, 8, COL_CARD, COL_BORDER);
                DrawTxt(hdc, g_store[i].name.c_str(), { sRc.left + 12, sRc.top, sRc.left + 220, sRc.bottom }, g_fBold, COL_TEXT);
                DrawTxt(hdc, g_store[i].url.c_str(), { sRc.left + 226, sRc.top, sRc.right - 110, sRc.bottom }, g_fSmall, COL_MUTED);
                RECT b = { sRc.right - 98, sRc.top + 6, sRc.right - 8, sRc.bottom - 6 };
                FillRoundRect(hdc, b, 6, COL_PURPLE, COL_PURPLE);
                DrawTxt(hdc, "Baixar", b, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                AddHit(b, ACT_STORE_DL_ITEM, i);
            }
        }
    }

    if (g_modalOpen) {
        AddHit({ 0, 0, w, h }, ACT_NONE, 0);
        int mw = 460, mh = 376, mx = (w - mw) / 2, my = (h - mh) / 2;
        FillRoundRect(hdc, { mx, my, mx + mw, my + mh }, 16, COL_BAR, COL_PURPLE, 2);
        DrawTxt(hdc, ("Perfil: " + g_modalDraft.name).c_str(), { mx + 20, my + 14, mx + mw - 20, my + 44 }, g_fTitle, COL_TEXT);
        DrawTxt(hdc, "Meta de FPS:", { mx + 20, my + 54, mx + 160, my + 76 }, g_fSmall, COL_MUTED);
        int fpsList[4] = { 30, 60, 90, 120 };
        for (int i = 0; i < 4; i++) {
            RECT fBtn = { mx + 20 + i * 105, my + 78, mx + 115 + i * 105, my + 108 };
            FillRoundRect(hdc, fBtn, 8, (g_modalDraft.fpsTarget == fpsList[i]) ? COL_PURPLE : COL_CARD, COL_BORDER);
            char fb[16]; sprintf(fb, "%d FPS", fpsList[i]);
            DrawTxt(hdc, fb, fBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(fBtn, ACT_MODAL_FPS, fpsList[i]);
        }
        DrawTxt(hdc, "Modo de Desempenho:", { mx + 20, my + 118, mx + 220, my + 140 }, g_fSmall, COL_MUTED);
        const char* mL[3] = { "Equilibrado", "Otimizado", "Maximo" };
        for (int i = 0; i < 3; i++) {
            RECT mBtn = { mx + 20 + i * 140, my + 142, mx + 150 + i * 140, my + 172 };
            FillRoundRect(hdc, mBtn, 8, (g_modalDraft.mode == i) ? COL_PURPLE : COL_CARD, COL_BORDER);
            DrawTxt(hdc, mL[i], mBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(mBtn, ACT_MODAL_MODE, i);
        }
        DrawTxt(hdc, "Prioridade CPU:", { mx + 20, my + 182, mx + 200, my + 204 }, g_fSmall, COL_MUTED);
        const char* pL[3] = { "Normal", "Acima", "Alta" };
        for (int i = 0; i < 3; i++) {
            RECT pBtn = { mx + 20 + i * 140, my + 206, mx + 150 + i * 140, my + 236 };
            FillRoundRect(hdc, pBtn, 8, (g_modalDraft.priority == i) ? COL_PURPLE : COL_CARD, COL_BORDER);
            DrawTxt(hdc, pL[i], pBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(pBtn, ACT_MODAL_PRIO, i);
        }
        RECT minBtn = { mx + 20, my + 246, mx + mw - 20, my + 272 }; FillRoundRect(hdc, minBtn, 6, COL_CARD, COL_BORDER);
        DrawTxt(hdc, g_modalDraft.minimizeOnLaunch ? "[X] Minimizar GBOX ao iniciar" : "[ ] Minimizar GBOX ao iniciar", { minBtn.left + 10, minBtn.top, minBtn.right - 10, minBtn.bottom }, g_fSmall, COL_TEXT);
        AddHit(minBtn, ACT_MODAL_MINIMIZE, 0);
        RECT pinBtn = { mx + 20, my + 278, mx + 240, my + 306 }; FillRoundRect(hdc, pinBtn, 6, COL_CARD, COL_BORDER);
        DrawTxt(hdc, g_modalDraft.pinnedHome ? "[X] Fixar na Tela Inicial" : "[ ] Fixar na Tela Inicial", { pinBtn.left + 10, pinBtn.top, pinBtn.right - 10, pinBtn.bottom }, g_fSmall, COL_TEXT);
        AddHit(pinBtn, ACT_MODAL_PIN, 0);
        RECT dskBtn = { mx + 248, my + 278, mx + mw - 20, my + 306 }; FillRoundRect(hdc, dskBtn, 6, COL_CARD_ALT, COL_BLUE);
        DrawTxt(hdc, "Atalho Desktop", dskBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(dskBtn, ACT_MODAL_DESKTOP, 0);
        RECT remBtn = { mx + 20, my + mh - 46, mx + 130, my + mh - 14 }; FillRoundRect(hdc, remBtn, 8, COL_RED, COL_RED);
        DrawTxt(hdc, "Remover", remBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(remBtn, ACT_MODAL_REMOVE, 0);
        RECT canBtn = { mx + mw - 230, my + mh - 46, mx + mw - 130, my + mh - 14 }; FillRoundRect(hdc, canBtn, 8, COL_CARD_ALT, COL_BORDER);
        DrawTxt(hdc, "Cancelar", canBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(canBtn, ACT_MODAL_CANCEL, 0);
        RECT savBtn = { mx + mw - 120, my + mh - 46, mx + mw - 20, my + mh - 14 }; FillRoundRect(hdc, savBtn, 8, COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, "Salvar", savBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddHit(savBtn, ACT_MODAL_SAVE, 0);
}
if (g_startMenuOpen) {
        AddHit({ 0, 0, w, h }, ACT_CLOSE_START, 0);
        int sx = 14, sw = 250, sh = 310, sy = h - botH - sh - 6;
        FillRoundRect(hdc, { sx, sy, sx + sw, sy + sh }, 12, COL_BAR, COL_PURPLE, 2);
        DrawTxt(hdc, "GBOX OS - Menu Iniciar", { sx + 14, sy + 10, sx + sw - 14, sy + 36 }, g_fBold, COL_BLUE);

        const char* smLbl[7] = { "GBOX Store", "Calculadora", "Notas Rapidas", "Arquivos", "Otimizar RAM", "Tela Cheia (F11)", "Sair do GBOX" };
        int smAct[7] = { ACT_TAB, ACT_OPEN_CALC, ACT_OPEN_NOTES, ACT_TAB, ACT_OPTIMIZE_RAM, ACT_TOGGLE_FULLSCREEN, ACT_EXIT_APP };
        int smPrm[7] = { 9, 0, 0, 4, 0, 0, 0 };
        for (int i = 0; i < 7; i++) {
            RECT r = { sx + 10, sy + 42 + i * 37, sx + sw - 10, sy + 74 + i * 37 };
            FillRoundRect(hdc, r, 8, (i == 6) ? COL_RED : COL_CARD, COL_BORDER);
            DrawTxt(hdc, smLbl[i], { r.left + 12, r.top, r.right - 12, r.bottom }, g_fSmall, COL_TEXT);
            AddHit(r, smAct[i], smPrm[i]);
        }
    }

    if (g_calcOpen) {
        int cw2 = 250, ch2 = 330, cx2 = (w - cw2) / 2, cy2 = (h - ch2) / 2;
        AddHit({ cx2, cy2, cx2 + cw2, cy2 + ch2 }, ACT_NONE, 0);
        FillRoundRect(hdc, { cx2, cy2, cx2 + cw2, cy2 + ch2 }, 14, COL_BAR, COL_PURPLE, 2);
        DrawTxt(hdc, "Calculadora GBOX", { cx2 + 14, cy2 + 10, cx2 + cw2 - 44, cy2 + 36 }, g_fBold, COL_TEXT);
        RECT cCls = { cx2 + cw2 - 38, cy2 + 10, cx2 + cw2 - 12, cy2 + 36 };
        FillRoundRect(hdc, cCls, 6, COL_RED, COL_RED);
        DrawTxt(hdc, "X", cCls, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(cCls, ACT_CLOSE_CALC, 0);

        RECT dispRc = { cx2 + 14, cy2 + 44, cx2 + cw2 - 14, cy2 + 86 };
        FillRoundRect(hdc, dispRc, 8, COL_CARD, COL_BORDER);
        DrawTxt(hdc, g_calcDisp.c_str(), { dispRc.left + 8, dispRc.top, dispRc.right - 10, dispRc.bottom }, g_fTitle, COL_TEXT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        const char* bTxt[16] = { "7","8","9","/", "4","5","6","*", "1","2","3","-", "C","0","=","+" };
        int bCode[16]     = { 7,8,9,13, 4,5,6,12, 1,2,3,11, 15,0,14,10 };
        for (int i = 0; i < 16; i++) {
            int r = i / 4, c = i % 4;
            RECT b = { cx2 + 14 + c * 57, cy2 + 98 + r * 54, cx2 + 65 + c * 57, cy2 + 146 + r * 54 };
            bool isOp = (bCode[i] >= 10);
            FillRoundRect(hdc, b, 8, isOp ? COL_PURPLE_DARK : COL_CARD, COL_BORDER);
            DrawTxt(hdc, bTxt[i], b, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(b, ACT_CALC_BTN, bCode[i]);
        }
    }

    if (g_notesOpen) {
        int nw = 440, nh = 320, nx = (w - nw) / 2, ny = (h - nh) / 2;
        AddHit({ nx, ny, nx + nw, ny + nh }, ACT_NONE, 0);
        FillRoundRect(hdc, { nx, ny, nx + nw, ny + nh }, 14, COL_BAR, COL_PURPLE, 2);
        DrawTxt(hdc, "Notas Rapidas (gbox_notes.txt)", { nx + 16, ny + 10, nx + nw - 50, ny + 38 }, g_fBold, COL_TEXT);
        RECT nCls = { nx + nw - 40, ny + 10, nx + nw - 14, ny + 36 };
        FillRoundRect(hdc, nCls, 6, COL_RED, COL_RED);
        DrawTxt(hdc, "X", nCls, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(nCls, ACT_CLOSE_NOTES, 0);

        RECT svBtn = { nx + nw - 140, ny + nh - 44, nx + nw - 16, ny + nh - 12 };
        FillRoundRect(hdc, svBtn, 8, COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, "Salvar Notas", svBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(svBtn, ACT_SAVE_NOTES, 0);
    }
}

static void HandleAddExe() {
    char fileBuf[MAX_PATH] = {};
    OPENFILENAMEA ofn = {}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = "Executaveis (*.exe)\0*.exe\0Todos os Arquivos (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf; ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = "Adicionar Jogo ou Aplicativo (.exe)";
    if (GetOpenFileNameA(&ofn)) {
        AppEntry e; e.path = fileBuf; e.name = BaseNameNoExt(e.path);
        g_apps.push_back(e); SaveApps();
    }
}

static void HandleClick(int x, int y) {
    POINT pt = { x, y };
    for (int i = (int)g_hits.size() - 1; i >= 0; i--) {
        if (PtInRect(&g_hits[i].rc, pt)) {
            int act = g_hits[i].action, p = g_hits[i].param;
            if (g_startMenuOpen && act != ACT_TOGGLE_START) g_startMenuOpen = false;
            switch (act) {
                case ACT_NONE: return;
                case ACT_CLOSE_START: g_startMenuOpen = false; UpdateControlsLayout(); break;
                case ACT_TOGGLE_START: g_startMenuOpen = !g_startMenuOpen; UpdateControlsLayout(); break;
                case ACT_TOGGLE_FULLSCREEN: ToggleFullscreen(); break;
                case ACT_EXIT_APP: PostQuitMessage(0); break;
                case ACT_OPEN_CALC: g_calcOpen = true; UpdateControlsLayout(); break;
                case ACT_CLOSE_CALC: g_calcOpen = false; UpdateControlsLayout(); break;
                case ACT_CALC_BTN: CalcPress(p); break;
                case ACT_OPEN_NOTES: g_notesOpen = true; UpdateControlsLayout(); break;
                case ACT_CLOSE_NOTES: SaveNotesText(); g_notesOpen = false; UpdateControlsLayout(); break;
                case ACT_SAVE_NOTES: SaveNotesText(); break;
                case ACT_SET_THEME:
                    g_themeIdx = p % 5;
                    DeleteObject(g_hSearchBrush); g_hSearchBrush = CreateSolidBrush(COL_CARD);
                    break;
                case ACT_NEXT_THEME:
                    g_themeIdx = (g_themeIdx + 1) % 5;
                    DeleteObject(g_hSearchBrush); g_hSearchBrush = CreateSolidBrush(COL_CARD);
                    break;
                case ACT_TAB: g_tab = p; if (g_tab == 4) LoadDirectory(g_curDir); UpdateControlsLayout(); break;
                case ACT_LAUNCH_APP: LaunchAppByIndex(p); break;
                case ACT_ADD_APP: HandleAddExe(); break;
                case ACT_OPEN_PROFILE: if (p >= 0 && p < (int)g_apps.size()) { g_modalAppIdx = p; g_modalDraft = g_apps[p]; g_modalOpen = true; UpdateControlsLayout(); } break;
                case ACT_TOGGLE_FAV: if (p >= 0 && p < (int)g_apps.size()) { g_apps[p].favorite = !g_apps[p].favorite; SaveApps(); } break;
                case ACT_MODAL_CANCEL: g_modalOpen = false; UpdateControlsLayout(); break;
                case ACT_MODAL_SAVE: if (g_modalAppIdx >= 0 && g_modalAppIdx < (int)g_apps.size()) { g_apps[g_modalAppIdx] = g_modalDraft; SaveApps(); } g_modalOpen = false; UpdateControlsLayout(); break;
                case ACT_MODAL_REMOVE: if (g_modalAppIdx >= 0 && g_modalAppIdx < (int)g_apps.size()) { g_apps.erase(g_apps.begin() + g_modalAppIdx); SaveApps(); } g_modalOpen = false; UpdateControlsLayout(); break;
                case ACT_MODAL_MODE: g_modalDraft.mode = p; break;
                case ACT_MODAL_PRIO: g_modalDraft.priority = p; break;
                case ACT_MODAL_FPS: g_modalDraft.fpsTarget = p; break;
                case ACT_MODAL_MINIMIZE: g_modalDraft.minimizeOnLaunch = !g_modalDraft.minimizeOnLaunch; break;
                case ACT_MODAL_PIN: g_modalDraft.pinnedHome = !g_modalDraft.pinnedHome; break;
                case ACT_MODAL_DESKTOP: CreateDesktopShortcut(g_modalDraft.path, g_modalDraft.name); break;
                case ACT_CREATE_GBOX_SHORTCUT: { char me[MAX_PATH] = {}; GetModuleFileNameA(NULL, me, MAX_PATH); CreateDesktopShortcut(me, "GBOX - Windows"); break; }
                case ACT_PERF_MODE: g_globalPerfMode = p; break;
                case ACT_OPTIMIZE_RAM: OptimizeRamNow(); break;
                case ACT_CONT_PROFILE: g_containerProfile = p; break;
                case ACT_DEV_PROFILE: g_deviceProfile = p; break;
                case ACT_HUD_TOGGLE: if (p == 0) g_hudShowBar = !g_hudShowBar; if (p == 1) g_hudAutoPriority = !g_hudAutoPriority; if (p == 2) g_hudMinimize = !g_hudMinimize; break;
                case ACT_STORE_DL_INPUT: { char ubuf[1024] = {}; GetWindowTextA(g_hUrlEdit, ubuf, sizeof(ubuf)); StartDownload(ubuf, ""); break; }
                case ACT_STORE_DL_ITEM: if (p >= 0 && p < (int)g_store.size()) StartDownload(g_store[p].url, g_store[p].name); break;
                case ACT_STORE_WEB: {
                    const char* urls[4] = { "https://www.roblox.com/download", "https://www.minecraft.net/pt-br/download", "https://itch.io/games/free/platform-windows", "https://play.google.com/store/games" };
                    ShellExecuteA(g_hwnd, "open", urls[p], NULL, NULL, SW_SHOWNORMAL);
                    break;
                }
                case ACT_FILE_UP:
                    if (g_curDir.length() > 3) { g_curDir = DirNameOf(g_curDir); if (g_curDir.length() == 2 && g_curDir[1] == ':') g_curDir += "\\"; LoadDirectory(g_curDir); }
                    break;
                case ACT_FILE_DRIVE_C: g_curDir = "C:\\"; LoadDirectory(g_curDir); break;
                case ACT_FILE_DRIVE_D: g_curDir = "D:\\"; LoadDirectory(g_curDir); break;
                case ACT_FILE_REFRESH: LoadDirectory(g_curDir); break;
                case ACT_FILE_CLICK:
                    if (p >= 0 && p < (int)g_files.size()) {
                        std::string full = g_curDir + (g_curDir.back() == '\\' ? "" : "\\") + g_files[p].name;
                        if (g_files[p].isDir) { g_curDir = full; LoadDirectory(g_curDir); } else LaunchPath(full, g_files[p].name, 0, false);
                    }
                    break;
            }
            InvalidateRect(g_hwnd, NULL, FALSE);
            return;
        }
    }
}
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE:
            g_hwnd = hwnd;
            g_fTitle = CreateFontA(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fBold  = CreateFontA(16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fNorm  = CreateFontA(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_fSmall = CreateFontA(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            g_hSearchBrush = CreateSolidBrush(COL_CARD);
            g_hSearch = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 160, 74, 300, 26, hwnd, (HMENU)101, NULL, NULL);
            g_hUrlEdit = CreateWindowA("EDIT", "https://", WS_CHILD | ES_AUTOHSCROLL, 32, 118, 400, 28, hwnd, (HMENU)102, NULL, NULL);
            g_hNotesEdit = CreateWindowA("EDIT", LoadNotesText().c_str(), WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL, 100, 100, 400, 200, hwnd, (HMENU)103, NULL, NULL);
            SendMessageA(g_hSearch, WM_SETFONT, (WPARAM)g_fNorm, TRUE);
            SendMessageA(g_hUrlEdit, WM_SETFONT, (WPARAM)g_fSmall, TRUE);
            SendMessageA(g_hNotesEdit, WM_SETFONT, (WPARAM)g_fNorm, TRUE);
            SetTimer(hwnd, 1, 500, NULL);
            UpdateControlsLayout();
            return 0;
        case WM_APP + 1: {
            g_dlActive = false;
            HRESULT hr = (HRESULT)wParam;
            if (SUCCEEDED(hr)) {
                g_dlStatus = "Concluido! " + g_dlName + " adicionado no Inicio e Biblioteca.";
                bool exists = false;
                for (auto& a : g_apps) if (a.path == g_dlDest) { exists = true; a.pinnedHome = true; }
                if (!exists) g_apps.push_back({ g_dlName, g_dlDest, true, 0, 0, 60, false, true });
                SaveApps();
                bool stEx = false;
                for (auto& s : g_store) if (s.url == g_dlUrl) { stEx = true; s.localPath = g_dlDest; }
                if (!stEx) g_store.push_back({ g_dlName, "Download", g_dlUrl, g_dlDest });
                SaveStore();
            } else {
                char eb[128]; sprintf(eb, "Erro ao baixar (0x%08lX). Confira o link ou a internet.", (unsigned long)hr);
                g_dlStatus = eb;
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wParam, COL_TEXT); SetBkColor((HDC)wParam, COL_CARD);
            return (LRESULT)g_hSearchBrush;
        case WM_COMMAND:
            if (LOWORD(wParam) == 101 && HIWORD(wParam) == EN_CHANGE) {
                char buf[256] = {}; GetWindowTextA(g_hSearch, buf, sizeof(buf));
                g_searchQuery = buf; InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_F11) ToggleFullscreen();
            return 0;
        case WM_SIZE: UpdateControlsLayout(); InvalidateRect(hwnd, NULL, FALSE); return 0;
        case WM_TIMER: RefreshDynamicStats(); InvalidateRect(hwnd, NULL, FALSE); return 0;
        case WM_LBUTTONDOWN: HandleClick((int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam)); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            if (rc.right > 0 && rc.bottom > 0) {
                HDC memDC = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
                HGDIOBJ oldBmp = SelectObject(memDC, bmp);
                DrawUI(memDC, rc.right, rc.bottom);
                BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);
                SelectObject(memDC, oldBmp); DeleteObject(bmp); DeleteDC(memDC);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1); SaveNotesText();
            DeleteObject(g_fTitle); DeleteObject(g_fBold); DeleteObject(g_fNorm); DeleteObject(g_fSmall);
            DeleteObject(g_hSearchBrush); PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    char exePath[MAX_PATH] = {}; GetModuleFileNameA(NULL, exePath, MAX_PATH);
    g_exeDir = DirNameOf(exePath);
    DetectStaticHardware();
    if (g_sys.hasD) g_curDir = "D:\\";
    LoadApps(); LoadStore(); LoadDirectory(g_curDir);

    WNDCLASSA wc = {}; wc.lpfnWndProc = WindowProc; wc.hInstance = hInstance;
    wc.lpszClassName = "GBOXWinClass"; wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, "GBOXWinClass", "GBOX OS - Windows", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1120, 640, NULL, NULL, hInstance, NULL);
    if (!hwnd) return 0;
    ShowWindow(hwnd, nCmdShow);

    MSG msg = {};
    while (GetMessageA(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    return 0;
}
