#include "common.h"
Settings S = { .volume=80, .repeat=1, .panel=1, .sort=0, .overlay=1, .ovSize=0, .ovBack=1, .ovBackAlpha=62, .ovNext=1, .ovAnim=1, .ovAlign=1,
    .guessWords=1, .online=1, .follow=0, .closeToTray=1, .mediaKeys=1, .wx=-1, .ww=1180, .wh=740 };
char g_server[200] = "https://lrclib.net";
static struct { const char *k; int *v; } K[] = {
    {"volume",&S.volume},{"muted",&S.muted},{"shuffle",&S.shuffle},{"repeat",&S.repeat},{"eq",&S.eqOn},
    {"eq0",&S.eq[0]},{"eq1",&S.eq[1]},{"eq2",&S.eq[2]},{"eq3",&S.eq[3]},{"eq4",&S.eq[4]},{"eq5",&S.eq[5]},
    {"panel",&S.panel},{"sort",&S.sort},{"sort_desc",&S.sortDesc},
    {"lyrics",&S.overlay},{"lyrics_x",&S.ovX},{"lyrics_y",&S.ovY},{"lyrics_w",&S.ovW},{"lyrics_h",&S.ovH},{"lyrics_size",&S.ovSize},
    {"lyrics_back",&S.ovBack},{"lyrics_back_alpha",&S.ovBackAlpha},{"lyrics_font",&S.ovFont},{"lyrics_color",&S.ovColor},
    {"lyrics_next",&S.ovNext},{"lyrics_anim",&S.ovAnim},{"lyrics_align",&S.ovAlign},
    {"shift_all",&S.shift},{"guess_words",&S.guessWords},{"online_lyrics",&S.online},{"follow",&S.follow},{"close_to_tray",&S.closeToTray},{"media_keys",&S.mediaKeys},
    {"x",&S.wx},{"y",&S.wy},{"w",&S.ww},{"h",&S.wh},{"max",&S.wmax},
};
static struct { u32 k; int ms; } *off; static int nOff;
void settings_load(void) {
    WCHAR p[MAX_PATH]; path_data(p, L"settings.txt"); char *t = file_read(p, 0);
    for (char *l = t; l && *l;) {
        char *e = strchr(l, '\n'); if (e) *e = 0;
        char *q = strchr(l, '='); if (q) { *q++ = 0; q[strcspn(q, "\r")] = 0;
            for (int i = 0; i < COUNT(K); i++) if (!strcmp(K[i].k, l)) *K[i].v = atoi(q);
            if (!strcmp(l, "lyrics_server") && !strncmp(q, "http", 4)) { strncpy(g_server, q, sizeof g_server-1); }
        }
        l = e ? e+1 : 0;
    }
    free(t);
    S.volume = CLAMP(S.volume,0,100); S.shift = CLAMP(S.shift,-1000,1000); S.repeat = CLAMP(S.repeat,0,2); S.sort = CLAMP(S.sort,0,4); S.ovSize = CLAMP(S.ovSize,0,1200);
    S.ovBack = CLAMP(S.ovBack,0,2); S.ovBackAlpha = CLAMP(S.ovBackAlpha,10,100); S.ovFont = CLAMP(S.ovFont,0,4); S.ovColor = CLAMP(S.ovColor,0,6);
    S.ovAlign = CLAMP(S.ovAlign,0,2); S.ww = CLAMP(S.ww,400,8000); S.wh = CLAMP(S.wh,300,8000);
    for (int i = 0; i < 6; i++) S.eq[i] = CLAMP(S.eq[i],-120,120);
    path_data(p, L"offsets.txt"); t = file_read(p, 0);
    for (char *l = t; l && *l;) { u32 k; int ms; if (sscanf(l, "%x %d", &k, &ms) == 2) offset_set(k, ms); l = strchr(l, '\n'); if (l) l++; }
    free(t);
}
void settings_save(void) {
    Str s = {0};
    for (int i = 0; i < COUNT(K); i++) str_fmt(&s, "%s=%d\r\n", K[i].k, *K[i].v);
    str_fmt(&s, "lyrics_server=%s\r\n", g_server);
    WCHAR p[MAX_PATH]; path_data(p, L"settings.txt"); file_write(p, s.p, s.n);
    if (off) { s.n = 0; for (int i = 0; i < nOff; i++) if (off[i].ms) str_fmt(&s, "%08x %d\n", off[i].k, off[i].ms);
        path_data(p, L"offsets.txt"); file_write(p, s.p, s.n); }
    free(s.p);
}
int offset_get(u32 key) { for (int i = 0; i < nOff; i++) if (off[i].k == key) return off[i].ms; return 0; }
void offset_set(u32 key, int ms) {
    for (int i = 0; i < nOff; i++) if (off[i].k == key) { off[i].ms = ms; return; }
    if (!(nOff & 15)) off = realloc(off, (nOff+16)*sizeof *off);
    off[nOff].k = key; off[nOff++].ms = ms;
}
