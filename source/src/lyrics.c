#include "common.h"
#include <winhttp.h>
Lyrics L;
void lyr_clear(void) { free(L.line); free(L.word); free(L.txt); memset(&L, 0, sizeof L); }
u32 lyr_key(const char *artist, const char *title, u32 dur) { (void)dur; u32 h = 0; for (int k = 0; k < 2; k++) { const char *s = k ? title : artist; while (*s) { u32 c = fold_next(&s); if (c != ' ') h = fnv(&c, 4, h); } h = fnv("|", 1, h); } return h ? h : 1; }

// ---- parse
static BOOL stamp(const char **ps, char close, u32 *ms) { // after the opening bracket: 01:23.45> or 1:02:03.4]
    const char *s = *ps; u32 v = 0, n = 0, parts = 0, tot = 0; for (;; s++) { if (*s >= '0' && *s <= '9') { v = v*10+(*s-'0'); n++; } else if (*s == ':' && n && parts < 2) { tot = (tot+v)*60; v = 0; n = 0; parts++; } else break; }
    if (!parts || !n) return FALSE; tot = (tot+v)*1000; if (*s == '.' || *s == ':') { s++; u32 m = 100; while (*s >= '0' && *s <= '9') { tot += (*s-'0')*m; m /= 10; s++; } } if (*s != close) return FALSE; *ps = s+1; *ms = tot; return TRUE; }
static int txt_add(const WCHAR *w, int n) { L.txt = realloc(L.txt, (L.nTxt+n+1)*2); memcpy(L.txt+L.nTxt, w, n*2); int at = L.nTxt; L.nTxt += n; L.txt[L.nTxt] = 0; return at; }
static LWord *word_add(void) { if (!(L.nWord&127)) L.word = realloc(L.word, (L.nWord+128)*sizeof(LWord)); return memset(&L.word[L.nWord++], 0, sizeof(LWord)); }
static BOOL cjk(WCHAR c) { return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF); }
static int syl(const WCHAR *s, int n) { int v = 0, in = 0; for (int i = 0; i < n; i++) { WCHAR c = s[i]; if (cjk(c) || (c >= 0xAC00 && c <= 0xD7A3)) { v++; in = 0; continue; } if (c < 0x180) { char b[8]; int k = WideCharToMultiByte(CP_UTF8, 0, &c, 1, b, 7, 0, 0); b[k] = 0; const char *q = b; c = (WCHAR)fold_next(&q); }
        int vow = c && c < 128 && strchr("aeiouy", c) != 0; if (vow && !in) v++; in = vow; } if (n > 2 && s[n-1] == 'e' && v > 1) v--; return MAX2(v, 1); }
static int cmp_line(const void *a, const void *b) { const LLine *x = a, *y = b; return x->start != y->start ? (x->start < y->start ? -1 : 1) : x->text-y->text; }
static void guess(LLine *l) { // spread the words of a line over the time it takes to sing it, by syllables
    const WCHAR *s = L.txt+l->text; int i = 0, tot = 0; l->word = L.nWord; l->nWord = 0;
    while (i < l->len) { int a = i; if (cjk(s[i])) i++; else { while (i < l->len && s[i] != ' ' && !cjk(s[i])) i++; } while (i < l->len && s[i] == ' ') i++; LWord *w = word_add(); w->text = l->text+a; w->len = i-a; while (w->len && s[a+w->len-1] == ' ') w->len--; w->start = tot; tot += syl(s+a, w->len)*4+1; w->end = tot; l->nWord++; }
    u32 span = l->end-l->start, need = tot*78; if (need < span*3/5) need = span*3/5; if (need > span) need = span; if (need > 200) need -= need/20; if (!tot) return;
    for (int k = l->word; k < L.nWord; k++) { L.word[k].start = l->start+(u32)((u64)L.word[k].start*need/tot); L.word[k].end = l->start+(u32)((u64)L.word[k].end*need/tot); } }
