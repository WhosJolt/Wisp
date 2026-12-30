#include "common.h"
#include <dwmapi.h>
#include <shlobj.h>
#include <psapi.h>
#include "ui.h"
HWND g_wnd; Now N; u32 g_accent = ACCENT0; static HANDLE mtx;
// ------------------------------------------------------------------ state
int view = V_SONGS, viewArg; int *rows, nRows; char hTitle[400], hSub[200]; int hArt = -1; u32 *hArtPx; int hArtSz;
float scrollY, scrollT; int contentH; char search[200]; int editing; char renameBuf[96]; int renameIdx = -1; BOOL selAll;
int *queue, nQueue, qPos = -1; static u32 serial = 1;
u32 *npPx; int npSz, npArt = -2; int scanning, scanDone, scanTotal; char toastS[200]; i64 toastT; int eqOpen; float lyrScroll, lyrTarget; i64 lyrHold; int lyrBusy; u32 lyrNet;
Menu menu; Hot hot, press; int dragging; float dragVal; int mx = -1, my = -1; i64 hoverT; int maxed; int selRow = -1; int follCount;
static char curPath[2048]; static u32 songSig; static int lastSrc; static int shownLine = -9; static BOOL hidden;
typedef struct { HANDLE h, rd; int kind; u32 key; } Child; static Child ch[8]; static int nCh; enum { K_SCAN, K_LYR, K_PICK };
static i64 ovDue, uiDue, lastSave; static int memTick;

void need_paint(void) { InvalidateRect(g_wnd, 0, FALSE); }
void toast(const char *s) { strncpy(toastS, s, 199); toastT = now_ms(); need_paint(); }
static void child(HANDLE h, int kind, HANDLE rd, u32 key) { if (h && nCh < 8) ch[nCh++] = (Child){ h, rd, kind, key }; }
static BOOL has_child(int k) { for (int i = 0; i < nCh; i++) if (ch[i].kind == k) return TRUE; return FALSE; }

// ------------------------------------------------------------------ what the page shows
static int sortKey; static int cmp_row(const void *a, const void *b) { const Track *x = T+*(int*)a, *y = T+*(int*)b; int c = 0;
    switch (sortKey) { case 1: c = x->artist == y->artist ? 0 : fold_cmp(P+x->artist, P+y->artist); break; case 2: c = x->album == y->album ? (int)x->track-y->track : fold_cmp(P+x->album, P+y->album); break; case 3: c = x->mtime == y->mtime ? 0 : x->mtime > y->mtime ? -1 : 1; break; case 4: c = x->dur == y->dur ? 0 : x->dur < y->dur ? -1 : 1; break; }
    if (!c) c = fold_cmp(P+x->title, P+y->title); return S.sortDesc ? -c : c; }
static u64 key_row(int i) { const Track *t = T+i; u64 k = sortKey == 1 ? fold_key(P+t->artist) : sortKey == 2 ? fold_key(P+t->album) : sortKey == 3 ? ~t->mtime : sortKey == 4 ? t->dur : fold_key(P+t->title); return S.sortDesc ? ~k : k; }
static void dur_text(char *o, u64 ms, int n) { u32 m = (u32)(ms/60000); if (m >= 60) sprintf(o, "%d song%s, %u hr %u min", n, n == 1 ? "" : "s", m/60, m%60); else sprintf(o, "%d song%s, %u min", n, n == 1 ? "" : "s", m); }
static BOOL has_once(u32 s, const char *w, u32 *seen) { u32 *e = seen+(s*2654435761u>>22); if (*e>>1 != s+1) *e = (s+1)<<1|(fold_has(P+s, w) ? 1 : 0); return *e&1; } // artists and albums repeat, so remember the answers
void view_load(void) {
    free(rows); rows = 0; nRows = 0; hArt = -1; *hTitle = *hSub = 0; free(hArtPx); hArtPx = 0; selRow = -1; BOOL sorted = FALSE;
    if (*search && view != V_SETTINGS) { rows = malloc((nT+1)*sizeof(int)); char q[200], *w[100]; int nw = 0; strcpy(q, search); for (char *t = strtok(q, " "); t; t = strtok(0, " ")) w[nw++] = t;
        for (int i = 0; i < nT; i++) rows[nRows++] = i;
        for (int k = 0; k < nw; k++) { int n = 0; u32 seen[1024] = {0}; for (int i = 0; i < nRows; i++) { Track *t = T+rows[i]; if (fold_has(P+t->title, w[k]) || has_once(t->artist, w[k], seen) || has_once(t->album, w[k], seen)) rows[n++] = rows[i]; } nRows = n; } // every word must be somewhere in title, artist or album
        snprintf(hTitle, 400, "\xE2\x80\x9C%s\xE2\x80\x9D", search); sorted = TRUE; }
    else if (view == V_SONGS) { rows = malloc((nT+1)*sizeof(int)); for (int i = 0; i < nT; i++) rows[i] = i; nRows = nT; strcpy(hTitle, "Songs"); sorted = TRUE; }
    else if (view == V_ALBUM && viewArg < nAlbums) { Group g = albums[viewArg]; rows = malloc(g.count*sizeof(int)); memcpy(rows, albumOrder+g.first, g.count*sizeof(int)); nRows = g.count; strncpy(hTitle, P+T[rows[0]].album, 399); hArt = T[rows[0]].art; }
    else if (view == V_ARTIST && viewArg < nArtists) { Group g = artists[viewArg]; rows = malloc(g.count*sizeof(int)); memcpy(rows, artistOrder+g.first, g.count*sizeof(int)); nRows = g.count; strncpy(hTitle, P+T[rows[0]].artist, 399); for (int i = 0; i < nRows && hArt < 0; i++) hArt = T[rows[i]].art; }
    else if (view == V_PLAYLIST && viewArg < nPL) { rows = pl_load(viewArg, &nRows); strcpy(hTitle, PL[viewArg].name); for (int i = 0; i < nRows && hArt < 0; i++) hArt = T[rows[i]].art; }
    else if (view == V_ALBUMS) { strcpy(hTitle, "Albums"); sprintf(hSub, "%d album%s", nAlbums, nAlbums == 1 ? "" : "s"); }
    else if (view == V_ARTISTS) { strcpy(hTitle, "Artists"); sprintf(hSub, "%d artist%s", nArtists, nArtists == 1 ? "" : "s"); }
    else if (view == V_SETTINGS) strcpy(hTitle, "Settings"); else { view = V_SONGS; view_load(); return; }
    if (rows) { u64 d = 0; for (int i = 0; i < nRows; i++) d += T[rows[i]].dur; char b[100]; dur_text(b, d, nRows); if (view == V_ALBUM && nRows && !*search) snprintf(hSub, 200, "%.110s%s%s, %s", P+T[rows[0]].albumArtist, T[rows[0]].year ? ", " : "", T[rows[0]].year ? (char[8]){0} : "", b); else strcpy(hSub, b);
        if (view == V_ALBUM && nRows && !*search) { if (T[rows[0]].year) snprintf(hSub, 200, "%.110s, %d, %s", P+T[rows[0]].albumArtist, T[rows[0]].year, b); else snprintf(hSub, 200, "%.110s, %s", P+T[rows[0]].albumArtist, b); }
        if (sorted && nRows) { sortKey = S.sort; sort_idx(rows, nRows, key_row, cmp_row); } }
    need_paint();
}
void go(int v, int arg) { if (view != v || viewArg != arg || *search) { view = v; viewArg = arg; *search = 0; editing = 0; scrollY = scrollT = 0; if (v != V_ALBUMS) thumbs_free(); view_load(); } }

