// Runs as a separate, short-lived copy of the program: reads tags and covers, writes data\library.bin, exits.
// Everything heavy it loads (picture decoding, big files) goes away with it.
#include "common.h"
#include <wincodec.h>
static BYTE *rd_at(HANDLE f, u64 off, u32 n) { BYTE *b = malloc(n+2); LARGE_INTEGER o; o.QuadPart = off; DWORD g = 0; if (!b) return 0; if (!SetFilePointerEx(f, o, 0, 0) || !ReadFile(f, b, n, &g, 0) || g != n) { free(b); return 0; } b[n] = b[n+1] = 0; return b; }
static u32 be32(const u8 *p) { return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; } static u32 be24(const u8 *p) { return p[0]<<16|p[1]<<8|p[2]; } static u32 le32(const u8 *p) { return (u32)p[3]<<24|p[2]<<16|p[1]<<8|p[0]; }
static u32 ss32(const u8 *p) { return (p[0]&127)<<21|(p[1]&127)<<14|(p[2]&127)<<7|(p[3]&127); }
static void put(char *d, const char *s, int n) { if (*d) return; while (n && (*s == ' ' || *s == '\n' || *s == '\r')) s++, n--; if (n > 511) n = 511; memcpy(d, s, n); d[n] = 0; while (n && ((u8)d[n-1] <= ' ')) d[--n] = 0; for (int i = 0; i < n; i++) if ((u8)d[i] < 32) d[i] = ' '; WCHAR w[512]; if (n && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, d, n, w, 512)) { int k = MultiByteToWideChar(CP_ACP, 0, d, n, w, 511); w[k] = 0; w8(w, d, 512); } }
static char *id3txt(const u8 *p, int n, int enc) { WCHAR *w = malloc((n+2)*2); int k = 0; // -> utf8
    if (enc == 1 || enc == 2) { int be = enc == 2; if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) p += 2, n -= 2, be = 0; else if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) p += 2, n -= 2, be = 1; for (; k < n/2; k++) { WCHAR c = be ? p[k*2]<<8|p[k*2+1] : p[k*2+1]<<8|p[k*2]; if (!c) break; w[k] = c; } }
    else k = MultiByteToWideChar(enc == 3 ? CP_UTF8 : CP_ACP, 0, (char*)p, (int)strnlen((char*)p, n), w, n+1);
    char *o = malloc(k*3+1); k = k ? WideCharToMultiByte(CP_UTF8, 0, w, k, o, k*3, 0, 0) : 0; o[k] = 0; free(w); return o; }
static int id3skip(const u8 *p, int n, int enc) { int i = 0; if (enc == 1 || enc == 2) { for (; i+1 < n; i += 2) if (!p[i] && !p[i+1]) return i+2; } else for (; i < n; i++) if (!p[i]) return i+1; return n; }
static void set_pic(Tags *t, const u8 *p, u32 n) { if (t->pic || n < 64) return; t->pic = malloc(n); memcpy(t->pic, p, n); t->picLen = n; }
static void sylt(Tags *t, const u8 *p, int n) { if (n < 7 || p[4] != 2 || (p[5] != 1 && p[5] != 0)) return; int enc = p[0]; p += 6; n -= 6; int k = id3skip(p, n, enc); p += k; n -= k; Str s = {0}; BOOL open = FALSE; int words = 0;
    while (n > 5) { k = id3skip(p, n, enc); char *x = id3txt(p, k, enc); p += k; n -= k; if (n < 4) { free(x); break; } u32 ms = be32(p); p += 4; n -= 4; char *q = x; if (*q == '\n' || *q == '\r' || !open) { while (*q == '\n' || *q == '\r') q++; str_fmt(&s, "\n[%02u:%02u.%03u]", ms/60000, ms/1000%60, ms%1000); open = TRUE; } else words++; str_fmt(&s, "<%02u:%02u.%03u>%s", ms/60000, ms/1000%60, ms%1000, q); free(x); }
    if (s.p) { free(t->lyr); t->lyr = s.p; t->lyrSynced = 1; } }
