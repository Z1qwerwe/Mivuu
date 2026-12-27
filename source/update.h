// Neue Version von GitHub holen: suchen, laden, pruefen, bereitlegen. Getauscht wird erst beim Beenden, solange laeuft die alte Datei noch.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RELEASE "4.1" // oeffentliche Version, der Tag des Releases auf GitHub ist v3. Beim naechsten Release erhoehen, dazu VERSION in home.h
#define UPDATE_ZIP "Mivuu-SD.zip"

typedef struct { char tag[24], url[256], sha[65]; size_t size; } Update; // tag ohne das v
typedef enum { UP_OK, UP_NET, UP_BROKEN, UP_CARD, UP_MEMORY } UpdateError;

int updateNumber(const char *tag);                     // "v3.1" -> 3001, 0: keine Version
bool updateParse(const char *json, Update *u);         // Antwort von GitHub, false: kein brauchbares Release
UpdateError updateUnpack(const uint8_t *zip, size_t size, const char *dir); // prueft alles und legt es in dir bereit
bool updateApply(const char *dir, const char *to);     // Bereitgelegtes einsetzen, true: es gab etwas Neueres
bool updateCheck(Update *u, int *status);              // nur im Netzwerk-Thread. false: siehe status
UpdateError updateLoad(const Update *u, const char *dir, volatile int *percent, volatile int *step, int *status);