// ------------------------------------------------------------------ queue
static void set_next(void) { int n = S.repeat == 2 ? qPos : qPos+1 < nQueue ? qPos+1 : S.repeat == 1 && nQueue ? 0 : -1; if (n < 0 || qPos < 0) { audio_next(0, 0); return; } WCHAR p[1024]; u8w(P+T[queue[n]].path, -1, p, 1024); audio_next(p, serial+1); }
static void start_at(int pos, i64 ms, BOOL paused) { if (pos < 0 || pos >= nQueue) return; qPos = pos; WCHAR p[1024]; u8w(P+T[queue[pos]].path, -1, p, 1024); strncpy(curPath, P+T[queue[pos]].path, 2047); audio_play(p, ms, ++serial, paused); set_next(); lastSrc = 1; refresh_now(); }
static void shuffle_rest(void) { for (int i = nQueue-1; i > qPos+1; i--) { int k = qPos+1+(int)(((u32)rand()<<15|rand())%(u32)(i-qPos)); int t = queue[i]; queue[i] = queue[k]; queue[k] = t; } }
void play_rows(int start, BOOL shuffled) { if (!nRows) return; free(queue); queue = malloc(nRows*sizeof(int)); memcpy(queue, rows, nRows*sizeof(int)); nQueue = nRows; if (shuffled) start = (int)(((u32)rand()<<15|rand())%(u32)nRows); if (shuffled) S.shuffle = 1;
    if (S.shuffle) { int t = queue[0]; queue[0] = queue[start]; queue[start] = t; qPos = 0; shuffle_rest(); start = 0; } start_at(start, 0, FALSE); }
static void step(int d) { if (!nQueue) return; int n = qPos+d; if (d < 0) { AudioState a; audio_state(&a); if (a.pos > 3500 || (n < 0 && !S.repeat)) { audio_seek(0); return; } } if (n >= nQueue) n = S.repeat ? 0 : -1; else if (n < 0) n = nQueue-1; if (n < 0) { audio_stop(); refresh_now(); return; } start_at(n, 0, FALSE); }
void queue_changed(void) { set_next(); }
void toggle_play(void) { if (N.src == 2) { follow_cmd(0); return; } AudioState a; audio_state(&a); if (!a.active) { if (qPos >= 0 && nQueue) start_at(qPos, 0, FALSE); else if (nRows) play_rows(0, S.shuffle); return; } audio_pause(a.playing); refresh_now(); }
void toggle_shuffle(void) { S.shuffle = !S.shuffle; if (nQueue && qPos >= 0) { if (S.shuffle) shuffle_rest(); else { sortKey = S.sort; int cur = queue[qPos]; // back to the order of the page it came from
                if (nRows == nQueue && rows) { memcpy(queue, rows, nQueue*sizeof(int)); } else sort_idx(queue, nQueue, key_row, cmp_row); for (int i = 0; i < nQueue; i++) if (queue[i] == cur) { qPos = i; break; } } set_next(); } need_paint(); }
void queue_insert(int track, BOOL next) { queue = realloc(queue, (nQueue+1)*sizeof(int)); int at = next && qPos >= 0 ? qPos+1 : nQueue; memmove(queue+at+1, queue+at, (nQueue-at)*sizeof(int)); queue[at] = track; nQueue++; if (qPos < 0) qPos = 0; set_next(); toast(next ? "Plays next" : "Added to the queue"); }
static void queue_save(void) { Str s = {0}; AudioState a; audio_state(&a); str_fmt(&s, "%d %lld\n", qPos, a.active ? a.pos : 0); for (int i = 0; i < nQueue; i++) { str_add(&s, P+T[queue[i]].path, -1); str_add(&s, "\n", 1); } WCHAR p[MAX_PATH]; path_data(p, L"queue.txt"); file_write(p, s.p, s.n); free(s.p); }
static void queue_restore(void) { WCHAR p[MAX_PATH]; path_data(p, L"queue.txt"); char *t = file_read(p, 0); if (!t) return; int pos = 0; long long ms = 0; sscanf(t, "%d %lld", &pos, &ms); char *l = strchr(t, '\n'); int n = 0, want = -1, k = 0; free(queue); queue = malloc((nT*2+64)*sizeof(int)); if (l) for (l = strtok(l+1, "\r\n"); l && n < nT*2+60; l = strtok(0, "\r\n"), k++) { int i = lib_find(l); if (i >= 0) { if (k == pos) want = n; queue[n++] = i; } } nQueue = n; free(t); if (want >= 0) start_at(want, ms, TRUE); }

