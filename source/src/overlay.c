// The lyrics overlay: one small see-through window that stays on top and lets every click pass,
// except while Ctrl is held: then the words can be dragged.
// It is an ordinary window of this program. It never opens, reads or hooks any other program.
#include "common.h"
#include <emmintrin.h>
#ifndef ULW_EX_NORESIZE
#define ULW_EX_NORESIZE 8
#endif
BOOL g_ovEdit, g_ovMute; static HWND w; static HDC dc; static HBITMAP bm; static u32 *px; static int W, H;
typedef struct { Mask m; float *xs; int from, n, x, y; } Row;           // characters [from, from+n) of the shown string
static Row row[3]; static int nCur, nRow;                               // rows of the current line, then maybe the next line
static u8 *halo; static float pill[4], pillA[4], pillB[4];              // x y w h: now, start and end of its little move
static int mode = -1, shown = -9; static i64 t0, songAt, pausedAt; static BOOL vis, dirty; static WCHAR title[420], sub[420]; static int lastWipe;
enum { M_NONE, M_TITLE, M_LINE, M_DOTS, M_EDIT };

u32 ov_color(void) { static const u32 C_[] = { 0, 0xFFFFFF, 0xFFB865, 0x7FE3B5, 0x7CC7FF, 0xFF9BB3, 0xBCA6FF }; return S.ovColor ? C_[S.ovColor] : g_accent; }
static void rows_free(void) { for (int i = 0; i < 3; i++) { free(row[i].m.a); free(row[i].xs); } memset(row, 0, sizeof row); nRow = nCur = 0; }
static void buf_free(void) { if (dc) DeleteDC(dc); if (bm) DeleteObject(bm); dc = 0; bm = 0; px = 0; free(halo); halo = 0; W = H = 0; }
static BOOL buf(void) { if (px && W == S.ovW && H == S.ovH) return TRUE; buf_free(); W = S.ovW; H = S.ovH; BITMAPINFO bi = { { sizeof bi.bmiHeader, W, -H, 1, 32, BI_RGB } }; dc = CreateCompatibleDC(0); bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&px, 0, 0); halo = calloc(W, H); if (!bm || !halo) { buf_free(); return FALSE; } SelectObject(dc, bm); return TRUE; }
static BOOL mk(Row *r, const WCHAR *s, int from, int n, float size) { r->xs = malloc((n+1)*sizeof(float)); r->from = from; r->n = n; return text_mask(&r->m, s+from, n, size, S.ovFont, 0, r->xs); }

static void blur(u8 *a, int w_, int h, int r, int x0, int y0, int x1, int y1) { // box blur, twice each way. Only [x0,x1)x[y0,y1) has ink, it spreads by 2r at most
    x0 = MAX2(x0-2*r, 0); y0 = MAX2(y0-2*r, 0); x1 = MIN2(x1+2*r, w_); y1 = MIN2(y1+2*r, h); int n = x1-x0, m = y1-y0, k = 2*r+1; if (n <= 0 || m <= 0) return;
    u8 *b = malloc((size_t)n*m); u16 *sum = malloc(n*2); u32 mul = (1u<<24)/k+1; a += (size_t)y0*w_+x0; if (!b || !sum) { free(b); free(sum); return; }   // s*mul>>24 is s/k for every k below 256
    for (int p = 0; p < 2; p++) {
        for (int y = 0; y < m; y++) { u8 *t = a+(size_t)y*w_, *d = b+(size_t)y*n; u32 s = 0; for (int i = 0; i <= r && i < n; i++) s += t[i]; for (int x = 0; x < n; x++) { d[x] = s*mul>>24; s += (x+r+1 < n ? t[x+r+1] : 0)-(x-r >= 0 ? t[x-r] : 0); } }
        memset(sum, 0, n*2); for (int y = 0; y <= r && y < m; y++) for (int x = 0; x < n; x++) sum[x] += b[(size_t)y*n+x];
        static const u8 none[8]; const __m128i z = _mm_setzero_si128(); const __m128 fk = _mm_set1_ps((float)k);
        for (int y = 0; y < m; y++) { u8 *d = a+(size_t)y*w_; const u8 *in = y+r+1 < m ? b+(size_t)(y+r+1)*n : 0, *out = y-r >= 0 ? b+(size_t)(y-r)*n : 0; int x = 0;
            for (; x+8 <= n; x += 8) { __m128i s = _mm_loadu_si128((__m128i*)(sum+x)), q = _mm_packs_epi32(_mm_cvttps_epi32(_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(s, z)), fk)), _mm_cvttps_epi32(_mm_div_ps(_mm_cvtepi32_ps(_mm_unpackhi_epi16(s, z)), fk)));
                _mm_storel_epi64((__m128i*)(d+x), _mm_packus_epi16(q, q)); s = _mm_sub_epi16(_mm_add_epi16(s, _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i*)(in ? in+x : none)), z)), _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i*)(out ? out+x : none)), z)); _mm_storeu_si128((__m128i*)(sum+x), s); }
            for (; x < n; x++) { d[x] = sum[x]*mul>>24; sum[x] += (in ? in[x] : 0)-(out ? out[x] : 0); } } }
    free(b); free(sum); }
