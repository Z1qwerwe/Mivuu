// Mivuu als HOME-Menue: Autostart ueber Luma und HOME-Taste im Spiel
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define VERSION 41 // interne Nummer, muss mit jedem Update steigen. Oeffentlich ist das Version 4

bool iniGet(const char *ini, const char *key, char *out, size_t cap);
bool iniSet(char *ini, size_t cap, const char *key, const char *value); // false: Schluessel fehlt oder kein Platz

bool homeOn(void);
const char *homeEnable(const char *self);              // NULL: hat geklappt, sonst der Grund
const char *homeDisable(void);
void homeRefresh(const char *self);        // nach einem Update die Kopie in boot.3dsx erneuern
bool homeOutdated(const char *self);       // laeuft als alte Kopie, die neue liegt schon im Ordner
void homeLeave(const char *self);          // nach romfsExit: diese Kopie dann austauschen
void homeNew(void);                        // nach einem Update aus dem Netz: Autostart nimmt sofort die neue Version
bool homeStuck(const char *self);          // true: Autostart haengt immer wieder und ist jetzt aus, gleich beenden
void homeStep(int step);                   // Startschritt merken, homeCode() zeigt den vom letzten Mal
void homeStarted(void);                    // das erste Bild ist da
const char *homeCode(void);                // wie weit das HOME-Plugin im letzten Spiel kam, NULL: unbekannt
bool homeMenuUp(void);                     // laeuft Nintendos HOME-Menue im Hintergrund? Ohne startet kein Spiel
void homeWatch(uint64_t title);            // vor dem Spielstart: HOME fuehrt zurueck
typedef enum { TRACK_MISSING, TRACK_LUMA, TRACK_OFF, TRACK_FAILED, TRACK_ON } TrackState;
TrackState trackState(void);               // Modul von "3DS Achievements": fehlt, in Luma gesperrt, abgeschaltet, startet nicht, laeuft
void trackStart(void);                     // nach jedem Einschalten einmal noetig, mehrmals aufrufen schadet nicht
const char *trackAllow(void);              // Lumas Schalter fuer Module setzen und "abgeschaltet" aufheben. NULL: ging, sonst der Grund
void hbStart(const char *path);            // danach das Programm beenden, Luma startet dann path
const char *hbMenuPath(void);