BOOL lyr_parse(const char *t, u32 dur) {
    lyr_clear(); int off = 0, cap = 0, plain = 0; BOOL words = FALSE; if (!strncmp(t, "\xEF\xBB\xBF", 3)) t += 3;
    BOOL timed = FALSE; for (const char *q = t; (q = strchr(q, '[')); ) { u32 m; q++; if (stamp(&q, ']', &m)) { timed = TRUE; break; } }
    while (*t) { const char *e = t+strcspn(t, "\r\n"); u32 st[16]; int ns = 0; const char *s = t; while (*s == ' ') s++;
        while (*s == '[' && ns < 16) { const char *q = s+1; if (stamp(&q, ']', &st[ns])) { ns++; s = q; while (*s == ' ' && s[1] == '[') s++; } else { if (!strncmp(s, "[offset:", 8)) off = atoi(s+8); if (timed) { s = e; } break; } }
        if (timed ? ns > 0 : e > t || plain) {
            int text = L.nTxt, w0 = L.nWord; u32 endStamp = 0; if (!ns) st[ns++] = 0; else while (s < e && *s == ' ') s++;
            LWord *open = 0; WCHAR b[1024]; int stamps = 0;
            while (s < e) { const char *q = s+1; u32 m; if (*s == '<' && stamp(&q, '>', &m)) { stamps++; if (open) open->end = m; endStamp = m; s = q; open = word_add(); open->start = m; open->text = L.nTxt; continue; }
                const char *z = s+1; while (z < e && *z != '<') z++; int k = u8w(s, (int)(z-s), b, 1024); if (open && !open->len) { int lead = 0; while (lead < k && b[lead] == ' ') lead++; if (lead && L.nTxt == text) { memmove(b, b+lead, (k-lead)*2); k -= lead; } else if (lead) { txt_add(b, lead); memmove(b, b+lead, (k-lead)*2); k -= lead; open->text = L.nTxt; } }
                txt_add(b, k); if (open) { open->len += k; } s = z; }
            // drop stamps that carry no text; trim blanks at the ends
            int o = w0; for (int k = w0; k < L.nWord; k++) { LWord *w = L.word+k; while (w->len && L.txt[w->text+w->len-1] == ' ') w->len--; if (w->len) L.word[o++] = *w; } L.nWord = o;
            int len = L.nTxt-text; while (len && L.txt[text+len-1] <= ' ') len--; if (stamps && o > w0) words = TRUE;
            for (int k = 0; k < ns; k++) { if (L.nLine == cap) { cap = cap*2+64; L.line = realloc(L.line, cap*sizeof(LLine)); } L.line[L.nLine++] = (LLine){ st[k], endStamp, w0, k ? 0 : o-w0, text, len }; }
            if (!timed) plain++; }
        t = *e == '\r' && e[1] == '\n' ? e+2 : *e ? e+1 : e; }
    if (!L.nLine) { lyr_clear(); return FALSE; }
    if (!timed) { L.timing = LT_PLAIN; return TRUE; }
    qsort(L.line, L.nLine, sizeof(LLine), cmp_line);
    if (off) { for (int i = 0; i < L.nLine; i++) { LLine *l = L.line+i; l->start = (u32)MAX2(0,(int)l->start-off); if (l->end) l->end = (u32)MAX2(0,(int)l->end-off); } for (int i = 0; i < L.nWord; i++) { L.word[i].start = (u32)MAX2(0,(int)L.word[i].start-off); if (L.word[i].end) L.word[i].end = (u32)MAX2(0,(int)L.word[i].end-off); } }
    int o = 0; for (int i = 0; i < L.nLine; i++) { LLine *l = L.line+i; u32 nx = 0; for (int k = i+1; k < L.nLine; k++) if (L.line[k].start > l->start) { nx = L.line[k].start; break; } if (!nx) nx = dur > l->start ? dur : l->start+8000;
        if (!l->len || (o && L.line[o-1].start == l->start)) continue;  // empty line = a pause; a second line at the same time = a translation
        u32 est = syl(L.txt+l->text, l->len)*330+900; LWord *last = l->nWord ? L.word+l->word+l->nWord-1 : 0;
        if (last) { for (int k = 0; k < l->nWord; k++) { LWord *w = last-l->nWord+1+k; if (!w->end) w->end = k+1 < l->nWord ? w[1].start : MIN2(nx, w->start+syl(L.txt+w->text, w->len)*330+350); if (w->end < w->start) w->end = w->start; } l->end = MAX2(last->end, l->start+300); }
        else l->end = MIN2(nx, l->start+MAX2(est*2, 3500));
        L.line[o++] = *l; }
    L.nLine = o; for (int i = 0; i < o; i++) if (!L.line[i].nWord) guess(L.line+i);
    L.timing = words ? LT_WORD : LT_LINE; if (!o) { lyr_clear(); return FALSE; } return TRUE;
}
void lyr_split_plain(void) { int o = 0; for (int i = 0; i < L.nLine; i++) { LLine *l = L.line+i; if (!l->len || L.txt[l->text] == '[') continue; L.line[o++] = *l; } L.nLine = o; for (int i = 0; i < o; i++) if (!L.line[i].nWord) guess(L.line+i); }
int lyr_line_at(i64 ms) { int a = 0, b = L.nLine; if (L.timing < LT_LINE) return -1; while (a < b) { int m = (a+b)/2; if ((i64)L.line[m].start <= ms) a = m+1; else b = m; } return a-1; }

