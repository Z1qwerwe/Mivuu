#include "audio.h"
#ifdef MIVUU_RESIDENT
#include "boot.h"
#endif
#include "songs.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

enum { CH_LEFT, CH_RIGHT, CH_HOVER, CH_TICK, CH_OWN };

// Fest eingebaut: Homescreen und Einrichtung, im Format des Soundchips (DSP-ADPCM). Er dekodiert und wiederholt selbst, das
// kostet keine Rechenzeit: MP3 in Software hat den Old 3DS ausgebremst. Kopf: Rate, Werte je Kanal, dann je Kanal 32 Byte Koeffizienten und Daten.
static const struct { const char *name, *file; } songs[] = { { "Mivuu Home", "romfs:/Mivuu Home.dsp" }, { "Mivuu Hello", "romfs:/Mivuu Hello.dsp" } };

static bool ready;
static volatile bool quit, inSetup, paused, apply;
static volatile bool failed;       // die Musik liess sich nicht laden
static Thread thread;
static LightEvent wake;
static LightLock linear;           // linearAlloc ist nicht fuer mehrere Threads gedacht
static ndspWaveBuf musicBuf[2], hoverBuf, tickBuf;
static ndspAdpcmData musicStart[2];
static u8 *songMem;
static s16 *hoverMem, *tickMem;
static float musicVol = 0.7f;
static volatile int songValues, songRateNow; // der eingebauten Musik, fuer die Anzeige

static s16 homeCoef[16];

// Eigene Musik: ein Thread dekodiert ein paar Bloecke voraus, der Soundchip spielt sie ab.
#define OWN_BUFS 12
#define OWN_FRAMES 2048
static struct {
	Thread thread;
	LightEvent wake;
	LightLock lock;
	char path[300];
	volatile int want, now;        // Nummer des gewuenschten und des laufenden Songs, 0: keiner
	volatile bool ended, failed;
	volatile float seek, length, base; // base: Sekunde, mit der der erste Block nach dem Springen anfaengt
	volatile int rate;
	ndspWaveBuf buf[OWN_BUFS];
	u32 first[OWN_BUFS];           // Wert, mit dem der Block anfaengt, ab base gezaehlt
	s16 *mem;
} own;

void audioLock(bool on) { if (on) LightLock_Lock(&linear); else LightLock_Unlock(&linear); }

static void setVol(int ch, float v)
{
	float mix[12] = { ch == CH_RIGHT ? 0 : v, ch == CH_LEFT ? 0 : v };
	ndspChnSetMix(ch, mix);
}

static void dspFrame(void *arg) // zwischen zwei Bloecken des Soundchips: so starten und halten links und rechts genau zusammen
{
	if (!apply) return;
	apply = false;
	for (int c = 0; c < 2; c++) ndspChnSetPaused(CH_LEFT + c, paused || own.want);
	ndspChnSetPaused(CH_OWN, paused);
}

static char themePath[128];
static unsigned themeSerial;
void audioTheme(const char *dir)
{
    if (ready) audioLock(true);
    if (*dir) snprintf(themePath,sizeof themePath,"sdmc:/3ds/Mivuu/themes/%.63s/music.dsp",dir);
    else themePath[0]=0;
    __atomic_add_fetch(&themeSerial,1,__ATOMIC_RELEASE);
    if (ready) { audioLock(false); LightEvent_Signal(&wake); }
}

