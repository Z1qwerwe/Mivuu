#include "media.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 4096
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

#define MAX_SOUND_SECONDS 10

static uint32_t morton(uint32_t x, uint32_t y, uint32_t w)
{
	uint32_t i = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
	return ((y >> 3) * (w >> 3) + (x >> 3)) * 64 + i;
}

void detile565(const uint16_t *src, uint16_t *dst, int size)
{
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++) dst[y * size + x] = src[morton(x, y, size)];
}

static const char *ext[] = { ".png", ".jpg", ".jpeg" };

// Kennung des Originalbilds (Groesse + Hash der letzten 4 KB), 0 = kein Bild da.
static uint32_t imageKey(const char *base)
{
	if (!base) return 0;
	char path[256];
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof path, "%s%s", base, ext[i]);
		FILE *f = fopen(path, "rb");
		if (!f) continue;
		fseek(f, 0, SEEK_END);
		long size = ftell(f);
		uint8_t *buf = calloc(1, 4096);
		uint32_t key = 2166136261u ^ (uint32_t)size;
		if (buf) {
			fseek(f, size > 4096 ? size - 4096 : 0, SEEK_SET);
			size_t n = fread(buf, 1, 4096, f);
			for (size_t k = 0; k < n; k++) key = (key ^ buf[k]) * 16777619u;
			free(buf);
		}
		fclose(f);
		return key ? key : 1;
	}
	return 0;
}

// Fertig umgewandelte Texturen liegen als <base>.cache daneben, das spart Sekunden pro Bild.
static void *cacheRead(const char *base, uint32_t key, size_t bytes)
{
	char path[256];
	snprintf(path, sizeof path, "%s.cache", base);
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	uint32_t k = 0;
	void *p = malloc(bytes);
	if (p && (fread(&k, 4, 1, f) != 1 || k != key || fread(p, 1, bytes, f) != bytes)) { free(p); p = NULL; }
	fclose(f);
	return p;
}

static void cacheWrite(const char *base, uint32_t key, const void *p, size_t bytes)
{
	char path[256];
	snprintf(path, sizeof path, "%s.cache", base);
	FILE *f = fopen(path, "wb");
	if (!f) return;
	bool ok = fwrite(&key, 4, 1, f) == 1 && fwrite(p, 1, bytes, f) == bytes;
	if (fclose(f) || !ok) remove(path);
}

static uint8_t *loadImage(ImageSrc src, int *w, int *h)
{
	char path[256];
	int n;
	uint8_t *anim = src.data ? animFirst(src.data, src.len, w, h) : NULL;
	if (anim) return anim;
	if (src.data)
		return stbi_info_from_memory(src.data, src.len, w, h, &n) && *w * *h <= MAX_PIXELS ? stbi_load_from_memory(src.data, src.len, w, h, &n, 4) : NULL;
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof path, "%s%s", src.base, ext[i]);
		if (!stbi_info(path, w, h, &n)) continue;
		if (*w * *h > MAX_PIXELS) continue;
		uint8_t *p = stbi_load(path, w, h, &n, 4);
		if (p) return p;
	}
	return NULL;
}

void (*artBusy)(bool);

void artDelete(const char *base)
{
	char path[256];
	if (artBusy) artBusy(true);
	for (int i = 0; i < 5; i++) {
		snprintf(path, sizeof path, "%s%s", base, i < 3 ? ext[i] : i == 3 ? ".cache" : ".anim");
		remove(path);
	}
	if (artBusy) artBusy(false);
}

bool artSave(const char *base, const uint8_t *data, size_t len)
{
	char path[256];
	bool png = len > 8 && !memcmp(data, "\x89PNG", 4), jpg = len > 8 && data[0] == 0xFF && data[1] == 0xD8;
	if (!png && !jpg) return false;
	snprintf(path, sizeof path, "%s.new", base); // erst fertig schreiben, dann das alte Bild ersetzen
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, len, f) == len;
	if (fclose(f) || !ok) { remove(path); return false; }
	artDelete(base);
	char final[256];
	snprintf(final, sizeof final, "%s%s", base, png ? ".png" : ".jpg");
	return !rename(path, final);
}

// Inline statt fminf/fmaxf: die Newlib-Versionen sind echte Funktionsaufrufe und bremsen den Old 3DS.
static inline float lo(float a, float b) { return a < b ? a : b; }
static inline float hi(float a, float b) { return a > b ? a : b; }

