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

// --- Paleta GBOX Dark + Purple ---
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
    ACT_NONE = 0,
    ACT_TAB,
    ACT_LAUNCH_APP,
    ACT_ADD_APP,
    ACT_OPEN_PROFILE,
    ACT_TOGGLE_FAV,
    ACT_MODAL_CANCEL,
    ACT_MODAL_SAVE,
    ACT_MODAL_REMOVE,
    ACT_MODAL_MODE,
    ACT_MODAL_PRIO,
    ACT_MODAL_FPS,
    ACT_MODAL_MINIMIZE,
    ACT_PERF_MODE,
    ACT_OPTIMIZE_RAM,
    ACT_FILE_CLICK,
    ACT_FILE_UP,
    ACT_FILE_DRIVE_C,
    ACT_FILE_DRIVE_D,
    ACT_FILE_REFRESH,
    ACT_DEV_PROFILE,
    ACT_LAUNCH_LAST,
    ACT_CONT_PROFILE,
    ACT_HUD_TOGGLE
};

struct HitBox {
    RECT rc;
    int action;
    int param;
};

struct AppEntry {
    std::string name;
    std::string path;
    bool favorite = false;
    int mode = 0;      // 0: Equilibrado, 1: Otimizacao Profunda, 2: Desempenho Maximo
    int priority = 0;  // 0: Normal, 1: Acima, 2: Alta
    int fpsTarget = 60;
    bool minimizeOnLaunch = false;
};

struct FileItem {
    std::string name;
    bool isDir;
    unsigned long long sizeBytes;
};

struct SysInfoCache {
    std::string cpuName = "CPU Desconhecida";
    int cpuCores = 0;
    std::string gpuName = "Adaptador de Video Padrao";
    std::string runtimeName = "Windows Nativo";
    bool isWine = false;
    int screenW = 1280;
    int screenH = 720;
    int refreshHz = 60;
    DWORD memLoad = 0;
    double totalRamGB = 0.0;
    double usedRamGB = 0.0;
    double freeC_GB = 0.0;
    double freeD_GB = 0.0;
    bool hasD = false;
    int batteryPct = -1;
    bool onAC = true;
};

// --- Estado Global ---
static HWND g_hwnd = NULL;
static HWND g_hSearch = NULL;
static HBRUSH g_hSearchBrush = NULL;
static HFONT g_fTitle = NULL, g_fBold = NULL, g_fNorm = NULL, g_fSmall = NULL;

static int g_tab = 0; // 0..8
static const char* TAB_NAMES[9] = {
    "Inicio", "Biblioteca", "Conteineres", "Jogos/HUD",
    "Arquivos", "Desempenho", "GPU/Tela", "Perfil/Bat.", "Diagnostico"
};

static std::vector<HitBox> g_hits;
static std::vector<AppEntry> g_apps;
static std::string g_searchQuery;
static std::string g_exeDir;
static SysInfoCache g_sys;

// Processo em execucao
static HANDLE g_runningProc = NULL;
static std::string g_runningName = "Nenhum jogo em execucao";
static int g_lastAppIdx = -1;

// Modal Perfil
static bool g_modalOpen = false;
static int g_modalAppIdx = -1;
static AppEntry g_modalDraft;

// Desempenho / Containers / HUD / Perfil
static int g_globalPerfMode = 0;
static std::string g_ramStatusMsg = "";
static int g_containerProfile = 0; // 0: Padrao, 1: Alto Desempenho, 2: Compatibilidade
static int g_deviceProfile = 0;    // 0: PC Gamer, 1: Notebook, 2: Winlator Portatil
static bool g_hudShowBar = true;
static bool g_hudAutoPriority = true;
static bool g_hudMinimize = false;

// Arquivos
static std::string g_curDir = "C:\\";
static std::vector<FileItem> g_files;

// --- Utilitarios ---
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
    if (p == std::string::npos) return ".";
    return path.substr(0, p);
}

static void SaveApps() {
    std::string cfg = g_exeDir + "\\gbox_apps.txt";
    std::ofstream out(cfg);
    if (!out.is_open()) return;
    for (const auto& a : g_apps) {
        out << a.name << "|" << a.path << "|" << (a.favorite ? 1 : 0) << "|"
            << a.mode << "|" << a.priority << "|" << a.fpsTarget << "|"
            << (a.minimizeOnLaunch ? 1 : 0) << "\n";
    }
}

static void LoadApps() {
    g_apps.clear();
    std::string cfg = g_exeDir + "\\gbox_apps.txt";
    std::ifstream in(cfg);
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
                e.name = parts[0];
                e.path = parts[1];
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
    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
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

    if (g_runningProc != NULL) {
        if (WaitForSingleObject(g_runningProc, 0) != WAIT_TIMEOUT) {
            CloseHandle(g_runningProc);
            g_runningProc = NULL;
            g_runningName = "Nenhum jogo em execucao";
        }
    }
}