// lay out a line (and the one after it) inside the box
static void layout(const WCHAR *cur, int cn, const WCHAR *nx, int nn) {
    rows_free(); float pad = MAX2(8.0f, H*0.13f), room = W-pad*2.6f; BOOL two = nx && nn && S.ovNext; float big = S.ovSize ? DPF(S.ovSize/10.0f) : H*(two ? 0.41f : 0.50f); big = CLAMP(big, 8, H*0.9f);
    float wd = text_width(cur, cn, big, S.ovFont); int cut = 0;
    if (wd > room) { float k = room/wd; if (k >= 0.72f) big *= k; else { // too long: break it in two, near the middle
            int best = -1; for (int i = 1; i < cn; i++) if (cur[i] == ' ' || cur[i] >= 0x2E80) if (best < 0 || abs(i-cn/2) < abs(best-cn/2)) best = i; if (best < 0) best = cn/2; cut = best; int b2 = cur[cut] == ' ' ? cut+1 : cut; float a = text_width(cur, cut, big, S.ovFont), b = text_width(cur+b2, cn-b2, big, S.ovFont), m = MAX2(a, b); big = MIN2(big, H*0.36f)*1.0f; m *= 1; a = MAX2(text_width(cur, cut, big, S.ovFont), text_width(cur+b2, cn-b2, big, S.ovFont)); if (a > room) big *= room/a; mk(&row[0], cur, 0, cut, big); mk(&row[1], cur, b2, cn-b2, big); nCur = nRow = 2; two = FALSE; } }
    if (!cut) { mk(&row[0], cur, 0, cn, big); nCur = nRow = 1; }
    if (two) { float sm = S.ovSize ? big*0.56f : H*0.215f; float nw = text_width(nx, nn, sm, S.ovFont); if (nw > room) sm *= MAX2(room/nw, 0.75f); int k = nn; while (k > 4 && text_width(nx, k, sm, S.ovFont) > room) k--; mk(&row[1], nx, 0, k, sm); nRow = 2; }
    int tot = 0; for (int i = 0; i < nRow; i++) tot += (int)(row[i].m.h*(nRow > 1 ? 0.92f : 1)); int y = MAX2(0, (H-tot)/2), mx = 0, x0 = W, y0 = y;
    for (int i = 0; i < nRow; i++) { Row *r = row+i; int slack = W-r->m.w; r->x = S.ovAlign == 1 ? slack/2 : S.ovAlign == 0 ? (int)pad : slack-(int)pad; if (r->x < 0) r->x = 0; r->y = y; y += (int)(r->m.h*(nRow > 1 ? 0.92f : 1)); x0 = MIN2(x0, r->x); mx = MAX2(mx, r->x+r->m.w); }
    float pw = pad*0.9f, ph = H*0.05f; pillB[0] = MAX2(0,x0-pw); pillB[1] = MAX2(0,y0-ph); pillB[2] = MIN2(W,mx+pw)-pillB[0]; pillB[3] = MIN2(H,y+ph)-pillB[1];
    memset(halo, 0, W*H); int ix0 = W, iy0 = H, ix1 = 0, iy1 = 0; for (int i = 0; i < nRow; i++) { Row *r = row+i; if (!r->m.a) continue; ix0 = MIN2(ix0, r->x); iy0 = MIN2(iy0, r->y); ix1 = MAX2(ix1, MIN2(W, r->x+r->m.w)); iy1 = MAX2(iy1, MIN2(H, r->y+r->m.h)); for (int j = 0; j < r->m.h && r->y+j < H; j++) for (int k = 0; k < r->m.w && r->x+k < W; k++) if (r->m.a[j*r->m.w+k]) halo[(r->y+j)*W+r->x+k] = r->m.a[j*r->m.w+k]; }
    blur(halo, W, H, MAX2(1, H/38), ix0, iy0, ix1, iy1); }