// ------------------------------------------------------------------ what is playing, and its words
static void lyr_status(int busy) { lyrBusy = busy; need_paint(); }
static void lyr_paths(u32 key, WCHAR *lrc, WCHAR *req) { WCHAR n[40]; _snwprintf(n, 40, L"lyrics\\%08x.lrc", key); path_data(lrc, n); _snwprintf(n, 40, L"lyrics\\%08x.req", key); path_data(req, n); }
static BOOL lyr_open(const WCHAR *p, int *none) { char *t = file_read(p, 0); if (!t) return FALSE; if (none) *none = !strncmp(t, "[none]", 6) ? 1 : !strncmp(t, "[instrumental]", 14) ? 2 : 0; BOOL ok = FALSE; if (!none || !*none) ok = lyr_parse(t, (u32)N.dur); free(t); return ok; }
static void tap_path(WCHAR *p) { WCHAR n[40]; _snwprintf(n, 40, L"lyrics\\%08x.tap.lrc", N.lyrKey); path_data(p, n); }
void lyr_load(BOOL force) {
    lyr_clear(); shownLine = -9; lyrScroll = lyrTarget = 0; lyrHold = 0; lyr_heights_reset(); ov_invalidate(); ovDue = 0; if (!N.src || !*N.title) { lyr_status(0); return; }
    char t[400], a[400]; strcpy(t, N.title); strcpy(a, N.artist); if (!strcmp(a, "Unknown artist")) *a = 0;
    if (N.src == 2) { char *d = strstr(t, " - "); char l[400]; if (d && (!*a || !fold_has(a, "spotify"))) { memcpy(l, t, d-t); l[d-t] = 0; Follow f; follow_get(&f); if (strcmp(f.app, "Spotify")) { strcpy(a, l); memmove(t, d+3, strlen(d+3)+1); } } }
    clean_title(t, a, 400); N.lyrKey = lyr_key(a, t, 0); { WCHAR tp[MAX_PATH]; tap_path(tp); if (!force && lyr_open(tp, 0)) { lyr_status(0); return; } } WCHAR lrc[MAX_PATH], req[MAX_PATH]; lyr_paths(N.lyrKey, lrc, req);
    if (N.src == 1) { WCHAR s[1024]; u8w(curPath, -1, s, 1016); WCHAR *e = wcsrchr(s, '.'); if (e) { wcscpy(e, L".lrc"); if (lyr_open(s, 0)) { lyr_status(0); return; } } } // your own .lrc next to the song always wins
    int none = 0; WIN32_FILE_ATTRIBUTE_DATA fa; BOOL old = FALSE; if (GetFileAttributesExW(lrc, GetFileExInfoStandard, &fa)) { FILETIME n; GetSystemTimeAsFileTime(&n); u64 d = ((u64)n.dwHighDateTime<<32|n.dwLowDateTime)-((u64)fa.ftLastWriteTime.dwHighDateTime<<32|fa.ftLastWriteTime.dwLowDateTime); old = d > 14ull*864000000000ull; }
    if (!force && lyr_open(lrc, &none)) { lyr_status(0); return; } if (!force && none == 2) { lyr_status(4); return; } if (!force && none == 1 && !old) { lyr_status(2); return; }
    if (!S.online && N.src != 1) { lyr_status(3); return; } if (nCh > 5) return;
    Str q = {0}; str_fmt(&q, "%s\n%s\n%s\n%u\n", t, a, strcmp(N.album, "") ? N.album : "", (u32)N.dur); str_add(&q, N.src == 1 ? curPath : "", -1); str_fmt(&q, "\n%d\n", S.online); file_write(req, q.p, q.n); free(q.p); if (force) DeleteFileW(lrc);
    WCHAR args[MAX_PATH+20]; _snwprintf(args, MAX_PATH+20, L"--lyrics \"%ls\"", req); child(spawn_self(args), K_LYR, 0, N.lyrKey); lyr_status(1); }
static void song_changed(void) { if (tap.on) { tap.on = FALSE; free(tap.t); tap.t = 0; } int art = -1; if (N.src == 1 && qPos >= 0 && qPos < nQueue) art = T[queue[qPos]].art; g_accent = art >= 0 && A[art].accent ? A[art].accent : ACCENT0; if (art != npArt) { free(npPx); npPx = 0; npArt = art; } ov_song(N.title, N.artist); lyr_load(FALSE);
    char t[900]; WCHAR w[460]; if (N.src) { snprintf(t, 900, "%s, %s", N.title, N.artist); u8w(t, -1, w, 460); SetWindowTextW(g_wnd, w); } else SetWindowTextW(g_wnd, APP_NAME); tray_update(); need_paint(); }
void refresh_now(void) {
    static AudioState a; static Follow f; audio_state(&a); follow_get(&f); BOOL ad = f.ok && ((!*f.artist && !strcmp(f.app, "Spotify")) || !strcmp(f.title, "Advertisement")); BOOL fo = S.follow && f.ok && *f.title && !ad;
    int src = a.active && a.playing ? 1 : fo && f.playing ? 2 : lastSrc == 1 && a.active ? 1 : lastSrc == 2 && fo ? 2 : a.active ? 1 : fo ? 2 : 0; BOOL was = N.playing; int ws = N.src;
    N.src = src; if (src) lastSrc = src;
    if (src == 1 && qPos >= 0 && qPos < nQueue) { Track *t = T+queue[qPos]; strncpy(N.title, P+t->title, 399); strncpy(N.artist, P+t->artist, 399); strncpy(N.album, P+t->album, 399); N.dur = a.dur ? a.dur : t->dur; N.pos = a.pos; N.playing = a.playing; }
    else if (src == 2) { strcpy(N.title, f.title); strcpy(N.artist, f.artist); strcpy(N.album, f.album); N.dur = f.dur; N.pos = f.pos; N.playing = f.playing; }
    else { *N.title = *N.artist = *N.album = 0; N.dur = N.pos = 0; N.playing = FALSE; }
    u32 sig = src ? fnv_str(N.title, fnv_str(N.artist, src*77+(src == 1 ? a.serial : 0))) : 0; if (sig != songSig) { songSig = sig; song_changed(); } else if (was != N.playing || ws != src) { need_paint(); }
    if (ws != src || was != N.playing) keys_update();
}
// ---- tap along: the song plays, every press of Space marks the start of the next word
struct Tap tap;
void tap_start(void) { if (N.src != 1 || !L.nLine || tap.on) return; if (L.timing == LT_PLAIN) { lyr_split_plain(); lyr_heights_reset(); } if (!L.nLine) return; free(tap.t); tap.t = calloc(L.nWord+1, 4); tap.on = TRUE; tap.line = tap.word = 0; audio_seek(L.timing >= LT_LINE ? MAX2(0, (i64)L.line[0].start-3000) : 0); audio_pause(FALSE); refresh_now(); need_paint(); }
static void stamp_add(Str *s, char a, u32 ms, char b) { str_fmt(s, "%c%02u:%02u.%03u%c", a, ms/60000, ms/1000%60, ms%1000, b); }
void tap_stop(BOOL save) { if (!tap.on) return; tap.on = FALSE; int done = tap.line; if (save && done) { Str s = {0}; for (int i = 0; i < L.nLine; i++) { LLine *l = L.line+i; if (i >= done && L.timing < LT_LINE) break; char b[2100]; stamp_add(&s, '[', i < done ? tap.t[l->word] : l->start, ']'); if (i >= done) { WideCharToMultiByte(CP_UTF8, 0, L.txt+l->text, l->len, b, 2000, 0, 0); int n = WideCharToMultiByte(CP_UTF8, 0, L.txt+l->text, l->len, b, 2000, 0, 0); str_add(&s, b, n); } else for (int k = 0; k < l->nWord; k++) { LWord *w = L.word+l->word+k; int end = k+1 < l->nWord ? w[1].text : w->text+w->len; int n = WideCharToMultiByte(CP_UTF8, 0, L.txt+w->text, end-w->text, b, 2000, 0, 0); stamp_add(&s, '<', tap.t[l->word+k], '>'); str_add(&s, b, n); } str_add(&s, "\n", 1); }
        WCHAR p[MAX_PATH]; tap_path(p); file_write(p, s.p, s.n); free(s.p); toast(done < L.nLine && L.timing < LT_LINE ? "Saved the lines you tapped" : "Saved. This song now has your word timing"); }
    free(tap.t); tap.t = 0; lyr_load(FALSE); need_paint(); }
