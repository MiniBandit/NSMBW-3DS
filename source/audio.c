// NSMBW-3DS - background music: the course's DSP-ADPCM stream played by the
// 3DS DSP (same codec as the Wii). Tracks are loaded from romfs
// (tools/mkmusic.py --romfs). Left and right are two mono ADPCM channels
// started together; each plays the intro once, then loops from the loop point.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <3ds.h>
#include "audio.h"
#include "demo.h"
#include "gamefiles.h"

typedef struct {
	char magic[4];
	u32 rate, samples, loop_start, loop_byte, bytes;   // bytes per channel
	u32 loops;                                         // starts again at loop_start?
	float volume;                                      // how loud the game plays it, 0 to 1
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

// A track starts with its first seconds in memory; the rest follows, a piece a picture.
#define FIRST_PART (128 * 1024)      // of each channel: about 7 seconds
#define NEXT_PART  (48 * 1024)
static FILE *g_rest;
static long g_rest_base;
static u32 g_have[2];

static bool read_part(int ch, u32 n)
{
	if (n > g_hd.bytes - g_have[ch])
		n = g_hd.bytes - g_have[ch];
	u8 *to = g_data[ch] + g_have[ch];
	if (fseek(g_rest, g_rest_base + (long)(ch * g_hd.bytes + g_have[ch]), SEEK_SET) || vault_read(g_rest, to, n) != n)
		return false;
	DSP_FlushDataCache(to, n);
	g_have[ch] += n;
	return true;
}

void audio_update(void)
{
	if (!g_rest)
		return;
	int ch = g_have[1] < g_have[0];
	if (g_have[ch] >= g_hd.bytes || !read_part(ch, NEXT_PART)) {
		fclose(g_rest);
		g_rest = NULL;
	}
}

static void free_track(void)
{
	if (g_rest)
		fclose(g_rest);
	g_rest = NULL;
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
	bool ok = fread(&g_hd, sizeof g_hd, 1, f) == 1 && memcmp(g_hd.magic, "MUS2", 4) == 0 &&
	          fread(mc, sizeof mc, 1, f) == 1 && g_hd.bytes > 0;
	for (int ch = 0; ok && ch < 2; ch++) {
		g_data[ch] = linearAlloc(g_hd.bytes);
		ok = g_data[ch] != NULL;
		if (ok) {                // silent, should the music ever overtake the loading
			memset(g_data[ch], 0, g_hd.bytes);
			DSP_FlushDataCache(g_data[ch], g_hd.bytes);
		}
	}
	g_rest = f;
	g_rest_base = ftell(f);
	g_have[0] = g_have[1] = 0;
	ok = ok && read_part(0, FIRST_PART) && read_part(1, FIRST_PART);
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
		mix[ch] = g_vol[0] * g_hd.volume;   // channel 0 left, 1 right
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
		g_buf[ch][n].looping = g_hd.loops != 0;
	}
	g_id = id;
	return true;
}

// ---------------------------------------------------------------- effects

#define SFX_CH0 2          // channels 0-1 are the music
#define SFX_CHANNELS 14

static const char *const sfx_files[SFX_COUNT] = {
#define X(id, name) name,
	SFX_LIST(X)
#undef X
};
static s16 *g_sfx[SFX_COUNT];
static u32 g_sfx_len[SFX_COUNT];
static float g_sfx_rate[SFX_COUNT];
static bool g_sfx_tried[SFX_COUNT];
static ndspWaveBuf g_sfx_buf[SFX_CHANNELS];
static int g_sfx_next;

static s16 *load_pcm(const char *path, u32 *len, float *rate)
{
	FILE *f = data_fopen(path);
	if (!f)
		return NULL;
	char magic[4];
	u32 n;
	s16 *pcm = NULL;
	if (fread(magic, 4, 1, f) == 1 && memcmp(magic, "PCM1", 4) == 0 &&
	    fread(rate, 4, 1, f) == 1 && fread(&n, 4, 1, f) == 1 && n > 0 && n < 1000000) {
		pcm = linearAlloc(n * 2);
		if (pcm && vault_read(f, pcm, n * 2) == n * 2) {
			DSP_FlushDataCache(pcm, n * 2);
			*len = n;
		} else if (pcm) {
			linearFree(pcm);
			pcm = NULL;
		}
	}
	fclose(f);
	return pcm;
}

