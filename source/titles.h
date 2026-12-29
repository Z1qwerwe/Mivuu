#pragma once
#include <3ds.h>

typedef enum { ITEM_TITLE, ITEM_APPLET, ITEM_PICTURE, ITEM_FOLDER, ITEM_THEME, ITEM_CARD } ItemKind; // ITEM_CARD: leerer Steckplatz, mit Karte ist es ein ITEM_TITLE
typedef struct {
	u64 id;
	u8 media;
	ItemKind kind;
	NS_APPID applet;
	int glyph, small; // Sprites fuer Applets: gross und fuers Dock
	char name[128], publisher[96], dir[48];
	u16 *icon;        // linear RGB565, iconSize x iconSize
	int iconSize;
	u32 checkedEpoch;
	u64 checkAfter;
	int symbol;       // Ordner: gewaehltes Symbol, 0 = Vorschau der Spiele
	bool wide;        // Bild-Widget ueber zwei Spalten
} Item;

extern Item *items;   // Spiele/Programme, dann DOCK System-Applets, dann PICTURES Bild-Widgets, FOLDERS Ordner, 1 Theme, 1 Spielkarte
extern int gameCount;
#define DOCK 6
#define PICTURES 16
#define FOLDERS 16

// cache: Datei mit Namen und Icons vom letzten Mal, nur Neues wird aus den Spielen gelesen. progress laeuft nur dafuer.
void titlesLoad(const char *cache, void (*progress)(void));
void cardEmpty(Item *it);
bool cardLoad(Item *it); // eingesteckte 3DS- oder DS-Karte lesen, darf in jedem Thread laufen
u8 *exefsRead(const Item *it, const char *section, u32 maxSize, u32 *size);

// A scan owns only newly loaded icons. Existing icons stay with the live grid.
typedef struct {
	int *map; // old title index -> compacted index, -1 for removals
	int kept, added;
	Item *fresh;
	u64 *ids[2];
	u32 count[2];
} TitleScan;
bool titlesScan(TitleScan *scan);
void titlesFinishScan(TitleScan *scan, bool applied);

bool titleReadInstalled(const Item *current, Item *fresh);