void tap_key(int k) { if (!tap.on) return; LLine *l = L.line+tap.line; if (k > 0) { tap.t[l->word+tap.word] = (u32)MAX2(0, N.pos-40); if (++tap.word >= l->nWord) { tap.word = 0; if (++tap.line >= L.nLine) { tap_stop(TRUE); return; } } }
    else { if (!tap.word && tap.line) tap.line--; tap.word = 0; l = L.line+tap.line; i64 to = tap.line ? tap.t[l[-1].word+l[-1].nWord-1]-1500 : L.timing >= LT_LINE ? (i64)l->start-3000 : 0; audio_seek(MAX2(0, to)); refresh_now(); } need_paint(); }
i64 lyr_pos(void) { return N.pos+offset_get(N.lyrKey)+S.shift; }
void lyr_nudge(int d) { if (!N.src) return; int v = d ? offset_get(N.lyrKey)+d : 0; offset_set(N.lyrKey, CLAMP(v, -30000, 30000)); shownLine = -9; ov_invalidate(); ovDue = 0; char b[80]; snprintf(b, 80, v ? "Words %+.1f s for this song" : "Words back to normal timing", v/1000.0); toast(b); }

// ------------------------------------------------------------------ keys, tray, helpers
void keys_update(void) { static BOOL on; BOOL want = S.mediaKeys && N.src == 1; if (want == on) return; on = want; static const UINT vk[] = { VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK, VK_MEDIA_PREV_TRACK, VK_MEDIA_STOP }; for (int i = 0; i < 4; i++) if (want) RegisterHotKey(g_wnd, 1+i, MOD_NOREPEAT, vk[i]); else UnregisterHotKey(g_wnd, 1+i); }
static NOTIFYICONDATAW nid; void tray_update(void) { if (!nid.cbSize) return; char t[300]; snprintf(t, 120, "%s", N.src ? N.title : "Wisp"); u8w(t, -1, nid.szTip, 100); nid.uFlags = NIF_TIP|NIF_ICON|NIF_MESSAGE; Shell_NotifyIconW(NIM_MODIFY, &nid); }
static void tray_add(void) { nid.cbSize = sizeof nid; nid.hWnd = g_wnd; nid.uID = 1; nid.uFlags = NIF_TIP|NIF_ICON|NIF_MESSAGE; nid.uCallbackMessage = WM_TRAY; nid.hIcon = LoadImageW(GetModuleHandleW(0), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED); wcscpy(nid.szTip, APP_NAME); Shell_NotifyIconW(NIM_ADD, &nid); }
static void hide_window(void) { hidden = TRUE; ShowWindow(g_wnd, SW_HIDE); g_strip_free(); g_display_free(); thumbs_free(); free(npPx); npPx = 0; npArt = -2; free(hArtPx); hArtPx = 0; }
static void show_window(void) { hidden = FALSE; ShowWindow(g_wnd, IsIconic(g_wnd) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(g_wnd); npArt = -1; if (N.src == 1 && qPos >= 0 && qPos < nQueue) npArt = T[queue[qPos]].art; need_paint(); }
void rescan(void) { if (has_child(K_SCAN)) { scanning = 2; return; } WCHAR a[40]; _snwprintf(a, 40, L"--scan %llu", (u64)(ULONG_PTR)g_wnd); child(spawn_self(a), K_SCAN, 0, 0); scanning = 1; scanDone = scanTotal = 0; need_paint(); }
void pick_folder(void) { if (has_child(K_PICK)) return; HANDLE r = 0; AllowSetForegroundWindow(ASFW_ANY); HANDLE h = spawn_self_pipe(L"--pick", &r); child(h, K_PICK, r, 0); }
void add_folder(const char *p) { Str s = {0}; folders_get(&s); Str cmp = {0}; str_add(&cmp, "\n", 1); str_add(&cmp, s.p, -1); char q[2100]; snprintf(q, 2100, "\n%s\n", p); if (!strstr(cmp.p, q)) { str_add(&s, p, -1); str_add(&s, "\n", 1); folders_set(s.p); } free(cmp.p); free(s.p); rescan(); }
void remove_folder(int i) { Str s = {0}, o = {0}; folders_get(&s); int k = 0; str_add(&o, "", 0); for (char *l = strtok(s.p, "\n"); l; l = strtok(0, "\n")) if (k++ != i) { str_add(&o, l, -1); str_add(&o, "\n", 1); } folders_set(o.p); free(s.p); free(o.p); rescan(); }
static void reload_library(void) { // same songs, new numbers: carry the queue and page over by path
    Str q = {0}; int keep = qPos; for (int i = 0; i < nQueue; i++) { str_add(&q, P+T[queue[i]].path, -1); str_add(&q, "\n", 1); } char al[400] = "", ar[400] = ""; if (view == V_ALBUM && viewArg < nAlbums) strncpy(al, P+T[albumOrder[albums[viewArg].first]].album, 399); if (view == V_ARTIST && viewArg < nArtists) strncpy(ar, P+T[artistOrder[artists[viewArg].first]].artist, 399);
    thumbs_free(); free(rows); rows = 0; nRows = 0; lib_load(); int n = 0, k = 0; qPos = -1; if (q.p) for (char *l = strtok(q.p, "\n"); l; l = strtok(0, "\n"), k++) { int i = lib_find(l); if (i >= 0) { if (k == keep) qPos = n; queue[n++] = i; } } nQueue = n; free(q.p);
    if (*al) { viewArg = 0; view = V_ALBUMS; for (int i = 0; i < nAlbums; i++) if (!strcmp(al, P+T[albumOrder[albums[i].first]].album)) { viewArg = i; view = V_ALBUM; break; } } if (*ar) { view = V_ARTISTS; viewArg = 0; for (int i = 0; i < nArtists; i++) if (!strcmp(ar, P+T[artistOrder[artists[i].first]].artist)) { viewArg = i; view = V_ARTIST; break; } }
    if (qPos >= 0) set_next(); else audio_next(0, 0); npArt = -2; song_art_refresh(); pl_scan(); view_load(); }
void song_art_refresh(void) { int art = N.src == 1 && qPos >= 0 && qPos < nQueue ? T[queue[qPos]].art : -1; free(npPx); npPx = 0; npArt = art; g_accent = art >= 0 && A[art].accent ? A[art].accent : ACCENT0; }
static void child_done(int i) { Child c = ch[i]; ch[i] = ch[--nCh]; DWORD code = 0; GetExitCodeProcess(c.h, &code);
    if (c.kind == K_SCAN) { int again = scanning == 2; scanning = 0; int before = nT; reload_library(); if (!before && nT) queue_restore(); if (again) rescan(); else if (code || nT != before) { char b[100]; if (code) strcpy(b, "Couldn't finish reading the folders"); else sprintf(b, "%d song%s in your library", nT, nT == 1 ? "" : "s"); toast(b); } }
    else if (c.kind == K_LYR) { if (c.key == N.lyrKey && lyrBusy == 1 && !tap.on) { WCHAR l[MAX_PATH], r[MAX_PATH]; lyr_paths(c.key, l, r); int none = 0; if (lyr_open(l, &none)) lyr_status(0); else lyr_status(none == 2 ? 4 : code == 2 ? 5 : !S.online ? 3 : 2); lyr_heights_reset(); ov_invalidate(); ovDue = 0; } }
    else if (c.kind == K_PICK) { char b[2048]; DWORD g = 0; if (code == 0 && PeekNamedPipe(c.rd, 0, 0, 0, &g, 0) && g && ReadFile(c.rd, b, 2047, &g, 0) && g) { b[g] = 0; add_folder(b); } CloseHandle(c.rd); show_window(); }
    CloseHandle(c.h); }
static int pick_main(void) { CoInitializeEx(0, COINIT_APARTMENTTHREADED); IFileOpenDialog *d = 0; if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, 0, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void**)&d))) return 1; IFileOpenDialog_SetOptions(d, FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST); IFileOpenDialog_SetTitle(d, L"Choose a folder with music"); IShellItem *it = 0; WCHAR *p = 0; if (FAILED(IFileOpenDialog_Show(d, 0)) || FAILED(IFileOpenDialog_GetResult(d, &it)) || FAILED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) return 1; char b[2048]; int n = w8(p, b, 2048); DWORD w; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), b, n, &w, 0); return 0; }
// the honest number: pages that belong to this program alone, which is what Task Manager's Processes page shows
void mem_read(double *priv, double *commit) { PROCESS_MEMORY_COUNTERS_EX c = { sizeof c }; K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&c, sizeof c); *commit = MAX2(c.PrivateUsage, c.PagefileUsage)/1048576.0; *priv = 0; DWORD n = (DWORD)(c.WorkingSetSize/4096+4096)*8; PSAPI_WORKING_SET_INFORMATION *w = VirtualAlloc(0, n, MEM_COMMIT|MEM_RESERVE, PAGE_READWRITE);
    if (w && K32QueryWorkingSet(GetCurrentProcess(), w, n)) { u64 k = 0; for (ULONG_PTR i = 0; i < w->NumberOfEntries; i++) k += !w->WorkingSetInfo[i].Shared; ULONG_PTR own = (w->NumberOfEntries*8+4095)/4096; *priv = (k > own ? k-own : k)*4096/1048576.0; } if (w) VirtualFree(w, 0, MEM_RELEASE); }