static u32 id3v2(HANDLE f, u64 off, Tags *t) { u8 *h = rd_at(f, off, 10); if (!h) return 0; if (memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4) { free(h); return 0; }
    int ver = h[3], fl = h[5]; u32 sz = ss32(h+6); free(h); if (sz > 64u<<20) return sz+10; u8 *b = rd_at(f, off+10, sz); if (!b) return sz+10; u32 n = sz;
    if ((fl&0x80) && ver < 4) { u32 o = 0; for (u32 i = 0; i < n; i++) { b[o++] = b[i]; if (b[i] == 0xFF && i+1 < n && !b[i+1]) i++; } n = o; }
    u32 i = 0; if ((fl&0x40) && ver > 2) i = ver == 4 ? ss32(b) : be32(b)+4; int hs = ver == 2 ? 6 : 10;
    while (i+hs < n && b[i]) { u8 *q = b+i; u32 z = ver == 2 ? be24(q+3) : ver == 4 ? ss32(q+4) : be32(q+4); if (z > n-i-hs || !z) break; u8 *p = q+hs; int m = (int)z; u8 *un = 0;
        if (ver == 4) { if (q[9]&1) p += 4, m -= 4; if ((q[9]&2) && m > 0) { un = malloc(m); int o = 0; for (int k = 0; k < m; k++) { un[o++] = p[k]; if (p[k] == 0xFF && k+1 < m && !p[k+1]) k++; } p = un; m = o; } }
        #define ID(a,c) (ver == 2 ? !memcmp(q, c, 3) : !memcmp(q, a, 4))
        if (m > 1) { if (q[0] == 'T') { char *s = id3txt(p+1, m-1, p[0]); int l = (int)strlen(s); if (ID("TIT2","TT2")) put(t->title, s, l); else if (ID("TPE1","TP1")) put(t->artist, s, l); else if (ID("TPE2","TP2")) put(t->albumArtist, s, l); else if (ID("TALB","TAL")) put(t->album, s, l); else if (ID("TRCK","TRK")) t->track = atoi(s); else if (ID("TDRC","TYE") || !memcmp(q, "TYER", 4)) t->year = atoi(s); free(s); }
            else if (ID("APIC","PIC") && m > 8) { int e = p[0], k = ver == 2 ? 5 : 1+(int)strnlen((char*)p+1, m-2)+2; if (k < m) { k += id3skip(p+k, m-k, e); if (k < m) set_pic(t, p+k, m-k); } }
            else if (t->wantLyr && ID("USLT","ULT") && m > 5 && !t->lyr) { int k = 4+id3skip(p+4, m-4, p[0]); if (k < m) { t->lyr = id3txt(p+k, m-k, p[0]); t->lyrSynced = strstr(t->lyr, "[0") != 0; } }
            else if (t->wantLyr && ID("SYLT","SLT")) sylt(t, p, m); }
        free(un); i += hs+z; }
    free(b); return sz+10; }
static u8 *b64(const char *s, int n, u32 *out) { static const char T64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; u8 *o = malloc(n*3/4+4); u32 v = 0, k = 0; int b = 0; for (int i = 0; i < n; i++) { const char *q = s[i] ? strchr(T64, s[i]) : 0; if (!q) continue; v = v<<6|(u32)(q-T64); if ((b += 6) >= 8) o[k++] = v>>(b -= 8); } *out = k; return o; }
static void flacpic(Tags *t, const u8 *p, u32 n) { if (n < 32) return; u32 i = 4, l = be32(p+i); if (l > n) return; i += 4+l; if (i+4 > n) return; l = be32(p+i); if (l > n) return; i += 4+l+16; if (i+4 > n) return; l = be32(p+i); i += 4; if (l <= n-i) set_pic(t, p+i, l); }
static void vcomment(Tags *t, const u8 *p, u32 n) { if (n < 8) return; u32 i = 4+le32(p); if (i+4 > n || i < 4) return; u32 c = le32(p+i); i += 4;
    while (c-- && i+4 <= n) { u32 l = le32(p+i); i += 4; if (l > n-i) break; const char *s = (char*)p+i; i += l; const char *q = memchr(s, '=', l); if (!q) continue; int k = (int)(q-s), m = l-k-1; q++;
        #define VC(x) (k == (int)strlen(x) && !_strnicmp(s, x, k))
        if (VC("TITLE")) put(t->title, q, m); else if (VC("ARTIST")) put(t->artist, q, m); else if (VC("ALBUM")) put(t->album, q, m); else if (VC("ALBUMARTIST") || VC("ALBUM ARTIST")) put(t->albumArtist, q, m); else if (VC("TRACKNUMBER")) t->track = atoi(q); else if (VC("DATE") || VC("YEAR")) t->year = atoi(q);
        else if (VC("METADATA_BLOCK_PICTURE")) { u32 z; u8 *b = b64(q, m, &z); flacpic(t, b, z); free(b); }
        else if (t->wantLyr && (VC("LYRICS") || VC("SYNCEDLYRICS") || VC("UNSYNCEDLYRICS")) && (!t->lyr || VC("SYNCEDLYRICS"))) { free(t->lyr); t->lyr = malloc(m+1); memcpy(t->lyr, q, m); t->lyr[m] = 0; t->lyrSynced = strstr(t->lyr, "[0") != 0; } } }