static bool songLoad(const char *path)
{
	u32 head[2];
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	setvbuf(f, NULL, _IONBF, 0);
	bool ok = fread(head, sizeof head, 1, f) == 1 && head[0] >= 8000 && head[0] <= 48000 && head[1] > 0 && head[1] < 8000000;
	const u32 bytes = ok ? (head[1] + 13) / 14 * 8 : 0;
	u16 coef[2][16];
	audioLock(true);
	songMem = ok ? linearAlloc(bytes * 2) : NULL;
	audioLock(false);
	ok = songMem != NULL;
	for (int c = 0; c < 2 && ok; c++) {
		ok = fread(coef[c], sizeof coef[c], 1, f) == 1;
		for (u32 at = 0; at < bytes && ok && !quit; at += 32 * 1024) { // in Haeppchen, damit andere auch an die SD-Karte kommen
			const u32 n = bytes - at < 32 * 1024 ? bytes - at : 32 * 1024;
			ok = fread(songMem + c * bytes + at, 1, n, f) == n;
			svcSleepThread(2000000);
		}
	}
	fclose(f);
	if (!ok || quit) return false;
	DSP_FlushDataCache(songMem, bytes * 2);
	for (int c = 0; c < 2; c++) {
		const int ch = CH_LEFT + c;
		ndspWaveBuf *b = &musicBuf[c];
		ndspChnWaveBufClear(ch);
		ndspChnReset(ch);
		ndspChnSetPaused(ch, true);
		ndspChnSetInterp(ch, NDSP_INTERP_POLYPHASE);
		ndspChnSetRate(ch, head[0]);
		ndspChnSetFormat(ch, NDSP_FORMAT_MONO_ADPCM);
		ndspChnSetAdpcmCoefs(ch, coef[c]);
		if (!c) memcpy(homeCoef, coef[c], sizeof homeCoef);
		setVol(ch, musicVol);
		memset(b, 0, sizeof *b);
		musicStart[c] = (ndspAdpcmData){ .index = songMem[c * bytes] };
		b->data_vaddr = songMem + c * bytes;
		b->nsamples = head[1];
		b->looping = true;
		b->adpcm_data = &musicStart[c];
		ndspChnWaveBufAdd(ch, b);
	}
	songValues = head[1];
	songRateNow = head[0];
	apply = true;
	return true;
}

static void songFree(void)
{
	songValues = 0;
	for (int c = 0; c < 2; c++) ndspChnWaveBufClear(CH_LEFT + c);
	svcSleepThread(20000000); // der Soundchip liest sonst noch daraus
	audioLock(true);
	if (songMem) linearFree(songMem);
	audioLock(false);
	songMem = NULL;
}

static void musicThread(void *arg)
{
	while (!quit) {
		const int song = inSetup;
        char local[sizeof themePath];
        audioLock(true);
        unsigned serial=__atomic_load_n(&themeSerial,__ATOMIC_ACQUIRE);
        strcpy(local,themePath);
        audioLock(false);
        failed=true;
        if (!song && local[0]) {
            failed=!songLoad(local);
            if (failed) songFree();
        }
        if (failed && !quit) failed = !songLoad(songs[song].file);
#ifdef MIVUU_RESIDENT
		if (!quit) residentBoot(failed ? "music load failed" : "music queued",songValues);
#endif
		while (!quit && inSetup == song && serial==__atomic_load_n(&themeSerial,__ATOMIC_ACQUIRE)) LightEvent_Wait(&wake);
		songFree();
	}
}

static void ownThread(void *arg)
{
	Song *song = NULL;
	bool end = false;
	u32 at = 0;
	int next = 0;
	while (!quit) {
		if (own.want != own.now) { // anderer Song oder Schluss
			char path[sizeof own.path];
			LightLock_Lock(&own.lock);
			const int n = own.want;
			strcpy(path, own.path);
			LightLock_Unlock(&own.lock);
			ndspChnWaveBufClear(CH_OWN);
			songClose(song);
			song = NULL;
			for (int i = 0; i < OWN_BUFS; i++) own.buf[i].status = NDSP_WBUF_FREE;
			own.base = at = next = 0;
			end = false;
			own.length = 0;
			if (n) {
				if ((song = songOpen(path))) {
					ndspChnReset(CH_OWN);
					ndspChnSetPaused(CH_OWN, paused);
					ndspChnSetInterp(CH_OWN, NDSP_INTERP_POLYPHASE);
					ndspChnSetRate(CH_OWN, own.rate = songRate(song));
					ndspChnSetFormat(CH_OWN, NDSP_FORMAT_STEREO_PCM16);
					setVol(CH_OWN, musicVol);
					own.length = songLength(song);
				} else own.failed = true;
			}
			own.now = n;
			apply = true;
		}
		if (song && own.seek >= 0) {
			const float to = own.seek;
			own.seek = -1;
			ndspChnWaveBufClear(CH_OWN);
			for (int i = 0; i < OWN_BUFS; i++) own.buf[i].status = NDSP_WBUF_FREE;
			songSeek(song, to);
			at = next = 0;
			end = false;
			own.base = to;
		}
		bool busy = false;
		for (int i = 0; song && i < OWN_BUFS && own.want == own.now && own.seek < 0; i++) {
			ndspWaveBuf *b = &own.buf[next];
			if (end || (b->status != NDSP_WBUF_FREE && b->status != NDSP_WBUF_DONE)) break;
			s16 *mem = own.mem + next * OWN_FRAMES * 2;
			const size_t n = songRead(song, mem, OWN_FRAMES);
			end = n < OWN_FRAMES;
			if (!n) break;
			DSP_FlushDataCache(mem, n * 4);
			memset(b, 0, sizeof *b);
			b->data_vaddr = mem;
			b->nsamples = n;
			own.first[next] = at;
			at += n;
			ndspChnWaveBufAdd(CH_OWN, b);
			next = (next + 1) % OWN_BUFS;
		}
		for (int i = 0; i < OWN_BUFS; i++) busy |= own.buf[i].status == NDSP_WBUF_QUEUED || own.buf[i].status == NDSP_WBUF_PLAYING;
		if (song && end && !busy) { own.ended = true; songClose(song); song = NULL; }
		LightEvent_WaitTimeout(&own.wake, song ? 30000000LL : 1000000000LL);
	}
	ndspChnWaveBufClear(CH_OWN);
	songClose(song);
}

