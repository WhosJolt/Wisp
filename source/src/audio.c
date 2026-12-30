// Playback: decode about half a second ahead, hand it to Windows (WASAPI shared mode), sleep.
#include "common.h"
#include <initguid.h>
#include <mmdeviceapi.h>
#define tagTIMECODE_SAMPLE ks_tagTIMECODE_SAMPLE
#define TIMECODE_SAMPLE ks_TIMECODE_SAMPLE
#define PTIMECODE_SAMPLE ks_PTIMECODE_SAMPLE
#define _DDPIXELFORMAT ks_DDPIXELFORMAT_
#define DDPIXELFORMAT ks_DDPIXELFORMAT
#define LPDDPIXELFORMAT ks_LPDDPIXELFORMAT
#include <audioclient.h>
#undef tagTIMECODE_SAMPLE
#undef TIMECODE_SAMPLE
#undef PTIMECODE_SAMPLE
#undef _DDPIXELFORMAT
#undef DDPIXELFORMAT
#undef LPDDPIXELFORMAT
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DR_MP3_FLOAT_OUTPUT
#include "../third/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "../third/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "../third/dr_wav.h"
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_MAX_CHANNELS 8
#include "../third/stb_vorbis.c"
#undef L
#undef C
#undef R
DEFINE_GUID(xCLSID_MMDeviceEnumerator, 0xBCDE0395,0xE52F,0x467C,0x8E,0x3D,0xC4,0x57,0x92,0x91,0x69,0x2E);
DEFINE_GUID(xIID_IMMDeviceEnumerator, 0xA95664D2,0x9614,0x4F35,0xA7,0x46,0xDE,0x8D,0xB6,0x36,0x17,0xE6);
DEFINE_GUID(xIID_IMMNotificationClient, 0x7991EEC9,0x7E89,0x4D85,0x83,0x90,0x6C,0x70,0x3C,0xEC,0x60,0xC0);
DEFINE_GUID(xIID_IAudioClient, 0x1CB9AD4C,0xDBFA,0x4c32,0xB1,0x78,0xC2,0xF5,0x68,0xA7,0x03,0xB2);
DEFINE_GUID(xIID_IAudioRenderClient, 0xF294ACFC,0x3146,0x4483,0xA7,0xBF,0xAD,0xDC,0xA7,0xC2,0x60,0xE2);
DEFINE_GUID(xIID_IAudioClock, 0xCD63314F,0x3FBA,0x4a1b,0x81,0x2C,0xEF,0x96,0x35,0x87,0x28,0xE7);
DEFINE_GUID(xIID_IAudioStreamVolume, 0x93014887,0x242D,0x4068,0x8A,0x15,0xCF,0x5E,0x93,0xB9,0x0F,0xE3);
#define BUF_MS 500
#define WAKE_MS 170
#define CHUNK 2048

typedef struct { int kind; u32 rate; int ch; u64 frames; HANDLE f; char *mem;
    drmp3 mp3; drmp3_seek_point *seek; drflac *flac; drwav wav; stb_vorbis *ogg;
    IMFSourceReader *mf; IMFMediaBuffer *mb; BYTE *mp; DWORD mleft; BOOL mend; u64 mskip; } Dec;
