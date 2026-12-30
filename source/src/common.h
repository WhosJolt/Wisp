// Wisp: a very small music player with an always-on lyrics overlay.
#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define APP_NAME L"Wisp"
#define APP_VER "1.0"

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t i64;
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define MAX2(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,a,b) ((v)<(a)?(a):(v)>(b)?(b):(v))
#define COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))

// messages posted to the main window
enum { WM_TRAY = WM_APP+1, WM_TRACKCHANGED, WM_ENDED, WM_BADFILE, WM_FOLLOW, WM_SCANPROG, WM_SHOWME };

// ---------- util.c
extern WCHAR g_dir[MAX_PATH];           // data folder
void   u_init(void);
void   path_data(WCHAR *out, const WCHAR *name);
int    w8(const WCHAR *w, char *out, int cap);              // utf16 -> utf8, returns length without the 0
int    u8w(const char *s, int n, WCHAR *out, int cap);      // utf8 -> utf16, n=-1 for 0-terminated
char  *file_read(const WCHAR *path, u32 *len);              // malloc'd, 0-terminated
BOOL   file_write(const WCHAR *path, const void *data, u32 len); // through a temp file
BOOL   file_exists(const WCHAR *path);
u32    fnv(const void *p, int n, u32 h);
u32    fnv_str(const char *s, u32 h);
u32    fold_next(const char **s);                           // next code point, lower case, plain latin letters
int    fold_cmp(const char *a, const char *b);
BOOL   fold_has(const char *hay, const char *needle);       // needle already folded or not, both work
u64    fold_key(const char *s);                             // first letters packed so that comparing two keys agrees with fold_cmp; equal keys say nothing
void   sort_idx(int *v, int n, u64 (*key)(int), int (*cmp)(const void*, const void*)); // sorts v by cmp, equal ones keep their order. key(i) must agree with cmp
i64    now_ms(void);
HANDLE spawn_self(const WCHAR *args);
HANDLE spawn_self_pipe(const WCHAR *args, HANDLE *rd);
typedef struct { char *p; int n, cap; } Str;
void   str_add(Str *s, const char *p, int n);
void   str_fmt(Str *s, const char *f, ...);

// ---------- settings (settings.c)
typedef struct {
    int volume, muted, shuffle, repeat;         // repeat: 0 off, 1 all, 2 one
    int eqOn, eq[6];                            // dB * 10
    int panel, sort, sortDesc;
    int overlay, ovX, ovY, ovW, ovH;            // pixels on the virtual desktop
    int ovSize;                                 // text height in tenths of a pixel at 96 dpi, 0 = fit the box
    int ovBack;                                 // 0 none, 1 soft, 2 solid
    int ovBackAlpha, ovFont, ovColor, ovNext, ovAnim, ovAlign;
    int shift, guessWords, online, follow, closeToTray, mediaKeys;
    int wx, wy, ww, wh, wmax;
} Settings;
extern Settings S;
extern char g_server[200];
void settings_load(void);
void settings_save(void);
int  offset_get(u32 key);
void offset_set(u32 key, int ms);

// ---------- gfx.c : software drawing into a small strip
typedef struct { u32 *px; int w, h, x0, y0; RECT clip; HDC dc; int cap; } Surf;   // w: pixels per row in memory
extern Surf cs;
extern int g_dpi;
#define DP(v) ((int)lroundf((v)*g_dpi/96.0f))
#define DPF(v) ((v)*g_dpi/96.0f)
#define RGBX(r,g,b) (((u32)(r)<<16)|((u32)(g)<<8)|(u32)(b))
enum { F_TINY, F_SMALL, F_BODY, F_BOLD, F_MED, F_ICONLBL, F_COUNT };
void g_strip_free(void);
void g_display_free(void);
BOOL g_strip_begin(int x0, int y0, int w, int maxh);         // makes cs ready, sets cs.h
void g_fill(int x, int y, int w, int h, u32 c);
void g_fillA(int x, int y, int w, int h, u32 c, int a);
void g_rrect(float x, float y, float w, float h, float r, u32 c, int a);
void g_ring(float x, float y, float w, float h, float r, float t, u32 c, int a);
void g_disc(float cx, float cy, float r, u32 c, int a);
void g_glow(int cx, int cy, int rad, u32 c, int strength, RECT area);
void g_vfade(int x, int y, int w, int h, u32 c, int a0, int a1);
void g_image(const u32 *src, int x, int y, int w, int h, float r);
void g_icon(const char *def, float x, float y, float size, u32 c, int a);
int  g_text(const char *s, int x, int y, int w, int h, int font, u32 c, int align); // align 0 left 1 centre 2 right; vertically centred, ellipsis
int  g_textw(const WCHAR *s, int x, int y, int w, int h, int font, u32 c, int align);
int  g_measure(const char *s, int font);
void g_display(const char *s, int x, int y, int maxw, float px, u32 c);      // big heading in the Wisp typeface
int  g_display_w(const char *s, float px);
void g_fonts_reset(void);
u32  mix(u32 a, u32 b, int t);                               // t 0..255
void scale_img(const u32 *src, int sw, int sh, u32 *dst, int dw, int dh);
// anti-aliased text mask, used by headings and by the overlay
typedef struct { u8 *a; int w, h, ascent; } Mask;
const WCHAR *face_for(const WCHAR *s, int n, int fontSel);
BOOL text_mask(Mask *m, const WCHAR *s, int n, float px, int fontSel, int maxw, float *xs /* n+1 positions or NULL */);
float text_width(const WCHAR *s, int n, float px, int fontSel);

