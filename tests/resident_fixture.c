// Emulator only. Supply two titles to the real UI without touching any installed game.
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "titles.h"
#include "session.h"
static Title current = {0x000400000f930000ULL, MEDIATYPE_SD};
void __real_titlesLoad(const char*,void (*)(void));
void __wrap_titlesLoad(const char *cache, void (*progress)(void)) {
    __real_titlesLoad(cache,progress);
    const int n=gameCount+DOCK+PICTURES+FOLDERS+2;
    items=realloc(items,(n+2)*sizeof(Item));
    memmove(items+2,items,n*sizeof(Item));
    memset(items,0,2*sizeof(Item));
    gameCount+=2;
    for(int i=0;i<2;i++) {
        items[i].id=i?0x000400000fb1a000ULL:current.id;
        items[i].media=MEDIATYPE_SD;
        strcpy(items[i].name,i?"NSA":"Boundless Vol. III");
        snprintf(items[i].dir,sizeof items[i].dir,"games/%016llX",items[i].id);
    }
}
bool __wrap_residentCurrent(Title *out) { *out=current;return true; }
Result __wrap_AM_GetTitleInfo(FS_MediaType media,u32 count,u64 *id,AM_TitleInfo *out) {
    out->titleID=*id;return 0;
}
// Distinct LCD color bars with a white mark in the upper left.
static unsigned resumes;
static bool fakePower;
static unsigned untilHome;
bool __wrap_residentHomePressed(void) {
    // Allow time to exercise B and A, then inject one HOME edge.
    return untilHome && !--untilHome;
}
bool __wrap_residentPowerPressed(void) {
    bool result=fakePower;
    if (result) untilHome=120;
    fakePower=false;
    return result;
}
static void colorBars(void) {
    aptCaptureBufInfo info={.size=0x5a000,.top={0x28000,0x28000,2},.bottom={0,0,2}};
    u16 *pixels=calloc(1,info.size);
    if (!pixels) return;
    for (unsigned i=0;i<2;i++) {
        unsigned w=i?320:400;
        u16 *out=pixels+(i?0:0x14000);
        for (unsigned x=0;x<w;x+=8) for (unsigned y=0;y<240;y+=8) {
            u16 color=x<24 && y<24 ? 0xffff : x<w/2 ? (i?0x001f:0xf800) : 0x07e0;
            for (unsigned j=0;j<64;j++) out[x*256+(232-y)*8+j]=color;
        }
    }
    residentCapture(&info,(u8*)pixels);
    free(pixels);
}
Result __wrap_residentTransfer(HomeAction action,Title t) {
    FILE *f=fopen("sdmc:/3ds/Mivuu/test-actions","a");
    if (f) { fprintf(f,"%d %016llX\n",action,t.id);fclose(f); }
    if (action==RESUME_TITLE) {
        colorBars();
        bool held=residentHoldScreens();
        FILE *trace=fopen("sdmc:/3ds/Mivuu/test-hold","a");
        if (trace) { fprintf(trace,"%d\n",held); fclose(trace); }
        if (++resumes==2) fakePower=true;
    } else residentCapture(NULL,NULL);
    current=action==CLOSE_TITLE?(Title){0}:t;
    return 0;
}
