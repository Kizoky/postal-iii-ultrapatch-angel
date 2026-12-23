// FrankPatch (frankpatch.dll) - input, crash, frame rate and visual fixes for Postal III Ultrapatch Angel.
// Loaded by the engine as a server plugin through p3/addons/frankpatch.vdf. Everything is patched in
// memory after checking the code; unknown code is left alone. Settings: frankpatch.ini.
//
// The FRANKPATCH_* environment variables are only there for automated tests.
#define WIN32_LEAN_AND_MEAN
#include <stdlib.h>
#include <math.h>
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <share.h>
#include <intrin.h>
#include <cstring>
#include "virtual_cursor.h"

static HMODULE g_self;
static bool g_testOnly;   // tests: ignore the real mouse, count only injected events
static char g_dir[MAX_PATH];
static bool g_optExt = true;
static bool g_optRaw = true, g_optSkip = true, g_optLaa = true;

static void Log(const char* fmt, ...) {
    char path[MAX_PATH + 32], line[1024];
    va_list a; va_start(a, fmt); _vsnprintf_s(line, _TRUNCATE, fmt, a); va_end(a);
    _snprintf_s(path, _TRUNCATE, "%s\\frankpatch.log", g_dir);
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") == 0 && f) { fprintf(f, "%s\n", line); fclose(f); }
}

// ---------------------------------------------------------------- raw input thread
static std::atomic<uint32_t> g_rx{0}, g_ry{0}, g_events{0};
static std::atomic<int> g_rawState{0};   // 0 starting, 1 running, -1 failed
static HANDLE g_thread;

static bool GameFocused() {
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

// While the player looks around, Windows is told not to generate the classic mouse
// messages at all (RIDEV_NOLEGACY): their cost grows with the mouse polling rate and
// was the cause of the lag. Buttons and wheel are then posted to the game from here.
static std::atomic<bool> g_captured{false};   // set by the game thread
static std::atomic<DWORD> g_lastCapture{0};
static std::atomic<HWND> g_gameWnd{nullptr};
static bool g_noLegacy = true, g_quiet = false;
static WPARAM g_down;                         // MK_* of buttons we reported as pressed

static bool WantQuiet() {
    return g_noLegacy && g_captured && GetTickCount() - g_lastCapture < 250 && g_gameWnd && GameFocused();
}

static void PostButton(int i, bool down) {
    static const UINT msg[5] = { WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN, WM_XBUTTONDOWN, WM_XBUTTONDOWN };
    static const WPARAM mk[5] = { MK_LBUTTON, MK_RBUTTON, MK_MBUTTON, MK_XBUTTON1, MK_XBUTTON2 };
    if (down) g_down |= mk[i]; else g_down &= ~mk[i];
    HWND w = g_gameWnd; RECT rc = {}; GetClientRect(w, &rc);
    WPARAM wp = g_down | (i >= 3 ? (WPARAM)(i - 2) << 16 : 0);
    PostMessageA(w, msg[i] + (down ? 0 : 1), wp, MAKELPARAM(rc.right / 2, rc.bottom / 2));
}

static void OnButtons(const RAWMOUSE& m) {
    bool swap = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    for (int i = 0; i < 5; ++i) {
        int t = swap && i < 2 ? 1 - i : i;
        if (m.usButtonFlags & (1 << (2 * i))) PostButton(t, true);
        if (m.usButtonFlags & (2 << (2 * i))) PostButton(t, false);
    }
    if (m.usButtonFlags & RI_MOUSE_WHEEL) {
        POINT p; GetCursorPos(&p);
        PostMessageA(g_gameWnd, WM_MOUSEWHEEL, MAKEWPARAM(g_down, m.usButtonData), MAKELPARAM(p.x, p.y));
    }
}

static void SetQuiet(HWND w, bool on) {
    if (on == g_quiet) return;
    RAWINPUTDEVICE d = { 1, 2, (DWORD)(RIDEV_INPUTSINK | (on ? RIDEV_NOLEGACY : 0)), w };
    if (!RegisterRawInputDevices(&d, 1, sizeof d)) return;
    g_quiet = on;
    static const int vk[5] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };
    static const WPARAM mk[5] = { MK_LBUTTON, MK_RBUTTON, MK_MBUTTON, MK_XBUTTON1, MK_XBUTTON2 };
    bool swap = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    if (on) {                                   // take over buttons that are already held
        g_down = 0;
        for (int i = 0; i < 5; ++i) if (GetAsyncKeyState(vk[swap && i < 2 ? 1 - i : i]) < 0) g_down |= mk[i];
    } else {                                    // no button may stay stuck
        for (int i = 0; i < 5; ++i)
            if ((g_down & mk[i]) && GetAsyncKeyState(vk[swap && i < 2 ? 1 - i : i]) >= 0) PostButton(i, false);
        g_down = 0;
    }
}

static void OnMouse(const RAWMOUSE& m) {
    if (g_quiet && m.usButtonFlags) OnButtons(m);
    static bool haveAbs = false; static LONG ax, ay;
    LONG dx = m.lLastX, dy = m.lLastY;
    if (m.usFlags & MOUSE_MOVE_ABSOLUTE) {   // tablets, remote desktop, VMs
        bool v = (m.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
        LONG x = MulDiv(dx, GetSystemMetrics(v ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), 65535);
        LONG y = MulDiv(dy, GetSystemMetrics(v ? SM_CYVIRTUALSCREEN : SM_CYSCREEN), 65535);
        dx = haveAbs ? x - ax : 0; dy = haveAbs ? y - ay : 0;
        ax = x; ay = y; haveAbs = true;
    }
    if ((dx | dy) == 0) return;
    g_rx += (uint32_t)dx; g_ry += (uint32_t)dy; ++g_events;
}

// Drains everything that has queued up with one system call. A 32-bit process on
// 64-bit Windows gets the 64-bit header layout (24 bytes) from GetRawInputBuffer.
static void DrainRaw() {
    alignas(8) static BYTE buf[64 * 1024];
    static const DWORD hdr = [] { BOOL w = FALSE; IsWow64Process(GetCurrentProcess(), &w); return w ? 24u : (DWORD)sizeof(RAWINPUTHEADER); }();
    for (;;) {
        UINT size = sizeof buf;
        UINT n = GetRawInputBuffer((RAWINPUT*)buf, &size, sizeof(RAWINPUTHEADER));
        if (n == 0 || n == (UINT)-1) return;
        bool focused = GameFocused();
        BYTE* p = buf;
        for (UINT i = 0; i < n; ++i) {
            auto h = (RAWINPUTHEADER*)p;
            if (focused && h->dwType == RIM_TYPEMOUSE && !(g_testOnly && *(DWORD*)(p + 8))) OnMouse(*(RAWMOUSE*)(p + hdr));
            p += (h->dwSize + 7) & ~7u;
        }
    }
}

static HANDLE g_stop, g_change;
static bool g_batch = true;

static DWORD WINAPI RawThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    HWND w = CreateWindowExA(0, "STATIC", "frankpatch", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    RAWINPUTDEVICE d = { 1, 2, RIDEV_INPUTSINK, w };
    if (!w || !RegisterRawInputDevices(&d, 1, sizeof d)) {
        Log("ERROR: raw input registration failed (%lu)", GetLastError());
        if (w) DestroyWindow(w);
        g_rawState = -1; return 1;
    }
    timeBeginPeriod(1);
    g_rawState = 1;
    // Sleeps until the mouse moves, then collects for ~1 ms at a time, so an
    // 8000 Hz mouse costs the same as a 1000 Hz one.
    HANDLE ev[2] = { g_stop, g_change };
    while (MsgWaitForMultipleObjects(2, ev, FALSE, g_quiet ? 50 : INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) {
        DrainRaw();
        SetQuiet(w, WantQuiet());
        MSG m;
        while (PeekMessageA(&m, nullptr, 0, WM_INPUT - 1, PM_REMOVE) ||
               PeekMessageA(&m, nullptr, WM_INPUT + 1, 0xFFFFFFFF, PM_REMOVE)) DispatchMessageA(&m);
        if (g_batch && WaitForSingleObject(g_stop, 1) == WAIT_OBJECT_0) break;
    }
    SetQuiet(w, false);
    timeEndPeriod(1);
    d.dwFlags = RIDEV_REMOVE; d.hwndTarget = nullptr;
    RegisterRawInputDevices(&d, 1, sizeof d);
    DestroyWindow(w);
    return 0;
}

// ---------------------------------------------------------------- hooks
typedef void(__fastcall* CursorSetFn)(void*, void*, int, int);
typedef void(__fastcall* CursorGetFn)(void*, void*, int&, int&);
typedef bool(__fastcall* VisibleFn)(void*, void*);
typedef BOOL(WINAPI* PeekFn)(LPMSG, HWND, UINT, UINT, UINT);
typedef void* (*FactoryFn)(const char*, int*);

enum { kInputSet = 6, kInputGet = 7, kSurfaceIsCursorVisible = 51 };

static void** g_inputVt; static void* g_surface;
static CursorSetFn g_origSet; static CursorGetFn g_origGet; static PeekFn g_origPeek;
static void** g_peekSlots[2];
static bool g_hooked;
static VirtualCursor g_cur;

// Diagnostics (env FRANKPATCH_MEASURE=1): one CSV line per frame while looking around.
// FRANKPATCH_PASSTHROUGH=1 keeps the original mouse path so both can be compared.
static bool g_measure, g_pass, g_newPump;
static LARGE_INTEGER g_qpf; static FILE* g_csv;
static double g_prevFrame, g_pumpMs, g_pumpStart; static uint32_t g_prevRx, g_prevEv; static int g_delivered, g_msgs;

static double Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return 1000.0 * t.QuadPart / g_qpf.QuadPart; }

static void MeasureFrame() {
    if (!g_measure || !g_newPump) return;
    g_newPump = false;
    if (!g_csv) {
        char p[MAX_PATH + 32]; _snprintf_s(p, _TRUNCATE, "%s\\frankpatch_frames.csv", g_dir);
        g_csv = _fsopen(p, "w", _SH_DENYWR);   // readable while the game runs
        if (!g_csv) { g_measure = false; return; }
        setvbuf(g_csv, nullptr, _IOFBF, 1 << 16);
    }
    double t = Now(); uint32_t rx = g_rx, ev = g_events;
    if (g_prevFrame > 0)
        fprintf(g_csv, "%.3f,%.3f,%d,%u,%d,%.3f,%d\n", t, t - g_prevFrame, (int)(rx - g_prevRx), ev - g_prevEv, g_delivered, g_pumpMs, g_msgs);
    static double flushed; if (t - flushed > 1000) { fflush(g_csv); flushed = t; }
    g_prevFrame = t; g_prevRx = rx; g_prevEv = ev; g_delivered = 0; g_pumpMs = 0; g_msgs = 0;
}

static bool Inside(HMODULE m, const void* p);

static bool CursorHidden() {
    return !((VisibleFn)(*(void***)g_surface)[kSurfaceIsCursorVisible])(g_surface, nullptr);
}

static void __fastcall HookGet(void* self, void* edx, int& x, int& y) {
    if (g_rawState != 1 || !CursorHidden()) {
        g_cur.Release(); if (g_captured.exchange(false)) SetEvent(g_change); g_prevFrame = 0;
        g_origGet(self, edx, x, y);
        return;
    }
    MeasureFrame();
    uint32_t rx = g_rx, ry = g_ry;
    if (g_pass || !g_cur.synced) { g_origGet(self, edx, x, y); g_cur.Sync(x, y, rx, ry); if (g_pass) return; }
    g_cur.Get(rx, ry, x, y);
    g_lastCapture = GetTickCount();
    if (!g_captured || !g_gameWnd) { g_gameWnd = GetActiveWindow(); g_captured = true; SetEvent(g_change); }
}

static void __fastcall HookSet(void* self, void* edx, int x, int y) {
    if (g_cur.synced) {
        RECT r = {}; HWND w = GetActiveWindow();
        if (w) GetClientRect(w, &r);
        int lx = g_cur.lastX;
        bool recentre = g_cur.Set(x, y, r.right, r.bottom);
        if (recentre) g_delivered += lx - x;
        else if (!g_pass) return;
    }
    g_origSet(self, edx, x, y);
}

// Diagnostics (ini Profile=1): samples the main thread's stack, densely while a frame is
// slow, and writes module+offset lists to frankpatch_profile.txt.
static bool g_ab;   // tests: FRANKPATCH_AB=1 switches the frame rate fixes off and on every 0.5 s
static bool AbOff() { return g_ab && (GetTickCount() / 500 & 1); }
// Profile=2: frame times only, no stack samples
static bool g_profile, g_timesOnly; static std::atomic<uint32_t> g_frameNo{0}; static std::atomic<double> g_frameT{0};
struct FrameRec { double start, work; int ab, focus; }; static FrameRec g_ring[4096]; static std::atomic<uint32_t> g_ringN{0};
static HANDLE g_mainThread; static DWORD g_stackBase; static HMODULE g_pumpMod;

static void WriteSample(FILE* f, uint32_t frame, double at, double cost, const DWORD* st, int cnt) {
    fprintf(f, "S %u %.1f", frame, at); (void)cost;
    for (int i = 0, out = 0; i < cnt && out < 60; ++i) {           // st[0] is the instruction pointer
        DWORD a = st[i]; MEMORY_BASIC_INFORMATION mi; HMODULE m = nullptr; char nm[MAX_PATH];
        if (a < 0x10000 || !VirtualQuery((void*)a, &mi, sizeof mi) || mi.Type != MEM_IMAGE || !(mi.Protect & 0xE0) || a - (DWORD)mi.BaseAddress < 8) continue;
        const BYTE* q = (const BYTE*)a;
        if (i && !(q[-5] == 0xE8 || q[-2] == 0xFF || q[-3] == 0xFF || q[-6] == 0xFF)) continue;
        m = (HMODULE)mi.AllocationBase; GetModuleFileNameA(m, nm, MAX_PATH); char* b = strrchr(nm, '\\');
        fprintf(f, " %s+%lx", b ? b + 1 : nm, a - (DWORD)m); ++out;
    }
    fputc('\n', f);
}

// Only raw copies are made while the slow frame runs; everything slow happens after it ended.
static DWORD WINAPI ProfileThread(void*) {
    enum { kMax = 200, kWords = 1500 };
    static DWORD st[kMax][kWords]; static int cnt[kMax]; static double at[kMax]; int have = 0; uint32_t cur = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    char path[MAX_PATH + 32]; _snprintf_s(path, _TRUNCATE, "%s\\frankpatch_profile.txt", g_dir);
    FILE* f = _fsopen(path, "w", _SH_DENYWR); if (!f) return 0;
    setvbuf(f, nullptr, _IOFBF, 1 << 20);
    uint32_t last = 0; double flushed = 0;
    timeBeginPeriod(1);
    while (WaitForSingleObject(g_stop, 1) == WAIT_TIMEOUT) {
        uint32_t n = g_frameNo; double t0 = g_frameT, t = Now();
        if (n != cur || t - t0 < 15) {                              // the slow frame is over
            for (int k = 0; k < have; ++k) WriteSample(f, cur, at[k], 0, st[k], cnt[k]);
            have = 0; cur = n;
        }
        for (uint32_t e = g_ringN; last < e; ++last) { auto& r = g_ring[last & 4095]; fprintf(f, "F %u %.3f %.3f %d %d\n", last + 1, r.start, r.work, r.ab, r.focus); }
        if (t - flushed > 2000 && t - t0 < 15) { fflush(f); flushed = t; }
        if (g_timesOnly || !n || t - t0 < 15 || have >= kMax) continue;
        CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; DWORD k = 0;
        if (SuspendThread(g_mainThread) == (DWORD)-1) continue;      // no heap or file use until resumed
        if (GetThreadContext(g_mainThread, &c) && c.Esp < g_stackBase) {
            k = (g_stackBase - c.Esp) / 4; if (k > kWords - 1) k = kWords - 1;
            for (DWORD i = 0; i < k; ++i) st[have][i + 1] = ((volatile DWORD*)c.Esp)[i];
            st[have][0] = c.Eip; ++k;
        }
        ResumeThread(g_mainThread);
        cnt[have] = (int)k; at[have++] = t - t0;
    }
    timeEndPeriod(1); fclose(f); return 0;
}

static void ProfilePump(void* ret) {
    if (!g_mainThread) {
        g_pumpMod = GetModuleHandleA("engine.dll");
        g_stackBase = (DWORD)((NT_TIB*)NtCurrentTeb())->StackBase;
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_mainThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
        CloseHandle(CreateThread(nullptr, 0, ProfileThread, nullptr, 0, nullptr));
    }
    if (!Inside(g_pumpMod, ret)) return;
    // The engine also spins through empty passes while it waits for the frame limit: only passes
    // that did real work are frames.
    double t = Now(), work = t - g_frameT;
    if (g_frameNo && work > 0.7) { g_ring[g_ringN & 4095] = { g_frameT, work, AbOff() ? 0 : 1, GameFocused() ? 1 : 0 }; ++g_ringN; ++g_frameNo; }
    if (!g_frameNo) ++g_frameNo;
    g_frameT = t;
}

// While looking around, WM_MOUSEMOVE carries nothing we need. Leaving it in the
// queue (Windows merges the moves into one) spares the main thread from running
// the whole window procedure chain for each report of a high polling rate mouse.
static BOOL WINAPI HookPeek(LPMSG m, HWND w, UINT lo, UINT hi, UINT flags) {
    if (g_measure && g_pumpStart == 0) g_pumpStart = Now();
    BOOL r;
    if (g_optSkip && lo == 0 && hi == 0 && g_captured && GetTickCount() - g_lastCapture < 250)
        r = g_origPeek(m, w, 0, WM_MOUSEMOVE - 1, flags) ||
            g_origPeek(m, w, WM_MOUSEMOVE + 1, 0xFFFFFFFF, flags);
    else r = g_origPeek(m, w, lo, hi, flags);
    if (g_profile && !r) ProfilePump(_ReturnAddress());
    if (g_measure) {
        if (r) ++g_msgs;
        else { g_pumpMs += Now() - g_pumpStart; g_pumpStart = 0; g_newPump = true; }
    }
    return r;
}

static void WritePtr(void** slot, void* v) {
    DWORD old; 
    if (VirtualProtect(slot, sizeof v, PAGE_READWRITE, &old)) {
        InterlockedExchangePointer(slot, v);
        VirtualProtect(slot, sizeof v, old, &old);
    }
}

static bool Inside(HMODULE m, const void* p) {
    HMODULE o = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              (LPCSTR)p, &o) && o == m;
}

