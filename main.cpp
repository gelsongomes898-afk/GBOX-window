#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <ctime>

static const COLORREF COL_BG          = RGB(11, 13, 22);
static const COLORREF COL_BAR         = RGB(16, 19, 32);
static const COLORREF COL_CARD        = RGB(23, 27, 45);
static const COLORREF COL_CARD_ALT    = RGB(30, 35, 58);
static const COLORREF COL_BORDER      = RGB(48, 55, 86);
static const COLORREF COL_PURPLE      = RGB(147, 51, 234);
static const COLORREF COL_PURPLE_DARK = RGB(76, 29, 149);
static const COLORREF COL_BLUE        = RGB(59, 130, 246);
static const COLORREF COL_GREEN       = RGB(34, 197, 94);
static const COLORREF COL_RED         = RGB(239, 68, 68);
static const COLORREF COL_TEXT        = RGB(245, 247, 255);
static const COLORREF COL_MUTED       = RGB(156, 163, 175);

enum ActionId {
    ACT_NONE = 0, ACT_TAB, ACT_LAUNCH_APP, ACT_ADD_APP, ACT_OPEN_PROFILE,
    ACT_TOGGLE_FAV, ACT_MODAL_CANCEL, ACT_MODAL_SAVE, ACT_MODAL_REMOVE,
    ACT_MODAL_MODE, ACT_MODAL_PRIO, ACT_MODAL_FPS, ACT_MODAL_MINIMIZE,
    ACT_PERF_MODE, ACT_OPTIMIZE_RAM, ACT_FILE_CLICK, ACT_FILE_UP,
    ACT_FILE_DRIVE_C, ACT_FILE_DRIVE_D, ACT_FILE_REFRESH, ACT_DEV_PROFILE,
    ACT_LAUNCH_LAST, ACT_CONT_PROFILE, ACT_HUD_TOGGLE
};

struct HitBox { RECT rc; int action; int param; };

struct AppEntry {
    std::string name;
    std::string path;
    bool favorite = false;
    int mode = 0;
    int priority = 0;
    int fpsTarget = 60;
    bool minimizeOnLaunch = false;
};

struct FileItem { std::string name; bool isDir; unsigned long long sizeBytes; };

struct SysInfoCache {
    std::string cpuName = "CPU Desconhecida";
    int cpuCores = 0;
    std::string gpuName = "Adaptador de Video Padrao";
    std::string runtimeName = "Windows Nativo";
    bool isWine = false;
    int screenW = 1280, screenH = 720, refreshHz = 60;
    DWORD memLoad = 0;
    double totalRamGB = 0.0, usedRamGB = 0.0, freeC_GB = 0.0, freeD_GB = 0.0;
    bool hasD = false, onAC = true;
    int batteryPct = -1;
};

