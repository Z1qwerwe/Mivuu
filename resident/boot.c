#include "boot.h"
#include <3ds/archive.h>
#include <stdio.h>
#include <string.h>

// Close each record before the next potentially blocking startup operation.
static LightLock traceLock = 1;

static void traceRecord(const char *path, u64 *offset, const char *stage, Result rc)
{
    Handle file;
    if (R_FAILED(FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY,""),
            fsMakePath(PATH_ASCII,path), FS_OPEN_CREATE | FS_OPEN_WRITE, 0))) return;
    LightLock_Lock(&traceLock);
    if (!*offset) FSFILE_SetSize(file,0);
    char line[96];
    int n = snprintf(line,sizeof line,"%08lX %s\n",(unsigned long)(u32)rc,stage);
    u32 wrote = 0;
    if (n > 0 && (size_t)n < sizeof line &&
        R_SUCCEEDED(FSFILE_Write(file,&wrote,*offset,line,n,FS_WRITE_FLUSH))) *offset += wrote;
    FSFILE_Close(file);
    LightLock_Unlock(&traceLock);
}

void residentBoot(const char *stage, Result rc)
{
    static u64 offset;
    traceRecord("/3ds/Mivuu/resident-boot.log",&offset,stage,rc);
}

// Only the UI thread writes this trace. A reboot leaves the last attempt
// intact until another system applet is opened. Never record message data.
void residentAppletLog(const char *stage, Result rc, bool begin)
{
    static u64 offset;
    if (begin) offset = 0;
    if (offset < 4096) traceRecord("/3ds/Mivuu/resident-applet.log",&offset,stage,rc);
}

// Nintendo HOME starts these system titles after APT wake. PM selects
// the New 3DS variant when installed. Never launch them from a normal app.
static void launchModules(const u16 *ids, size_t count)
{
    Result rc = nsInit();
    residentBoot("nsInit",rc);
    if (R_FAILED(rc)) return;
    for (size_t i = 0; i < count; ++i) {
        char stage[40];
        snprintf(stage,sizeof stage,"NS launch %04X",ids[i]);
        u32 pid = 0;
        rc = NS_LaunchTitle(0x0004013000000000ULL | ids[i],0,&pid);
        residentBoot(stage,rc);
    }
    nsExit();
}

void residentStartBackgroundServices(void)
{
    static const u16 ids[] = {
        0x2d02,0x2e02,0x2902,0x2f02,0x2602,0x2402,0x3202,
        0x3402,0x3802,0x3502,0x2b02,0x2c02,0x2802
    };
    launchModules(ids,sizeof ids / sizeof *ids);
}

static void checkService(const char *name)
{
    bool ready = false;
    Result rc;
    for (int i = 0; i < 100; ++i) {
        rc = srvIsServiceRegistered(&ready,name);
        if (R_FAILED(rc) || ready) break;
        svcSleepThread(10000000);
    }
    residentBoot(name,R_FAILED(rc) ? rc : ready ? 0 : -1);
}

// The normal libctru startup waits for APT before opening the filesystem.
// Mount first so a missing wake event leaves evidence on the next boot.
void __appInit(void)
{
    Result srv = srvInit();
    Result fs = fsInit();
    Result sd = archiveMountSdmc();
    residentBoot("srvInit",srv);
    residentBoot("fsInit",fs);
    residentBoot("archiveMountSdmc",sd);
    residentBoot("aptInit",aptInit());
    // libctru initializes ir:rst inside hidInit on New 3DS, so bring
    // forward the second group through IR before requesting input.
    static const u16 core[] = {0x1d02,0x1802,0x1a02,0x1502,0x1c02};
    static const u16 input[] = {0x2702,0x1602,0x2002,0x3302};
    bool registered = false;
    Result probe = srvIsServiceRegistered(&registered,"hid:USER");
    residentBoot(registered ? "HID present before NS" : "HID absent before NS",probe);
    launchModules(core,sizeof core / sizeof *core);
    launchModules(input,sizeof input / sizeof *input);
    checkService("hid:USER");
    checkService("hid:SPVR");
    checkService("ir:rst");
    checkService("gsp::Gpu");
    bool isNew = false;
    Result model = APT_CheckNew3DS(&isNew);
    residentBoot(isNew ? "New 3DS input" : "standard input",model);
    residentBoot("hidInit",hidInit());
}