static void** FindImport(HMODULE m, const char* dll, const char* fn) {
    if (!m) return nullptr;
    BYTE* b = (BYTE*)m;
    auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp((char*)b + d->Name, dll) || !d->OriginalFirstThunk) continue;
        auto n = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk);
        auto f = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
        for (; n->u1.AddressOfData; ++n, ++f)
            if (!(n->u1.Ordinal & IMAGE_ORDINAL_FLAG) &&
                !strcmp(((IMAGE_IMPORT_BY_NAME*)(b + n->u1.AddressOfData))->Name, fn))
                return (void**)&f->u1.Function;
    }
    return nullptr;
}

static void* Interface(HMODULE m, const char* name) {
    auto f = m ? (FactoryFn)GetProcAddress(m, "CreateInterface") : nullptr;
    return f ? f(name, nullptr) : nullptr;
}

static void InstallHooks() {
    if (g_hooked || !g_optRaw) return;
    HMODULE vgui = GetModuleHandleA("vgui2.dll"), surf = GetModuleHandleA("vguimatsurface.dll");
    void* input = Interface(vgui, "VGUI_Input005");
    g_surface = Interface(surf, "VGUI_Surface030");
    if (!input || !g_surface) { Log("ERROR: vgui interfaces not found, raw input off"); return; }
    g_inputVt = *(void***)input;
    void* vis = (*(void***)g_surface)[kSurfaceIsCursorVisible];
    static const BYTE sig[] = { 0x33, 0xC0, 0x83, 0xB9 };   // xor eax,eax / cmp [ecx+..],1
    if (!Inside(vgui, g_inputVt[kInputSet]) || !Inside(vgui, g_inputVt[kInputGet]) ||
        !Inside(surf, vis) || memcmp(vis, sig, sizeof sig)) {
        Log("ERROR: unexpected game version, raw input off"); return;
    }
    QueryPerformanceFrequency(&g_qpf);
    g_stop = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    g_change = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, RawThread, nullptr, 0, nullptr);
    for (int i = 0; g_thread && g_rawState == 0 && i < 200; ++i) Sleep(5);
    if (g_rawState != 1) { Log("ERROR: raw input thread did not start"); return; }

    g_origSet = (CursorSetFn)g_inputVt[kInputSet];
    g_origGet = (CursorGetFn)g_inputVt[kInputGet];
    WritePtr(&g_inputVt[kInputGet], (void*)HookGet);
    WritePtr(&g_inputVt[kInputSet], (void*)HookSet);
    if (g_optSkip || g_measure || g_profile) {
        g_peekSlots[0] = FindImport(GetModuleHandleA("inputsystem.dll"), "USER32.dll", "PeekMessageA");
        g_peekSlots[1] = FindImport(GetModuleHandleA("engine.dll"), "USER32.dll", "PeekMessageA");
        g_origPeek = PeekMessageA;
        for (void** s : g_peekSlots) if (s) WritePtr(s, (void*)HookPeek);
    }
    g_hooked = true;
    Log("Raw input: ON (message filter: inputsystem=%d engine=%d)", g_peekSlots[0] != 0, g_peekSlots[1] != 0);
}

static void RemoveHooks() {
    if (g_hooked) {
        WritePtr(&g_inputVt[kInputGet], (void*)g_origGet);
        WritePtr(&g_inputVt[kInputSet], (void*)g_origSet);
        for (void** s : g_peekSlots) if (s) WritePtr(s, (void*)g_origPeek);
        g_hooked = false;
    }
    if (g_thread) {
        SetEvent(g_stop);
        WaitForSingleObject(g_thread, 2000);
        CloseHandle(g_thread); CloseHandle(g_stop); CloseHandle(g_change); g_thread = nullptr; g_rawState = 0;
    }
}

// ---------------------------------------------------------------- 4 GB patch
// The flag is read by Windows when the process is created, so a DLL can only set
// it in the file for the NEXT start. Usually it is already set: then no file is touched.
static void CheckLaa() {
    BYTE* b = (BYTE*)GetModuleHandleA(nullptr);
    auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms);
    bool on = (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
    Log("4 GB patch: %s, usable address space %.2f GB", on ? "ACTIVE" : "missing", ms.ullTotalVirtual / 1073741824.0);
    if (on || !g_optLaa) return;

    char exe[MAX_PATH], tmp[MAX_PATH + 16], bak[MAX_PATH + 16];
    if (!GetModuleFileNameA(nullptr, exe, MAX_PATH)) return;
    _snprintf_s(tmp, _TRUNCATE, "%s.4gb.tmp", exe);
    _snprintf_s(bak, _TRUNCATE, "%s.no4gb.bak", exe);
    bool ok = CopyFileA(exe, tmp, FALSE) != 0;
    if (ok) {
        DWORD off = (DWORD)((BYTE*)&nt->FileHeader.Characteristics - b), n = 0;
        WORD disk = 0;
        HANDLE f = CreateFileA(tmp, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        ok = f != INVALID_HANDLE_VALUE;
        if (ok) {
            SetFilePointer(f, off, nullptr, FILE_BEGIN);
            ok = ReadFile(f, &disk, 2, &n, nullptr) && n == 2 && disk == nt->FileHeader.Characteristics;
            disk |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
            if (ok) { SetFilePointer(f, off, nullptr, FILE_BEGIN); ok = WriteFile(f, &disk, 2, &n, nullptr) && n == 2; }
            CloseHandle(f);
        }
    }
    // A running exe cannot be written, but it can be renamed.
    if (ok) ok = MoveFileExA(exe, bak, MOVEFILE_REPLACE_EXISTING) != 0;
    if (ok && !MoveFileExA(tmp, exe, 0)) { MoveFileExA(bak, exe, 0); ok = false; }
    if (!ok) DeleteFileA(tmp);
    Log(ok ? "4 GB patch: exe patched, active from the next start (backup: %s)" : "4 GB patch: could not patch the exe (%s)", ok ? bak : exe);
}

// ---------------------------------------------------------------- borderless window
// The engine can already do this (-noborder + a windowed video mode of desktop size),
// there is just no menu entry for it. Alt+Tab then no longer resets the graphics device.
static bool g_optBorderless = true, g_optExit = true;

static void* g_engineServer; static char g_testCmd[600];   // tests: FRANKPATCH_TESTCMD runs once, some frames after the menu is up

static void GoBorderless(void* engineServer) {
    void** vt = engineServer ? *(void***)engineServer : nullptr;
    HMODULE eng = GetModuleHandleA("engine.dll"), t0 = GetModuleHandleA("tier0.dll");
    auto getCmd = t0 ? (void*(*)())GetProcAddress(t0, "CommandLine_Tier0") : nullptr;
    void* cmd = getCmd ? getCmd() : nullptr;
    if (!vt || !cmd || !Inside(eng, vt[2]) || !Inside(eng, vt[36])) { Log("ERROR: borderless window not available"); return; }
    if (((bool(__fastcall*)(void*, void*))vt[2])(engineServer, nullptr)) return;            // IsDedicatedServer
    void** cv = *(void***)cmd;
    ((void(__fastcall*)(void*, void*, const char*, const char*))cv[5])(cmd, nullptr, "-noborder", "");   // AppendParm
    char line[96];
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    _snprintf_s(line, _TRUNCATE, "mat_setvideomode %d %d 1\n", w, h);
    ((void(__fastcall*)(void*, void*, const char*))vt[36])(engineServer, nullptr, line);     // ServerCommand
    Log("Borderless window: ON (%dx%d)", w, h);
    // The game itself starts in exclusive full screen; switching away in those first seconds loses the
    // graphics device for good (black picture). Its own setting makes the next start windowed at once.
    HKEY k; DWORD one = 1, v = 0, n = sizeof v;
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Source\\p3\\Settings", 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k)) {
        if (!RegQueryValueExA(k, "ScreenWindowed", nullptr, nullptr, (BYTE*)&v, &n) && v == 0) {
            DWORD ww = (DWORD)w, hh = (DWORD)h;
            RegSetValueExA(k, "ScreenWidth", 0, REG_DWORD, (BYTE*)&ww, 4); RegSetValueExA(k, "ScreenHeight", 0, REG_DWORD, (BYTE*)&hh, 4);
            if (!RegSetValueExA(k, "ScreenWindowed", 0, REG_DWORD, (BYTE*)&one, 4)) Log("Borderless window: the game will start windowed from the next time");
        }
        RegCloseKey(k);
    }
}

// When the game already started windowed, the command above changes nothing and the frame would stay.
static void RemoveFrame() {
    static DWORD next; static int tries;
    if (tries >= 20 || GetTickCount() < next) return;
    next = GetTickCount() + 500; ++tries;
    HWND h = FindWindowA("Valve001", nullptr); DWORD pid = 0;
    if (h) GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || IsIconic(h)) return;
    LONG st = GetWindowLongA(h, GWL_STYLE); RECT r; GetClientRect(h, &r);
    int w = GetSystemMetrics(SM_CXSCREEN), hh = GetSystemMetrics(SM_CYSCREEN);
    if ((st & WS_CAPTION) != WS_CAPTION) return;
    SetWindowLongA(h, GWL_STYLE, (st & ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) | WS_POPUP);
    SetWindowPos(h, nullptr, 0, 0, w, hh, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
    Log("Borderless window: frame removed (was %ldx%ld)", r.right, r.bottom);
}

// ---------------------------------------------------------------- clean exit
// 1. Client.dll gives the "imgui_font" texture a regenerator object whose code lives in
//    Client.dll and never takes it back. materialsystem.dll releases it during its own
//    shutdown, when Client.dll is already gone -> crash. Take it back in time.
static void DetachFontRegenerator() {
    HMODULE ms = GetModuleHandleA("materialsystem.dll"), cl = GetModuleHandleA("client.dll");
    void* mat = Interface(ms, "VMaterialSystem079");
    if (!mat || !cl) { Log("Exit fix: client or material system already gone"); return; }
    void** vt = *(void***)mat;
    if (!Inside(ms, vt[76])) return;
    void* tex = ((void*(__fastcall*)(void*, void*, const char*, const char*, bool, int))vt[76])   // FindTexture
        (mat, nullptr, "imgui_font", "Other textures", false, 0);
    if (!tex) return;
    void* set = (*(void***)tex)[12];                                                             // SetTextureRegenerator
    static const BYTE sig[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x4E, 0x48 };                            // regenerator is at +0x48
    if (!Inside(ms, set) || memcmp(set, sig, sizeof sig)) { Log("Exit fix: unexpected game version"); return; }
    void** regen = *(void***)((BYTE*)tex + 0x48);
    if (!regen || !Inside(cl, *(void**)regen)) { Log("Exit fix: nothing to detach"); return; }
    ((void(__fastcall*)(void*, void*, void*))set)(tex, nullptr, nullptr);
    Log("Exit fix: font texture detached");
}

// 1b. When quitting from a map, a VideoPanel is still playing. The engine deletes it only after
//     Client.dll has dropped its material system pointer, so its cleanup calls through null.
//     Stop every playing panel right before the client shuts down, while everything still works.
//     (The guard in HookVideoStop is only a safety net.)
static void** g_clientMaterials;
static void* g_panels[64]; static int g_panelCount;                // live panels that have started a video
static void(__fastcall* g_origVideoStop)(void*, void*);
static void(__fastcall* g_origShutdown)(void*, void*);