typedef struct { float r, g, b, a; } Px;

// Mittelt beim Verkleinern die ganze Quellflaeche, interpoliert beim Vergroessern.
static Px sample(const uint8_t *img, int w, int h, float cx, float cy, float step)
{
	float half = step > 1 ? step / 2 : 0.5f;
	int x0 = (int)floorf(cx - half), x1 = (int)ceilf(cx + half);
	int y0 = (int)floorf(cy - half), y1 = (int)ceilf(cy + half);
	Px s = { 0 };
	float sum = 0;
	for (int y = y0; y < y1; y++) {
		float wy = lo(y + 1, cy + half) - hi(y, cy - half);
		int sy = y < 0 ? 0 : y >= h ? h - 1 : y;
		for (int x = x0; x < x1; x++) {
			float k = wy * (lo(x + 1, cx + half) - hi(x, cx - half));
			int sx = x < 0 ? 0 : x >= w ? w - 1 : x;
			const uint8_t *p = img + (sy * w + sx) * 4;
			float a = p[3] * k;
			s.r += p[0] * a; s.g += p[1] * a; s.b += p[2] * a; s.a += a;
			sum += k;
		}
	}
	if (s.a > 0) { s.r /= s.a; s.g /= s.a; s.b /= s.a; }
	s.a /= sum;
	return s;
}

static uint32_t rgba(Px p) { return (uint32_t)p.r << 24 | (uint32_t)p.g << 16 | (uint32_t)p.b << 8 | (uint32_t)p.a; }

// Zeichnet das Bild auf dw x dh in eine Textur mit Breite tw (0: zeilenweise statt Texturlayout): fit = ganz sichtbar, sonst fuellend beschnitten.
static void render(const uint8_t *img, int w, int h, uint32_t *out, int tw, int dw, int dh, bool fit)
{
	float sx = (float)w / dw, sy = (float)h / dh, step = fit ? hi(sx, sy) : lo(sx, sy);
	float ox = (w - dw * step) / 2, oy = (h - dh * step) / 2;
	for (int y = 0; y < dh; y++)
		for (int x = 0; x < dw; x++) {
			float cx = ox + (x + 0.5f) * step, cy = oy + (y + 0.5f) * step;
			out[tw ? morton(x, y, tw) : (uint32_t)(y * dw + x)] = cx < 0 || cy < 0 || cx >= w || cy >= h ? 0xFFFFFF00 : rgba(sample(img, w, h, cx, cy, step));
		}
}

static uint32_t *makeTile(const uint8_t *img, int w, int h, bool wide)
{
	uint32_t *out = calloc(1, TILE_BYTES);
	if (!out) return NULL;
	render(img, w, h, out, TILE, wide ? WIDE_W : TILE, wide ? WIDE_H : TILE, false);
	render(img, w, h, out + TILE * TILE, TILE_SMALL, TILE_SMALL, TILE_SMALL, false);
	return out;
}

uint32_t *tileFromImage(ImageSrc src, bool wide)
{
	int w, h;
	uint32_t key = imageKey(src.base);
	if (!key && !src.data) return NULL;
	if (wide) key ^= 0x57494445;
	uint32_t *t = src.data ? NULL : cacheRead(src.base, key, TILE_BYTES);
	if (t) return t;
	uint8_t *img = loadImage(src, &w, &h);
	if (!img) return NULL;
	t = makeTile(img, w, h, wide);
	stbi_image_free(img);
	if (t && !src.data) cacheWrite(src.base, key, t, TILE_BYTES);
	return t;
}

// Icon vergroessern, wie render() mit bilinearer Mischung, aber mit ganzen Zahlen: zehnmal so schnell.
static void enlarge(const uint16_t *icon, int size, uint32_t *out, int to)
{
	struct { short a, b, k; } at[TILE];
	for (int i = 0; i < to; i++) {
		const int c = ((2 * i + 1) * size * 128) / to - 128, n = c >> 8;
		at[i].a = n < 0 ? 0 : n; at[i].b = n + 1 >= size ? size - 1 : n + 1; at[i].k = c & 255;
	}
	for (int y = 0; y < to; y++) {
		const uint16_t *up = icon + at[y].a * size, *down = icon + at[y].b * size;
		const int k = at[y].k;
		for (int x = 0; x < to; x++) {
			const int a = at[x].a, b = at[x].b, m = at[x].k, w[4] = { (256 - m) * (256 - k), m * (256 - k), (256 - m) * k, m * k };
			const uint16_t p[4] = { up[a], up[b], down[a], down[b] };
			uint32_t r = 0, g = 0, bl = 0;
			for (int i = 0; i < 4; i++) { r += (p[i] >> 11) * w[i]; g += (p[i] >> 5 & 63) * w[i]; bl += (p[i] & 31) * w[i]; }
			out[morton(x, y, to)] = (r / 31 * 255 >> 16) << 24 | (g / 63 * 255 >> 16) << 16 | (bl / 31 * 255 >> 16) << 8 | 255;
		}
	}
}

