/* Windows platform: a resizable window showing the 640x480 8-bit frame (scaled, aspect kept), mouse and keys,
 * and waveOut audio. Builds with mingw-w64; needs only gdi32, user32 and winmm. Works on Windows 7 to 11. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "platform.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>

static HWND wnd;
static int W, H;
static struct { BITMAPINFOHEADER h; RGBQUAD pal[256]; } bmi;
static const uint8_t *last_fb;
static RECT dest;                       /* where the frame is drawn in the client area */
#define QN 256
static PlatEvent q[QN]; static int qh, qt;
static int quit;
static LARGE_INTEGER freq, t0;

static void push(PlatEvent e) { int n = (qt + 1) % QN; if (n != qh) { q[qt] = e; qt = n; } }

static void layout(void) {
    RECT c; GetClientRect(wnd, &c);
    int cw = c.right, ch = c.bottom;
    int sw = cw, sh = cw * H / W;
    if (sh > ch) { sh = ch; sw = ch * W / H; }
    dest.left = (cw - sw) / 2; dest.top = (ch - sh) / 2; dest.right = dest.left + sw; dest.bottom = dest.top + sh;
}

static void to_frame(LPARAM lp, int *x, int *y) {
    int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
    int dw = dest.right - dest.left, dh = dest.bottom - dest.top;
    *x = dw > 0 ? (mx - dest.left) * W / dw : mx;
    *y = dh > 0 ? (my - dest.top) * H / dh : my;
    if (*x < 0) *x = 0;
    if (*x >= W) *x = W - 1;
    if (*y < 0) *y = 0;
    if (*y >= H) *y = H - 1;
}

static void paint(HDC dc) {
    RECT c; GetClientRect(wnd, &c);
    HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT r;
    r = (RECT){ 0, 0, c.right, dest.top }; FillRect(dc, &r, black);
    r = (RECT){ 0, dest.bottom, c.right, c.bottom }; FillRect(dc, &r, black);
    r = (RECT){ 0, dest.top, dest.left, dest.bottom }; FillRect(dc, &r, black);
    r = (RECT){ dest.right, dest.top, c.right, dest.bottom }; FillRect(dc, &r, black);
    if (!last_fb) return;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, dest.left, dest.top, dest.right - dest.left, dest.bottom - dest.top, 0, 0, W, H,
                  last_fb, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    PlatEvent e; memset(&e, 0, sizeof e);
    switch (m) {
    case WM_CLOSE: e.type = EV_QUIT; push(e); return 0;
    case WM_DESTROY: quit = 1; return 0;
    case WM_SIZE: layout(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: e.type = EV_MOUSE_MOVE; to_frame(lp, &e.x, &e.y); push(e); return 0;
    case WM_LBUTTONDOWN: SetCapture(h); e.type = EV_MOUSE_DOWN; e.button = 1; to_frame(lp, &e.x, &e.y); push(e); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); e.type = EV_MOUSE_UP; e.button = 1; to_frame(lp, &e.x, &e.y); push(e); return 0;
    case WM_LBUTTONDBLCLK: e.type = EV_MOUSE_DOWN; e.button = 2; to_frame(lp, &e.x, &e.y); push(e); return 0;
    case WM_KEYDOWN:
        if (wp == VK_RETURN && (GetKeyState(VK_MENU) & 0x8000)) return 0;
        e.type = EV_KEY_DOWN; e.key = (int)wp; push(e); return 0;
    case WM_KEYUP: e.type = EV_KEY_UP; e.key = (int)wp; push(e); return 0;
    case WM_CHAR: e.type = EV_CHAR; e.key = (int)wp; push(e); return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) { SetCursor(NULL); return TRUE; } break;
    }
    return DefWindowProcA(h, m, wp, lp);
}