// Client.dll calls this at the start of every playback, when a video ends, and from the destructor.
static void __fastcall HookVideoStop(void* self, void* edx) {
    static const BYTE dtor[] = { 0xF6, 0x45, 0x08, 0x01 };         // test [ebp+8],1 : "delete this" flag
    bool dying = !memcmp((BYTE*)_ReturnAddress() + 7, dtor, sizeof dtor);
    int i = 0; while (i < g_panelCount && g_panels[i] != self) ++i;
    if (dying) { if (i < g_panelCount) g_panels[i] = g_panels[--g_panelCount]; }
    else if (i == g_panelCount && i < 64) g_panels[g_panelCount++] = self;
    if (!*g_clientMaterials) { Log("Exit fix: late video panel cleanup skipped"); return; }
    g_origVideoStop(self, edx);
}

static void __fastcall HookShutdown(void* self, void* edx) {
    int n = g_panelCount;
    for (int i = 0; i < n; ++i) g_origVideoStop(g_panels[i], nullptr);   // does nothing if already stopped
    Log("Exit fix: %d video panel(s) checked before client shutdown", n);
    g_origShutdown(self, edx);
}

static void InstallVideoFix() {
    HMODULE cl = GetModuleHandleA("client.dll");
    if (g_origVideoStop || !cl) return;
    //  push ebp / mov ebp,esp / push ecx / push esi / mov esi,ecx / mov eax,0FFFFh / push edi / lea edi,[esi+..] / mov byte [esi+..],0 / cmp [esi+..],ax
    static const char pat[] = "\x55\x8B\xEC\x51\x56\x8B\xF1\xB8\xFF\xFF\x00\x00\x57\x8D\xBE????\xC6\x86????\x00\x66\x39\x86";
    static const char msk[] = "xxxxxxxxxxxxxxx????xx????xxxx";
    BYTE* b = (BYTE*)cl; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    BYTE *hit = nullptr, *p = b + sec->VirtualAddress, *end = p + sec->Misc.VirtualSize - 64; int hits = 0;
    for (; p < end; ++p) {
        int i = 0; while (msk[i] && (msk[i] == '?' || p[i] == (BYTE)pat[i])) ++i;
        if (!msk[i]) { hit = p; ++hits; }
    }
    static const BYTE use[] = { 0x53, 0x8B, 0x01, 0xFF, 0x90 };          // push ebx / mov eax,[ecx] / call [eax+..]
    if (hits != 1 || hit[0x2C] != 0x8B || hit[0x2D] != 0x0D || memcmp(hit + 0x32, use, sizeof use)) {
        Log("Exit fix: video panel code not recognised (%d), skipped", hits); return;
    }
    void* client = Interface(cl, "VClient015");
    void** cvt = client ? *(void***)client : nullptr;
    if (!cvt || !Inside(cl, cvt[2])) { Log("Exit fix: client interface not found, skipped"); return; }
    g_clientMaterials = *(void***)(hit + 0x2E);
    BYTE* t = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!t || !VirtualProtect(hit, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(t, hit, 5); t[5] = 0xE9; *(int*)(t + 6) = (int)(hit + 5 - (t + 10));
    g_origVideoStop = (void(__fastcall*)(void*, void*))t;
    hit[0] = 0xE9; *(int*)(hit + 1) = (int)((BYTE*)HookVideoStop - (hit + 5));
    VirtualProtect(hit, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), hit, 5);
    g_origShutdown = (void(__fastcall*)(void*, void*))cvt[2];      // IBaseClientDLL::Shutdown
    WritePtr(&cvt[2], (void*)HookShutdown);
    HMODULE pin;   // the client now jumps into this DLL, so it must stay loaded
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)HookVideoStop, &pin);
    Log("Exit fix: video panel guard ON");
}

// 2. ExitProcess kills all other threads first and then runs Client.dll's static
//    destructors, which wait forever for a material system lock held by a killed thread.
//    By then the engine has shut down and saved everything, so end the process directly.
static void WINAPI HookExit(UINT code) {
    Log("Exit fix: process ended (code %u)", code);
    TerminateProcess(GetCurrentProcess(), code);
}

static void InstallExitFix() {
    HMODULE pin;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)HookExit, &pin);
    static const char* mods[] = { nullptr, "launcher.dll", "engine.dll", "client.dll" };
    int n = 0;
    for (auto m : mods)
        if (void** s = FindImport(GetModuleHandleA(m), "KERNEL32.dll", "ExitProcess")) { WritePtr(s, (void*)HookExit); ++n; }
    Log("Exit fix: %d exit points", n);
}

// ---------------------------------------------------------------- frame rate fixes
static bool g_optMenuScan = true; static int g_optVideoFps = 30;

static BYTE* FindCode(HMODULE m, const char* pat, const char* msk, int* hits) {
    BYTE* b = (BYTE*)m; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    BYTE *hit = nullptr, *p = b + sec->VirtualAddress, *end = p + sec->Misc.VirtualSize - 256; *hits = 0;
    for (; p < end; ++p) {
        int i = 0; while (msk[i] && (msk[i] == '?' || p[i] == (BYTE)pat[i])) ++i;
        if (!msk[i]) { hit = p; ++*hits; }
    }
    return hit;
}

// 1. Client.dll walks the complete menu panel tree in every frame and formats every panel's
//    name with printf, only to find "LoadLevelDialog" and keep it hidden off the screen.
//    Search once, remember the panel through the game's own safe handle, and then only repeat
//    the hiding. If the handle dies, search again (without the string formatting).
typedef int(__fastcall* PanelCountFn)(void*, void*, unsigned);
typedef unsigned(__fastcall* PanelChildFn)(void*, void*, unsigned, int);
typedef const char*(__fastcall* PanelNameFn)(void*, void*, unsigned);
typedef void(__fastcall* PanelPosFn)(void*, void*, unsigned, int, int);
typedef void(__fastcall* PanelFlagFn)(void*, void*, unsigned, bool);
typedef unsigned(__fastcall* HandleFn)(void*, void*, unsigned);
static void **g_ipanel, **g_ivgui; static void* (*g_engineVgui)(); static void(__cdecl* g_origHide)(const char*);

static unsigned FindPanel(void* ip, void** vt, unsigned panel, const char* name, int depth) {
    int n = ((PanelCountFn)vt[17])(ip, nullptr, panel);
    for (int i = 0; i < n && depth < 64; ++i) {
        unsigned c = ((PanelChildFn)vt[18])(ip, nullptr, panel, i);
        const char* s = ((PanelNameFn)vt[35])(ip, nullptr, c);
        if (s && !_stricmp(s, name)) return c;
        if (unsigned r = FindPanel(ip, vt, c, name, depth + 1)) return r;
    }
    return 0;
}

static void __cdecl HookHide(const char* name) {
    static unsigned handle = 0xFFFFFFFF;
    void *ev = g_engineVgui(), *ip = *g_ipanel, *iv = *g_ivgui;
    if (!ev || !ip || !iv || AbOff()) { g_origHide(name); return; }
    void **vt = *(void***)ip, **hv = *(void***)iv;
    unsigned panel = handle != 0xFFFFFFFF ? ((HandleFn)hv[16])(iv, nullptr, handle) : 0;           // HandleToPanel
    const char* s = panel ? ((PanelNameFn)vt[35])(ip, nullptr, panel) : nullptr;
    if (!s || _stricmp(s, name)) {
        void* q = ((void*(__fastcall*)(void*, void*))(*(void***)ev)[29])(ev, nullptr);
        if (!q) return;
        unsigned root = ((unsigned(__fastcall*)(void*, void*, int))(*(void***)q)[1])(q, nullptr, 0);
        panel = FindPanel(ip, vt, root, name, 0);
        handle = panel ? ((HandleFn)hv[15])(iv, nullptr, panel) : 0xFFFFFFFF;                      // PanelToHandle
        if (!panel) return;
    }
    ((PanelPosFn)vt[2])(ip, nullptr, panel, -99999, -99999);      // exactly what the original does once it found it
    ((PanelFlagFn)vt[14])(ip, nullptr, panel, false);
    ((PanelFlagFn)vt[56])(ip, nullptr, panel, false);
}

static void InstallMenuScanFix() {
    HMODULE cl = GetModuleHandleA("client.dll"); int hits = 0;
    if (g_origHide || !cl) return;
    // push ebp / mov ebp,esp / sub esp,14h / call EngineVGui / mov ecx,eax / mov edx,[eax] / call [edx+74h] / test eax,eax / je
    BYTE* f = FindCode(cl, "\x55\x8B\xEC\x83\xEC\x14\xE8????\x8B\xC8\x8B\x10\xFF\x52\x74\x85\xC0\x0F\x84", "xxxxxxx????xxxxxxxxxxx", &hits);
    static const BYTE hide[] = { 0x68, 0x61, 0x79, 0xFE, 0xFF, 0x68, 0x61, 0x79, 0xFE, 0xFF };   // push -99999 twice
    if (hits != 1 || f[0x39] != 0x8B || f[0x3A] != 0x0D || f[0x120] != 0x8B || f[0x121] != 0x0D || memcmp(f + 0x134, hide, sizeof hide)) { Log("Menu scan fix: code not recognised (%d), skipped", hits); return; }
    BYTE* t = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); DWORD old;
    if (!t || !VirtualProtect(f, 6, PAGE_EXECUTE_READWRITE, &old)) return;
    g_engineVgui = (void*(*)())(f + 11 + *(int*)(f + 7));
    g_ipanel = *(void***)(f + 0x3B); g_ivgui = *(void***)(f + 0x122);
    memcpy(t, f, 6); t[6] = 0xE9; *(int*)(t + 7) = (int)(f + 6 - (t + 11));
    g_origHide = (void(__cdecl*)(const char*))t;
    *(int*)(f + 1) = (int)((BYTE*)HookHide - (f + 5)); f[0] = 0xE9; f[5] = 0x90;
    VirtualProtect(f, 6, old, &old); FlushInstructionCache(GetCurrentProcess(), f, 6);
    Log("Menu scan fix: ON");
}

// 2. valve_bink.dll decodes and uploads all video textures in every GAME frame, even when the
//    next VIDEO frame is not due yet. Only let it work when a new frame is due, at most
//    VideoMaxFps times a second (it catches up with the sound by skipping frames itself).
typedef bool(__fastcall* BikUpdateFn)(void*, void*, unsigned short);
static BikUpdateFn g_origBik; static int(WINAPI *g_binkWait)(void*), (WINAPI *g_binkSkip)(void*), (WINAPI *g_binkDo)(void*); static void(WINAPI* g_binkNext)(void*);
static uint32_t g_bikDone, g_bikSkipped; static bool g_optVideoLock = true;

// The panel that plays videos on the screen (cutscenes, logos) calls the update from its Paint:
// test al,al / sete al / test al,al / je / mov byte [ebx+287h],1. Videos on objects in the
// world come from elsewhere and must not slow the game down.
static bool FromVideoPanel(const BYTE* r) {
    static const BYTE a[] = { 0x84, 0xC0, 0x0F, 0x94, 0xC0, 0x84, 0xC0, 0x74 }, b[] = { 0xC6, 0x83, 0x87, 0x02, 0x00, 0x00, 0x01 };
    return !memcmp(r, a, sizeof a) && !memcmp(r + 9, b, sizeof b);
}

// While such a video plays, the whole game runs at the video's own frame rate: one game frame
// for each video frame. Never waits longer than one video frame (a paused video is never due).
// Returns true when the next video frame is due.
static bool WaitForVideoFrame(const uint32_t* bink, double lastT) {
    uint32_t num = bink[5], den = bink[6];                         // BINK: FrameRate, FrameRateDiv
    double period = num && den ? 1000.0 * den / num : 0;
    if (period < 8 || period > 100) return false;
    static const void* logged;
    if (logged != bink) { logged = bink; Log("Video lock: %ux%u at %.2f fps", bink[0], bink[1], 1000 / period); }
    timeBeginPeriod(1);
    bool due;
    while (!(due = !g_binkWait((void*)bink)) && Now() - lastT < period + 3) Sleep(1);
    timeEndPeriod(1);
    return due;
}

static bool __fastcall HookBik(void* self, void* edx, unsigned short h) {
    static struct { void* bink; double t; } last[16];
    if (h == 0xFFFF || AbOff()) return g_origBik(self, edx, h);
    void* mat = *(void**)(*(BYTE**)((BYTE*)self + 8) + h * 8);
    void* bink = mat ? *(void**)((BYTE*)mat + 0x10) : nullptr;
    auto& l = last[h & 15]; double t = Now();
    if (bink && g_optVideoLock && FromVideoPanel((const BYTE*)_ReturnAddress())) {
        // The original shows a frame in one pass and only steps to the next one in another pass, so
        // the game would draw twice for each video frame. Step here, then let it decode and show.
        const volatile uint32_t* v = (const volatile uint32_t*)bink;   // [2] number of frames, [3] current frame
        static void* shownBink; static uint32_t shown;                 // the frame that is decoded and on the screen
        if (l.bink == bink && shownBink == bink && shown == v[3] && WaitForVideoFrame((const uint32_t*)bink, l.t) && v[3] < v[2]) {
            for (int i = 0; i < 30 && v[3] + 1 < v[2] && g_binkSkip(bink); ++i) { g_binkNext(bink); g_binkDo(bink); }   // late: catch up with the sound
            g_binkNext(bink);
        }
        shownBink = bink; shown = v[3];
        l.bink = bink; l.t = Now(); ++g_bikDone;
        if (g_profile) {                                           // diagnostics: real rate and position of the playback
            static double t0; static uint32_t n, f0; const uint32_t* b = (const uint32_t*)bink;
            if (!n || l.t - t0 > 5000 || b[3] < f0) { if (n) Log("Video lock: %u game frames, %d video frames in %.2f s", n, (int)(b[3] - f0), (l.t - t0) / 1000); t0 = l.t; n = 0; f0 = b[3]; }
            ++n;
        }
        return g_origBik(self, edx, h);
    }
    if (g_optVideoFps > 0 && bink && l.bink == bink && t - l.t < 100 && (t - l.t < 1000.0 / g_optVideoFps - 8 || g_binkWait(bink))) { ++g_bikSkipped; return true; }
    l.bink = bink; l.t = t; ++g_bikDone;
    return g_origBik(self, edx, h);
}

