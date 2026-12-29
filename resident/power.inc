// HOME owns the two-screen power UI. Leave the underlying page and its
// selection intact until the user returns or confirms on the touchscreen.
static bool powerVisible, powerClosing, powerStopping, powerKnown, powerError;
enum { POWER_FRAMES=12 };
static unsigned powerFrame;
static Title powerGame;
static int powerTouch;
static u64 powerUntil;

static void powerLine(float x,float y,float x2,float y2,float width,u32 color)
{
    C2D_DrawLine(x,y,color,x2,y2,color,width,0);
}

// Tile the rounded panel without overlapping translucent primitives.
static void powerPanel(float x,float y,float w,float h,float opacity)
{
    const u8 a=(u8)(255*opacity);
    const u32 fill=lookDark ? C2D_Color32(32,32,44,a) : C2D_Color32(248,248,253,a);
    const float r=14;
    C2D_DrawRectSolid(x+r,y,0,w-2*r,h,fill);
    C2D_DrawRectSolid(x,y+r,0,r,h-2*r,fill);
    C2D_DrawRectSolid(x+w-r,y+r,0,r,h-2*r,fill);
    for (int i=0;i<4;i++) {
        const float cx=(i&1)?x+w-r:x+r, cy=(i&2)?y+h-r:y+r;
        const float rx=(i&1)?r:-r, ry=(i&2)?r:-r;
        float px=cx+rx, py=cy;
        for (int j=1;j<=8;j++) {
            float angle=j*1.57079633f/8;
            float nx=cx+rx*cosf(angle), ny=cy+ry*sinf(angle);
            C2D_DrawTriangle(cx,cy,fill,px,py,fill,nx,ny,fill,0);
            px=nx; py=ny;
        }
    }
}

static u32 powerTint(u32 color, float opacity)
{
    return (color & 0xffffff) | ((u32)((color >> 24)*opacity)<<24);
}

static void powerTop(float panel, float opacity)
{
    const u32 ink=powerTint(INK,opacity), soft=powerTint(SOFT,opacity);
    powerPanel(14,8,372,224,panel);
    text(T("Funktionen im Standby-Modus"),200,26,NORMAL,346,1,ink);
    const char *lines[] = {T("Schritte zählen und"),T("Spielmünzen sammeln"),
        "StreetPass",T("Inhalte über SpotPass"),T("empfangen")};
    const int positions[] = {54,74,100,126,146};
    for (int i=0;i<5;i++) {
        if (i==0 || i==2 || i==3) C2D_DrawCircleSolid(91,positions[i],0,2.2f,soft);
        text(lines[i],105,positions[i],NORMAL,274,0,ink);
    }
    powerLine(32,170,368,170,1,powerTint((SOFT & 0xffffff) | 0x65000000,opacity));
    text(T("Zuklappen für den Standby-Modus."),200,190,NORMAL,348,1,ink);
    text(T("Aufklappen für das HOME-Menü."),200,212,NORMAL,348,1,ink);
}

static void powerBottom(float panel, float opacity)
{
    const u32 ink=powerTint(INK,opacity);
    if (powerError || powerGame.id) powerPanel(12,123,296,111,panel);
    else powerPanel(12,151,296,83,panel);
    if (powerError)
        text(T("Ausschalten fehlgeschlagen."),160,143,SMALL,272,1,ink);
    else if (powerGame.id)
        text(T("Ungespeichertes geht verloren."),160,143,SMALL,272,1,ink);
    C2D_Image row = C2D_SpriteSheetGetImage(sheet,powerTouch==1 ? sheet_rowsel_idx : sheet_row_idx);
    const float scale = 180.0f/284;
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint,opacity);
    C2D_DrawImageAt(row,160-150*scale,160,0,&tint,scale,1);
    const char *label = powerStopping ? T("Wird ausgeschaltet ...") : (english ? "Power Off" : T("Ausschalten"));
    float x = roundf(160 - (textWidth(label,NORMAL)+21)/2);
    // Power symbol and HOME key use the current theme ink.
    for (int i=0;i<22;i++) {
        float a = -0.99f+i*0.233f, b = a+0.233f;
        powerLine(x+7+6*cosf(a),181+6*sinf(a),x+7+6*cosf(b),181+6*sinf(b),2,ink);
    }
    powerLine(x+7,172,x+7,180,2,ink);
    text(label,x+21,180,NORMAL,155,0,ink);
    powerLine(28,204,292,204,1,powerTint((SOFT & 0xffffff) | 0x65000000,opacity));
    const char *back = T("Zurück zum HOME-Menü");
    x = roundf(160-(textWidth(back,NORMAL)+21)/2);
    powerLine(x,220,x+7,214,2,ink);
    powerLine(x+7,214,x+14,220,2,ink);
    C2D_DrawRectSolid(x+2,219,0,10,7,ink);
    text(back,x+21,220,NORMAL,266,0,ink);
}

