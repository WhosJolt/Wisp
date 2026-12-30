#include "common.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "../third/stb_image.h"
static char *blob; static u32 *hidx; static u32 hmask;
Track *T; int nT; Art *A; int nA; char *P = "";
int *albumOrder, nAlbums, *artistOrder, nArtists; Group *albums, *artists; u8 *fav;

void lib_free(void) { free(blob); free(albumOrder); free(albums); free(artistOrder); free(artists); free(fav); free(hidx);
    blob = 0; albumOrder = artistOrder = 0; albums = artists = 0; fav = 0; hidx = 0; T = 0; A = 0; nT = nA = nAlbums = nArtists = 0; P = ""; }
static int cmp_album(const void *a, const void *b) { const Track *x = T+*(int*)a, *y = T+*(int*)b;
    int c = x->album == y->album ? 0 : fold_cmp(P+x->album, P+y->album); if (c) return c;
    c = x->albumArtist == y->albumArtist ? 0 : fold_cmp(P+x->albumArtist, P+y->albumArtist); if (c) return c;
    if (x->track != y->track) return x->track < y->track ? -1 : 1; return fold_cmp(P+x->title, P+y->title); }
static int cmp_artist(const void *a, const void *b) { const Track *x = T+*(int*)a, *y = T+*(int*)b; return x->artist == y->artist ? 0 : fold_cmp(P+x->artist, P+y->artist); }
static u32 path_hash(const char *s) { u32 h = 0; while (*s) { h = (h^fold_next(&s))*16777619u; h ^= h>>15; } return h ? h : 1; }
static u64 key_album(int i) { return fold_key(P+T[i].album); } static u64 key_artist(int i) { return fold_key(P+T[i].artist); }
BOOL lib_load(void) {
    lib_free(); WCHAR p[MAX_PATH]; path_data(p, L"library.bin"); u32 len; blob = file_read(p, &len); if (!blob) return FALSE;
    LibHead *h = (LibHead*)blob;
    if (len < sizeof *h || h->magic != LIB_MAGIC || h->ver != LIB_VER || h->nTracks > 1000000 || h->nArts > 1000000 || (u64)sizeof *h + (u64)h->nTracks*sizeof(Track) + (u64)h->nArts*sizeof(Art) + h->strLen != len) { lib_free(); return FALSE; }
    nT = h->nTracks; nA = h->nArts; T = (Track*)(h+1); A = (Art*)(T+nT); P = (char*)(A+nA);
    for (int i = 0; i < nT; i++) { u32 *o = &T[i].path; for (int k = 0; k < 5; k++) if (o[k] >= h->strLen) { lib_free(); return FALSE; } if (T[i].art >= nA) T[i].art = -1; }
    albumOrder = malloc((nT+1)*sizeof(int)); artistOrder = malloc((nT+1)*sizeof(int)); int m = 0;
    for (int i = 0; i < nT; i++) artistOrder[i] = i; sort_idx(artistOrder, nT, key_album, cmp_album);   // both lists start in album order
    for (int i = 0; i < nT; i++) if (P[T[artistOrder[i]].album]) albumOrder[m++] = artistOrder[i]; sort_idx(artistOrder, nT, key_artist, cmp_artist);
    for (int pass = 0; pass < 2; pass++) { nAlbums = 0; for (int i = 0; i < m; i++) { Track *t = T+albumOrder[i], *q = i ? T+albumOrder[i-1] : 0;
            if (!q || q->album != t->album || q->albumArtist != t->albumArtist) { if (pass) albums[nAlbums] = (Group){ i, 0 }; nAlbums++; } if (pass) albums[nAlbums-1].count++; }
        if (!pass) albums = malloc((nAlbums+1)*sizeof(Group)); }
    for (int pass = 0; pass < 2; pass++) { nArtists = 0; for (int i = 0; i < nT; i++) { if (!i || T[artistOrder[i-1]].artist != T[artistOrder[i]].artist) { if (pass) artists[nArtists] = (Group){ i, 0 }; nArtists++; } if (pass) artists[nArtists-1].count++; }
        if (!pass) artists = malloc((nArtists+1)*sizeof(Group)); }
    u32 sz = 16; while (sz < (u32)nT*2) sz *= 2; hmask = sz-1; hidx = calloc(sz, 4);
    for (int i = 0; i < nT; i++) { u32 k = path_hash(P+T[i].path)&hmask; while (hidx[k]) k = (k+1)&hmask; hidx[k] = i+1; }
    fav = calloc(nT/8+1, 1); fav_load();
    return TRUE;
}
int lib_find(const char *path) { if (!hidx) return -1; for (u32 k = path_hash(path)&hmask; hidx[k]; k = (k+1)&hmask) if (!fold_cmp(P+T[hidx[k]-1].path, path)) return hidx[k]-1; return -1; }
static Str fold; static i64 foldAt;   // the settings page asks for every strip it paints: go to the disk once a second at most
void folders_get(Str *o) { if (!fold.p || now_ms()-foldAt > 1000) { fold.n = 0; str_add(&fold, "", 0); WCHAR p[MAX_PATH]; path_data(p, L"folders.txt"); u32 n; char *t = file_read(p, &n); if (t) { for (char *l = strtok(t, "\r\n"); l; l = strtok(0, "\r\n")) if (*l) { str_add(&fold, l, -1); str_add(&fold, "\n", 1); } free(t); } foldAt = now_ms(); } str_add(o, fold.p, fold.n); }
void folders_set(const char *t) { WCHAR p[MAX_PATH]; path_data(p, L"folders.txt"); file_write(p, t, (u32)strlen(t)); foldAt = -1000000; }

