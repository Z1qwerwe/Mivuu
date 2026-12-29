// Host test for the worker's AM snapshot and ownership protocol.
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long long u64;
typedef unsigned u32;
typedef int FS_MediaType;
enum { MEDIATYPE_NAND, MEDIATYPE_SD };
#define R_FAILED(rc) ((rc) < 0)
typedef struct { u64 id; int media; char name[128], dir[48]; void *icon; } Item;
typedef struct { int *map, kept, added; Item *fresh; u64 *ids[2]; u32 count[2]; } TitleScan;
static Item items[10];
static int gameCount, lang, reads;
static u64 db[2][8], pending, hidden;
static u32 sizes[2];
static bool failNand, shortRead;
static int AM_GetTitleCount(int m, u32 *n)
{
	*n = sizes[m];
	return m == MEDIATYPE_NAND && failNand ? -1 : 0;
}
static int AM_GetTitleList(u32 *got, int m, u32 n, u64 *ids)
{
	memcpy(ids, db[m], n * sizeof(u64));
	*got = n - shortRead;
	return 0;
}
static bool readSmdh(Item *it, int language, bool *readable)
{
	(void)language;
	reads++;
	*readable = it->id != pending;
	if (!*readable || it->id == hidden) return false;
	it->icon = malloc(1);
	return true;
}
static bool loadLegacy(Item *it, int language)
{
	bool readable;
	return readSmdh(it, language, &readable);
}
#include "../source/title_scan.inc"

int main(void)
{
	const u64 a = 0x0004000000000001ULL, b = a+1, c = a+2;
	TitleScan scan = {0};
	hidden = a+3;
	sizes[1] = 2;
	db[1][0] = hidden;
	db[1][1] = a;
	assert(titlesScan(&scan) && scan.added == 1 && scan.fresh[0].id == a);
	items[gameCount++] = scan.fresh[0];
	titlesFinishScan(&scan, true);
	db[1][0] = a;
	db[1][1] = hidden;
	assert(!titlesScan(&scan) && reads == 2); // shuffled, no metadata reads

	db[1][0] = b;
	failNand = true;
	assert(!titlesScan(&scan));
	failNand = false;
	shortRead = true;
	assert(!titlesScan(&scan));
	shortRead = false;
	assert(titlesScan(&scan) && scan.map[0] == -1 && scan.fresh[0].id == b);
	titlesFinishScan(&scan, false); // UI became busy, retry same-count swap
	assert(titlesScan(&scan) && scan.kept == 0 && scan.added == 1);
	free(items[0].icon);
	items[0] = scan.fresh[0];
	titlesFinishScan(&scan, true);

	db[0][0] = pending = c;
	sizes[0] = 1;
	assert(!titlesScan(&scan));
	pending = 0;
	assert(titlesScan(&scan) && scan.map[0] == 0 && scan.added == 1);
	items[gameCount++] = scan.fresh[0];
	titlesFinishScan(&scan, true);
	sizes[1] = 0;
	assert(titlesScan(&scan) && scan.map[0] == -1 && scan.map[1] == 0 && !scan.added);
	titlesFinishScan(&scan, true);
	free(items[0].icon);
	free(items[1].icon);
	rememberIds(1, NULL, 0);
	puts("Title changes, retries and same-count swaps passed");
}
