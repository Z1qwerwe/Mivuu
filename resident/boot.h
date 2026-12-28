#pragma once
#include <3ds.h>
void residentBoot(const char *stage, Result rc);
void residentStartBackgroundServices(void);
void residentShowDisplays(void);
void residentCheckFramebuffers(void);
void residentMark(const char *stage, u32 frame);
void residentStartMonitor(bool audio);
void residentStopMonitor(void);
void residentAppletLog(const char *stage, Result value, bool begin);