// A cold-boot HOME has no previous foreground application to light the panels.
// Do this once after the first rendered background, never on an ordinary lid close.
void residentShowDisplays(void)
{
    u8 open = 0;
    Result rc = PTMU_GetShellState(&open);
    residentBoot(open ? "lid open" : "lid state unknown or closed",rc);
    if (R_SUCCEEDED(rc) && !open) return;
    rc = gspLcdInit();
    residentBoot("gspLcdInit",rc);
    if (R_SUCCEEDED(rc)) {
        residentBoot("power on both backlights",GSPLCD_PowerOnAllBacklights());
        residentBoot("enable 3D indicator control",GSPLCD_SetLedForceOff(false));
        for (int i = 0; i < 2; ++i) {
            u32 level = 0;
            rc = GSPLCD_GetBrightness(i ? GSPLCD_SCREEN_BOTTOM : GSPLCD_SCREEN_TOP,&level);
            residentBoot(i ? "bottom brightness" : "top brightness",R_FAILED(rc) ? rc : (Result)level);
        }
        gspLcdExit();
    }
    gspWaitForVBlank();
    residentBoot("clear LCD black fill",GSPGPU_SetLcdForceBlack(0));
}

// Sample a completed back buffer before beginning the next frame. Record only
// whether colors vary, never screen contents. This cannot prove panel visibility.
void residentCheckFramebuffers(void)
{
    for (int i = 0; i < 2; ++i) {
        gfxScreen_t screen = i ? GFX_BOTTOM : GFX_TOP;
        u16 w = 0, h = 0;
        const u8 *buf = gfxGetFramebuffer(screen,GFX_LEFT,&w,&h);
        u32 bpp = gspGetBytesPerPixel(gfxGetScreenFormat(screen));
        if (!buf || !w || !h || !bpp) { residentBoot("invalid framebuffer",-1); continue; }
        // Resident scanout buffers are in uncached VRAM.
        residentBoot(i ? "bottom swap pending" : "top swap pending",gspIsPresentPending(screen));
        u32 different = 0;
        for (u32 j = 0; j < (u32)w*h; j += 127)
            if (memcmp(buf,buf+j*bpp,bpp)) different++;
        residentBoot(i ? "bottom varied samples" : "top varied samples",different);
    }
}

// An independent sampler records where the UI is waiting even if it never
// reaches the next checkpoint. Stop after startup or before DSP teardown.
static Thread monitor;
static const char *phase = "startup";
static u32 currentFrame;
static bool stopping, withDsp;

void residentMark(const char *stage, u32 frame)
{
    __atomic_store_n(&currentFrame,frame,__ATOMIC_RELAXED);
    __atomic_store_n(&phase,stage,__ATOMIC_RELEASE);
}

static void sampleStartup(void *unused)
{
    (void)unused;
    for (unsigned n = 1; n <= 120; ++n) {
        svcSleepThread(100000000LL);
        if (__atomic_load_n(&stopping,__ATOMIC_ACQUIRE)) return;
        if (n != 5 && n != 20 && n != 60 && n != 120) continue;
        const char *where = __atomic_load_n(&phase,__ATOMIC_ACQUIRE);
        u32 at = __atomic_load_n(&currentFrame,__ATOMIC_RELAXED);
        char label[64];
        snprintf(label,sizeof label,"UI +%ums frame %lu at %s",n*100,(unsigned long)at,where);
        residentBoot(label,withDsp ? ndspGetFrameCount() : 0);
        if (withDsp) residentBoot("music left sample",ndspChnGetSamplePos(0));
    }
}

void residentStartMonitor(bool audio)
{
    withDsp = audio;
    s32 priority = 0x30;
    svcGetThreadPriority(&priority,CUR_THREAD_HANDLE);
    monitor = threadCreate(sampleStartup,NULL,16*1024,priority,-2,false);
    residentBoot("startup sampler",monitor ? 0 : -1);
}

void residentStopMonitor(void)
{
    if (!monitor) return;
    __atomic_store_n(&stopping,true,__ATOMIC_RELEASE);
    threadJoin(monitor,U64_MAX);
    threadFree(monitor);
    monitor = NULL;
}