// ------------------------------------------------------------------ painting and time
static void paint_to(HDC d, RECT r) { RECT t[5]; int n = ui_tiles(r, t); for (int i = 0; i < n; i++) { int x = t[i].left, w = t[i].right-x; for (int y = t[i].top; y < t[i].bottom; y += cs.h) { if (!g_strip_begin(x, y, w, t[i].bottom-y)) return; cs.clip.bottom = ui_cut(y, y+cs.h); cs.h = cs.clip.bottom-y; ui(P_DRAW); GdiFlush(); BitBlt(d, x, y, w, cs.h, cs.dc, x, y, SRCCOPY); } } }
static void paint(void) { PAINTSTRUCT ps; HDC d = BeginPaint(g_wnd, &ps); RECT c; GetClientRect(g_wnd, &c); if (c.right > 0) paint_to(d, ps.rcPaint); EndPaint(g_wnd, &ps); }
static int tick(void) { // everything that happens by itself; returns how long we may sleep
    // moving things: one picture per screen refresh, and steps by the clock (7 ms is what one step used to take), so the speed does not depend on how fast we paint
    static i64 animAt; if (animAt) DwmFlush(); i64 now = now_ms(); float steps = animAt ? CLAMP(now-animAt, 1, 50)/7.0f : 2; int wait = 60000; refresh_now(); BOOL vis = !hidden && !IsIconic(g_wnd);
    g_ovMute = tap.on; if (tap.on) { ov_tick(0, FALSE); if (N.playing) wait = 200; ovDue = 0; } else if (now >= ovDue || N.playing) { if (now >= ovDue) ovDue = now+ov_tick(lyr_pos(), N.playing); wait = (int)CLAMP(ovDue-now, 1, 60000); }
    if (vis) { BOOL anim = FALSE;
        if (fabsf(scrollT-scrollY) > 0.5f) { scrollY += (scrollT-scrollY)*(1-powf(0.65f, steps)); if (fabsf(scrollT-scrollY) <= 0.5f) scrollY = scrollT; anim = TRUE; paint_main(); }
        if (S.panel) { int l = lyr_line_at(lyr_pos()); if (l != shownLine) { shownLine = l; paint_panel(); } if (now > lyrHold) lyrTarget = lyr_target(l); if (fabsf(lyrTarget-lyrScroll) > 0.5f) { lyrScroll += (lyrTarget-lyrScroll)*(1-powf(0.78f, steps)); if (fabsf(lyrTarget-lyrScroll) <= 0.5f) lyrScroll = lyrTarget; anim = TRUE; paint_panel(); } if (N.playing && l+1 < L.nLine) wait = (int)MIN2(wait, MAX2(1, (i64)L.line[l+1].start-lyr_pos())); }
        if (N.playing && now >= uiDue) { uiDue = now+(N.dur > 0 ? CLAMP(N.dur/900, 200, 500) : 500); paint_progress(); } if (N.playing) wait = (int)MIN2(wait, MAX2(1, uiDue-now));
        if (toastT) { if (now-toastT > 2600) { toastT = 0; need_paint(); } else wait = MIN2(wait, 300); }
        if (hoverT) { if (now-hoverT > 550) { hoverT = 0; hot.showTip = TRUE; need_paint(); } else wait = MIN2(wait, 100); }
        if (view == V_SETTINGS && now-memTick*1000ll > 2000) { memTick = (int)(now/1000); paint_main(); } if (view == V_SETTINGS) wait = MIN2(wait, 1000);
        if (anim) wait = MIN2(wait, 14); animAt = anim ? now : 0; } else animAt = 0;
    if (lastSave && now-lastSave > 3000) { lastSave = 0; settings_save(); } if (lastSave) wait = MIN2(wait, 3000);
    return wait; }
