#pragma once
#include "home_flag.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifndef MV_SD
#define MV_SD "sdmc:"
#endif
#define HOME_FLAG MV_SD MV_HOME_PATH

typedef enum { HOME_UNKNOWN = -1, HOME_NINTENDO, HOME_MIVUU } HomeMode;

static HomeMode homeModeRead(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return errno == ENOENT ? HOME_NINTENDO : HOME_UNKNOWN;
	char buf[sizeof MV_HOME_MAGIC];
	size_t n = fread(buf, 1, sizeof buf, f);
	bool ok = !ferror(f) && n == sizeof buf - 1 && !memcmp(buf, MV_HOME_MAGIC, n);
	fclose(f);
	return ok ? HOME_MIVUU : HOME_UNKNOWN;
}

static bool homeModeSet(HomeMode mode)
{
	if (mode == HOME_NINTENDO) {
		if (remove(HOME_FLAG) && errno != ENOENT) return false;
		return homeModeRead(HOME_FLAG) == HOME_NINTENDO;
	}
	struct stat s;
	if (mode != HOME_MIVUU || stat(MV_SD "/3ds/Mivuu/home.bin", &s) || !S_ISREG(s.st_mode) || !s.st_size ||
	    stat(MV_SD "/3ds/Mivuu/home.romfs", &s) || !S_ISREG(s.st_mode) || !s.st_size) return false;
	if (homeModeRead(HOME_FLAG) == HOME_MIVUU) return true;
	const char *tmp = HOME_FLAG ".tmp";
	FILE *f = fopen(tmp, "wb");
	if (!f) return false;
	const size_t len = sizeof MV_HOME_MAGIC - 1;
	bool ok = fwrite(MV_HOME_MAGIC, 1, len, f) == len;
	if (fclose(f) || !ok || homeModeRead(tmp) != HOME_MIVUU || rename(tmp, HOME_FLAG)) {
		remove(tmp);
		return false;
	}
	return homeModeRead(HOME_FLAG) == HOME_MIVUU;
}