static void flac(HANDLE f, u64 off, Tags *t) { off += 4; for (int k = 0; k < 200; k++) { u8 *h = rd_at(f, off, 4); if (!h) return; int ty = h[0]&127, last = h[0]>>7; u32 n = be24(h+1); free(h); off += 4;
        if (ty == 0 || ty == 4 || ty == 6) { u8 *b = rd_at(f, off, n); if (!b) return; if (ty == 0 && n >= 18) { u32 r = be32(b+10)>>12; u64 s = (u64)(b[13]&15)<<32|be32(b+14); if (r) t->dur = (u32)(s*1000/r); } else if (ty == 4) vcomment(t, b, n); else if (ty == 6) flacpic(t, b, n); free(b); }
        off += n; if (last) return; } }
static void ogg(HANDLE f, u64 fsz, Tags *t) { u32 all = (u32)MIN2(fsz, 16u<<20), want = MIN2(all, 256u<<10); u8 *b; Str pk = {0}; int npk; u32 i, rate, pre; BOOL done;
    more: b = rd_at(f, 0, want); if (!b) { free(pk.p); return; } npk = 0; i = rate = pre = 0; done = FALSE; pk.n = 0;
    while (!done && i+27 < want && !memcmp(b+i, "OggS", 4)) { int ns = b[i+26]; u32 d = i+27+ns; if (d > want) break; for (int k = 0; k < ns && !done; k++) { int l = b[i+27+k]; if (d+l > want) { done = TRUE; break; } str_add(&pk, (char*)b+d, l); d += l;
                if (l < 255) { u8 *p = (u8*)pk.p; if (npk == 0) { if (pk.n > 16 && !memcmp(p, "\1vorbis", 7)) rate = le32(p+12); else if (pk.n > 12 && !memcmp(p, "OpusHead", 8)) { rate = 48000; pre = p[10]|p[11]<<8; } } else if (npk == 1) { if (pk.n > 7 && !memcmp(p, "\3vorbis", 7)) vcomment(t, p+7, pk.n-7); else if (pk.n > 8 && !memcmp(p, "OpusTags", 8)) vcomment(t, p+8, pk.n-8); done = TRUE; } npk++; pk.n = 0; } } i = d; }
    free(b); if (npk < 2 && want < all) { want = all; goto more; } // the tags are nearly always in the first 256 KB
    free(pk.p); u32 tl = (u32)MIN2(fsz, 70000); b = rd_at(f, fsz-tl, tl); if (b && rate) for (int k = (int)tl-14; k >= 0; k--) if (!memcmp(b+k, "OggS", 4)) { u64 g = le32(b+k+6)|(u64)le32(b+k+10)<<32; if ((i64)g > 0) { t->dur = (u32)((g-pre)*1000/rate); break; } } free(b); }
static void mp4(HANDLE f, u64 off, u64 end, Tags *t, int depth, u32 parent) { while (off+8 <= end) { u8 *h = rd_at(f, off, 16 > end-off ? 8 : 16); if (!h) return; u64 n = be32(h); u32 ty = be32(h+4); int hs = 8; if (n == 1 && end-off >= 16) { n = (u64)be32(h+8)<<32|be32(h+12); hs = 16; } else if (!n) n = end-off; free(h); if (n < (u32)hs || n > end-off) return; u64 q = off+hs, e = off+n;
        #define CC(a,b_,c,d) ((u32)(u8)(a)<<24|(u32)(b_)<<16|(u32)(c)<<8|(u32)(d))
        if (ty == CC('m','o','o','v') || ty == CC('u','d','t','a') || ty == CC('i','l','s','t')) { if (depth < 8) mp4(f, q, e, t, depth+1, ty); } else if (ty == CC('m','e','t','a')) mp4(f, q+4, e, t, depth+1, ty);
        else if (ty == CC('m','v','h','d')) { u8 *b = rd_at(f, q, 32); if (b) { u32 ts = b[0] ? be32(b+20) : be32(b+12); u64 d = b[0] ? ((u64)be32(b+24)<<32|be32(b+28)) : be32(b+16); if (ts) t->dur = (u32)(d*1000/ts); free(b); } }
        else if (parent == CC('i','l','s','t') && e-q > 16 && e-q < 40u<<20) { u8 *b = rd_at(f, q, (u32)(e-q)); if (b && !memcmp(b+4, "data", 4)) { u32 dn = be32(b); if (dn >= 16 && dn <= e-q) { char *s = (char*)b+16; int m = dn-16;
                    if (ty == CC(0xA9,'n','a','m')) put(t->title, s, m); else if (ty == CC(0xA9,'A','R','T')) put(t->artist, s, m); else if (ty == CC('a','A','R','T')) put(t->albumArtist, s, m); else if (ty == CC(0xA9,'a','l','b')) put(t->album, s, m); else if (ty == CC(0xA9,'d','a','y')) t->year = atoi(s); else if (ty == CC('t','r','k','n') && m >= 4) t->track = b[18]<<8|b[19]; else if (ty == CC('c','o','v','r')) set_pic(t, (u8*)s, m);
                    else if (t->wantLyr && ty == CC(0xA9,'l','y','r') && !t->lyr) { t->lyr = malloc(m+1); memcpy(t->lyr, s, m); t->lyr[m] = 0; t->lyrSynced = strstr(t->lyr, "[0") != 0; } } } free(b); }
        off = e; } }
