// Included by main.c so resident HOME uses the same tiles, folders and touch UI.
static Session session;
static int pendingItem = -1;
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

static void beginSelected(void)
{
    if (!validSelection()) { say("Title unavailable"); return; }
    launchItem = pendingItem;
    launchTime = 0;
    saveLast(launchItem);
}

static void residentSelect(int i)
{
    if (!residentCurrent(&session.paused)) { say("Cannot check suspended game"); return; }
    Title target = {items[i].id, items[i].media};
    if (sameTitle(target, session.paused)) { resumePaused(); return; }
    if ((target.id>>32) != 0x00040000) { say("Unsupported title type"); return; }
    pendingItem = i;
    HomeAction action = selectTitle(&session,target);
    if (action == START_TITLE) beginSelected();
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
    if (!closePaused(current)) return;
    beginSelected();
}