static void InstallBikFix() {
    HMODULE vb = GetModuleHandleA("valve_bink.dll"), bk = GetModuleHandleA("binkw32.dll");
    if (g_origBik || !vb || !bk || (g_optVideoFps <= 0 && !g_optVideoLock)) return;
    g_binkWait = (int(WINAPI*)(void*))GetProcAddress(bk, "_BinkWait@4");
    g_binkSkip = (int(WINAPI*)(void*))GetProcAddress(bk, "_BinkShouldSkip@4");
    g_binkDo = (int(WINAPI*)(void*))GetProcAddress(bk, "_BinkDoFrame@4");
    g_binkNext = (void(WINAPI*)(void*))GetProcAddress(bk, "_BinkNextFrame@4");
    if (!g_binkSkip || !g_binkDo || !g_binkNext) g_optVideoLock = false;
    int hits = 0;
    // CBik::Update: mov ax,[esp+4] / cmp ax,0FFFFh / jne / xor al,al / ret 4 / mov ecx,[ecx+8] / movzx eax,ax / lea eax,[ecx+eax*8] / mov ecx,[eax] / call / ret 4
    BYTE* f = FindCode(vb, "\x66\x8B\x44\x24\x04\x66\x3D\xFF\xFF\x75\x05\x32\xC0\xC2\x04\x00\x8B\x49\x08\x0F\xB7\xC0\x8D\x04\xC1\x8B\x08\xE8????\xC2\x04\x00",
                       "xxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxx", &hits);
    BYTE* u = hits == 1 ? f + 32 + *(int*)(f + 28) : nullptr;      // the per-video update it calls
    static const BYTE sig[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x10 };  // push esi / mov esi,ecx / mov eax,[esi+10h]
    void** slot = nullptr; int refs = 0;
    if (u && Inside(vb, u) && !memcmp(u, sig, sizeof sig)) {       // its only reference is the interface's vtable
        BYTE* b = (BYTE*)vb; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
        auto sec = IMAGE_FIRST_SECTION(nt) + 1;
        for (void** q = (void**)(b + sec->VirtualAddress), **e = q + sec->Misc.VirtualSize / 4; q < e; ++q) if (*q == f) { slot = q; ++refs; }
    }
    if (!g_binkWait || refs != 1) { Log("Video fix: code not recognised (%d/%d), skipped", hits, refs); return; }
    if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
    g_origBik = (BikUpdateFn)f; WritePtr(slot, (void*)HookBik);
    Log("Video fix: ON (max %d fps, lock to the video: %s)", g_optVideoFps, g_optVideoLock ? "ON" : "OFF");
}

static void PinSelf() {
    HMODULE pin; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)PinSelf, &pin);
}

static void InstallFpsFixes() {
    if (g_optMenuScan) InstallMenuScanFix();
    InstallBikFix();
    if (g_origHide || g_origBik) PinSelf();
}

// ---------------------------------------------------------------- dynamic shadows
// The game renders moving shadows for characters and objects, but half of the maps project them
// straight down (hidden under the character), only 75 units far, or almost transparent. Read the
// map's own sun and shadow settings and repeat them as console commands with better values.
static bool g_optShadows = true; static char g_shadowCmd[200]; static int g_shadowStep; static DWORD g_shadowNext;

static bool EntKey(const char* b, const char* e, const char* key, char* out, size_t n) {
    char k[64]; int kl = _snprintf_s(k, _TRUNCATE, "\"%s\" \"", key);
    for (const char* p = b; p + kl < e; ++p) if (!memcmp(p, k, kl)) {
        p += kl; size_t i = 0; while (p < e && *p != '"' && i + 1 < n) out[i++] = *p++;
        out[i] = 0; return true;
    }
    return false;
}

static void PrepareShadows(const char* map) {
    g_shadowCmd[0] = 0; g_shadowStep = 0; g_shadowNext = 0;
    if (!g_optShadows || !map || !_stricmp(map, "main_menu") || strpbrk(map, ":%")) return;
    char path[MAX_PATH + 64]; _snprintf_s(path, _TRUNCATE, "%s\\..\\maps\\%s.bsp", g_dir, map);
    FILE* f = _fsopen(path, "rb", _SH_DENYNO); if (!f) return;
    int h[4] = {}; char* t = nullptr; size_t n = 0;                // "VBSP", version, entity lump offset, length
    if (fread(h, 4, 4, f) == 4 && h[0] == 0x50534256 && h[2] > 0 && h[3] > 0 && h[3] < 64 << 20 && !fseek(f, h[2], SEEK_SET) && (t = (char*)malloc(h[3]))) n = fread(t, 1, h[3], f);
    fclose(f);
    bool tilted = false, off = false; float yaw = 30, elev = 55; int c[3] = { 128, 128, 128 }; char v[64], cls[64];
    for (char *b = t, *end = t + n; b && b < end;) {
        char* e = (char*)memchr(b, '}', end - b); if (!e) break;
        if (EntKey(b, e, "classname", cls, sizeof cls)) {
            float a[3] = {};
            if (!strcmp(cls, "shadow_control")) {
                if (EntKey(b, e, "angles", v, sizeof v) && sscanf_s(v, "%f %f %f", &a[0], &a[1], &a[2]) == 3 && a[0] > 25 && a[0] < 85) tilted = true;
                if (EntKey(b, e, "color", v, sizeof v)) sscanf_s(v, "%d %d %d", &c[0], &c[1], &c[2]);
                if (EntKey(b, e, "disableallshadows", v, sizeof v) && v[0] == '1') off = true;
            } else if (!strcmp(cls, "light_environment")) {
                if (EntKey(b, e, "angles", v, sizeof v) && sscanf_s(v, "%f %f %f", &a[0], &a[1], &a[2]) == 3) yaw = a[1];
                if (EntKey(b, e, "pitch", v, sizeof v)) elev = fabsf((float)atof(v));
            }
        }
        b = e + 1;
    }
    free(t);
    if (off || !n) return;                                         // the map does not want shadows
    if (elev < 50) elev = 50; if (elev > 65) elev = 65;
    const float r = 3.14159265f / 180; char dir[80] = "";
    if (!tilted) _snprintf_s(dir, _TRUNCATE, "r_shadowdir %.3f %.3f %.3f;", cosf(elev * r) * cosf(yaw * r), cosf(elev * r) * sinf(yaw * r), -sinf(elev * r));
    for (int& x : c) x = x > 100 ? 100 : x < 0 ? 0 : x;
    _snprintf_s(g_shadowCmd, _TRUNCATE, "%sr_shadowdist 200;r_shadowcolor %d %d %d\n", dir, c[0], c[1], c[2]);
    Log("Shadows: %.*s", (int)strlen(g_shadowCmd) - 1, g_shadowCmd);
}

// The map sends its own values when it starts, so repeat ours a few times after loading.
static void RunShadows(void* server) {
    static const DWORD wait[] = { 500, 1500, 3000, 5000 };
    if (!g_shadowCmd[0] || !server || g_shadowStep > 4) return;
    DWORD t = GetTickCount();
    if (g_shadowStep && (int)(t - g_shadowNext) < 0) return;
    if (g_shadowStep) ((void(__fastcall*)(void*, void*, const char*))(*(void***)server)[36])(server, nullptr, g_shadowCmd);
    g_shadowNext = t + (g_shadowStep < 4 ? wait[g_shadowStep] : 0); ++g_shadowStep;
}

// ---------------------------------------------------------------- coat
// The game contains collision between the player's coat bones and legs (C_P3_Player::
// FixPlayerCoatBones), but it is switched off by a cheat variable. The bones are only looked up
// while a model loads, so the variable cannot simply be set later: remove both checks instead.
static bool g_optCoat = true; static int g_coatRadius = 150;

//
// The original also pushes a bone towards the nearest side of the leg. When the leg has already
// passed the cloth (fast turns, running) that is the inner side, so the leg stays outside. This
// version always pushes outwards: front panels to the front, side panels to the side, back panels
// to the back, until they are in front of the leg.
struct CoatBone { const char* name; float radius; int index, parent; };
struct CoatLeg { const char* name; int index; float a[3], b[3], radius; BYTE color[4]; };      // capsule in the leg bone's space
static CoatBone* g_coatBones; static CoatLeg* g_coatLegs;

struct V3 { float x, y, z; };
static V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static V3 operator*(V3 a, float f) { return { a.x * f, a.y * f, a.z * f }; }
static float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static bool Norm(V3& a) { float l = sqrtf(Dot(a, a)); if (!(l > 0.01f)) return false; a = a * (1 / l); return true; }
static V3 BonePos(const float* m) { return { m[3], m[7], m[11] }; }
static V3 BonePoint(const float* m, const float* v) {
    return { m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3], m[4] * v[0] + m[5] * v[1] + m[6] * v[2] + m[7], m[8] * v[0] + m[9] * v[1] + m[10] * v[2] + m[11] };
}

// How far must p move along dir to get in front of the capsule a-b with radius r? Fades to 0 when
// the leg is beside the path, so that nothing jumps.
static float PushOut(V3 p, V3 dir, V3 a, V3 b, float r) {
    const float fade = 4;
    V3 d = b - a, ap = a - p; float ds = Dot(d, dir), as = Dot(ap, dir);
    if (as + r <= 0 && as + ds + r <= 0) return 0;       // already in front of the leg
    V3 dp = d - dir * ds, app = ap - dir * as; float dd = Dot(dp, dp), best = 0;
    float u = dd > 0.01f ? -Dot(app, dp) / dd : 0; u = u < 0 ? 0 : u > 1 ? 1 : u;
    const float us[3] = { u, 0, 1 };
    for (float k : us) {
        V3 c = app + dp * k; float dist = Dot(c, c), t = as + ds * k;
        if (dist >= (r + fade) * (r + fade)) continue;
        dist = sqrtf(dist);
        if (dist < r) t += sqrtf(r * r - dist * dist); else t *= 1 - (dist - r) / fade;
        if (t > best) best = t;
    }
    return best;
}

static void FixCoat(float* bones) {
    enum { kBones = 36, kLegs = 6 };
    // first table row and length of each chain, and its direction: right part, front part
    static const struct { int first, count; float side, front; } chains[] = {
        { 0, 7, 0.45f, -0.9f }, { 7, 5, 1, 0 }, { 12, 7, -0.45f, -0.9f }, { 19, 6, 0.45f, 0.9f }, { 25, 5, -1, 0 }, { 30, 6, -0.45f, 0.9f } };
    if (!bones) return;
    CoatBone* t = g_coatBones; V3 pos[kBones], a[kLegs], b[kLegs];
    for (int i = 0; i < kBones; ++i) if (t[i].index <= 0 || t[i].index >= 128) return;        // another outfit, no coat
    for (int i = 0; i < kLegs; ++i) if (g_coatLegs[i].index <= 0 || g_coatLegs[i].index >= 128) return;
    for (int i = 0; i < kBones; ++i) pos[i] = BonePos(bones + 12 * t[i].index);
    for (int i = 0; i < kLegs; ++i) { const float* m = bones + 12 * g_coatLegs[i].index; a[i] = BonePoint(m, g_coatLegs[i].a); b[i] = BonePoint(m, g_coatLegs[i].b); }
    // the hips' own axes, from the top of the coat: right = side panels, front = front minus back panels
    V3 right = pos[7] - pos[25], front = pos[19] + pos[30] - pos[0] - pos[12];
    if (!Norm(right)) return;
    front = front - right * Dot(front, right);
    if (!Norm(front)) return;
    // The cloth is stretched between the panels, so points between the bones are tested as well,
    // on rows from the hips to the hem. bindY: height of the bones in the model's rest pose.
    static const float bindY[6][7] = {
        { 40.4f, 37.4f, 34.4f, 26.2f, 21.4f, 16.5f, 11.0f }, { 41.1f, 38.3f, 28.0f, 22.9f, 17.8f }, { 40.4f, 37.4f, 34.4f, 26.2f, 21.4f, 16.5f, 11.0f },
        { 41.8f, 39.1f, 28.4f, 23.4f, 18.2f, 10.6f }, { 41.1f, 38.3f, 28.0f, 22.9f, 17.8f }, { 41.8f, 39.1f, 28.4f, 23.4f, 18.2f, 10.6f } };
    static const int seams[5][2] = { { 0, 2 }, { 0, 1 }, { 1, 3 }, { 2, 4 }, { 4, 5 } };          // back-back, back-side, side-front; the front is open
    enum { kRows = 11 };
    float scale = g_coatRadius / 100.0f, push[kBones] = {}, rad[6][kRows], w[6][kRows]; V3 dirs[6], pt[6][kRows]; int lo[6][kRows];
    for (int c = 0; c < 6; ++c) {
        dirs[c] = right * chains[c].side + front * chains[c].front; if (!Norm(dirs[c])) return;
        int f = chains[c].first, n = chains[c].count;
        for (int r = 0; r < kRows; ++r) {
            float y = 40.4f - r * 2.94f; int k = 0; while (k < n - 2 && y < bindY[c][k + 1]) ++k;
            float t01 = (bindY[c][k] - y) / (bindY[c][k] - bindY[c][k + 1]); if (t01 < 0) t01 = 0;    // >1: hem below the last side bone
            lo[c][r] = f + k; w[c][r] = t01; pt[c][r] = pos[f + k] + (pos[f + k + 1] - pos[f + k]) * t01;
            float q = t01 > 1 ? 1 : t01; rad[c][r] = (t[f + k].radius * (1 - q) + t[f + k + 1].radius * q) * scale; if (r < 5 && rad[c][r] < 1.4f * scale) rad[c][r] = 1.4f * scale;      // thin spots at the hip
        }
    }
    auto need = [&](V3 p, V3 dir, float r) { float m = 0; for (int l = 0; l < kLegs; ++l) { float x = PushOut(p, dir, a[l], b[l], g_coatLegs[l].radius + r); if (x > m) m = x; } return m; };
    auto give = [&](int c, int r, float x) {
        float q = w[c][r] > 1 ? 1 : w[c][r], u0 = 2 * (1 - q), u1 = 2 * q; int k = lo[c][r];
        u0 = x * (u0 > 1 ? 1 : u0); u1 = x * (u1 > 1 ? 1 : u1);
        if (u0 > push[k]) push[k] = u0;
        if (u1 > push[k + 1]) push[k + 1] = u1;
    };
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < 6; ++c) give(c, r, need(pt[c][r], dirs[c], rad[c][r]));
        for (auto& s : seams) for (int m = 1; m <= 3; ++m) {
            float q = m * 0.25f; int c0 = s[0], c1 = s[1]; V3 dir = dirs[c0] * (1 - q) + dirs[c1] * q; if (!Norm(dir)) continue;
            float x = need(pt[c0][r] * (1 - q) + pt[c1][r] * q, dir, rad[c0][r] * (1 - q) + rad[c1][r] * q);
            give(c0, r, x * (m == 3 ? 0.6f : 1)); give(c1, r, x * (m == 1 ? 0.6f : 1));
        }
    }
    for (int c = 0; c < 6; ++c) {
        float* p = push + chains[c].first; int n = chains[c].count;
        for (int i = 1; i < n; ++i) if (p[i] < p[i - 1] * 0.7f) p[i] = p[i - 1] * 0.7f;      // the cloth hangs together
        for (int i = n - 1; i > 0; --i) if (p[i - 1] < p[i] * 0.5f) p[i - 1] = p[i] * 0.5f;
        for (int i = 0; i < n; ++i) {
            float x = p[i] > 30 ? 30 : p[i]; if (!(x > 0)) continue;
            int k = chains[c].first + i; float* m = bones + 12 * t[k].index; V3 q = pos[k] + dirs[c] * x;
            m[3] = q.x; m[7] = q.y; m[11] = q.z;
        }
    }
}