uint32_t *tileFromIcon(const uint16_t *icon, int size)
{
	uint32_t *out = malloc(TILE_BYTES);
	if (!out) return NULL;
	enlarge(icon, size, out, TILE);
	enlarge(icon, size, out + TILE * TILE, TILE_SMALL);
	return out;
}

uint32_t *thumbFromMemory(const uint8_t *data, size_t len, int dw, int dh, bool fit)
{
	int w, h;
	uint8_t *img = loadImage((ImageSrc){ .data = data, .len = len }, &w, &h);
	if (!img) return NULL;
	uint32_t *out = calloc(TILE * TILE, 4);
	if (out) render(img, w, h, out, TILE, dw, dh, fit);
	stbi_image_free(img);
	return out;
}

static uint32_t *avatarFromPixels(const uint8_t *img, int w, int h)
{
	uint32_t *out = calloc(TILE * TILE, 4);
	if (out) {
		render(img, w, h, out, TILE, AVATAR, AVATAR, false);
		for (int y = AVATAR / 2; y < AVATAR; y++) // der Kopf darf oben ueber den Kreis ragen
			for (int x = 0; x < AVATAR; x++) {
				float dx = x + 0.5f - AVATAR / 2.0f, dy = y + 0.5f - AVATAR / 2.0f, in = lo(1, hi(0, 29 - sqrtf(dx * dx + dy * dy)));
				uint32_t *p = &out[morton(x, y, TILE)];
				*p = (*p & ~255u) | (uint32_t)((*p & 255) * in);
			}
	}
	return out;
}

uint32_t *avatarFromImage(ImageSrc src)
{
	int w, h;
	uint8_t *img = loadImage(src, &w, &h);
	uint32_t *out = img ? avatarFromPixels(img, w, h) : NULL;
	stbi_image_free(img);
	return out;
}

// RGB565 mit geordnetem Dithering, sonst sieht man in Verlaeufen Stufen.
static uint16_t dither565(float r, float g, float b, int x, int y)
{
	static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	float d = bayer[y & 3][x & 3] / 16.0f;
	int R = lo(r / 255 * 31 + d, 31), G = lo(g / 255 * 63 + d, 63), B = lo(b / 255 * 31 + d, 31);
	return R << 11 | G << 5 | B;
}

uint16_t *heroFromImage(ImageSrc src)
{
	int w, h;
	uint32_t key = imageKey(src.base);
	if (!key && !src.data) return NULL;
	uint16_t *out = src.data ? NULL : cacheRead(src.base, key, HERO_TW * HERO_TH * 2);
	if (out) return out;
	uint8_t *img = loadImage(src, &w, &h);
	if (!img) return NULL;
	out = calloc(HERO_TW * HERO_TH, 2);
	if (out) {
		float step = lo((float)w / HERO_W, (float)h / HERO_H);
		float ox = (w - HERO_W * step) / 2, oy = (h - HERO_H * step) / 2;
		for (int y = 0; y < HERO_H; y++)
			for (int x = 0; x < HERO_W; x++) {
				Px p = sample(img, w, h, ox + (x + 0.5f) * step, oy + (y + 0.5f) * step, step);
				float a = p.a / 255, white = 255 - p.a;
				out[morton(x, y, HERO_TW)] = dither565(p.r * a + white, p.g * a + white, p.b * a + white, x, y);
			}
	}
	stbi_image_free(img);
	if (out && !src.data) cacheWrite(src.base, key, out, HERO_TW * HERO_TH * 2);
	return out;
}

