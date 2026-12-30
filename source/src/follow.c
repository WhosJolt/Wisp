// "Follow": asks Windows what is playing right now (the same information the volume pop-up and lock screen show)
// so the lyrics can run along with Spotify, a browser or any other player. No login, no Spotify service, no hooks.
#include "common.h"
typedef void *WSTRH; typedef struct { LPVOID x[3]; } HSTR_HDR; int g_followErr;
#define VT(p, i) ((*(void***)(p))[i])
#define REL(p) do { if (p) { ((ULONG (WINAPI*)(void*))VT(p,2))(p); (p) = 0; } } while (0)
static HRESULT get(void *p, int slot, void *out) { return ((HRESULT (WINAPI*)(void*, void*))VT(p, slot))(p, out); }
static HRESULT (WINAPI *pInit)(int); static HRESULT (WINAPI *pFac)(WSTRH, REFIID, void**); static HRESULT (WINAPI *pMk)(LPCWSTR, UINT32, HSTR_HDR*, WSTRH*); static HRESULT (WINAPI *pDel)(WSTRH); static LPCWSTR (WINAPI *pBuf)(WSTRH, UINT32*);
static const GUID IID_ST = { 0x2050c4ee, 0x11a0, 0x57de, { 0xae,0xd7,0xc9,0x7c,0x70,0x33,0x82,0x45 } }, IID_AI = { 0x00000036, 0, 0, { 0xC0,0,0,0,0,0,0,0x46 } };
static CRITICAL_SECTION lk; static BOOL lkOk; static Follow F; static HANDLE th, quit; static volatile LONG cmd = -1;

static void *await(void *op, DWORD ms) { // waits for an IAsyncOperation, returns its result
    void *ai = 0, *r = 0; if (FAILED(((HRESULT (WINAPI*)(void*, REFIID, void**))VT(op,0))(op, &IID_AI, &ai))) { REL(op); return 0; } int st = 0; DWORD t = GetTickCount();
    for (;;) { if (FAILED(get(ai, 7, &st)) || st) break; if (GetTickCount()-t > ms || WaitForSingleObject(quit, 5) == 0) break; }
    if (st == 1 && FAILED(get(op, 8, &r))) r = 0; REL(ai); REL(op); return r; }
static void hs(void *o, int slot, char *d, int cap) { WSTRH s = 0; *d = 0; if (SUCCEEDED(get(o, slot, &s)) && s) { UINT32 n; w8(pBuf(s, &n), d, cap); pDel(s); } }
static i64 utc(void) { FILETIME f; GetSystemTimePreciseAsFileTime(&f); return (i64)((u64)f.dwHighDateTime<<32|f.dwLowDateTime); }
static int status_of(void *s, double *rate) { void *pi = 0, *rr = 0; int st = 0; *rate = 1; if (SUCCEEDED(get(s, 9, &pi)) && pi) { get(pi, 7, &st); if (SUCCEEDED(get(pi, 10, &rr)) && rr) { double v = 0; if (SUCCEEDED(get(rr, 6, &v)) && v > 0.2 && v < 5) *rate = v; REL(rr); } REL(pi); } return st; }
static void friendly(char *a) { static const char *M[][2] = { {"spotify","Spotify"},{"chrome","Chrome"},{"msedge","Edge"},{"308046B0AF4A39CB","Firefox"},{"firefox","Firefox"},{"opera","Opera"},{"brave","Brave"},{"vlc","VLC"},{"zunemusic","Media Player"},{"applemusic","Apple Music"},{"itunes","iTunes"},{"foobar","foobar2000"},{"discord","Discord"} };
    for (int i = 0; i < COUNT(M); i++) if (fold_has(a, M[i][0])) { strcpy(a, M[i][1]); return; } char *e = strstr(a, ".exe"); if (e) *e = 0; e = strrchr(a, '!'); if (e) memmove(a, e+1, strlen(e)); }