static void __fastcall HookCoat(void*, void*, float* bones, void*) {
    static int n; static LONGLONG sum; LARGE_INTEGER a, b, f;
    if (n >= 1000) { FixCoat(bones); return; }
    QueryPerformanceCounter(&a); FixCoat(bones); QueryPerformanceCounter(&b); sum += b.QuadPart - a.QuadPart;
    if (++n == 1000) { QueryPerformanceFrequency(&f); Log("Coat fix: %.1f us per call", sum * 1e6 / f.QuadPart / n); }
}

static void InstallCoatFix() {
    static bool done; HMODULE cl = GetModuleHandleA("client.dll"); int h1 = 0, h2 = 0; DWORD old;
    if (done || !cl) return;
    done = true;
    // FixPlayerCoatBones: mov ebx,[ebp+8] / test ebx,ebx / je / mov eax,[cvar] / cmp [eax+30h],0 / je / push edi / push 1800h
    BYTE* a = FindCode(cl, "\x8B\x5D\x08\x85\xDB\x0F\x84????\xA1????\x83\x78\x30\x00\x0F\x84????\x57\x68\x00\x18\x00\x00", "xxxxxxx????x????xxxxxx????xxxxxx", &h1);
    // bone lookup when a model loads: mov edx,[cvar] / cmp [edx+30h],0 / je / xor esi,esi
    BYTE* c = FindCode(cl, "\x8B\x15????\x83\x7A\x30\x00\x74\x76\x33\xF6", "xx????xxxxxxxx", &h2);
    static const BYTE entry[] = { 0x55, 0x8B, 0xEC, 0xB8, 0x74, 0x18, 0x00, 0x00 };
    BYTE* f = h1 == 1 ? a - 0x2A : nullptr;
    bool ok = f && h2 == 1 && !memcmp(f, entry, sizeof entry) && *(DWORD*)(a + 12) == *(DWORD*)(c + 2) && c[0x32] == 0xBE && c[0x13] == 0xFF && c[0x14] == 0xB6;
    if (ok) {
        g_coatBones = (CoatBone*)(*(DWORD*)(c + 0x33) - 12);       // mov esi, table + 0Ch
        g_coatLegs = (CoatLeg*)*(DWORD*)(c + 0x15);                // push [esi + table]
        ok = Inside(cl, g_coatBones) && Inside(cl, g_coatLegs) && (BYTE*)(g_coatLegs + 6) <= (BYTE*)g_coatBones;
        for (int i = 0; ok && i < 36; ++i) ok = Inside(cl, (void*)g_coatBones[i].name) && !strncmp(g_coatBones[i].name, "Coat", 4);
        ok = ok && !strcmp(g_coatBones[7].name, "CoatS_R1") && !strcmp(g_coatBones[25].name, "CoatS_L1") && !strcmp(g_coatBones[19].name, "CoatF_R1") && !strcmp(g_coatBones[30].name, "CoatF_L1") && !strcmp(g_coatLegs[0].name, "bip_hip_R");
    }
    if (!ok) { Log("Coat fix: code not recognised (%d/%d), skipped", h1, h2); return; }
    // two mistakes in the game's table: a name typed as "CoatS_R2, 0.5f" is never found, and Coat_L5 has radius 0 (Coat_R5: 2)
    for (int i = 0; i < 36; ++i) {
        if (!strcmp(g_coatBones[i].name, "CoatS_R2, 0.5f")) { g_coatBones[i].name = "CoatS_R2"; g_coatBones[i].radius = 0.5f; }
        if (!strcmp(g_coatBones[i].name, "Coat_L5") && g_coatBones[i].radius == 0) g_coatBones[i].radius = 2;
    }
    if (g_coatRadius < 0 || g_coatRadius > 400) g_coatRadius = 150;
    if (!VirtualProtect(c + 10, 2, PAGE_EXECUTE_READWRITE, &old)) return;
    memset(c + 10, 0x90, 2); VirtualProtect(c + 10, 2, old, &old);
    if (!VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    *(int*)(f + 1) = (int)((BYTE*)HookCoat - (f + 5)); f[0] = 0xE9; VirtualProtect(f, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0); PinSelf();
    Log("Coat fix: ON (radius %d%%)", g_coatRadius);
}

// ---------------------------------------------------------------- impact effects at 75%
// Bullets and melee weapons leave smoke, chips, sparks and blood that are bigger than the thing that was hit.
// Their particle systems are shrunk in Client.dll's memory: sizes, speeds and gravity together, so they look the same, only smaller.
typedef void*(__fastcall* FindParticleFn)(void*, void*, const char*);
static BYTE* FindParticle(const char* name) {                                    // a particle system's definition, or null
    static void** manager; static FindParticleFn find; static bool searched; HMODULE cl = GetModuleHandleA("client.dll"); int hits = 0;
    if (!searched && cl) {
        searched = true;
        BYTE* p = FindCode(cl, "\x56\x8B\x74\x24\x08\x85\xF6\x57\x8B\xF9\x75\x07\x5F\x32\xC0\x5E\xC2\x04\x00\xA1\0\0\0\0\x8B\x88\x8C\x00\x00\x00\x56\xE8", "xxxxxxxxxxxxxxxxxxxx????xxxxxxxx", &hits);
        if (hits == 1) { manager = *(void***)(p + 20); find = (FindParticleFn)(p + 36 + *(int*)(p + 32)); }
        else Log("Effect sizes: code not recognised (%d), skipped", hits);
    }
    return manager && *manager ? (BYTE*)find(*(void**)((BYTE*)*manager + 0x8C), nullptr, name) : nullptr;
}

static const float kImpactScale = 0.75f; static const int kDefRadius = 0x1D8;     // member of the definition: default radius
static const char* const kImpactFx[] = {
    "Concrete_Hit_Chunks", "Concrete_Hit_Splash", "Concrete_Hit_Smoke", "Concrete_Hit_Sparks", "Concrete_Hit_Dust", "Surface_Hit_Glow", "Concrete_Hit_Trace",
    "Metal_Hit_Smoke", "Metal_Hit_Glow", "Metal_Hit_Splash", "Metal_Hit_Streaks", "Metal_Hit_Streaks_02", "Metal_Hit_CoreGlow",
    "Dirt_Hit_Dust", "Dust_Hit_Chunks", "Dirt_Hit_Liquid", "Dirt_Hit_SmallDirt", "Dirt_Hit_Core", "Dirt_Hit_Smoke",
    "Water_Hit_Foam", "Water_Hit_Splash", "Water_Hit_Core", "Water_Hit_Wave", "Water_Hit_Streaks", "Water_Hit_Drops",
    "Wood_Hit_Chunks", "Wood_Hit_SmallChunks", "Wood_Hit_Smoke", "Wood_Hit_Dust", "Wood_Hit_Trace",
    "computer_hit_01", "SmallItem_Break_Dust", "Electro_shortcircuit_FX", "Electro_plasm", "Electro_smoke",
    "Glass_Hit_Splash", "Glass_Hit_Trace", "Glass_Small_Chunks", "Glass_Hit_Dust",
    "Foliage_Hit_Chunks", "Foliage_Hit_Slosh", "Foliage_Hit_Cloud", "Foliage_Hit_Dust", "Plastic_Hit_Splash", "Plastic_Hit_Dirt", "Plastic_Hit_Chunks",
    "CarBody_Hit_Paint_Red", "CarBody_Hit_Paint_Blue", "CarBody_Hit_Paint_White", "CarBody_Hit_Glow", "CarBody_Hit_Sparks",
    "Melee_Hit_Bdrops_01", "Melee_Hit_Bdrops_02", "Melee_Hit_Bdrops_03", "Melee_Hit_Blade_bdrops_01", "Melee_Hit_Blade_bdrops_02", "Melee_Hit_Blade_bdrops_04",
    "Melee_Hit_Blade_Bsplash_1", "melee_hit_push_Fx", "Blood_Gibs", "Blood_Splash_Cloud", "Hit_BloodSplash_01_a", "Hit_BloodSplash_01_c", "Player_Forearms_Hit_01" };

static int ShrinkParticle(BYTE* def) {
    HMODULE cl = GetModuleHandleA("client.dll"); int n = 0;
    auto scale = [&](BYTE* at, int count) { for (int i = 0; i < count; ++i) ((float*)at)[i] *= kImpactScale; n += count; };
    for (int o = 0x200; o < 0x2B0; o += 4) {                                       // its lists of operators: { items, allocated, grow, count, items }
        BYTE** items = *(BYTE***)(def + o); int count = *(int*)(def + o + 12);
        if (!items || ((UINT_PTR)items & 3) || (void*)items != *(void**)(def + o + 16) || count < 1 || count > 32 || *(int*)(def + o + 4) < count) continue;
        for (int i = 0; i < count; ++i) {
            BYTE* op = items[i]; if (!op || ((UINT_PTR)op & 3) || !Inside(cl, *(void**)op)) continue;
            BYTE* info = (*(BYTE***)op)[-1]; if (!Inside(cl, info)) continue;      // the class name, from the run-time type information
            BYTE* type = *(BYTE**)(info + 12); if (!Inside(cl, type)) continue;
            const char* c = (const char*)type + 8;
            if (!strcmp(c, ".?AVC_INIT_RandomRadius@@")) scale(op + 0x2C, 2);                                                  // smallest, biggest
            else if (!strcmp(c, ".?AVC_INIT_CreateWithinSphere@@")) { scale(op + 0x2C, 2); scale(op + 0x50, 2); scale(op + 0x64, 6); }      // distance, speed, speed per axis
            else if (!strcmp(c, ".?AVC_OP_BasicMovement@@")) scale(op + 0x2C, 3);                                              // gravity
            else if (!strcmp(c, ".?AVC_OP_RenderSpritesTrail@@")) scale(op + 0x5C, 2);                                         // longest, shortest trail
            else if (!strcmp(c, ".?AVC_INIT_RemapScalar@@") && *(int*)(op + 0x30) == 3) scale(op + 0x3C, 2);   // output field 3: radius
        }
    }
    scale(def + kDefRadius, 1);
    return n;
}

// Called once a second: the game may read its effect files again, so compare with what was written.
static void ShrinkImpacts() {
    const int N = sizeof kImpactFx / sizeof *kImpactFx; static struct { BYTE* def; float radius; } done[N]; static bool off;
    if (off) return;
    __try {
        BYTE* first = FindParticle(kImpactFx[0]);
        if (!first || (first == done[0].def && *(float*)(first + kDefRadius) == done[0].radius)) return;
        int systems = 0, values = 0;
        for (int i = 0; i < N; ++i) {
            BYTE* def = FindParticle(kImpactFx[i]);
            if (!def || (def == done[i].def && *(float*)(def + kDefRadius) == done[i].radius)) continue;
            float r = *(float*)(def + kDefRadius); if (!(r > 0 && r < 1000)) continue;
            values += ShrinkParticle(def); ++systems; done[i].def = def; done[i].radius = *(float*)(def + kDefRadius);
        }
        Log("Impact effects: 75%% of their size (%d effects, %d values)", systems, values);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("Impact effects: unexpected data, stopped"); off = true; }
}

// ---------------------------------------------------------------- bare-hand punches
// A punch goes through the same client code as a bullet: the smoke, sparks and splinters of a bullet
// and the bullet's impact sound are added to the punch sound that the weapon itself plays on every
// surface. For bare hands both are left out; the punch sound and the mark on the surface stay.
static const int kPunchDamage = 0x10000080;                                   // the game calls it DMG_KNUCKLE
typedef void*(__cdecl* ImpactParseFn)(const BYTE*, void*, void*, void*, void*, void*, void*, void*);
typedef void(__cdecl* ImpactFxFn)(void*, void*, void*, int, int, int);
typedef void(__cdecl* ImpactSoundFn)(void*, void*, void*, int);
static ImpactParseFn g_impactParse; static ImpactFxFn g_impactFx; static ImpactSoundFn g_impactSound; static bool g_punch;

static void* __cdecl HookImpactParse(const BYTE* data, void* origin, void* start, void* dir, void* prop, void* material, void* type, void* hitbox) {
    g_punch = *(const int*)(data + 0x50) == kPunchDamage;                     // CEffectData::m_nDamageType
    return g_impactParse(data, origin, start, dir, prop, material, type, hitbox);
}
static void __cdecl HookImpactFx(void* origin, void* trace, void* dir, int material, int scale, int flags) {
    if (!g_punch) g_impactFx(origin, trace, dir, material, scale, flags);
}
static void __cdecl HookImpactSound(void* entity, void* trace, void* origin, int prop) {
    if (!g_punch) g_impactSound(entity, trace, origin, prop);
}

// Hitting a person shows a second effect, "bloodimpact", which the server sends right after it has turned the
// damage type into effect flags. Remember the type there and do not send the effect for bare hands.
typedef void(__cdecl* HitFlagsFn)(void*, int);
typedef void(__cdecl* DispatchFn)(const char*, void*);
static HitFlagsFn g_hitFlags; static DispatchFn g_dispatchBlood; static bool g_punchedPerson;
static void __cdecl HookHitFlags(void* victim, int type) { g_hitFlags(victim, type); g_punchedPerson = (type & ~0x400000) == kPunchDamage; }      // the game ignores the same bit
static void __cdecl HookDispatchBlood(const char* name, void* data) { bool punch = g_punchedPerson; g_punchedPerson = false; if (!punch) g_dispatchBlood(name, data); }

static void InstallPunchPersonFix() {
    static bool done; HMODULE sv = GetModuleHandleA("server.dll"); int h1 = 0, h2 = 0, calls = 0; DWORD old;
    if (done || !sv) return;
    done = true;
    BYTE* f = FindCode(sv, "\x55\x8B\xEC\x56\x8B\x75\x08\x8B\xCE\x8B\x06\xFF\x90????\x85\xC0\x0F\x85????\x8B\x4D\x0C\x8B\xC1\x25\xFF\xFF\xBF\xFF\x3D\x84\x00\x00\x10",
                           "xxxxxxxxxxxxx????xxxx????xxxxxxxxxxxxxxx", &h1);
    BYTE* d = FindCode(sv, "\x8D\x45\xA0\x50\x68????\xC7\x05????\x00\x00\x00\x00\xF3\x0F\x11\x45\xD8\xE8????\x83\xC4\x08", "xxxxx????xx????xxxxxxxxxx????xxx", &h2);
    if (h1 != 1 || h2 != 1 || !Inside(sv, *(void**)(d + 5)) || strcmp(*(char**)(d + 5), "bloodimpact")) { Log("Punch effects on people: code not recognised (%d %d), skipped", h1, h2); return; }
    auto redirect = [&](BYTE* call, void* to) { if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return; *(int*)(call + 1) = (int)((BYTE*)to - (call + 5)); VirtualProtect(call, 5, old, &old); };
    g_hitFlags = (HitFlagsFn)f; g_dispatchBlood = (DispatchFn)(d + 29 + *(int*)(d + 25));
    BYTE* b = (BYTE*)sv; auto sec = IMAGE_FIRST_SECTION((IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew));
    PinSelf();
    for (BYTE *p = b + sec->VirtualAddress, *e = p + sec->Misc.VirtualSize - 8; p < e; ++p)
        if (*p == 0xE8 && p + 5 + *(int*)(p + 1) == f) { redirect(p, (void*)HookHitFlags); ++calls; }
    redirect(d + 24, (void*)HookDispatchBlood); FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    Log("Punch effects on people: OFF (%d places)", calls);
}

static void InstallPunchFix() {
    InstallPunchPersonFix();
    HMODULE cl = GetModuleHandleA("client.dll"); int hits = 0; DWORD old;
    if (!cl) return;
    BYTE* c = FindCode(cl,
        "\xFF\x75\x08\xE8????\x8B\xF0\x83\xC4\x20\x85\xF6\x75\x09\xC7\x45\x98\x00\x00\x80\x3F\xEB\x47\x6A\xFF\x6A\x00\x8D\x85"
        "\x6C\xFF\xFF\xFF\x50\x56\xFF\x75\xF4\x8D\x45\xD8\xFF\x75\xF0\xFF\x75\xF8\x50\x8D\x45\xE4\x50\xE8????\x83\xC4\x24\x84"
        "\xC0\x74\x1E\x6A\x00\x6A\x01\xFF\x75\xF8\x8D\x45\xCC\x50\x8D\x85\x6C\xFF\xFF\xFF\x50\x8D\x45\xE4\x50\xE8????\x83\xC4"
        "\x18\x0F\xBF\x4D\xFC\x8D\x45\xE4\x51\x50\x8D\x85\x6C\xFF\xFF\xFF\x50\x56\xE8????\x8B\x0D????",
        "xxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxx"
        "xxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxx????xx????", &hits);
    if (hits != 1 || !c) { Log("Punch effects: code not recognised (%d), skipped", hits); return; }
    BYTE* call[3] = { c + 0x3, c + 0x59, c + 0x72 }; void* hook[3] = { (void*)HookImpactParse, (void*)HookImpactFx, (void*)HookImpactSound }; BYTE* to[3];
    for (int i = 0; i < 3; i++) { to[i] = call[i] + 5 + *(int*)(call[i] + 1); if (!Inside(cl, to[i])) { Log("Punch effects: code not recognised, skipped"); return; } }
    if (!VirtualProtect(c, 0x7D, PAGE_EXECUTE_READWRITE, &old)) return;
    g_impactParse = (ImpactParseFn)to[0]; g_impactFx = (ImpactFxFn)to[1]; g_impactSound = (ImpactSoundFn)to[2];
    for (int i = 0; i < 3; i++) *(int*)(call[i] + 1) = (int)((BYTE*)hook[i] - (call[i] + 5));
    VirtualProtect(c, 0x7D, old, &old); FlushInstructionCache(GetCurrentProcess(), nullptr, 0); PinSelf();
    Log("Punch effects: OFF, punch sound only");
}

// ---------------------------------------------------------------- left hand on long guns
// The run, walk and aim animations for long guns pull the left hand to the gun's "attach_forestock"
// point and add a correction stored in the animation. That correction is wrong in the game's files:
// it contains the distance the character walked (up to 200 units), so whenever two animations are
// blended, for example when changing direction, the hand is thrown off the gun. The animations hold
// the gun correctly by themselves, so this pull is switched off for the left hand.
struct IkTarget { int chain, type; const char* attachment; BYTE rest[0x50]; float weight; };
static_assert(offsetof(IkTarget, weight) == 0x5C, "IkTarget");
static void(__fastcall* g_ikSetPos)(IkTarget*, void*, const float*);

static void __fastcall HookIkSetPos(IkTarget* t, void*, const float* pos) {
    g_ikSetPos(t, nullptr, pos);
    if (t->chain == 1 && t->type == 5 && t->attachment && !strcmp(t->attachment, "attach_forestock")) t->weight = 0;      // 1: lhand, 5: IK_ATTACHMENT
}

static void InstallHandFix() {
    static bool done; HMODULE cl = GetModuleHandleA("client.dll"); int hits = 0; DWORD old;
    if (done || !cl) return;
    done = true;
    // CalculateIKLocks, attachment found on a child: lea eax,[pos] / mov ecx,edi / push eax / call SetPos / lea eax,[angles] / mov ecx,edi / push eax / call SetAngles / mov cl,1
    BYTE* c = FindCode(cl, "\x8D\x85\x38\xFF\xFF\xFF\x8B\xCF\x50\xE8????\x8D\x85\x7C\xFE\xFF\xFF\x8B\xCF\x50\xE8????\xB1\x01", "xxxxxxxxxx????xxxxxxxxxx????xx", &hits);
    if (hits != 1 || !c) { Log("Left hand fix: code not recognised (%d), skipped", hits); return; }
    c += 9; BYTE* f = c + 5 + *(int*)(c + 1);
    if (!Inside(cl, f) || !VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("Left hand fix: code not recognised, skipped"); return; }
    g_ikSetPos = (void(__fastcall*)(IkTarget*, void*, const float*))f;
    *(int*)(c + 1) = (int)((BYTE*)HookIkSetPos - (c + 5)); VirtualProtect(c, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0); PinSelf();
    Log("Left hand fix: ON");
}

// ---------------------------------------------------------------- crash while loading
// The baked lighting of props is read on a loader thread and copied into a vertex buffer. When that
// buffer could not be locked, shaderapidx9 hands out a pointer to a small scratch area among its own
// variables (meant for single values). The engine does not check this and copies everything there,
// over the mesh manager behind it: access violation in shaderapidx9 (+1f10b, +19c39) soon after.
static bool g_optLoad = true;
static void* __cdecl HookLightCopy(void* dst, const void* src, size_t n) {
    static HMODULE sh = GetModuleHandleA("shaderapidx9.dll"); static LONG skipped;
    if (dst && !(sh && Inside(sh, dst))) return memcpy(dst, src, n);
    if (InterlockedIncrement(&skipped) <= 20) Log("Load fix: stopped a copy of %u bytes over shaderapidx9 (would have crashed)", (unsigned)n);
    return dst;
}
static void InstallLoadFix() {
    static bool done; HMODULE en = GetModuleHandleA("engine.dll"); int hits = 0; DWORD old;
    if (done || !en) return;
    done = true;
    // mov edx,[esi] / add eax,eax x2 / push eax / mov eax,[ecx+8] / mov ecx,[eax+ebx] / add edx,edi / push edx / push ecx / call memcpy / mov eax,[esp+30h]
    BYTE* f = FindCode(en, "\x8B\x16\x03\xC0\x03\xC0\x50\x8B\x41\x08\x8B\x0C\x18\x03\xD7\x52\x51\xE8????\x8B\x44\x24\x30\x83\xC0\x01\x83\xC4\x0C", "xxxxxxxxxxxxxxxxxx????xxxxxxxxxx", &hits);
    if (hits != 1 || !VirtualProtect(f + 18, 4, PAGE_EXECUTE_READWRITE, &old)) { Log("Load fix: code not recognised (%d), skipped", hits); return; }
    *(int*)(f + 18) = (int)((BYTE*)HookLightCopy - (f + 22));
    VirtualProtect(f + 18, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), f, 32); PinSelf();
    Log("Load fix: ON");
}