// ---- names as other apps and video sites write them -> names a lyrics database knows
static BOOL junk(const char *s, int n) { static const char *J[] = { "official", "lyric", "video", "audio", "visuali", "remaster", "explicit", "feat", "ft.", "ft ", "m/v", "(mv", "[mv", "hd)", "hq", "4k", "prod.", "prod ", "with ", "color coded", "from \"", "clean" }; char b[200]; n = MIN2(n, 199); memcpy(b, s, n); b[n] = 0; for (int i = 0; i < COUNT(J); i++) if (fold_has(b, J[i])) return TRUE; return FALSE; }
static void trim(char *s) { int n = (int)strlen(s), i = 0; while (n && (u8)s[n-1] <= ' ') s[--n] = 0; while (s[i] && (u8)s[i] <= ' ') i++; memmove(s, s+i, n-i+1); }
void clean_title(char *t, char *a, int cap) { (void)cap; char *p;
    if (a) { int n = (int)strlen(a); if (n > 8 && !strcmp(a+n-8, " - Topic")) a[n-8] = 0; else if (n > 4 && !_stricmp(a+n-4, "VEVO")) a[n-4] = 0; }
    for (int pass = 0; pass < 4; pass++) { for (p = t; *p; p++) if (*p == '(' || *p == '[') { char *e = strchr(p, *p == '(' ? ')' : ']'); if (e && junk(p, (int)(e-p+1))) { memmove(p, e+1, strlen(e+1)+1); break; } } }
    p = strstr(t, " | "); if (p && p > t+2) *p = 0;
    for (p = t; (p = strstr(p, " - ")); p += 3) if (fold_has(p, "remaster") || fold_has(p, " version") || fold_has(p, "radio edit") || fold_has(p, "- mono") || fold_has(p, "- stereo")) { *p = 0; break; }
    for (p = t; *p; p++) if ((*p == ' ') && (!_strnicmp(p, " feat. ", 7) || !_strnicmp(p, " ft. ", 5) || !_strnicmp(p, " feat ", 6))) { *p = 0; break; }
    trim(t); if (a) trim(a); }