static DWORD WINAPI run(void *u) { (void)u; HMODULE m = LoadLibraryW(L"combase.dll");
    if (m) { pInit = (void*)GetProcAddress(m, "RoInitialize"); pFac = (void*)GetProcAddress(m, "RoGetActivationFactory"); pMk = (void*)GetProcAddress(m, "WindowsCreateStringReference"); pDel = (void*)GetProcAddress(m, "WindowsDeleteString"); pBuf = (void*)GetProcAddress(m, "WindowsGetStringRawBuffer"); }
    if (!pInit || !pFac || !pMk || !pDel || !pBuf) { g_followErr = 1; PostMessageW(g_wnd, WM_FOLLOW, 0, 0); return 0; }
    pInit(1); static const WCHAR cls[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager"; HSTR_HDR hh; WSTRH hn; void *fac = 0, *op = 0, *mgr = 0; pMk(cls, COUNT(cls)-1, &hh, &hn);
    if (SUCCEEDED(pFac(hn, &IID_ST, &fac)) && fac && SUCCEEDED(get(fac, 6, &op)) && op) mgr = await(op, 8000); REL(fac);
    if (!mgr) { g_followErr = 1; PostMessageW(g_wnd, WM_FOLLOW, 0, 0); return 0; }
    g_followErr = 0; i64 lastPos = -1, lastAt = -1, own = 0, ownAt = now_ms(); BOOL wasPlay = FALSE; u32 song = 0; char app0[200] = ""; Follow f; memset(&f, 0, sizeof f); int idle = 0, propSkip = 0;
    for (;;) {
        void *s = 0; double rate = 1; int st = 0; get(mgr, 6, &s); if (s) st = status_of(s, &rate);
        if (st != 4) { void *v = 0; if (SUCCEEDED(get(mgr, 7, &v)) && v) { UINT32 n = 0; get(v, 7, &n); for (UINT32 i = 0; i < n && i < 16; i++) { void *q = 0; double r2; if (SUCCEEDED(((HRESULT (WINAPI*)(void*, UINT32, void**))VT(v,6))(v, i, &q)) && q) { int k = status_of(q, &r2); if (k == 4) { REL(s); s = q; st = 4; rate = r2; break; } REL(q); } } REL(v); } }
        BOOL ch = FALSE;
        if (!s) { if (f.ok) { f.ok = f.playing = FALSE; song = 0; f.songId = 0; ch = TRUE; } }
        else {
            int c = InterlockedExchange(&cmd, -1); if (c >= 0) { void *o2 = 0; get(s, c == 0 ? 20 : c == 1 ? 16 : 17, &o2); REL(o2); propSkip = 0; }
            hs(s, 6, f.app, sizeof f.app); friendly(f.app); BOOL play = st == 4;
            if (propSkip-- <= 0 || strcmp(app0, f.app)) { propSkip = 0; strcpy(app0, f.app); void *o3 = 0, *mp = 0; if (SUCCEEDED(get(s, 7, &o3)) && o3) mp = await(o3, 1500);
                if (mp) { hs(mp, 6, f.title, sizeof f.title); hs(mp, 9, f.artist, sizeof f.artist); if (!*f.artist) hs(mp, 8, f.artist, sizeof f.artist); hs(mp, 10, f.album, sizeof f.album); REL(mp); } }
            u32 id = fnv_str(f.title, fnv_str(f.artist, 0)); if (!*f.title) id = 0; if (id != song) { song = id; ch = TRUE; }
            void *tl = 0; i64 pos = 0, end = 0, beg = 0, at = 0; if (SUCCEEDED(get(s, 8, &tl)) && tl) { get(tl, 6, &beg); get(tl, 7, &end); get(tl, 10, &pos); get(tl, 11, &at); REL(tl); }
            i64 now = now_ms(); pos = (pos-beg)/10000; f.dur = (end-beg)/10000; BOOL news = pos != lastPos || at != lastAt; i64 age = (utc()-at)/10000; BOOL stale = at < 125000000000000000LL || age < -5000 || (f.dur > 0 && age > f.dur+60000);
            i64 cur = own+(wasPlay ? (i64)((now-ownAt)*rate) : 0);
            i64 e = pos+(play && !stale ? (i64)(age*rate) : 0), d = e-cur;
            if (ch) cur = news ? e : 0;                          // new title but the old song's clock: it just started
            else if (news && !(pos == lastPos && play && wasPlay && pos > 0)) cur = play == wasPlay && d > -250 && d < 250 ? cur+d*2/3 : e;   // the same position sent again with a newer time is only the player repeating itself
            if (f.dur > 0) cur = MIN2(cur, f.dur); own = cur; ownAt = now; lastPos = pos; lastAt = at; if (play != wasPlay || !f.ok) ch = TRUE; wasPlay = play;
            f.ok = TRUE; f.playing = play; f.pos = cur; f.at = now; f.rate = rate; f.songId = song; }
        REL(s); EnterCriticalSection(&lk); F = f; LeaveCriticalSection(&lk); PostMessageW(g_wnd, WM_FOLLOW, ch, 0);
        idle = f.playing ? 0 : MIN2(idle+1, 5); if (WaitForSingleObject(quit, idle > 3 ? 900 : 400) == 0) break; }
    REL(mgr); return 0; }
void follow_start(void) { if (th) return; if (!lkOk) { InitializeCriticalSection(&lk); lkOk = TRUE; } g_followErr = 0; quit = CreateEventW(0, 1, 0, 0); th = CreateThread(0, 256<<10, run, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0); }
void follow_stop(void) { if (!th) return; SetEvent(quit); WaitForSingleObject(th, 3000); CloseHandle(th); CloseHandle(quit); th = 0; memset(&F, 0, sizeof F); }
void follow_get(Follow *f) { if (!lkOk) { memset(f, 0, sizeof *f); return; } EnterCriticalSection(&lk); *f = F; LeaveCriticalSection(&lk); if (f->ok && f->playing) { f->pos += (i64)((now_ms()-f->at)*f->rate); if (f->dur > 0 && f->pos > f->dur) f->pos = f->dur; } }
void follow_cmd(int c) { InterlockedExchange(&cmd, c); }
