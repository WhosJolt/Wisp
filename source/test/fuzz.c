// feeds broken song files and broken lyrics to the parsers; every allocation ends at a guard page, so any overrun crashes at once
#include "../src/common.h"
#undef malloc
#undef free
#undef calloc
#undef realloc
#undef _strdup
void *gmalloc(size_t n) { size_t p = (n+4095+16)/4096*4096; char *b = VirtualAlloc(0, p+4096, MEM_RESERVE, PAGE_NOACCESS); if (!b || !VirtualAlloc(b, p, MEM_COMMIT, PAGE_READWRITE)) return 0; char *r = b+p-n; ((size_t*)b)[0] = n; memset(b+8, 0xCD, p-8 > 64 ? 8 : 0); memset(r, 0xDD, n); if ((char*)b+8 > r) abort(); return r; }
static char *base_of(void *p) { return (char*)(((ULONG_PTR)p-1)&~(ULONG_PTR)4095); }
static char *root(void *p) { MEMORY_BASIC_INFORMATION m; VirtualQuery(p == (void*)(((ULONG_PTR)p)&~4095) ? (char*)p-1 : p, &m, sizeof m); return m.AllocationBase; }
void gfree(void *p) { if (p) VirtualFree(root(p), 0, MEM_RELEASE); }
void *gcalloc(size_t a, size_t b) { void *p = gmalloc(a*b); if (p) memset(p, 0, a*b); return p; }
void *grealloc(void *p, size_t n) { void *q = gmalloc(n); if (p && q) { size_t o = *(size_t*)root(p); memcpy(q, p, o < n ? o : n); } gfree(p); return q; }
char *gstrdup(const char *s) { size_t n = strlen(s)+1; return memcpy(gmalloc(n), s, n); }
#define malloc gmalloc
#define free gfree
#define calloc gcalloc
#define realloc grealloc
#define _strdup gstrdup
HWND g_wnd; Now N; u32 g_accent;
#include "../src/lyrics.c"
#undef ID
static u32 rs = 1; static u32 rnd(void) { rs ^= rs<<13; rs ^= rs>>17; rs ^= rs<<5; return rs; }
static void mutate(u8 *b, u32 n, int text) { int k = 1+rnd()%12; while (k--) { u32 i = rnd()%n; switch (rnd()%5) { case 0: b[i] = rnd(); break; case 1: b[i] ^= 1<<(rnd()&7); break; case 2: if (i+4 < n) *(u32*)(b+i) = rnd()&1 ? 0xFFFFFFFF : 0x7FFFFFF0; break; case 3: b[i] = text ? "[]<>:\"'\\-{},\n 0"[rnd()%16] : 0; break; case 4: { u32 j = rnd()%n, l = rnd()%40; if (i+l < n && j+l < n) memmove(b+i, b+j, l); } } } }
int wmain(int argc, WCHAR **argv) { int secs = _wtoi(argv[1]); rs = _wtoi(argv[2])*7919+1; DWORD t0 = GetTickCount(); int runs = 0;
    const WCHAR *tmpn = argv[3]; int nf = argc-4;
    for (; GetTickCount()-t0 < (DWORD)secs*1000; runs++) { int f = rnd()%nf; HANDLE h = CreateFileW(argv[4+f], GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) { printf("no file\n"); return 1; } DWORD n = GetFileSize(h, 0), g; if (n > 150000) n = 150000; static u8 b[150002]; ReadFile(h, b, n, &g, 0); CloseHandle(h); const WCHAR *e = wcsrchr(argv[4+f], '.'); BOOL text = !wcscmp(e, L".lrc") || !wcscmp(e, L".json") || !wcscmp(e, L".yaml");
        if (runs >= nf*2) { if (text) { mutate(b, n, 1); if (rnd()%4 == 0) n = rnd()%n; } else { if (n > 3000 && rnd()%2) mutate(b, 3000, 0); else mutate(b, n, 0); if (rnd()%8 == 0) n = rnd()%n+1; } }
        if (!wcscmp(e, L".lrc")) { char *c = gmalloc(n+1); memcpy(c, b, n); c[n] = 0; lyr_parse(c, 60000); for (int i = 0; i < L.nLine; i++) { if (L.line[i].text+L.line[i].len > L.nTxt || L.line[i].word+L.line[i].nWord > L.nWord) { printf("BAD line\n"); return 2; } } lyr_line_at(3000); gfree(c); char tt[512], aa[512]; strncpy(tt, (char*)b, 400); tt[400] = 0; strncpy(aa, (char*)b+n/2, 400); aa[400] = 0; clean_title(tt, aa, 512); }
        else if (text) { char *c = gmalloc(n+1); memcpy(c, b, n); c[n] = 0; if (!wcscmp(e, L".yaml")) { char *r = yaml_lrc(c); if (r) { lyr_parse(r, 0); gfree(r); } } else { const char *s = js_ws(c); if (*s == '[') for (s = js_ws(s+1); *s == '{';) { score(s, "Satellite Hours", "Juno Field", 180000); char *r = to_lrc(s); gfree(r); s = js_ws(js_skip(s)); if (*s != ',') break; s = js_ws(s+1); } } gfree(c); }
        else { file_write(tmpn, b, n); static Tags t; memset(&t, 0, sizeof t); t.wantLyr = rnd()&1; tags_read(tmpn, &t); tags_free(&t); } }
    printf("ok, %d broken inputs\n", runs); return 0; }