bool audioPlay(const char *path) // NULL: Schluss mit eigener Musik, die eingebaute laeuft weiter
{
	static int count;
	if (!ready) return false;
	if (!own.thread) {
		if (!path) return true;
		audioLock(true);
		own.mem = linearAlloc(OWN_BUFS * OWN_FRAMES * 4);
		audioLock(false);
		if (!own.mem) return false;
		LightEvent_Init(&own.wake, RESET_ONESHOT);
		LightLock_Init(&own.lock);
		own.seek = -1;
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		if (!(own.thread = threadCreate(ownThread, NULL, 96 * 1024, prio - 1, -2, false))) { // kurze Haeppchen, dafuer vor der Oberflaeche: sonst stockt der Ton
			audioLock(true);
			linearFree(own.mem);
			audioLock(false);
			return false;
		}
	}
	LightLock_Lock(&own.lock);
	snprintf(own.path, sizeof own.path, "%s", path ? path : "");
	own.ended = own.failed = false;
	own.seek = -1;
	own.want = path ? ++count : 0;
	LightLock_Unlock(&own.lock);
	apply = true;
	LightEvent_Signal(&own.wake);
	return true;
}

bool audioOwn(void) { return own.want; }
int audioOwnEnd(void) // 1: zu Ende, -1: nicht abspielbar; nur einmal gemeldet
{
	const int r = own.failed ? -1 : own.ended ? 1 : 0;
	if (r) own.failed = own.ended = false;
	return r;
}

static float ownTime(void)
{
	if (own.want != own.now || own.seek >= 0) return own.seek >= 0 ? own.seek : 0;
	for (int i = 0; i < OWN_BUFS; i++) if (own.buf[i].status == NDSP_WBUF_PLAYING) return own.base + (float)(own.first[i] + ndspChnGetSamplePos(CH_OWN)) / own.rate;
	return own.base;
}

void audioTime(float *now, float *length)
{
	*now = *length = 0;
	if (!ready) return;
	if (own.want) { *length = own.length; *now = fminf(ownTime(), own.length); }
	else if (songValues) { *length = (float)songValues / songRateNow; *now = (float)ndspChnGetSamplePos(CH_LEFT) / songRateNow; }
}

void audioSeek(float to)
{
	if (own.want) { own.seek = fmaxf(0, fminf(to, own.length - 0.5f)); LightEvent_Signal(&own.wake); }
}

static void adpcm(const u8 *d, const s16 *coef, u32 values, u32 at, float *out, int n) // ein Stueck der eingebauten Musik nachrechnen
{
	s32 a = 0, b = 0;
	u32 block = at / 14;
	block = block > 3 ? block - 3 : 0; // drei Bloecke Anlauf, dann stimmt die Vorgeschichte ungefaehr
	for (u32 v = block * 14; v < at + n && v < values; block++) {
		const u8 *p = d + block * 8;
		const int scale = 1 << (p[0] & 15), c = p[0] >> 4 & 7;
		for (int i = 0; i < 14; i++, v++) {
			int q = p[1 + i / 2] >> (i & 1 ? 0 : 4) & 15;
			if (q > 7) q -= 16;
			s32 s = (((q * scale) << 11) + 1024 + coef[c * 2] * a + coef[c * 2 + 1] * b) >> 11;
			s = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
			b = a;
			a = s;
			if (v >= at && v < at + n) out[v - at] = s / 32768.0f;
		}
	}
}