void save_soon(void) { if (!lastSave) lastSave = now_ms(); }
void overlay_kick(void) { ov_apply(); ovDue = 0; save_soon(); need_paint(); }
static void quit(void) { ov_edit(FALSE); if (!IsIconic(g_wnd) && !hidden) { WINDOWPLACEMENT w = { sizeof w }; GetWindowPlacement(g_wnd, &w); RECT r = w.rcNormalPosition; S.wx = r.left; S.wy = r.top; S.ww = MulDiv(r.right-r.left, 96, g_dpi); S.wh = MulDiv(r.bottom-r.top, 96, g_dpi); S.wmax = IsZoomed(g_wnd); } settings_save(); if (nQueue) queue_save(); Shell_NotifyIconW(NIM_DELETE, &nid); follow_stop(); audio_quit(); PostQuitMessage(0); }
static void run_hit(int x, int y) { mx = x; my = y; Hot o = hot; memset(&hot, 0, sizeof hot); ui(P_HIT); if (o.act != hot.act || o.arg != hot.arg) { InvalidateRect(g_wnd, &o.r, FALSE); InvalidateRect(g_wnd, &hot.r, FALSE); if (o.showTip) need_paint(); hoverT = hot.tip ? now_ms() : 0; } else hot.showTip = o.showTip; }
static void tray_menu(void) { HMENU m = CreatePopupMenu(); AppendMenuW(m, 0, 1, L"Open Wisp"); AppendMenuW(m, MF_SEPARATOR, 0, 0); AppendMenuW(m, 0, 2, N.playing ? L"Pause" : L"Play"); AppendMenuW(m, 0, 3, L"Next"); AppendMenuW(m, 0, 4, L"Previous"); AppendMenuW(m, MF_SEPARATOR, 0, 0); AppendMenuW(m, S.overlay ? MF_CHECKED : 0, 5, L"Lyrics on screen"); AppendMenuW(m, S.follow ? MF_CHECKED : 0, 6, L"Follow Spotify and other apps"); AppendMenuW(m, 0, 7, L"Move the lyrics"); AppendMenuW(m, MF_SEPARATOR, 0, 0); AppendMenuW(m, 0, 9, L"Quit");
    POINT p; GetCursorPos(&p); SetForegroundWindow(g_wnd); int c = TrackPopupMenu(m, TPM_RETURNCMD|TPM_RIGHTBUTTON, p.x, p.y, 0, g_wnd, 0); DestroyMenu(m); if (c == 1) show_window(); else if (c == 2) toggle_play(); else if (c == 3) action(A_NEXT, 0); else if (c == 4) action(A_PREV, 0); else if (c == 5) action(A_OVERLAY, 0); else if (c == 6) action(A_FOLLOW, 0); else if (c == 7) ov_edit(TRUE); else if (c == 9) quit(); }