uint16_t *backdropFromTile(const uint32_t *tile)
{
	enum { GW = 10, GH = 6 };
	float g[GH + 1][GW + 1][3];
	uint16_t *out = calloc(HERO_TW * HERO_TH, 2);
	if (!out) return NULL;
	for (int gy = 0; gy <= GH; gy++)
		for (int gx = 0; gx <= GW; gx++) {
			float r = 0, gr = 0, b = 0, n = 0.001f;
			int cx = 8 + gx * 112 / GW, cy = 20 + gy * 88 / GH;
			for (int y = cy - 14; y < cy + 14; y += 2)
				for (int x = cx - 14; x < cx + 14; x += 2) {
					if (x < 0 || y < 0 || x >= TILE || y >= TILE) continue;
					uint32_t c = tile[morton(x, y, TILE)];
					float a = (c & 255) / 255.0f, white = 255 * (1 - a);
					r += (c >> 24) * a + white; gr += (c >> 16 & 255) * a + white; b += (c >> 8 & 255) * a + white; n++;
				}
			g[gy][gx][0] = r / n; g[gy][gx][1] = gr / n; g[gy][gx][2] = b / n;
		}
	static short ix[HERO_W], kx[HERO_W]; // laeuft nur in einem Thread
	static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	for (int x = 0; x < HERO_W; x++) {
		float f = (float)x * GW / HERO_W;
		ix[x] = f; f -= ix[x];
		kx[x] = f * f * (3 - 2 * f) * 256;
	}
	for (int y = 0; y < HERO_H; y++) {
		float f = (float)y * GH / HERO_H;
		const int iy = f;
		f -= iy; f = f * f * (3 - 2 * f);
		int line[GW + 1][3]; // Farbe * 2^16 / 255 * Stufen
		for (int i = 0; i <= GW; i++)
			for (int k = 0; k < 3; k++) line[i][k] = (g[iy][i][k] + (g[iy + 1][i][k] - g[iy][i][k]) * f) * (k == 1 ? 63 : 31) * (65536 / 255.0f);
		for (int x = 0; x < HERO_W; x++) {
			const int *a = line[ix[x]], *b = line[ix[x] + 1], k = kx[x], d = bayer[y & 3][x & 3] << 12;
			const int R = (a[0] + ((b[0] - a[0]) >> 8) * k + d) >> 16, G = (a[1] + ((b[1] - a[1]) >> 8) * k + d) >> 16, B = (a[2] + ((b[2] - a[2]) >> 8) * k + d) >> 16;
			out[morton(x, y, HERO_TW)] = (R > 31 ? 31 : R) << 11 | (G > 63 ? 63 : G) << 5 | (B > 31 ? 31 : B);
		}
	}
	return out;
}

static uint32_t *fitLogo(const uint8_t *img, int w, int h)
{
	uint32_t *out = calloc(1, LOGO_BYTES);
	if (out) {
		float k = lo(232.0f / w, 112.0f / h);
		int dw = hi(1, w * k), dh = hi(1, h * k);
		render(img, w, h, out, LOGO_W, dw, dh, true);
		out[LOGO_W * LOGO_H] = dw;
		out[LOGO_W * LOGO_H + 1] = dh;
	}
	return out;
}

uint32_t *logoFromImage(ImageSrc src)
{
	int w, h;
	uint32_t key = imageKey(src.base);
	if (!key && !src.data) return NULL;
	uint32_t *out = src.data ? NULL : cacheRead(src.base, key, LOGO_BYTES);
	if (out) return out;
	uint8_t *img = loadImage(src, &w, &h);
	if (!img) return NULL;
	out = fitLogo(img, w, h);
	stbi_image_free(img);
	if (out && !src.data) cacheWrite(src.base, key, out, LOGO_BYTES);
	return out;
}

void mediaSize(int kind, bool wide, int w, int h, int *dw, int *dh)
{
	const float k = lo(232.0f / w, 112.0f / h);
	*dw = kind == 2 ? hi(1, w * k) : kind == 1 ? HERO_W / 2 : wide ? WIDE_W : TILE; // Reihenfolge wie ArtKind
	*dh = kind == 2 ? hi(1, h * k) : kind == 1 ? HERO_H / 2 : wide ? WIDE_H : TILE;
}

