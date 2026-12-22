// NSMBW-3DS - background music: the course's DSP-ADPCM stream played by the
// 3DS DSP (same codec as the Wii). Tracks are loaded from romfs
// (tools/mkmusic.py --romfs). Left and right are two mono ADPCM channels
// started together; each plays the intro once, then loops from the loop point.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <3ds.h>
#include "audio.h"
#include "gamefiles.h"

typedef struct {
	char magic[4];
	u32 rate, samples, loop_start, loop_byte, bytes;   // bytes per channel
} MusHeader;

typedef struct {
	s16 coefs[16];
	u16 start_ps, loop_ps;
	s16 h1, h2;
} MusChannel;

static float g_vol[2] = { 1.0f, 1.0f };   // music, sounds
static bool g_ok;
static int g_id = -1;            // track in memory
static bool g_playing;
static MusHeader g_hd;
static u8 *g_data[2];
static ndspWaveBuf g_buf[2][2];
static ndspAdpcmData g_start[2], g_loop[2];

static void free_track(void)
{
	for (int ch = 0; ch < 2; ch++) {
		ndspChnWaveBufClear(ch);
		if (g_data[ch])
			linearFree(g_data[ch]);
		g_data[ch] = NULL;
	}
	g_id = -1;
	g_playing = false;
}

static bool load_track(int id)
{
	char path[48];
	snprintf(path, sizeof path, "romfs:/music/%d.mus", id);
	FILE *f = data_fopen(path);
	if (!f)
		return false;
	MusChannel mc[2];
	bool ok = fread(&g_hd, sizeof g_hd, 1, f) == 1 && memcmp(g_hd.magic, "MUS1", 4) == 0 &&
	          fread(mc, sizeof mc, 1, f) == 1 && g_hd.bytes > 0;
	for (int ch = 0; ok && ch < 2; ch++) {
		g_data[ch] = linearAlloc(g_hd.bytes);
		ok = g_data[ch] && fread(g_data[ch], 1, g_hd.bytes, f) == g_hd.bytes;
		if (ok)
			DSP_FlushDataCache(g_data[ch], g_hd.bytes);
	}
	fclose(f);
	if (!ok) {
		free_track();
		return false;
	}
	for (int ch = 0; ch < 2; ch++) {
		ndspChnReset(ch);
		ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
		ndspChnSetRate(ch, (float)g_hd.rate);
		ndspChnSetFormat(ch, NDSP_FORMAT_ADPCM);
		ndspChnSetAdpcmCoefs(ch, (u16 *)mc[ch].coefs);
		float mix[12] = {0};
		mix[ch] = g_vol[0];   // channel 0 left, 1 right
		ndspChnSetMix(ch, mix);
		g_start[ch] = (ndspAdpcmData){ .index = mc[ch].start_ps };
		g_loop[ch] = (ndspAdpcmData){ .index = mc[ch].loop_ps,
		                              .history0 = mc[ch].h1, .history1 = mc[ch].h2 };
		memset(g_buf[ch], 0, sizeof g_buf[ch]);
		int n = 0;
		if (g_hd.loop_start > 0) {
			g_buf[ch][n].data_adpcm = g_data[ch];
			g_buf[ch][n].nsamples = g_hd.loop_start;
			g_buf[ch][n].adpcm_data = &g_start[ch];
			n++;
		}
		g_buf[ch][n].data_adpcm = g_data[ch] + g_hd.loop_byte;
		g_buf[ch][n].nsamples = g_hd.samples - g_hd.loop_start;
		g_buf[ch][n].adpcm_data = g_hd.loop_start > 0 ? &g_loop[ch] : &g_start[ch];
		g_buf[ch][n].looping = true;
	}
	g_id = id;
	return true;
}

// ---------------------------------------------------------------- effects

#define SFX_CH0 2          // channels 0-1 are the music
#define SFX_CHANNELS 6

static const char *const sfx_files[SFX_COUNT] = {
#define X(id, name) name,
	SFX_LIST(X)
#undef X
};
static s16 *g_sfx[SFX_COUNT];
static u32 g_sfx_len[SFX_COUNT];
static float g_sfx_rate[SFX_COUNT];
static ndspWaveBuf g_sfx_buf[SFX_CHANNELS];
static int g_sfx_next;