int plat_init(int argc, char **argv, int w, int h, const char *title) {
    (void)argc; (void)argv;
    W = w; H = h;
    QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&t0);
    timeBeginPeriod(1);
    SetProcessDPIAware();
    WNDCLASSA wc; memset(&wc, 0, sizeof wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));
    wc.lpszClassName = "CF3Engine";
    RegisterClassA(&wc);
    /* start at 2x where the screen allows, else 1x */
    int scale = GetSystemMetrics(SM_CYSCREEN) >= h * 2 + 100 ? 2 : 1;
    RECT r = { 0, 0, w * scale, h * scale };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    wnd = CreateWindowA("CF3Engine", title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                        r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (!wnd) return -1;
    bmi.h.biSize = sizeof bmi.h; bmi.h.biWidth = w; bmi.h.biHeight = -h; bmi.h.biPlanes = 1;
    bmi.h.biBitCount = 8; bmi.h.biCompression = BI_RGB; bmi.h.biClrUsed = 256;
    ShowWindow(wnd, SW_SHOWDEFAULT);
    layout();
    return 0;
}

void plat_shutdown(void) { timeEndPeriod(1); if (wnd) DestroyWindow(wnd); }

uint32_t plat_ticks(void) {
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return (uint32_t)((t.QuadPart - t0.QuadPart) * 1000 / freq.QuadPart);
}
void plat_sleep(int ms) { Sleep(ms > 0 ? (DWORD)ms : 0); }
int plat_running_headless(void) { return 0; }
void plat_set_cursor_visible(int v) { (void)v; }

int plat_poll(PlatEvent *ev) {
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
    if (qh != qt) { *ev = q[qh]; qh = (qh + 1) % QN; return 1; }
    static int quit_sent;
    if (quit && !quit_sent) { quit_sent = 1; memset(ev, 0, sizeof *ev); ev->type = EV_QUIT; return 1; }
    return 0;
}

void plat_present(const uint8_t *fb, const uint8_t pal[768]) {
    for (int i = 0; i < 256; i++) { bmi.pal[i].rgbRed = pal[i * 3]; bmi.pal[i].rgbGreen = pal[i * 3 + 1]; bmi.pal[i].rgbBlue = pal[i * 3 + 2]; bmi.pal[i].rgbReserved = 0; }
    last_fb = fb;
    HDC dc = GetDC(wnd); paint(dc); ReleaseDC(wnd, dc);
}

/* ---------------- audio: waveOut with 4 buffers of ~23 ms, filled from a thread ---------------- */
#define ABUFS 4
#define AFRAMES 1024
static HWAVEOUT wo;
static WAVEHDR hdr[ABUFS];
static int16_t abuf[ABUFS][AFRAMES * 2];
static AudioCallback acb; static void *auser;
static CRITICAL_SECTION alock;
static HANDLE aevent;

static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    for (;;) {
        WaitForSingleObject(aevent, INFINITE);
        for (int i = 0; i < ABUFS; i++) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
            EnterCriticalSection(&alock);
            acb(abuf[i], AFRAMES, auser);
            LeaveCriticalSection(&alock);
            hdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(wo, &hdr[i], sizeof hdr[i]);
        }
    }
    return 0;
}

int plat_audio_start(int rate, AudioCallback cb, void *user) {
    acb = cb; auser = user;
    InitializeCriticalSection(&alock);
    aevent = CreateEventA(NULL, FALSE, FALSE, NULL);
    WAVEFORMATEX f; memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = (DWORD)rate; f.wBitsPerSample = 16;
    f.nBlockAlign = 4; f.nAvgBytesPerSec = (DWORD)rate * 4;
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, (DWORD_PTR)aevent, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { acb = NULL; return -1; }
    for (int i = 0; i < ABUFS; i++) {
        memset(&hdr[i], 0, sizeof hdr[i]);
        hdr[i].lpData = (LPSTR)abuf[i]; hdr[i].dwBufferLength = sizeof abuf[i];
        waveOutPrepareHeader(wo, &hdr[i], sizeof hdr[i]);
        hdr[i].dwFlags |= WHDR_DONE;
    }
    CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    SetEvent(aevent);
    return 0;
}

void plat_audio_lock(int lock) { if (!acb) return; if (lock) EnterCriticalSection(&alock); else LeaveCriticalSection(&alock); }