void mediaFrame(const uint8_t *img, int w, int h, int kind, bool wide, uint16_t *out)
{
	static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	int dw, dh;
	mediaSize(kind, wide, w, h, &dw, &dh);
	const float sx = (float)w / dw, sy = (float)h / dh, step = kind == 2 ? hi(sx, sy) : lo(sx, sy);
	const float ox = (w - dw * step) / 2, oy = (h - dh * step) / 2;
	memset(out, 0, ANIM_BYTES);
	for (int y = 0; y < dh; y++)
		for (int x = 0; x < dw; x++) {
			const float cx = ox + (x + 0.5f) * step, cy = oy + (y + 0.5f) * step, d = kind ? bayer[y & 3][x & 3] / 16.0f : 0.5f; // Cover werden verkleinert gezeigt, dort gaebe ein Raster Muster
			if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
			const Px p = sample(img, w, h, cx, cy, step);
			uint16_t *to = &out[morton(x, y, kind ? 256 : TILE)];
			if (kind == 1) {
				const float a = p.a / 255, white = 255 - p.a;
				*to = dither565(p.r * a + white, p.g * a + white, p.b * a + white, x, y);
				continue;
			}
			const int m = kind == 2 ? 15 : 31;
			const int R = lo(p.r / 255 * m + d, m), G = lo(p.g / 255 * m + d, m), B = lo(p.b / 255 * m + d, m);
			*to = kind == 2 ? R << 12 | G << 8 | B << 4 | (int)lo(p.a / 17 + d, 15) : R << 11 | G << 6 | B << 1 | (p.a >= 128);
		}
}

uint8_t *mediaPng(const uint8_t *img, int w, int h, int kind, bool wide, int *len)
{
	int dw, dh;
	mediaSize(kind, wide, w, h, &dw, &dh);
	if (kind == 1) { dw = HERO_W; dh = HERO_H; }
	uint32_t *px = malloc(dw * dh * 4);
	if (!px) return NULL;
	render(img, w, h, px, 0, dw, dh, kind == 2);
	for (int i = 0; i < dw * dh; i++) px[i] = __builtin_bswap32(px[i]);
	stbi_write_png_compression_level = 3;
	uint8_t *png = stbi_write_png_to_mem((uint8_t *)px, dw * 4, dw, dh, 4, len);
	free(px);
	return png;
}

// ---------------------------------------------------------------- Banner-Sound (CWAV)

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

static int clampAdpcm(int64_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v; }

static void decodeDsp(const uint8_t *src, const uint8_t *info, uint32_t frames, int16_t *dst, int stride)
{
	int h1 = rd16(info + 34), h2 = rd16(info + 36), scale = 1, c1 = 0, c2 = 0;
	for (uint32_t i = 0; i < frames; i++) {
		const uint8_t *block = src + i / 14 * 8;
		int n = i % 14;
		if (!n) {
			scale = 1 << (block[0] & 15);
			c1 = rd16(info + (block[0] >> 4 & 7) * 4);
			c2 = rd16(info + (block[0] >> 4 & 7) * 4 + 2);
		}
		int nib = n & 1 ? block[1 + n / 2] & 15 : block[1 + n / 2] >> 4;
		if (nib > 7) nib -= 16;
		int s = clampAdpcm(((int64_t)nib * scale * 2048 + 1024 + (int64_t)c1 * h1 + (int64_t)c2 * h2) >> 11);
		h2 = h1; h1 = s;
		dst[i * stride] = s;
	}
}

static void decodeIma(const uint8_t *src, const uint8_t *info, uint32_t frames, int16_t *dst, int stride)
{
	static const int8_t adj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
	int pred = rd16(info), idx = info[2] > 88 ? 88 : info[2];
	static const int16_t table[89] = {
		7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,
		253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,
		3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
		22385,24623,27086,29794,32767 };
	for (uint32_t i = 0; i < frames; i++) {
		int nib = i & 1 ? src[i / 2] >> 4 : src[i / 2] & 15, step = table[idx];
		int d = step >> 3;
		if (nib & 1) d += step >> 2;
		if (nib & 2) d += step >> 1;
		if (nib & 4) d += step;
		pred = clamp16(nib & 8 ? pred - d : pred + d);
		idx += adj[nib & 7];
		idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
		dst[i * stride] = pred;
	}
}