// ---- pictures
u32 *jpg_load(const WCHAR *path, int size) {
    u32 len; char *f = file_read(path, &len); if (!f) return 0; int w, h, c; u8 *d = stbi_load_from_memory((u8*)f, len, &w, &h, &c, 4); free(f); if (!d) return 0;
    u32 *s = (u32*)d; for (int i = 0; i < w*h; i++) s[i] = (s[i]&0xFF00)|(s[i]>>16&255)|(s[i]&255)<<16;
    u32 *o = malloc((size_t)size*size*4); scale_img(s, w, h, o, size, size); stbi_image_free(d); return o;
}
u32 *art_load(int art, int size) { if (art < 0 || art >= nA) return 0; WCHAR n[40], p[MAX_PATH]; _snwprintf(n, 40, L"art\\%08x.jpg", A[art].hash); path_data(p, n); return jpg_load(p, size); }
static struct { int art, size; u32 used; u32 *px; } TC[48]; static u32 tcTick;
void thumbs_free(void) { for (int i = 0; i < COUNT(TC); i++) { free(TC[i].px); TC[i].px = 0; TC[i].art = -1; } }
static const u32 *thumb_keep(int art, int size, u32 *px) { int old = 0; for (int i = 1; i < COUNT(TC) && TC[old].px; i++) if (!TC[i].px || TC[i].used < TC[old].used) old = i; free(TC[old].px); TC[old].px = px; TC[old].art = art; TC[old].size = size; TC[old].used = ++tcTick; return px; }
static struct { int art[COUNT(TC)], n, size; u32 *px[COUNT(TC)]; LONG next; } WJ;
static DWORD WINAPI want_job(void *u) { for (int i; (i = InterlockedIncrement(&WJ.next)-1) < WJ.n;) WJ.px[i] = art_load(WJ.art[i], WJ.size); return u != 0; }
void thumbs_want(const int *art, int n, int size) {
    if (size <= THUMB*3/2) return; WJ.n = 0; WJ.next = 0; WJ.size = size;
    for (int i = 0; i < n && i < COUNT(TC); i++) { BOOL have = art[i] < 0 || art[i] >= nA; for (int k = 0; k < COUNT(TC) && !have; k++) if (TC[k].px && TC[k].art == art[i] && TC[k].size == size) { TC[k].used = ++tcTick; have = TRUE; } for (int k = 0; k < WJ.n && !have; k++) have = WJ.art[k] == art[i]; if (!have) WJ.art[WJ.n++] = art[i]; }
    if (WJ.n < 2) return; SYSTEM_INFO si; GetSystemInfo(&si); HANDLE h[5]; int m = 0; while (m < 5 && m+1 < WJ.n && m+1 < (int)si.dwNumberOfProcessors) { h[m] = CreateThread(0, 256<<10, want_job, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0); if (!h[m]) break; m++; }
    want_job(0); if (m) WaitForMultipleObjects(m, h, TRUE, INFINITE); while (m) CloseHandle(h[--m]);
    for (int i = 0; i < WJ.n; i++) if (WJ.px[i]) thumb_keep(WJ.art[i], size, WJ.px[i]); }
const u32 *thumb_get(int art, int size, float dummy) {          // rows: from the small-thumbs file. albums page: from the jpg
    (void)dummy; if (art < 0 || art >= nA) return 0;
    for (int i = 0; i < COUNT(TC); i++) if (TC[i].px && TC[i].art == art && TC[i].size == size) { TC[i].used = ++tcTick; return TC[i].px; }
    u32 *px = 0;
    if (size <= THUMB*3/2) { WCHAR p[MAX_PATH]; path_data(p, L"art\\thumbs.bin"); HANDLE h = CreateFileW(p, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE) { static u16 b[THUMB*THUMB]; DWORD got = 0; SetFilePointer(h, art*(int)sizeof b, 0, FILE_BEGIN); ReadFile(h, b, sizeof b, &got, 0); CloseHandle(h);
            if (got == sizeof b) { u32 *s = malloc(THUMB*THUMB*4); for (int i = 0; i < THUMB*THUMB; i++) { u32 v = b[i], r = v>>11, g = v>>5&63, q = v&31; s[i] = RGBX(r<<3|r>>2, g<<2|g>>4, q<<3|q>>2); }
                px = malloc((size_t)size*size*4); scale_img(s, THUMB, THUMB, px, size, size); free(s); } } }
    if (!px) px = art_load(art, size);
    return px ? thumb_keep(art, size, px) : 0;
}
// ---- playlists: ordinary .m3u8 files in data\playlists
Playlist *PL; int nPL;
static void pl_path(WCHAR *o, const char *name) { WCHAR n[160], r[200]; u8w(name, -1, n, 160); _snwprintf(r, 200, L"playlists\\%ls.m3u8", n); path_data(o, r); }
static int cmp_pl(const void *a, const void *b) { const Playlist *x = a, *y = b; int fx = !strcmp(x->name, "Favorites"), fy = !strcmp(y->name, "Favorites"); return fx != fy ? fy-fx : fold_cmp(x->name, y->name); }
void pl_scan(void) { free(PL); PL = 0; nPL = 0; WCHAR p[MAX_PATH]; path_data(p, L"playlists\\*.m3u8"); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(p, &fd);
    if (h != INVALID_HANDLE_VALUE) { do { int n = (int)wcslen(fd.cFileName); if (n < 6) continue; fd.cFileName[n-5] = 0; PL = realloc(PL, (nPL+1)*sizeof *PL); w8(fd.cFileName, PL[nPL].name, sizeof PL->name); nPL++; } while (FindNextFileW(h, &fd)); FindClose(h); }
    qsort(PL, nPL, sizeof *PL, cmp_pl); }