static size_t rd(void *u, void *b, size_t n) { DWORD g = 0; ReadFile(((Dec*)u)->f, b, (DWORD)n, &g, 0); return g; }
static BOOL sk(Dec *d, int off, int org) { LARGE_INTEGER o; o.QuadPart = off; return SetFilePointerEx(d->f, o, 0, org); }
static BOOL tl(Dec *d, i64 *c) { LARGE_INTEGER z = {0}, r; if (!SetFilePointerEx(d->f, z, &r, FILE_CURRENT)) return FALSE; *c = r.QuadPart; return TRUE; }
static drmp3_bool32 mp3sk(void *u, int o, drmp3_seek_origin g) { return sk(u, o, g == DRMP3_SEEK_SET ? 0 : g == DRMP3_SEEK_CUR ? 1 : 2); }
static drmp3_bool32 mp3tl(void *u, drmp3_int64 *c) { return tl(u, c); }
static drflac_bool32 flsk(void *u, int o, drflac_seek_origin g) { return sk(u, o, g == DRFLAC_SEEK_SET ? 0 : g == DRFLAC_SEEK_CUR ? 1 : 2); }
static drflac_bool32 fltl(void *u, drflac_int64 *c) { return tl(u, c); }
static drwav_bool32 wvsk(void *u, int o, drwav_seek_origin g) { return sk(u, o, g == DRWAV_SEEK_SET ? 0 : g == DRWAV_SEEK_CUR ? 1 : 2); }
static drwav_bool32 wvtl(void *u, drwav_int64 *c) { return tl(u, c); }

static BOOL mf_open(Dec *d, const WCHAR *path) {       // only for m4a, wma and friends: Windows' own decoders
    static HMODULE plat, rw; static HRESULT (WINAPI *start)(ULONG, DWORD), (WINAPI *mkt)(IMFMediaType**), (WINAPI *mkr)(LPCWSTR, IMFAttributes*, IMFSourceReader**);
    if (!rw) { plat = LoadLibraryW(L"mfplat.dll"); rw = LoadLibraryW(L"mfreadwrite.dll"); if (!plat || !rw) return FALSE;
        start = (void*)GetProcAddress(plat, "MFStartup"); mkt = (void*)GetProcAddress(plat, "MFCreateMediaType"); mkr = (void*)GetProcAddress(rw, "MFCreateSourceReaderFromURL"); if (!start || !mkt || !mkr || FAILED(start(MF_VERSION, MFSTARTUP_LITE))) { rw = 0; return FALSE; } }
    if (FAILED(mkr(path, 0, &d->mf))) { d->mf = 0; return FALSE; }
    IMFMediaType *t = 0, *o = 0; mkt(&t); IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFAudioFormat_Float);
    HRESULT h = IMFSourceReader_SetCurrentMediaType(d->mf, MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, t); IMFMediaType_Release(t); if (FAILED(h)) return FALSE;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(d->mf, MF_SOURCE_READER_FIRST_AUDIO_STREAM, &o))) return FALSE; UINT32 r = 0, c = 0; IMFMediaType_GetUINT32(o, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &r); IMFMediaType_GetUINT32(o, &MF_MT_AUDIO_NUM_CHANNELS, &c); IMFMediaType_Release(o);
    PROPVARIANT v; memset(&v, 0, sizeof v); IMFSourceReader_GetPresentationAttribute(d->mf, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &v);
    d->rate = r; d->ch = c; d->frames = v.uhVal.QuadPart/10000*r/1000; return r && c;
}
static int mf_read(Dec *d, float *out, int n) { int got = 0;
    while (got < n) {
        if (!d->mleft) { if (d->mb) { IMFMediaBuffer_Unlock(d->mb); IMFMediaBuffer_Release(d->mb); d->mb = 0; } if (d->mend) break;
            DWORD st, fl = 0; LONGLONG ts; IMFSample *s = 0; if (FAILED(IMFSourceReader_ReadSample(d->mf, MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &st, &fl, &ts, &s))) { d->mend = TRUE; break; }
            if (fl&MF_SOURCE_READERF_ENDOFSTREAM) d->mend = TRUE; if (!s) continue;
            if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &d->mb))) { DWORD mx; IMFMediaBuffer_Lock(d->mb, &d->mp, &mx, &d->mleft); d->mleft /= 4*d->ch;
                if (d->mskip) { i64 at = ts*(i64)d->rate/10000000; if (at < (i64)d->mskip) { DWORD k = (DWORD)MIN2((i64)d->mleft, (i64)d->mskip-at); d->mp += k*4*d->ch; d->mleft -= k; if (d->mleft) d->mskip = 0; } else d->mskip = 0; } }
            IMFSample_Release(s); continue; }
        int k = MIN2((int)d->mleft, n-got); memcpy(out+got*d->ch, d->mp, (size_t)k*4*d->ch); d->mp += k*4*d->ch; d->mleft -= k; got += k; }
    return got;
}
static void dec_close(Dec *d) { if (!d) return;
    if (d->kind == 1) drmp3_uninit(&d->mp3); if (d->flac) drflac_close(d->flac); if (d->kind == 3) drwav_uninit(&d->wav); if (d->ogg) stb_vorbis_close(d->ogg);
    if (d->mb) { IMFMediaBuffer_Unlock(d->mb); IMFMediaBuffer_Release(d->mb); } if (d->mf) IMFSourceReader_Release(d->mf);
    if (d->f && d->f != INVALID_HANDLE_VALUE) CloseHandle(d->f); free(d->seek); free(d->mem); free(d); }