void do_next(int d) { if (N.src == 2) follow_cmd(d > 0 ? 1 : 2); else step(d); }
static void set_dpi(int d) { g_dpi = d; g_fonts_reset(); thumbs_free(); free(npPx); npPx = 0; free(hArtPx); hArtPx = 0; lyr_heights_reset(); }
static void open_file(const char *p) { int i = lib_find(p); if (i < 0) { toast("Add its folder in Settings to play this file"); return; } free(queue); queue = malloc(sizeof(int)); queue[0] = i; nQueue = 1; start_at(0, 0, FALSE); }

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
    static BOOL track;
    switch (m) {
    case WM_NCCALCSIZE: if (a) { NCCALCSIZE_PARAMS *p = (NCCALCSIZE_PARAMS*)b; int top = p->rgrc[0].top; DefWindowProcW(h, m, a, b); WINDOWPLACEMENT w = { sizeof w }; GetWindowPlacement(h, &w); p->rgrc[0].top = top+(w.showCmd == SW_SHOWMAXIMIZED ? GetSystemMetricsForDpi(SM_CYSIZEFRAME, GetDpiForWindow(h))+GetSystemMetricsForDpi(SM_CXPADDEDBORDER, GetDpiForWindow(h)) : 0); return 0; } break;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcW(h, m, a, b); if (r != HTCLIENT && r != HTCAPTION && r != HTSYSMENU && r != HTMINBUTTON && r != HTMAXBUTTON && r != HTCLOSE) return r; POINT p = { GET_X_LPARAM(b), GET_Y_LPARAM(b) }; ScreenToClient(h, &p); if (p.y < DP(5) && !IsZoomed(h)) return HTTOP; run_hit(p.x, p.y); if (hot.act == A_MAX) return HTMAXBUTTON; if (!hot.act && p.y < DP(TOPH) && !menu.n && !eqOpen) return HTCAPTION; return HTCLIENT; }
    case WM_NCLBUTTONDOWN: if (a == HTMAXBUTTON) return 0; if (editing) { editing = 0; need_paint(); } break;
    case WM_NCLBUTTONUP: if (a == HTMAXBUTTON) { ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); return 0; } break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(); return 0;
    case WM_SIZE: maxed = a == SIZE_MAXIMIZED; if (a == SIZE_MINIMIZED) { g_strip_free(); g_display_free(); thumbs_free(); free(npPx); npPx = 0; free(hArtPx); hArtPx = 0; } else { free(npPx); npPx = 0; lyr_heights_reset(); scroll_by(0); need_paint(); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)b)->ptMinTrackSize = (POINT){ DP(720), DP(460) }; return 0;
    case WM_DPICHANGED: { set_dpi(HIWORD(a)); RECT *r = (RECT*)b; SetWindowPos(h, 0, r->left, r->top, r->right-r->left, r->bottom-r->top, SWP_NOZORDER|SWP_NOACTIVATE); need_paint(); return 0; }
    case WM_ENTERSIZEMOVE: SetTimer(h, 1, 30, 0); return 0; case WM_EXITSIZEMOVE: KillTimer(h, 1); return 0; case WM_TIMER: tick(); return 0;
    case WM_MOUSEMOVE: if (!track) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; track = TrackMouseEvent(&t); } if (dragging) { mx = GET_X_LPARAM(b); my = GET_Y_LPARAM(b); drag_move(); } else run_hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); return 0;
    case WM_MOUSELEAVE: track = FALSE; run_hit(-1, -1); return 0;
    case WM_SETCURSOR: if (LOWORD(b) == HTCLIENT) { SetCursor(LoadCursorW(0, hot.act == A_SEARCH ? IDC_IBEAM : IDC_ARROW)); return TRUE; } break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: run_hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); press = hot; hoverT = 0; hot.showTip = FALSE; if (editing && hot.act != A_SEARCH && !(editing == 2 && hot.act == A_RENAMEBOX)) edit_end(TRUE); if (menu.n && hot.act != A_MENU) { menu.n = 0; press.act = 0; need_paint(); return 0; } if (eqOpen && !(hot.act >= A_EQ && hot.act <= A_EQBG)) { eqOpen = 0; need_paint(); if (!hot.act) return 0; } SetCapture(h); mouse_down(m == WM_LBUTTONDBLCLK); return 0;
    case WM_LBUTTONUP: { int dr = dragging; ReleaseCapture(); if (dr) { dragging = dr; drag_end(); return 0; } run_hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); Hot p = press; memset(&press, 0, sizeof press); if (p.act && p.act == hot.act && p.arg == hot.arg) action(p.act, p.arg); need_paint(); return 0; }
    case WM_CAPTURECHANGED: dragging = 0; return 0;
    case WM_RBUTTONUP: run_hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); context_menu(); return 0;
    case WM_MOUSEWHEEL: { POINT p = { GET_X_LPARAM(b), GET_Y_LPARAM(b) }; ScreenToClient(h, &p); run_hit(p.x, p.y); wheel(GET_WHEEL_DELTA_WPARAM(a)); run_hit(p.x, p.y); return 0; }
    case WM_CHAR: if (edit_char((WCHAR)a)) return 0; break;
    case WM_KEYDOWN: { extern BOOL keyRepeat; keyRepeat = (b>>30)&1; if (key_down((int)a)) return 0; break; }
    case WM_APPCOMMAND: { int c = GET_APPCOMMAND_LPARAM(b); if (c == APPCOMMAND_MEDIA_PLAY_PAUSE) { toggle_play(); return 1; } if (c == APPCOMMAND_MEDIA_NEXTTRACK) { do_next(1); return 1; } if (c == APPCOMMAND_MEDIA_PREVIOUSTRACK) { do_next(-1); return 1; } } break;
    case WM_HOTKEY: if (a == 1) toggle_play(); else if (a == 2) do_next(1); else if (a == 3) do_next(-1); else if (a == 4) { audio_pause(TRUE); refresh_now(); } else if (a == 10) action(A_OVERLAY, 0); else if (a == 11) lyr_nudge(-100); else if (a == 12) lyr_nudge(100); else if (a == 13) ov_edit(!g_ovEdit); return 0;
    case WM_TRACKCHANGED: if ((u32)a == serial+1) { serial = (u32)a; if (S.repeat != 2) qPos = qPos+1 < nQueue ? qPos+1 : 0; if (qPos < nQueue) strncpy(curPath, P+T[queue[qPos]].path, 2047); set_next(); refresh_now(); } return 0;
    case WM_ENDED: if ((u32)a == serial) { if (S.repeat == 2) start_at(qPos, 0, FALSE); else if (qPos+1 < nQueue) start_at(qPos+1, 0, FALSE); else if (S.repeat && nQueue) start_at(0, 0, FALSE); else refresh_now(); } return 0;
    case WM_BADFILE: { static i64 t0; static int cnt; i64 n = now_ms(); if (n-t0 > 4000) cnt = 0; t0 = n; toast("Couldn't play that file, skipping it"); if (++cnt < 8 && nQueue > 1) { if (b) { if (qPos+1 < nQueue) qPos++; } if (qPos+1 < nQueue) start_at(qPos+1, 0, FALSE); else refresh_now(); } else { audio_stop(); refresh_now(); } return 0; }
    case WM_FOLLOW: follCount++; if (a) { refresh_now(); ovDue = 0; } if (g_followErr && view == V_SETTINGS) need_paint(); { static BOOL ok; if (!g_followErr && !ok) { ok = TRUE; WCHAR p[MAX_PATH]; path_data(p, L"follow.try"); DeleteFileW(p); } } return 0;
    case WM_SCANPROG: scanDone = (int)a; scanTotal = (int)b; need_paint(); return 0;
    case WM_SHOWME: show_window(); return 0;
    case WM_COPYDATA: { COPYDATASTRUCT *c = (COPYDATASTRUCT*)b; char q[2048]; int n = MIN2((int)c->cbData, 2047); memcpy(q, c->lpData, n); q[n] = 0; show_window(); if (*q) open_file(q); return 1; }
    case WM_TRAY: if (LOWORD(b) == WM_LBUTTONUP) { if (hidden || IsIconic(h) || GetForegroundWindow() != h) show_window(); else hide_window(); } else if (LOWORD(b) == WM_RBUTTONUP) tray_menu(); return 0;
    case WM_DROPFILES: { HDROP d = (HDROP)a; WCHAR p[1024]; char q[2048]; int n = DragQueryFileW(d, 0xFFFFFFFF, 0, 0); for (int i = 0; i < n; i++) { DragQueryFileW(d, i, p, 1024); DWORD at = GetFileAttributesW(p); if (!(at&FILE_ATTRIBUTE_DIRECTORY)) { WCHAR *s = wcsrchr(p, '\\'); if (s) *s = 0; } w8(p, q, 2048); add_folder(q); } DragFinish(d); return 0; }
    case WM_CLOSE: if (S.closeToTray) { static int told; hide_window(); if (!told++) { nid.uFlags = NIF_INFO; wcscpy(nid.szInfoTitle, L"Wisp is still here"); wcscpy(nid.szInfo, L"Music and lyrics keep going. Right-click the flame to quit."); Shell_NotifyIconW(NIM_MODIFY, &nid); } settings_save(); } else quit(); return 0;
    case WM_ENDSESSION: if (a) { settings_save(); if (nQueue) queue_save(); } return 0;
    case WM_APP+90: quit(); return 0;
