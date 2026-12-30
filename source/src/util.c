#include "common.h"
#include <stdarg.h>
WCHAR g_dir[MAX_PATH];

void u_init(void) {
    WCHAR exe[MAX_PATH]; GetModuleFileNameW(0, exe, MAX_PATH);
    WCHAR *s = wcsrchr(exe, L'\\'); if (s) *s = 0;
    // portable by default: a "data" folder next to the program. Falls back to AppData if that folder is read only.
    _snwprintf(g_dir, MAX_PATH, L"%ls\\data", exe);
    CreateDirectoryW(g_dir, 0);
    WCHAR t[MAX_PATH]; _snwprintf(t, MAX_PATH, L"%ls\\.w%lu", g_dir, GetCurrentProcessId());
    HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, 0);
    if (h == INVALID_HANDLE_VALUE) {
        WCHAR ad[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
        _snwprintf(g_dir, MAX_PATH, L"%ls\\Wisp", ad);
        CreateDirectoryW(g_dir, 0);
    } else CloseHandle(h);
    WCHAR p[MAX_PATH];
    path_data(p, L"lyrics"); CreateDirectoryW(p, 0);
    path_data(p, L"art"); CreateDirectoryW(p, 0);
    path_data(p, L"playlists"); CreateDirectoryW(p, 0);
}
void path_data(WCHAR *out, const WCHAR *name) { _snwprintf(out, MAX_PATH, L"%ls\\%ls", g_dir, name); out[MAX_PATH-1] = 0; }
int w8(const WCHAR *w, char *out, int cap) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, 0, 0);
    if (n <= 0) { // did not fit: cut
        int len = (int)wcslen(w);
        while (len > 0) { len = len*3/4; n = WideCharToMultiByte(CP_UTF8, 0, w, len, out, cap-1, 0, 0); if (n > 0) { out[n] = 0; return n; } }
        out[0] = 0; return 0;
    }
    return n-1;
}
int u8w(const char *s, int n, WCHAR *out, int cap) {
    if (n < 0) n = (int)strlen(s);
    if (n > cap-1) { n = cap-1; while (n > 0 && ((u8)s[n] & 0xC0) == 0x80) n--; }
    int r = n ? MultiByteToWideChar(CP_UTF8, 0, s, n, out, cap-1) : 0;
    out[r] = 0; return r;
}
char *file_read(const WCHAR *path, u32 *len) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD n = GetFileSize(h, 0), got = 0;
    if (n == INVALID_FILE_SIZE || n > 200u<<20) { CloseHandle(h); return 0; }
    char *p = malloc(n+2);
    if (p) { ReadFile(h, p, n, &got, 0); p[got] = p[got+1] = 0; if (len) *len = got; }
    CloseHandle(h); return p;
}
BOOL file_write(const WCHAR *path, const void *data, u32 len) {
    WCHAR tmp[MAX_PATH+8]; _snwprintf(tmp, MAX_PATH+8, L"%ls.tmp", path);
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    DWORD w = 0; BOOL ok = WriteFile(h, data, len, &w, 0) && w == len;
    CloseHandle(h);
    if (ok) ok = MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(tmp);
    return ok;
}
BOOL file_exists(const WCHAR *path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }
u32 fnv(const void *p, int n, u32 h) { const u8 *b = p; if (!h) h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
u32 fnv_str(const char *s, u32 h) { return fnv(s, (int)strlen(s), h); }

static u32 next_cp(const char **ps) {
    const u8 *s = (const u8*)*ps; u32 c = *s;
    if (!c) return 0;
    if (c < 0x80) { *ps += 1; return c; }
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    c = n == 3 ? c&7 : n == 2 ? c&15 : n == 1 ? c&31 : c;
    int i; for (i = 1; i <= n && (s[i]&0xC0) == 0x80; i++) c = c<<6 | (s[i]&63);
    *ps += i; return c;
}
static u32 fold_far(const char **s);
static inline u32 nx(const char **s) { u8 a = (u8)**s; if (a && a < 0x80) { ++*s; return a >= 'A' && a <= 'Z' ? a+32 : a; } return a ? fold_far(s) : 0; }
u32 fold_next(const char **s) { return nx(s); }
static u32 fold_far(const char **s) {
    u32 c = next_cp(s);
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? c+32 : c;
    if (c >= 0xC0 && c < 0x180) {
        static const char t[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypyaaaaaaccccccccddddeeeeeeeeeegggg"
            "gggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
        return c-0xC0 < sizeof t-1 ? (u8)t[c-0xC0] : c;
    }
    if (c == 0x2019 || c == 0x2018) return '\'';
    if (c >= 0x3040 && c < 0xA000) return c;     // kana and Chinese characters have no case
    if (c < 0x10000) { WCHAR w = (WCHAR)c; CharLowerBuffW(&w, 1); return w; }
    return c;
}
int fold_cmp(const char *a, const char *b) {
    for (;;) { u32 x = nx(&a), y = nx(&b); if (x != y) return x < y ? -1 : 1; if (!x) return 0; }
}
u64 fold_key(const char *s) { u64 k = 0; for (int i = 56; i >= 0; i -= 8) { u32 c = nx(&s); if (!c) break; k |= (u64)MIN2(c, 255)<<i; if (c >= 255) break; } return k; }
typedef struct { u64 k; int i; } SKey; 
void sort_idx(int *v, int n, u64 (*key)(int), int (*cmp)(const void*, const void*)) { // by key first, one byte at a time, then the songs with equal keys by cmp
    SKey *s = malloc((2*(size_t)n+1)*sizeof *s), *d = s+n, *mem = s; if (!s) return; u32 (*cnt)[256] = calloc(8, sizeof *cnt); if (!cnt) { free(s); return; }
    for (int i = 0; i < n; i++) { s[i] = (SKey){ key(v[i]), v[i] }; for (int b = 0; b < 8; b++) cnt[b][s[i].k>>b*8&255]++; }
    for (int b = 0; b < 8 && n; b++) { u32 *c = cnt[b], at = 0; if (c[s[0].k>>b*8&255] == (u32)n) continue; for (int i = 0; i < 256; i++) { u32 t = c[i]; c[i] = at; at += t; } for (int i = 0; i < n; i++) d[c[s[i].k>>b*8&255]++] = s[i]; SKey *t = s; s = d; d = t; }
    for (int i = 0; i < n; i++) v[i] = s[i].i;
    int *q = (int*)d; for (int a = 0, e; a < n; a = e) { for (e = a+1; e < n && s[e].k == s[a].k; e++); int m = e-a, *x = v+a, *y = q; if (m < 2) continue;      // stable merge sort of one run
        for (int g = 0; g < m; g += 6) for (int i = g+1; i < m && i < g+6; i++) { int t = x[i], k = i; for (; k > g && cmp(x+k-1, &t) > 0; k--) x[k] = x[k-1]; x[k] = t; }
        for (int w = 6; w < m; w *= 2) { for (int g = 0; g < m; g += 2*w) { int h = MIN2(g+w, m), z = MIN2(g+2*w, m), i = g, k = h, o = g; if (h < z && cmp(x+h-1, x+h) > 0) while (i < h && k < z) y[o++] = cmp(x+i, x+k) > 0 ? x[k++] : x[i++]; memcpy(y+o, x+i, (h-i)*sizeof(int)); o += h-i; memcpy(y+o, x+k, (z-k)*sizeof(int)); } int *t = x; x = y; y = t; }
        if (x != v+a) memcpy(v+a, x, m*sizeof(int)); }
    free(cnt); free(mem); }
BOOL fold_has(const char *hay, const char *needle) {
    const char *q = needle; u32 f = nx(&q); if (!f) return TRUE;
    while (*hay) {
        u32 c = nx(&hay);
        if (c == f) { const char *a = hay, *b = q; for (;;) { u32 y = nx(&b); if (!y) return TRUE; if (nx(&a) != y) break; } }
    }
    return FALSE;
}
i64 now_ms(void) { static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart/(f.QuadPart/1000); }

HANDLE spawn_self_pipe(const WCHAR *args, HANDLE *rd) {
    WCHAR exe[MAX_PATH]; GetModuleFileNameW(0, exe, MAX_PATH);
    int n = (int)wcslen(args) + MAX_PATH + 8; WCHAR *cmd = malloc(n*2);
    _snwprintf(cmd, n, L"\"%ls\" %ls", exe, args);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; HANDLE wr = 0;
    if (rd) {
        SECURITY_ATTRIBUTES sa = { sizeof sa, 0, TRUE };
        CreatePipe(rd, &wr, &sa, 0); SetHandleInformation(*rd, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr;
    }
    BOOL ok = CreateProcessW(exe, cmd, 0, 0, rd != 0, BELOW_NORMAL_PRIORITY_CLASS, 0, 0, &si, &pi);
    free(cmd); if (wr) CloseHandle(wr);
    if (!ok) { if (rd) { CloseHandle(*rd); *rd = 0; } return 0; }
    CloseHandle(pi.hThread); return pi.hProcess;
}
HANDLE spawn_self(const WCHAR *args) { return spawn_self_pipe(args, 0); }
void str_add(Str *s, const char *p, int n) {
    if (n < 0) n = (int)strlen(p);
    if (s->n+n+1 > s->cap) { s->cap = (s->n+n+1)*3/2+64; s->p = realloc(s->p, s->cap); }
    memcpy(s->p+s->n, p, n); s->n += n; s->p[s->n] = 0;
}
void str_fmt(Str *s, const char *f, ...) { char b[2048]; va_list v; va_start(v, f); int n = _vsnprintf(b, sizeof b, f, v); va_end(v); if (n < 0) n = sizeof b; str_add(s, b, n); }