static float powerEase(float t)
{
    t=fminf(1,fmaxf(0,t));
    return t*t*(3-2*t);
}

// Fade the grid into the stationary theme. Each panel settles around its
// own center, with the action anchored on the actual Power Off target.
static void drawPower(bool topScreen)
{
    if (!powerVisible || !powerFrame) return;
    float t=(float)powerFrame/POWER_FRAMES;
    float background=powerEase(t*1.35f);
    float panel=powerEase(t*1.4f-0.12f);
    float content=powerEase(t*1.5f-0.5f);
    float scale=1-0.055f*(1-t)*(1-t);
    float cx=topScreen ? 200 : 160, cy=topScreen ? 120 : 180;
    layer(0);
    if (cfg.theme==THEME_LOCAL && themeReady) {
        drawBackdrop(cx*2,background);
        u32 veil=lookDark?C2D_Color32(12,14,22,80):C2D_Color32(248,248,255,90);
        C2D_DrawRectSolid(0,0,0,cx*2,240,powerTint(veil,background));
    } else {
        // Crop the top background on the touch screen to omit the dock.
        if (!topScreen) C2D_ViewTranslate(-40,0);
        drawBackdrop(400,background);
        layer(0);
    }
    C2D_ViewTranslate(cx*(1-scale),cy*(1-scale));
    C2D_ViewScale(scale,scale);
    if (topScreen) powerTop(panel,content); else powerBottom(panel,content);
    layer(0);
}

static void powerOff(void)
{
    Title current;
    if (!powerKnown || !residentCurrent(&current) || (current.id && !sameTitle(powerGame,current))) {
        powerError = true;
        return;
    }
    if (current.id && !closePaused(current)) {
        powerError = true;
        return;
    }
    diskFlush();
    Result rc = ptmSysmInit();
    if (R_SUCCEEDED(rc)) {
        rc = PTMSYSM_ShutdownAsync(5000000000ULL);
        ptmSysmExit();
    }
    if (R_FAILED(rc)) {
        powerError = true;
        residentBoot("power off error",rc);
    } else powerStopping = true;
}

static bool powerInput(void)
{
    if (residentPowerPressed() && !powerVisible) {
        // Consume the HOME edge that accompanied the transfer. Only a fresh
        // press may dismiss this screen or resume the suspended application.
        residentHomePressed();
        if (motion!=PAUSING) cancelMotion();
        powerGame = (Title){0};
        powerKnown = residentCurrent(&powerGame);
        powerVisible = true;
        powerClosing = powerError = false;
        powerFrame = 0;
        powerTouch = 0;
        powerUntil = osGetTime()+250;
        closeAfterFade = (Title){0};
        launchItem = -1;
        launchTime = 0;
        audioTick(false);
        return true;
    }
    if (!powerVisible) return false;
    hidScanInput();
    if (powerStopping) return true;
    if (residentHomePressed() && !powerClosing) {
        powerClosing = true;
        powerTouch = 0;
        audioTick(false);
    }
    if (motion==PAUSING && ++motionFrame>=MOTION_FRAMES) cancelMotion();
    if (powerClosing) {
        if (powerFrame) powerFrame--;
        if (!powerFrame) powerVisible=false;
        return true;
    }
    if (powerFrame<POWER_FRAMES) {
        powerFrame++;
        return true;
    }
    if (powerError) return true;
    if (hidKeysHeld() & KEY_TOUCH) {
        touchPosition t;
        hidTouchRead(&t);
        int hit = t.px>=70 && t.px<250 && t.py>=165 && t.py<195 ? 1 : 0;
        if ((hidKeysDown() & KEY_TOUCH) && osGetTime()>=powerUntil) powerTouch = hit;
        if (powerTouch != hit) powerTouch = 0;
    } else if (hidKeysUp() & KEY_TOUCH) {
        int hit = powerTouch;
        powerTouch = 0;
        if (hit==1) powerOff();
    }
    return true;
}
