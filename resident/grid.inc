// Included by main.c so resident HOME uses the same tiles, folders and touch UI.
static Session session;
static int pendingItem = -1;
static Title closeAfterFade;
static void switchMenu(void);
static const char *pausedName(void)
{
    for (int i=0; i<gameCount; ++i)
        if (sameTitle(session.paused, (Title){items[i].id, items[i].media})) return items[i].name;
    return session.paused.media == MEDIATYPE_GAME_CARD ? "Game card" : "Current game";
}

static bool validSelection(void)
{
    if (pendingItem < 0 || !sameTitle(session.next,
        (Title){items[pendingItem].id, items[pendingItem].media})) return false;
    if (pendingItem == CARD_ITEM && !cardInserted()) return false;
    AM_TitleEntry info;
    return R_SUCCEEDED(AM_GetTitleInfo(session.next.media, 1, &session.next.id, &info))
        && info.titleID == session.next.id;
}

static void transfer(HomeAction action, Title title)
{
    netNote("HOME transfer %d %016llX", action, title.id);
    Result r = residentTransfer(action, title);
    nextTitleScan = 0;
    titleEpoch++;
    netNote("HOME return %08lX LCDs %d", (u32)r,captureReady ? (stereoCapture?3:2) : 0);
    Title now;
    if (residentCurrent(&now)) {
        session.paused = now;
        if (R_SUCCEEDED(r) && sameTitle(now,title)) {
            capturedGame=captureReady ? now : (Title){0};
            motion=PAUSING;
            motionFrame=0;
        }
    }
    hidScanInput();
    if (R_FAILED(r)) {
        char msg[56];
        snprintf(msg,sizeof msg,"HOME transition failed (%08lX)", (u32)r);
        say(msg);
    }
}

static void resumePaused(void)
{
    if (!sameTitle(capturedGame,session.paused)) capturedGame=(Title){0};
    motion=RESUMING;
    motionFrame=0;
}

static bool advanceMotion(void)
{
    if (motion==STILL) return false;
    if (motionFrame++ >= MOTION_FRAMES) {
        bool resume=motion==RESUMING;
        cancelMotion();
        if (resume) {
            C3D_FrameSync();
            transfer(RESUME_TITLE,session.paused);
        }
    }
    return true;
}

static void beginSelected(Title closing)
{
    if (!validSelection()) { say("Title unavailable"); return; }
    closeAfterFade = closing;
    launchItem = pendingItem;
    launchTime = 0;
    if (!closing.id) saveLast(launchItem);
}

static void residentSelect(int i)
{
    if (!residentCurrent(&session.paused)) { say("Cannot check suspended game"); return; }
    Title target = {items[i].id, items[i].media};
    if (sameTitle(target, session.paused)) { resumePaused(); return; }
    if ((target.id>>32) != 0x00040000) { say("Unsupported title type"); return; }
    pendingItem = i;
    HomeAction action = selectTitle(&session,target);
    if (action == START_TITLE) beginSelected((Title){0});
    else if (action == CONFIRM_SWITCH) switchMenu();
}

static bool closePaused(Title current)
{
    netNote("HOME close %016llX", current.id);
    Result rc = residentTransfer(CLOSE_TITLE,current);
    netNote("HOME close return %08lX", (u32)rc);
    hidScanInput();
    if (R_FAILED(rc) || !residentCurrent(&current) || current.id) {
        say("Game did not close.");
        return false;
    }
    session.paused = current;
    return true;
}

static void finishSwitch(bool yes)
{
    Title current = {0};
    if (yes && (!validSelection() || !residentCurrent(&current) || !sameTitle(current,session.paused))) {
        say("Title changed. Switch cancelled.");
        yes = false;
    }
    if (decide(&session,yes,current) != CLOSE_TITLE) return;
    // Closing hands the LCDs to APT. Animate the launch while we still
    // own both screens instead of cutting straight from the prompt to black.
    beginSelected(current);
}

static void finishLaunch(void)
{
    Title closing = closeAfterFade;
    closeAfterFade = (Title){0};
    launchItem = -1;
    launchTime = 0;
    if (!validSelection()) { say("Title unavailable"); return; }
    if (closing.id) {
        // Wait for the final black frame on both LCDs before giving up GSP.
        C3D_FrameSync();
        for (int i=0; i<3; ++i) {
            gspWaitForVBlank();
            if (!gspIsPresentPending(GSP_SCREEN_TOP) && !gspIsPresentPending(GSP_SCREEN_BOTTOM)) break;
            if (i==2) { say("Display busy. Switch cancelled."); return; }
        }
        Title current;
        if (!residentCurrent(&current) || !sameTitle(current,closing) || !validSelection()) {
            say("Title changed. Switch cancelled.");
            return;
        }
        if (!closePaused(current)) return;
        // APT may restore HOME with its LCDs masked. Keep drawing the last
        // black frame until residentFrameReady has safely lifted the mask.
        // The next iteration rechecks the destination before starting it.
        launchItem = pendingItem;
        launchTime = LAUNCH_FRAMES;
        saveLast(launchItem);
        return;
    }
    transfer(START_TITLE,session.next);
}