static HWND g_hwnd = NULL, g_hSearch = NULL;
static HBRUSH g_hSearchBrush = NULL;
static HFONT g_fTitle = NULL, g_fBold = NULL, g_fNorm = NULL, g_fSmall = NULL;
static int g_tab = 0;
static const char* TAB_NAMES[9] = {
    "Inicio", "Biblioteca", "Conteineres", "Jogos/HUD",
    "Arquivos", "Desempenho", "GPU/Tela", "Perfil/Bat.", "Diagnostico"
};
static std::vector<HitBox> g_hits;
static std::vector<AppEntry> g_apps;
static std::string g_searchQuery, g_exeDir;
static SysInfoCache g_sys;
static HANDLE g_runningProc = NULL;
static std::string g_runningName = "Nenhum jogo em execucao";
static int g_lastAppIdx = -1;
static bool g_modalOpen = false;
static int g_modalAppIdx = -1;
static AppEntry g_modalDraft;
static int g_globalPerfMode = 0, g_containerProfile = 0, g_deviceProfile = 0;
static std::string g_ramStatusMsg = "";
static bool g_hudShowBar = true, g_hudAutoPriority = true, g_hudMinimize = false;
static std::string g_curDir = "C:\\";
static std::vector<FileItem> g_files;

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
            << (a.minimizeOnLaunch ? 1 : 0) << "\n";
    }
}
static void LoadApps() {
    g_apps.clear();
    std::ifstream in(g_exeDir + "\\gbox_apps.txt");
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::stringstream ss(line);
            std::string seg;
            std::vector<std::string> parts;
            while (std::getline(ss, seg, '|')) parts.push_back(seg);
            if (parts.size() >= 2) {
                AppEntry e;
                e.name = parts[0]; e.path = parts[1];
                if (parts.size() > 2) e.favorite = (std::stoi(parts[2]) != 0);
                if (parts.size() > 3) e.mode = std::stoi(parts[3]);
                if (parts.size() > 4) e.priority = std::stoi(parts[4]);
                if (parts.size() > 5) e.fpsTarget = std::stoi(parts[5]);
                if (parts.size() > 6) e.minimizeOnLaunch = (std::stoi(parts[6]) != 0);
                g_apps.push_back(e);
            }
        }
    }
    if (g_apps.empty()) {
        g_apps.push_back({ "Bloco de Notas", "C:\\Windows\\System32\\notepad.exe", true, 0, 0, 60, false });
        g_apps.push_back({ "Prompt CMD", "C:\\Windows\\System32\\cmd.exe", false, 0, 0, 60, false });
        g_apps.push_back({ "Explorador", "C:\\Windows\\explorer.exe", false, 0, 0, 60, false });
        SaveApps();
    }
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
        CloseHandle(g_runningProc);
        g_runningProc = NULL;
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
            std::string s = buf;
            size_t first = s.find_first_not_of(' ');
            if (first != std::string::npos) g_sys.cpuName = s.substr(first);
        }
        RegCloseKey(hKey);
    }
    DISPLAY_DEVICEA dd = {}; dd.cb = sizeof(dd);
    if (EnumDisplayDevicesA(NULL, 0, &dd, 0) && dd.DeviceString[0] != '\0') g_sys.gpuName = dd.DeviceString;
    g_sys.screenW = GetSystemMetrics(SM_CXSCREEN);
    g_sys.screenH = GetSystemMetrics(SM_CYSCREEN);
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
    g_lastAppIdx = idx;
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
    DrawTextA(hdc, txt, -1, &rc, fmt | DT_END_ELLIPSIS);
}
static void UpdateControlsLayout() {
    if (!g_hSearch || !g_hwnd) return;
    RECT rc; GetClientRect(g_hwnd, &rc);
    int w = rc.right, sideW = 74;
    if (!g_modalOpen && (g_tab == 0 || g_tab == 1)) {
        int sx = (g_tab == 0) ? 160 : 28;
        int sw = std::max(180, w - sideW - sx - 160);
        int sy = (g_tab == 0) ? 74 : 114;
        MoveWindow(g_hSearch, sx, sy, sw, 26, TRUE);
        ShowWindow(g_hSearch, SW_SHOW);
    } else {
        ShowWindow(g_hSearch, SW_HIDE);
    }
}