static Dec *dec_open(const WCHAR *path) {
    Dec *d = calloc(1, sizeof *d); d->f = CreateFileW(path, GENERIC_READ, 7, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0); if (d->f == INVALID_HANDLE_VALUE) { dec_close(d); return 0; }
    u8 m[12] = {0}; rd(d, m, 12); sk(d, 0, 0); const WCHAR *e = wcsrchr(path, '.'); if (!e) e = L"";
    if (!memcmp(m, "OggS", 4)) { int er; FILE *f = _wfopen(path, L"rb"); if (f) { d->ogg = stb_vorbis_open_file(f, 1, &er, 0); if (d->ogg) { stb_vorbis_info i = stb_vorbis_get_info(d->ogg); d->kind = 4; d->rate = i.sample_rate; d->ch = i.channels; d->frames = stb_vorbis_stream_length_in_samples(d->ogg); } } }
    else if (!memcmp(m, "RIFF", 4) || !memcmp(m, "RF64", 4) || !memcmp(m, "FORM", 4)) { if (drwav_init(&d->wav, rd, wvsk, wvtl, d, 0)) { d->kind = 3; d->rate = d->wav.sampleRate; d->ch = d->wav.channels; d->frames = d->wav.totalPCMFrameCount; } }
    else if (!memcmp(m, "fLaC", 4) || !_wcsicmp(e, L".flac")) { if ((d->flac = drflac_open(rd, flsk, fltl, d, 0))) { d->kind = 2; d->rate = d->flac->sampleRate; d->ch = d->flac->channels; d->frames = d->flac->totalPCMFrameCount; } }
    else if (!memcmp(m, "ID3", 3) || (m[0] == 0xFF && (m[1]&0xE0) == 0xE0 && (m[1]&6) != 0) || !_wcsicmp(e, L".mp3")) { if (drmp3_init(&d->mp3, rd, mp3sk, mp3tl, 0, d, 0)) { d->kind = 1; d->rate = d->mp3.sampleRate; d->ch = d->mp3.channels; d->frames = d->mp3.totalPCMFrameCount == (drmp3_uint64)-1 ? 0 : d->mp3.totalPCMFrameCount; } }
    if (!d->kind && mf_open(d, path)) d->kind = 5;
    if (!d->kind || !d->rate || d->ch < 1 || d->ch > 8) { dec_close(d); return 0; } return d;
}
static int dec_read(Dec *d, float *o, int n) { switch (d->kind) { case 1: return (int)drmp3_read_pcm_frames_f32(&d->mp3, n, o); case 2: return (int)drflac_read_pcm_frames_f32(d->flac, n, o); case 3: return (int)drwav_read_pcm_frames_f32(&d->wav, n, o);
        case 4: return stb_vorbis_get_samples_float_interleaved(d->ogg, d->ch, o, n*d->ch); case 5: return mf_read(d, o, n); } return 0; }