static inline u32 over(u32 d, u32 c, u32 a) { if (!a) return d; if (a >= 255) return 0xFF000000|c; u32 ia = 255-a, o = 0; for (int s = 0; s < 32; s += 8) { u32 sv = s == 24 ? a : ((c>>s&255)*a+127)/255; o |= (sv+((d>>s&255)*ia+127)/255)<<s; } return o; }
// the same sum for a whole row, four pixels at a time: colours from c[], or the one colour k
static void over_row(u32 *d, const u32 *c, u32 k, const u8 *a, int n) { const __m128i z = _mm_setzero_si128(), one = _mm_set1_epi16(1), h = _mm_set1_epi16(127), ff = _mm_set1_epi16(255), op = _mm_set1_epi32((int)0xFF000000), kk = _mm_set1_epi32((int)k); int x = 0;
    #define D255(v) (v = _mm_add_epi16(v, h), _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(v, one), _mm_srli_epi16(v, 8)), 8))
    for (; x+4 <= n; x += 4) { int a4; memcpy(&a4, a+x, 4); if (!a4) continue; __m128i A = _mm_unpacklo_epi8(_mm_cvtsi32_si128(a4), z), C = _mm_or_si128(c ? _mm_loadu_si128((__m128i*)(c+x)) : kk, op), D_ = _mm_loadu_si128((__m128i*)(d+x)), o[2]; A = _mm_unpacklo_epi16(A, A);
        for (int i = 0; i < 2; i++) { __m128i q = i ? _mm_unpackhi_epi32(A, A) : _mm_unpacklo_epi32(A, A), u = _mm_mullo_epi16(i ? _mm_unpackhi_epi8(C, z) : _mm_unpacklo_epi8(C, z), q), v = _mm_mullo_epi16(i ? _mm_unpackhi_epi8(D_, z) : _mm_unpacklo_epi8(D_, z), _mm_sub_epi16(ff, q)); o[i] = _mm_add_epi16(D255(u), D255(v)); }
        _mm_storeu_si128((__m128i*)(d+x), _mm_packus_epi16(o[0], o[1])); }
    for (; x < n; x++) d[x] = over(d[x], c ? c[x] : k, a[x]); }
static void rrsoft(float *p, u32 c, int alpha, float soft, int x0, int x1) { float r = MIN2(p[3]/2, H*0.30f), cx = p[0]+p[2]/2, cy = p[1]+p[3]/2; int n = x1-x0; if (n <= 0) return; u8 *al = malloc(n+4); if (!al) return;
    const __m128 z = _mm_setzero_ps(), one = _mm_set1_ps(1), hf = _mm_set1_ps(0.5f), R = _mm_set1_ps(r), sg = _mm_set1_ps(-0.0f);
    for (int y = 0; y < H; y++) { float dy = fabsf(y+0.5f-cy)-p[3]/2+r; const __m128 DY = _mm_set1_ps(dy); int a = 0, b = n;
        #define SOFT4(at, full) { __m128 dx = _mm_add_ps(_mm_sub_ps(_mm_andnot_ps(sg, _mm_sub_ps(_mm_add_ps(_mm_cvtepi32_ps(_mm_add_epi32(_mm_set1_epi32(x0+(at)), _mm_set_epi32(3,2,1,0))), hf), _mm_set1_ps(cx))), _mm_set1_ps(p[2]/2)), R), \
            m = _mm_and_ps(_mm_cmpgt_ps(dx, z), _mm_cmpgt_ps(DY, z)), d = _mm_sub_ps(_mm_or_ps(_mm_and_ps(m, _mm_sqrt_ps(_mm_add_ps(_mm_mul_ps(dx, dx), _mm_mul_ps(DY, DY)))), _mm_andnot_ps(m, _mm_max_ps(dx, DY))), R), \
            v = _mm_min_ps(_mm_max_ps(_mm_sub_ps(_mm_sub_ps(hf, _mm_div_ps(d, _mm_set1_ps(soft))), _mm_set1_ps(soft > 1.5f ? 0.5f : 0)), z), one); full = _mm_movemask_ps(_mm_cmpeq_ps(v, one)) == 15; \
            __m128i i = _mm_cvttps_epi32(_mm_mul_ps(_mm_mul_ps(v, _mm_sub_ps(_mm_set1_ps(2), v)), _mm_set1_ps((float)alpha))); i = _mm_packs_epi32(i, i); int o = _mm_cvtsi128_si32(_mm_packus_epi16(i, i)); memcpy(al+(at), &o, 4); }
        int f = 0; for (; a < n; a += 4) { SOFT4(a, f) if (f) break; }          // it only fades towards the ends: once full from both sides, all between is full
        if (f) { for (f = 0; b > a+4;) { b -= 4; SOFT4(b, f) if (f) break; } if (b > a+4) memset(al+a+4, alpha, b-a-4); }
        over_row(px+(size_t)y*W+x0, 0, c, al, n); }
    free(al); }