static void load_sfx(void)
{
	for (int i = 0; i < SFX_COUNT; i++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/sfx/%s.pcm", sfx_files[i]);
		FILE *f = data_fopen(path);
		if (!f)
			continue;
		char magic[4];
		float rate;
		u32 n;
		if (fread(magic, 4, 1, f) == 1 && memcmp(magic, "PCM1", 4) == 0 &&
		    fread(&rate, 4, 1, f) == 1 && fread(&n, 4, 1, f) == 1 && n > 0 && n < 400000) {
			g_sfx[i] = linearAlloc(n * 2);
			if (g_sfx[i] && fread(g_sfx[i], 2, n, f) == n) {
				DSP_FlushDataCache(g_sfx[i], n * 2);
				g_sfx_len[i] = n;
				g_sfx_rate[i] = rate;
			} else if (g_sfx[i]) {
				linearFree(g_sfx[i]);
				g_sfx[i] = NULL;
			}
		}
		fclose(f);
	}
	for (int c = 0; c < SFX_CHANNELS; c++) {
		int ch = SFX_CH0 + c;
		ndspChnReset(ch);
		ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
		ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
		float mix[12] = {0};
		mix[0] = mix[1] = 0.9f * g_vol[1];
		ndspChnSetMix(ch, mix);
	}
}

void audio_sfx(int id)
{
	if (!g_ok || id < 0 || id >= SFX_COUNT || !g_sfx[id])
		return;
	int c = g_sfx_next;
	g_sfx_next = (g_sfx_next + 1) % SFX_CHANNELS;
	int ch = SFX_CH0 + c;
	ndspChnWaveBufClear(ch);
	ndspChnSetRate(ch, g_sfx_rate[id]);
	ndspWaveBuf *b = &g_sfx_buf[c];
	memset(b, 0, sizeof *b);
	b->data_pcm16 = g_sfx[id];
	b->nsamples = g_sfx_len[id];
	b->looping = false;
	ndspChnWaveBufAdd(ch, b);
}

void audio_sfx_stop(int id)
{
	if (!g_ok || id < 0 || id >= SFX_COUNT || !g_sfx[id])
		return;
	for (int c = 0; c < SFX_CHANNELS; c++)
		if (g_sfx_buf[c].data_pcm16 == g_sfx[id])
			ndspChnWaveBufClear(SFX_CH0 + c);
}

void audio_init(void)
{
	g_ok = R_SUCCEEDED(ndspInit());
	if (!g_ok)
		return;   // no DSP firmware dumped: run silently
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspSetMasterVol(0.8f);
	load_sfx();
}

void audio_play_music(int id, bool restart)
{
	if (!g_ok)
		return;
	if (id == g_id && g_playing && !restart)
		return;
	if (id != g_id) {
		free_track();
		if (id <= 0 || !load_track(id))
			return;
	}
	for (int ch = 0; ch < 2; ch++) {
		ndspChnWaveBufClear(ch);
		g_start[ch].history0 = g_start[ch].history1 = 0;
		int n = g_hd.loop_start > 0 ? 2 : 1;
		for (int i = 0; i < n; i++) {
			g_buf[ch][i].status = NDSP_WBUF_FREE;
			ndspChnWaveBufAdd(ch, &g_buf[ch][i]);
		}
	}
	g_playing = true;
}

void audio_free_music(void)
{
	if (g_ok)
		free_track();
}

void audio_stop_music(void)
{
	if (!g_ok)
		return;
	ndspChnWaveBufClear(0);
	ndspChnWaveBufClear(1);
	g_playing = false;
}

void audio_volume(int music, int sound)
{
	g_vol[0] = (float)music / 10.0f;
	g_vol[1] = (float)sound / 10.0f;
	if (!g_ok)
		return;
	for (int ch = 0; ch < SFX_CH0 + SFX_CHANNELS; ch++) {
		float mix[12] = {0};
		if (ch < SFX_CH0)
			mix[ch] = g_vol[0];
		else
			mix[0] = mix[1] = 0.9f * g_vol[1];
		ndspChnSetMix(ch, mix);
	}
}

bool audio_ok(void)
{
	return g_ok;
}

void audio_exit(void)
{
	if (!g_ok)
		return;
	free_track();
	for (int i = 0; i < SFX_COUNT; i++)
		if (g_sfx[i])
			linearFree(g_sfx[i]);
	ndspExit();
}