static void dec_seek(Dec *d, u64 fr) { switch (d->kind) {
        case 1: if (!d->seek && fr) { // one quick pass over the frame headers, then every seek is exact and instant
                drmp3_seek_to_pcm_frame(&d->mp3, 0); drmp3_uint32 n = 128;   // start at 0, or the pass decodes its way back to here twice
                d->seek = malloc(n*sizeof *d->seek); if (drmp3_calculate_seek_points(&d->mp3, &n, d->seek)) drmp3_bind_seek_table(&d->mp3, n, d->seek); }
            drmp3_seek_to_pcm_frame(&d->mp3, fr); break;
        case 2: drflac_seek_to_pcm_frame(d->flac, fr); break; case 3: drwav_seek_to_pcm_frame(&d->wav, fr); break;
        case 4: if (fr) stb_vorbis_seek(d->ogg, (unsigned)MIN2(fr, d->frames ? d->frames-1 : fr)); else stb_vorbis_seek_start(d->ogg); break;
        case 5: { PROPVARIANT v; memset(&v, 0, sizeof v); v.vt = VT_I8; v.hVal.QuadPart = (LONGLONG)(fr*10000000/d->rate); if (d->mb) { IMFMediaBuffer_Unlock(d->mb); IMFMediaBuffer_Release(d->mb); d->mb = 0; } d->mleft = 0; d->mend = FALSE; d->mskip = fr; IMFSourceReader_SetCurrentPosition(d->mf, &GUID_NULL, &v); } } }

// ---- shared with the window thread
static CRITICAL_SECTION lk; static HANDLE ev, th; static HWND wnd;
enum { C_PLAY = 1, C_STOP = 2, C_PAUSE = 4, C_SEEK = 8, C_NEXT = 16, C_VOL = 32, C_DEV = 64, C_QUIT = 128 };
static struct { u32 f; WCHAR *path, *next; i64 start, seek; u32 serial, nserial; BOOL paused; float vol; } Q;
static struct { BOOL playing, active; i64 pos, at, dur; u32 serial; } ST;
// ---- device
static IMMDeviceEnumerator *en; static IAudioClient *ac; static IAudioRenderClient *rc; static IAudioClock *ck; static IAudioStreamVolume *sv; static UINT32 bufN; static UINT64 ckF; static u32 devRate;
static HRESULT WINAPI nq(IMMNotificationClient *t, REFIID i, void **o) { if (IsEqualIID(i, &IID_IUnknown) || IsEqualIID(i, &xIID_IMMNotificationClient)) { *o = t; return S_OK; } *o = 0; return E_NOINTERFACE; }
static ULONG WINAPI nar(IMMNotificationClient *t) { (void)t; return 1; }
static HRESULT WINAPI ns(IMMNotificationClient *t, LPCWSTR i, DWORD s) { (void)t; (void)i; (void)s; return S_OK; }
static HRESULT WINAPI n1(IMMNotificationClient *t, LPCWSTR i) { (void)t; (void)i; return S_OK; }
static void post(u32 f) { EnterCriticalSection(&lk); Q.f |= f; LeaveCriticalSection(&lk); SetEvent(ev); }
static HRESULT WINAPI nd(IMMNotificationClient *t, EDataFlow f, ERole r, LPCWSTR i) { (void)t; (void)i; if (f == eRender && r == eMultimedia) post(C_DEV); return S_OK; }
static HRESULT WINAPI np(IMMNotificationClient *t, LPCWSTR i, const PROPERTYKEY k) { (void)t; (void)i; (void)k; return S_OK; }
static IMMNotificationClientVtbl nv = { nq, nar, nar, ns, n1, n1, nd, np }; static IMMNotificationClient nc = { &nv };

