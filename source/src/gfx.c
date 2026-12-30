// Everything on screen is drawn here, in software, into a strip of at most 64K pixels (256 KB).
// The window is painted strip by strip, so there is never a full-size picture of it in memory.
#include "common.h"
#include <emmintrin.h>
#include <usp10.h>
Surf cs; int g_dpi = 96;
#define STRIP_PX 65536

// The 256 KB can be seen as a bitmap of any width, so a narrow part of the window gets tall strips and little is drawn twice.
static struct Placed { u64 key; u8 h, dx[55]; } PC[256];   // see place()
static HANDLE mem; static struct { int w; HBITMAP b; u32 *px; } VW[4]; static int vNext; static HFONT inDc;
void g_strip_free(void) { if (cs.dc) DeleteDC(cs.dc); for (int i = 0; i < COUNT(VW); i++) if (VW[i].b) DeleteObject(VW[i].b); if (mem) CloseHandle(mem); memset(VW, 0, sizeof VW); mem = 0; inDc = 0; memset(&cs, 0, sizeof cs); }
BOOL g_strip_begin(int x0, int y0, int w, int maxh) {
    if (w < 1 || w > STRIP_PX) return FALSE;
    if (!cs.dc) { cs.dc = CreateCompatibleDC(0); mem = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, STRIP_PX*4, 0); if (!cs.dc || !mem) { g_strip_free(); return FALSE; } SetBkMode(cs.dc, TRANSPARENT); }
    if (!cs.px || cs.w < w || (cs.w > w && cs.cap < maxh)) {
        int k = 0; while (k < COUNT(VW) && VW[k].w != w) k++;
        if (k == COUNT(VW)) {
            BITMAPINFO bi = { { sizeof bi.bmiHeader, w, -(STRIP_PX/w), 1, 32, BI_RGB } }; u32 *p = 0; HBITMAP b = CreateDIBSection(cs.dc, &bi, DIB_RGB_COLORS, (void**)&p, mem, 0);
            if (!b) { g_strip_free(); return FALSE; }
            k = vNext++&3; SelectObject(cs.dc, b); if (VW[k].b) DeleteObject(VW[k].b); VW[k].w = w; VW[k].b = b; VW[k].px = p;
        } else SelectObject(cs.dc, VW[k].b);
        cs.px = VW[k].px; cs.w = w; cs.cap = STRIP_PX/w;
    }
    cs.h = MIN2(cs.cap, maxh); cs.x0 = x0; cs.y0 = y0;
    SetViewportOrgEx(cs.dc, -x0, -y0, 0);
    cs.clip = (RECT){ x0, y0, x0+w, y0+cs.h };
    return TRUE;
}
static inline void blend(u32 *d, u32 c, u32 a) {
    if (a >= 255) { *d = c; return; }
    if (!a) return;
    a += a>>7; u32 b = 256-a, v = *d;
    *d = (((v&0xFF00FF)*b + (c&0xFF00FF)*a)>>8 & 0xFF00FF) | (((v&0xFF00)*b + (c&0xFF00)*a)>>8 & 0xFF00);
}
static void span(u32 *d, int n, u32 c, u32 a) {     // blend() for a whole run of pixels
    if (a >= 255) { __stosd((DWORD*)d, c, n); return; }
    if (!a) return;
    u32 k = a+(a>>7); __m128i z = _mm_setzero_si128(), b = _mm_set1_epi16(256-k), ca = _mm_mullo_epi16(_mm_unpacklo_epi8(_mm_set1_epi32(c), z), _mm_set1_epi16(k));
    for (; n >= 4; n -= 4, d += 4) { __m128i v = _mm_loadu_si128((__m128i*)d);
        __m128i lo = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, z), b), ca), 8), hi = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, z), b), ca), 8);
        _mm_storeu_si128((__m128i*)d, _mm_packus_epi16(lo, hi)); }
    while (n-- > 0) blend(d++, c, a);
}
u32 mix(u32 a, u32 b, int t) { blend(&a, b, t); return a & 0xFFFFFF; }
static BOOL clipr(int *x0, int *y0, int *x1, int *y1) {
    *x0 = MAX2(*x0, cs.clip.left); *y0 = MAX2(*y0, cs.clip.top); *x1 = MIN2(*x1, cs.clip.right); *y1 = MIN2(*y1, cs.clip.bottom);
    return *x0 < *x1 && *y0 < *y1;
}
#define ROW(y) (cs.px + (ptrdiff_t)((y)-cs.y0)*cs.w - cs.x0)
void g_fill(int x, int y, int w, int h, u32 c) { g_fillA(x, y, w, h, c, 255); }
void g_fillA(int x, int y, int w, int h, u32 c, int a) {
    int x0=x, y0=y, x1=x+w, y1=y+h; if (!clipr(&x0,&y0,&x1,&y1)) return;
    GdiFlush();
    for (int j = y0; j < y1; j++) span(ROW(j)+x0, x1-x0, c, a);
}
static inline float rr_sd(float px, float py, float cx, float cy, float hw, float hh, float r) {
    float dx = fabsf(px-cx)-hw+r, dy = fabsf(py-cy)-hh+r;
    float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
    return sqrtf(ox*ox+oy*oy) + (dx > dy ? (dx < 0 ? dx : 0) : (dy < 0 ? dy : 0)) - r;
}
void g_rrect(float x, float y, float w, float h, float r, u32 c, int a) {
    int x0=(int)floorf(x), y0=(int)floorf(y), x1=(int)ceilf(x+w), y1=(int)ceilf(y+h); if (w <= 0 || h <= 0 || !clipr(&x0,&y0,&x1,&y1)) return;
    GdiFlush();
    float cx = x+w/2, cy = y+h/2; r = MIN2(r, MIN2(w,h)/2);
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j);
        BOOL mid = j+0.5f > y+r+1 && j+0.5f < y+h-r-1;
        int i0 = x1, i1 = x1; if (mid || (j > y+1 && j < y+h-2)) { float in = mid ? 0 : r; i0 = CLAMP((int)floorf(x+in+1)+1, x0, x1); i1 = CLAMP((int)ceilf(x+w-in-2), i0, x1); span(row+i0, i1-i0, c, a); }   // fully covered pixels
        else if (fabsf(j+0.5f-cy)-h/2+r > 0 && w > 2*r+6) { i0 = CLAMP((int)ceilf(x+r)+1, x0, x1); i1 = CLAMP((int)floorf(x+w-r)-1, i0, x1); if (i1 > i0) { float d = 0.5f - rr_sd(i0+0.5f, j+0.5f, cx, cy, w/2, h/2, r); if (d > 0) span(row+i0, i1-i0, c, (u32)((d > 1 ? 1 : d)*a)); } }
        for (int i = x0; i < x1; i++) {
            if (i == i0) { i = i1; if (i >= x1) break; }
            float d = 0.5f - rr_sd(i+0.5f, j+0.5f, cx, cy, w/2, h/2, r);
            if (d > 0) blend(row+i, c, (u32)((d > 1 ? 1 : d)*a));
        } }
}
void g_ring(float x, float y, float w, float h, float r, float t, u32 c, int a) {
    int x0=(int)floorf(x), y0=(int)floorf(y), x1=(int)ceilf(x+w), y1=(int)ceilf(y+h); if (!clipr(&x0,&y0,&x1,&y1)) return;
    GdiFlush(); float cx = x+w/2, cy = y+h/2;
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); for (int i = x0; i < x1; i++) {
        if (i > x+r+t+1 && i < x+w-r-t-1 && j > y+t+1 && j < y+h-t-1) continue;
        float s = rr_sd(i+0.5f, j+0.5f, cx, cy, w/2, h/2, r), d = MIN2(0.5f-s, s+t+0.5f);
        if (d > 0) blend(row+i, c, (u32)((d > 1 ? 1 : d)*a)); } }
}
void g_disc(float cx, float cy, float r, u32 c, int a) { g_rrect(cx-r, cy-r, 2*r, 2*r, r, c, a); }
static const u8 bayer[4][4] = {{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
static void blend_d4(u32 *d, u32 c, __m128i A, const int *th) {        // the same sum for four pixels; A is split so it fits 16 bits
    __m128i z = _mm_setzero_si128(), v = _mm_loadu_si128((__m128i*)d), q = _mm_unpacklo_epi8(_mm_set1_epi32(c), z), o[4], P[2] = { _mm_unpacklo_epi8(v, z), _mm_unpackhi_epi8(v, z) };
    __m128i pa = _mm_or_si128(_mm_srli_epi32(A, 2), _mm_slli_epi32(_mm_and_si128(A, _mm_set1_epi32(3)), 16)), k[4] = { _mm_shuffle_epi32(pa, 0), _mm_shuffle_epi32(pa, 0x55), _mm_shuffle_epi32(pa, 0xAA), _mm_shuffle_epi32(pa, 0xFF) };
    for (int i = 0; i < 4; i++) { __m128i p = P[i>>1], e = _mm_sub_epi16(q, p), e4 = _mm_slli_epi16(e, 2), t = i&1 ? _mm_unpackhi_epi16(e4, e) : _mm_unpacklo_epi16(e4, e), p32 = i&1 ? _mm_unpackhi_epi16(z, p) : _mm_unpacklo_epi16(z, p);
        o[i] = _mm_srai_epi32(_mm_add_epi32(_mm_add_epi32(_mm_srli_epi32(p32, 8), _mm_srai_epi32(_mm_madd_epi16(t, k[i]), 8)), _mm_set1_epi32(th[i])), 8); }
    _mm_storeu_si128((__m128i*)d, _mm_packus_epi16(_mm_packs_epi32(o[0], o[1]), _mm_packs_epi32(o[2], o[3])));
}
#define TH4(x, y) { bayer[(y)&3][(x)&3]*16+8, bayer[(y)&3][((x)+1)&3]*16+8, bayer[(y)&3][((x)+2)&3]*16+8, bayer[(y)&3][((x)+3)&3]*16+8 }
static inline void blend_d(u32 *d, u32 c, float a, int x, int y) {      // dithered, for soft light without bands
    int th = bayer[y&3][x&3]*16+8, A = (int)(a*65536); u32 v = *d, o = 0;
    for (int s = 0; s < 24; s += 8) { int p = v>>s&255, q = c>>s&255; int r = ((p<<8) + (int)(((i64)(q-p)*A)>>8) + th) >> 8; o |= (u32)CLAMP(r,0,255)<<s; }
    *d = o;
}
void g_glow(int cx, int cy, int rad, u32 c, int strength, RECT ar) {
    int x0=MAX2(cx-rad,ar.left), y0=MAX2(cy-rad,ar.top), x1=MIN2(cx+rad,ar.right), y1=MIN2(cy+rad,ar.bottom); if (!clipr(&x0,&y0,&x1,&y1)) return;
    GdiFlush(); float ir = 1.0f/((float)rad*rad), st = strength/255.0f;
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); float dy = (float)(j-cy)*(j-cy); int i = x0; const int th[4] = TH4(x0, j);
        for (; i+4 <= x1; i += 4) { __m128 x = _mm_cvtepi32_ps(_mm_add_epi32(_mm_set1_epi32(i-cx), _mm_set_epi32(3,2,1,0))), t = _mm_max_ps(_mm_setzero_ps(), _mm_sub_ps(_mm_set1_ps(1), _mm_mul_ps(_mm_add_ps(_mm_mul_ps(x, x), _mm_set1_ps(dy)), _mm_set1_ps(ir))));
            if (_mm_movemask_ps(_mm_cmpgt_ps(t, _mm_setzero_ps()))) blend_d4(row+i, c, _mm_cvttps_epi32(_mm_mul_ps(_mm_mul_ps(_mm_mul_ps(t, t), _mm_set1_ps(st)), _mm_set1_ps(65536))), th); }
        for (; i < x1; i++) {
        float t = 1 - ((float)(i-cx)*(i-cx)+dy)*ir; if (t > 0) blend_d(row+i, c, t*t*st, i, j); } }
}
void g_vfade(int x, int y, int w, int h, u32 c, int a0, int a1) {
    int x0=x, y0=y, x1=x+w, y1=y+h; if (!clipr(&x0,&y0,&x1,&y1)) return; GdiFlush();
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); float a = (a0+(a1-a0)*(j-y)/(float)h)/255; int i = x0; const int th[4] = TH4(x0, j); __m128i A = _mm_set1_epi32((int)(a*65536)); for (; i+4 <= x1; i += 4) blend_d4(row+i, c, A, th); for (; i < x1; i++) blend_d(row+i, c, a, i, j); }
}
void g_image(const u32 *src, int x, int y, int w, int h, float r) {
    int x0=x, y0=y, x1=x+w, y1=y+h; if (!src || !clipr(&x0,&y0,&x1,&y1)) return; GdiFlush();
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); const u32 *s = src+(size_t)(j-y)*w; if (j-y >= r && y+h-1-j >= r) { memcpy(row+x0, s+x0-x, (x1-x0)*4); continue; } int m0 = CLAMP(x+(int)ceilf(r), x0, x1), m1 = CLAMP(x+w-(int)ceilf(r), m0, x1); memcpy(row+m0, s+m0-x, (m1-m0)*4); for (int i = x0; i < x1; i++) {
        if (i == m0) { i = m1; if (i >= x1) break; }
        BOOL edge = (j-y < r || y+h-1-j < r) && (i-x < r || x+w-1-i < r);
        if (!edge) row[i] = s[i-x];
        else { float d = 0.5f - rr_sd(i+0.5f-x, j+0.5f-y, w/2.0f, h/2.0f, w/2.0f, h/2.0f, r); if (d > 0) blend(row+i, s[i-x], (u32)(MIN2(d,1)*255)); } } }
}
void scale_img(const u32 *src, int sw, int sh, u32 *dst, int dw, int dh) {  // area average, or bilinear when growing
    const __m128i z = _mm_setzero_si128(); int *t = malloc((dw+1)*8), *xs = t, *tx = t+dw+1; if (!t) return;
    if (dw > sw) {
        u32 *two = malloc((size_t)dw*8), *line[2] = { two, two+dw }; int have[2] = { -1, -1 }; if (!two) { free(t); return; }
        for (int x = 0; x < dw; x++) { float fx = MAX2(0,(x+0.5f)*sw/dw-0.5f); xs[x] = (int)fx; tx[x] = (int)((fx-xs[x])*255); }
        for (int y = 0; y < dh; y++) { float fy = MAX2(0,(y+0.5f)*sh/dh-0.5f); int iy = (int)fy, ty = (int)((fy-iy)*255), want[2] = { iy, MIN2(iy+1,sh-1) };
            if (have[1] == want[0]) { u32 *q = line[0]; line[0] = line[1]; line[1] = q; have[0] = have[1]; have[1] = -1; }
            for (int k = 0; k < 2; k++) if (have[k] != want[k]) { have[k] = want[k]; const u32 *s = src+(size_t)want[k]*sw; for (int x = 0; x < dw; x++) line[k][x] = mix(s[xs[x]], s[MIN2(xs[x]+1,sw-1)], tx[x]); }
            for (int x = 0; x < dw; x++) dst[y*dw+x] = mix(line[0][x], line[1][x], ty); }
        free(two); free(t); return; }
    for (int x = 0; x < dw; x++) { xs[x] = x*sw/dw; tx[x] = MAX2(xs[x]+1, (x+1)*sw/dw); }
    for (int y = 0; y < dh; y++) { int ya = y*sh/dh, yb = MAX2(ya+1, (y+1)*sh/dh);
        for (int x = 0; x < dw; x++) { int xa = xs[x], m = tx[x]-xa, n = m*(yb-ya); __m128i s = z;
            for (int j = ya; j < yb; j++) { const u32 *q = src+(size_t)j*sw+xa; __m128i a = z; int i = 0; for (; i+2 <= m && i < 256; i += 2) a = _mm_add_epi16(a, _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i*)(q+i)), z)); // 16 bits hold 128 such pairs
                s = _mm_add_epi32(s, _mm_add_epi32(_mm_unpacklo_epi16(a, z), _mm_unpackhi_epi16(a, z))); for (; i < m; i++) s = _mm_add_epi32(s, _mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)q[i]), z), z)); }
            if (n < 65536) { s = _mm_cvttps_epi32(_mm_div_ps(_mm_cvtepi32_ps(s), _mm_set1_ps((float)n))); s = _mm_packs_epi32(s, s); dst[y*dw+x] = (u32)_mm_cvtsi128_si32(_mm_packus_epi16(s, s))&0xFFFFFF; }
            else { u32 v[4]; _mm_storeu_si128((__m128i*)v, s); dst[y*dw+x] = RGBX(v[2]/n, v[1]/n, v[0]/n); } } }
    free(t);
}
// Icons are little programs on a 24x24 grid: Lx,y.. = stroked line, F = filled polygon, C = circle outline, D = dot, W = stroke width
typedef struct { int t; float a,b,c,d,w; } Prim;
static float num(const char **ps) { const char *s = *ps; int v = 0, k = 1, dot = 0, neg = *s == '-'; if (neg) s++; for (; (*s >= '0' && *s <= '9') || (*s == '.' && !dot); s++) if (*s == '.') dot = 1; else { v = v*10+*s-'0'; if (dot) k *= 10; } if (s == *ps) s++; *ps = s; return (float)(neg ? -v : v)/k; }
void g_icon(const char *s, float X, float Y, float size, u32 c, int a) {
    float k = size/24, w = 1.8f; Prim p[48]; int n = 0; float poly[3][24][2]; int np[3] = {0}, polys = 0;
    int x0=(int)X-1, y0=(int)Y-1, x1=(int)(X+size)+2, y1=(int)(Y+size)+2; if (!clipr(&x0,&y0,&x1,&y1)) return;
    while (*s) {
        char m = *s++; float v[48]; int nv = 0;
        while (*s && !(*s >= 'A' && *s <= 'Z')) { if (*s == ' ' || *s == ',') { s++; continue; } if (nv < 48) v[nv++] = num(&s); else s++; }
        if (m == 'W') w = v[0];
        else if (m == 'L') { for (int i = 0; i+3 < nv && n < 48; i += 2) p[n++] = (Prim){0, v[i],v[i+1],v[i+2],v[i+3], w/2}; }
        else if (m == 'C') p[n++] = (Prim){1, v[0],v[1],v[2],0, w/2};
        else if (m == 'D') p[n++] = (Prim){2, v[0],v[1],v[2],0, 0};
        else if (m == 'F' && polys < 3) { np[polys] = nv/2; memcpy(poly[polys++], v, nv*sizeof(float)); }
    }
    GdiFlush();
    #define V(f) _mm_set1_ps(f)
    __m128 zero = _mm_setzero_ps(), one = V(1), sign = V(-0.0f);
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); float y = (j+0.5f-Y)/k; for (int i0 = x0; i0 < x1; i0 += 4) {   // distance to the nearest shape, four pixels at a time
        __m128 x = _mm_div_ps(_mm_sub_ps(_mm_add_ps(_mm_cvtepi32_ps(_mm_add_epi32(_mm_set1_epi32(i0), _mm_set_epi32(3,2,1,0))), V(0.5f)), V(X)), V(k)), best = V(9);
        for (int q = 0; q < n; q++) { Prim *e = p+q; __m128 d, ax = _mm_sub_ps(x, V(e->a)), ay = V(y-e->b);
            if (e->t == 0) { float bx = e->c-e->a, by = e->d-e->b, l = bx*bx+by*by; __m128 t = l > 0 ? _mm_min_ps(_mm_max_ps(_mm_div_ps(_mm_add_ps(_mm_mul_ps(ax, V(bx)), _mm_mul_ps(ay, V(by))), V(l)), zero), one) : zero; ax = _mm_sub_ps(ax, _mm_mul_ps(V(bx), t)); ay = _mm_sub_ps(ay, _mm_mul_ps(V(by), t)); d = _mm_sub_ps(_mm_sqrt_ps(_mm_add_ps(_mm_mul_ps(ax, ax), _mm_mul_ps(ay, ay))), V(e->w)); }
            else { d = _mm_sub_ps(_mm_sqrt_ps(_mm_add_ps(_mm_mul_ps(ax, ax), _mm_mul_ps(ay, ay))), V(e->c)); if (e->t == 1) d = _mm_sub_ps(_mm_andnot_ps(sign, d), V(e->w)); }
            best = _mm_min_ps(best, d); }
        for (int q = 0; q < polys; q++) { __m128 d = V(1e9f), in = zero; for (int u = 0, v = np[q]-1; u < np[q]; v = u++) {
                float *A2 = poly[q][u], *B = poly[q][v], ex = B[0]-A2[0], ey = B[1]-A2[1], wy = y-A2[1]; __m128 wx = _mm_sub_ps(x, V(A2[0])), t = _mm_min_ps(_mm_max_ps(_mm_div_ps(_mm_add_ps(_mm_mul_ps(wx, V(ex)), V(wy*ey)), V(ex*ex+ey*ey+1e-6f)), zero), one);
                __m128 bx = _mm_sub_ps(wx, _mm_mul_ps(V(ex), t)), by = _mm_sub_ps(V(wy), _mm_mul_ps(V(ey), t)); d = _mm_min_ps(d, _mm_add_ps(_mm_mul_ps(bx, bx), _mm_mul_ps(by, by)));
                if ((A2[1] > y) != (B[1] > y)) in = _mm_xor_ps(in, _mm_cmplt_ps(x, V(ex*(y-A2[1])/(ey)+A2[0]))); }
            best = _mm_min_ps(best, _mm_sub_ps(_mm_xor_ps(_mm_sqrt_ps(d), _mm_and_ps(in, sign)), V(0.35f))); }
        __m128 cv = _mm_sub_ps(V(0.5f), _mm_mul_ps(best, V(k))); if (!_mm_movemask_ps(_mm_cmpgt_ps(cv, zero))) continue;
        float o[4]; _mm_storeu_ps(o, cv); for (int i = i0; i < x1 && i < i0+4; i++) if (o[i-i0] > 0) blend(row+i, c, (u32)(MIN2(o[i-i0],1)*a)); } }
    #undef V
}
// ---- text through Windows' own font drawing
static HFONT fonts[F_COUNT][4];
static const struct { float px; int w; } FD[F_COUNT] = { {11,400}, {12.5f,400}, {14,400}, {14,600}, {16.5f,600}, {12,600} };
void g_fonts_reset(void) { memset(PC, 0, sizeof PC); if (inDc) { SelectObject(cs.dc, GetStockObject(SYSTEM_FONT)); inDc = 0; } for (int i = 0; i < F_COUNT; i++) for (int k = 0; k < 4; k++) if (fonts[i][k]) { DeleteObject(fonts[i][k]); fonts[i][k] = 0; } }
static int script_of(const WCHAR *s) { int r = 0; for (; *s; s++) { WCHAR c = *s; if (c < 0x1100) continue; if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0xFF66 && c <= 0xFF9F)) return 1; if (c >= 0xAC00 && c <= 0xD7A3) return 3; if (c >= 0x2E80 && c <= 0x9FFF) r = 2; } return r; }
static HFONT font(int f, const WCHAR *s) { // Latin and most scripts: Segoe UI. Japanese, Chinese, Korean: the matching Windows font.
    int k = script_of(s); static const WCHAR *R[] = { L"Segoe UI", L"Yu Gothic UI", L"Microsoft YaHei UI", L"Malgun Gothic" }, *B[] = { L"Segoe UI Semibold", L"Yu Gothic UI Semibold", L"Microsoft YaHei UI", L"Malgun Gothic" };
    if (!fonts[f][k]) fonts[f][k] = CreateFontW(-(int)lroundf(DPF(FD[f].px)), 0, 0, 0, FD[f].w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, (FD[f].w >= 600 ? B : R)[k]);
    return fonts[f][k];
}
static void use(HFONT f) { if (f != inDc) { SelectObject(cs.dc, f); inDc = f; } }
static void clip_on(void) { HRGN rg = CreateRectRgn(cs.clip.left-cs.x0, cs.clip.top-cs.y0, cs.clip.right-cs.x0, cs.clip.bottom-cs.y0); SelectClipRgn(cs.dc, rg); DeleteObject(rg); }
// DrawTextW is slow, it lays everything out twice. For Latin letters the same pixels come from kerned positions and one plain call (test/text.c checks that).
static BOOL cjk(WCHAR c) { return (c >= 0x3041 && c <= 0x3096) || (c >= 0x30A1 && c <= 0x30FE) || (c >= 0x4E00 && c <= 0x9FA5) || (c >= 0xAC00 && c <= 0xD7A3); }
static BOOL latin(const WCHAR *s, int n, BOOL *asian) { *asian = FALSE; for (int i = 0; i < n; i++) { WCHAR c = s[i]; if (!((c >= 0x20 && c < 0x7F) || (c >= 0xA1 && c <= 0x24F && c != 0xAD) || c == 0x2013 || c == 0x2014 || (c >= 0x2018 && c <= 0x201E) || c == 0x2026)) { if (!cjk(c)) return FALSE; *asian = TRUE; } } return n > 0 && n < 600; }
#define NEAR_ (2+g_dpi/48)   // cuts this close to the edge are left to Windows, kerning can tip them either way
// the same few hundred texts are drawn over and over, so their letter positions are kept (16 KB)
static int place(HDC d, const WCHAR *s, int n, BOOL asian, int *dx, int *h) {
    int w = 0; u64 key = (u64)(ULONG_PTR)inDc*31+n; if (d == cs.dc && n <= COUNT(PC[0].dx)) { for (int i = 0; i < n; i++) key = (key^s[i])*1099511628211ull; key ^= key>>29; if (PC[key&255].key == key) { *h = PC[key&255].h; for (int i = 0; i < n; i++) w += dx[i] = PC[key&255].dx[i]; return w; } } else key = 0;
    if (asian) { SCRIPT_STRING_ANALYSIS a = 0; if (FAILED(ScriptStringAnalyse(d, s, n, n*2+16, -1, SSA_GLYPHS|SSA_FALLBACK|SSA_LINK, 0, 0, 0, 0, 0, 0, &a))) return -1; HRESULT e = ScriptStringGetLogicalWidths(a, dx); *h = ScriptString_pSize(a)->cy; ScriptStringFree(&a); if (FAILED(e)) return -1; }
    else { GCP_RESULTSW g = { sizeof g }; g.lpDx = dx; g.nGlyphs = n; *h = HIWORD(GetCharacterPlacementW(d, s, n, 0, &g, GCP_USEKERNING)); }
    BOOL fits = key && *h < 256; for (int i = 0; i < n; i++) { w += dx[i]; if (dx[i] < 0 || dx[i] > 255) fits = FALSE; }
    if (fits) { PC[key&255].key = key; PC[key&255].h = (u8)*h; for (int i = 0; i < n; i++) PC[key&255].dx[i] = (u8)dx[i]; } return w; }
