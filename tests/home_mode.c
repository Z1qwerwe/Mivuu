#define MV_SD "."
#include "../source/home_mode.h"
#include "../resident/home_titles.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>

static void writeFile(const char *path, const char *data)
{
	FILE *f = fopen(path, "wb");
	assert(f && fputs(data, f) >= 0 && !fclose(f));
}

int main(void)
{
	char dir[] = "/tmp/mivuu-test-XXXXXX";
	assert(mkdtemp(dir) && !chdir(dir));
	assert(!mkdir("3ds",0700) && !mkdir("3ds/Mivuu",0700));
	assert(homeModeRead(HOME_FLAG) == HOME_NINTENDO);
	assert(!homeModeSet(HOME_MIVUU));
	writeFile("3ds/Mivuu/home.bin","code");
	writeFile("3ds/Mivuu/home.romfs","assets");
	assert(!mkdir(HOME_FLAG ".tmp",0700));
	assert(!homeModeSet(HOME_MIVUU) && homeModeRead(HOME_FLAG) == HOME_NINTENDO);
	assert(!rmdir(HOME_FLAG ".tmp"));
	assert(homeModeSet(HOME_MIVUU));
	for (int boot=0; boot<3; ++boot) assert(homeModeRead(HOME_FLAG) == HOME_MIVUU);
	assert(!remove(HOME_FLAG) && homeModeRead(HOME_FLAG) == HOME_NINTENDO);
	assert(homeModeSet(HOME_MIVUU) && homeModeSet(HOME_NINTENDO));
	assert(homeModeSet(HOME_NINTENDO));
	writeFile(HOME_FLAG,MV_HOME_MAGIC "\n");
	assert(homeModeRead(HOME_FLAG) == HOME_UNKNOWN);
	writeFile(HOME_FLAG,"MIVUUT01");
	assert(homeModeRead(HOME_FLAG) == HOME_UNKNOWN);
	assert(homeModeSet(HOME_NINTENDO));
	assert(!remove("3ds/Mivuu/home.bin") && !remove("3ds/Mivuu/home.romfs"));
	assert(!rmdir("3ds/Mivuu") && !rmdir("3ds") && !chdir("/") && !rmdir(dir));
	int matched=0;
	for (int i=0; i<=65535; ++i) matched += mivuuHomeTitle(0x0004003000000000ULL+i);
	assert(matched == 6 && !mivuuHomeTitle(0x0004000000008202ULL));
	assert(mivuuHomeTitle(0x0004003000008202ULL) && mivuuHomeTitle(0x0004003000009802ULL));
	puts("HOME options passed");
}