static void dev_close(void) { if (sv) IAudioStreamVolume_Release(sv); if (ck) IAudioClock_Release(ck); if (rc) IAudioRenderClient_Release(rc); if (ac) { IAudioClient_Stop(ac); IAudioClient_Release(ac); } sv = 0; ck = 0; rc = 0; ac = 0; }
static void dev_vol(void) { if (sv) { float v[2] = { Q.vol, Q.vol }; IAudioStreamVolume_SetAllVolumes(sv, 2, v); } }
static BOOL dev_open(u32 rate) {
    if (ac && devRate == rate) return TRUE; dev_close(); IMMDevice *d = 0;
    if (!en) { if (FAILED(CoCreateInstance(&xCLSID_MMDeviceEnumerator, 0, CLSCTX_ALL, &xIID_IMMDeviceEnumerator, (void**)&en))) return FALSE; IMMDeviceEnumerator_RegisterEndpointNotificationCallback(en, &nc); }
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eMultimedia, &d))) return FALSE;
    HRESULT h = IMMDevice_Activate(d, &xIID_IAudioClient, CLSCTX_ALL, 0, (void**)&ac); IMMDevice_Release(d); if (FAILED(h)) { ac = 0; return FALSE; }
    WAVEFORMATEX wf = { WAVE_FORMAT_IEEE_FLOAT, 2, rate, rate*8, 8, 32, 0 };
    h = IAudioClient_Initialize(ac, AUDCLNT_SHAREMODE_SHARED, 0x80000000|0x08000000 /* let Windows convert the rate, with its good resampler */, BUF_MS*10000, 0, &wf, 0);
    if (FAILED(h) || FAILED(IAudioClient_GetBufferSize(ac, &bufN)) || FAILED(IAudioClient_GetService(ac, &xIID_IAudioRenderClient, (void**)&rc)) || FAILED(IAudioClient_GetService(ac, &xIID_IAudioClock, (void**)&ck))) { dev_close(); return FALSE; }
    IAudioClient_GetService(ac, &xIID_IAudioStreamVolume, (void**)&sv); IAudioClock_GetFrequency(ck, &ckF); devRate = rate; dev_vol(); return TRUE;
}
// ---- equalizer: six gentle filters, only computed when it is on
static const float EF[6] = { 60, 160, 420, 1100, 3200, 9500 };
static struct { float b0,b1,b2,a1,a2, z[2][2]; BOOL on; } bq[6]; static float preamp = 1; static volatile LONG eqDirty = 1;
void audio_eq(void) { InterlockedExchange(&eqDirty, 1); }
static void eq_calc(u32 rate) { int top = 0; for (int i = 0; i < 6; i++) { float g = S.eq[i]/10.0f; bq[i].on = S.eqOn && S.eq[i]; if (bq[i].on) top = MAX2(top, S.eq[i]);
        float A0 = powf(10, g/40), w = 6.2831853f*EF[i]/rate, sn = sinf(w), cs_ = cosf(w), a0; if (w > 3) { bq[i].on = FALSE; continue; }
        if (i == 0 || i == 5) { float al = sn/2*sqrtf(2.0f), sq = 2*sqrtf(A0)*al, k = i ? -1.0f : 1.0f; a0 = (A0+1)+k*(A0-1)*cs_+sq;      // shelves at the ends
            bq[i].b0 = A0*((A0+1)-k*(A0-1)*cs_+sq)/a0; bq[i].b1 = k*2*A0*((A0-1)-k*(A0+1)*cs_)/a0; bq[i].b2 = A0*((A0+1)-k*(A0-1)*cs_-sq)/a0; bq[i].a1 = -k*2*((A0-1)+k*(A0+1)*cs_)/a0; bq[i].a2 = ((A0+1)+k*(A0-1)*cs_-sq)/a0; }
        else { float al = sn/(2*0.9f); a0 = 1+al/A0; bq[i].b0 = (1+al*A0)/a0; bq[i].b1 = bq[i].a1 = -2*cs_/a0; bq[i].b2 = (1-al*A0)/a0; bq[i].a2 = (1-al/A0)/a0; } }
    preamp = powf(10, -top/200.0f); }
