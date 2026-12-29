// Bild- und Audio-Dekodierung. Kein 3DS-Code, damit es auch am PC testbar ist.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define MAX_PIXELS (2048 * 1100) // Old 3DS: ein RGBA-Bild darf hoechstens ~9 MB belegen
#define TILE 128
#define TILE_SMALL 64
#define TILE_BYTES ((TILE * TILE + TILE_SMALL * TILE_SMALL) * 4)
#define HERO_W 400
#define HERO_H 240
#define HERO_TW 512
#define HERO_TH 256

typedef struct { int16_t *data; uint32_t frames, rate; int ch; } Pcm;

#define AVATAR 76
#define WIDE_W 126
#define WIDE_H 56
#define LOGO_W 256
#define LOGO_H 128
#define LOGO_BYTES (LOGO_W * LOGO_H * 4 + 8) // dahinter Breite und Hoehe

// Bilder kommen aus base.png/base.jpg oder aus dem Speicher (data != NULL).
typedef struct { const char *base; const uint8_t *data; size_t len; } ImageSrc;

// Ergebnis: malloc-Puffer im 3DS-Texturlayout, oder NULL.
uint32_t *tileFromImage(ImageSrc src, bool wide);             // 128er + 64er RGBA8; breit: 126x56 oben links in der 128er
uint32_t *tileFromIcon(const uint16_t *rgb565, int size);     // lineares Icon      -> 128er + 64er RGBA8
uint32_t *thumbFromMemory(const uint8_t *data, size_t len, int w, int h, bool fit); // w x h oben links in TILE x TILE
uint16_t *heroFromImage(ImageSrc src);                        // 512x256 RGB565
uint16_t *backdropFromTile(const uint32_t *tile);             // weich verlaufener Hintergrund aus einem Cover
uint32_t *logoFromImage(ImageSrc src);                        // 256x128 RGBA8, eingepasst
uint32_t *avatarFromImage(ImageSrc src);                     // AVATAR x AVATAR in TILE x TILE, unten kreisfoermig beschnitten
uint32_t *albumCover(ImageSrc src, uint8_t color[3][3]);      // wie tileFromImage, 128er mit runden Ecken, 64er rund
uint16_t *paperFromImage(ImageSrc src, int w, int h, int tw); // Zeichnung, RGB565-Textur mit Breite tw und Hoehe 128
uint8_t *paperPng(const uint16_t *px, int w, int h, int *len);
uint16_t *paperPixels(ImageSrc src, int w, int h);
bool artSave(const char *base, const uint8_t *data, size_t len); // PNG/JPG passend ablegen, altes Bild ersetzen
void artDelete(const char *base);
extern void (*artBusy)(bool);                                // true, bevor Dateien ersetzt werden: offene Animationen schliessen
// Einzelbild einer Animation als 16-Bit-Textur: Cover 128x128 RGBA5551, Hintergrund 256x128 RGB565, Logo 256x128 RGBA4.
void mediaSize(int kind, bool wide, int w, int h, int *dw, int *dh); // Groesse des Bilds in der Textur
void mediaFrame(const uint8_t *img, int w, int h, int kind, bool wide, uint16_t *out);
uint8_t *mediaPng(const uint8_t *img, int w, int h, int kind, bool wide, int *len); // Standbild dazu
void detile565(const uint16_t *src, uint16_t *dst, int size); // SMDH-Icon -> linear

// Animiertes WebP oder APNG. Animationen liegen fertig umgewandelt als <base>.anim auf der Karte.
#define ANIM_MAGIC 0x31414841
#define ANIM_BYTES (256 * 128 * 2)
typedef struct { uint32_t magic, frames, step, w, h; } AnimHead; // step: Millisekunden pro Bild
typedef enum { ANIM_OK, ANIM_NONE, ANIM_BIG, ANIM_CARD, ANIM_STOP } AnimError;
uint8_t *animFirst(const uint8_t *data, size_t len, int *w, int *h); // erstes Bild, reicht auch mit dem Anfang der Datei
AnimError animConvert(const char *src, const char *base, int kind, bool wide, volatile int *percent, const volatile bool *stop);

bool pcmFromBanner(const uint8_t *banner, size_t size, Pcm *out);
bool pcmFromFile(const char *base, Pcm *out);                 // base.wav / base.mp3

uint32_t *logoFromBanner(const uint8_t *banner, size_t size);
