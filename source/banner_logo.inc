// The common CBMD scene is LZ11-compressed. Decode only bounded scenes and
// only display explicitly named logo textures, never arbitrary model skins.
static bool unpackScene(const uint8_t *p, size_t left, uint8_t *out, size_t size)
{
	size_t pos = 0;
	while (pos < size) {
		if (!left) return false;
		unsigned flags = *p++;
		left--;
		for (unsigned mask = 128; mask && pos < size; mask >>= 1) {
			if (!left) return false;
			unsigned a = *p++;
			left--;
			if (!(flags & mask)) { out[pos++] = a; continue; }
			unsigned n = a >> 4;
			if (n < 2) {
				unsigned extra = n + 1;
				if (left < extra) return false;
				a &= 15;
				left -= extra;
				while (extra--) a = (a << 8) | *p++;
				n = (a >> 4) + (n ? 273 : 17);
			} else n++;
			if (!left || n > size - pos) return false;
			unsigned back = ((a & 15) << 8) + *p++ + 1;
			left--;
			if (back > pos) return false;
			while (n--) { out[pos] = out[pos - back]; pos++; }
		}
	}
	return true;
}

static uint32_t *sceneLogo(const uint8_t *c, size_t size)
{
	if (size < 32 || memcmp(c, "CGFX", 4) || rd32(c+12) != size || memcmp(c+20, "DATA", 4)) return NULL;
	size_t data = rd32(c+24);
	if (data < 8 || data > size-28) return NULL;
	size_t end = 20 + data;
	if (memcmp(c+end, "IMAG", 4)) return NULL;
	for (size_t i = 28; i + 60 <= end; i += 4) {
		if (rd32(c+i) != 0x20000011 || memcmp(c+i+4, "TXOB", 4)) continue;
		// CGFX offsets are signed and relative to the pointer field.
		int64_t name = (int64_t)i + 12 + (int32_t)rd32(c+i+12);
		int64_t desc = (int64_t)i + 56 + (int32_t)rd32(c+i+56);
		if (name < 0 || name+6 > (int64_t)end || desc < 0 || desc+16 > (int64_t)end) continue;
		if (memcmp(c+name, "title", 6) && memcmp(c+name, "logo", 5)) continue;
		unsigned h = rd32(c+i+24), w = rd32(c+i+28), format = rd32(c+i+52);
		if (!w || !h || w > 512 || h > 256 || (w|h)%8 || (format != 4 && format != 0)) continue;
		unsigned stride = format == 4 ? 2 : 4;
		int64_t pixels = desc + 12 + (int32_t)rd32(c+desc+12);
		if (pixels < (int64_t)end+8 || pixels + w*h*stride > (int64_t)size ||
			rd32(c+desc) != h || rd32(c+desc+4) != w || rd32(c+desc+8) < w*h*stride) continue;
		uint8_t *img = malloc(w*h*4);
		if (!img) return NULL;
		for (unsigned y = 0; y < h; y++) for (unsigned x = 0; x < w; x++) {
			const uint8_t *p = c + pixels + stride*morton(x, h-1-y, w);
			uint8_t *dst = img + (y*w+x)*4;
			if (format == 4) {
				dst[0] = (p[1] >> 4)*17; dst[1] = (p[1] & 15)*17;
				dst[2] = (p[0] >> 4)*17; dst[3] = (p[0] & 15)*17;
			} else for (int k = 0; k < 4; k++) dst[k] = p[3-k];
		}
		uint32_t *out = fitLogo(img, w, h);
		free(img);
		return out;
	}
	return NULL;
}

uint32_t *logoFromBanner(const uint8_t *b, size_t size)
{
	if (size < 0x8c || memcmp(b, "CBMD", 4)) return NULL;
	size_t start = rd32(b+8), end = rd32(b+0x84);
	if (!end) end = size;
	if (end > size || start < 0x88 || start > end || end-start < 4 || b[start] != 0x11) return NULL;
	size_t len = rd32(b+start) >> 8;
	if (!len || len > 1024*1024) return NULL;
	uint8_t *scene = malloc(len);
	if (!scene) return NULL;
	uint32_t *out = unpackScene(b+start+4, end-start-4, scene, len) ? sceneLogo(scene, len) : NULL;
	free(scene);
	return out;
}
