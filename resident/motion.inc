// The application is suspended for the entire animation. Textures are
// private to HOME, kept only in RAM, and replaced on each new pause.
#include "capture.h"
static C3D_Tex pausedLCD[3];
static unsigned lcdCount;
// A temporary linear copy keeps both LCDs independent of HOME's VRAM writes.
// Keep it alive until GSP has scanned out the replacement on both displays.
static u16 *scanout;
static bool scanStereo, stereoCapture, captureReady;

void residentReleaseScanout(void)
{
    if (scanout) { audioLock(true); linearFree(scanout); audioLock(false); }
    scanout=NULL;
}

bool residentPresentCapture(void)
{
    if (!captureReady || !scanout) {
        residentReleaseScanout();
        return false;
    }
    u16 *bottom=scanout+400*240;
    u16 *right=scanStereo ? bottom+320*240 : scanout;
    u32 mode=GSP_RGB565_OES | BIT(8); // FCRAM, matching libctru's linear gfx mode
    gspPresentBuffer(GSP_SCREEN_TOP,0,scanout,right,480,mode|(scanStereo?BIT(5):BIT(6)));
    gspPresentBuffer(GSP_SCREEN_BOTTOM,0,bottom,bottom,480,mode);
    for (int n=0;n<3;n++) {
        gspWaitForVBlank();
        if (!gspIsPresentPending(GSP_SCREEN_TOP) && !gspIsPresentPending(GSP_SCREEN_BOTTOM))
            return true;
    }
    return false;
}
static Title capturedGame;
static enum { STILL, PAUSING, RESUMING } motion;
static unsigned motionFrame;
enum { MOTION_FRAMES=12 };

static void cancelMotion(void) { motion=STILL; motionFrame=0; }

void residentCapture(const aptCaptureBufInfo *info,const u8 *pixels)
{
    captureReady=false;
    capturedGame=(Title){0};
    stereoCapture=false;
    if (scanout || !info || !captureFits(info->size,info->top.leftOffset,400,info->top.format) ||
        !captureFits(info->size,info->bottom.leftOffset,320,info->bottom.format)) return;
    bool stereo=(info->is3D&255) && info->top.rightOffset!=info->top.leftOffset &&
        captureFits(info->size,info->top.rightOffset,400,info->top.format);
    unsigned count=stereo ? 3 : 2;
    while (lcdCount<count) {
        C3D_Tex *tex=&pausedLCD[lcdCount];
        audioLock(true);
        bool ok=linearSpaceFree()>=384*1024 && C3D_TexInit(tex,512,256,GPU_RGB565);
        audioLock(false);
        if (!ok) break;
        C3D_TexSetFilter(tex,GPU_LINEAR,GPU_LINEAR);
        memset(tex->data,0,512*256*2);
        lcdCount++;
    }
    if (lcdCount<2) return;
    stereoCapture=stereo && lcdCount==3;
    scanStereo=stereoCapture && osGet3DSliderState()>0;
    unsigned bytes=(scanStereo?1120u:720u)*240*2;
    audioLock(true);
    if (linearSpaceFree()>=bytes+64*1024) scanout=linearMemAlign(bytes,128);
    audioLock(false);
    for (unsigned i=0;i<(stereoCapture?3u:2u);i++) {
        unsigned offset=i==1?info->bottom.leftOffset:i==2?info->top.rightOffset:info->top.leftOffset;
        u16 *lcd=scanout && (i<2 || scanStereo) ? scanout+(i==0?0:i==1?400:720)*240 : NULL;
        rotateLCD(pausedLCD[i].data,lcd,pixels+offset,i==1?320:400,i==1?info->bottom.format:info->top.format);
        C3D_TexFlush(&pausedLCD[i]);
    }
    if (scanout && R_FAILED(GSPGPU_FlushDataCache(scanout,bytes))) residentReleaseScanout();
    // Both screens being completely black is common during title startup.
    // Prefer a short fade if there is no visible frame to zoom.
    for (unsigned screen=0;screen<2 && !captureReady;screen++) {
        const u16 *data=pausedLCD[screen].data;
        for (unsigned i=0;i<512*240;i+=127) {
            if (data[i]) { captureReady=true; break; }
        }
    }
}

static void drawMotion(unsigned screen)
{
    if (motion==STILL) return;
    float t=(float)motionFrame/MOTION_FRAMES;
    float progress=t*t*(3-2*t);
    float visibility=motion==RESUMING ? progress : 1-progress;
    float scale=0.86f+0.14f*visibility;
    unsigned w=screen==1 ? 320 : 400;
    layer(0);
    // Keep the last pixels legible through the start of the pullback.
    float alpha=visibility*(2-visibility);
    C2D_DrawRectSolid(0,0,0,w,240,C2D_Color32(0,0,0,(u8)((capturedGame.id?96:255)*alpha)));
    if (capturedGame.id) {
        const Tex3DS_SubTexture sub={w,240,0.5f/512,1-0.5f/256,(w-0.5f)/512,1-239.5f/256};
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint,C2D_Color32(255,255,255,(u8)(255*alpha)),0);
        C2D_Image image={&pausedLCD[screen==2 && !stereoCapture ? 0 : screen],&sub};
        C2D_DrawImageAt(image,w*(1-scale)/2,120*(1-scale),0,&tint,scale,scale);
    }
}