static void mpeg_dur(HANDLE f, u64 off, u64 fsz, Tags *t) { u32 n = (u32)MIN2(fsz-off, 65536); u8 *b = n > 200 ? rd_at(f, off, n) : 0; if (!b) return;
    static const u16 br1[16] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0}, br2[16] = {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0}; static const int sr[3] = {44100,48000,32000};
    for (u32 i = 0; i+200 < n; i++) if (b[i] == 0xFF && (b[i+1]&0xE0) == 0xE0 && ((b[i+1]>>1)&3) == 1 && (b[i+2]>>4) != 15 && (b[i+2]>>4) && ((b[i+2]>>2)&3) != 3) { int v = (b[i+1]>>3)&3; if (v == 1) continue; int r = sr[(b[i+2]>>2)&3]>>(v == 3 ? 0 : v == 2 ? 1 : 2), br = (v == 3 ? br1 : br2)[b[i+2]>>4], mono = (b[i+3]>>6) == 3, spf = v == 3 ? 1152 : 576; u32 fl = spf/8*br*1000/r+((b[i+2]>>1)&1);
            if (i+fl+2 < n && !(b[i+fl] == 0xFF && (b[i+fl+1]&0xFE) == (b[i+1]&0xFE))) continue; u8 *x = b+i+4+(v == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17)); u32 fr = 0;
            if ((!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4)) && (x[7]&1)) fr = be32(x+8); else if (!memcmp(b+i+36, "VBRI", 4)) fr = be32(b+i+50);
            t->dur = fr ? (u32)((u64)fr*spf*1000/r) : (u32)((fsz-off-i)*8/br); break; } free(b); }
BOOL tags_read(const WCHAR *path, Tags *t) { HANDLE f = CreateFileW(path, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0); if (f == INVALID_HANDLE_VALUE) return FALSE; LARGE_INTEGER z; GetFileSizeEx(f, &z); u64 n = z.QuadPart; u8 *m = n > 64 ? rd_at(f, 0, 12) : 0; BOOL ok = m != 0;
    if (m) { u64 o = 0; if (!memcmp(m, "ID3", 3)) { o = id3v2(f, 0, t); free(m); m = n > o+64 ? rd_at(f, o, 12) : 0; }
        if (m && !memcmp(m, "fLaC", 4)) flac(f, o, t); else if (m && !memcmp(m, "OggS", 4)) ogg(f, n, t); else if (m && !memcmp(m+4, "ftyp", 4)) mp4(f, 0, n, t, 0, 0);
        else if (m && !memcmp(m, "RIFF", 4)) { u64 q = 12; u32 bps = 0; while (q+8 < n) { u8 *h = rd_at(f, q, 8); if (!h) break; u32 l = le32(h+4); if (!memcmp(h, "fmt ", 4)) { u8 *b = rd_at(f, q+8, 16); if (b) bps = le32(b+8); free(b); } else if (!memcmp(h, "data", 4) && bps) t->dur = (u32)((u64)MIN2(l, n-q)*1000/bps); else if (!memcmp(h, "LIST", 4) && l > 12 && l < 1u<<20) { u8 *b = rd_at(f, q+8, l); if (b && !memcmp(b, "INFO", 4)) for (u32 k = 4; k+8 < l;) { u32 z = le32(b+k+4); if (z > l-k-8) break; char *v = (char*)b+k+8; int zn = (int)strnlen(v, z); if (!memcmp(b+k, "INAM", 4)) put(t->title, v, zn); else if (!memcmp(b+k, "IART", 4)) put(t->artist, v, zn); else if (!memcmp(b+k, "IPRD", 4)) put(t->album, v, zn); else if (!memcmp(b+k, "IPRT", 4) || !memcmp(b+k, "ITRK", 4)) t->track = atoi(v); else if (!memcmp(b+k, "ICRD", 4)) t->year = atoi(v); k += 8+z+(z&1); } free(b); } else if (!memcmp(h, "id3 ", 4) || !memcmp(h, "ID3 ", 4)) id3v2(f, q+8, t); free(h); q += 8+(u64)l+(l&1); } }
        else if (m) { mpeg_dur(f, o, n, t); u8 *v = rd_at(f, n-128, 128); if (v && !memcmp(v, "TAG", 3)) { put(t->title, (char*)v+3, (int)strnlen((char*)v+3, 30)); put(t->artist, (char*)v+33, (int)strnlen((char*)v+33, 30)); put(t->album, (char*)v+63, (int)strnlen((char*)v+63, 30)); } free(v); } }
    free(m); CloseHandle(f);
    char fn[512]; const WCHAR *s = wcsrchr(path, '\\'); w8(s ? s+1 : path, fn, 512); char *dot = strrchr(fn, '.'); if (dot) *dot = 0;
    if (!*t->title) { char *q = strstr(fn, " - "); char *a = fn; while (*a >= '0' && *a <= '9') a++; if (a != fn && (*a == '.' || *a == ' ' || *a == '-')) { while (*a == '.' || *a == ' ' || *a == '-') a++; } else a = fn; if (!*a) a = fn; if (q && q > a && !*t->artist) { put(t->artist, a, (int)(q-a)); put(t->title, q+3, (int)strlen(q+3)); } else put(t->title, a, (int)strlen(a)); }
    return ok; }