// ================= helper process: look inside the file, then ask the lyrics database =================
static BOOL (WINAPI *hClose)(HINTERNET);
static char *http_get(const char *path, int *status) { // whole answer in memory, this process is about to exit anyway
    HMODULE m = LoadLibraryW(L"winhttp.dll"); if (!m) return 0;
    #define FN(r, n, a) r (WINAPI *n) a = (void*)GetProcAddress(m, #n)
    FN(HINTERNET, WinHttpOpen, (LPCWSTR,DWORD,LPCWSTR,LPCWSTR,DWORD)); FN(HINTERNET, WinHttpConnect, (HINTERNET,LPCWSTR,INTERNET_PORT,DWORD)); FN(HINTERNET, WinHttpOpenRequest, (HINTERNET,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR*,DWORD));
    FN(BOOL, WinHttpSendRequest, (HINTERNET,LPCWSTR,DWORD,LPVOID,DWORD,DWORD,DWORD_PTR)); FN(BOOL, WinHttpReceiveResponse, (HINTERNET,LPVOID)); FN(BOOL, WinHttpQueryHeaders, (HINTERNET,DWORD,LPCWSTR,LPVOID,LPDWORD,LPDWORD)); FN(BOOL, WinHttpReadData, (HINTERNET,LPVOID,DWORD,LPDWORD)); FN(BOOL, WinHttpSetTimeouts, (HINTERNET,int,int,int,int)); hClose = (void*)GetProcAddress(m, "WinHttpCloseHandle");
    BOOL tls = !strncmp(g_server, "https://", 8); char host[200]; strcpy(host, g_server+(tls ? 8 : 7)); char *sl = strchr(host, '/'); if (sl) *sl = 0; int port = tls ? 443 : 80; char *c = strchr(host, ':'); if (c) { *c = 0; port = atoi(c+1); }
    WCHAR wh[200], wp[2048]; u8w(host, -1, wh, 200); u8w(path, -1, wp, 2048); *status = 0; Str o = {0};
    HINTERNET s = WinHttpOpen(L"Wisp/1.0 (small desktop music player)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0); if (!s) s = WinHttpOpen(L"Wisp/1.0 (small desktop music player)", 0, 0, 0, 0); if (!s) return 0; WinHttpSetTimeouts(s, 8000, 8000, 8000, 15000);
    HINTERNET k = WinHttpConnect(s, wh, (INTERNET_PORT)port, 0), r = k ? WinHttpOpenRequest(k, L"GET", wp, 0, 0, 0, tls ? WINHTTP_FLAG_SECURE : 0) : 0;
    if (r && WinHttpSendRequest(r, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(r, 0)) { DWORD st = 0, z = 4; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &z, 0); *status = (int)st; static char b[16384]; DWORD g; while (WinHttpReadData(r, b, sizeof b, &g) && g && o.n < 8<<20) str_add(&o, b, g); }
    if (r) hClose(r); if (k) hClose(k); hClose(s); return o.p; }
static void url_enc(Str *o, const char *s) { for (; *s; s++) { u8 c = *s; if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || strchr("-_.~", c)) str_add(o, s, 1); else str_fmt(o, "%%%02X", c); } }
static const char *js_ws(const char *s) { while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++; return s; }
static const char *js_skip(const char *s) { s = js_ws(s); if (*s == '"') { for (s++; *s && *s != '"'; s++) if (*s == '\\' && s[1]) s++; return *s ? s+1 : s; } if (*s == '{' || *s == '[') { int d = 0; do { if (*s == '"') { s = js_skip(s); continue; } if (*s == '{' || *s == '[') d++; if (*s == '}' || *s == ']') d--; if (!*s) return s; s++; } while (d); return s; } while (*s && !strchr(",}] \n\r\t", *s)) s++; return s; }
static const char *js_get(const char *o, const char *key) { o = js_ws(o); if (*o != '{') return 0; o++; for (;;) { o = js_ws(o); if (*o != '"') return 0; const char *k = o+1; o = js_skip(o); int n = (int)(o-k-1); o = js_ws(o); if (*o++ != ':') return 0; o = js_ws(o); if (n == (int)strlen(key) && !memcmp(k, key, n)) return o; o = js_ws(js_skip(o)); if (*o++ != ',') return 0; } }
static char *js_str(const char *v) { if (!v || *v != '"') return 0; const char *e = js_skip(v); char *o = malloc(e-v+4), *d = o; for (const char *s = v+1; s < e-1; s++) { if (*s != '\\') { *d++ = *s; continue; } s++; if (*s == 'n') *d++ = '\n'; else if (*s == 't') *d++ = '\t'; else if (*s == 'r') *d++ = '\r'; else if (*s == 'b' || *s == 'f') {} else if (*s == 'u') { u32 c = 0; sscanf(s+1, "%4x", &c); s += 4; if (c >= 0xD800 && c < 0xDC00 && s[1] == '\\' && s[2] == 'u') { u32 l = 0; sscanf(s+3, "%4x", &l); c = 0x10000+((c-0xD800)<<10)+(l-0xDC00); s += 6; } if (c < 0x80) *d++ = c; else if (c < 0x800) { *d++ = 0xC0|c>>6; *d++ = 0x80|(c&63); } else if (c < 0x10000) { *d++ = 0xE0|c>>12; *d++ = 0x80|(c>>6&63); *d++ = 0x80|(c&63); } else { *d++ = 0xF0|c>>18; *d++ = 0x80|(c>>12&63); *d++ = 0x80|(c>>6&63); *d++ = 0x80|(c&63); } } else *d++ = *s; } *d = 0; return o; }
static BOOL js_true(const char *v) { return v && *v == 't'; }
// the database keeps word timing in a small YAML file
static char *yaml_str(char *v) { while (*v == ' ') v++; char *o = v, *d = v; if (*v == '\'') { for (v++; *v; v++) { if (*v == '\'') { if (v[1] == '\'') v++; else break; } *d++ = *v; } *d = 0; } else if (*v == '"') { char *e = v+1; while (*e && *e != '"') e += *e == '\\' && e[1] ? 2 : 1; if (*e) e[1] = 0; char *s = js_str(v); if (s) { strcpy(o, s); free(s); } } else { int n = (int)strlen(v); while (n && v[n-1] == ' ') v[--n] = 0; } return o; }
static char *yaml_lrc(char *y) { Str o = {0}; BOOL in = FALSE, haveWords = FALSE; int li = -1; char *ltxt = 0, *wtxt = 0; u32 lst = 0; BOOL lOpen = FALSE, inWord = FALSE; u32 wend = 0; Str ws = {0};
    #define ENDW() if (wtxt) { wtxt = 0; }
    #define ENDL() if (lOpen) { str_fmt(&o, "[%02u:%02u.%03u]", lst/60000, lst/1000%60, lst%1000); if (ws.n) { str_add(&o, ws.p, ws.n); if (wend) str_fmt(&o, "<%02u:%02u.%03u>", wend/60000, wend/1000%60, wend%1000); } else if (ltxt) str_add(&o, ltxt, -1); str_add(&o, "\n", 1); ws.n = 0; wend = 0; lOpen = FALSE; }
    for (char *l = y; l && *l;) { char *e = strchr(l, '\n'); if (e) { *e = 0; if (e > l && e[-1] == '\r') e[-1] = 0; } int ind = 0; while (l[ind] == ' ') ind++; char *s = l+ind;
        if (!in) { if (!strncmp(l, "lines:", 6)) in = TRUE; } else if (*s) { if (!ind && *s != '-') break; BOOL item = *s == '-' && s[1] == ' '; if (item) { if (li < 0) li = ind; if (ind <= li) { ENDL(); lOpen = TRUE; inWord = FALSE; ltxt = 0; lst = 0; } else inWord = TRUE; s += 2; while (*s == ' ') s++; if (inWord) wtxt = 0; }
            if (!strncmp(s, "text:", 5)) { char *v = yaml_str(s+5); if (inWord) wtxt = v; else ltxt = v; } else if (!strncmp(s, "start_ms:", 9)) { u32 v = atoi(s+9); if (inWord) { haveWords = TRUE; str_fmt(&ws, "<%02u:%02u.%03u>%s", v/60000, v/1000%60, v%1000, wtxt ? wtxt : ""); } else lst = v; } else if (!strncmp(s, "end_ms:", 7) && inWord) wend = atoi(s+7); }
        l = e ? e+1 : 0; }
    ENDL(); free(ws.p); if (!haveWords) { free(o.p); return 0; } return o.p; }
