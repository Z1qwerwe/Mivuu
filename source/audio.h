#pragma once
#include "media.h"
bool audioInit(void); // false: kein DSP (dspfirm.cdc fehlt)
void audioUpdate(void);               // einmal pro Frame, blendet Musik unter Hover-Sounds ab
void audioHover(Pcm *pcm);            // uebernimmt den Puffer
void audioStopHover(void);
void audioTick(bool confirm);
void audioSetup(bool on);              // die Einrichtung hat ihre eigene Musik; darf auch vor audioInit kommen
void audioPause(bool on);              // ebenso
bool audioPaused(void);
const char *audioTrackName(void);     // NULL: laeuft nicht
void audioLock(bool on);               // um jedes linearAlloc und linearFree herum
void audioExit(void);

// Eigene Musik (Dateien von der SD-Karte)
bool audioPlay(const char *path);      // NULL: zurueck zur eingebauten Musik
bool audioOwn(void);
int audioOwnEnd(void);                 // 1: Song zu Ende, -1: nicht abspielbar; meldet es nur einmal
void audioTime(float *now, float *length);
void audioSeek(float to);
int audioWave(float *out, int n);      // die naechsten n Werte, mono; liefert die Rate, 0: Stille

void audioTheme(const char *dir);