// ---------------------------------------------------------------- HUD size
// Ammo, health, the objective list and mission messages have fixed sizes in pixels, so they shrink
// as the resolution grows. Multiply their layouts right after the game has read them from disk,
// and rebuild their fonts to match. The files themselves are never changed.
static bool g_optHud = true; static int g_hudPercent = 100; static float g_hudScale = 1;
typedef bool(__fastcall* KvLoadFn)(void*, void*, void*, const char*, const char*);
typedef BYTE*(__fastcall* KvFindFn)(void*, void*, const char*, bool);
typedef void(__fastcall* KvSetFn)(void*, void*, const char*, const char*);
static KvLoadFn g_kvLoad; static KvFindFn g_kvFind; static KvSetFn g_kvSet;
static BYTE *g_hudLogVars, *g_hudFindLog; static void *g_hudLogResize, *g_hudInfoResize;

static void ScalePanel(BYTE* panel) {                    // one panel block of a .res file
    static const char* const keys[] = { "xpos", "ypos", "wide", "tall", "border_thickness", "SpaceBetweenElements" };
    for (const char* k : keys) {
        BYTE* v = g_kvFind(panel, nullptr, k, false); char pre[2] = {}, out[32]; long n;
        if (!v) continue;
        if (v[16] == 2) n = *(int*)(v + 12);                                      // stored as a number
        else {
            const char* s = v[16] == 1 ? *(const char**)(v + 4) : nullptr; char* e;
            if (!s || !*s) continue;
            if (isalpha((BYTE)*s)) pre[0] = *s++;                                 // r = from the right, c = from the centre, f = fill
            n = strtol(s, &e, 10); if (e == s) continue;
        }
        _snprintf_s(out, _TRUNCATE, "%s%d", pre, (int)floorf(n * g_hudScale + 0.5f));
        g_kvSet(panel, nullptr, k, out);
    }
}

static bool __fastcall HookKvLoad(void* kv, void* edx, void* fs, const char* name, const char* path) {
    bool ok = g_kvLoad(kv, edx, fs, name, path);
    if (!ok || !name || g_hudScale == 1) return ok;
    const char* f = name; for (const char* p = name; *p; ++p) if (*p == '/' || *p == '\\') f = p + 1;
    static const char* const whole[] = { "MissionLog.res", "MissionBriefing.res", "HudPlayerInfo.res", "HudPlayerInfo.res.tmp", "BarsHolder.res", "WeaponKeyHint.res" };
    static const char* const parts[] = { "HudPlayerInfo", "P3MissionChannel", "GeneralMessageChannel", "NPCMessageChannel", "NotifyIcon" };
    size_t n = strlen(f); bool all = n > 15 && !_stricmp(f + n - 15, "HealthPanel.res");
    for (const char* w : whole) all |= !_stricmp(f, w);
    if (all) for (BYTE* p = *(BYTE**)((BYTE*)kv + 24); p; p = *(BYTE**)(p + 20)) ScalePanel(p);
    else if (!_stricmp(f, "HudLayout.res") || !_stricmp(f, "HudLayout.res.tmp"))
        for (const char* w : parts) if (BYTE* p = g_kvFind(kv, nullptr, w, false)) ScalePanel(p);
    return ok;
}

struct HudFont { const char *file, *tag, *font; unsigned id; int real; };
static HudFont g_hudFonts[] = {
    { "Resource/UI/HUD/MissionLogScheme.res", "MissionLogScheme", "MissionLogSmall" }, { "Resource/UI/HUD/MissionLogScheme.res", "MissionLogScheme", "MissionLogBig" },
    { "Resource/UI/HUD/PlayerInfoScheme.res", "PlayerInfoScheme", "piLarge" }, { "Resource/UI/HUD/PlayerInfoScheme.res", "PlayerInfoScheme", "piMedium" },
    { "Resource/UI/HUD/MissionBriefScheme.res", "MissionBriefScheme", "BriefFont" }, { "Resource/UI/HUD/MissionBriefScheme.res", "MissionBriefScheme", "WeaponKeyHintFont" },
    { "resource/ClientScheme.res", "ClientScheme", "p3_message" }, { "resource/ClientScheme.res", "ClientScheme", "p3_message_shadow" } };

static bool FontKey(const char* b, const char* e, const char* key, char* out, size_t n) {
    for (const char* p = b; p < e;) {
        const char* l = p; while (p < e && *p != '\n') ++p; ++p;
        char k[64], v[64];
        if (sscanf_s(l, " \"%63[^\"]\" \"%63[^\"]\"", k, 64, v, 64) == 2 && !_stricmp(k, key)) { strcpy_s(out, n, v); return true; }
    }
    return false;
}

// Asking for a scheme by its file name resets every font in it, so this has to be done for all fonts first.
static void FindHudFont(HudFont& h, void* sm, void** mv) {
    unsigned scheme = ((unsigned(__fastcall*)(void*, void*, const char*, const char*))mv[1])(sm, nullptr, h.file, h.tag);
    void* s = ((void*(__fastcall*)(void*, void*, unsigned))mv[8])(sm, nullptr, scheme);
    h.id = s ? ((unsigned(__fastcall*)(void*, void*, const char*, bool))(*(void***)s)[3])(s, nullptr, h.font, false) : 0;
}

static void SetHudFont(HudFont& h, void* sur, void** sv) {
    static char buf[65536]; char path[MAX_PATH], q[64], v[64]; FILE* f = nullptr;
    _snprintf_s(path, _TRUNCATE, "%s\\..\\%s", g_dir, h.file);
    if (fopen_s(&f, path, "rb") || !f) return;
    buf[fread(buf, 1, sizeof buf - 1, f)] = 0; fclose(f);
    _snprintf_s(q, _TRUNCATE, "\"%s\"", h.font);
    const char *b = strstr(buf, q), *e = b ? strchr(b, '}') : nullptr; char face[64];
    if (!e || !FontKey(b, e, "name", face, sizeof face) || !FontKey(b, e, "tall", v, sizeof v)) return;
    int tall = atoi(v), weight = FontKey(b, e, "weight", v, sizeof v) ? atoi(v) : 0, blur = FontKey(b, e, "blur", v, sizeof v) ? atoi(v) : 0, flags = 0;
    static const struct { const char* k; int bit; } fl[] = { { "italic", 1 }, { "underline", 2 }, { "antialias", 0x10 }, { "dropshadow", 0x80 }, { "additive", 0x100 }, { "outline", 0x200 }, { "custom", 0x400 } };
    for (auto& x : fl) if (FontKey(b, e, x.k, v, sizeof v) && atoi(v)) flags |= x.bit;
    ((bool(__fastcall*)(void*, void*, unsigned, const char*, int, int, int, int, int, int, int))sv[65])(sur, nullptr, h.id, face, (int)(tall * g_hudScale + 0.5f), weight, (int)(blur * g_hudScale + 0.5f), 0, flags, 0, 0);
    h.real = ((int(__fastcall*)(void*, void*, unsigned))sv[67])(sur, nullptr, h.id);
}