static double score(const char *o, const char *title, const char *artist, u32 dur) { char *t = js_str(js_get(o, "trackName")), *a = js_str(js_get(o, "artistName")); double r = -1; const char *dv = js_get(o, "duration"); double d = dv ? atof(dv) : 0, df = dur && d ? fabs(d-dur/1000.0) : 2; char ct[512], ca[512];
    if (t && a) { strncpy(ct, t, 511); ct[511] = 0; strncpy(ca, a, 511); ca[511] = 0; clean_title(ct, ca, 512); BOOL eq = !fold_cmp(ct, title); if ((eq || fold_has(ct, title) || fold_has(title, ct)) && (!*artist || fold_has(ca, artist) || fold_has(artist, ca)) && df <= 5) { r = 10-df+(eq ? 6 : 0); if (js_true(js_get(o, "hasWordSync"))) r += df <= 3 ? 40 : 5; const char *s = js_get(o, "syncedLyrics"); if (s && *s == '"' && s[1] != '"') r += 20; else if (js_true(js_get(o, "instrumental"))) r += 2; else r -= 5; } } free(t); free(a); return r; }
static BOOL has_words(const char *o) { return o && js_true(js_get(o, "hasWordSync")); }
static char *to_lrc(const char *o) { char *y = js_str(js_get(o, "lyricsfile")), *r = 0; if (y) { r = yaml_lrc(y); free(y); } if (!r) { r = js_str(js_get(o, "syncedLyrics")); if (r && !*r) { free(r); r = 0; } } if (!r) { r = js_str(js_get(o, "plainLyrics")); if (r && !*r) { free(r); r = 0; } } if (!r && js_true(js_get(o, "instrumental"))) r = _strdup("[instrumental]\n"); return r; }
int lyrics_main(int argc, WCHAR **argv) { // argv: request file. Its lines: title, artist, album, ms, song path, "online"
    if (argc < 1) return 1; char *q = file_read(argv[0], 0); if (!q) return 1; DeleteFileW(argv[0]); char *f[6] = {"","","","","",""}; int n = 0; for (char *l = q; l && n < 6;) { f[n++] = l; l = strchr(l, '\n'); if (l) *l++ = 0; }
    static char title[512], artist[512]; strncpy(title, f[0], 511); strncpy(artist, f[1], 511); u32 dur = atoi(f[3]); WCHAR out[MAX_PATH]; wcsncpy(out, argv[0], MAX_PATH-1); WCHAR *x = wcsrchr(out, '.'); if (x) wcscpy(x, L".lrc"); char *best = 0; BOOL failed = FALSE;
    if (*f[4]) { static Tags t; t.wantLyr = TRUE; WCHAR p[1024]; u8w(f[4], -1, p, 1024); if (tags_read(p, &t) && t.lyr && strlen(t.lyr) > 10) best = _strdup(t.lyr); if (best && t.lyrSynced) { file_write(out, best, (u32)strlen(best)); return 0; } }
    if (f[5][0] == '1' && *title) { Str u = {0}; int st; str_add(&u, "/api/get?track_name=", -1); url_enc(&u, title); str_add(&u, "&artist_name=", -1); url_enc(&u, artist); if (*f[2]) { str_add(&u, "&album_name=", -1); url_enc(&u, f[2]); } if (dur) str_fmt(&u, "&duration=%u", (dur+500)/1000);
        char *a = *artist ? http_get(u.p, &st) : (st = 404, (char*)0); if (st == 0) failed = TRUE; char *one = a && st == 200 ? a : 0;
        if (!failed && !has_words(one)) { u.n = 0; if (*artist) { str_add(&u, "/api/search?track_name=", -1); url_enc(&u, title); str_add(&u, "&artist_name=", -1); url_enc(&u, artist); } else { str_add(&u, "/api/search?q=", -1); url_enc(&u, title); }
            char *b = http_get(u.p, &st); if (st == 200 && b) { const char *s = js_ws(b); double top = one ? 34 : 0; const char *bo = 0; if (*s == '[') for (s = js_ws(s+1); *s == '{';) { double r = score(s, title, artist, dur); if (r > top) { top = r; bo = s; } s = js_ws(js_skip(s)); if (*s != ',') break; s = js_ws(s+1); } if (bo) one = (char*)bo; } else if (!st && !one) failed = TRUE; }
        if (one) { char *l = to_lrc(one); if (l) best = l; } }
    if (best) { file_write(out, best, (u32)strlen(best)); return 0; }
    if (failed) return 2; if (f[5][0] == '1') file_write(out, "[none]\n", 7); return 3; }