// colours of the letters: `wipe` = x position up to which the row is already sung
static void draw_row(Row *r, float wipe, u32 lit, u32 dim, int alpha, int dy, int x0, int x1) { float edge = MAX2(4.0f, r->m.h*0.22f); int k0 = MAX2(0, x0-r->x), n = MIN2(r->m.w, x1-r->x)-k0; if (n <= 0 || !r->m.a) return; u32 *c = malloc(n*5); if (!c) return; u8 *al = (u8*)(c+n), tb[256]; for (int i = 0; i < 256; i++) tb[i] = i*alpha/255;
    for (int k = 0; k < n; k++) { float t = (wipe-(k0+k+0.5f))/edge+0.5f; c[k] = t >= 1 ? lit : t <= 0 ? dim : mix(dim, lit, (int)(t*255)); }
    for (int j = 0; j < r->m.h; j++) { int y = r->y+j+dy; if (y < 0 || y >= H) continue; const u8 *a = r->m.a+(size_t)j*r->m.w+k0; for (int k = 0; k < n; k++) al[k] = tb[a[k]]; over_row(px+(size_t)y*W+r->x+k0, c, 0, al, n); } free(c); }
static void wipe_at(const LLine *l, i64 pos, float *out, int *busy, i64 *next) { // for each current row
    *busy = 0; *next = 1<<30; for (int i = 0; i < nCur; i++) out[i] = -1e6f; if (!l) return;
    if (L.timing < LT_WORD && !S.guessWords) { for (int i = 0; i < nCur; i++) out[i] = 1e6f; return; }
    for (int k = 0; k < l->nWord; k++) { LWord *q = L.word+l->word+k; if (pos < (i64)q->start) { *next = q->start-pos; break; } int a = q->text-l->text, b = a+q->len; float f = q->end > q->start ? CLAMP((pos-(i64)q->start)/(float)(q->end-q->start), 0, 1) : 1; if (f < 1) *busy = 1;
        for (int i = 0; i < nCur; i++) { Row *r = row+i; if (b <= r->from) continue; if (a >= r->from+r->n) { out[i] = 1e6f; continue; } int ra = CLAMP(a-r->from, 0, r->n), rb = CLAMP(b-r->from, 0, r->n); float e = r->m.h*0.22f; out[i] = r->xs[ra]-e/2+(r->xs[rb]-r->xs[ra]+e)*f; } } }