int audioWave(float *out, int n) // was gerade zu hoeren ist, liefert die Rate oder 0
{
	memset(out, 0, n * sizeof *out);
	if (!ready || paused) return 0;
	if (!own.want) {
		if (!songValues) return 0;
		adpcm(songMem, homeCoef, songValues, ndspChnGetSamplePos(CH_LEFT), out, n);
		return songRateNow;
	}
	for (int i = 0; i < OWN_BUFS && own.want == own.now; i++) {
		if (own.buf[i].status != NDSP_WBUF_PLAYING) continue;
		int at = ndspChnGetSamplePos(CH_OWN) + 1;
		for (int k = 0; k < n; k++, at++) {
			if (at >= OWN_FRAMES) { at = 0; i = (i + 1) % OWN_BUFS; }
			const s16 *p = own.mem + (i * OWN_FRAMES + at) * 2;
			out[k] = (p[0] + p[1]) / 65536.0f;
		}
		return own.rate;
	}
	return 0;
}

bool audioInit(void)
{
	LightLock_Init(&linear);
	Result dsp = ndspInit();
#ifdef MIVUU_RESIDENT
	residentBoot("ndspInit",dsp);
#endif
	if (R_FAILED(dsp)) return false;
	ready = true;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	LightEvent_Init(&wake, RESET_ONESHOT);

	// Klick-Sounds: zwei kurze, selbst erzeugte Glas-Toene hintereinander im Puffer
	const int n = 2646;
	tickMem = linearAlloc(n * 2 * 2);
	if (tickMem) {
		for (int i = 0; i < n * 2; i++) {
			float t = (i % n) / 22050.0f, f = i < n ? 1320 : 990 + (t > 0.045f ? 495 : 0);
			tickMem[i] = 9000 * expf(-t * (i < n ? 70 : 32)) * (sinf(6.2832f * f * t) + 0.35f * sinf(6.2832f * f * 2.76f * t));
		}
		DSP_FlushDataCache(tickMem, n * 4);
	}

	ndspSetCallback(dspFrame, NULL);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(musicThread, NULL, 16 * 1024, prio + 1, -2, false);
#ifdef MIVUU_RESIDENT
	residentBoot("music worker",thread ? 0 : -1);
#endif
	return true;
}

void audioUpdate(void)
{
	if (!ready) return;
	const float target = ndspChnIsPlaying(CH_HOVER) ? 0.22f : 0.7f;
	if (fabsf(target - musicVol) < 0.002f) return;
	musicVol += (target - musicVol) * (target < musicVol ? 0.2f : 0.04f);
	for (int c = 0; c < 2; c++) setVol(CH_LEFT + c, musicVol);
	setVol(CH_OWN, musicVol);
}

static void play(int ch, ndspWaveBuf *b, s16 *mem, u32 frames, u32 rate, int channels, float vol)
{
	ndspChnWaveBufClear(ch);
	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, rate);
	ndspChnSetFormat(ch, channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
	setVol(ch, vol);
	memset(b, 0, sizeof *b);
	b->data_vaddr = mem;
	b->nsamples = frames;
	ndspChnWaveBufAdd(ch, b);
}

void audioStopHover(void)
{
	if (!ready || !hoverMem) return;
	ndspChnWaveBufClear(CH_HOVER);
	audioLock(true);
	linearFree(hoverMem);
	audioLock(false);
	hoverMem = NULL;
}

void audioHover(Pcm *p)
{
	audioStopHover();
	u32 bytes = p->frames * p->ch * 2;
	if (ready) { audioLock(true); hoverMem = linearAlloc(bytes); audioLock(false); }
	if (hoverMem) {
		memcpy(hoverMem, p->data, bytes);
		DSP_FlushDataCache(hoverMem, bytes);
		play(CH_HOVER, &hoverBuf, hoverMem, p->frames, p->rate, p->ch, 0.9f);
	}
	free(p->data);
	p->data = NULL;
}

void audioTick(bool confirm)
{
	if (ready && tickMem) play(CH_TICK, &tickBuf, tickMem + (confirm ? 2646 : 0), 2646, 22050, 1, confirm ? 0.6f : 0.35f);
}

void audioPause(bool on)
{
	paused = on;
	apply = true;
}

bool audioPaused(void) { return paused; }
const char *audioTrackName(void) { return ready && !failed ? songs[inSetup].name : NULL; }
void audioSetup(bool on) { inSetup = on; if (ready) LightEvent_Signal(&wake); }

void audioExit(void)
{
	if (!ready) return;
	quit = true;
	LightEvent_Signal(&wake);
	if (thread) { threadJoin(thread, U64_MAX); threadFree(thread); }
	if (own.thread) { LightEvent_Signal(&own.wake); threadJoin(own.thread, U64_MAX); threadFree(own.thread); }
	ndspExit();
}
