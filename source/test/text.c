// checks that the quick text path in gfx.c gives the very same pixels and heights as DrawTextW. Prints the number of differences.
// gcc -std=gnu11 -O2 -municode -static test/text.c src/gfx.c src/util.c -o build/text.exe -lgdi32 -luser32 -lusp10
#include "../src/common.h"
void g_wrap(const WCHAR *s, RECT r, int f, u32 c); void g_wrap_h(HDC d, const WCHAR *s, RECT *r, int f);
static u32 keep[65536];
static int differs(void) { GdiFlush(); return memcmp(keep, cs.px, cs.w*cs.h*4) != 0; }
static void clear(void) { GdiFlush(); for (int i = 0; i < cs.w*cs.h; i++) cs.px[i] = 0x141414; }
static const char *show(const WCHAR *s) { static char b[900]; char *o = b; for (; *s; s++) o += sprintf(o, *s < 127 ? "%c" : "{%04X}", *s); return b; }
int wmain(int argc, WCHAR **argv) {
    int N = argc > 1 ? _wtoi(argv[1]) : 6000, bad[3] = {0}, shown = 0; srand(argc > 2 ? _wtoi(argv[2]) : 1);
    static const int dpi[] = { 96, 120, 144, 192 };
    for (int q = 0; q < N; q++) {
        if (q%(N/4+1) == 0) { g_fonts_reset(); g_dpi = dpi[q/(N/4+1)]; }
        WCHAR s[128]; int n = 1+rand()%(q&1 ? 90 : 24), f = rand()%F_COUNT; BOOL odd = rand()%4 == 0;
        for (int i = 0; i < n; i++) { int r = rand()%24; s[i] = r < 4 ? ' ' : r < 7 ? 'A'+rand()%26 : r == 7 ? "TVWYLPAFfj"[rand()%10] : r == 8 ? 33+rand()%94 : r == 9 && rand()%3 == 0 ? 0xA1+rand()%0x1AF : r == 10 && rand()%4 == 0 ? 0x2010+rand()%23 : odd && r >= 11 ? (q%3 == 0 ? 0x3041+rand()%86 : q%3 == 1 ? 0x4E00+rand()%300*37 : 0xAC00+rand()%200*28) : 'a'+rand()%26; if (rand()%3 && i && s[i] == ' ' && s[i-1] == ' ') s[i] = 'e'; }
        s[n] = 0; int w = 10+rand()%420, h = 14+rand()%30, x = 1000+rand()%60, y = 500+rand()%20, al = rand()%3; if (!g_strip_begin(990, 490, 500, 130)) return 99;
        if (rand()%2) cs.clip.top += rand()%40; if (rand()%2) cs.clip.left += rand()%60; if (rand()%4 == 0) cs.clip.right -= rand()%300;
        RECT c0 = cs.clip, r = { x, y, x+w, y+h };
        clear(); g_textw(s, x, y, w, h, f, 0xE0D0F0, al); GdiFlush(); memcpy(keep, cs.px, cs.w*cs.h*4); clear();   // the font is still selected
        HRGN rg = CreateRectRgn(c0.left-cs.x0, c0.top-cs.y0, c0.right-cs.x0, c0.bottom-cs.y0); if (c0.left >= x+w || c0.right <= x || c0.top >= y+h) { DeleteObject(rg); continue; }
        SelectClipRgn(cs.dc, rg); DrawTextW(cs.dc, s, -1, &r, DT_SINGLELINE|DT_NOPREFIX|DT_VCENTER|DT_END_ELLIPSIS|(al == 1 ? DT_CENTER : al == 2 ? DT_RIGHT : 0)); SelectClipRgn(cs.dc, 0);
        if (differs()) { bad[0]++; if (shown++ < 12) printf("line  font %d dpi %d w %d al %d '%s'\n", f, g_dpi, w, al, show(s)); }
        r = (RECT){ x, y, x+w, y+400 }; clear(); g_wrap(s, r, f, 0xE0D0F0); GdiFlush(); memcpy(keep, cs.px, cs.w*cs.h*4); clear();
        SelectClipRgn(cs.dc, rg); DrawTextW(cs.dc, s, -1, &r, DT_WORDBREAK|DT_NOPREFIX); SelectClipRgn(cs.dc, 0); DeleteObject(rg);
        if (differs()) { bad[1]++; if (shown++ < 12) printf("wrap  font %d dpi %d w %d '%s'\n", f, g_dpi, w, show(s)); }
        HDC d = GetDC(0); HGDIOBJ o = GetCurrentObject(d, OBJ_FONT); RECT a = { 0, 0, w, 0 }, b = a; g_wrap_h(d, s, &a, f); DrawTextW(d, s, -1, &b, DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX); SelectObject(d, o); ReleaseDC(0, d);
        if (a.bottom != b.bottom) { bad[2]++; if (shown++ < 12) printf("height font %d dpi %d w %d: %ld, should be %ld '%s'\n", f, g_dpi, w, a.bottom, b.bottom, show(s)); }
    }
    printf("%d strings: %d lines, %d wrapped texts, %d heights differ\n", N, bad[0], bad[1], bad[2]); return bad[0]+bad[1]+bad[2] != 0;
}