static int *read_list(const char *name, int *count) { WCHAR p[MAX_PATH]; pl_path(p, name); char *t = file_read(p, 0); int n = 0, cap = 0, *o = 0;
    if (t) { char *q = t; if (!strncmp(q, "\xEF\xBB\xBF", 3)) q += 3; for (char *l = strtok(q, "\r\n"); l; l = strtok(0, "\r\n")) { if (*l == '#') continue; int k = lib_find(l); if (k < 0) continue; if (n == cap) { cap = cap*2+16; o = realloc(o, cap*sizeof(int)); } o[n++] = k; } free(t); }
    *count = n; return o; }
int *pl_load(int i, int *c) { return read_list(PL[i].name, c); }
static void write_list(const char *name, const int *idx, int count) { // songs whose file is missing right now are kept
    WCHAR p[MAX_PATH]; pl_path(p, name); Str s = {0}; str_add(&s, "#EXTM3U\n", -1); for (int k = 0; k < count; k++) { str_add(&s, P+T[idx[k]].path, -1); str_add(&s, "\n", 1); }
    char *t = file_read(p, 0); if (t) { for (char *l = strtok(t, "\r\n"); l; l = strtok(0, "\r\n")) if (*l != '#' && (u8)*l != 0xEF && lib_find(l) < 0) { str_add(&s, l, -1); str_add(&s, "\n", 1); } free(t); }
    file_write(p, s.p, s.n); free(s.p); }
void pl_save(int i, const int *idx, int count) { write_list(PL[i].name, idx, count); if (!strcmp(PL[i].name, "Favorites")) fav_load(); }
void pl_add(int i, int t) { int n, *o = pl_load(i, &n); o = realloc(o, (n+1)*sizeof(int)); o[n] = t; pl_save(i, o, n+1); free(o); }
static BOOL good_name(const char *in, char *o, int cap) { int n = 0; while (*in == ' ') in++; for (; *in && n < cap-1; in++) if (!strchr("\\/:*?\"<>|", *in) && (u8)*in >= 32) o[n++] = *in; while (n && (o[n-1] == ' ' || o[n-1] == '.')) n--; while (n && ((u8)o[n-1]&0xC0) == 0x80 && n >= cap-4) n--; o[n] = 0; return n > 0; }
int pl_create(const char *name) { char b[80], c[96]; if (!good_name(name, b, 80)) strcpy(b, "New playlist"); strcpy(c, b); WCHAR p[MAX_PATH]; for (int k = 2;; k++) { pl_path(p, c); if (!file_exists(p)) break; snprintf(c, 96, "%s %d", b, k); }
    file_write(p, "#EXTM3U\n", 8); pl_scan(); for (int i = 0; i < nPL; i++) if (!strcmp(PL[i].name, c)) return i; return -1; }
void pl_delete(int i) { WCHAR p[MAX_PATH]; pl_path(p, PL[i].name); DeleteFileW(p); pl_scan(); fav_load(); }
BOOL pl_rename(int i, const char *name) { char b[80]; if (!good_name(name, b, 80) || !strcmp(b, PL[i].name)) return FALSE; WCHAR p[MAX_PATH], q[MAX_PATH]; pl_path(p, PL[i].name); pl_path(q, b); BOOL ok = MoveFileW(p, q); pl_scan(); return ok; }
void fav_load(void) { if (!fav) return; memset(fav, 0, nT/8+1); int n, *o = read_list("Favorites", &n); for (int i = 0; i < n; i++) fav[o[i]>>3] |= 1<<(o[i]&7); free(o); }
void fav_toggle(int t) { int n, *o = read_list("Favorites", &n), k = 0, had = 0; for (int i = 0; i < n; i++) if (o[i] == t) had = 1; else o[k++] = o[i]; if (!had) { o = realloc(o, (n+1)*sizeof(int)); o[k++] = t; } write_list("Favorites", o, k); free(o); pl_scan(); fav_load(); }