static void push(int x0, int x1) { POINT s = {0}, p = { S.ovX, S.ovY }; SIZE z = { W, H }; BLENDFUNCTION b = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA }; RECT rc = { x0, 0, x1, H }; UPDATELAYEREDWINDOWINFO u = { sizeof u, 0, &p, &z, dc, &s, 0, &b, ULW_ALPHA, x1-x0 < W ? &rc : 0 }; if (!UpdateLayeredWindowIndirect(w, &u)) { u.prcDirty = 0; UpdateLayeredWindowIndirect(w, &u); } }
static BOOL held; static POINT grab;                                     // a Ctrl+drag in progress, and where in the box it was caught
static void clicks(BOOL take) { LONG_PTR x = GetWindowLongPtrW(w, GWL_EXSTYLE), n = take ? x&~WS_EX_TRANSPARENT : x|WS_EX_TRANSPARENT; if (n != x) SetWindowLongPtrW(w, GWL_EXSTYLE, n); }
static void drop(void) { if (!held) return; held = FALSE; ReleaseCapture(); settings_save(); }
static void setvis(BOOL v) { if (v == vis) return; vis = v; if (v) SetTimer(w, 1, 50, 0); else { KillTimer(w, 1); drop(); if (!g_ovEdit) clicks(FALSE); } ShowWindow(w, v ? SW_SHOWNOACTIVATE : SW_HIDE); if (!v) { rows_free(); buf_free(); mode = -1; shown = -9; } }
static void draw(i64 pos, const LLine *l, float dots, int x0, int x1, float *wipe) { float t = S.ovAnim ? CLAMP((now_ms()-t0)/170.0f, 0, 1) : 1, e = 1-(1-t)*(1-t); (void)pos; (void)l;
    for (int i = 0; i < 4; i++) pill[i] = pillA[i]+(pillB[i]-pillA[i])*e;
    for (int y = 0; y < H; y++) memset(px+y*W+x0, 0, (x1-x0)*4);
    int ba = S.ovBackAlpha*255/100; if (g_ovEdit) rrsoft((float[]){0,0,(float)W,(float)H}, 0x0B0E14, 190, 1, x0, x1); else if (S.ovBack) rrsoft(pill, 0x0B0E14, ba, S.ovBack == 1 ? MAX2(8.0f, H*0.16f) : 1, x0, x1);
    int alpha = (int)(255*e), dy = (int)lroundf((1-e)*H*0.07f); u32 lit = ov_color(), dim = S.ovColor == 1 ? 0x9AA1B0 : 0xDFE3EA;
    if (mode != M_DOTS) { int hs = S.ovBack == 2 ? 0 : S.ovBack ? 170 : 330; u8 tb[256], *al = hs ? malloc(x1-x0+1) : 0; if (al) { for (int i = 0; i < 256; i++) tb[i] = MIN2(i*hs/100, 235)*alpha/255; for (int y = MAX2(dy,0); y < H; y++) { const u8 *h = halo+(size_t)(y-dy)*W+x0; for (int x = 0; x < x1-x0; x++) al[x] = tb[h[x]]; over_row(px+(size_t)y*W+x0, 0, 0x05070A, al, x1-x0); } free(al); }
        for (int i = 0; i < nRow; i++) { BOOL cur = i < nCur; float wp = mode == M_TITLE || mode == M_EDIT ? (cur ? (mode == M_EDIT ? row[0].m.w*0.55f : 1e6f) : -1e6f) : cur ? wipe[i] : -1e6f; draw_row(row+i, wp, mode == M_TITLE ? 0xFFFFFF : lit, cur ? dim : 0xB9BFCB, cur ? alpha : alpha*200/255, dy, x0, x1); } }
    else for (int i = 0; i < 3; i++) { float f = CLAMP(dots*3-i, 0, 1), rad = H*(0.055f+0.02f*f), cx = pill[0]+pill[2]/2+(i-1)*H*0.24f, cy = pill[1]+pill[3]/2; u32 c = mix(0x8D94A3, lit, (int)(f*255)); for (int y = (int)(cy-rad-1); y <= cy+rad+1; y++) for (int x = (int)(cx-rad-1); x <= cx+rad+1; x++) if (x >= x0 && x < x1 && y >= 0 && y < H) { float d = 0.5f-(sqrtf((x+0.5f-cx)*(x+0.5f-cx)+(y+0.5f-cy)*(y+0.5f-cy))-rad); if (d > 0) px[y*W+x] = over(px[y*W+x], c, (u32)(MIN2(d,1)*alpha)); } }
    if (g_ovEdit) { u32 c = lit; int b = MAX2(1, DP(1.5f)); for (int y = 0; y < H; y++) for (int x = x0; x < x1; x++) { BOOL ed = x < b || y < b || x >= W-b || y >= H-b, co = (x < b*3 || x >= W-b*3 || y < b*3 || y >= H-b*3) && (x < H/4 || x >= W-H/4) && (y < H/4 || y >= H-H/4); if (co || (ed && ((x+y)/6)&1)) px[y*W+x] = 0xFF000000|c; } }
    push(x0, x1); }
static void begin(int m, int id) { memcpy(pillA, vis && mode > M_NONE ? pill : pillB, sizeof pill); mode = m; shown = id; t0 = now_ms(); lastWipe = -1; SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }

int ov_tick(i64 pos, BOOL playing) {
    static i64 nextDots; i64 now = now_ms(); if (!w) return 60000; if (dirty) { dirty = FALSE; mode = -1; shown = -9; if (vis) { rows_free(); } }
    if (g_ovEdit) { if (!buf()) return 1000; if (mode != M_EDIT) { static const WCHAR a[] = L"The words will light up here", b[] = L"Drag to move, pull an edge to resize, Enter when done"; layout(a, COUNT(a)-1, b, COUNT(b)-1); if (nRow < 2) nCur = nRow; begin(M_EDIT, 0); t0 -= 1000; memcpy(pillA, pillB, sizeof pill); draw(0, 0, 0, 0, W, 0); setvis(TRUE); } return 60000; }
    if (!S.overlay || !N.src || g_ovMute) { setvis(FALSE); return 60000; }
    if (playing) pausedAt = 0; else { if (!pausedAt) pausedAt = now; if (now-pausedAt > 3000) { setvis(FALSE); return 60000; } }
    int i = lyr_line_at(pos), want = M_NONE, id = -1; float dots = 0; i64 until = 60000;
    if (L.timing >= LT_LINE) {
        LLine *l = i >= 0 ? L.line+i : 0, *n = i+1 < L.nLine ? L.line+i+1 : 0;
        if (l && (pos < (i64)l->end+900 || (n && n->start-l->end < 5000))) { want = M_LINE; id = i; until = n ? n->start-pos : l->end+900-pos; if (!(n && n->start-l->end < 5000)) until = MIN2(until, (i64)l->end+900-pos); }
        else if (n) { i64 from = l ? l->end+900 : 0; if (now-songAt < 3500 && !l) { want = M_TITLE; until = MIN2(3500-(now-songAt), n->start-pos); } else { want = M_DOTS; id = i; dots = n->start > from ? (float)(pos-from)/(n->start-from) : 1; until = n->start-pos; } }
    } else if (now-songAt < 4500) { want = M_TITLE; until = 4500-(now-songAt); }
    if (want == M_NONE) { setvis(FALSE); return (int)CLAMP(until, 50, 60000); }
    if (!buf()) return 1000; BOOL fresh = FALSE;
    if (want != mode || id != shown) { fresh = TRUE;
        if (want == M_LINE) { LLine *l = L.line+i, *n = i+1 < L.nLine ? l+1 : 0; layout(L.txt+l->text, l->len, n ? L.txt+n->text : 0, n ? n->len : 0); }
        else if (want == M_TITLE) layout(title, (int)wcslen(title), sub, (int)wcslen(sub));
        else { rows_free(); pillB[2] = H*0.95f; pillB[3] = H*0.36f; pillB[0] = S.ovAlign == 1 ? (W-pillB[2])/2 : S.ovAlign ? W-pillB[2] : 0; pillB[1] = H*0.12f; }
        begin(want, id); nextDots = 0; }
    float wipe[3]; int busy = 0; i64 nw = 1<<30; if (want == M_LINE) wipe_at(L.line+i, pos, wipe, &busy, &nw);
    BOOL moving = S.ovAnim && now-t0 < 200;
    if (fresh || moving) draw(pos, 0, dots, 0, W, wipe);
    else if (want == M_LINE) { int sum = 0; for (int k = 0; k < nCur; k++) sum = sum*31+(int)(CLAMP(wipe[k], -9, 9999)*2); if (sum != lastWipe) { static float pw[3]; int x0 = W, x1 = 0; for (int k = 0; k < nCur; k++) { float a = MIN2(wipe[k], pw[k]), b = MAX2(wipe[k], pw[k]); if (lastWipe == -1) a = -1e6f, b = 1e6f; int e = (int)(row[k].m.h*0.22f)+3; if (a == b) continue; x0 = MIN2(x0, row[k].x+(int)MAX2(a,-1000.0f)-e); x1 = MAX2(x1, row[k].x+(int)MIN2(b,20000.0f)+e); pw[k] = wipe[k]; } x0 = CLAMP(x0, 0, W); x1 = CLAMP(x1, 0, W); if (x1 > x0) draw(pos, 0, 0, x0, x1, wipe); lastWipe = sum; } }
    else if (want == M_DOTS && now >= nextDots) { draw(pos, 0, dots, 0, W, 0); nextDots = now+250; }
    setvis(TRUE);
    if (moving) return 15; if (!playing) return 400; if (busy) return 33; i64 r = MIN2(until, nw); if (want == M_DOTS) r = MIN2(r, 250); return (int)CLAMP(r, 5, 60000); }