bool pcmFromBanner(const uint8_t *b, size_t size, Pcm *out)
{
	if (size < 0x88 || memcmp(b, "CBMD", 4)) return false;
	uint32_t off = rd32(b + 0x84);
	if (!off || off >= size || size - off < 0x40) return false;
	const uint8_t *w = b + off;
	size -= off;
	if (memcmp(w, "CWAV", 4)) return false;
	uint32_t info = rd32(w + 0x18), data = rd32(w + 0x24);
	if (info > size || size - info < 0x28 || data > size || size - data < 8) return false;
	const uint8_t *in = w + info, *samples = w + data + 8;
	size_t infoSize = size - info, dataSize = size - data - 8;
	int enc = in[8];
	uint32_t rate = rd32(in + 0xC), frames = rd32(in + 0x14), nch = rd32(in + 0x1C);
	if (enc > 3 || rate < 1000 || rate > 96000 || !frames || !nch) return false;
	if (frames > rate * MAX_SOUND_SECONDS) frames = rate * MAX_SOUND_SECONDS;
	int ch = nch > 1 ? 2 : 1;
	uint32_t bytes = enc == 0 ? frames : enc == 1 ? frames * 2 : enc == 2 ? (frames + 13) / 14 * 8 : (frames + 1) / 2;
	int16_t *pcm = malloc(frames * ch * 2);
	if (!pcm) return false;
	for (int c = 0; c < ch; c++) {
		if (0x20 + c * 8 + 8 > infoSize) goto bad;
		uint32_t ci = rd32(in + 0x20 + c * 8 + 4);
		if (ci > infoSize || infoSize - ci < 0x1C + 0x14) goto bad;
		const uint8_t *chan = in + 0x1C + ci;
		uint32_t so = rd32(chan + 4), ao = rd32(chan + 12);
		if (so > dataSize || dataSize - so < bytes) goto bad;
		const uint8_t *src = samples + so;
		size_t left = in + infoSize - chan;
		if (enc == 0) for (uint32_t i = 0; i < frames; i++) pcm[i * ch + c] = (int8_t)src[i] * 256;
		else if (enc == 1) for (uint32_t i = 0; i < frames; i++) pcm[i * ch + c] = rd16(src + i * 2);
		else {
			if (ao > left || left - ao < (enc == 2 ? 38u : 4u)) goto bad;
			(enc == 2 ? decodeDsp : decodeIma)(src, chan + ao, frames, pcm + c, ch);
		}
	}
	*out = (Pcm){ pcm, frames, rate, ch };
	return true;
bad:
	free(pcm);
	return false;
}

bool pcmFromFile(const char *base, Pcm *out)
{
	char path[256];
	static drwav wav;
	static drmp3 mp3;
	snprintf(path, sizeof path, "%s.wav", base);
	bool isWav = drwav_init_file(&wav, path, NULL);
	if (!isWav) {
		snprintf(path, sizeof path, "%s.mp3", base);
		if (!drmp3_init_file(&mp3, path, NULL)) return false;
	}
	int ch = isWav ? wav.channels : mp3.channels;
	uint32_t rate = isWav ? wav.sampleRate : mp3.sampleRate, got = 0, max = rate * MAX_SOUND_SECONDS;
	int16_t *pcm = NULL;
	if (ch >= 1 && ch <= 2 && rate >= 1000 && rate <= 96000) {
		if (isWav && wav.totalPCMFrameCount < max) max = wav.totalPCMFrameCount;
		pcm = malloc(max * ch * 2 + 4);
		if (pcm) got = isWav ? drwav_read_pcm_frames_s16(&wav, max, pcm) : drmp3_read_pcm_frames_s16(&mp3, max, pcm);
	}
	if (isWav) drwav_uninit(&wav); else drmp3_uninit(&mp3);
	if (!got) { free(pcm); return false; }
	*out = (Pcm){ pcm, got, rate, ch };
	return true;
}

