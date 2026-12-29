// cc -Isource -fsanitize=address,undefined tests/banner_logo.c source/media.c -lm
#include "media.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// No animated image files are needed by this decoder test.
uint8_t *animFirst(const uint8_t *p, size_t n, int *w, int *h) { return NULL; }

static void put(uint8_t *p, uint32_t v)
{
	for (int i = 0; i < 4; i++) p[i] = v >> (8*i);
}

// Literal LZ11 blocks with one named 8x8 RGBA4 texture, red above blue.
static size_t pack(uint8_t *b, const uint8_t *scene, size_t n)
{
	memcpy(b, "CBMD", 4);
	put(b+8, 136);
	put(b+136, (n << 8) | 17);
	size_t j = 140;
	for (size_t i = 0; i < n; i += 8) {
		b[j++] = 0;
		memcpy(b+j, scene+i, 8);
		j += 8;
	}
	return j;
}

int main(void)
{
	uint8_t b[512] = {0}, s[264] = {0};
	memcpy(s, "CGFX", 4);
	put(s+12, sizeof s);
	memcpy(s+20, "DATA", 4);
	put(s+24, 108);
	put(s+32, 0x20000011);
	memcpy(s+36, "TXOB", 4);
	put(s+44, 68);
	memcpy(s+112, "title", 6);
	put(s+56, 8); put(s+60, 8); put(s+84, 4); put(s+88, 4);
	put(s+92, 8); put(s+96, 8); put(s+100, 128); put(s+104, 32);
	memcpy(s+128, "IMAG", 4); put(s+132, 136);
	for (int i = 0; i < 64; i++) {
		s[136+2*i] = i < 32 ? 255 : 15;
		s[137+2*i] = i < 32 ? 0 : 240;
	}
	size_t n = pack(b, s, sizeof s);
	uint32_t *out = logoFromBanner(b, n);
	assert(out && out[LOGO_W*LOGO_H] == 112 && out[LOGO_W*LOGO_H+1] == 112);
	// Allow one level of rounding in the bilinear filter.
	assert((out[0] & 0xfefefefe) == 0xfe0000fe);
	assert((out[12*LOGO_W*8] & 0xfefefefe) == 0x0000fefe);
	free(out);
	for (size_t i = 0; i < n; i++) assert(!logoFromBanner(b, i));
	b[140] = 128; // backreference before any output
	assert(!logoFromBanner(b, n));
	put(s+104, 0x7fffffff);
	assert(!logoFromBanner(b, pack(b, s, sizeof s)));
	put(s+104, 32);
	memcpy(s+112, "atlas", 6);
	assert(!logoFromBanner(b, pack(b, s, sizeof s)));
	puts("Banner colors, orientation, truncation and fallback passed");
}