// ---------- library.c
typedef struct { u32 path, title, artist, album, albumArtist; int art; u32 dur; u16 track, year; u32 size; u64 mtime; } Track;
typedef struct { u32 hash; u32 accent; } Art;
typedef struct { u32 magic, ver, nTracks, nArts, strLen; } LibHead;
#define LIB_MAGIC 0x50534957u
#define LIB_VER 4
#define THUMB 48
typedef struct { int first, count; } Group;                  // run in albumOrder
extern Track *T; extern int nT; extern Art *A; extern int nA; extern char *P;
extern int *albumOrder; extern Group *albums; extern int nAlbums;
extern int *artistOrder; extern Group *artists; extern int nArtists;
extern u8 *fav;
BOOL lib_load(void);
void lib_free(void);
int  lib_find(const char *path);
void folders_get(Str *out);                                  // utf8, one per line
void folders_set(const char *text);
void  thumbs_want(const int *art, int n, int size);         // about to draw these big covers: read the missing ones side by side
const u32 *thumb_get(int art, int size, float dummy);        // small square, cached for visible rows
void thumbs_free(void);
u32 *art_load(int art, int size);                            // malloc'd size*size, or NULL
u32 *jpg_load(const WCHAR *path, int size);
// playlists
typedef struct { char name[96]; } Playlist;
extern Playlist *PL; extern int nPL;
void pl_scan(void);
int *pl_load(int i, int *count);                             // malloc'd track indices
void pl_save(int i, const int *idx, int count);
void pl_add(int i, int track);
int  pl_create(const char *name);
void pl_delete(int i);
BOOL pl_rename(int i, const char *name);
void fav_toggle(int track);
void fav_load(void);

// ---------- scan.c (helper process)
int scan_main(const WCHAR *hwndText);
typedef struct { char title[512], artist[512], album[512], albumArtist[512]; int track, year; u32 dur; u8 *pic; u32 picLen; char *lyr; int lyrSynced; BOOL wantLyr; } Tags;
BOOL tags_read(const WCHAR *path, Tags *t);
void tags_free(Tags *t);

// ---------- audio.c
typedef struct { BOOL playing, active; i64 pos, dur; u32 serial; } AudioState;
BOOL audio_init(HWND w);
void audio_quit(void);
void audio_play(const WCHAR *path, i64 startMs, u32 serial, BOOL paused);
void audio_next(const WCHAR *path, u32 serial);              // path to roll into without a gap, NULL for none
void audio_pause(BOOL p);
void audio_stop(void);
void audio_seek(i64 ms);
void audio_volume(float v);
void audio_eq(void);
void audio_state(AudioState *s);

// ---------- lyrics.c
typedef struct { u32 start, end; int word, nWord; int text, len; } LLine;   // text in L.txt (utf16)
typedef struct { u32 start, end; int text, len; } LWord;
typedef struct { LLine *line; int nLine; LWord *word; int nWord; WCHAR *txt; int nTxt; int timing; } Lyrics;
enum { LT_NONE, LT_PLAIN, LT_LINE, LT_WORD };                // what the source had
extern Lyrics L;
void lyr_clear(void);
BOOL lyr_parse(const char *text, u32 durMs);                 // LRC, with or without word stamps
int  lyr_line_at(i64 ms);                                    // -1 before the first line
u32  lyr_key(const char *artist, const char *title, u32 durMs);
int  lyrics_main(int argc, WCHAR **argv);                    // helper process: embedded or online
void lyr_split_plain(void);                                 // give untimed lines words, so they can be tapped
void clean_title(char *title, char *artist, int cap);

// ---------- overlay.c
void ov_init(void);
void ov_apply(void);                                         // settings changed
void ov_edit(BOOL on);
extern BOOL g_ovEdit, g_ovMute;
void ov_song(const char *title, const char *artist);         // new song: show its name for a moment
int  ov_tick(i64 pos, BOOL playing);                         // draws if needed, returns ms until it needs another call
void ov_invalidate(void);
u32  ov_color(void);

// ---------- follow.c
typedef struct { BOOL ok, playing; char title[400], artist[400], album[400], app[200]; i64 pos, dur, at; double rate; u32 songId; } Follow;
void follow_start(void);
void follow_stop(void);
void follow_get(Follow *f);
void follow_cmd(int c);                                      // 0 play/pause 1 next 2 prev
extern int g_followErr;

// ---------- main.c
extern HWND g_wnd;
typedef struct { int src; char title[400], artist[400], album[400]; i64 pos, dur; BOOL playing; u32 lyrKey; } Now;  // src 0 none 1 own 2 follow
extern Now N;
extern u32 g_accent;
void toast(const char *s);
void need_paint(void);
