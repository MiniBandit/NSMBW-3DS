// NSMBW-3DS - background music: the course's DSP-ADPCM stream played by the
// 3DS DSP (same codec as the Wii). Left and right are two mono ADPCM
// channels started together. Each plays the intro once, then a looping
// buffer from the loop point.

#include <string.h>
#include <3ds.h>
#include "audio.h"
#include "music_meta.h"

extern const u8 music_l[];
extern const u8 music_r[];

static bool g_ok;
static u8 *g_data[2];
static ndspWaveBuf g_buf[2][2];
static ndspAdpcmData g_start[2], g_loop[2];

static void setup_channel(int ch, const u8 *src, u32 bytes, const short *coefs,
                          u16 start_ps, u16 loop_ps, s16 h1, s16 h2, float pan)
{
	g_data[ch] = linearAlloc(bytes);
	memcpy(g_data[ch], src, bytes);
	DSP_FlushDataCache(g_data[ch], bytes);

	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, (float)MUSIC_RATE);
	ndspChnSetFormat(ch, NDSP_FORMAT_ADPCM);
	ndspChnSetAdpcmCoefs(ch, (u16 *)coefs);
	float mix[12] = {0};
	mix[0] = pan <= 0 ? 1.0f : 1.0f - pan;   // left
	mix[1] = pan >= 0 ? 1.0f : 1.0f + pan;   // right
	ndspChnSetMix(ch, mix);

	g_start[ch] = (ndspAdpcmData){ .index = start_ps, .history0 = 0, .history1 = 0 };
	g_loop[ch] = (ndspAdpcmData){ .index = loop_ps, .history0 = h1, .history1 = h2 };

	memset(g_buf[ch], 0, sizeof g_buf[ch]);
	int n = 0;
	if (MUSIC_LOOP_START > 0) {
		g_buf[ch][n].data_adpcm = g_data[ch];
		g_buf[ch][n].nsamples = MUSIC_LOOP_START;
		g_buf[ch][n].adpcm_data = &g_start[ch];
		g_buf[ch][n].looping = false;
		n++;
	}
	g_buf[ch][n].data_adpcm = g_data[ch] + MUSIC_LOOP_BYTE;
	g_buf[ch][n].nsamples = MUSIC_SAMPLES - MUSIC_LOOP_START;
	g_buf[ch][n].adpcm_data = MUSIC_LOOP_START > 0 ? &g_loop[ch] : &g_start[ch];
	g_buf[ch][n].looping = true;
}

void audio_init(void)
{
	g_ok = R_SUCCEEDED(ndspInit());
	if (!g_ok)
		return;   // no DSP firmware dumped: run silently
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspSetMasterVol(0.8f);
	setup_channel(0, music_l, MUSIC_L_BYTES, music_coefs_l, MUSIC_L_START_PS,
	              MUSIC_L_LOOP_PS, MUSIC_L_LOOP_H1, MUSIC_L_LOOP_H2, -1.0f);
	setup_channel(1, music_r, MUSIC_R_BYTES, music_coefs_r, MUSIC_R_START_PS,
	              MUSIC_R_LOOP_PS, MUSIC_R_LOOP_H1, MUSIC_R_LOOP_H2, 1.0f);
}

void audio_play_music(void)
{
	if (!g_ok)
		return;
	for (int ch = 0; ch < 2; ch++) {
		ndspChnWaveBufClear(ch);
		// restart from the intro
		g_start[ch].history0 = g_start[ch].history1 = 0;
	}
	for (int ch = 0; ch < 2; ch++) {
		int n = MUSIC_LOOP_START > 0 ? 2 : 1;
		for (int i = 0; i < n; i++) {
			g_buf[ch][i].status = NDSP_WBUF_FREE;
			ndspChnWaveBufAdd(ch, &g_buf[ch][i]);
		}
	}
}

void audio_stop_music(void)
{
	if (!g_ok)
		return;
	ndspChnWaveBufClear(0);
	ndspChnWaveBufClear(1);
}

bool audio_ok(void)
{
	return g_ok;
}

void audio_exit(void)
{
	if (!g_ok)
		return;
	audio_stop_music();
	for (int ch = 0; ch < 2; ch++)
		if (g_data[ch])
			linearFree(g_data[ch]);
	ndspExit();
}