void tags_free(Tags *t) { free(t->pic); free(t->lyr); }

// ---- covers through Windows' picture codecs: 320 px jpg + a small raw thumbnail + one accent colour
static IWICImagingFactory *wic; static HANDLE thF; static Art *arts; static int nArt; 
static u32 accent_of(const u32 *p, int n) { float best = 0; float hist[24][4] = {{0}}; for (int i = 0; i < n; i++) { float r = (p[i]>>16&255)/255.f, g = (p[i]>>8&255)/255.f, b = (p[i]&255)/255.f, mx = MAX2(r,MAX2(g,b)), mn = MIN2(r,MIN2(g,b)), c = mx-mn; if (c < 0.12f || mx < 0.2f) continue; float h = mx == r ? fmodf((g-b)/c+6,6) : mx == g ? (b-r)/c+2 : (r-g)/c+4; int k = (int)(h*4)%24; float w = c*c*mx; hist[k][0] += r*w; hist[k][1] += g*w; hist[k][2] += b*w; hist[k][3] += w; }
    int k = -1; for (int i = 0; i < 24; i++) if (hist[i][3] > best) best = hist[i][3], k = i; if (k < 0 || best < n*0.0015f) return 0; float r = hist[k][0]/best, g = hist[k][1]/best, b = hist[k][2]/best;
    // same hue, but lively and bright enough to read on a dark background
    float mx = MAX2(r,MAX2(g,b)), mn = MIN2(r,MIN2(g,b)); r = (r-mn*0.35f)/(mx-mn*0.35f); g = (g-mn*0.35f)/(mx-mn*0.35f); b = (b-mn*0.35f)/(mx-mn*0.35f);
    for (int i = 0; i < 40 && 0.3f*r+0.59f*g+0.11f*b < 0.66f; i++) { r += (1-r)*0.06f; g += (1-g)*0.06f; b += (1-b)*0.06f; }
    return RGBX(MIN2(r,1)*255, MIN2(g,1)*255, MIN2(b,1)*255); }