static void RunHud() {                                   // game thread; also follows later changes of the resolution
    static DWORD next; static int lastH, base[5]; static bool known; static HWND wnd;
    if (!g_kvLoad || GetTickCount() < next) return;
    next = GetTickCount() + 500;
    if (!wnd || !IsWindow(wnd)) wnd = FindWindowA("Valve001", nullptr);
    DWORD pid = 0; RECT r; if (wnd) GetWindowThreadProcessId(wnd, &pid);
    if (pid != GetCurrentProcessId() || IsIconic(wnd) || !GetClientRect(wnd, &r) || r.bottom < 200) return;
    HMODULE sh = GetModuleHandleA("vguimatsurface.dll"), vh = GetModuleHandleA("vgui2.dll");
    void *sur = Interface(sh, "VGUI_Surface030"), *sm = Interface(vh, "VGUI_Scheme010"), *ip = Interface(vh, "VGUI_Panel009");
    if (!sur || !sm || !ip) return;
    void **sv = *(void***)sur, **mv = *(void***)sm;
    if (!Inside(sh, sv[65]) || !Inside(sh, sv[67]) || !Inside(vh, mv[1]) || !Inside(vh, mv[8])) return;
    bool fresh = lastH != r.bottom;
    auto find = (BYTE*(__fastcall*)(void*, void*, const char*))(g_hudFindLog + 18 + *(int*)(g_hudFindLog + 14)); void* hud = *(void**)(g_hudFindLog + 9);
    BYTE *el = find(hud, nullptr, "CHudMissionLog"), *log = el ? el - 0x160 : nullptr, *rs = (BYTE*)g_hudLogResize;
    if (known && !fresh && log && (*(void***)log)[178] == rs)                       // the game loaded the list again after us (it does so when the video mode changes)
        if (BYTE* back = *(BYTE**)(log + 0x1CC)) fresh = ((int(__fastcall*)(void*, void*, unsigned))(*(void***)ip)[9])(ip, nullptr, *(unsigned*)(back + 0x48)) != -1;    // GetZPos
    if (fresh) {
        float s = r.bottom / 1080.0f; g_hudScale = (s > 1 ? s : 1) * g_hudPercent / 100;
        if (!lastH && g_hudScale == 1) { lastH = r.bottom; return; }
    }
    if (fresh) for (HudFont& h : g_hudFonts) FindHudFont(h, sm, mv);
    for (HudFont& h : g_hudFonts)                        // the engine rebuilds all fonts in their old size when the video mode changes
        if (h.id && (fresh || (g_hudScale != 1 && ((int(__fastcall*)(void*, void*, unsigned))sv[67])(sur, nullptr, h.id) != h.real))) SetHudFont(h, sur, sv);
    if (!fresh) return;
    static const int at[5] = { 7, 28, 47, 61, 75 };      // offsets and row size of the objective list are console variables
    for (int i = 0; i < 5; ++i) {
        BYTE* var = **(BYTE***)(g_hudLogVars + at[i]); if (!var) continue;
        if (!known) base[i] = *(int*)(var + 0x30);         // the original sizes, whatever resolution the game started in
        *(int*)(var + 0x30) = (int)floorf(base[i] * g_hudScale + 0.5f); *(float*)(var + 0x2C) = (float)*(int*)(var + 0x30);
    }
    known = true;
    // Objective list: the same steps as in its constructor. (Its own resize function leaves it open and out of step.)
    if (log && (*(void***)log)[178] == rs) {
        typedef void(__fastcall* PanelFn)(void*, void*);
        void** lv = *(void***)log; int w = 0, h = 0;
        ((void(__fastcall*)(void*, void*, const char*, const char*, void*, void*))lv[195])(log, nullptr, *(const char**)(rs + 0x28), nullptr, nullptr, nullptr);    // LoadControlSettings
        ((PanelFn)(rs + 0x39 + *(int*)(rs + 0x35)))(log, nullptr);                 // rows
        ((PanelFn)(rs + 0x40 + *(int*)(rs + 0x3C)))(log, nullptr);                 // layout
        if (BYTE* back = *(BYTE**)(log + 0x1CC))                                   // loading again puts the dark background over the rows: SetZPos
            ((void(__fastcall*)(void*, void*, unsigned, int))(*(void***)ip)[8])(ip, nullptr, *(unsigned*)(back + 0x48), -1);
        ((void(__fastcall*)(void*, void*, unsigned, int&, int&))(*(void***)ip)[5])(ip, nullptr, *(unsigned*)(log + 0x48), w, h);
        int& state = *(int*)(log + 0x198); bool open = state == 1 || state == 2;
        *(int*)(log + 0x1A0) = r.right; *(int*)(log + 0x19C) = r.right - w + (int)(20 * g_hudScale + 0.5f);     // x when hidden / shown
        *(float*)(log + 0x1A4) = (float)(open ? *(int*)(log + 0x19C) : r.right);
        if (open) state = 2; else { state = 0; ((void(__fastcall*)(void*, void*, bool))lv[31])(log, nullptr, false); }      // SetVisible
    } else Log("HUD size: objective list not recognised");
    // Ammo and health: its resize function also looks up its parts again (the game's own reload switch keeps pointers to deleted ones and crashes).
    el = find(hud, nullptr, "CHudPlayerInfo"); void* rz = el ? (*(void***)(el + 0x2C))[178] : nullptr;
    if (rz && !memcmp(rz, g_hudInfoResize, 12) && !_stricmp(*(const char**)((BYTE*)rz + 12), "Resource/UI/HUD/HudPlayerInfo.res"))
        ((void(__fastcall*)(void*, void*, int, int))rz)(el + 0x2C, nullptr, r.right, r.bottom);
    else Log("HUD size: ammo panel not recognised");
    if (g_engineServer) ((void(__fastcall*)(void*, void*, const char*))(*(void***)g_engineServer)[36])(g_engineServer, nullptr, "hud_reloadscheme\n");   // reads HudLayout.res again
    lastH = r.bottom;
    Log("HUD size: %.0f%% (%ldx%ld)", g_hudScale * 100, r.right, r.bottom);
}

static void InstallHudFix() {
    static bool done; HMODULE cl = GetModuleHandleA("client.dll"); int h[5]; DWORD old;
    if (done || !cl) return;
    done = true;
    BYTE* load = FindCode(cl, "\x68????\x57\x50\x8B\xCB\xE8????\x84\xC0\x75?\xA1????\x85\xC0\x74?\x83\xC0\x04\xEB?\x33\xC0\x55\x57\x50\x8B\xCB\xE8????\x84\xC0", "x????xxxxx????xxx?x????xxx?xxxx?xxxxxxxx????xx", &h[0]);
    BYTE* set = FindCode(cl, "\x8B\x44\x24\x04\x56\x6A\x01\x50\xE8????\x8B\xF0\x85\xF6\x74?\x8B\x4E\x04\x53\x57\x51\xE8", "xxxxxxxxx????xxxxx?xxxxxxx", &h[1]);
    g_hudLogVars = FindCode(cl, "\x55\x8B\xEC\x83\xEC\x08\xA1????\x53\x56\x8B\xF1\x8B\x40\x30\x57\x6A\x01\x89\x86\xB0\x01\x00\x00\xA1????\x68????\x8B\x40\x30\x89\x86\xB4\x01\x00\x00\xA1????\x8B\x40\x30\x89\x86\xB8\x01\x00\x00\xA1????\x8B\x40\x30\x89\x86\xBC\x01\x00\x00\xA1????\x8B\x40\x30\x89\x86\xC0\x01\x00\x00",
        "xxxxxxx????xxxxxxxxxxxxxxxxx????x????xxxxxxxxxx????xxxxxxxxxx????xxxxxxxxxx????xxxxxxxxx", &h[2]);
    g_hudInfoResize = FindCode(cl, "\x56\x8B\xF1\x6A\x00\x6A\x00\x6A\x00\x8B\x06\x68????\xFF\x90\x0C\x03\x00\x00\x6A\x00\x68????\x68????\x6A\x00\x6A\x00\x68????\x8B\xCE\xE8", "xxxxxxxxxxxx????xxxxxxxxx????x????xxxxx????xxx", &h[3]);
    g_hudLogResize = FindCode(cl, "\x55\x8B\xEC\x56\x8B\xF1\x6A\x00\x8B\x06\xFF\x90\x08\x02\x00\x00\xFF\x75\x0C\x8B\xCE\xFF\x75\x08\xE8????\x8B\x06\x8B\xCE\x6A\x00\x6A\x00\x6A\x00\x68????\xFF\x90\x0C\x03\x00\x00", "xxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxx????xxxxxx", &h[4]);
    BYTE* b = (BYTE*)cl; auto sec = IMAGE_FIRST_SECTION((IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew)); int logs = 0;
    for (BYTE *p = b + sec->VirtualAddress, *e = p + sec->Misc.VirtualSize - 64; p < e; ++p)       // the function that looks up "CHudMissionLog" and passes an argument on
        if (p[0] == 0x55 && p[3] == 0x68 && p[8] == 0xB9 && p[13] == 0xE8 && !memcmp(p + 18, "\x85\xC0\x74", 3) && !memcmp(p + 22, "\xFF\x75\x08\x8D\x88\xA0\xFE\xFF\xFF", 9)
            && Inside(cl, *(void**)(p + 4)) && !strcmp(*(const char**)(p + 4), "CHudMissionLog")) { g_hudFindLog = p; ++logs; }   // (two equivalent ones)
    if (h[0] != 1 || h[1] != 1 || h[2] != 1 || !h[3] || h[4] != 1 || !logs || ((BYTE*)g_hudLogResize)[0x34] != 0xE8 || ((BYTE*)g_hudLogResize)[0x3B] != 0xE8 || !VirtualProtect(load, 48, PAGE_EXECUTE_READWRITE, &old)) {
        Log("HUD size: code not recognised (%d %d %d %d %d %d), skipped", h[0], h[1], h[2], h[3], h[4], logs); return; }
    g_kvFind = (KvFindFn)(set + 13 + *(int*)(set + 9)); g_kvSet = (KvSetFn)set;
    g_kvLoad = (KvLoadFn)(load + 14 + *(int*)(load + 10));
    *(int*)(load + 10) = (int)((BYTE*)HookKvLoad - (load + 14)); *(int*)(load + 40) = (int)((BYTE*)HookKvLoad - (load + 44));
    VirtualProtect(load, 48, old, &old); FlushInstructionCache(GetCurrentProcess(), load, 48); PinSelf();
    Log("HUD size: ON");
}

// ---------------------------------------------------------------- fire extinguisher
// The game's own sounds, connected where Server.dll forgot them or uses a wrong one:
// - every hit: hits/bullet_metal_hit_* (in the files, but nothing uses them)
// - leaking: "Extinguisher.Hit" is the low hum of the Segway -> the looping steam hiss
// - explosion: the game loads "Extinguisher.Explosion" but never plays it -> a grenade's explosion, quieter
static const char kExtHiss[] = "Ambient.Steam";
static const char* const kExtHit[5] = { "hits/bullet_metal_hit_01.wav", "hits/bullet_metal_hit_02.wav", "hits/bullet_metal_hit_03.wav", "hits/bullet_metal_hit_04.wav", "hits/bullet_metal_hit_05.wav" };
static const char* const kExtBoom[5] = { "weapons/grenade/grenade_expl_01.wav", "weapons/grenade/grenade_expl_02.wav", "weapons/grenade/grenade_expl_03.wav", "weapons/grenade/grenade_expl_04.wav", "weapons/grenade/grenade_expl_05.wav" };
static const int kExtHitVolume = 60, kExtBoomVolume = 80; static void* g_engineSound;     // volumes in percent; IEngineSoundServer003
struct PlayerFilter {                                                         // IRecipientFilter: the only player
    virtual ~PlayerFilter() {}
    virtual bool IsReliable() const { return false; }
    virtual bool IsInitMessage() const { return false; }
    virtual int GetRecipientCount() const { return 1; }
    virtual int GetRecipientIndex(int) const { return 1; }
};
typedef void(__fastcall* EngineSoundFn)(void*, void*, PlayerFilter*, int ent, int channel, const char*, float volume, int level, int flags, int pitch, const float* origin, const float* dir, void* origins, bool update, float time, int speaker);
typedef bool(__fastcall* EnginePrecacheFn)(void*, void*, const char*, bool preload, bool ui);
static void PlayAt(const char* const (&waves)[5], const float* origin, int percent, int level) {
    static int last = -1; int i = rand() % 5; if (i == last) i = (i + 1) % 5; last = i;      // not the same one twice in a row
    PlayerFilter f; int none[5] = {};                                         // an empty CUtlVector
    ((EngineSoundFn)(*(void***)g_engineSound)[4])(g_engineSound, nullptr, &f, 0, 0, waves[i], percent / 100.0f, level, 0, 100, origin, nullptr, none, true, 0.0f, -1);
}
typedef void*(__cdecl* ParticleFn)(int, const char*, float*, void*, float);
typedef void(__cdecl* PrecacheSoundFn)(const char*);
typedef void*(__cdecl* SoundCreateFn)(const char*, void*);
typedef void(__fastcall* TraceAttackFn)(void*, void*, void*, void*, void*);
static ParticleFn g_extEffect; static PrecacheSoundFn g_extPrecache; static SoundCreateFn g_extCreate; static TraceAttackFn g_extAttack;
static int g_extHealth, g_extStart, g_extPatch;                    // members of the entity

