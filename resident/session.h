#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct { uint64_t id; uint8_t media; } Title;
typedef enum { NO_ACTION, START_TITLE, RESUME_TITLE, CONFIRM_SWITCH, CLOSE_TITLE } HomeAction;
typedef struct { Title paused, next; bool prompt; } Session;
static inline bool sameTitle(Title a, Title b) {
    return a.id && a.id == b.id && a.media == b.media;
}
static inline HomeAction selectTitle(Session *s, Title t) {
    if (!t.id || s->prompt) return NO_ACTION;
    s->next = t;
    if (!s->paused.id) return START_TITLE;
    if (sameTitle(t, s->paused)) return RESUME_TITLE;
    s->prompt = true;
    return CONFIRM_SWITCH;
}
static inline HomeAction decide(Session *s, bool yes, Title stillRunning) {
    if (!s->prompt) return NO_ACTION;
    s->prompt = false;
    if (yes && sameTitle(s->paused, stillRunning)) return CLOSE_TITLE;
    s->next = (Title){0};
    return NO_ACTION;
}
#ifdef __3DS__
Result residentLaunchApplet(NS_APPID id,void *buf,size_t size,Handle handle);
Result residentTransfer(HomeAction action, Title t);
bool residentHomePressed(void);
bool residentPowerPressed(void);
void residentFrameSubmitted(void);
void residentFrameReady(void);
bool residentRedrawing(void);
bool residentCurrent(Title *out);
void residentCapture(const aptCaptureBufInfo *info,const u8 *pixels);
bool residentPresentCapture(void);
bool residentHoldScreens(void);
void residentReleaseScanout(void);
#endif