static void load_range(int first, int last)
{
	for (int i = first; i <= last; i++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/sfx/%s.pcm", sfx_files[i]);
		if (!g_sfx[i] && !g_sfx_tried[i]) {
			g_sfx[i] = load_pcm(path, &g_sfx_len[i], &g_sfx_rate[i]);
			g_sfx_tried[i] = true;
		}
	}
}

// The big ones that only some courses or some of his forms need
static bool seldom(int id)
{
	return id >= SFX_BOSSES || (id >= SFX_PROP_UP && id <= SFX_PENGUIN_SWIM) || id == SFX_ICE_THAW ||
	       id == SFX_CHANGE_MINI || id == SFX_CHANGE_PROP || id == SFX_CHANGE_PENGUIN || id == SFX_HAMMER ||
	       id == SFX_BOOMERANG || id == SFX_MECHA_UP || id == SFX_FUSE || id == SFX_BOMB || id == SFX_BONES_BACK;
}

void audio_need(int first, int last)
{
	if (g_ok)
		load_range(first, last);
}

void audio_drop(int first, int last)
{
	for (int i = first; g_ok && i <= last; i++) {
		bool on = false;
		for (int c = 0; c < SFX_CHANNELS; c++)
			on |= g_sfx[i] && g_sfx_buf[c].data_pcm16 == g_sfx[i] && g_sfx_buf[c].status != NDSP_WBUF_FREE && g_sfx_buf[c].status != NDSP_WBUF_DONE;
		if (g_sfx[i] && !on) {
			linearFree(g_sfx[i]);
			g_sfx[i] = NULL;
		}
		if (!g_sfx[i])
			g_sfx_tried[i] = false;
	}
}

void audio_new_area(void)
{
	for (int i = 0; i < SFX_COUNT; i++)
		if (seldom(i))
			audio_drop(i, i);
}