// Album-Cover: die 128er Kachel mit runden Ecken, die 64er als runder Aufkleber fuer die Schallplatte. Dazu drei Farben fuer die Stimmung.
uint32_t *albumCover(ImageSrc src, uint8_t color[3][3])
{
	enum { BINS = 12 };
	static const uint8_t calm[3][3] = { { 128, 118, 214 }, { 96, 148, 226 }, { 206, 128, 206 } };
	uint32_t *t = tileFromImage(src, false);
	float bin[BINS][4] = { { 0 } }, all = 0;
	if (!t) return NULL;
	for (int y = 2; y < TILE; y += 4)
		for (int x = 2; x < TILE; x += 4) {
			const uint32_t c = t[morton(x, y, TILE)];
			const float r = c >> 24, g = c >> 16 & 255, b = c >> 8 & 255, mx = hi(r, hi(g, b)), mn = lo(r, lo(g, b)), d = mx - mn;
			all++;
			if (d < 24) continue;
			const float h = mx == r ? (g - b) / d : mx == g ? 2 + (b - r) / d : 4 + (r - g) / d, w = d / 255 * (d / mx);
			const int i = (int)((h < 0 ? h + 6 : h) * BINS / 6) % BINS;
			bin[i][0] += r * w; bin[i][1] += g * w; bin[i][2] += b * w; bin[i][3] += w;
		}
	for (int k = 0; k < 3; k++) {
		int best = 0;
		for (int i = 1; i < BINS; i++) if (bin[i][3] > bin[best][3]) best = i;
		float *b = bin[best];
		if (b[3] < all * 0.004f) memcpy(color[k], k ? color[k - 1] : calm[0], 3); // kaum Farbe im Bild
		else for (int j = 0; j < 3; j++) color[k][j] = b[j] / b[3];
		b[3] = 0;
	}
	if (color[0][0] == calm[0][0] && color[0][1] == calm[0][1]) memcpy(color, calm, 9);
	for (int s = TILE; s >= TILE_SMALL; s /= 2) {
		uint32_t *p = s == TILE ? t : t + TILE * TILE;
		const float r = s == TILE ? 12 : TILE_SMALL / 2.0f - 0.5f, m = s / 2.0f;
		for (int y = 0; y < s; y++)
			for (int x = 0; x < s; x++) {
				const float dx = hi(0, fabsf(x + 0.5f - m) - (m - r)), dy = hi(0, fabsf(y + 0.5f - m) - (m - r)), in = lo(1, hi(0, r + 0.5f - sqrtf(dx * dx + dy * dy)));
				uint32_t *q = &p[morton(x, y, s)];
				if (in < 1) *q = (*q & ~255u) | (uint32_t)((*q & 255) * in);
			}
	}
	return t;
}

// Zeichnung oder anderes Bild als RGB565, in w x h eingepasst (Rand in Papierfarbe), Textur 256 x 128 oder 512 x 128
uint16_t *paperFromImage(ImageSrc src, int w, int h, int tw)
{
	int iw, ih;
	uint8_t *img = loadImage(src, &iw, &ih);
	if (!img) return NULL;
	uint16_t *out = calloc(tw * 128, 2);
	const float step = hi((float)iw / w, (float)ih / h), ox = (iw - w * step) / 2, oy = (ih - h * step) / 2;
	for (int y = 0; out && y < h; y++)
		for (int x = 0; x < w; x++) {
			const float cx = ox + (x + 0.5f) * step, cy = oy + (y + 0.5f) * step;
			Px p = { 255, 255, 255, 0 };
			if (cx >= 0 && cy >= 0 && cx < iw && cy < ih) p = sample(img, iw, ih, cx, cy, step);
			const float a = p.a / 255, white = 255 - p.a;
			const int r = p.r * a + white, g = p.g * a + white, b = p.b * a + white;
			out[morton(x, y, tw)] = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
		}
	stbi_image_free(img);
	return out;
}

uint8_t *paperPng(const uint16_t *px, int w, int h, int *len) // zeilenweise RGB565 -> PNG
{
	uint8_t *rgb = malloc(w * h * 3), *png = NULL;
	if (!rgb) return NULL;
	for (int i = 0; i < w * h; i++) {
		const uint16_t c = px[i];
		rgb[i * 3] = (c >> 11) * 255 / 31; rgb[i * 3 + 1] = (c >> 5 & 63) * 255 / 63; rgb[i * 3 + 2] = (c & 31) * 255 / 31;
	}
	png = stbi_write_png_to_mem(rgb, w * 3, w, h, 3, len);
	free(rgb);
	return png;
}

uint16_t *paperPixels(ImageSrc src, int w, int h) // zurueck in eine zeilenweise Zeichenflaeche, nur in genau dieser Groesse
{
	int iw, ih;
	uint8_t *img = loadImage(src, &iw, &ih);
	uint16_t *out = img && iw == w && ih == h ? malloc(w * h * 2) : NULL;
	for (int i = 0; out && i < w * h; i++) out[i] = (img[i * 4] >> 3) << 11 | (img[i * 4 + 1] >> 2) << 5 | img[i * 4 + 2] >> 3;
	stbi_image_free(img);
	return out;
}

#include "banner_logo.inc"