#ifdef WISP_DEBUG
    case WM_APP+92: { FILETIME ft; GetSystemTimePreciseAsFileTime(&ft); refresh_now(); FILE *f = fopen("Z:\\tmp\\pos.txt", "a"); fprintf(f, "%lld %lld %d\n", (long long)((((u64)ft.dwHighDateTime<<32|ft.dwLowDateTime)-116444736000000000ull)/10000), (long long)N.pos, N.playing); fclose(f); return 0; }
    case WM_APP+91: { HANDLE hh[64]; int n = GetProcessHeaps(64, hh); FILE *f = fopen("Z:\\tmp\\heap.txt", "a"); for (int i = 0; i < n; i++) { PROCESS_HEAP_ENTRY e = {0}; u64 busy = 0, fr = 0; int nb = 0; HeapLock(hh[i]); while (HeapWalk(hh[i], &e)) { if (e.wFlags&PROCESS_HEAP_ENTRY_BUSY) { busy += e.cbData; nb++; if (i == 1) fprintf(f, "s %lu\n", e.cbData); } else if (!(e.wFlags&PROCESS_HEAP_REGION)) fr += e.cbData; } HeapUnlock(hh[i]); fprintf(f, "heap %d busy %.2f MB in %d, free %.2f MB\n", i, busy/1048576.0, nb, fr/1048576.0); } double a1, b1; mem_read(&a1, &b1); fprintf(f, "priv %.1f commit %.1f gdi %lu user %lu\n--\n", a1, b1, GetGuiResources(GetCurrentProcess(), 0), GetGuiResources(GetCurrentProcess(), 1)); fclose(f); return 0; }
#endif
    }
    { static UINT tb; if (!tb) tb = RegisterWindowMessageW(L"TaskbarCreated"); if (m == tb && nid.cbSize) { nid.uFlags = NIF_TIP|NIF_ICON|NIF_MESSAGE; Shell_NotifyIconW(NIM_ADD, &nid); return 0; } }
    return DefWindowProcW(h, m, a, b); }
void app_quit(void) { PostMessageW(g_wnd, WM_APP+90, 0, 0); }
void follow_set(BOOL on) { S.follow = on; if (on) { WCHAR p[MAX_PATH]; path_data(p, L"follow.try"); file_write(p, "1", 1); follow_start(); } else follow_stop(); save_soon(); refresh_now(); }

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE pv, LPWSTR cl, int show) { (void)pv; (void)cl;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX); int argc; WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc); u_init(); settings_load();
    if (argc > 1 && !wcscmp(argv[1], L"--scan")) return scan_main(argc > 2 ? argv[2] : L"0"); if (argc > 1 && !wcscmp(argv[1], L"--lyrics")) return lyrics_main(argc-2, argv+2); if (argc > 1 && !wcscmp(argv[1], L"--pick")) return pick_main();
    mtx = CreateMutexW(0, TRUE, L"Wisp-one-window"); if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND o = FindWindowW(L"WispMain", 0); if (o) { SetForegroundWindow(o); char q[2048] = ""; if (argc > 1) w8(argv[1], q, 2048); COPYDATASTRUCT c = { 1, (DWORD)strlen(q), q }; SendMessageW(o, WM_COPYDATA, 0, (LPARAM)&c); } return 0; }
    char arg1[2048] = ""; if (argc > 1) w8(argv[1], arg1, 2048); LocalFree(argv);
    HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(10), RT_RCDATA); DWORD nf = 0; if (r) AddFontMemResourceEx(LockResource(LoadResource(inst, r)), SizeofResource(inst, r), 0, &nf);
    srand(GetTickCount()^GetCurrentProcessId()); WNDCLASSW c = { CS_DBLCLKS, proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), 0, 0, 0, L"WispMain" }; RegisterClassW(&c);
    g_dpi = GetDpiForSystem(); int w = DP(S.ww), h = DP(S.wh); RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); w = MIN2(w, wa.right-wa.left); h = MIN2(h, wa.bottom-wa.top); RECT want = { S.wx, S.wy, S.wx+w, S.wy+h }; if (S.wx == -1 || !MonitorFromRect(&want, MONITOR_DEFAULTTONULL)) { S.wx = wa.left+(wa.right-wa.left-w)/2; S.wy = wa.top+(wa.bottom-wa.top-h)/2; }
    g_wnd = CreateWindowExW(WS_EX_ACCEPTFILES, c.lpszClassName, APP_NAME, WS_OVERLAPPEDWINDOW, S.wx, S.wy, w, h, 0, 0, inst, 0); set_dpi(GetDpiForWindow(g_wnd));
    BOOL dark = TRUE; DwmSetWindowAttribute(g_wnd, 20, &dark, sizeof dark); COLORREF edge = 0x33282300>>8; DwmSetWindowAttribute(g_wnd, 34, &edge, sizeof edge);
    SetWindowPos(g_wnd, 0, 0, 0, 0, 0, SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    lib_load(); pl_scan(); audio_init(g_wnd); audio_volume(vol_curve()); ov_init(); tray_add(); view_load();
    RegisterHotKey(g_wnd, 10, MOD_CONTROL|MOD_ALT|MOD_NOREPEAT, 'L'); RegisterHotKey(g_wnd, 11, MOD_CONTROL|MOD_ALT, VK_OEM_COMMA); RegisterHotKey(g_wnd, 12, MOD_CONTROL|MOD_ALT, VK_OEM_PERIOD); RegisterHotKey(g_wnd, 13, MOD_CONTROL|MOD_ALT|MOD_NOREPEAT, 'M');
    WCHAR ft[MAX_PATH]; path_data(ft, L"follow.try"); if (S.follow && file_exists(ft)) { S.follow = 0; DeleteFileW(ft); toast("Following other apps was turned off because it didn't start last time"); } if (S.follow) follow_set(TRUE); // if following ever crashed at start, come back without it
    if (nT) queue_restore(); if (*arg1) open_file(arg1); { Str f = {0}; folders_get(&f); if (*f.p) rescan(); free(f.p); }
    ShowWindow(g_wnd, S.wmax && show != SW_SHOWMINIMIZED ? SW_SHOWMAXIMIZED : show); UpdateWindow(g_wnd);
    for (;;) { int wait = tick(); HANDLE hs[8]; for (int i = 0; i < nCh; i++) hs[i] = ch[i].h; DWORD k = MsgWaitForMultipleObjectsEx(nCh, hs, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE); if (k < WAIT_OBJECT_0+nCh) { child_done(k-WAIT_OBJECT_0); continue; }
        MSG m; while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) return 0; TranslateMessage(&m); DispatchMessageW(&m); } } }