static void DetectStaticHardware() {
    SYSTEM_INFO si = {};
    GetNativeSystemInfo(&si);
    g_sys.cpuCores = (int)si.dwNumberOfProcessors;

    HKEY hKey = NULL;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char buf[256] = {};
        DWORD sz = sizeof(buf);
        if (RegQueryValueExA(hKey, "ProcessorNameString", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            std::string s = buf;
            size_t first = s.find_first_not_of(' ');
            if (first != std::string::npos) g_sys.cpuName = s.substr(first);
        }
        RegCloseKey(hKey);
    }

    DISPLAY_DEVICEA dd = {};
    dd.cb = sizeof(dd);
    if (EnumDisplayDevicesA(NULL, 0, &dd, 0)) {
        if (dd.DeviceString[0] != '\0') g_sys.gpuName = dd.DeviceString;
    }

    g_sys.screenW = GetSystemMetrics(SM_CXSCREEN);
    g_sys.screenH = GetSystemMetrics(SM_CYSCREEN);
    DEVMODEA dm = {};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 0) {
        g_sys.refreshHz = (int)dm.dmDisplayFrequency;
    }

    HMODULE hNt = GetModuleHandleA("ntdll.dll");
    if (hNt) {
        typedef const char* (__cdecl *pWineVer)(void);
        pWineVer fn = (pWineVer)GetProcAddress(hNt, "wine_get_version");
        if (fn) {
            g_sys.isWine = true;
            g_sys.runtimeName = std::string("Wine / Winlator (v") + fn() + ")";
        }
    }

    ULARGE_INTEGER freeBytes = {};
    if (GetDiskFreeSpaceExA("C:\\", &freeBytes, NULL, NULL)) {
        g_sys.freeC_GB = freeBytes.QuadPart / (1024.0 * 1024.0 * 1024.0);
    }
    if (GetDiskFreeSpaceExA("D:\\", &freeBytes, NULL, NULL)) {
        g_sys.hasD = true;
        g_sys.freeD_GB = freeBytes.QuadPart / (1024.0 * 1024.0 * 1024.0);
    }

    RefreshDynamicStats();
}

static void LoadDirectory(const std::string& dir) {
    g_files.clear();
    std::string pattern = dir;
    if (!pattern.empty() && pattern.back() != '\\') pattern += "\\";
    pattern += "*";

    WIN32_FIND_DATAA fd = {};
    HANDLE hFind = FindFirstFileA(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    std::vector<FileItem> dirs, files;
    do {
        std::string n = fd.cFileName;
        if (n == "." || n == "..") continue;
        FileItem item;
        item.name = n;
        item.isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        item.sizeBytes = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        if (item.isDir) dirs.push_back(item);
        else files.push_back(item);
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);

    for (auto& d : dirs) g_files.push_back(d);
    for (auto& f : files) g_files.push_back(f);
}

static void LaunchPath(const std::string& path, const std::string& name, int prioIdx, bool minimizeWin) {
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    DWORD flags = NORMAL_PRIORITY_CLASS;
    if (prioIdx == 1 || g_hudAutoPriority) flags = ABOVE_NORMAL_PRIORITY_CLASS;
    if (prioIdx == 2) flags = HIGH_PRIORITY_CLASS;

    std::string workDir = DirNameOf(path);
    std::string cmd = "\"" + path + "\"";
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');

    if (CreateProcessA(NULL, cmdBuf.data(), NULL, NULL, FALSE, flags, NULL, workDir.c_str(), &si, &pi)) {
        if (g_runningProc) CloseHandle(g_runningProc);
        g_runningProc = pi.hProcess;
        CloseHandle(pi.hThread);
        g_runningName = name;
        if (minimizeWin || g_hudMinimize) ShowWindow(g_hwnd, SW_MINIMIZE);
    } else {
        HINSTANCE r = ShellExecuteA(g_hwnd, "open", path.c_str(), NULL, workDir.c_str(), SW_SHOWNORMAL);
        if ((INT_PTR)r <= 32) {
            MessageBoxA(g_hwnd, ("Nao foi possivel abrir:\n" + path).c_str(), "GBOX - Erro", MB_OK | MB_ICONERROR);
        } else {
            g_runningName = name;
        }
    }
}

static void LaunchAppByIndex(int idx) {
    if (idx < 0 || idx >= (int)g_apps.size()) return;
    g_lastAppIdx = idx;
    const auto& a = g_apps[idx];
    LaunchPath(a.path, a.name, a.priority, a.minimizeOnLaunch);
}

static void OptimizeRamNow() {
    MEMORYSTATUSEX beforeMs = {};
    beforeMs.dwLength = sizeof(beforeMs);
    GlobalMemoryStatusEx(&beforeMs);

    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    int trimmed = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe = {};
        pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) {
            do {
                HANDLE hP = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
                if (hP) {
                    if (SetProcessWorkingSetSize(hP, (SIZE_T)-1, (SIZE_T)-1)) trimmed++;
                    CloseHandle(hP);
                }
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
    }

    MEMORYSTATUSEX afterMs = {};
    afterMs.dwLength = sizeof(afterMs);
    GlobalMemoryStatusEx(&afterMs);

    long long freedMB = (long long)(afterMs.ullAvailPhys - beforeMs.ullAvailPhys) / (1024 * 1024);
    if (freedMB < 0) freedMB = 0;
    char msg[160];
    sprintf(msg, "Otimizado! %d processos limpos (~%lld MB liberados).", trimmed, freedMB);
    g_ramStatusMsg = msg;
    RefreshDynamicStats();
}

static void UpdateControlsLayout() {
    if (!g_hSearch || !g_hwnd) return;
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int w = rc.right;
    int sideW = 74;
    bool showSearch = (!g_modalOpen && (g_tab == 0 || g_tab == 1));
    if (showSearch) {
        int sx = (g_tab == 0) ? 160 : 28;
        int sw = std::max(180, w - sideW - sx - 160);
        int sy = (g_tab == 0) ? 74 : 114;
        MoveWindow(g_hSearch, sx, sy, sw, 26, TRUE);
        ShowWindow(g_hSearch, SW_SHOW);
    } else {
        ShowWindow(g_hSearch, SW_HIDE);
    }
}

// --- Desenho Auxiliar ---
static void AddHit(RECT rc, int action, int param = 0) {
    g_hits.push_back({ rc, action, param });
}

static void FillRoundRect(HDC hdc, RECT rc, int radius, COLORREF fill, COLORREF border, int borderW = 1) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, borderW, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void DrawTxt(HDC hdc, const char* txt, RECT rc, HFONT f, COLORREF col, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SelectObject(hdc, f);
    SetTextColor(hdc, col);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, txt, -1, &rc, fmt | DT_END_ELLIPSIS);
}