static void eq_run(float *s, int n) { if (!S.eqOn) return; for (int i = 0; i < n*2; i++) s[i] *= preamp;
    for (int b = 0; b < 6; b++) if (bq[b].on) for (int c = 0; c < 2; c++) { float z0 = bq[b].z[c][0], z1 = bq[b].z[c][1]; for (int i = c; i < n*2; i += 2) { float x = s[i], y = bq[b].b0*x+z0; z0 = bq[b].b1*x-bq[b].a1*y+z1; z1 = bq[b].b2*x-bq[b].a2*y; s[i] = y; } bq[b].z[c][0] = z0+1e-20f; bq[b].z[c][1] = z1; } }
// ---- the playback thread
static Dec *cur; static u64 written, songAt, base; static BOOL paused, eof, reopened; static u32 serial; static float tmp[CHUNK*8];
static struct { BOOL on; u64 at; u32 serial; i64 dur; } bd;                // where the next song starts inside the stream
static i64 dec_dur(Dec *d) { return d ? (i64)(d->frames*1000/d->rate) : 0; }
static u64 played(void) { UINT64 p = 0; if (!ac) return 0; IAudioClock_GetPosition(ck, &p, 0); u64 fr = ckF ? (u64)((double)p/ckF*devRate) : 0; return MIN2(fr, written); }
static void publish(void) {
    i64 pos = -1; BOOL turned = FALSE;
    if (ac && cur) { u64 fr = played();
        if (bd.on && fr >= bd.at) { serial = bd.serial; songAt = bd.at; base = 0; bd.on = FALSE; turned = TRUE; }
        pos = (i64)((base+(fr > songAt ? fr-songAt : 0))*1000/devRate); }
    EnterCriticalSection(&lk); if (pos >= 0) { ST.pos = pos; ST.at = now_ms(); } ST.playing = cur && !paused; ST.active = cur != 0; if (turned) { ST.serial = serial; ST.dur = bd.dur; } LeaveCriticalSection(&lk);
    if (turned) PostMessageW(wnd, WM_TRACKCHANGED, serial, 0);
}
static void to_stereo(Dec *d, const float *in, float *o, int n) {
    int c = d->ch; if (c == 2) memcpy(o, in, (size_t)n*8);
    else if (c == 1) for (int i = 0; i < n; i++) o[i*2] = o[i*2+1] = in[i];
    else for (int i = 0; i < n; i++, in += c) { float l = in[0], r = in[1], m = c > 2 ? in[2]*0.7f : 0, sl = c > 4 ? in[4]*0.5f : 0, sr = c > 5 ? in[5]*0.5f : 0; o[i*2] = (l+m+sl)*0.6f; o[i*2+1] = (r+m+sr)*0.6f; }
}
static BOOL roll(void) {                                        // current song is fully decoded: open the next one if there is one
    WCHAR *p; u32 ns_; EnterCriticalSection(&lk); p = Q.next; Q.next = 0; ns_ = Q.nserial; LeaveCriticalSection(&lk); if (!p) return FALSE;
    Dec *d = dec_open(p); free(p);
    if (!d) { PostMessageW(wnd, WM_BADFILE, ns_, 1); return FALSE; }
    if (d->rate != devRate) { // different sample rate: let the old song finish first
        while (ac) { UINT32 pad = 0; if (FAILED(IAudioClient_GetCurrentPadding(ac, &pad)) || !pad || Q.f) break; publish(); Sleep(10); }
        if (Q.f) { dec_close(d); return FALSE; }
        if (!dev_open(d->rate)) { dec_close(d); return FALSE; } written = 0; reopened = TRUE; InterlockedExchange(&eqDirty, 1); }
    dec_close(cur); cur = d; bd.on = TRUE; bd.at = written; bd.serial = ns_; bd.dur = dec_dur(d); return TRUE;
}
static HRESULT fill(void) {
    UINT32 pad = 0; HRESULT h = IAudioClient_GetCurrentPadding(ac, &pad); if (FAILED(h)) return h; int room = bufN-pad;
    if (InterlockedExchange(&eqDirty, 0)) eq_calc(devRate);
    while (room > 0 && !eof) {
        int n = MIN2(room, CHUNK), got = dec_read(cur, tmp, n);
        if (got <= 0) { if (bd.on || !roll()) { if (bd.on) break; eof = TRUE; } else if (reopened) { room = bufN; if (InterlockedExchange(&eqDirty, 0)) eq_calc(devRate); } continue; }
        BYTE *b; h = IAudioRenderClient_GetBuffer(rc, got, &b); if (FAILED(h)) return h;
        to_stereo(cur, tmp, (float*)b, got); eq_run((float*)b, got); h = IAudioRenderClient_ReleaseBuffer(rc, got, 0); if (FAILED(h)) return h;
        written += got; room -= got; }
    if (reopened) { reopened = FALSE; IAudioClient_Start(ac); }
    return S_OK;
}
static void restart_at(i64 ms) { if (ac) { IAudioClient_Stop(ac); IAudioClient_Reset(ac); } u64 fr = (u64)(MAX2(ms,0))*cur->rate/1000; if (cur->frames && fr >= cur->frames) fr = cur->frames ? cur->frames-1 : 0; dec_seek(cur, fr); base = fr; written = songAt = 0; eof = FALSE; bd.on = FALSE; memset(&bq[0].z, 0, sizeof bq[0].z); for (int i = 0; i < 6; i++) memset(bq[i].z, 0, sizeof bq[i].z); }
static DWORD WINAPI run(void *u) { (void)u; CoInitializeEx(0, COINIT_MULTITHREADED); int devFail = 0;
    for (;;) {
        BOOL busy = cur && !paused; WaitForSingleObject(ev, busy ? (devFail ? 500 : WAKE_MS) : INFINITE);
        EnterCriticalSection(&lk); u32 f = Q.f; Q.f = 0; WCHAR *path = Q.path; if (f&C_PLAY) Q.path = 0; i64 start = Q.start, seek = Q.seek; u32 ser = Q.serial; BOOL qp = Q.paused; LeaveCriticalSection(&lk);
        if (f&C_QUIT) break;
        if (f&C_STOP) { if (ac) { IAudioClient_Stop(ac); IAudioClient_Reset(ac); } dec_close(cur); cur = 0; bd.on = FALSE; publish(); }
        if (f&C_PLAY) {
            if (ac) { IAudioClient_Stop(ac); IAudioClient_Reset(ac); } dec_close(cur); bd.on = FALSE; cur = dec_open(path); free(path); paused = qp; serial = ser; devFail = 0;
            if (!cur) { publish(); PostMessageW(wnd, WM_BADFILE, ser, 0); }
            else { InterlockedExchange(&eqDirty, 1); if (!dev_open(cur->rate)) devFail = 1; restart_at(start);
                EnterCriticalSection(&lk); ST.serial = ser; ST.dur = dec_dur(cur); ST.pos = start; ST.at = now_ms(); LeaveCriticalSection(&lk);
                if (ac && !paused) { fill(); IAudioClient_Start(ac); } publish(); }
        }
        if ((f&C_PAUSE) && cur && qp != paused) { paused = qp; if (ac) { if (paused) IAudioClient_Stop(ac); else { fill(); IAudioClient_Start(ac); } } publish(); }
        if ((f&C_SEEK) && cur) { if (bd.on) { /* already rolled into the next song's data: that song is the one we hold */ serial = bd.serial; EnterCriticalSection(&lk); ST.serial = serial; ST.dur = bd.dur; LeaveCriticalSection(&lk); PostMessageW(wnd, WM_TRACKCHANGED, serial, 0); seek = 0; }
            restart_at(seek); EnterCriticalSection(&lk); ST.pos = seek; ST.at = now_ms(); LeaveCriticalSection(&lk); if (ac && !paused) { fill(); IAudioClient_Start(ac); } publish(); }
        if (f&C_VOL) dev_vol();
        if ((f&C_DEV) && !cur) dev_close();
        if (cur && ((f&C_DEV) || (devFail && !paused))) { // headphones plugged in or out: carry on from the same spot on the new device
            i64 at; EnterCriticalSection(&lk); at = ST.pos; LeaveCriticalSection(&lk); u32 r = cur->rate; dev_close(); if (bd.on) { bd.on = FALSE; serial = bd.serial; at = 0; PostMessageW(wnd, WM_TRACKCHANGED, serial, 0); }
            if (dev_open(r)) { devFail = 0; InterlockedExchange(&eqDirty, 1); restart_at(at); if (!paused) { fill(); IAudioClient_Start(ac); } } else devFail = 1; publish(); continue; }
        if (cur && !paused && ac) {
            if (FAILED(fill())) { devFail = 1; publish(); dev_close(); continue; }
            publish();
            if (eof) { UINT32 pad = 0; IAudioClient_GetCurrentPadding(ac, &pad); if (!pad) { IAudioClient_Stop(ac); IAudioClient_Reset(ac); dec_close(cur); cur = 0; u32 s = serial; publish(); PostMessageW(wnd, WM_ENDED, s, 0); } }
        }
    }
    dec_close(cur); cur = 0; dev_close(); if (en) { IMMDeviceEnumerator_UnregisterEndpointNotificationCallback(en, &nc); IMMDeviceEnumerator_Release(en); } CoUninitialize(); return 0; }