typedef struct { u32 hash, accent; int id; BOOL ready, ok; u16 *small; } Pic;  // id: its place in library.bin, -1 until the first song with it is written
static Pic **pics; static int nPic; static SRWLOCK lk = SRWLOCK_INIT; static CONDITION_VARIABLE cv_ = CONDITION_VARIABLE_INIT;
static Pic *pic_new(u32 h) { if (!(nPic&63)) pics = realloc(pics, (nPic+64)*sizeof *pics); Pic *q = pics[nPic++] = calloc(1, sizeof *q); q->hash = h; q->id = -1; return q; }
static void encode(Pic *a, const u8 *d, u32 n) {
    WCHAR nm[40], p[MAX_PATH]; _snwprintf(nm, 40, L"art\\%08x.jpg", a->hash); path_data(p, nm); IWICStream *st = 0; IWICBitmapDecoder *dc = 0; IWICBitmapFrameDecode *fr = 0; IWICBitmapScaler *sc = 0; IWICFormatConverter *cv = 0; u32 *px = 0;
    IWICImagingFactory_CreateStream(wic, &st); if (SUCCEEDED(IWICStream_InitializeFromMemory(st, (BYTE*)d, n)) && SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(wic, (IStream*)st, 0, WICDecodeMetadataCacheOnDemand, &dc)) && SUCCEEDED(IWICBitmapDecoder_GetFrame(dc, 0, &fr))) {
        UINT w, hh; IWICBitmapFrameDecode_GetSize(fr, &w, &hh); UINT sq = MIN2(w, hh); int S_ = 320;
        if (sq && SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(wic, &sc)) && SUCCEEDED(IWICBitmapScaler_Initialize(sc, (IWICBitmapSource*)fr, MAX2(S_, (UINT)((u64)w*S_/sq)), MAX2(S_, (UINT)((u64)hh*S_/sq)), WICBitmapInterpolationModeFant)) && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &cv)) && SUCCEEDED(IWICFormatConverter_Initialize(cv, (IWICBitmapSource*)sc, &GUID_WICPixelFormat32bppBGR, 0, 0, 0, 0))) {
            UINT sw, sh; IWICFormatConverter_GetSize(cv, &sw, &sh); WICRect rc = { (sw-S_)/2, (sh-S_)/2, S_, S_ }; px = malloc(S_*S_*4);
            if (SUCCEEDED(IWICFormatConverter_CopyPixels(cv, &rc, S_*4, S_*S_*4, (BYTE*)px))) { for (int i = 0; i < S_*S_; i++) px[i] &= 0xFFFFFF;
                IWICStream *os = 0; IWICBitmapEncoder *en = 0; IWICBitmapFrameEncode *fe = 0; IPropertyBag2 *pb = 0; IWICImagingFactory_CreateStream(wic, &os); BOOL ok = FALSE;
                if (SUCCEEDED(IWICStream_InitializeFromFilename(os, p, GENERIC_WRITE)) && SUCCEEDED(IWICImagingFactory_CreateEncoder(wic, &GUID_ContainerFormatJpeg, 0, &en)) && SUCCEEDED(IWICBitmapEncoder_Initialize(en, (IStream*)os, WICBitmapEncoderNoCache)) && SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(en, &fe, &pb))) {
                    PROPBAG2 o = {0}; o.pstrName = L"ImageQuality"; VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = 0.86f; if (pb) IPropertyBag2_Write(pb, 1, &o, &v); IWICBitmapFrameEncode_Initialize(fe, pb); IWICBitmapFrameEncode_SetSize(fe, S_, S_); WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR; IWICBitmapFrameEncode_SetPixelFormat(fe, &pf);
                    u8 *b24 = malloc(S_*S_*3); for (int i = 0; i < S_*S_; i++) { b24[i*3] = (u8)px[i]; b24[i*3+1] = px[i]>>8; b24[i*3+2] = px[i]>>16; }
                    ok = SUCCEEDED(IWICBitmapFrameEncode_WritePixels(fe, S_, S_*3, S_*S_*3, b24)) && SUCCEEDED(IWICBitmapFrameEncode_Commit(fe)) && SUCCEEDED(IWICBitmapEncoder_Commit(en)); free(b24); }
                if (pb) IPropertyBag2_Release(pb); if (fe) IWICBitmapFrameEncode_Release(fe); if (en) IWICBitmapEncoder_Release(en); if (os) IWICStream_Release(os);
                if (ok) { u32 sm[THUMB*THUMB]; scale_img(px, S_, S_, sm, THUMB, THUMB); a->accent = accent_of(sm, THUMB*THUMB); u16 *t5 = a->small = malloc(THUMB*THUMB*2); for (int i = 0; i < THUMB*THUMB; i++) t5[i] = (sm[i]>>19&31)<<11|(sm[i]>>10&63)<<5|(sm[i]>>3&31); a->ok = TRUE; } } } }
    free(px); if (cv) IWICFormatConverter_Release(cv); if (sc) IWICBitmapScaler_Release(sc); if (fr) IWICBitmapFrameDecode_Release(fr); if (dc) IWICBitmapDecoder_Release(dc); if (st) IWICStream_Release(st); }
static BOOL CALLBACK wic_new(INIT_ONCE *o, void *p, void **c) { (void)o; (void)p; (void)c; CoCreateInstance(&CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void**)&wic); return TRUE; } // only when there is a new picture
static BOOL pic_ok(Pic *q) { while (!q->ready) SleepConditionVariableSRW(&cv_, &lk, INFINITE, 0); return q->ok; }
static Pic *add_art(const u8 *d, u32 n, BOOL wait) { static INIT_ONCE once = INIT_ONCE_STATIC_INIT; InitOnceExecuteOnce(&once, wic_new, 0, 0); if (!wic) return 0; u32 h = fnv(d, (int)n, 0); Pic *q = 0; AcquireSRWLockExclusive(&lk); // every picture is done once. 0 = it is broken; without `wait` it may still be in the works
    for (int i = 0; i < nPic && !q; i++) if (pics[i]->hash == h) q = pics[i];
    if (q) { if (wait ? !pic_ok(q) : q->ready && !q->ok) q = 0; ReleaseSRWLockExclusive(&lk); return q; }
    q = pic_new(h); ReleaseSRWLockExclusive(&lk); encode(q, d, n); AcquireSRWLockExclusive(&lk); q->ready = TRUE; ReleaseSRWLockExclusive(&lk); WakeAllConditionVariable(&cv_); return q->ok ? q : 0; }