void ov_song(const char *t, const char *a) { u8w(t, -1, title, 420); u8w(a, -1, sub, 420); songAt = now_ms(); mode = -1; shown = -9; }
void ov_invalidate(void) { dirty = TRUE; }
static void place(void) { RECT r = { S.ovX, S.ovY, S.ovX+S.ovW, S.ovY+S.ovH }; int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN); if (S.ovW < 60 || S.ovH < 20 || S.ovW > 6000 || S.ovH > 2000 || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) { S.ovX = sw*567/1920; S.ovY = 0; S.ovW = MAX2(200, sw*520/1920); S.ovH = MAX2(40, sh*74/1080); } }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_NCHITTEST: if (!g_ovEdit) return GetWindowLongPtrW(h, GWL_EXSTYLE)&WS_EX_TRANSPARENT ? HTTRANSPARENT : HTCLIENT; { int x = GET_X_LPARAM(b)-S.ovX, y = GET_Y_LPARAM(b)-S.ovY, e = DP(9); BOOL l = x < e, r = x >= S.ovW-e, t = y < e, o = y >= S.ovH-e; return t ? (l ? HTTOPLEFT : r ? HTTOPRIGHT : HTTOP) : o ? (l ? HTBOTTOMLEFT : r ? HTBOTTOMRIGHT : HTBOTTOM) : l ? HTLEFT : r ? HTRIGHT : HTCAPTION; }
    case WM_TIMER: if (!g_ovEdit) clicks(held || GetAsyncKeyState(VK_CONTROL) < 0); return 0;   // no hook: just look at the key 20 times a second while the words show
    case WM_LBUTTONDOWN: if (!g_ovEdit) { GetCursorPos(&grab); grab.x -= S.ovX; grab.y -= S.ovY; held = TRUE; SetCapture(h); } return 0;
    case WM_MOUSEMOVE: if (held) { POINT p; GetCursorPos(&p); S.ovX = p.x-grab.x; S.ovY = p.y-grab.y; SetWindowPos(h, 0, S.ovX, S.ovY, 0, 0, SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE); } return 0;
    case WM_LBUTTONUP: case WM_CAPTURECHANGED: drop(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)b)->ptMinTrackSize = (POINT){ DP(160), DP(32) }; return 0;
    case WM_WINDOWPOSCHANGED: if (g_ovEdit) { WINDOWPOS *p = (WINDOWPOS*)b; if (!(p->flags&SWP_NOMOVE)) { S.ovX = p->x; S.ovY = p->y; } if (!(p->flags&SWP_NOSIZE) && (p->cx != S.ovW || p->cy != S.ovH)) { S.ovW = p->cx; S.ovH = p->cy; dirty = TRUE; ov_tick(0, FALSE); } } return 0;
    case WM_KEYDOWN: if (a == VK_RETURN || a == VK_ESCAPE) ov_edit(FALSE); return 0;
    case WM_NCLBUTTONDBLCLK: ov_edit(FALSE); return 0;
    case WM_MOUSEACTIVATE: return g_ovEdit ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_CLOSE: return 0;
    case WM_DISPLAYCHANGE: place(); dirty = TRUE; return 0; }
    return DefWindowProcW(h, m, a, b); }
void ov_init(void) { WNDCLASSW c = { 0, proc, 0, 0, GetModuleHandleW(0), 0, LoadCursorW(0, IDC_SIZEALL), 0, 0, L"WispLyrics" }; RegisterClassW(&c); place(); w = CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE, c.lpszClassName, L"Wisp lyrics", WS_POPUP, S.ovX, S.ovY, S.ovW, S.ovH, 0, 0, c.hInstance, 0); }
void ov_apply(void) { place(); dirty = TRUE; }
void ov_edit(BOOL on) { if (on == g_ovEdit) return; g_ovEdit = on; LONG_PTR x = GetWindowLongPtrW(w, GWL_EXSTYLE); x = on ? x&~(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE) : x|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE; SetWindowLongPtrW(w, GWL_EXSTYLE, x); dirty = TRUE; ov_tick(0, FALSE); if (on) { SetForegroundWindow(w); SetFocus(w); } else { settings_save(); mode = -1; } PostMessageW(g_wnd, WM_NULL, 0, 0); need_paint(); }