static void DrawUI(HDC hdc, int w, int h) {
    g_hits.clear();
    HBRUSH bgBr = CreateSolidBrush(COL_BG);
    RECT full = { 0, 0, w, h }; FillRect(hdc, &full, bgBr); DeleteObject(bgBr);

    const int topH = 54, botH = 42, sideW = 74;
    int contentW = w - sideW, contentH = h - topH - botH;

    HBRUSH barBr = CreateSolidBrush(COL_BAR);
    RECT topRc = { 0, 0, w, topH }; FillRect(hdc, &topRc, barBr);

    RECT logoBox = { 14, 12, 42, 40 };
    FillRoundRect(hdc, logoBox, 8, COL_PURPLE, COL_PURPLE);
    DrawTxt(hdc, "G", logoBox, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTxt(hdc, "GBOX", { 48, 12, 118, 40 }, g_fTitle, COL_TEXT);

    int tx = 122, tabW = std::min(104, std::max(72, (w - tx - 14) / 9));
    for (int i = 0; i < 9; i++) {
        RECT tRc = { tx + i * tabW, 11, tx + (i + 1) * tabW - 4, 42 };
        bool active = (g_tab == i);
        FillRoundRect(hdc, tRc, 12, active ? COL_PURPLE_DARK : COL_BAR, active ? COL_PURPLE : COL_BAR);
        DrawTxt(hdc, TAB_NAMES[i], tRc, active ? g_fBold : g_fSmall, active ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(tRc, ACT_TAB, i);
    }

    RECT sideRc = { contentW, topH, w, h - botH }; FillRect(hdc, &sideRc, barBr);
    const char* sideLabels[5] = { "Inicio", "Apps", "Cont.", "Arq.", "Desemp." };
    int sideTabs[5] = { 0, 1, 2, 4, 5 };
    for (int i = 0; i < 5; i++) {
        RECT sRc = { contentW + 8, topH + 14 + i * 64, w - 8, topH + 66 + i * 64 };
        bool act = (g_tab == sideTabs[i]);
        FillRoundRect(hdc, sRc, 10, act ? COL_CARD_ALT : COL_CARD, act ? COL_PURPLE : COL_BORDER);
        DrawTxt(hdc, sideLabels[i], sRc, g_fSmall, act ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(sRc, ACT_TAB, sideTabs[i]);
    }

    RECT botRc = { 0, h - botH, w, h }; FillRect(hdc, &botRc, barBr); DeleteObject(barBr);

    RECT startBtn = { 14, h - botH + 7, 94, h - 7 };
    FillRoundRect(hdc, startBtn, 8, COL_CARD_ALT, COL_PURPLE);
    DrawTxt(hdc, "Iniciar", startBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(startBtn, ACT_LAUNCH_LAST, 0);
    DrawTxt(hdc, g_runningName.c_str(), { 108, h - botH, w - 340, h }, g_fSmall, g_runningProc ? COL_GREEN : COL_MUTED);

    time_t now = time(NULL); tm* tmv = localtime(&now);
    char metrics[128];
    if (g_sys.batteryPct >= 0) sprintf(metrics, "RAM %lu%% | Bat %d%% | %02d:%02d", g_sys.memLoad, g_sys.batteryPct, tmv->tm_hour, tmv->tm_min);
    else sprintf(metrics, "RAM %lu%% | AC PC | %02d:%02d", g_sys.memLoad, tmv->tm_hour, tmv->tm_min);
    DrawTxt(hdc, metrics, { w - 330, h - botH, w - 16, h }, g_fSmall, COL_TEXT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    int cx = 24, cy = topH + 16, cw = contentW - 48;
    std::string qLow = ToLowerStr(g_searchQuery);

    if (g_tab == 0) {
        char clk[16]; sprintf(clk, "%02d:%02d", tmv->tm_hour, tmv->tm_min);
        DrawTxt(hdc, clk, { cx, cy, cx + 110, cy + 38 }, g_fTitle, COL_TEXT);
        FillRoundRect(hdc, { 150, cy + 2, contentW - 150, cy + 36 }, 14, COL_CARD, COL_BORDER);

        int cardW = 112, cardH = 112, gap = 16, cols = std::max(1, (cw + gap) / (cardW + gap)), idxDraw = 0, startY = cy + 60;
        for (int i = 0; i < (int)g_apps.size(); i++) {
            if (!qLow.empty() && ToLowerStr(g_apps[i].name).find(qLow) == std::string::npos) continue;
            int r = idxDraw / cols, c = idxDraw % cols, x = cx + c * (cardW + gap), y = startY + r * (cardH + gap);
            if (y + cardH > topH + contentH - 20) break;
            RECT cRc = { x, y, x + cardW, y + cardH };
            FillRoundRect(hdc, cRc, 14, COL_CARD, COL_BORDER);
            RECT iconRc = { x + 32, y + 16, x + 80, y + 64 };
            FillRoundRect(hdc, iconRc, 12, COL_PURPLE_DARK, COL_PURPLE);
            char initCh[2] = { (char)toupper((unsigned char)g_apps[i].name[0]), 0 };
            DrawTxt(hdc, initCh, iconRc, g_fTitle, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTxt(hdc, g_apps[i].name.c_str(), { x + 8, y + 72, x + cardW - 8, y + 102 }, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(cRc, ACT_LAUNCH_APP, i);
            idxDraw++;
        }
        int r = idxDraw / cols, c = idxDraw % cols, ax = cx + c * (cardW + gap), ay = startY + r * (cardH + gap);
        if (ay + cardH <= topH + contentH - 10) {
            RECT addRc = { ax, ay, ax + cardW, ay + cardH };
            FillRoundRect(hdc, addRc, 14, COL_CARD_ALT, COL_PURPLE);
            DrawTxt(hdc, "+", { ax + 32, ay + 20, ax + 80, ay + 64 }, g_fTitle, COL_PURPLE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTxt(hdc, "Adicionar", { ax + 8, ay + 72, ax + cardW - 8, ay + 102 }, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(addRc, ACT_ADD_APP, 0);
        }
        DrawTxt(hdc, "GBOX WINDOWS PLAYER", { contentW - 230, h - botH - 42, contentW - 18, h - botH - 10 }, g_fSmall, COL_MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    else if (g_tab == 1) {
        DrawTxt(hdc, "Biblioteca de Jogos e Aplicativos (.exe)", { cx, cy, cx + 420, cy + 30 }, g_fTitle, COL_TEXT);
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

            RECT openBtn = { x + 12, y + 66, x + 92, y + 92 };
            FillRoundRect(hdc, openBtn, 8, COL_PURPLE, COL_PURPLE);
            DrawTxt(hdc, "Abrir", openBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(openBtn, ACT_LAUNCH_APP, i);

            RECT cfgBtn = { x + 100, y + 66, x + 170, y + 92 };
            FillRoundRect(hdc, cfgBtn, 8, COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, "Perfil", cfgBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(cfgBtn, ACT_OPEN_PROFILE, i);

            RECT favBtn = { x + cardW - 42, y + 12, x + cardW - 12, y + 38 };
            FillRoundRect(hdc, favBtn, 8, g_apps[i].favorite ? COL_PURPLE_DARK : COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, g_apps[i].favorite ? "*" : "-", favBtn, g_fBold, g_apps[i].favorite ? COL_GREEN : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(favBtn, ACT_TOGGLE_FAV, i);
            idxDraw++;
        }
}
else if (g_tab == 2) {
        DrawTxt(hdc, "GBOX Emulation & Windows Containers", { cx, cy, cx + 500, cy + 30 }, g_fTitle, COL_TEXT);
        FillRoundRect(hdc, { cx, cy + 44, contentW - 24, cy + 148 }, 12, COL_CARD, COL_GREEN);
        DrawTxt(hdc, "Compatibilidade Real Detectada", { cx + 16, cy + 54, contentW - 40, cy + 78 }, g_fBold, COL_GREEN);
        char hwLine[256]; sprintf(hwLine, "CPU: %s (%d nucleos) | GPU: %s", g_sys.cpuName.c_str(), g_sys.cpuCores, g_sys.gpuName.c_str());
        DrawTxt(hdc, hwLine, { cx + 16, cy + 82, contentW - 40, cy + 106 }, g_fSmall, COL_TEXT);
        DrawTxt(hdc, ("Runtime Atual: " + g_sys.runtimeName).c_str(), { cx + 16, cy + 110, contentW - 40, cy + 136 }, g_fSmall, COL_BLUE);
        DrawTxt(hdc, "Ambiente de Execucao Padrao:", { cx, cy + 168, cx + 320, cy + 194 }, g_fBold, COL_TEXT);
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
        DrawTxt(hdc, "Ferramentas de Jogos e Controles (Windows)", { cx, cy, cx + 520, cy + 30 }, g_fTitle, COL_TEXT);
        const char* opts[3] = {
            "Mostrar Barra Inferior de Monitoramento (RAM / Bateria / Hora)",
            "Aplicar Prioridade Acima do Normal ao Abrir Jogos",
            "Minimizar GBOX Automaticamente ao Iniciar um Jogo"
        };
        bool vals[3] = { g_hudShowBar, g_hudAutoPriority, g_hudMinimize };
        for (int i = 0; i < 3; i++) {
            RECT rBox = { cx, cy + 48 + i * 58, contentW - 24, cy + 96 + i * 58 };
            FillRoundRect(hdc, rBox, 10, COL_CARD, COL_BORDER);
            DrawTxt(hdc, opts[i], { rBox.left + 16, rBox.top, rBox.right - 100, rBox.bottom }, g_fNorm, COL_TEXT);
            RECT sw = { rBox.right - 84, rBox.top + 10, rBox.right - 14, rBox.bottom - 10 };
            FillRoundRect(hdc, sw, 12, vals[i] ? COL_PURPLE : COL_CARD_ALT, COL_BORDER);
            DrawTxt(hdc, vals[i] ? "ON" : "OFF", sw, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(rBox, ACT_HUD_TOGGLE, i);
        }
        FillRoundRect(hdc, { cx, cy + 235, contentW - 24, cy + 365 }, 12, COL_CARD, COL_BORDER);
        DrawTxt(hdc, "Mapeamento Padrao PC / Winlator", { cx + 16, cy + 245, cx + 400, cy + 270 }, g_fBold, COL_PURPLE);
        DrawTxt(hdc, "Movimento: W A S D | Mira: Mouse | Tiro: Clique Esq. | Agachar: C | Recarregar: R", { cx + 16, cy + 280, contentW - 40, cy + 310 }, g_fSmall, COL_TEXT);
        DrawTxt(hdc, "Dica: No Winlator, use 'Input Controls' para mapear botoes na tela para teclado/mouse.", { cx + 16, cy + 315, contentW - 40, cy + 345 }, g_fSmall, COL_MUTED);
    }
    else if (g_tab == 4) {
        DrawTxt(hdc, "Gerenciador de Arquivos & Executaveis", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_TEXT);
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
            DrawTxt(hdc, lbl.c_str(), { row.left + 12, row.top, row.right - 120, row.bottom }, g_fSmall, g_files[i].isDir ? COL_PURPLE : COL_TEXT);
            if (!g_files[i].isDir) {
                char szBuf[32]; sprintf(szBuf, "%.1f KB", g_files[i].sizeBytes / 1024.0);
                DrawTxt(hdc, szBuf, { row.right - 110, row.top, row.right - 12, row.bottom }, g_fSmall, COL_MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            AddHit(row, ACT_FILE_CLICK, i);
        }
        if (g_files.empty()) DrawTxt(hdc, "Pasta vazia ou sem permissao.", { cx, fy + 20, cx + 300, fy + 46 }, g_fNorm, COL_MUTED);
    }
    else if (g_tab == 5) {
        DrawTxt(hdc, "Otimizacao Extrema e Memoria", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_TEXT);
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
        RECT barBg = { cx + 16, cy + 222, contentW - 40, cy + 244 }; FillRoundRect(hdc, barBg, 8, COL_BG, COL_BORDER);
        int fillW = (int)((barBg.right - barBg.left) * (g_sys.memLoad / 100.0));
        if (fillW > 8) FillRoundRect(hdc, { barBg.left, barBg.top, barBg.left + fillW, barBg.bottom }, 8, COL_PURPLE, COL_PURPLE);
        if (!g_ramStatusMsg.empty()) DrawTxt(hdc, g_ramStatusMsg.c_str(), { cx + 16, cy + 252, contentW - 40, cy + 278 }, g_fSmall, COL_GREEN);
    }
    else if (g_tab == 6) {
        DrawTxt(hdc, "GPU e Configuracoes de Tela (Hardware Real)", { cx, cy, cx + 520, cy + 30 }, g_fTitle, COL_TEXT);
        FillRoundRect(hdc, { cx, cy + 48, contentW - 24, cy + 240 }, 12, COL_CARD, COL_BORDER);
        DrawTxt(hdc, ("Renderizador / GPU: " + g_sys.gpuName).c_str(), { cx + 18, cy + 66, contentW - 40, cy + 94 }, g_fBold, COL_TEXT);
        char scr[128]; sprintf(scr, "Resolucao Atual da Tela: %d x %d (%d Hz)", g_sys.screenW, g_sys.screenH, g_sys.refreshHz);
        DrawTxt(hdc, scr, { cx + 18, cy + 104, contentW - 40, cy + 132 }, g_fNorm, COL_BLUE);
        DrawTxt(hdc, ("Camada Grafica / Sistema: " + g_sys.runtimeName).c_str(), { cx + 18, cy + 142, contentW - 40, cy + 170 }, g_fNorm, COL_GREEN);
        DrawTxt(hdc, "Dica Winlator: Snapdragon/Adreno funciona melhor com Turnip + DXVK.", { cx + 18, cy + 186, contentW - 40, cy + 216 }, g_fSmall, COL_MUTED);
}
else if (g_tab == 7) {
        DrawTxt(hdc, "Perfil de Dispositivo e Energia", { cx, cy, cx + 450, cy + 30 }, g_fTitle, COL_TEXT);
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
        DrawTxt(hdc, "Diagnostico do Sistema", { cx, cy, cx + 400, cy + 30 }, g_fTitle, COL_TEXT);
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

    if (g_modalOpen) {
        AddHit({ 0, 0, w, h }, ACT_NONE, 0);
        int mw = 460, mh = 340, mx = (w - mw) / 2, my = (h - mh) / 2;
        FillRoundRect(hdc, { mx, my, mx + mw, my + mh }, 16, COL_BAR, COL_PURPLE, 2);
        DrawTxt(hdc, ("Perfil: " + g_modalDraft.name).c_str(), { mx + 20, my + 16, mx + mw - 20, my + 46 }, g_fTitle, COL_TEXT);

        DrawTxt(hdc, "Meta de FPS:", { mx + 20, my + 58, mx + 160, my + 82 }, g_fSmall, COL_MUTED);
        int fpsList[4] = { 30, 60, 90, 120 };
        for (int i = 0; i < 4; i++) {
            RECT fBtn = { mx + 20 + i * 105, my + 84, mx + 115 + i * 105, my + 114 };
            FillRoundRect(hdc, fBtn, 8, (g_modalDraft.fpsTarget == fpsList[i]) ? COL_PURPLE : COL_CARD, COL_BORDER);
            char fb[16]; sprintf(fb, "%d FPS", fpsList[i]);
            DrawTxt(hdc, fb, fBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(fBtn, ACT_MODAL_FPS, fpsList[i]);
        }

        DrawTxt(hdc, "Modo de Desempenho:", { mx + 20, my + 126, mx + 220, my + 148 }, g_fSmall, COL_MUTED);
        const char* mL[3] = { "Equilibrado", "Otimizado", "Maximo" };
        for (int i = 0; i < 3; i++) {
            RECT mBtn = { mx + 20 + i * 140, my + 150, mx + 150 + i * 140, my + 180 };
            FillRoundRect(hdc, mBtn, 8, (g_modalDraft.mode == i) ? COL_PURPLE : COL_CARD, COL_BORDER);
            DrawTxt(hdc, mL[i], mBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(mBtn, ACT_MODAL_MODE, i);
        }

        DrawTxt(hdc, "Prioridade CPU:", { mx + 20, my + 192, mx + 200, my + 214 }, g_fSmall, COL_MUTED);
        const char* pL[3] = { "Normal", "Acima", "Alta" };
        for (int i = 0; i < 3; i++) {
            RECT pBtn = { mx + 20 + i * 140, my + 216, mx + 150 + i * 140, my + 246 };
            FillRoundRect(hdc, pBtn, 8, (g_modalDraft.priority == i) ? COL_PURPLE : COL_CARD, COL_BORDER);
            DrawTxt(hdc, pL[i], pBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(pBtn, ACT_MODAL_PRIO, i);
        }

        RECT minBtn = { mx + 20, my + 256, mx + mw - 20, my + 282 };
        FillRoundRect(hdc, minBtn, 6, COL_CARD, COL_BORDER);
        DrawTxt(hdc, g_modalDraft.minimizeOnLaunch ? "[X] Minimizar GBOX ao iniciar" : "[ ] Minimizar GBOX ao iniciar", { minBtn.left + 10, minBtn.top, minBtn.right - 10, minBtn.bottom }, g_fSmall, COL_TEXT);
        AddHit(minBtn, ACT_MODAL_MINIMIZE, 0);

        RECT remBtn = { mx + 20, my + mh - 46, mx + 130, my + mh - 14 };
        FillRoundRect(hdc, remBtn, 8, COL_RED, COL_RED);
        DrawTxt(hdc, "Remover", remBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(remBtn, ACT_MODAL_REMOVE, 0);

        RECT canBtn = { mx + mw - 230, my + mh - 46, mx + mw - 130, my + mh - 14 };
        FillRoundRect(hdc, canBtn, 8, COL_CARD_ALT, COL_BORDER);
        DrawTxt(hdc, "Cancelar", canBtn, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(canBtn, ACT_MODAL_CANCEL, 0);

        RECT savBtn = { mx + mw - 120, my + mh - 46, mx + mw - 20, my + mh - 14 };
        FillRoundRect(hdc, savBtn, 8, COL_PURPLE, COL_PURPLE);
        DrawTxt(hdc, "Salvar", savBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(savBtn, ACT_MODAL_SAVE, 0);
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
            switch (act) {
                case ACT_NONE: return;
                case ACT_TAB: g_tab = p; if (g_tab == 4) LoadDirectory(g_curDir); UpdateControlsLayout(); break;
                case ACT_LAUNCH_APP: LaunchAppByIndex(p); break;
                case ACT_LAUNCH_LAST: if (g_lastAppIdx >= 0) LaunchAppByIndex(g_lastAppIdx); else if (!g_apps.empty()) LaunchAppByIndex(0); break;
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
                case ACT_PERF_MODE: g_globalPerfMode = p; break;
                case ACT_OPTIMIZE_RAM: OptimizeRamNow(); break;
                case ACT_CONT_PROFILE: g_containerProfile = p; break;
                case ACT_DEV_PROFILE: g_deviceProfile = p; break;
                case ACT_HUD_TOGGLE: if (p == 0) g_hudShowBar = !g_hudShowBar; if (p == 1) g_hudAutoPriority = !g_hudAutoPriority; if (p == 2) g_hudMinimize = !g_hudMinimize; break;
                case ACT_FILE_UP:
                    if (g_curDir.length() > 3) {
                        g_curDir = DirNameOf(g_curDir);
                        if (g_curDir.length() == 2 && g_curDir[1] == ':') g_curDir += "\\";
                        LoadDirectory(g_curDir);
                    }
                    break;
                case ACT_FILE_DRIVE_C: g_curDir = "C:\\"; LoadDirectory(g_curDir); break;
                case ACT_FILE_DRIVE_D: g_curDir = "D:\\"; LoadDirectory(g_curDir); break;
                case ACT_FILE_REFRESH: LoadDirectory(g_curDir); break;
                case ACT_FILE_CLICK:
                    if (p >= 0 && p < (int)g_files.size()) {
                        std::string full = g_curDir + (g_curDir.back() == '\\' ? "" : "\\") + g_files[p].name;
                        if (g_files[p].isDir) { g_curDir = full; LoadDirectory(g_curDir); }
                        else LaunchPath(full, g_files[p].name, 0, false);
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
            SendMessageA(g_hSearch, WM_SETFONT, (WPARAM)g_fNorm, TRUE);
            SetTimer(hwnd, 1, 1000, NULL);
            UpdateControlsLayout();
            return 0;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wParam, COL_TEXT); SetBkColor((HDC)wParam, COL_CARD);
            return (LRESULT)g_hSearchBrush;
        case WM_COMMAND:
            if (LOWORD(wParam) == 101 && HIWORD(wParam) == EN_CHANGE) {
                char buf[256] = {}; GetWindowTextA(g_hSearch, buf, sizeof(buf));
                g_searchQuery = buf; InvalidateRect(hwnd, NULL, FALSE);
            }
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
            KillTimer(hwnd, 1);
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
    LoadApps(); LoadDirectory(g_curDir);

    WNDCLASSA wc = {}; wc.lpfnWndProc = WindowProc; wc.hInstance = hInstance;
    wc.lpszClassName = "GBOXWinClass"; wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, "GBOXWinClass", "GBOX - Windows", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1120, 640, NULL, NULL, hInstance, NULL);
    if (!hwnd) return 0;
    ShowWindow(hwnd, nCmdShow);

    MSG msg = {};
    while (GetMessageA(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    return 0;
}