static int art_id(Pic *q) { if (!q) return -1; if (q->id < 0) { if (!(nArt&63)) arts = realloc(arts, (nArt+64)*sizeof *arts); arts[nArt] = (Art){ q->hash, q->accent }; DWORD w; WriteFile(thF, q->small, THUMB*THUMB*2, &w, 0); free(q->small); q->small = 0; q->id = nArt++; } return q->id; }

static Track *N_; static int nN; static Str pool; static u32 *phash; static u32 pmask, pcount;
static u32 intern(const char *s) { if (pcount*2 >= pmask) { u32 om = pmask, *o = phash; pmask = pmask ? pmask*2+1 : 4095; phash = calloc(pmask+1, 4); for (u32 i = 0; o && i <= om; i++) if (o[i]) { u32 k = fnv_str(pool.p+o[i]-1, 0)&pmask; while (phash[k]) k = (k+1)&pmask; phash[k] = o[i]; } free(o); }
    u32 k = fnv_str(s, 0)&pmask; while (phash[k]) { if (!strcmp(pool.p+phash[k]-1, s)) return phash[k]-1; k = (k+1)&pmask; } u32 at = pool.n; str_add(&pool, s, (int)strlen(s)+1); phash[k] = at+1; pcount++; return at; }
static WCHAR **files; static int nF;
static BOOL is_music(const WCHAR *n) { static const WCHAR *E[] = { L".mp3", L".flac", L".ogg", L".wav", L".m4a", L".aac", L".wma", L".opus", L".aiff", L".aif", L".alac", L".oga" }; const WCHAR *e = wcsrchr(n, '.'); if (e) for (int i = 0; i < COUNT(E); i++) if (!_wcsicmp(e, E[i])) return TRUE; return FALSE; }
static void walk(const WCHAR *dir, int depth) { WCHAR p[1024]; WIN32_FIND_DATAW fd; _snwprintf(p, 1024, L"%ls\\*", dir); p[1023] = 0; HANDLE h = FindFirstFileExW(p, FindExInfoBasic, &fd, FindExSearchNameMatch, 0, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return;
    do { if (fd.cFileName[0] == '.') continue; _snwprintf(p, 1024, L"%ls\\%ls", dir, fd.cFileName); p[1023] = 0; if (fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) { if (depth < 12 && !(fd.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)) walk(p, depth+1); } else if (is_music(p)) { if (!(nF&255)) files = realloc(files, (nF+256)*sizeof *files); files[nF++] = _wcsdup(p); } } while (FindNextFileW(h, &fd)); FindClose(h); }
typedef struct { WCHAR last[1024]; Pic *la; } Dir;
static Pic *cover_file(const WCHAR *song, Dir *D_, BOOL wait) { static const WCHAR *C_[] = { L"cover.jpg", L"folder.jpg", L"cover.png", L"front.jpg", L"album.jpg", L"folder.png" }; WCHAR d[1024]; wcsncpy(d, song, 1023); d[1023] = 0; WCHAR *s = wcsrchr(d, '\\'); if (!s) return 0; s[1] = 0; if (!wcscmp(d, D_->last)) return D_->la; wcscpy(D_->last, d); D_->la = 0;
    for (int i = 0; i < COUNT(C_); i++) { WCHAR p[1100]; _snwprintf(p, 1100, L"%ls%ls", d, C_[i]); u32 n; char *b = file_exists(p) ? file_read(p, &n) : 0; if (b) { D_->la = add_art((u8*)b, n, wait); free(b); if (D_->la) break; } } return D_->la; }
// Files are read by a few threads and written down by the main one, strictly in order, so library.bin comes out the same every time.
#define RING 128
static struct { int st, old; u64 mt; u32 size; char path[2048]; Tags g; Pic *art; } *J; static int nextJ, doneJ; // st: 0 busy, 1 use it, 2 skip it
static void job(int i, Dir *d) { typeof(J[0]) *j = J+i%RING; int st = 2; WIN32_FILE_ATTRIBUTE_DATA fa; w8(files[i], j->path, 2048); memset(&j->g, 0, sizeof j->g); j->art = 0;
    if (GetFileAttributesExW(files[i], GetFileExInfoStandard, &fa)) { j->mt = (u64)fa.ftLastWriteTime.dwHighDateTime<<32|fa.ftLastWriteTime.dwLowDateTime; j->size = fa.nFileSizeLow; j->old = lib_find(j->path);
        if (j->old >= 0 && T[j->old].mtime == j->mt && T[j->old].size == j->size) st = 1;
        else { j->old = -1; if (tags_read(files[i], &j->g)) { st = 1; if (j->g.pic) j->art = add_art(j->g.pic, j->g.picLen, FALSE); if (!j->art) j->art = cover_file(files[i], d, FALSE); } tags_free(&j->g); } }
    AcquireSRWLockExclusive(&lk); j->st = st; ReleaseSRWLockExclusive(&lk); WakeAllConditionVariable(&cv_); }
static DWORD WINAPI reader(void *u) { (void)u; CoInitializeEx(0, COINIT_MULTITHREADED); Dir *d = calloc(1, sizeof *d);
    for (;;) { AcquireSRWLockExclusive(&lk); while (nextJ < nF && nextJ >= doneJ+RING) SleepConditionVariableSRW(&cv_, &lk, INFINITE, 0); int i = nextJ < nF ? nextJ++ : -1; ReleaseSRWLockExclusive(&lk); if (i < 0) break; job(i, d); }
    free(d); return 0; }
int scan_main(const WCHAR *hw) { HWND w = (HWND)(ULONG_PTR)_wcstoui64(hw, 0, 10); CoInitializeEx(0, COINIT_MULTITHREADED);
    lib_load(); // songs that did not change are copied over from the last scan
    WCHAR p[MAX_PATH], pt[MAX_PATH]; path_data(p, L"art\\thumbs.bin"); u32 otn = 0; char *ot = file_read(p, &otn); path_data(pt, L"art\\thumbs.new"); thF = CreateFileW(pt, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (ot && otn >= (u32)nA*THUMB*THUMB*2) { arts = malloc((nA/64+1)*64*sizeof *arts); memcpy(arts, A, nA*sizeof *arts); nArt = nA; if (!(nArt&63)) arts = realloc(arts, (nArt+64)*sizeof *arts); DWORD g; WriteFile(thF, ot, nA*THUMB*THUMB*2, &g, 0); } else { lib_free(); } free(ot);
    intern(""); Str fo = {0}; folders_get(&fo); for (char *l = strtok(fo.p, "\n"); l; l = strtok(0, "\n")) { WCHAR d[1024]; int n = u8w(l, -1, d, 1024); while (n > 3 && d[n-1] == '\\') d[--n] = 0; walk(d, 0); }
    N_ = calloc(nF+1, sizeof *N_); J = calloc(RING, sizeof *J); if (!N_ || !J) return 1; DWORD tick = GetTickCount();
    for (int i = 0; i < nArt; i++) { Pic *q = pic_new(arts[i].hash); q->id = i; q->ready = q->ok = TRUE; }
    SYSTEM_INFO si; GetSystemInfo(&si); int m = 0; for (int i = 0; i < 6 && i < (int)si.dwNumberOfProcessors && i < nF; i++) { HANDLE h = CreateThread(0, 0, reader, 0, 0, 0); if (h) { CloseHandle(h); m++; } } static Dir own;
    for (int i = 0; i < nF; i++) { typeof(J[0]) *j = J+i%RING; if (!m) job(i, &own); AcquireSRWLockExclusive(&lk); while (!j->st) SleepConditionVariableSRW(&cv_, &lk, INFINITE, 0); BOOL broken = j->art && !pic_ok(j->art); ReleaseSRWLockExclusive(&lk); if (broken) j->art = cover_file(files[i], &own, TRUE);
        if (j->st == 1) { Track *t = N_+nN; Tags *g = &j->g; int o = j->old;
            if (o >= 0) { *t = T[o]; t->title = intern(P+T[o].title); t->artist = intern(P+T[o].artist); t->album = intern(P+T[o].album); t->albumArtist = intern(P+T[o].albumArtist); }
            else { t->title = intern(g->title); t->artist = intern(*g->artist ? g->artist : "Unknown artist"); t->album = intern(g->album); t->albumArtist = intern(*g->albumArtist ? g->albumArtist : *g->artist ? g->artist : "Unknown artist"); t->dur = g->dur; t->track = (u16)g->track; t->year = (u16)g->year; t->art = art_id(j->art); }
            t->path = intern(j->path); t->mtime = j->mt; t->size = j->size; nN++; }
        AcquireSRWLockExclusive(&lk); BOOL use = j->st == 1; j->st = 0; doneJ = i+1; ReleaseSRWLockExclusive(&lk); WakeAllConditionVariable(&cv_); if (!use) continue;
        if (w && GetTickCount()-tick > 200) { tick = GetTickCount(); PostMessageW(w, WM_SCANPROG, i+1, nF); } }
    lib_free(); CloseHandle(thF); LibHead h = { LIB_MAGIC, LIB_VER, nN, nArt, (u32)pool.n }; Str o = {0}; str_add(&o, (char*)&h, sizeof h); if (nN) str_add(&o, (char*)N_, nN*sizeof *N_); if (nArt) str_add(&o, (char*)arts, nArt*sizeof *arts); str_add(&o, pool.p, pool.n);
    MoveFileExW(pt, p, MOVEFILE_REPLACE_EXISTING); path_data(p, L"library.bin"); return file_write(p, o.p, o.n) ? 0 : 1; }
