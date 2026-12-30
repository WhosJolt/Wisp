#pragma once
#define ACCENT0 0xFFB865
#define TOPH 56
enum { V_SONGS, V_ALBUMS, V_ARTISTS, V_ALBUM, V_ARTIST, V_PLAYLIST, V_SETTINGS };
enum { P_DRAW, P_HIT };
enum { A_NONE, A_NAV, A_PLAYLIST, A_NEWPL, A_RENAMEBOX, A_ROW, A_ROWPLAY, A_HEART, A_MORE, A_PLAYALL, A_SHUFALL, A_ALBUM, A_ARTIST, A_GOARTIST, A_GOALBUM, A_PLAY, A_NEXT, A_PREV, A_SHUF, A_REPEAT, A_SEEK, A_VOL, A_MUTE,
    A_EQ, A_EQBAND, A_EQPRE, A_EQON, A_EQBG, A_PANEL, A_OVERLAY, A_FOLLOW, A_SEARCH, A_CLEAR, A_SETTINGS, A_MIN, A_MAX, A_CLOSE, A_MENU, A_LINE, A_SCROLL, A_SORT, A_SET, A_SLIDE, A_ADDFOLDER, A_DELFOLDER, A_RESCAN, A_NUDGE, A_FINDLYR, A_BACK, A_TAP, A_TAPHIT };
typedef struct { int act, arg; RECT r; const char *tip; BOOL showTip; } Hot;
typedef struct { char s[110]; int id, arg; BOOL line; } MItem; typedef struct { MItem i[40]; int n, x, y, w, track, row; } Menu;
extern int view, viewArg, *rows, nRows; extern char hTitle[400], hSub[200]; extern int hArt; extern u32 *hArtPx; extern int hArtSz; extern float scrollY, scrollT; extern int contentH; extern char search[200]; extern int editing; extern char renameBuf[96]; extern int renameIdx; extern BOOL selAll;
extern int *queue, nQueue, qPos; extern u32 *npPx; extern int npSz, npArt, scanning, scanDone, scanTotal; extern char toastS[200]; extern i64 toastT; extern int eqOpen; extern float lyrScroll, lyrTarget; extern i64 lyrHold; extern int lyrBusy;
extern Menu menu; extern Hot hot, press; extern int dragging; extern float dragVal; extern int mx, my, maxed, selRow;
void view_load(void); void go(int v, int arg); void play_rows(int start, BOOL shuffled); void toggle_play(void); void toggle_shuffle(void); void queue_insert(int track, BOOL next); void lyr_load(BOOL force); void refresh_now(void); i64 lyr_pos(void); void lyr_nudge(int d); void keys_update(void); void tray_update(void); void rescan(void); void pick_folder(void); void add_folder(const char *p); void remove_folder(int i); void song_art_refresh(void); void mem_read(double *priv, double *commit); void save_soon(void); void overlay_kick(void); void do_next(int d); void app_quit(void); void follow_set(BOOL on);
void tap_start(void); void tap_key(int k); void tap_stop(BOOL save); extern struct Tap { BOOL on; int line, word; u32 *t; } tap;
void ui(int pass); int ui_tiles(RECT r, RECT *out); int ui_cut(int y, int end); void action(int act, int arg); void mouse_down(BOOL dbl); void drag_move(void); void drag_end(void); void wheel(int d); void context_menu(void); BOOL edit_char(WCHAR c); void edit_end(BOOL keep); BOOL key_down(int vk); void scroll_by(int d); void paint_main(void); void paint_panel(void); void paint_progress(void); void lyr_heights_reset(void); float lyr_target(int line); float vol_curve(void);
