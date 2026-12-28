// HOME owns the two-screen power UI. Leave the underlying page and its
// selection intact until the user returns or confirms on the touchscreen.
static bool powerVisible, powerClosing, powerStopping, powerKnown, powerError;
enum { POWER_FRAMES=14 };
static unsigned powerFrame;
static Title powerGame;
static int powerTouch;
static u64 powerUntil;

static void powerLine(float x,float y,float x2,float y2,float width,u32 color)
{
    C2D_DrawLine(x,y,color,x2,y2,color,width,0);
}

static void powerPanel(float x,float y,float w,float h)
{
    const u32 fill=lookDark ? C2D_Color32(32,32,44,255) : C2D_Color32(248,248,253,255);
    const float r=14;
    C2D_DrawRectSolid(x+r,y,0,w-2*r,h,fill);
    C2D_DrawRectSolid(x,y+r,0,w,h-2*r,fill);
    for (int i=0;i<4;i++)
        C2D_DrawCircleSolid((i&1)?x+w-r:x+r,(i&2)?y+h-r:y+r,0,r,fill);
}

static void powerTop(void)
{
    backdrop(400);
    if (cfg.theme==THEME_LOCAL && themeReady)
        C2D_DrawRectSolid(0,0,0,400,240,lookDark?C2D_Color32(12,14,22,80):C2D_Color32(248,248,255,90));
    powerPanel(14,8,372,224);
    text(T("Funktionen im Standby-Modus"),200,26,NORMAL,346,1,INK);
    const char *lines[] = {T("Schritte zählen und"),T("Spielmünzen sammeln"),
        "StreetPass",T("Inhalte über SpotPass"),T("empfangen")};
    const int positions[] = {54,74,100,126,146};
    for (int i=0;i<5;i++) {
        if (i==0 || i==2 || i==3) C2D_DrawCircleSolid(91,positions[i],0,2.2f,SOFT);
        text(lines[i],105,positions[i],NORMAL,274,0,INK);
    }
    powerLine(32,170,368,170,1,(SOFT & 0xffffff) | 0x65000000);
    text(T("Zuklappen für den Standby-Modus."),200,190,NORMAL,348,1,INK);
    text(T("Aufklappen für das HOME-Menü."),200,212,NORMAL,348,1,INK);
}

static void powerBottom(void)
{
    // Use the theme's uninterrupted background, without the launcher dock.
    if (cfg.theme==THEME_LOCAL && themeReady) {
        backdrop(320);
        C2D_DrawRectSolid(0,0,0,320,240,lookDark?C2D_Color32(12,14,22,80):C2D_Color32(248,248,255,90));
    } else {
        C2D_ViewTranslate(-40,0);
        backdrop(400);
        C2D_ViewTranslate(40,0);
    }
    if (powerError || powerGame.id) powerPanel(12,123,296,111);
    else powerPanel(12,151,296,83);
    if (powerError)
        text(T("Ausschalten fehlgeschlagen."),160,143,SMALL,272,1,INK);
    else if (powerGame.id)
        text(T("Ungespeichertes geht verloren."),160,143,SMALL,272,1,INK);
    C2D_Image row = C2D_SpriteSheetGetImage(sheet,powerTouch==1 ? sheet_rowsel_idx : sheet_row_idx);
    const float scale = 180.0f/284;
    C2D_DrawImageAt(row,160-150*scale,160,0,NULL,scale,1);
    const char *label = powerStopping ? T("Wird ausgeschaltet ...") : (english ? "Power Off" : T("Ausschalten"));
    float x = roundf(160 - (textWidth(label,NORMAL)+21)/2);
    // Power symbol and HOME key use the current theme ink.
    for (int i=0;i<22;i++) {
        float a = -0.99f+i*0.233f, b = a+0.233f;
        powerLine(x+7+6*cosf(a),181+6*sinf(a),x+7+6*cosf(b),181+6*sinf(b),2,INK);
    }
    powerLine(x+7,172,x+7,180,2,INK);
    text(label,x+21,180,NORMAL,155,0,INK);
    powerLine(28,204,292,204,1,(SOFT & 0xffffff) | 0x65000000);
    const char *back = T("Zurück zum HOME-Menü");
    x = roundf(160-(textWidth(back,NORMAL)+21)/2);
    powerLine(x,220,x+7,214,2,INK);
    powerLine(x+7,214,x+14,220,2,INK);
    C2D_DrawRectSolid(x+2,219,0,10,7,INK);
    text(back,x+21,220,NORMAL,266,0,INK);
}

// Slide the themed page over the existing scene. Both eyes and the touch
// display use the same frame counter, advanced once per UI iteration.
static void drawPower(bool topScreen)
{
    if (!powerVisible) return;
    float t=(float)powerFrame/POWER_FRAMES;
    float amount=t*t*(3-2*t);
    float y=roundf(240*(1-amount));
    float w=topScreen ? 400 : 320;
    layer(0);
    if (y>0) {
        C2D_DrawRectSolid(0,0,0,w,y,C2D_Color32(0,0,0,(u8)(96*amount)));
        const u32 clear=C2D_Color32(0,0,0,0), shade=C2D_Color32(0,0,0,60);
        C2D_DrawRectangle(0,y-12,0,w,12,clear,clear,shade,shade);
    }
    C2D_ViewTranslate(0,y);
    if (topScreen) powerTop(); else powerBottom();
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