BOOL audio_init(HWND w) { wnd = w; InitializeCriticalSection(&lk); ev = CreateEventW(0, 0, 0, 0); Q.vol = 1; th = CreateThread(0, 256<<10, run, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0); return th != 0; }
void audio_quit(void) { post(C_QUIT); WaitForSingleObject(th, 2000); }
void audio_play(const WCHAR *path, i64 start, u32 ser, BOOL p) { EnterCriticalSection(&lk); free(Q.path); Q.path = _wcsdup(path); free(Q.next); Q.next = 0; Q.start = start; Q.serial = ser; Q.paused = p; Q.f = (Q.f|C_PLAY)&~(C_SEEK|C_STOP); ST.serial = ser; ST.pos = start; ST.at = now_ms(); ST.active = TRUE; ST.playing = !p; LeaveCriticalSection(&lk); SetEvent(ev); }
void audio_next(const WCHAR *path, u32 ser) { EnterCriticalSection(&lk); free(Q.next); Q.next = path ? _wcsdup(path) : 0; Q.nserial = ser; LeaveCriticalSection(&lk); }
void audio_pause(BOOL p) { EnterCriticalSection(&lk); i64 n = now_ms(); if (ST.playing) ST.pos += n-ST.at; ST.at = n; ST.playing = !p && ST.active; Q.paused = p; LeaveCriticalSection(&lk); post(C_PAUSE); }
void audio_stop(void) { EnterCriticalSection(&lk); ST.active = ST.playing = FALSE; LeaveCriticalSection(&lk); post(C_STOP); }
void audio_seek(i64 ms) { EnterCriticalSection(&lk); Q.seek = ms; ST.pos = ms; ST.at = now_ms(); LeaveCriticalSection(&lk); post(C_SEEK); }
void audio_volume(float v) { Q.vol = v; post(C_VOL); }
void audio_state(AudioState *s) { EnterCriticalSection(&lk); s->playing = ST.playing; s->active = ST.active; s->dur = ST.dur; s->serial = ST.serial; i64 p = ST.pos; if (ST.playing) p += MIN2(now_ms()-ST.at, WAKE_MS*3); if (ST.dur && p > ST.dur) p = ST.dur; s->pos = p; LeaveCriticalSection(&lk); }