static void load_sfx(void)
{
	for (int i = 0; i < SFX_BOSSES; i++)
		if (!seldom(i))
			load_range(i, i);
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

static int play_pcm(s16 *pcm, u32 len, float rate)
{
	int c = g_sfx_next;
	for (int k = 0; k < SFX_CHANNELS; k++) {       // a channel that is free, else the oldest
		int i = (g_sfx_next + k) % SFX_CHANNELS;
		if (g_sfx_buf[i].status == NDSP_WBUF_FREE || g_sfx_buf[i].status == NDSP_WBUF_DONE) {
			c = i;
			break;
		}
	}
	g_sfx_next = (c + 1) % SFX_CHANNELS;
	int ch = SFX_CH0 + c;
	ndspChnWaveBufClear(ch);
	ndspChnSetRate(ch, rate);
	ndspWaveBuf *b = &g_sfx_buf[c];
	memset(b, 0, sizeof *b);
	b->data_pcm16 = pcm;
	b->nsamples = len;
	b->looping = false;
	ndspChnWaveBufAdd(ch, b);
	return c;
}

void audio_sfx(int id)
{
	if (g_ok && id >= 0 && id < SFX_COUNT && !g_sfx[id])
		load_range(id, id);           // nobody asked for it in time
	if (((id >= SFX_STOMP_1 && id <= SFX_BONES) || id == SFX_PIPE_PLANT_DOWN || id == SFX_BOSS_HIT || id == SFX_BOSS_LAST ||
	     id == SFX_MECHA) && id < SFX_COUNT && !g_sfx[id])
		id = SFX_STOMP;               // game data built before there were these
	if (id >= SFX_SPRING_HIGH && id <= SFX_BLOCK_BOUNCE_HIGH && !g_sfx[id])
		id = SFX_SPRING;
	if (id >= 0 && id < SFX_COUNT)
		demo_log("sound %s%s", sfx_files[id], !g_ok ? ": no sound chip" : g_sfx[id] ? "" : ": not there");
	if (g_ok && id >= 0 && id < SFX_COUNT && g_sfx[id])
		play_pcm(g_sfx[id], g_sfx_len[id], g_sfx_rate[id]);
}

// The story scenes' sounds wait in ordinary memory. One that is played is copied to where
// the sound chip can read it, and the copy goes when its channel is done with it.
// f: still being read, `have` samples of it are there. len 0: there is none to be had.
typedef struct { int id; s16 *pcm; u32 len, have; float rate; FILE *f; } FilmSound;
static FilmSound g_film[AUDIO_FILM_MAX];
static int g_nfilm;
static s16 *g_copy[SFX_CHANNELS];

static void free_copies(bool all)
{
	for (int c = 0; c < SFX_CHANNELS; c++)
		if (g_copy[c] && (all || g_sfx_buf[c].data_pcm16 != g_copy[c] || g_sfx_buf[c].status == NDSP_WBUF_DONE)) {
			linearFree(g_copy[c]);
			g_copy[c] = NULL;
		}
}

static void film_drop(int i)
{
	if (g_film[i].f)
		fclose(g_film[i].f);
	free(g_film[i].pcm);
	g_film[i] = g_film[--g_nfilm];
}

// Where sound `id` is in g_film: opened now if it was not there. -1: no room.
static int film_find(int id)
{
	for (int i = 0; i < g_nfilm; i++)
		if (g_film[i].id == id)
			return i;
	if (!g_ok || g_nfilm == AUDIO_FILM_MAX)
		return -1;
	char path[64], magic[4];
	snprintf(path, sizeof path, "romfs:/film/%d.pcm", id);
	FilmSound s = { .id = id, .f = data_fopen(path) };
	if (s.f && (fread(magic, 4, 1, s.f) != 1 || memcmp(magic, "PCM1", 4) || fread(&s.rate, 4, 1, s.f) != 1 ||
	            fread(&s.len, 4, 1, s.f) != 1 || !s.len || s.len >= 1000000 || !(s.pcm = malloc(s.len * 2)))) {
		fclose(s.f);
		s.f = NULL;
	}
	if (!s.f)
		s.len = 0;
	g_film[g_nfilm] = s;
	return g_nfilm++;
}

// Read up to n more samples of it.
static void film_read(int i, u32 n)
{
	FilmSound *s = &g_film[i];
	if (!s->f)
		return;
	if (n > s->len - s->have)
		n = s->len - s->have;
	bool ok = vault_read(s->f, s->pcm + s->have, n * 2) == n * 2;
	s->have += n;
	if (ok && s->have < s->len)
		return;
	fclose(s->f);
	s->f = NULL;
	if (!ok)
		s->len = 0;
}

// Only these are needed from here on. A little of what is missing is read at every call.
void audio_film_need(const int *ids, int n)
{
	for (int i = g_nfilm - 1; i >= 0; i--) {
		bool used = false;
		for (int k = 0; k < n; k++)
			used |= ids[k] == g_film[i].id;
		if (!used)
			film_drop(i);
	}
	for (int k = 0; k < n; k++) {
		int i = film_find(ids[k]);
		if (i >= 0 && g_film[i].f) {
			film_read(i, 24 * 1024);
			return;
		}
	}
}

void audio_film_load(const int *ids, int n)
{
	audio_film_free();
	for (int k = 0; k < n; k++) {
		int i = film_find(ids[k]);
		if (i >= 0)
			film_read(i, g_film[i].len);
	}
}

void audio_film_play(int id)
{
	free_copies(false);
	int i = film_find(id);
	if (i < 0)
		return;
	const FilmSound *s = &g_film[i];
	film_read(i, s->len);                   // the rest of it, if its turn came too soon
	if (!s->len)
		return;
	s16 *pcm = linearAlloc(s->len * 2);
	if (!pcm)
		return;
	memcpy(pcm, s->pcm, s->len * 2);
	DSP_FlushDataCache(pcm, s->len * 2);
	int c = play_pcm(pcm, s->len, s->rate);
	if (g_copy[c])
		linearFree(g_copy[c]);
	g_copy[c] = pcm;
}

void audio_film_stop(void)
{
	bool any = false;
	for (int c = 0; c < SFX_CHANNELS; c++)
		any |= g_copy[c] != NULL;
	if (!any)
		return;
	for (int c = 0; c < SFX_CHANNELS; c++)
		ndspChnWaveBufClear(SFX_CH0 + c);
	svcSleepThread(10 * 1000 * 1000);        // the sound chip works a few ms ahead
	free_copies(true);
}

void audio_film_free(void)
{
	audio_film_stop();
	while (g_nfilm)
		film_drop(g_nfilm - 1);
}

void audio_sfx_while(int id, bool on)
{
	static bool was[SFX_COUNT];
	if (id < 0 || id >= SFX_COUNT || on == was[id])
		return;
	was[id] = on;
	if (on)
		audio_sfx(id);
	else
		audio_sfx_stop(id);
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
			mix[ch] = g_vol[0] * g_hd.volume;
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