int g_textw(const WCHAR *s, int x, int y, int w, int h, int f, u32 c, int al) {
    if (!*s || w <= 0 || y >= cs.clip.bottom || y+h <= cs.clip.top || x >= cs.clip.right || x+w <= cs.clip.left) return 0;
    use(font(f, s)); SetTextColor(cs.dc, RGB(c>>16&255, c>>8&255, c&255));
    const WCHAR *full = s; RECT r = { x, y, x+w, y+h }, q; int n = (int)wcslen(s), dx[604], th, k = 3; BOOL as;
    if (latin(s, n, &as)) { WCHAR b[604]; int tw = place(cs.dc, s, n, as, dx, &th); if (tw < 0) k = 0;
        if (tw > w) { SIZE e; GetTextExtentPoint32W(cs.dc, L"...", 3, &e); int u = 0; for (k = 0; k < n && u+dx[k] <= w-e.cx; k++) u += dx[k]; BOOL near_ = k < n && u+dx[k]-(w-e.cx) <= NEAR_; memcpy(b, s, k*2); memcpy(b+k, L"...", 8); s = b; n = k+3; tw = place(cs.dc, s, n, as, dx, &th); if (as || near_ || tw != u+e.cx || w-tw <= NEAR_) k = 0; }
        if (k > 2) { if (IntersectRect(&q, &r, &cs.clip)) ExtTextOutW(cs.dc, al == 1 ? x+(w-tw)/2 : al == 2 ? x+w-tw : x, y+(h-th)/2, ETO_CLIPPED, &q, s, n, dx); return 0; }
        s = full; }
    clip_on();
    DrawTextW(cs.dc, s, -1, &r, DT_SINGLELINE|DT_NOPREFIX|DT_VCENTER|DT_END_ELLIPSIS|(al == 1 ? DT_CENTER : al == 2 ? DT_RIGHT : 0));
    SelectClipRgn(cs.dc, 0); return 0;
}
int g_text(const char *s, int x, int y, int w, int h, int f, u32 c, int al) { if (y >= cs.clip.bottom || y+h <= cs.clip.top || x >= cs.clip.right || x+w <= cs.clip.left) return 0; WCHAR b[600]; u8w(s, -1, b, 600); return g_textw(b, x, y, w, h, f, c, al); }
int g_measure(const char *s, int f) {
    WCHAR b[600]; int n = u8w(s, -1, b, 600); SIZE z = {0}; HFONT ft = font(f, b); if (cs.dc) { use(ft); GetTextExtentPoint32W(cs.dc, b, n, &z); return z.cx; }
    HDC d = GetDC(0); HGDIOBJ o = SelectObject(d, ft); GetTextExtentPoint32W(d, b, n, &z); SelectObject(d, o); ReleaseDC(0, d); return z.cx;
}
// ---- smooth text masks: drawn 4x too big by Windows in small tiles, then averaged down
#define SS 4
static BOOL has_script(const WCHAR *s, int n, int *kana, int *hang, int *han, int *other) {
    *kana = *hang = *han = *other = 0;
    for (int i = 0; i < n; i++) { WCHAR c = s[i];
        if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0xFF66 && c <= 0xFF9F)) (*kana)++; else if ((c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x1100 && c <= 0x11FF)) (*hang)++;
        else if (c >= 0x2E80 && c <= 0x9FFF) (*han)++; else if (c >= 0x180 && !(c >= 0x2010 && c <= 0x2026) && c != 0x20AC) (*other)++; }
    return *kana || *hang || *han || *other;
}
const WCHAR *face_for(const WCHAR *s, int n, int sel) {
    static const WCHAR *F[] = { L"Wisp Display", L"Segoe UI Semibold", L"Bahnschrift", L"Georgia", L"Comic Sans MS" };
    int ka, hg, hn, ot;
    if (has_script(s, n, &ka, &hg, &hn, &ot)) return ka ? L"Yu Gothic UI Semibold" : hg ? L"Malgun Gothic" : hn ? L"Microsoft YaHei UI" : L"Segoe UI Semibold";
    return F[CLAMP(sel,0,COUNT(F)-1)];
}
static HFONT big_font(const WCHAR *s, int n, float px, int sel) {
    const WCHAR *f = face_for(s, n, sel); int bold = sel >= 2 || !wcscmp(f, L"Malgun Gothic") || !wcscmp(f, L"Microsoft YaHei UI");
    return CreateFontW(-(int)lroundf(px*SS), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, f);
}
float text_width(const WCHAR *s, int n, float px, int sel) {
    HDC d = CreateCompatibleDC(0); HFONT f = big_font(s, n, px, sel); HGDIOBJ o = SelectObject(d, f); SIZE z = {0};
    GetTextExtentPoint32W(d, s, n, &z); SelectObject(d, o); DeleteObject(f); DeleteDC(d); return (float)z.cx/SS;
}
BOOL text_mask(Mask *m, const WCHAR *s, int n, float px, int sel, int maxw, float *xs) {
    memset(m, 0, sizeof *m); if (n <= 0) return FALSE;
    HDC d = CreateCompatibleDC(0); HFONT f = big_font(s, n, px, sel); SelectObject(d, f); TEXTMETRICW tm; GetTextMetricsW(d, &tm);
    int *ex = malloc((n+1)*sizeof(int)); SIZE z = {0}; int fit = n;
    GetTextExtentExPointW(d, s, n, 0x7FFFFFF, &fit, ex, &z);
    int pad = 2; m->w = MIN2((z.cx+SS-1)/SS+pad*2, maxw > 0 ? maxw : 1<<20); m->h = (tm.tmHeight+SS-1)/SS; m->ascent = tm.tmAscent/SS; m->a = calloc(m->w, m->h);
    if (xs) { xs[0] = pad; for (int i = 0; i < n; i++) xs[i+1] = pad+(float)ex[i]/SS; }
    free(ex);
    int th = m->h*SS, tw = MAX2(SS, MIN2(STRIP_PX/th, m->w*SS))/SS*SS; BITMAPINFO bi = { { sizeof bi.bmiHeader, tw, -th, 1, 32, BI_RGB } }; u32 *p = 0;
    HBITMAP b = CreateDIBSection(d, &bi, DIB_RGB_COLORS, (void**)&p, 0, 0);
    if (b && m->a) { SelectObject(d, b); SetBkMode(d, TRANSPARENT); SetTextColor(d, 0xFFFFFF);
        for (int x = 0; x < m->w; x += tw/SS) {
            memset(p, 0, (size_t)tw*th*4); TextOutW(d, (pad-x)*SS, 0, s, n); GdiFlush();
            int cw = MIN2(tw/SS, m->w-x);
            for (int j = 0; j < m->h; j++) for (int i = 0; i < cw; i++) { __m128i v = _mm_setzero_si128(); for (int q = 0; q < SS; q++) v = _mm_add_epi32(v, _mm_and_si128(_mm_loadu_si128((__m128i*)(p+(j*SS+q)*tw+i*SS)), _mm_set1_epi32(0xFF00)));
                v = _mm_add_epi32(v, _mm_srli_si128(v, 8)); v = _mm_add_epi32(v, _mm_srli_si128(v, 4)); m->a[j*m->w+x+i] = (u8)((_mm_cvtsi128_si32(v)>>8)/(SS*SS)); } } }
    DeleteDC(d); if (b) DeleteObject(b); DeleteObject(f); return m->a != 0;
}
// headings: a few masks are kept, because a heading spans several strips
static struct { u32 key; Mask m; u32 used; } HC[6]; static u32 hcTick;
void g_display_free(void) { for (int i = 0; i < COUNT(HC); i++) { free(HC[i].m.a); HC[i].m.a = 0; HC[i].key = 0; } }
void g_display(const char *s, int x, int y, int maxw, float px, u32 c) {
    px = DPF(px); int hh = (int)(px*1.5f); if (!*s || y >= cs.clip.bottom || y+hh <= cs.clip.top) return;
    u32 key = fnv_str(s, (u32)(px*64)*31+maxw+1); int k = -1, old = 0;
    for (int i = 0; i < COUNT(HC); i++) { if (HC[i].key == key && HC[i].m.a) k = i; if (HC[i].used < HC[old].used) old = i; }
    if (k < 0) { k = old; free(HC[k].m.a); WCHAR w[400]; int n = u8w(s, -1, w, 396);
        if (text_width(w, n, px, 0) > maxw) { while (n > 1 && text_width(w, n, px, 0) + px*0.8f > maxw) n -= n > 60 ? 8 : 1; while (n > 1 && w[n-1] == ' ') n--; w[n++] = 0x2026; w[n] = 0; }
        text_mask(&HC[k].m, w, n, px, 0, maxw+4, 0); HC[k].key = key; }
    HC[k].used = ++hcTick; Mask *m = &HC[k].m;
    int x0=x-2, y0=y, x1=x-2+m->w, y1=y+m->h; if (!clipr(&x0,&y0,&x1,&y1)) return; GdiFlush();
    for (int j = y0; j < y1; j++) { u32 *row = ROW(j); u8 *r = m->a+(j-y)*m->w; for (int i = x0; i < x1; i++) blend(row+i, c, r[i-x+2]); }
}
int g_display_w(const char *s, float px) { WCHAR w[400]; int n = u8w(s, -1, w, 400); return (int)ceilf(text_width(w, n, DPF(px), 0)); }
// where each line of a wrapped text starts (st[lines] = n+1); 0 = let Windows do it: double blanks, words wider than the box, near ties
#define MAXL 40
static int wrap(HDC d, const WCHAR *s, int n, int w, int *dx, int *h, int *st) {
    BOOL as; if (!latin(s, n, &as) || as || s[0] == ' ' || s[n-1] == ' ') return 0;
    for (int i = 0; i < n; i++) if (s[i] > 0x24F && s[i] != 0x2019) return 0;   // Windows may also break lines at dashes and dots
    place(d, s, n, FALSE, dx, h); int k = 0, u = 0; st[k++] = 0;
    for (int a = 0; a < n;) { int e = a, z = 0; while (e < n && s[e] != ' ') z += dx[e++]; if (e == a || z > w-NEAR_ || k == MAXL) return 0;    // next word: [a, e)
        int t = u+z-w; if (t >= -NEAR_ && t <= NEAR_) return 0;
        if (t > 0) { st[k++] = a; u = 0; } u += z+(e < n ? dx[e] : 0); a = e+1; }
    st[k] = n+1; return k;
}
void g_wrap(const WCHAR *s, RECT r, int f, u32 c) { use(font(f, s)); SetTextColor(cs.dc, RGB(c>>16&255, c>>8&255, c&255)); int dx[600], st[MAXL+1], h; RECT q; if (!IntersectRect(&q, &r, &cs.clip)) return;
    int k = wrap(cs.dc, s, (int)wcslen(s), r.right-r.left, dx, &h, st); if (k) { for (int i = 0, y = r.top; i < k; i++, y += h) if (y < q.bottom && y+h > q.top) ExtTextOutW(cs.dc, r.left, y, ETO_CLIPPED, &q, s+st[i], st[i+1]-1-st[i], dx+st[i]); return; }
    clip_on(); DrawTextW(cs.dc, s, -1, &r, DT_WORDBREAK|DT_NOPREFIX); SelectClipRgn(cs.dc, 0); }
void g_wrap_h(HDC d, const WCHAR *s, RECT *r, int f) { HFONT ft = font(f, s); if (GetCurrentObject(d, OBJ_FONT) != ft) SelectObject(d, ft); int dx[600], st[MAXL+1], h;
    int k = wrap(d, s, (int)wcslen(s), r->right-r->left, dx, &h, st); if (k) { r->bottom = r->top+k*h; return; }
    DrawTextW(d, s, -1, r, DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX); }