static void DrawUI(HDC hdc, int w, int h) {
    g_hits.clear();

    // Fundo Geral
    RECT full = { 0, 0, w, h };
    HBRUSH bgBr = CreateSolidBrush(COL_BG);
    FillRect(hdc, &full, bgBr);
    DeleteObject(bgBr);

    const int topH = 54;
    const int botH = 42;
    const int sideW = 74;
    int contentW = w - sideW;
    int contentH = h - topH - botH;

    // 1. Barra Superior
    RECT topRc = { 0, 0, w, topH };
    HBRUSH barBr = CreateSolidBrush(COL_BAR);
    FillRect(hdc, &topRc, barBr);

    // Logo GBOX
    RECT logoBox = { 14, 12, 42, 40 };
    FillRoundRect(hdc, logoBox, 8, COL_PURPLE, COL_PURPLE);
    DrawTxt(hdc, "G", logoBox, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT brandRc = { 48, 12, 118, 40 };
    DrawTxt(hdc, "GBOX", brandRc, g_fTitle, COL_TEXT);

    // Abas
    int tx = 122;
    int availTabW = w - tx - 14;
    int tabW = std::min(104, std::max(72, availTabW / 9));
    for (int i = 0; i < 9; i++) {
        RECT tRc = { tx + i * tabW, 11, tx + (i + 1) * tabW - 4, 42 };
        bool active = (g_tab == i);
        FillRoundRect(hdc, tRc, 12, active ? COL_PURPLE_DARK : COL_BAR, active ? COL_PURPLE : COL_BAR);
        DrawTxt(hdc, TAB_NAMES[i], tRc, active ? g_fBold : g_fSmall, active ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(tRc, ACT_TAB, i);
    }

    // 2. Barra Lateral Direita (Atalhos)
    RECT sideRc = { contentW, topH, w, h - botH };
    FillRect(hdc, &sideRc, barBr);
    const char* sideLabels[5] = { "Inicio", "Apps", "Cont.", "Arq.", "Desemp." };
    int sideTabs[5] = { 0, 1, 2, 4, 5 };
    for (int i = 0; i < 5; i++) {
        RECT sRc = { contentW + 8, topH + 14 + i * 64, w - 8, topH + 66 + i * 64 };
        bool act = (g_tab == sideTabs[i]);
        FillRoundRect(hdc, sRc, 10, act ? COL_CARD_ALT : COL_CARD, act ? COL_PURPLE : COL_BORDER);
        DrawTxt(hdc, sideLabels[i], sRc, g_fSmall, act ? COL_TEXT : COL_MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddHit(sRc, ACT_TAB, sideTabs[i]);
    }

    // 3. Barra Inferior
    RECT botRc = { 0, h - botH, w, h };
    FillRect(hdc, &botRc, barBr);
    DeleteObject(barBr);

    RECT startBtn = { 14, h - botH + 7, 94, h - 7 };
    FillRoundRect(hdc, startBtn, 8, COL_CARD_ALT, COL_PURPLE);
    DrawTxt(hdc, "Iniciar", startBtn, g_fBold, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(startBtn, ACT_LAUNCH_LAST, 0);

    RECT runRc = { 108, h - botH, w - 340, h };
    DrawTxt(hdc, g_runningName.c_str(), runRc, g_fSmall, g_runningProc ? COL_GREEN : COL_MUTED);

    time_t now = time(NULL);
    tm* tmv = localtime(&now);
    char metrics[128];
    if (g_sys.batteryPct >= 0) {
        sprintf(metrics, "RAM %lu%% | Bat %d%% | %02d:%02d", g_sys.memLoad, g_sys.batteryPct, tmv->tm_hour, tmv->tm_min);
    } else {
        sprintf(metrics, "RAM %lu%% | AC PC | %02d:%02d", g_sys.memLoad, tmv->tm_hour, tmv->tm_min);
    }
    RECT metRc = { w - 330, h - botH, w - 16, h };
    DrawTxt(hdc, metrics, metRc, g_fSmall, COL_TEXT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    // 4. Conteudo da Aba Atual
    int cx = 24;
    int cy = topH + 16;
    int cw = contentW - 48;
    std::string qLow = ToLowerStr(g_searchQuery);

    if (g_tab == 0) {
        // --- INICIO ---
        char clk[16];
        sprintf(clk, "%02d:%02d", tmv->tm_hour, tmv->tm_min);
        RECT clkRc = { cx, cy, cx + 110, cy + 38 };
        DrawTxt(hdc, clk, clkRc, g_fTitle, COL_TEXT);

        RECT searchBox = { 150, cy + 2, contentW - 150, cy + 36 };
        FillRoundRect(hdc, searchBox, 14, COL_CARD, COL_BORDER);

        // Cards de Apps
        int cardW = 112, cardH = 112, gap = 16;
        int cols = std::max(1, (cw + gap) / (cardW + gap));
        int idxDraw = 0;
        int startY = cy + 60;

        for (int i = 0; i < (int)g_apps.size(); i++) {
            if (!qLow.empty() && ToLowerStr(g_apps[i].name).find(qLow) == std::string::npos) continue;
            int r = idxDraw / cols;
            int c = idxDraw % cols;
            int x = cx + c * (cardW + gap);
            int y = startY + r * (cardH + gap);
            if (y + cardH > topH + contentH - 20) break;

            RECT cRc = { x, y, x + cardW, y + cardH };
            FillRoundRect(hdc, cRc, 14, COL_CARD, COL_BORDER);

            RECT iconRc = { x + 32, y + 16, x + 80, y + 64 };
            FillRoundRect(hdc, iconRc, 12, COL_PURPLE_DARK, COL_PURPLE);
            char initCh[2] = { (char)toupper((unsigned char)g_apps[i].name[0]), 0 };
            DrawTxt(hdc, initCh, iconRc, g_fTitle, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            RECT nameRc = { x + 8, y + 72, x + cardW - 8, y + 102 };
            DrawTxt(hdc, g_apps[i].name.c_str(), nameRc, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(cRc, ACT_LAUNCH_APP, i);
            idxDraw++;
        }

        // Card + Adicionar
        int r = idxDraw / cols;
        int c = idxDraw % cols;
        int ax = cx + c * (cardW + gap);
        int ay = startY + r * (cardH + gap);
        if (ay + cardH <= topH + contentH - 10) {
            RECT addRc = { ax, ay, ax + cardW, ay + cardH };
            FillRoundRect(hdc, addRc, 14, COL_CARD_ALT, COL_PURPLE);
            RECT plusRc = { ax + 32, ay + 20, ax + 80, ay + 64 };
            DrawTxt(hdc, "+", plusRc, g_fTitle, COL_PURPLE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            RECT lblRc = { ax + 8, ay + 72, ax + cardW - 8, ay + 102 };
            DrawTxt(hdc, "Adicionar", lblRc, g_fSmall, COL_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddHit(addRc, ACT_ADD_APP, 0);
        }

        RECT wmRc = { contentW - 230, h - botH - 42, contentW - 18, h - botH - 10 };
        DrawTxt(hdc, "GBOX WINDOWS PLAYER", wmRc, g_fSmall, COL_MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    else if (g_tab == 1) {
        // --- BIBLIOTECA ---
        RECT tRc = { cx, cy, cx + 420, cy + 30 };
        DrawTxt(hdc, "Biblioteca de Jogos e Aplicativos (.exe)", tRc, g_fTitle, COL_TEXT);

        RECT addBtn = { contentW - 150, cy, contentW - 24, cy