// The explosion fills a whole room (smoke puffs up to 360 units wide). Quarter the size and the speed of its three
// particle systems in Client.dll's memory. Pass 0 looks for the original sizes; if they are gone, it has been done already.
static void ShrinkExplosion() {
    static const struct { const char* name; float v[4][2]; } fx[] = {                 // start/end size, slowest/fastest, upward speeds
        { "Extinguisher_Explosion_Fx", { { 10, 30 }, { 800, 1900 } } },
        { "Extinguisher_Explosion_Smoke", { { 10, 60 }, { 800, 900 }, { 0, 400 }, { 0, 1200 } } },
        { "Extinguisher_Explosion_Drops", { { 2, 10 }, { 120, 1620 } } } };
    int changed = 0;
    __try {
        for (auto& f : fx) {
            BYTE* def = FindParticle(f.name); if (!def) continue;
            bool original = false;
            for (int pass = 0; pass < 2 && (!pass || original); ++pass) for (int o = 0x200; o < 0x2B0; o += 4) {                                  // its lists of operators: { items, allocated, grow, count, items }
                BYTE** items = *(BYTE***)(def + o); int count = *(int*)(def + o + 12);
                if (!items || ((UINT_PTR)items & 3) || (void*)items != *(void**)(def + o + 16) || count < 1 || count > 32 || *(int*)(def + o + 4) < count) continue;
                for (int i = 0; i < count; ++i) {
                    if (!items[i] || ((UINT_PTR)items[i] & 3) || !Inside(GetModuleHandleA("client.dll"), *(void**)items[i])) continue;
                    for (int k = 0x20; k < 0x80; k += 4) {
                        float* v = (float*)(items[i] + k);
                        if (!pass) { original |= v[0] == f.v[0][0] && v[1] == f.v[0][1]; continue; }
                        for (auto& w : f.v) if (w[1] && v[0] == w[0] && v[1] == w[1]) { v[0] *= .25f; v[1] *= .25f; ++changed; k += 4; break; }
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("Extinguisher effect: unexpected data"); }
    if (changed) Log("Extinguisher effect: explosion at a quarter of its size (%d values)", changed);
}

static void* __cdecl HookExtExplode(int a, const char* effect, float* origin, void* angles, float radius) {
    ShrinkExplosion();
    void* ret = g_extEffect(a, effect, origin, angles, radius);
    PlayAt(kExtBoom, origin, kExtBoomVolume, 140);      // 140: like a grenade, the volume hardly drops with the distance
    return ret;
}

static void __cdecl HookExtPrecache(const char* name) {
    g_extPrecache(name); g_extPrecache(kExtHiss);
    auto pre = (EnginePrecacheFn)(*(void***)g_engineSound)[0];
    for (int i = 0; i < 5; ++i) { pre(g_engineSound, nullptr, kExtHit[i], true, false); pre(g_engineSound, nullptr, kExtBoom[i], true, false); }
}

static void __fastcall HookExtAttack(void* self, void*, void* info, void* dir, void* trace) {
    BYTE* e = (BYTE*)self; static DWORD last;
    // First hit: the game is about to start the leak sound. Create it here and not at spawn, so it also works in old saves.
    if (trace && *(int*)(e + g_extHealth) && *(float*)(e + g_extStart) < 0)
        if (void* hiss = g_extCreate(kExtHiss, self)) *(void**)(e + g_extPatch) = hiss;
    g_extAttack(self, nullptr, info, dir, trace);
    DWORD now = GetTickCount(); if (!trace || now - last < 30) return;            // the pellets of one shotgun shell
    last = now; PlayAt(kExtHit, (float*)((BYTE*)trace + 12), kExtHitVolume, 90);      // trace_t::endpos
}

static void InstallExtinguisherFix() {
    static bool done; HMODULE sv = GetModuleHandleA("server.dll"); DWORD old;
    if (done || !sv || !g_engineSound) return;
    done = true;
    BYTE* b = (BYTE*)sv; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto sec = IMAGE_FIRST_SECTION(nt);
    auto text = [&](BYTE* p, const char* want) { const char* t = *(const char**)p; return Inside(sv, t) && !strcmp(t, want); };
    auto target = [](BYTE* call) { return call + 5 + *(int*)(call + 1); };
    BYTE *boom = nullptr, *pre = nullptr, *create = nullptr, *attack = nullptr, **slot = nullptr; int n[5] = {};
    for (BYTE *p = b + sec->VirtualAddress, *e = p + sec->Misc.VirtualSize - 64; p < e; ++p) {
        if (p[0] == 0x57 && p[1] == 0x51 && !memcmp(p + 2, "\xC7\x04\x24", 3) && p[9] == 0x8D && p[10] == 0xBE && p[15] == 0x68 && p[20] == 0x57 && p[21] == 0x68
            && p[26] == 0x6A && p[27] == 0 && p[28] == 0xE8 && text(p + 22, "Extinguisher_Explosion_Fx")) { boom = p; ++n[0]; }
        if (p[0] == 0x68 && p[5] == 0xE8 && !memcmp(p + 10, "\x83\xC4\x14\xC3", 4) && text(p + 1, "Extinguisher.Explosion")) { pre = p + 5; ++n[1]; }
        if (p[0] == 0x56 && p[1] == 0x68 && p[6] == 0xE8 && p[11] == 0x8D && p[12] == 0xBE && p[17] == 0x89 && p[18] == 0x86 && text(p + 2, "Extinguisher.Hit")) { create = p; ++n[2]; }
        if (!memcmp(p, "\x55\x8B\xEC\x83\xEC\x18\x56\x57\x8B\x7D\x10\x8B\xF1\x57\xFF\x75\x0C\xFF\x75\x08\xE8", 21) && p[25] == 0x83 && p[26] == 0xBE && p[31] == 0
            && !memcmp(p + 38, "\x0F\x57\xC0\x0F\x2F\x86", 6)) { attack = p; ++n[3]; }
    }
    for (int i = 1; attack && i < nt->FileHeader.NumberOfSections; ++i)              // its only entry in the class's function table
        if (!memcmp(sec[i].Name, ".rdata", 6))
            for (BYTE *p = b + sec[i].VirtualAddress, *e = p + sec[i].Misc.VirtualSize - 4; p < e; p += 4)
                if (*(BYTE**)p == attack) { slot = (BYTE**)p; ++n[4]; }
    for (int k : n) if (k != 1) { Log("Extinguisher sounds: code not recognised (%d %d %d %d %d), skipped", n[0], n[1], n[2], n[3], n[4]); return; }
    g_extEffect = (ParticleFn)target(boom + 28); g_extPrecache = (PrecacheSoundFn)target(pre);
    g_extCreate = (SoundCreateFn)target(create + 6); g_extAttack = (TraceAttackFn)attack;
    g_extPatch = *(int*)(create + 19); g_extHealth = *(int*)(attack + 27); g_extStart = *(int*)(attack + 44);
    auto write = [&](void* at, int v) { if (VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) { *(int*)at = v; VirtualProtect(at, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), at, 4); } };
    PinSelf();
    write(pre + 1, (int)((BYTE*)HookExtPrecache - (pre + 5))); write(boom + 29, (int)((BYTE*)HookExtExplode - (boom + 33))); write(slot, (int)HookExtAttack);
    Log("Extinguisher sounds: ON");
}

// ---------------------------------------------------------------- engine plugin (ISERVERPLUGINCALLBACKS002)
class Plugin {
    bool m_off = false;
public:
    virtual bool Load(void* (*engineFactory)(const char*, int*), void*) {
        char log[MAX_PATH + 32], ini[MAX_PATH + 32];
        _snprintf_s(log, _TRUNCATE, "%s\\frankpatch.log", g_dir); DeleteFileA(log);
        _snprintf_s(ini, _TRUNCATE, "%s\\p3rawinput.vdf", g_dir);                 // version 1.0.0 had this name; never patch twice
        if (GetFileAttributesA(ini) != INVALID_FILE_ATTRIBUTES) { Log("OFF: the old version is still installed. Delete the p3rawinput.* files from this folder."); m_off = true; return false; }
        _snprintf_s(ini, _TRUNCATE, "%s\\frankpatch.ini", g_dir);
        g_optRaw  = GetPrivateProfileIntA("frankpatch", "RawInput", 1, ini) != 0;
        g_optSkip = GetPrivateProfileIntA("frankpatch", "SkipMouseMessages", 1, ini) != 0;
        g_noLegacy = GetPrivateProfileIntA("frankpatch", "NoLegacyMouse", 1, ini) != 0;
        g_optLaa  = GetPrivateProfileIntA("frankpatch", "Patch4GB", 1, ini) != 0;
        char e[4]; g_measure = GetEnvironmentVariableA("FRANKPATCH_MEASURE", e, 4) != 0;
        g_pass = g_measure && GetEnvironmentVariableA("FRANKPATCH_PASSTHROUGH", e, 4) != 0;
        if (g_measure) { g_batch = !GetEnvironmentVariableA("FRANKPATCH_NOBATCH", e, 4); if (g_pass) g_noLegacy = false; }
        g_testOnly = GetEnvironmentVariableA("FRANKPATCH_TESTONLY", e, 4) != 0;
        if (GetPrivateProfileIntA("frankpatch", "Measure", 0, ini)) g_measure = true;
        g_optBorderless = GetPrivateProfileIntA("frankpatch", "Borderless", 1, ini) != 0;
        g_optExit = GetPrivateProfileIntA("frankpatch", "ExitFix", 1, ini) != 0;
        g_ab = GetEnvironmentVariableA("FRANKPATCH_AB", e, 4) != 0;
        g_profile = GetPrivateProfileIntA("frankpatch", "Profile", 0, ini) != 0;
        g_timesOnly = GetPrivateProfileIntA("frankpatch", "Profile", 0, ini) == 2;
        CheckLaa();
        InstallHooks();
        if (g_optExit) InstallVideoFix();
        g_optMenuScan = GetPrivateProfileIntA("frankpatch", "MenuScanFix", 1, ini) != 0;
        g_optVideoFps = GetPrivateProfileIntA("frankpatch", "VideoMaxFps", 30, ini);
        g_optShadows = GetPrivateProfileIntA("frankpatch", "DynamicShadows", 1, ini) != 0 && !GetEnvironmentVariableA("FRANKPATCH_NOSHADOWS", e, 4);
        g_optCoat = GetPrivateProfileIntA("frankpatch", "CoatFix", 1, ini) != 0; g_coatRadius = GetPrivateProfileIntA("frankpatch", "CoatRadius", 150, ini);
        if (GetEnvironmentVariableA("FRANKPATCH_NOCOAT", e, 4)) g_optCoat = false;
        { char cr[8]; if (GetEnvironmentVariableA("FRANKPATCH_COATR", cr, 8)) g_coatRadius = (int)strtol(cr, nullptr, 10); }
        if (g_optCoat) InstallCoatFix();
        if (!GetEnvironmentVariableA("FRANKPATCH_NOHAND", e, 4)) InstallHandFix();
        if (!GetEnvironmentVariableA("FRANKPATCH_NOPUNCH", e, 4)) InstallPunchFix();
        g_optLoad = GetPrivateProfileIntA("frankpatch", "LoadFix", 1, ini) != 0 && !GetEnvironmentVariableA("FRANKPATCH_NOLOADFIX", e, 4);
        if (g_optLoad) InstallLoadFix();
        g_optHud = GetPrivateProfileIntA("frankpatch", "HudScaleFix", 1, ini) != 0 && !GetEnvironmentVariableA("FRANKPATCH_NOHUD", e, 4);
        g_hudPercent = GetPrivateProfileIntA("frankpatch", "HudScale", 100, ini); if (g_hudPercent < 50 || g_hudPercent > 300) g_hudPercent = 100;
        if (g_optHud) InstallHudFix();
        g_optExt = !GetEnvironmentVariableA("FRANKPATCH_NOEXT", e, 4);
        g_engineSound = engineFactory ? engineFactory("IEngineSoundServer003", nullptr) : nullptr;
        if (g_optExt) InstallExtinguisherFix();
        g_optVideoLock = GetPrivateProfileIntA("frankpatch", "VideoLockFps", 1, ini) != 0;
        InstallFpsFixes();
        g_engineServer = engineFactory ? engineFactory("VEngineServer021", nullptr) : nullptr;
        GetEnvironmentVariableA("FRANKPATCH_TESTCMD", g_testCmd, sizeof g_testCmd - 1);
        if (g_optBorderless) GoBorderless(g_engineServer);
        return true;
    }
    virtual void Unload() {
        if (m_off) return;
        if (g_origBik) Log("Video fix: %u updates done, %u skipped", g_bikDone, g_bikSkipped);
        if (g_optExit) { DetachFontRegenerator(); InstallExitFix(); }
        RemoveHooks();
    }
    virtual void Pause() {}
    virtual void UnPause() {}
    virtual const char* GetPluginDescription() { return "FrankPatch"; }
    virtual void LevelInit(const char* map) { if (g_optExit) InstallVideoFix(); InstallFpsFixes(); Log("Map: %s", map ? map : "?"); PrepareShadows(map); if (g_optExt) InstallExtinguisherFix(); }
    virtual void ServerActivate(void*, int, int) {}
    virtual void GameFrame(bool) {
        RunShadows(g_engineServer);
        if (g_optHud) RunHud();
        static DWORD fxNext; static bool fx = !GetEnvironmentVariableA("FRANKPATCH_NOSCALE", nullptr, 0);
        if (fx && GetTickCount() - fxNext > 1000) { fxNext = GetTickCount(); ShrinkImpacts(); }
        if (g_optBorderless) RemoveFrame();
        static int n, step; static DWORD next; static bool move = GetEnvironmentVariableA("FRANKPATCH_TESTMOVE", nullptr, 0) != 0;
        if (move && !g_testCmd[0] && g_engineServer && GetTickCount() >= next) {      // tests: walk and turn around
            static const char* const steps[] = { "-right;-back;+forward;+left\n", "-left;+right\n", "-forward;+back\n", "-right;+left\n" };
            if (next) ((void(__fastcall*)(void*, void*, const char*))(*(void***)g_engineServer)[36])(g_engineServer, nullptr, steps[step++ & 3]);
            next = GetTickCount() + (next ? 2500 : 12000);
        }
        static char seq[900]; static char* at = GetEnvironmentVariableA("FRANKPATCH_TESTSEQ", seq, sizeof seq) ? seq : nullptr; static DWORD due;
        if (at && !g_testCmd[0] && g_engineServer && GetTickCount() >= due) {         // tests: "cmd|cmd|..." one every 4 s, 12 s after loading starts
            if (due) {
                char* e = strchr(at, '|'); if (e) *e = 0;
                char line[900]; _snprintf_s(line, _TRUNCATE, "%s\n", at); Log("Step %s", at); at = e ? e + 1 : nullptr;
                ((void(__fastcall*)(void*, void*, const char*))(*(void***)g_engineServer)[36])(g_engineServer, nullptr, line);
            }
            due = GetTickCount() + (due ? 4000 : 12000);
        }
        if (!g_testCmd[0] || ++n < 200 || !g_engineServer) return;
        strcat_s(g_testCmd, "\n");
        ((void(__fastcall*)(void*, void*, const char*))(*(void***)g_engineServer)[36])(g_engineServer, nullptr, g_testCmd);
        g_testCmd[0] = 0;
    }
    virtual void LevelShutdown() {}
    virtual void ClientActive(void*) {}
    virtual void ClientDisconnect(void*) {}
    virtual void ClientPutInServer(void*, const char*) {}
    virtual void SetCommandClient(int) {}
    virtual void ClientSettingsChanged(void*) {}
    virtual int ClientConnect(bool*, void*, const char*, const char*, char*, int) { return 0; }
    virtual int ClientCommand(void*, const void*) { return 0; }
    virtual int NetworkIDValidated(const char*, const char*) { return 0; }
    virtual void OnQueryCvarValueFinished(int, void*, int, const char*, const char*) {}
};
static Plugin g_plugin;

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* ret) {
    bool ok = name && !strcmp(name, "ISERVERPLUGINCALLBACKS002");
    if (ret) *ret = ok ? 0 : 1;
    return ok ? &g_plugin : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) {
        g_self = h; DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, MAX_PATH);
        if (char* s = strrchr(g_dir, '\\')) *s = 0;
    }
    return TRUE;
}
