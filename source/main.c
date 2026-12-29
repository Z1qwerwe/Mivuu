// Mivuu - Launcher fuer den Nintendo 3DS (Luma3DS)
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include "audio.h"
#ifdef MIVUU_HOME
#include "home_mode.h"
#endif
#include "lang.h"
#include "awards.h"
#include "discord.h"
#include "friends.h"
#include "media.h"
#include "mii.h"
#include "juxt.h"
#include "play.h"
#include "home.h"
#include "update.h"
#include "disk.h"
#include "songs.h"
#include "cloud.h"
#include "notes.h"
#include "extra.h"
#include "net.h"
#include "news.h"
#include "pair.h"
#include "sgdb.h"
#include "titles.h"
#include "sheet.h"
#ifdef MIVUU_RESIDENT
#include "session.h"
#endif

u32 __stacksize__ = 64 * 1024;

// Ohne diese beiden ist malloc auf dem 3DS ungesperrt, und mehrere Threads machen den Speicher kaputt.
static RecursiveLock mallocLock;
void __syscall_malloc_lock(struct _reent *r) { RecursiveLock_Lock(&mallocLock); }
void __syscall_malloc_unlock(struct _reent *r) { RecursiveLock_Unlock(&mallocLock); }

#define ROOT "sdmc:/3ds/Mivuu"
#define KEY_FILE ROOT "/steamgriddb-key.txt"
#define DISCORD_FILE ROOT "/discord.txt"
#define CHANNEL_FILE ROOT "/discord-channels.txt"
#define FRIENDS_FILE ROOT "/friends.txt"
#define SETTINGS_FILE ROOT "/settings.txt"
#include "local_themes.h"
#define DOCK_Y 193
#define ROW_Y 45           // obere Kante der ersten Kachelreihe
#define TILE_PX 64
#define PITCH 71
#define WIDE 135
#define GRID_X 22
#ifdef MIVUU_RESIDENT
#define SLOTS 32
#else
#define SLOTS 72           // Kachel-Texturen im Speicher, 80 KB pro Stueck
#endif
#define HOVER_DELAY 22     // Frames bis zum Hover-Sound
#define SCENE_DELAY 7
#define HOLD_FRAMES 24     // so lange halten, bis sich eine Kachel loest
#define THUMBS 8

static u32 inkColor, softColor;    // Schriftfarben, haengen an Hell/Dunkel
#define INK inkColor
#define SOFT softColor
#define NIGHT C2D_Color32(58, 58, 72, 240)
#define WHITE C2D_Color32(255, 255, 255, 255)

// ---------------------------------------------------------------- Kacheln (Reihenfolge frei verschiebbar)
typedef enum { CELL_TITLE, CELL_PICTURE, CELL_RESUME, CELL_MUSIC, CELL_CLOCK, CELL_JUXT, CELL_STEPS, CELL_PULSE, CELL_CARDUU, CELL_CARD, CELL_FOLDER, CELL_NOTE } CellKind;
typedef struct { CellKind kind; int item, w, col, row, cols, rows; float x, y, k; } Cell; // k: zusaetzliche Groesse, laeuft weich; w: 1 klein, 2 breit; cols, rows: Felder im Raster; x, y laufen weich zum Platz
// Ansicht 0 ist die Hauptseite, 1..FOLDERS sind die Ordner. cells/cellCount meinen immer die offene Ansicht.
static struct { Cell *c; int n; } lists[FOLDERS + 1];
static int view, cellCap, maxCol;
static u8 *taken; // je Spalte: belegte Reihen als Bits
static struct { bool dark; int theme, sorted, rows, animated, card, quiet, lang, online, hideCountry, cardNote, noteSent; char channel[24], lastMsg[24], cardName[44]; } cfg = { .rows = 2, .lang = -1 }; // lang: 0 Deutsch, 1 Englisch, -1 noch nie gewaehlt
static const struct { float tile, pitch, y; } grids[5] = { { 0 }, { 118, 126, 53 }, { TILE_PX, PITCH, ROW_Y }, { 41, 47, ROW_Y }, { 30, 35, ROW_Y } }; // nach Reihen
#define grid grids[cfg.rows]
#define cells lists[view].c
#define cellCount lists[view].n
static const struct { const char *key, *label; int w; } widgetInfo[] = {
	[CELL_RESUME] = { "widget/resume", "Weiterspielen", 2 }, [CELL_MUSIC] = { "widget/music", "Musik", 2 },
	[CELL_CLOCK] = { "widget/clock", "Uhr und Datum", 2 }, [CELL_JUXT] = { "widget/juxt", "Juxt-Posts", 2 }, [CELL_STEPS] = { "widget/steps", "Schritte", 1 },
	[CELL_PULSE] = { "widget/pulsuu", "Pulsuu", 2 }, [CELL_CARDUU] = { "widget/carduu", "Carduu", 1 },
	[CELL_CARD] = { "widget/card", "Spielkarte", 1 }, [CELL_NOTE] = { "note", "Notuu", 2 } }; // Notizen gibt es mehrmals, item ist ihre Nummer

#define PICTURE0 (gameCount + DOCK)
#define FOLDER0 (PICTURE0 + PICTURES)
#define THEME_ITEM (FOLDER0 + FOLDERS)
#define CARD_ITEM (THEME_ITEM + 1)
#define cardIn (items[CARD_ITEM].kind == ITEM_TITLE)

static float cellX(const Cell *c) { return GRID_X + c->col * grid.pitch; }
static float cellY(const Cell *c) { return grid.y + c->row * grid.pitch; }
static float cellW(const Cell *c) { return c->cols * grid.pitch - (grid.pitch - grid.tile); }
static float cellH(const Cell *c) { return c->rows * grid.pitch - (grid.pitch - grid.tile); }
static float cellZoom(const Cell *c) { return c->rows == 2 ? 1 : grid.tile / TILE_PX; }

// Jede Kachel kommt auf den ersten freien Platz, spaltenweise von links.
static void layout(bool snap)
{
	int from = 0;
	maxCol = 0;
	memset(taken, 0, cellCap * 4 + 4);
	for (int i = 0; i < cellCount; i++) {
		Cell *c = &cells[i];
		c->rows = cfg.rows == 4 && c->kind != CELL_TITLE && (c->kind < CELL_CARD || c->kind == CELL_NOTE) ? 2 : 1; // bei 4 Reihen bleiben Widgets lesbar gross
		c->cols = c->w * c->rows;
		while (taken[from] == (1 << cfg.rows) - 1) from++;
		c->col = from;
		c->row = 0;
		for (;;) {
			const u8 bits = ((1 << c->rows) - 1) << c->row;
			bool free = true;
			for (int k = 0; k < c->cols; k++) free &= !(taken[c->col + k] & bits);
			if (free) { for (int k = 0; k < c->cols; k++) taken[c->col + k] |= bits; break; }
			if ((c->row += c->rows) >= cfg.rows) { c->row = 0; c->col++; }
		}
		if (c->col + c->cols > maxCol) maxCol = c->col + c->cols;
		if (snap) { c->x = cellX(c); c->y = cellY(c); }
	}
}

static void addCell(int at, CellKind kind, int item)
{
	if (cellCount == cellCap) return;
	memmove(&cells[at + 1], &cells[at], (cellCount - at) * sizeof *cells);
	cells[at] = (Cell){ .kind = kind, .item = item, .w = kind == CELL_TITLE || kind == CELL_FOLDER ? 1 : kind == CELL_PICTURE ? 1 + items[item].wide : widgetInfo[kind].w };
	cellCount++;
	layout(false);
	cells[at].x = cellX(&cells[at]);
	cells[at].y = cellY(&cells[at]);
}

static void moveCell(int from, int to)
{
	Cell c = cells[from];
	memmove(&cells[from], &cells[from + 1], (cellCount - from - 1) * sizeof c);
	memmove(&cells[to + 1], &cells[to], (cellCount - to - 1) * sizeof c);
	cells[to] = c;
	layout(false);
}

static void ownOrder(void);
static void saveLayout(void)
{
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (!f) return;
	for (int i = 0; i < lists[0].n; i++) {
		const Cell *c = &lists[0].c[i];
		if (c->kind == CELL_TITLE) fprintf(f, "%s\n", items[c->item].dir);
		else if (c->kind == CELL_PICTURE) fprintf(f, "%s %d\n", items[c->item].dir, items[c->item].wide);
		else if (c->kind == CELL_FOLDER) {
			const int v = c->item - FOLDER0 + 1;
			fprintf(f, "%s %d %s\n", items[c->item].dir, items[c->item].symbol, items[c->item].name);
			for (int k = 0; k < lists[v].n; k++) fprintf(f, ">%s\n", items[lists[v].c[k].item].dir);
		} else if (c->kind == CELL_NOTE) fprintf(f, "note/%d %d\n", c->item, c->w);
		else fprintf(f, "%s\n", widgetInfo[c->kind].key);
	}
	diskEnd(&d, ROOT "/layout.txt");
}

static bool hasCell(CellKind kind, int item) // in allen Ansichten
{
	for (int v = 0; v <= FOLDERS; v++)
		for (int i = 0; i < lists[v].n; i++) if (lists[v].c[i].kind == kind && lists[v].c[i].item == item) return true;
	return false;
}

static void saveSettings(void);
static int titleByDir(const char *dir)
{
	for (int i = 0; i < gameCount; i++) if (!strcmp(dir, items[i].dir)) return i;
	return -1;
}

static void loadLayout(void)
{
	char line[220];
	int folder = 0;
	cellCap = gameCount + PICTURES + FOLDERS + 8 + NOTES;
	if (!(taken = malloc(cellCap * 4 + 4))) svcBreak(USERBREAK_PANIC);
	for (int v = 0; v <= FOLDERS; v++) if (!(lists[v].c = calloc(cellCap, sizeof(Cell)))) svcBreak(USERBREAK_PANIC);
	diskRescue(ROOT "/layout.txt");
	FILE *f = fopen(ROOT "/layout.txt", "r");
	bool known = f != NULL;
	if (!f) { addCell(0, CELL_RESUME, -1); addCell(1, CELL_MUSIC, -1); }
	while (f && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		int n, arg, used = 0, title = titleByDir(line + (line[0] == '>'));
		if (sscanf(line, "widgets/%d %d", &n, &arg) == 2 && n >= 1 && n <= PICTURES && !hasCell(CELL_PICTURE, PICTURE0 + n - 1)) {
			items[PICTURE0 + n - 1].wide = arg;
			addCell(cellCount, CELL_PICTURE, PICTURE0 + n - 1);
		} else if (sscanf(line, "folders/%d %d %n", &n, &arg, &used) == 2 && used && n >= 1 && n <= FOLDERS && !hasCell(CELL_FOLDER, FOLDER0 + n - 1)) {
			Item *it = &items[FOLDER0 + n - 1];
			it->symbol = arg >= 0 && arg <= 8 ? arg : 0;
			snprintf(it->name, sizeof it->name, "%s", line[used] ? line + used : T("Ordner"));
			addCell(cellCount, CELL_FOLDER, FOLDER0 + n - 1);
			folder = n;
		} else if (sscanf(line, "note/%d %d", &n, &arg) == 2) {
			if (noteFind(n) < 0 || hasCell(CELL_NOTE, n)) continue;
			addCell(cellCount, CELL_NOTE, n);
			cells[cellCount - 1].w = arg == 1 ? 1 : 2;
		} else if (title >= 0 && !hasCell(CELL_TITLE, title)) {
			view = line[0] == '>' ? folder : 0;
			addCell(cellCount, CELL_TITLE, title);
			view = 0;
		} else for (int k = CELL_RESUME; k <= CELL_CARD; k++) if (!strcmp(line, widgetInfo[k].key) && !hasCell(k, -1)) addCell(cellCount, k, -1);
	}
	if (f) fclose(f);
	if ((!cfg.card || !known) && !hasCell(CELL_CARD, -1)) { // einmal von selbst dazulegen, vor das erste Spiel. Danach darf man es entfernen.
		int at = 0;
		while (at < cellCount && cells[at].kind != CELL_TITLE && cells[at].kind != CELL_FOLDER) at++;
		addCell(at, CELL_CARD, -1);
		cfg.card = 1;
		if (known) { saveSettings(); saveLayout(); } // beim ersten Start erst nach der Einrichtung, sonst gilt sie als erledigt
	}
	for (int i = 0; i < gameCount; i++) {
		if (hasCell(CELL_TITLE, i)) continue;
		addCell(cellCount, CELL_TITLE, i);
		if (known) {
			char msg[160];
			snprintf(msg, sizeof msg, T("Neu installiert: %s"), items[i].name);
			newsAdd(msg);
		}
	}
	if (!known) saveLayout(); // auch beim ersten Start: ohne Datei fehlte die Spielkarte beim naechsten Mal
	layout(true);
}

// ---------------------------------------------------------------- Hintergrund-Lader
// Zwei Threads mit je einem Auftrag: `job` liest von der SD-Karte, `net` spricht mit SteamGridDB.
// Der Hauptthread fasst einen Auftrag nur an, wenn sein state != BUSY ist.
enum { IDLE, BUSY, DONE };
typedef enum { JOB_TITLES, JOB_TILE, JOB_SCENE, JOB_SOUND, JOB_THEME, JOB_START, JOB_CARD, JOB_LOOK, JOB_SAVE, JOB_ALBUMS, JOB_TRACKS, JOB_ACOVER, JOB_NOTE, JOB_NOTESAVE } JobType;
static struct {
	volatile int state;
	JobType type;
	TitleScan scan;
	u32 checkEpoch;
	bool metadataChanged;
	Item installed;
	int item;
	void *pixels;              // Kachel oder Hintergrund
	uint32_t *logo;
	u8 *preview;               // Kopie eines SteamGridDB-Bilds, das nur angesehen wird
	size_t previewLen;
	ArtKind previewKind;
	bool custom;
	char name[128];
	Item card;
	Pcm pcm;
	char base[128];            // JOB_SAVE: wohin das Bild soll
	bool dark;                 // JOB_LOOK
	C2D_SpriteSheet look[4];
	void *ptr;                 // Alben, Songs oder Zeichenflaeche
	int count;
	Album album;
	u8 color[3][3];
} job;

typedef enum { NET_SEARCH, NET_LIST, NET_THUMB, NET_AUTO, NET_MII, NET_FRIENDS, NET_FRIENDMII, NET_LOGIN, NET_UNLINK, NET_MSGS, NET_SEND, NET_PAIR, NET_JUXT, NET_JUXTFACE, NET_JUXTPIC, NET_CLOUD, NET_NOW, NET_SAY, NET_NOTE, NET_MYNOTE, NET_CARDMII, NET_ANIM, NET_CHECK, NET_UPDATE } NetType;
static struct {
	volatile int state;
	NetType type;
	int gen, index, game, count, status;
	ArtKind kind;
	bool wide, animated;
	char term[128];
	SgdbUrl url;
	SgdbGame games[SGDB_GAMES];
	SgdbUrl urls[SGDB_IMAGES];
	u8 *data;
	size_t len;
	uint32_t *pixels;
	char id[24], text[420];    // Discord: Server/Kanal und Nachricht; Mii: Code des Freunds
	u8 mii[MII_BYTES];
	bool ok;
	DcMsg msgs[DC_MSGS];
	Friend friends[FRIENDS_MAX];
	JuxtPost posts[JUXT_POSTS];
	Update update;
	Card card, cards[CARD_NEW]; // eigene oder gefragte Karte; neue vom Server
	Pulse pulse;
} net;
static volatile Server server; // Konto, zu dem die Liste gehoert
static char pairPin[8];
static volatile bool pairStop;
static char userName[32] = "Mivuu"; // bis der Name der Konsole gelesen ist
static volatile int autoDone, autoLoaded; // Fortschritt von NET_AUTO
static volatile bool quitting, autoCancel;
static struct { bool want; int item; ArtKind kind; bool wide; SgdbUrl url; char base[128]; volatile int percent, step; AnimError error; } anim; // Auftrag: Animation laden und umwandeln
static LightEvent jobWake, netWake;
#define PIC_BIG (512 * 128 * 2)
#define PIC_SMALL (128 * 128 * 2)
static volatile int albumsFound;
#define UPDATE_DIR ROOT "/update"
static struct { Update found; enum { U_IDLE, U_CHECK, U_NONE, U_NEW, U_LOAD, U_DONE } state; bool tell, want; volatile int percent, step; UpdateError error; int status; u64 next; } up; // found.tag leer: nichts Neues bekannt

// Server fuer Carduu und Pulsuu, eine andere Adresse geht mit cloud.txt.
#ifndef CLOUD_HOST
#define CLOUD_HOST "mivuu-cloud.mivuusupport.workers.dev"
#endif
#ifndef CLOUD_PORT
#define CLOUD_PORT 443
#endif
static char cloudHost[80] = CLOUD_HOST, consoleCountry[3];
static int cloudPort = CLOUD_PORT;
static u64 *playIds, selfId;       // selfId: der Titel, unter dem Mivuu selbst laeuft
static int thisYear;
static void *awardsScan(void);
static bool cardInserted(void) { bool in = false; return R_SUCCEEDED(FSUSER_CardSlotIsInserted(&in)) && in; }
static volatile bool cardSlot;     // dasselbe, im Hintergrund abgefragt
static LightLock folderLock = 1;
static bool foldersDone;
static u64 nextTitleScan;
static u32 titleEpoch = 1;
static volatile bool foldersWanted; // erst wenn alles Sichtbare geladen ist
static volatile bool startNoted;
static void makeFolders(void) // im Hintergrund, ein Ordner nach dem anderen: Anlegen dauert auf manchen Karten sehr lange
{
	if (foldersDone || !foldersWanted) return;
	foldersDone = true;
	const int n = THEME_ITEM + 1;
	bool *there = calloc(n, 1);
	static const char *roots[] = { "games", "system", "widgets", "folders" };
	char path[128], *text = NULL;
	for (int r = 0; r < 4 && there; r++) { // einmal auflisten statt jeden Ordner einzeln zu versuchen
		snprintf(path, sizeof path, ROOT "/%s", roots[r]);
		DIR *d = opendir(path);
		for (struct dirent *e; d && (e = readdir(d)); ) {
			snprintf(path, sizeof path, "%s/%.60s", roots[r], e->d_name);
			for (int i = 0; i < n; i++) if (!there[i] && !strcasecmp(items[i].dir, path)) { there[i] = true; break; }
		}
		if (d) closedir(d);
	}
	for (int i = 0; there && i < n && !quitting; i++) {
		if (there[i]) continue;
		snprintf(path, sizeof path, ROOT "/%s", items[i].dir);
		mkdir(path, 0777);
		diskIdle(); // Gespeichertes nicht warten lassen
		cardSlot = cardInserted(); // das kann bei vielen neuen Spielen eine Weile dauern
		svcSleepThread(60000000);
	}
	free(there);
	// games.txt sagt, welcher Ordner zu welchem Spiel gehoert. Nur schreiben, wenn sich etwas geaendert hat.
	DiskFile d;
	FILE *f = diskBegin(&d);
	for (int i = 0; f && i < PICTURE0; i++) fprintf(f, "%s\t%s\n", items[i].dir, items[i].name);
	if (!f || fflush(f)) return;
	FILE *old = fopen(ROOT "/games.txt", "rb");
	bool same = old && (text = malloc(d.size + 1)) && fread(text, 1, d.size + 1, old) == d.size && !memcmp(text, d.data, d.size);
	if (old) fclose(old);
	free(text);
	if (same) { fclose(f); free(d.data); } else diskEnd(&d, ROOT "/games.txt");
}

// Die meisten Spielordner sind leer. Einmal nachsehen spart je Spiel rund 15 vergebliche Versuche, eine Datei zu oeffnen.
static u8 *dirKnown;               // 0 unbekannt, 1 leer, 2 etwas drin
static bool dirEmpty(int i, const char *dir)
{
	if (!dirKnown || !dirKnown[i]) {
		bool any = false;
		DIR *d = opendir(dir);
		for (struct dirent *e; d && !any && (e = readdir(d)); ) any = e->d_name[0] != '.';
		if (d) closedir(d);
		if (!dirKnown) return !any;
		dirKnown[i] = any ? 2 : 1;
	}
	return dirKnown[i] == 1;
}

static void loadScene(const Item *it, const char *dir)
{
	char base[128];
	ImageSrc prev = { .data = job.preview, .len = job.previewLen };
	snprintf(base, sizeof base, "%s/hero", dir);
	const bool empty = dirEmpty(job.item, dir);
	if (!empty || job.preview) job.pixels = heroFromImage(job.preview && job.previewKind == ART_HERO ? prev : (ImageSrc){ base });
	job.custom = job.pixels != NULL;
	if (!job.pixels) {
		snprintf(base, sizeof base, "%s/cover", dir);
		uint32_t *t = empty && !job.preview ? NULL : tileFromImage(job.preview && job.previewKind == ART_COVER ? prev : (ImageSrc){ base }, it->wide);
		if (!t && it->icon) t = tileFromIcon(it->icon, it->iconSize);
		if (t) job.pixels = backdropFromTile(t);
		free(t);
	}
	snprintf(base, sizeof base, "%s/logo", dir);
	if (!empty || job.preview) job.logo = logoFromImage(job.preview && job.previewKind == ART_LOGO ? prev : (ImageSrc){ base });
	if (!job.logo && it->kind == ITEM_TITLE && (it->id >> 32) == 0x00040000) {
		u32 size;
		u8 *banner = exefsRead(it, "banner", 2 * 1024 * 1024, &size);
		if (banner) job.logo = logoFromBanner(banner, size);
		free(banner);
	}
}

// Hell oder Dunkel: laedt im Hintergrund, getauscht wird zwischen zwei Bildern.
static C2D_SpriteSheet sheet, topBg, topUi, bottomBg;
static bool lookDark;
static u32 lookNext;
static void lookFree(C2D_SpriteSheet *s) { audioLock(true); for (int i = 0; i < 4; i++) if (s[i]) { C2D_SpriteSheetFree(s[i]); s[i] = NULL; } audioLock(false); }
static bool lookLoad(C2D_SpriteSheet *to, bool dark)
{
	static const char *names[4] = { "sheet", "top", "topui", "bottom" };
	char path[48];
	for (int i = 0; i < 4; i++) {
		snprintf(path, sizeof path, "romfs:/%s%s.t3x", names[i], dark ? "_dark" : "");
		audioLock(true);
		to[i] = C2D_SpriteSheetLoad(path);
		audioLock(false);
		if (!to[i]) { lookFree(to); return false; }
		if (i) C3D_TexSetWrap(C2D_SpriteSheetGetImage(to[i], 0).tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	}
	return true;
}

static void lookUse(C2D_SpriteSheet *from, bool dark) // nur aufrufen, wenn die GPU nichts zeichnet
{
	C2D_SpriteSheet old[4] = { sheet, topBg, topUi, bottomBg };
	sheet = from[0]; topBg = from[1]; topUi = from[2]; bottomBg = from[3];
	lookFree(old);
	lookDark = dark;
	inkColor = dark ? C2D_Color32(236, 236, 246, 255) : C2D_Color32(74, 74, 86, 255);
	softColor = dark ? C2D_Color32(164, 163, 190, 255) : C2D_Color32(132, 131, 152, 255);
}

static void worker(void *arg)
{
	char dir[96], base[128], cover[180];
	for (;;) {
		LightEvent_Wait(&jobWake);
		if (quitting) return;
		const Item *it = &items[job.item];
		snprintf(dir, sizeof dir, ROOT "/%s", it->dir);
		if (job.type == JOB_TITLES) job.custom = titlesScan(&job.scan);
		else if (job.type == JOB_TILE) {
			const bool empty = dirEmpty(job.item, dir);
			snprintf(base, sizeof base, "%s/name.txt", dir);
			FILE *f = empty || it->kind == ITEM_FOLDER ? NULL : fopen(base, "r"); // Ordnernamen stehen in layout.txt
			if (f) {
				if (fgets(job.name, sizeof job.name, f)) job.name[strcspn(job.name, "\r\n")] = 0;
				fclose(f);
			}
			if (job.checkEpoch && titleReadInstalled(it, &job.installed)) {
				const Item *fresh = &job.installed;
				job.metadataChanged = !it->icon || it->iconSize != fresh->iconSize ||
					memcmp(it->icon, fresh->icon, fresh->iconSize * fresh->iconSize * 2) ||
					strcmp(it->publisher, fresh->publisher) || (!job.name[0] && strcmp(it->name, fresh->name));
				if (job.metadataChanged) {
					// The boot cache stores raw metadata. Rebuild it next boot.
					remove(ROOT "/spiele.bin");
				}
				it = fresh;
			}
			snprintf(base, sizeof base, "%s/cover", dir);
			if (!empty) job.pixels = tileFromImage((ImageSrc){ base }, it->wide);
			job.custom = job.pixels != NULL;
			if (!job.pixels && it->icon) job.pixels = tileFromIcon(it->icon, it->iconSize);
		} else if (job.type == JOB_SCENE) loadScene(it, dir);
		else if (job.type == JOB_THEME) job.pixels = job.base[0] ? loadThemePair(job.base) : heroFromImage((ImageSrc){ ROOT "/theme/hero" });
		else if (job.type == JOB_SOUND) {
			snprintf(base, sizeof base, "%s/hover", dir);
			if ((dirEmpty(job.item, dir) || !pcmFromFile(base, &job.pcm)) && it->kind == ITEM_TITLE) {
				u32 size;
				u8 *banner = exefsRead(it, "banner", 2 * 1024 * 1024, &size);
				if (banner) pcmFromBanner(banner, size, &job.pcm);
				free(banner);
			}
		} else if (job.type == JOB_START) { // bremst sonst den Start
			if (playIds) { job.pixels = awardsScan(); job.custom = playLoad(playIds, gameCount + 1, selfId, thisYear); }
		} else if (job.type == JOB_CARD) {
			job.custom = cardLoad(&job.card);
			if (job.custom) { snprintf(dir, sizeof dir, ROOT "/%s", job.card.dir); mkdir(dir, 0777); }
		} else if (job.type == JOB_LOOK) lookLoad(job.look, job.dark);
		else if (job.type == JOB_ALBUMS) { if ((job.ptr = malloc(ALBUMS * sizeof(Album)))) job.count = albumsScan(ROOT "/music", job.ptr, ALBUMS, &albumsFound, &quitting); }
		else if (job.type == JOB_TRACKS) job.count = albumTracks(&job.album, job.ptr, ALBUM_TRACKS);
		else if (job.type == JOB_ACOVER) {
			static const char *names[] = { "cover", "folder" };
			if (!job.item) job.pixels = albumCover((ImageSrc){ "romfs:/album" }, job.color);
			for (int i = 0; i < 2 && job.item && !job.pixels; i++) { snprintf(cover, sizeof cover, "%s/%s", job.album.dir, names[i]); job.pixels = albumCover((ImageSrc){ cover }, job.color); }
		} else if (job.type == JOB_NOTE) job.pixels = paperFromImage((ImageSrc){ job.base }, 252, 112, 256);
		else if (job.type == JOB_NOTESAVE) {
			int len = 0;
			u8 *png = paperPng(job.ptr, NOTE_W, NOTE_H, &len);
			if (png) { job.pixels = paperFromImage((ImageSrc){ .data = png, .len = len }, 252, 112, 256); job.custom = artSave(job.base, png, len); }
			free(png);
		}
		else if (job.type == JOB_SAVE) {
			mkdir(dir, 0777); // wird vielleicht gerade erst angelegt
			job.custom = artSave(job.base, job.preview, job.previewLen);
			diskFlush(); // der Name daneben, bevor die Kachel neu gelesen wird
		}
		__dmb();
		job.state = DONE;
	}
}

static char saveBase[128];         // ausgesuchtes Bild, das noch auf die SD-Karte muss
static u8 *saveData;
static size_t saveLen;
static int saveItem;
static void prepJob(JobType type)
{
	memset(&job, 0, sizeof job);
	job.type = type;
	job.dark = cfg.dark;
}
static void fireJob(void)
{
	job.state = BUSY;
	__dmb();
	LightEvent_Signal(&jobWake);
}
static void startJob(JobType type, int item, u8 *data, size_t len) // data gehoert danach dem Auftrag
{
	prepJob(type);
	job.preview = data;
	job.previewLen = len;
	if (type == JOB_SAVE) strcpy(job.base, saveBase);
    if (type==JOB_THEME && cfg.theme==THEME_LOCAL) strcpy(job.base,themeDir);
	job.item = item;
	fireJob();
}

static const char *artFile[ART_KINDS] = { "cover", "hero", "logo" };

static bool artExists(const char *base)
{
	static const char *ext[] = { ".png", ".jpg", ".jpeg" };
	char path[160];
	struct stat st;
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof path, "%s%s", base, ext[i]);
		if (!stat(path, &st)) return true;
	}
	return false;
}

static void autoLoad(void) // fuer jedes Spiel holen, was noch fehlt; Eigenes bleibt unangetastet
{
	char base[128];
	for (int n = 0; n < gameCount + cardIn && !quitting && !autoCancel; autoDone = ++n) {
		const int i = n < gameCount ? n : CARD_ITEM;
		snprintf(base, sizeof base, ROOT "/%s", items[i].dir);
		mkdir(base, 0777);
		for (int k = 0; k < ART_KINDS && !quitting && !autoCancel; k++) {
			snprintf(base, sizeof base, ROOT "/%s/%s", items[i].dir, artFile[k]);
			if (artExists(base)) continue;
			u8 *data;
			size_t len;
			if (sgdbAuto(items[i].name, k, &data, &len, &net.status)) {
				if (artSave(base, data, len)) autoLoaded++;
				free(data);
			} else if (net.status < 0 || net.status == 401 || net.status == 403 || net.status == 429) return;
		}
	}
}

#ifndef MII_HOST
#define MII_HOST "studio.mii.nintendo.com"
#define MII_PORT 443
#endif

static char miiInfo[64] = "Wird gesucht ..."; // steht in den Einstellungen
static u64 miiFailed;                          // letzter Fehlschlag beim Mii-Server

// Das echte Bild: von der SD-Karte, sonst von Pretendo (url, darf leer sein), sonst von Nintendos Mii Studio.
static uint32_t *codeImage(const char *code, const char *base, const char *url, bool online)
{
	char old[MII_CODE] = "", path[256], txt[80];
	snprintf(txt, sizeof txt, "%s.txt", base);
	FILE *f = fopen(txt, "r");
	if (f) { if (!fgets(old, sizeof old, f)) old[0] = 0; fclose(f); }
	if (strcmp(old, code) || !artExists(base)) {
		if (!online) return NULL;
		size_t len;
		u8 *png = url[0] ? juxtFace(url, &len, &net.status) : NULL;
		bool ok = png && artSave(base, png, len);
		free(png);
		if (!ok) {
			// Breite: Nintendo nimmt nur feste Groessen an (96, 128, 270, 512), sonst kommt ein Fehler.
			snprintf(path, sizeof path, "/miis/image.png?type=face&expression=normal&width=270&bgColor=FFFFFF00&data=%s", code);
			png = netGet(MII_HOST, MII_PORT, path, NULL, &len, &net.status);
			ok = png && net.status == 200 && artSave(base, png, len);
			free(png);
		}
		miiFailed = ok ? 0 : osGetTime();
		if (!ok) return NULL;
		if ((f = fopen(txt, "w"))) { fputs(code, f); fclose(f); }
	}
	return avatarFromImage((ImageSrc){ base });
}

static uint32_t *miiImage(const u8 *raw, const char *base, const char *url, bool online)
{
	char code[MII_CODE];
	miiStudioCode(raw, code);
	return codeImage(code, base, url, online);
}

// Pretendo legt fuer jedes Konto fertige Bilder ab, die Adresse steht in den Kontodaten.
static void pretendoUrl(char *url, size_t cap)
{
	char raw[0x101] = "";
	url[0] = 0;
	srvSetBlockingPolicy(true);
	Result r = actInit(true);
	if (R_SUCCEEDED(r)) { r = ACT_GetAccountInfo(raw, sizeof raw, ACT_DEFAULT_ACCOUNT, INFO_TYPE_MII_IMAGE_URL); actExit(); }
	srvSetBlockingPolicy(false);
	raw[sizeof raw - 1] = 0;
	netNote("Mii-Adresse: 0x%08lX, %.60s", r, raw);
	const char *host = strstr(raw, "://"), *file = strrchr(raw, '/');
	if (R_SUCCEEDED(r) && host && strstr(raw, ".pretendo.") && file > host + 3) // dort liegt auch standard.tga, wir brauchen das PNG
		snprintf(url, cap, "https%.*s/normal_face.png", (int)(file - host), host);
}

static bool miiFrom(const char *what, Result r, const u8 *raw)
{
	netNote("Mii %s: 0x%08lX, Version %d", what, r, raw[0]);
	return R_SUCCEEDED(r) && raw[0] == 3;
}

// Sucht das eigene Mii: selbst ausgesucht, Freundesliste, Nintendo Network ID.
static bool findMii(u8 raw[MII_BYTES])
{
	union { FriendMii mii; u8 raw[MII_BYTES]; } m = { 0 };
	FILE *f = fopen(ROOT "/mii.bin", "rb");
	bool ok = f && fread(m.raw, 1, MII_BYTES, f) == MII_BYTES && m.raw[0] == 3;
	if (f) fclose(f);
	srvSetBlockingPolicy(true); // lieber ein Fehler als ewig auf einen belegten Dienst warten
	for (int user = 1; !ok && user >= 0; user--) {
		Result r = frdInit(user);
		if (R_SUCCEEDED(r)) { r = FRD_GetMyMii(&m.mii); frdExit(); }
		ok = miiFrom(user ? "frd:u" : "frd:a", r, m.raw);
	}
	if (!ok) {
		Result r = actInit(true);
		if (R_SUCCEEDED(r)) { r = ACT_GetAccountInfo(m.raw, MII_BYTES, ACT_DEFAULT_ACCOUNT, INFO_TYPE_MII); actExit(); }
		ok = miiFrom("act:u", r, m.raw);
	}
	srvSetBlockingPolicy(false);
	memcpy(raw, m.raw, MII_BYTES);
	return ok;
}

static uint32_t *loadMii(void)
{
	u8 raw[MII_BYTES];
	char url[200] = "";
	uint32_t *out;
	if (artExists(ROOT "/avatar") && (out = avatarFromImage((ImageSrc){ ROOT "/avatar" }))) {
		strcpy(miiInfo, T("Eigenes Bild (avatar.png)"));
		return out;
	}
	if (!findMii(raw)) {
		strcpy(miiInfo, T("Kein Mii gefunden, hier aussuchen"));
		return NULL;
	}
	if (!artExists(ROOT "/mii")) strcpy(miiInfo, T("Wird geladen ..."));
	struct stat s;
	if (stat(ROOT "/mii.bin", &s)) pretendoUrl(url, sizeof url); // ein selbst ausgesuchtes Mii kennt Pretendo nicht
	if ((out = miiImage(raw, ROOT "/mii", url, true))) strcpy(miiInfo, T("Wird angezeigt"));
	else snprintf(miiInfo, sizeof miiInfo, "Server: %s", net.status > 0 ? T("lehnt ab") : sgdbError(net.status));
	return out;
}

#define ANIM_FILE_MAX (48 * 1024 * 1024)
static void loadAnim(void)
{
	static const char *tmp = ROOT "/animation.tmp";
	anim.error = ANIM_CARD;
	FILE *f = fopen(tmp, "wb");
	if (!f) return;
	setvbuf(f, NULL, _IOFBF, 32 * 1024);
	bool ok = sgdbFile(anim.url, f, ANIM_FILE_MAX, &anim.percent, &net.status);
	ok = !fclose(f) && ok;
	if (ok) {
		anim.percent = 0;
		anim.step = 1;
		anim.error = animConvert(tmp, anim.base, anim.kind, anim.wide, &anim.percent, &quitting);
	}
	netNote("Animation: Status %d, Fehler %d", net.status, anim.error);
	remove(tmp);
}

static u32 *noteWork(const char *s);
static const char *notePack(void);
static void cloudWork(void) // spricht mit unserem Server
{
	char key[33], *b;
	net.ok = false;
	const int got = net.count;
	const bool withCard = net.type == NET_CLOUD && net.game;
	if (net.type == NET_CLOUD) net.count = -1;
	if (!netReady()) { net.status = NET_NO_WIFI; return; }
	if (!cloudKey(ROOT "/cloud-key.txt", key)) { net.status = NET_TLS; return; }
	if (net.type == NET_SAY) { net.ok = cloudSay(cloudHost, cloudPort, key, net.text, net.id, &net.status); return; }
	if (net.type == NET_NOTE) { // net.pixels: Zeichnung, sonst steht der Text in net.data
		net.data = (u8 *)cloudNote(cloudHost, cloudPort, key, net.id, &net.status);
		if (net.data && net.data[0] == 'z') net.pixels = noteWork((char *)net.data);
		return;
	}
	if (net.type == NET_MYNOTE) {
		const char *pack = notePack();
		if (!pack) { net.status = NET_TOO_BIG; return; }
		net.data = (u8 *)cloudSetNote(cloudHost, cloudPort, key, pack, &net.status);
		return;
	}
	if (net.type == NET_NOW) { free(cloudPing(cloudHost, cloudPort, key, NULL, net.card.games[0].id, net.card.games[0].title, NULL, 0, &net.status)); return; }
	if (withCard) {
		u8 raw[MII_BYTES];
		if (!findMii(raw)) { net.count = -4; return; }
		miiStudioCode(raw, net.card.mii);
	}
	if (!(b = cloudPing(cloudHost, cloudPort, key, withCard ? &net.card : NULL, 0, NULL, net.cards, got, &net.status))) return;
	net.count = !strcmp(b, "card?") ? -2 : !strcmp(b, "refused") ? -3 : cloudParse(b, &net.pulse, net.cards, CARD_NEW);
	free(b);
}

static void netWorker(void *arg)
{
	for (;;) {
		LightEvent_Wait(&netWake);
		if (quitting) break;
		net.status = 200;
		if (net.type == NET_SEARCH) net.count = sgdbSearch(net.term, net.games, &net.status);
		else if (net.type == NET_LIST) net.count = sgdbList(net.game, net.kind, net.animated, net.urls, &net.status);
		else if (net.type == NET_ANIM) loadAnim();
		else if (net.type == NET_CHECK) net.ok = updateCheck(&net.update, &net.status);
		else if (net.type == NET_UPDATE) up.error = updateLoad(&net.update, UPDATE_DIR, &up.percent, &up.step, &net.status);
		else if (net.type == NET_AUTO) autoLoad();
		else if (net.type == NET_MII) net.pixels = loadMii();
		else if (net.type == NET_FRIENDS) { server = friendsServer(); net.count = friendsLoad(net.friends, FRIENDS_FILE); }
		else if (net.type == NET_FRIENDMII) {
			char base[80];
			u32 hash = 2166136261u;
			for (int i = 0; i < MII_BYTES; i++) hash = (hash ^ net.mii[i]) * 16777619u;
			snprintf(base, sizeof base, ROOT "/miis/%08lX", hash);
			net.pixels = miiImage(net.mii, base, "", !miiFailed || osGetTime() - miiFailed > 60000);
		}
		else if (net.type == NET_LOGIN) net.ok = dcLogin(&pairStop, &net.status);
		else if (net.type == NET_UNLINK) net.ok = dcRemove(net.index, &net.status);
		else if (net.type == NET_MSGS) net.count = dcMessages(net.index, net.msgs, &net.status);
		else if (net.type == NET_SEND) net.ok = dcPost(net.index, net.text, &net.status);
		else if (net.type == NET_JUXT) net.count = juxtLoad(net.posts, osGetTime(), &net.status);
		else if (net.type == NET_JUXTFACE) {
			size_t len;
			u8 *png = juxtFace(net.posts[net.index].face, &len, &net.status);
			net.pixels = png ? avatarFromImage((ImageSrc){ .data = png, .len = len }) : NULL;
			free(png);
		}
		else if (net.type == NET_CARDMII) {
			char base[80];
			snprintf(base, sizeof base, ROOT "/miis/%s", net.card.id);
			net.pixels = codeImage(net.card.mii, base, "", true);
		}
		else if (net.type >= NET_CLOUD && net.type <= NET_MYNOTE) cloudWork();
		else if (net.type == NET_JUXTPIC) { // gross fuer oben, klein fuer die Kachel, hintereinander
			size_t len;
			u8 *png = juxtFace(net.posts[net.index].drawing, &len, &net.status);
			const ImageSrc src = { .data = png, .len = len };
			u16 *big = png ? paperFromImage(src, 320, 120, 512) : NULL, *small = big ? paperFromImage(src, 118, 44, 128) : NULL;
			if (small && (net.pixels = malloc(PIC_BIG + PIC_SMALL))) { memcpy(net.pixels, big, PIC_BIG); memcpy((u8 *)net.pixels + PIC_BIG, small, PIC_SMALL); }
			free(big);
			free(small);
			free(png);
		}
		else if (net.type == NET_PAIR) net.ok = pairRun(pairPin, &pairStop);
		else for (size_t part = net.animated ? 192 * 1024 : 0; (net.data = sgdbFetch(net.url, part, &net.len, &net.status));) {
			net.pixels = net.kind == ART_COVER && !net.wide ? thumbFromMemory(net.data, net.len, 112, 112, false)
				: thumbFromMemory(net.data, net.len, WIDE_W, WIDE_H, net.kind == ART_LOGO);
			if (net.pixels || !part || part > 2 * 1024 * 1024 || net.len < part) break; // von Animationen reicht der Anfang mit dem ersten Bild
			part = part * 7 / 2;
			free(net.data);
		}
		__dmb();
		net.state = DONE;
	}
	netClose();
}

static u64 netStart;
static void startNet(NetType type)
{
	netStart = osGetTime();
	net.type = type;
	net.data = NULL;
	net.pixels = NULL;
	net.state = BUSY;
	__dmb();
	LightEvent_Signal(&netWake);
}

// ---------------------------------------------------------------- Zustand
typedef struct { C3D_Tex big, small; int item; bool loaded, custom; u32 used, born; } Slot; // born: ab da blendet das Bild ein
static Slot slots[SLOTS];
static int slotCount;

// Oberer Screen: zwei Szenen zum Ueberblenden
typedef struct { C3D_Tex bg, logo; int item; bool hasBg, hasLogo; float lw, lh; } Scene;
static Scene scenes[2];
static int cur;                    // sichtbare Szene
static float sceneFade = 1;
static bool sceneAsked;

static C3D_Tex miiTex;
static bool miiReady;
static C3D_RenderTarget *top, *topRight, *bottom;
static C2D_Font fonts[3];          // je Schriftgroesse eigens gerastert, immer 1:1 gezeichnet
enum { SMALL, NORMAL, TITLE };
static C2D_TextBuf textBuf, measureBuf; // measureBuf nur zum Ausmessen
static u32 frame;

typedef enum { MODE_GRID, MODE_MOVE, MODE_MENU, MODE_PICK, MODE_LIST, MODE_CHAT, MODE_MUSIC, MODE_NOTES, MODE_CARDS } Mode;
typedef enum { PAGE_NEWS, PAGE_FRIENDS, PAGE_CHANNELS, PAGE_LOGIN, PAGE_SETTINGS, PAGE_THEMES, PAGE_FOLDERPICK, PAGE_SYMBOL, PAGE_KEYS, PAGE_PAIR, PAGE_QUICK, PAGE_SORT, PAGE_SEARCH, PAGE_YEAR, PAGE_HOME, PAGE_AWARDS, PAGE_UPDATE, PAGE_ONLINE,
	PAGE_LANG, PAGE_HELLO, PAGE_LOOK, PAGE_MII, PAGE_DONE } Page;
#define ROWS 260
#define ROWS_SHOWN 4
#define CHAT_LINES 400
#define FACES 6
typedef struct { char title[160], sub[100]; int arg, sprite, mii, dot; } Row; // dot: 1 online, 2 offline
static struct { Page id; int arg, n, sel, first; bool want; const char *message; Row rows[ROWS]; } page;
static int setup;                  // Schritt der Einrichtung, 0 = nicht aktiv
static struct { int n, lines, scroll; bool sending; u64 next; const char *err; char newest[24], out[128], info[80]; struct { char s[120]; u8 kind; } line[CHAT_LINES]; } chat;
static Friend friends[FRIENDS_MAX];
static int friendCount;
static struct { C3D_Tex tex; int friend; bool ok; } faces[FACES];

// Juxt-Widget: ein Post laeuft durch, dann kommt der naechste
#define JUXT_LINES 24
static struct {
	JuxtPost post[JUXT_POSTS];
	uint32_t *face[JUXT_POSTS];
	bool asked[JUXT_POSTS], hasFace;
	int n, cur, lines, topLines, wait;
	float y;
	u64 next;
	const char *err;
	char line[JUXT_LINES][120], topLine[JUXT_LINES][120];
	C3D_Tex tex;
	uint32_t *pic[JUXT_POSTS];     // Zeichnung: grosse und kleine Textur hintereinander
	bool picAsked[JUXT_POSTS], hasPic;
	C3D_Tex picBig, picSmall;
} juxt;
static bool playKnown;
static char searchTerm[40];
#ifndef MIVUU_RESIDENT
static const char *runNext;        // .3dsx, die nach dem Beenden startet
#endif
static bool leave;
static const char *self;           // Pfad der laufenden .3dsx
static void juxtShow(int i);
static void juxtPic(int i);

#define THEME_OWN 99
static const struct { const char *name; u8 c[4][3]; } themes[] = { // Ecken: oben links, oben rechts, unten links, unten rechts
	{ "Perle", { { 0 } } },
	{ "Himmel", { { 120, 200, 255 }, { 170, 225, 255 }, { 190, 215, 255 }, { 120, 170, 255 } } },
	{ "Kirschblüte", { { 255, 190, 220 }, { 255, 215, 200 }, { 250, 170, 215 }, { 215, 165, 250 } } },
	{ "Minze", { { 150, 240, 205 }, { 190, 250, 220 }, { 130, 215, 230 }, { 120, 225, 190 } } },
	{ "Sonnenuntergang", { { 255, 200, 130 }, { 255, 160, 150 }, { 245, 140, 190 }, { 170, 130, 240 } } },
	{ "Lavendel", { { 205, 185, 255 }, { 185, 195, 255 }, { 225, 190, 250 }, { 165, 170, 250 } } },
	{ "Zitrone", { { 255, 240, 140 }, { 235, 250, 150 }, { 255, 220, 140 }, { 190, 240, 160 } } } };
#define THEME_COUNT (int)(sizeof themes / sizeof *themes)
static bool wantTheme, themeReady;
static C3D_Tex themeTex, themeBottom;
static void useThemeMusic(void)
{
    int i=themeIndex();
    audioTheme(cfg.theme==THEME_LOCAL && i>=0 && localThemes[i].music && themeMusic ? themeDir : "");
}
static u64 miiNext, pollNext;
static Mode mode;
static int sel;                    // 0..cellCount-1: Kachel, danach das Dock
static int lastCell, resumeItem = -1, hoverTime;
static bool soundAsked, startAsked;
#define LAUNCH_FRAMES 52
static float scroll, scrollTarget;
static int launchTime;
static int launchItem = -1;
static char toast[160];
static int toastTime;
static float batteryLevel = 1;
static bool charging;
static u32 steps;

static void say(const char *s) { snprintf(toast, sizeof toast, "%s", s); toastTime = 240; }
static float contentEnd(void) { return GRID_X + fmaxf(maxCol * grid.pitch, 284) + 1; }
static float maxScroll(void) { return fmaxf(0, contentEnd() + 10 - 320); }
static float dockX(int i) { return 160 + (i - 2.5f) * 38; } // Mitte
static bool inDock(void) { return sel >= cellCount; }
static int focusItem(void)
{
	if (inDock()) return gameCount + sel - cellCount;
	const Cell *c = &cells[sel];
	return c->kind <= CELL_PICTURE || c->kind == CELL_FOLDER ? c->item : c->kind == CELL_RESUME ? resumeItem : c->kind == CELL_CARD ? CARD_ITEM : -1;
}

static Slot *findSlot(int item)
{
	for (int i = 0; i < slotCount; i++)
		if (slots[i].loaded && slots[i].item == item) { slots[i].used = frame; return &slots[i]; }
	return NULL;
}

static void showCell(int i)
{
	float x = cellX(&cells[i]);
	if (x - scrollTarget < 24) scrollTarget = x - 24;
	if (x + cellW(&cells[i]) - scrollTarget > 296) scrollTarget = x + cellW(&cells[i]) - 296;
	scrollTarget = fmaxf(0, fminf(maxScroll(), scrollTarget));
}

static void selectCell(int i)
{
	if (i < 0 || i >= cellCount + DOCK || i == sel) return;
	sel = i;
	hoverTime = 0;
	soundAsked = sceneAsked = false;
	audioStopHover();
	audioTick(false);
	if (!inDock()) { lastCell = sel; showCell(sel); }
}

// Animationen des ausgewaehlten Spiels: ein eigener Thread liest das jeweils naechste Bild von der Karte.
typedef struct { C3D_Tex tex; FILE *f; u8 *buf; AnimHead head; u32 next; int item, bufGen; bool has; volatile bool full; u64 due; } Player;
static Player play3[ART_KINDS]; // Cover, Hintergrund, Logo
static LightLock playLock;
static LightEvent playWake;
static volatile int playItem = -1, playGen, playBlocked;
static char playDir[96];

static size_t playBytes(int k) { return k ? ANIM_BYTES : ANIM_BYTES / 2; }
static void playClose(void) { for (int k = 0; k < ART_KINDS; k++) if (play3[k].f) { fclose(play3[k].f); play3[k].f = NULL; } }

static void playBusy(bool on) // laeuft in dem Thread, der gerade Dateien ersetzt
{
	LightLock_Lock(&playLock);
	playBlocked += on ? 1 : -1;
	if (on) { playClose(); playGen++; playItem = -1; }
	LightLock_Unlock(&playLock);
}

static void player(void *arg)
{
	int gen = -1;
	char path[128];
	for (;;) {
		LightEvent_Wait(&playWake);
		if (quitting) break;
		LightLock_Lock(&playLock);
		if (gen != playGen) {
			gen = playGen;
			playClose();
			for (int k = 0; k < ART_KINDS && playItem >= 0; k++) {
				Player *p = &play3[k];
				snprintf(path, sizeof path, "%s/%s.anim", playDir, artFile[k]);
				if (!(p->f = fopen(path, "rb"))) continue;
				setvbuf(p->f, NULL, _IONBF, 0);
				p->full = false;
				p->next = 0;
				if (fread(&p->head, sizeof p->head, 1, p->f) == 1 && p->head.magic == ANIM_MAGIC && p->head.frames && p->head.frames < 1000 && p->head.w <= 256 && p->head.h <= 128) continue;
				fclose(p->f);
				p->f = NULL;
			}
		}
		for (int k = 0; k < ART_KINDS; k++) {
			Player *p = &play3[k];
			if (!p->f || p->full) continue;
			if (!p->next) fseek(p->f, sizeof p->head, SEEK_SET);
			if (fread(p->buf, playBytes(k), 1, p->f) != 1) { fclose(p->f); p->f = NULL; continue; }
			p->next = (p->next + 1) % p->head.frames;
			p->bufGen = gen;
			__dmb();
			p->full = true;
		}
		LightLock_Unlock(&playLock);
	}
	playClose();
}

static void playTick(void) // laeuft nach C3D_FrameBegin
{
	const int focus = focusItem();
	const int want = mode < MODE_PICK && launchItem < 0 && focus >= 0 && scenes[cur].item == focus && sceneFade >= 1 ? focus : -1;
	if (want != playItem && !playBlocked && !LightLock_TryLock(&playLock)) { // sonst eben im naechsten Bild
		if (!playBlocked) {
			playItem = want;
			playGen++;
			if (want >= 0) snprintf(playDir, sizeof playDir, ROOT "/%s", items[want].dir);
		}
		LightLock_Unlock(&playLock);
		LightEvent_Signal(&playWake);
	}
	const u64 now = osGetTime();
	for (int k = 0; k < ART_KINDS; k++) {
		Player *p = &play3[k];
		if (!p->full) continue;
		__dmb();
		if (p->bufGen == playGen && playItem >= 0) {
			if (p->has && p->item == playItem && now < p->due) continue;
			memcpy(p->tex.data, p->buf, playBytes(k));
			C3D_TexFlush(&p->tex);
			p->due = (p->item == playItem && now < p->due + 500 ? p->due : now) + p->head.step;
			p->item = playItem;
			p->has = true;
		}
		p->full = false;
		LightEvent_Signal(&playWake);
	}
}

// ---------------------------------------------------------------- Erfolge ("3DS Achievements")
#define AWARD_ROOT "sdmc:/achievements/games"
static struct { short done, count; } *awardCount; // je Spiel, count 0: gibt es dafuer nicht
static AwardSet awards;            // der offenen Seite
static C3D_Tex awardTex;
static int awardShown = -1;        // Zeile, zu der awardTex gehoert
static bool awardPic;

static void *awardsScan(void) // nur Spiele, fuer die es einen Ordner gibt: sonst dauert es bei vielen Spielen
{
	typeof(awardCount) list = calloc(gameCount + 1, sizeof *list);
	if (!list) return NULL;
	DIR *d = opendir(AWARD_ROOT);
	for (struct dirent *e; d && (e = readdir(d)); ) {
		const u64 id = strtoull(e->d_name, NULL, 16);
		for (int i = 0; id && i <= gameCount; i++) {
			AwardSet s;
			if (playIds[i] != id || !awardsLoad(AWARD_ROOT, id, &s)) continue;
			list[i].done = s.done;
			list[i].count = s.count;
			free(s.list);
		}
	}
	if (d) closedir(d);
	return list; // laeuft im Hintergrund, finishJob uebernimmt es
}

// Platz in den Listen fuer Spielzeit und Erfolge: hinter den Spielen steht die Spielkarte.
static int listIndex(int item)
{
	if (item != CARD_ITEM) return item >= 0 && item < gameCount ? item : -1;
	for (int i = 0; i < gameCount; i++) if (cardIn && items[i].id == items[item].id) return i; // gibt es auch als Download
	return gameCount;
}
static bool hasAwards(int item) { const int i = listIndex(item); return awardCount && i >= 0 && awardCount[i].count; }

// ---------- Spielkarte: eingesteckt wird im Hintergrund gelesen, herausgezogen ist der Platz sofort leer
static void refresh(int item);
static char lastDir[64];           // zuletzt gespielt
static int cardTries, cardWait;
static bool cardRead;              // die eingesteckte Karte ist gelesen

static void findResume(void)
{
	resumeItem = -1;
	for (int i = 0; lastDir[0] && i < gameCount; i++) if (!strcmp(items[i].dir, lastDir)) resumeItem = i;
	if (resumeItem < 0 && cardIn && !strcmp(items[CARD_ITEM].dir, lastDir)) resumeItem = CARD_ITEM;
}

static void cardSet(const Item *it) // NULL: leer; nur aufrufen, wenn kein Auftrag laeuft
{
	free(items[CARD_ITEM].icon);
	playItem = -1; // sonst laeuft die Animation der alten Karte weiter
	if (it) items[CARD_ITEM] = *it; else cardEmpty(&items[CARD_ITEM]);
	if (playIds) playIds[gameCount] = items[CARD_ITEM].id;
	refresh(CARD_ITEM);
	findResume();
	startAsked = false; // Spielzeit und Erfolge fuer die neue Karte
	for (int v = 0; v <= FOLDERS; v++) for (int i = 0; i < lists[v].n; i++) if (lists[v].c[i].kind == CELL_CARD) lists[v].c[i].k = it ? 0.3f : -0.12f;
}


static bool cardTick(void) // true: ein Auftrag laeuft
{
	if (frame % 20 || mode == MODE_PICK || mode == MODE_MENU || launchItem >= 0 || anim.want || (net.state != IDLE && (net.type == NET_AUTO || net.type == NET_ANIM))) return false;
	if (!cardSlot) {
		if (cardIn || cardTries) { cardSet(NULL); audioTick(false); }
		cardRead = false;
		cardTries = cardWait = 0;
		return false;
	}
	if (cardRead || cardWait-- > 0) return false; // direkt nach dem Einstecken antwortet sie manchmal noch nicht
	startJob(JOB_CARD, CARD_ITEM, NULL, 0);
	return true;
}

static void awardTick(void) // laeuft nach C3D_FrameBegin
{
	static u16 px[AWARD_ICON * AWARD_ICON];
	if (mode != MODE_LIST || page.id != PAGE_AWARDS || !page.n || awardShown == page.sel || !awardTex.data) return;
	awardShown = page.sel;
	if (!(awardPic = awardsIcon(AWARD_ROOT, awards.game, &awards.list[page.rows[page.sel].arg], px))) return;
	memset(awardTex.data, 0, awardTex.size);
	for (int i = 0; i < 36; i++) memcpy((u16 *)awardTex.data + (i / 6 * 8 + i % 6) * 64, px + i * 64, 128); // 8x8-Bloecke
	C3D_TexFlush(&awardTex);
}

static const Player *playing(int item, int kind) { return play3[kind].has && play3[kind].item == item ? &play3[kind] : NULL; }

static void refresh(int item) // Bilder dieses Items neu laden
{
	if (dirKnown) dirKnown[item] = 0;
	for (int k = 0; k < ART_KINDS; k++) if (play3[k].item == item) play3[k].has = false;
	for (int i = 0; i < slotCount; i++) if (slots[i].item == item) slots[i].loaded = false;
	for (int i = 0; i < 2; i++) if (scenes[i].item == item) scenes[i].item = -1;
	sceneAsked = false;
}

// Zuletzt gestartetes Spiel merken, fuer das Weiterspielen-Widget
static void loadLast(void)
{
	FILE *f = fopen(ROOT "/last.txt", "r");
	if (!f) return;
	if (!fgets(lastDir, sizeof lastDir, f)) lastDir[0] = 0;
	fclose(f);
	findResume();
}

static void saveLast(int i)
{
	diskText(ROOT "/last.txt", items[i].dir);
}

static void ownOrder(void) { if (cfg.sorted) { cfg.sorted = 0; saveSettings(); } } // von Hand verschoben: das ist jetzt die eigene Reihenfolge
// The public source predates the v5 SD release. Keep settings owned by
// newer launchers intact, including their theme ID while we show a fallback.
static char extraSettings[8192];
static size_t extraSize;
static bool settingsReadError;
static int newerTheme;
static void saveSettings(void)
{
    if (settingsReadError) return;
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (!f) return;
	fprintf(f, "dark=%d\ntheme=%d\nsorted=%d\nrows=%d\nanimated=%d\ncard=%d\nquiet=%d\nlang=%d\nonline=%d\nhideCountry=%d\ncardNote=%d\nnoteSent=%d\ncardName=%s\nchannel=%s\nlastMsg=%s\n",
		cfg.dark, newerTheme ? newerTheme : cfg.theme, cfg.sorted, cfg.rows, cfg.animated, cfg.card, cfg.quiet, cfg.lang, cfg.online, cfg.hideCountry, cfg.cardNote, cfg.noteSent, cfg.cardName, cfg.channel, cfg.lastMsg);
	fprintf(f,"themeMusic=%d\nthemeDir=%s\n",themeMusic,themeDir);
    if (extraSize) fwrite(extraSettings,1,extraSize,f);
	diskEnd(&d, SETTINGS_FILE);
}

static void toggleMusic(void) { cfg.quiet = !audioPaused(); audioPause(cfg.quiet); saveSettings(); }

static bool loadSettings(void) // false: erster Start
{
    char *line=NULL;
    size_t cap=0;
    ssize_t length;
    extraSize=0;
    settingsReadError=false;
    newerTheme=0;
	diskRescue(SETTINGS_FILE);
	FILE *f = fopen(SETTINGS_FILE, "r");
	if (!f) return false;
	while ((length=__getline(&line,&cap,f))>=0) {
        size_t end=strcspn(line,"\r\n");
        char ending=line[end];
        line[end]=0;
		char *v = strchr(line, '=');
		if (!v) continue;
		*v++ = 0;
		if (!strcmp(line, "dark")) cfg.dark = atoi(v);
		else if (!strcmp(line, "sorted")) cfg.sorted = atoi(v);
		else if (!strcmp(line, "rows")) { if (atoi(v)>=1 && atoi(v)<=4) cfg.rows=atoi(v); }
		else if (!strcmp(line, "animated")) cfg.animated = atoi(v);
		else if (!strcmp(line, "card")) cfg.card = atoi(v);
		else if (!strcmp(line, "quiet")) cfg.quiet = atoi(v);
		else if (!strcmp(line, "lang")) cfg.lang = atoi(v);
		else if (!strcmp(line, "online")) cfg.online = atoi(v);
		else if (!strcmp(line, "cardNote")) cfg.cardNote = atoi(v);
		else if (!strcmp(line, "noteSent")) cfg.noteSent = atoi(v);
		else if (!strcmp(line, "hideCountry")) cfg.hideCountry = atoi(v);
		else if (!strcmp(line, "cardName")) snprintf(cfg.cardName, sizeof cfg.cardName, "%s", v);
		else if (!strcmp(line, "theme")) cfg.theme = atoi(v);
        else if (!strcmp(line,"themeMusic")) themeMusic=atoi(v)!=0;
        else if (!strcmp(line,"themeDir")) { if (safeThemeDir(v)) strcpy(themeDir,v); }
		else if (!strcmp(line, "channel")) snprintf(cfg.channel, sizeof cfg.channel, "%s", v);
		else if (!strcmp(line, "lastMsg")) snprintf(cfg.lastMsg, sizeof cfg.lastMsg, "%s", v);
        else {
            v[-1]='=';
            line[end]=ending;
            if ((size_t)length>sizeof extraSettings-extraSize) settingsReadError=true;
            else {
                memcpy(extraSettings+extraSize,line,length);
                extraSize+=length;
            }
        }
    }
    if (!feof(f) || ferror(f)) settingsReadError=true;
    free(line);
    fclose(f);
	scanThemes();
    if (!(cfg.theme==THEME_LOCAL && themeIndex()>=0) && cfg.theme != THEME_OWN && (cfg.theme < 0 || cfg.theme >= THEME_COUNT)) {
        if (cfg.theme>0) newerTheme=cfg.theme;
        cfg.theme=0;
    }
	return true;
}

static int rootSel;
static void openFolder(int item)
{
	rootSel = sel;
	view = item - FOLDER0 + 1;
	layout(true);
	sel = lastCell = 0;
	scroll = scrollTarget = 0;
	hoverTime = 0;
	soundAsked = sceneAsked = false;
}

static void leaveFolder(void)
{
	if (!view) return;
	view = 0;
	layout(true);
	sel = lastCell = rootSel < cellCount ? rootSel : 0;
	scroll = scrollTarget = 0;
	if (!inDock()) showCell(sel);
	hoverTime = 0;
	soundAsked = sceneAsked = false;
}

static void dropCell(int i) // aus der offenen Ansicht nehmen
{
	memmove(&cells[i], &cells[i + 1], (cellCount - i - 1) * sizeof *cells);
	cellCount--;
	if (sel > i || (sel == i && sel && sel >= cellCount)) sel--;
	lastCell = sel;
	sceneAsked = soundAsked = false;
	layout(false);
}

static void intoFolder(int title, int folder) // Spiel aus der offenen Ansicht in einen Ordner
{
	for (int i = 0; i < cellCount; i++) {
		if (cells[i].kind != CELL_TITLE || cells[i].item != title) continue;
		dropCell(i);
		int old = view;
		view = folder - FOLDER0 + 1;
		addCell(cellCount, CELL_TITLE, title);
		view = old;
		layout(false);
		return;
	}
}

static void setupShow(int step);
static void openPage(Page p);
static void fillPage(void);
static void keysDone(int discord);
static void keysChanged(void);
static void chatTake(void);
static void drawChatTop(void);
static void drawChatBottom(void);
static void drawPageTop(void);
static void drawPage(void);

// ---------------------------------------------------------------- SteamGridDB-Auswahl
static struct {
	int item, gen, gameCount, game, count, sel, shown; // shown: Bild, das oben als Vorschau liegt
	ArtKind kind;
	bool wide, animated, wantSearch, wantList;
	char term[128];
	const char *message;
	SgdbGame games[SGDB_GAMES];
	SgdbUrl urls[SGDB_IMAGES];
	struct { int index; enum { T_EMPTY, T_OK, T_BAD } state; u8 *data; size_t len; C3D_Tex tex; } thumb[THUMBS];
} pick;

static bool coverTiles(void) { return pick.kind == ART_COVER && !pick.wide; }
static int perPage(void) { return coverTiles() ? 8 : 4; }

static void clearThumbs(void)
{
	for (int i = 0; i < THUMBS; i++) {
		free(pick.thumb[i].data);
		pick.thumb[i].data = NULL;
		pick.thumb[i].state = T_EMPTY;
		pick.thumb[i].index = -1;
	}
}

static void restartList(void) // neue Bildart oder neues Spiel
{
	clearThumbs();
	pick.gen++;
	pick.count = pick.sel = 0;
	pick.shown = -1;
	pick.wantList = true;
	pick.message = T("Lade Bilder ...");
}

static void restartSearch(void)
{
	restartList();
	pick.wantList = false;
	pick.wantSearch = true;
	pick.gameCount = pick.game = 0;
	pick.message = T("Suche ...");
}

static bool keyboard(const char *hint, char *text, size_t cap)
{
	SwkbdState kb;
	char out[128] = "";
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, cap < sizeof out ? cap - 1 : sizeof out - 1);
	swkbdSetHintText(&kb, hint);
	swkbdSetInitialText(&kb, text);
	swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM) return false;
	snprintf(text, cap, "%s", out);
	return true;
}

static bool nameKeyboard(char *to) // Name auf der Karte, hoechstens zehn Zeichen wie auf dem 3DS
{
	SwkbdState pad;
	char out[44] = "";
	swkbdInit(&pad, SWKBD_TYPE_WESTERN, 2, 10);
	swkbdSetInitialText(&pad, to);
	swkbdSetValidation(&pad, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	if (swkbdInputText(&pad, out, sizeof out) != SWKBD_BUTTON_CONFIRM) return false;
	strcpy(to, out);
	return true;
}

static bool needKey(void)
{
	if (!sgdbKey[0]) {
		char key[80] = "";
		if (!keyboard(T("API-Key von steamgriddb.com"), key, sizeof key)) return false;
		size_t n = 0;
		for (char *p = key; *p; p++) if (isalnum((u8)*p)) sgdbKey[n++] = *p;
		sgdbKey[n] = 0;
		diskText(KEY_FILE, sgdbKey);
	}
	return sgdbKey[0];
}

static void loadKey(void)
{
	char line[128] = "";
	size_t n = 0;
	FILE *f = fopen(KEY_FILE, "r");
	if (!f) return;
	if (fgets(line, sizeof line, f)) for (char *p = line; *p && n < sizeof sgdbKey - 1; p++) if (isalnum((u8)*p)) sgdbKey[n++] = *p;
	fclose(f);
}

static void openPicker(int item, ArtKind kind)
{
	if (anim.want || (net.state == BUSY && (net.type == NET_AUTO || net.type == NET_ANIM))) { say(T("Moment, es werden gerade Bilder geladen")); return; }
	if (!needKey()) return;
	hoverTime = 0;
	pick.item = item;
	pick.kind = kind;
	pick.wide = items[item].wide && kind == ART_COVER;
	pick.animated = cfg.animated && item != THEME_ITEM;
	if (items[item].kind == ITEM_THEME || (items[item].kind == ITEM_PICTURE && !strcmp(items[item].name, T("Bild")))) {
		pick.term[0] = 0;
		if (!keyboard(T("Welches Spiel?"), pick.term, sizeof pick.term)) return;
	} else snprintf(pick.term, sizeof pick.term, "%s", items[item].name);
	if (items[item].wide) pick.kind = ART_HERO; // breite Bild-Widgets starten mit breiten Bildern
	mode = MODE_PICK;
	restartSearch();
}

static void closePicker(void)
{
	pick.gen++;
	clearThumbs();
	mode = MODE_GRID;
	refresh(pick.item);
	hoverTime = 0;
	if (pick.item == THEME_ITEM) { if (setup) setupShow(5); else openPage(PAGE_THEMES); }
}

static void takeImage(void)
{
	for (int i = 0; i < THUMBS; i++) {
		if (pick.thumb[i].state != T_OK || pick.thumb[i].index != pick.sel) continue;
		char base[128];
		bool picture = items[pick.item].kind == ITEM_PICTURE;
		snprintf(base, sizeof base, ROOT "/%s", items[pick.item].dir);
		mkdir(base, 0777);
		if (picture) { // Bild-Widgets zeigen alles als Kachel und heissen wie das Spiel
			char path[140];
			snprintf(path, sizeof path, "%s/name.txt", base);
			diskText(path, pick.games[pick.game].name);
			snprintf(items[pick.item].name, sizeof items[0].name, "%s", pick.games[pick.game].name);
		}
		size_t n = strlen(base);
		snprintf(base + n, sizeof base - n, "/%s", artFile[picture ? ART_COVER : pick.kind]);
		if (pick.animated) { // die ganze Datei kommt im Hintergrund
			anim.item = pick.item;
			anim.kind = picture ? ART_COVER : pick.kind;
			anim.wide = pick.wide;
			strcpy(anim.url, pick.urls[pick.sel]);
			strcpy(anim.base, base);
			anim.percent = anim.step = 0;
			anim.want = true;
			audioTick(true);
			closePicker();
			return;
		}
		free(saveData);
		saveData = pick.thumb[i].data; // das Schreiben passiert im Hintergrund
		saveLen = pick.thumb[i].len;
		saveItem = pick.item;
		snprintf(saveBase, sizeof saveBase, "%s", base);
		pick.thumb[i].data = NULL;
		say(T("Gespeichert!"));
		audioTick(true);
		closePicker();
		if (pick.item == THEME_ITEM) { newerTheme = 0; cfg.theme = THEME_OWN; useThemeMusic(); saveSettings(); if (setup) setupShow(6); }
		return;
	}
}

static void cloudDone(void);
static bool cloudNet(void), cloudNow(void);
static void finishNet(void) // laeuft nach C3D_FrameBegin
{
	static int seen;
	if (net.type == NET_AUTO && net.state != IDLE) { // neue Bilder sofort zeigen
		if (seen > autoDone) seen = 0;
		for (; seen < autoDone; seen++) refresh(seen < gameCount ? seen : CARD_ITEM);
	}
	if (net.state != DONE) return;
	__dmb();
	if (net.type == NET_AUTO) {
		char msg[120];
		if (net.status == 200 || net.status == 404) snprintf(msg, sizeof msg, T("Fertig: %d Bilder geladen"), autoLoaded);
		else snprintf(msg, sizeof msg, "%s", sgdbError(net.status));
		say(msg);
		newsAdd(msg);
		refresh(autoDone < gameCount ? autoDone : CARD_ITEM);
		seen = 0;
	} else if (net.type == NET_ANIM) {
		static const char *why[] = { "Animation gespeichert!", "Das Bild ist nicht animiert oder defekt", "Das Bild ist zu groß für den 3DS", "Speichern klappt nicht, SD-Karte voll?", "Abgebrochen" };
		say(net.status != 200 ? sgdbError(net.status) : T(why[anim.error]));
		refresh(anim.item);
	} else if (net.type == NET_CHECK) {
		up.status = net.status;
		if (net.ok) {
			const bool newer = updateNumber(net.update.tag) > updateNumber(RELEASE);
			if (newer) up.found = net.update; else up.found.tag[0] = 0;
			up.state = newer ? U_NEW : U_NONE;
			up.tell = newer && !(mode == MODE_LIST && page.id == PAGE_UPDATE);
		} else up.state = up.found.tag[0] ? U_NEW : U_IDLE;
		up.next = osGetTime() + (net.ok ? 6 * 3600000ULL : 600000);
		if (mode == MODE_LIST && (page.id == PAGE_SETTINGS || page.id == PAGE_UPDATE)) fillPage();
	} else if (net.type == NET_UPDATE) {
		up.status = net.status;
		up.state = up.error ? U_NEW : U_DONE;
		if (!up.error) up.next = osGetTime() + 1500; // kurz "Fertig" zeigen, dann neu starten
		else if (netAbort && !quitting) { netAbort = false; up.error = UP_OK; } // selbst abgebrochen
		if (mode == MODE_LIST && page.id == PAGE_UPDATE) fillPage();
	} else if (net.type == NET_MII) {
		if (net.pixels) {
			miiReady = true;
			memcpy(miiTex.data, net.pixels, TILE * TILE * 4);
			C3D_TexFlush(&miiTex);
		}
		miiNext = osGetTime() + 60000; // ohne WLAN spaeter nochmal
		if (mode == MODE_LIST && page.id == PAGE_SETTINGS) fillPage();
	} else if (net.type == NET_JUXT) {
		juxt.err = net.count ? NULL : juxtError(net.status);
		juxt.next = osGetTime() + (net.count ? 300000 : net.status < 0 ? 60000 : 600000); // Pretendos Server schonen
		if (net.count) {
			for (int i = 0; i < JUXT_POSTS; i++) { free(juxt.face[i]); juxt.face[i] = NULL; juxt.asked[i] = false; free(juxt.pic[i]); juxt.pic[i] = NULL; juxt.picAsked[i] = false; }
			memcpy(juxt.post, net.posts, sizeof juxt.post);
			juxt.n = net.count;
			juxtShow(0);
		}
	} else if (net.type == NET_JUXTFACE) {
		juxt.face[net.index] = net.pixels;
		net.pixels = NULL;
		if (net.index == juxt.cur && juxt.face[net.index]) {
			juxt.hasFace = true;
			memcpy(juxt.tex.data, juxt.face[net.index], TILE * TILE * 4);
			C3D_TexFlush(&juxt.tex);
		}
	} else if (net.type == NET_JUXTPIC) {
		free(juxt.pic[net.index]);
		juxt.pic[net.index] = net.pixels;
		net.pixels = NULL;
		if (net.index == juxt.cur) juxtPic(juxt.cur);
	} else if (net.type >= NET_CLOUD && net.type <= NET_CARDMII) cloudDone();
	else if (net.type == NET_FRIENDS) {
		memcpy(friends, net.friends, sizeof friends);
		friendCount = net.count;
		for (int i = 0; i < FACES; i++) faces[i].friend = -1;
		if (mode == MODE_LIST && page.id == PAGE_FRIENDS) { page.message = NULL; fillPage(); }
	} else if (net.type == NET_FRIENDMII) {
		int s = net.index % FACES;
		faces[s].friend = net.index;
		if ((faces[s].ok = net.pixels != NULL)) {
			memcpy(faces[s].tex.data, net.pixels, TILE * TILE * 4);
			C3D_TexFlush(&faces[s].tex);
		}
	} else if (net.type == NET_LOGIN) {
		if (mode == MODE_LIST && page.id == PAGE_LOGIN) {
			if (net.ok) { say(T("Angemeldet!")); openPage(PAGE_CHANNELS); }
			else { page.message = dcError(net.status); fillPage(); }
		}
	} else if (net.type == NET_UNLINK) {
		if (!net.ok) say(dcError(net.status));
		if (mode == MODE_LIST && page.id == PAGE_CHANNELS) fillPage();
	} else if (net.type == NET_MSGS) {
		if (net.index == dcFind(cfg.channel)) chatTake();
	} else if (net.type == NET_SEND) {
		chat.sending = false;
		chat.next = 0;
		if (!net.ok) say(dcError(net.status));
	} else if (net.type == NET_PAIR) {
		if (net.ok) {
			const PairData *d = &pairData;
			bool any = d->sgdb[0] || d->app[0] || d->secret[0] || d->bot[0] || d->channel[0];
			if (d->sgdb[0]) strcpy(sgdbKey, d->sgdb);
			if (d->app[0]) strcpy(dc.app, d->app);
			if (d->secret[0]) strcpy(dc.secret, d->secret);
			if (d->bot[0]) strcpy(dc.bot, d->bot);
			if (d->channel[0]) dcAdd(d->channel, d->name);
			keysChanged();
			memset(&pairData, 0, sizeof pairData);
			if (mode == MODE_LIST && page.id == PAGE_PAIR && any) keysDone(page.arg);
		} else if (mode == MODE_LIST && page.id == PAGE_PAIR && !pairStop) say(T("Das hat nicht geklappt, WLAN an?"));
	} else if (net.gen == pick.gen && mode == MODE_PICK) {
		if (net.type == NET_THUMB) {
			int t = net.index % perPage();
			pick.thumb[t].index = net.index;
			pick.thumb[t].state = net.pixels ? T_OK : T_BAD;
			pick.thumb[t].data = net.data;
			pick.thumb[t].len = net.len;
			net.data = NULL;
			if (net.pixels) {
				memcpy(pick.thumb[t].tex.data, net.pixels, TILE * TILE * 4);
				C3D_TexFlush(&pick.thumb[t].tex);
			}
		} else if (net.status != 200) pick.message = sgdbError(net.status);
		else if (net.type == NET_SEARCH) {
			memcpy(pick.games, net.games, sizeof pick.games);
			pick.gameCount = net.count;
			if (net.count) restartList(); else pick.message = T("Nichts gefunden. Y: anders suchen");
		} else {
			memcpy(pick.urls, net.urls, sizeof pick.urls);
			pick.count = net.count;
			pick.message = net.count ? NULL : pick.animated ? T("Nichts Animiertes gefunden") : T("Dafür gibt es keine Bilder");
		}
	}
	if ((net.type <= NET_THUMB || net.type == NET_AUTO) && (net.status == 401 || net.status == 403)) { sgdbKey[0] = 0; diskText(KEY_FILE, ""); } // beim naechsten Mal neu fragen
	free(net.data);
	free(net.pixels);
	net.data = NULL;
	net.pixels = NULL;
	net.state = IDLE;
}

static void nextNet(void)
{
	if (net.state != IDLE) return;
	if (launchItem >= 0) { cloudNow(); return; }
	u64 now = osGetTime();
	if (anim.want) { anim.want = false; startNet(NET_ANIM); return; }
	if (up.want) { // auf der Update-Seite angetippt
		up.want = false;
		if (up.state == U_LOAD) net.update = up.found;
		startNet(up.state == U_LOAD ? NET_UPDATE : NET_CHECK);
		return;
	}
	if (mode == MODE_CHAT) {
		net.index = dcFind(cfg.channel);
		if (net.index < 0) { chat.sending = false; return; }
		if (chat.sending) { strcpy(net.text, chat.out); startNet(NET_SEND); }
		else if (now >= chat.next) { chat.next = now + 4000; startNet(NET_MSGS); }
		return;
	}
	if (mode == MODE_LIST && page.want) {
		static const struct { Page p; NetType t; } what[] = { { PAGE_FRIENDS, NET_FRIENDS }, { PAGE_LOGIN, NET_LOGIN }, { PAGE_CHANNELS, NET_UNLINK }, { PAGE_PAIR, NET_PAIR } };
		page.want = false;
		if (page.id == PAGE_CHANNELS) net.index = page.arg;
		for (int i = 0; i < 4; i++) if (what[i].p == page.id) { startNet(what[i].t); return; }
	}
	if (mode == MODE_LIST && page.id == PAGE_FRIENDS)
		for (int i = page.first; i < page.n && i < page.first + ROWS_SHOWN; i++) {
			int f = page.rows[i].mii;
			if (!friends[f].hasMii || faces[f % FACES].friend == f) continue;
			net.index = f;
			memcpy(net.mii, friends[f].mii, MII_BYTES);
			startNet(NET_FRIENDMII);
			return;
		}
	if (mode != MODE_PICK) {
		if (!miiReady && frame > 90 && now >= miiNext) { startNet(NET_MII); return; }
#ifndef MIVUU_HOME
		if (!setup && frame > 150 && now >= up.next && up.state < U_LOAD) { startNet(NET_CHECK); return; }
#endif
		if (!setup && hasCell(CELL_JUXT, -1)) {
			if (now >= juxt.next && (!juxt.n || juxt.cur == juxt.n - 1)) { startNet(NET_JUXT); return; }
			for (int k = 0; k < 2 && juxt.n; k++) { // das Mii dieses und des naechsten Posts
				const int i = (juxt.cur + k) % juxt.n;
				if (!juxt.picAsked[i] && juxt.post[i].drawing[0]) {
					juxt.picAsked[i] = true;
					net.index = i;
					net.posts[i] = juxt.post[i];
					startNet(NET_JUXTPIC);
					return;
				}
				if (juxt.asked[i] || !juxt.post[i].face[0]) continue;
				juxt.asked[i] = true;
				net.index = i;
				net.posts[i] = juxt.post[i];
				startNet(NET_JUXTFACE);
				return;
			}
		}
		if (cloudNet()) return;
		if (!setup && dcLoggedIn() && dcFind(cfg.channel) >= 0 && now >= pollNext) { // im Hintergrund auf neue Nachrichten schauen
			if (pollNext) { net.index = dcFind(cfg.channel); startNet(NET_MSGS); }
			pollNext = now + 60000;
		}
		return;
	}
	net.gen = pick.gen;
	net.kind = pick.kind;
	net.wide = pick.wide;
	net.animated = pick.animated;
	if (pick.wantSearch) { pick.wantSearch = false; strcpy(net.term, pick.term); startNet(NET_SEARCH); return; }
	if (pick.wantList) { pick.wantList = false; net.game = pick.games[pick.game].id; startNet(NET_LIST); return; }
	int first = pick.sel - pick.sel % perPage();
	for (int k = 0; k < perPage() && first + k < pick.count; k++) {
		if (pick.thumb[k].index == first + k) continue;
		free(pick.thumb[k].data);
		pick.thumb[k].data = NULL;
		pick.thumb[k].state = T_EMPTY;
		net.index = first + k;
		strcpy(net.url, pick.urls[first + k]);
		startNet(NET_THUMB);
		return;
	}
}

// ---------------------------------------------------------------- Fertige Auftraege uebernehmen
static void musicDone(void), notesDone(void);
static void finishTitleScan(void);
static bool canRefreshTitles(void);
static void finishJob(void) // laeuft nach C3D_FrameBegin, die GPU ist dann fertig
{
	if (job.state != DONE) return;
	__dmb();
	if (job.type == JOB_TITLES) finishTitleScan();
	else if (job.type == JOB_TILE) {
		Slot *s = &slots[0];
		for (int i = 0; i < slotCount; i++) {
			if (!slots[i].loaded) { s = &slots[i]; break; }
			if (slots[i].used < s->used) s = &slots[i];
		}
		if (job.checkEpoch) {
			Item *item = &items[job.item];
			bool valid = job.installed.icon != NULL;
			bool reloadScene = job.metadataChanged || item->checkedEpoch != job.checkEpoch;
			if (valid) {
				free(item->icon);
				*item = job.installed;
				job.installed.icon = NULL;
			}
			if (valid && reloadScene) {
				for (int i = 0; i < 2; i++) if (scenes[i].item == job.item) scenes[i].item = -1;
				if (job.item == focusItem()) sceneAsked = false;
			}
			item->checkedEpoch = job.checkEpoch;
			item->checkAfter = osGetTime() + (valid ? 60000 : 3000);
		}
		if (job.name[0]) strcpy(items[job.item].name, job.name);
		if (!s->loaded || s->item != job.item) s->born = frame;
		s->item = job.item;
		s->used = frame;
		s->loaded = true;
		s->custom = job.custom;
		if (job.pixels) {
			memcpy(s->big.data, job.pixels, TILE * TILE * 4);
			memcpy(s->small.data, (u32 *)job.pixels + TILE * TILE, TILE_SMALL * TILE_SMALL * 4);
			C3D_TexFlush(&s->big);
			C3D_TexFlush(&s->small);
		}
	} else if (job.type == JOB_SCENE) {
		cur = !cur;
		Scene *s = &scenes[cur];
		sceneFade = 0;
		s->item = job.item;
		if ((s->hasBg = job.pixels != NULL)) {
			memcpy(s->bg.data, job.pixels, HERO_TW * HERO_TH * 2);
			C3D_TexFlush(&s->bg);
		}
		if ((s->hasLogo = job.logo != NULL)) {
			memcpy(s->logo.data, job.logo, LOGO_W * LOGO_H * 4);
			C3D_TexFlush(&s->logo);
			s->lw = job.logo[LOGO_W * LOGO_H];
			s->lh = job.logo[LOGO_W * LOGO_H + 1];
		}
	} else if (job.type == JOB_THEME) {
		bool local=cfg.theme==THEME_LOCAL;
        if (local==!!job.base[0] && (!local || !strcmp(job.base,themeDir)) &&
            (themeReady = job.pixels != NULL)) {
            if (local) {
                memcpy(themeBottom.data,(u8*)job.pixels+HERO_TW*HERO_TH*2,HERO_TW*HERO_TH*2);
                C3D_TexFlush(&themeBottom);
            }
			memcpy(themeTex.data, job.pixels, HERO_TW * HERO_TH * 2);
			C3D_TexFlush(&themeTex);
		}
	} else if (job.type >= JOB_ALBUMS && job.type <= JOB_ACOVER) musicDone();
	else if (job.type >= JOB_NOTE) notesDone();
	else if (job.type == JOB_LOOK) {
		if (job.look[3]) lookUse(job.look, job.dark);
	} else if (job.type == JOB_SAVE) {
		refresh(job.item);
		if (!job.custom) say(T("Speichern hat nicht geklappt"));
		else if (job.item == THEME_ITEM) wantTheme = true;
	} else if (job.type == JOB_START) {
		playKnown = job.custom;
		free(awardCount);
		awardCount = job.pixels;
		job.pixels = NULL;
	} else if (job.type == JOB_CARD) {
		cardRead = job.custom;
		cardWait = ++cardTries < 4 ? 2 : 9; // schlechter Kontakt: alle 3 Sekunden weiter versuchen
		if (job.custom) { cardSet(&job.card); audioTick(true); }
		else {
			free(job.card.icon);
			if (cardTries == 4) {
				strcpy(items[CARD_ITEM].name, T("Karte nicht lesbar"));
				strcpy(items[CARD_ITEM].publisher, T("Nimm sie heraus und steck sie neu ein"));
			}
		}
	}
	else if (job.type == JOB_SOUND && job.pcm.data) {
		if (job.item == focusItem() && launchItem < 0 && mode == MODE_GRID) audioHover(&job.pcm);
		else free(job.pcm.data);
	}
	free(job.pixels);
	free(job.logo);
	free(job.preview);
	free(job.ptr);
	job.state = IDLE;
}

static bool musicJob(void), notesJob(void), penSaveJob(void);
static int yearItem(void);
static bool wantTile(int i)
{
	if (i < 0 || items[i].kind == ITEM_CARD) return false;
	// Validate visible titles first, including folder previews. Same-ID CIA
	// replacements can leave AM's entire title list unchanged.
	bool check = i < gameCount && (items[i].checkedEpoch != titleEpoch || osGetTime() >= items[i].checkAfter);
	if (findSlot(i) && !check) return false;
	prepJob(JOB_TILE);
	job.item = i;
	job.checkEpoch = check ? titleEpoch : 0;
	fireJob();
	return true;
}

static void nextJob(void) // nach Wichtigkeit: Auswahl, Szene oben, Hover-Sound, sichtbare Kacheln, Ordner
{
	if (job.state != IDLE || launchItem >= 0) return;
	if (saveData) { // ausgesuchtes Bild ablegen
		startJob(JOB_SAVE, saveItem, saveData, saveLen);
		saveData = NULL;
		return;
	}
	if (penSaveJob()) return;
	if (cfg.dark != lookDark && frame >= lookNext) { lookNext = frame + 120; startJob(JOB_LOOK, 0, NULL, 0); return; } // klappt es nicht, spaeter nochmal
	if (cardTick()) return;
	if (canRefreshTitles() && osGetTime() >= nextTitleScan) {
		nextTitleScan = osGetTime() + 3000;
		startJob(JOB_TITLES, 0, NULL, 0);
		return;
	}
	if (mode == MODE_PICK) { // Vorschau des gewaehlten Bilds oben
		int t = pick.sel % perPage();
		if (pick.count && pick.shown != pick.sel && pick.thumb[t].index == pick.sel && pick.thumb[t].state == T_OK) {
			u8 *copy = malloc(pick.thumb[t].len);
			pick.shown = pick.sel;
			if (!copy) return;
			memcpy(copy, pick.thumb[t].data, pick.thumb[t].len);
			memset(&job, 0, sizeof job);
			job.preview = copy;
			job.previewLen = pick.thumb[t].len;
			job.previewKind = pick.kind;
			job.type = JOB_SCENE;
			job.item = pick.item;
			job.state = BUSY;
			__dmb();
			LightEvent_Signal(&jobWake);
		}
		return;
	}
	if (musicJob() || notesJob()) return;
	if (wantTheme) { wantTheme = false; startJob(JOB_THEME, THEME_ITEM, NULL, 0); return; }
	if (mode == MODE_LIST && page.id == PAGE_YEAR) wantTile(yearItem());
	if (mode >= MODE_LIST) return;
	int focus = focusItem();
	if (wantTile(focus)) return;
	if (focus >= 0 && !sceneAsked && hoverTime >= SCENE_DELAY) {
		sceneAsked = true;
		if (scenes[cur].item != focus) { startJob(JOB_SCENE, focus, NULL, 0); return; }
	}
	if (focus >= 0 && !soundAsked && hoverTime >= HOVER_DELAY && mode == MODE_GRID) { soundAsked = true; startJob(JOB_SOUND, focus, NULL, 0); return; }
	int need = DOCK + 3;
	for (int i = 0; i < cellCount; i++) {
		float x = cellX(&cells[i]) - scroll;
		if (x + cellW(&cells[i]) < -20 || x > 360) continue;
		need += cells[i].kind == CELL_FOLDER ? 5 : 1;
		if (need > slotCount) break; // sonst verdraengen sich sichtbare Bilder gegenseitig
		if (cells[i].kind <= CELL_PICTURE ? wantTile(cells[i].item) : wantTile(cells[i].kind == CELL_RESUME ? resumeItem : cells[i].kind == CELL_CARD ? CARD_ITEM : -1)) return;
		if (cells[i].kind == CELL_FOLDER) {
			if (wantTile(cells[i].item)) return;
			const int v = cells[i].item - FOLDER0 + 1;
			for (int k = 0; !items[cells[i].item].symbol && k < 4 && k < lists[v].n; k++) if (wantTile(lists[v].c[k].item)) return;
		}
	}
	for (int i = gameCount; i < PICTURE0; i++) if (wantTile(i)) return;
	if (!startAsked) { startAsked = true; playKnown = false; startJob(JOB_START, 0, NULL, 0); return; } // solange darf niemand den Verlauf lesen
	foldersWanted = true;
}

// ---------------------------------------------------------------- Zeichnen
static void image(C2D_Image im, float x, float y, float scale, float alpha)
{
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, alpha);
	C2D_DrawImageAt(im, x, y, 0, &t, scale, scale);
}

static void sprite(int idx, float cx, float cy, float scale, float alpha)
{
	C2D_Image im = C2D_SpriteSheetGetImage(sheet, idx);
	image(im, cx - im.subtex->width * scale / 2, cy - im.subtex->height * scale / 2, scale, alpha);
}

static void texture(C3D_Tex *tex, int w, int h, float x, float y, float scale, float alpha)
{
	const Tex3DS_SubTexture sub = { w, h, 0, 1, (float)w / tex->width, 1 - (float)h / tex->height };
	image((C2D_Image){ tex, &sub }, x, y, scale, alpha);
}

// Eigene Schrift; Zeichen, die sie nicht kennt (z. B. Japanisch), kommen aus der Systemschrift.
static bool fontHas(C2D_Font font, const char *s)
{
	u32 cp;
	ssize_t n;
	int fallback = C2D_FontGlyphIndexFromCodePoint(font, 0xFFFF);
	while (*s && (n = decode_utf8(&cp, (const u8 *)s)) > 0) {
		if (cp > ' ' && cp != '?' && C2D_FontGlyphIndexFromCodePoint(font, cp) == fallback) return false;
		s += n;
	}
	return true;
}

// Schriftwahl, Breite und Kuerzung eines Textes, gemerkt: beides kostete in jedem Bild mehr als das Zeichnen.
static float zoom = 1; // > 1: Schrift in grossen Kacheln
typedef struct { char key[129], buf[132]; u32 hash, used; int size; float maxW, zoom, w, h, s; C2D_Font f; } Fit;
static const Fit *fit(const char *str, int size, float maxW, float z)
{
	static const float systemScale[3] = { 0.45f, 0.58f, 1.1f };
	static Fit all[32][4];
	static u32 clock;
	u32 hash = size;
	for (int i = 0; i < 128 && str[i]; i++) hash = (hash ^ (u8)str[i]) * 16777619u;
	Fit *set = all[(hash ^ hash >> 15) % 32], *e = set;
	for (int i = 0; i < 4; i++) {
		Fit *f = &set[i];
		if (f->hash == hash && f->s && f->size == size && f->maxW == maxW && f->zoom == z && !strncmp(f->key, str, sizeof f->key - 1)) { f->used = ++clock; return f; }
		if (f->used < e->used) e = f;
	}
	e->hash = hash;
	e->used = ++clock;
	snprintf(e->key, sizeof e->key, "%s", str);
	strcpy(e->buf, e->key);
	e->size = size; e->maxW = maxW; e->zoom = z;
	e->f = fonts[size] && fontHas(fonts[size], str) ? fonts[size] : NULL;
	e->s = (e->f ? C2D_FontGetInfo(e->f)->tglp->cellHeight / 30.0f : systemScale[size]) * z; // citro2d normt Schriften auf 30 px
	if (e->f && z > 1) e->f = fonts[TITLE]; // verkleinert schaerfer als die kleine Schrift vergroessert
	for (size_t len = strlen(e->buf);;) {
		C2D_Text t;
		C2D_TextBufClear(measureBuf);
		C2D_TextFontParse(&t, e->f, measureBuf, e->buf);
		C2D_TextGetDimensions(&t, e->s, e->s, &e->w, &e->h);
		if (e->w <= maxW || len < 2) break;
		do len--; while (len > 1 && (e->buf[len] & 0xC0) == 0x80);
		while (len > 1 && e->buf[len - 1] == ' ') len--;
		strcpy(e->buf + len, "...");
	}
	return e;
}

// align: 0 links, 1 mittig, 2 rechts. Zu lange Texte werden mit ... gekuerzt. Liefert die Breite.
static float text(const char *str, float x, float cy, int size, float maxW, int align, u32 color)
{
	const Fit *e = fit(str, size, maxW, zoom);
	C2D_Text t;
	C2D_TextFontParse(&t, e->f, textBuf, e->buf);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor, roundf(x - e->w * align / 2), roundf(cy - e->h / 2), 0, e->s, e->s, color);
	return e->w;
}

static float textWidth(const char *str, int size) { return fit(str, size, 1e6f, 1)->w; }

// Grosser Titel, bei Bedarf in zwei Zeilen am Leerzeichen naechst der Mitte
static void wrapWords(const char *s, float max, int size, void (*emit)(const char *, int), int kind);
static void juxtLine(const char *s, int top)
{
	int *n = top ? &juxt.topLines : &juxt.lines;
	if (*n < JUXT_LINES) snprintf(top ? juxt.topLine[(*n)++] : juxt.line[(*n)++], 120, "%s", s);
}

static void juxtPic(int i) // Zeichnung auf die Texturen legen
{
	juxt.hasPic = juxt.pic[i] && juxt.picBig.data && juxt.picSmall.data;
	if (!juxt.hasPic) return;
	memcpy(juxt.picBig.data, juxt.pic[i], PIC_BIG);
	memcpy(juxt.picSmall.data, (u8 *)juxt.pic[i] + PIC_BIG, PIC_SMALL);
	C3D_TexFlush(&juxt.picBig);
	C3D_TexFlush(&juxt.picSmall);
}

static void juxtShow(int i)
{
	if (juxt.cur != i && juxt.pic[juxt.cur]) { free(juxt.pic[juxt.cur]); juxt.pic[juxt.cur] = NULL; juxt.picAsked[juxt.cur] = false; } // 160 KB je Bild, nur dieses und das naechste behalten
	juxt.cur = i;
	juxtPic(i);
	juxt.lines = juxt.topLines = juxt.wait = 0;
	juxt.y = -36;
	wrapWords(juxt.post[i].text, cfg.rows == 3 ? 74 : 116, SMALL, juxtLine, 0);
	wrapWords(juxt.post[i].text, 340, NORMAL, juxtLine, 1);
	if ((juxt.hasFace = juxt.face[i] != NULL)) {
		memcpy(juxt.tex.data, juxt.face[i], TILE * TILE * 4);
		C3D_TexFlush(&juxt.tex);
	}
}

static void juxtTick(void) // reinlaufen, kurz stehen, durchscrollen, rauslaufen
{
	if (!juxt.n) return;
	const float end = fmaxf(0, (juxt.lines - 3) * 12);
	if (juxt.y < 0) juxt.y = fminf(0, juxt.y + 1.5f);
	else if (juxt.y < end && juxt.wait >= 100) juxt.y = fminf(end, juxt.y + 0.2f);
	else if (juxt.wait < (end > 0 ? 260 : 330)) juxt.wait++;
	else if ((juxt.y += 1.5f) > (juxt.hasPic ? 44 : juxt.lines * 12 + 14)) juxtShow((juxt.cur + 1) % juxt.n);
}

// 3D: layer(d) rueckt alles Folgende nach vorn (d > 0) oder hinten. Bei Regler auf 0 aendert sich nichts.
static float eye;                  // +Regler linkes Auge, -Regler rechtes
static void layer(float d)
{
	C2D_ViewReset();
	C2D_ViewTranslate(d * eye, 0);
}

static void headline(const char *str, float cy)
{
	char a[128];
	snprintf(a, sizeof a, "%s", str);
	char *best = NULL;
	int mid = strlen(a) / 2;
	if (textWidth(a, TITLE) > 340)
		for (char *p = a; *p; p++) if (*p == ' ' && (!best || abs((int)(p - a) - mid) < abs((int)(best - a) - mid))) best = p;
	if (best) {
		*best = 0;
		text(a, 200, cy - 21, TITLE, 372, 1, INK);
		text(best + 1, 200, cy + 21, TITLE, 372, 1, INK);
	} else text(a, 200, cy, TITLE, 372, 1, INK);
}

// Quadratischer Inhalt eines Items (Cover, Icon oder System-Motiv)
static void art(int i, float cx, float cy, float size, bool big, float alpha)
{
	Slot *s = i >= 0 ? findSlot(i) : NULL;
	if (i >= 0 && items[i].kind == ITEM_APPLET && !(s && s->custom)) {
		C2D_Image im = C2D_SpriteSheetGetImage(sheet, big ? items[i].glyph : items[i].small);
		image(im, cx - size / 2, cy - size / 2, size / im.subtex->width, alpha);
	} else if (s && (s->custom || items[i].icon)) {
		if (items[i].wide) big = false; // die 128er Textur haelt dort das breite Bild
		int n = big ? TILE : TILE_SMALL;
		alpha *= fminf(1, (frame - s->born + 1) / 12.0f);
		const Player *p = items[i].wide ? NULL : playing(i, ART_COVER);
		if (p) { texture((C3D_Tex *)&p->tex, TILE, TILE, cx - size / 2, cy - size / 2, size / TILE, alpha); return; }
		texture(big ? &s->big : &s->small, n, n, cx - size / 2, cy - size / 2, size / n, alpha);
	}
}

// Hintergrund beider Screens: Grundmuster plus Theme (Farbverlauf oder eigenes Bild)
static void drawBackdrop(float w, float opacity)
{
	image(C2D_SpriteSheetGetImage(w > 320 ? topBg : bottomBg, 0), 0, 0, 1, opacity);
	if (cfg.theme==THEME_LOCAL && themeReady) {
        int i=themeIndex();
        int width=i<0 ? (int)w : localThemes[i].width[w<=320];
        float x=width>w && width<=512 ? (width-w)/2 : 0;
        Tex3DS_SubTexture sub={w,240,x/512,1,(x+w)/512,1-240.0f/256};
        image((C2D_Image){w>320?&themeTex:&themeBottom,&sub},0,0,1,opacity);
        C2D_DrawRectSolid(0,0,0,w,240,lookDark?C2D_Color32(12,14,22,78*opacity):C2D_Color32(255,255,255,42*opacity));
    } else if (cfg.theme == THEME_OWN && themeReady) {
		const float x = (HERO_W - w) / 2;
		const Tex3DS_SubTexture sub = { w, HERO_H, x / HERO_TW, 1, (x + w) / HERO_TW, 1 - (float)HERO_H / HERO_TH };
		image((C2D_Image){ &themeTex, &sub }, 0, 0, 1, 0.8f * opacity);
		C2D_DrawRectSolid(0, 0, 0, w, 240, lookDark ? C2D_Color32(20, 20, 32, 110 * opacity) : C2D_Color32(255, 255, 255, 80 * opacity));
		if (w <= 320) {
			C2D_DrawRectSolid(0, 0, 0, w, 34, lookDark ? C2D_Color32(30, 30, 42, 190) : C2D_Color32(248, 247, 253, 205));
			const u32 clear = lookDark ? C2D_Color32(30, 30, 42, 0) : C2D_Color32(248, 247, 253, 0), full = lookDark ? C2D_Color32(30, 30, 42, 210) : C2D_Color32(248, 247, 253, 215);
			C2D_DrawRectangle(0, 165, 0, w, 40, clear, clear, full, full);
			C2D_DrawRectSolid(0, 205, 0, w, 35, full);
		}
	} else if (cfg.theme > 0 && cfg.theme < THEME_COUNT) {
		u32 c[4];
		for (int i = 0; i < 4; i++) c[i] = C2D_Color32(themes[cfg.theme].c[i][0], themes[cfg.theme].c[i][1], themes[cfg.theme].c[i][2], (lookDark ? 62 : 128) * opacity);
		C2D_DrawRectangle(0, 0, 0, w, 240, c[0], c[1], c[2], c[3]);
	}
}

static void backdrop(float w) { drawBackdrop(w, 1); }

static void panel(float left, float right) // runde Kappen links und rechts, dazwischen gestreckte Mitte
{
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, cfg.theme ? 0.8f : 1);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_panelL_idx), left, 27, 0, &t, 1, 1);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_panelM_idx), left + 40, 27, 0, &t, (right - left - 80) / 8, 1);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_panelR_idx), right - 40, 27, 0, &t, 1, 1);
}

// Ordner-Kachel: eigenes Bild, Symbol oder die ersten vier Spiele
static void folderFace(int i, float cx, float cy, float size, bool big)
{
	Slot *s = findSlot(i);
	const int v = i - FOLDER0 + 1;
	if (s && s->custom) art(i, cx, cy, size, big, 1);
	else if (items[i].symbol) sprite(sheet_fold0_idx + items[i].symbol - 1, cx, cy, size * 0.8f / 48, 1);
	else if (!lists[v].n) sprite(sheet_plus_idx, cx, cy, size / 56, 1);
	else for (int k = 0; k < 4 && k < lists[v].n; k++) art(lists[v].c[k].item, cx + (k % 2 ? 1 : -1) * size * 0.23f, cy + (k / 2 ? 1 : -1) * size * 0.23f, size * 0.4f, false, 1);
}

static void ring(int a, int b, float cx, float cy, float scale)
{
	const float in = fminf(1, (hoverTime + 1) / 8.0f);
	scale *= 1.12f - 0.12f * in;
	sprite(a, cx, cy, scale, in);
	sprite(b, cx, cy, scale, in * (0.5f + 0.5f * sinf(frame * 0.05f))); // zwei Verlaeufe ineinander: der Rand schillert
}

static void battery(float cx, float cy) // beim Laden: Blitz, und der leere Teil pulsiert
{
	const C2D_Image im = C2D_SpriteSheetGetImage(sheet, charging || batteryLevel > 0.3f ? sheet_batgreen_idx : sheet_batred_idx);
	const float w = roundf(im.subtex->width * fmaxf(batteryLevel, 0.12f)), left = cx - im.subtex->width / 2 - 1, top = cy - im.subtex->height / 2;
	sprite(sheet_battery_idx, cx, cy, 1, 1);
	if (charging) image(im, left, top, 1, 0.28f + 0.2f * sinf(frame * 0.07f));
	Tex3DS_SubTexture part = *im.subtex;
	part.width = w;
	part.right = part.left + (part.right - part.left) * w / im.subtex->width;
	image((C2D_Image){ im.tex, &part }, left, top, 1, 1);
	if (charging) sprite(sheet_batbolt_idx, cx - 1, cy, 1, 1);
}

static void juxtFaceAt(float x, float y, float size)
{
	if (!juxt.hasFace) { sprite(sheet_avatar_idx, x, y, size / 38, 1); return; }
	sprite(sheet_avatarbg_idx, x, y, size / 38, 1);
	texture(&juxt.tex, AVATAR, AVATAR, x - size / 2, y - size / 2, size / AVATAR, 1);
}

static void playText(char *t, size_t cap, unsigned m);
static void pill(const char *t, float y) // rechts neben dem Cover
{
	const u32 c = lookDark ? C2D_Color32(48, 48, 62, 255) : C2D_Color32(250, 249, 254, 255);
	const float w = textWidth(t, SMALL), x = 116;
	C2D_DrawCircleSolid(x, y, 0, 10, c);
	C2D_DrawCircleSolid(x + w, y, 0, 10, c);
	C2D_DrawRectSolid(x, y - 10, 0, w, 20, c);
	text(t, x, y, SMALL, 150, 0, INK);
}

static void playPill(int item) // Spielzeit
{
	char t[60];
	const unsigned m = playMinutes(listIndex(item));
	if (!m) strcpy(t, T("Noch nicht gespielt"));
	else playText(t, sizeof t, m);
	pill(t, 212);
}

// --- Oben: Artwork mit Schleier, Logo in der Mitte, Cover und Infos am Rand
static void clockText(char *buf, size_t cap, const char *fmt)
{
	time_t now = time(NULL);
	strftime(buf, cap, fmt, localtime(&now));
}

static float ease(float t) { t = 1 - fmaxf(0, fminf(1, t)); return 1 - t * t * t; }             // schnell los, sanft ankommen
static float easeBack(float t) { t = fmaxf(0, fminf(1, t)) - 1; return 1 + 2.4f * t * t * t + 1.4f * t * t; } // schwingt etwas ueber

static bool makeTex(C3D_Tex *t, int w, int h, GPU_TEXCOLOR f);
static void footer(char key, const char *label, float x);
static void toggleMusic(void);
#include "ui_music.c"
#include "ui_notes.c"
static void openPage(Page p);
#include "ui_cloud.c"

static void drawScene(const Scene *s, float alpha, float k)
{
	const Player *p = playing(s->item, ART_HERO);
	if (p && s->hasBg) texture((C3D_Tex *)&p->tex, p->head.w, p->head.h, 200 - 200 * k, 120 - 120 * k, 2 * k, alpha);
	else if (s->hasBg) texture((C3D_Tex *)&s->bg, HERO_W, HERO_H, 200 - 200 * k, 120 - 120 * k, k, alpha);
	else if (alpha >= 1 || !cfg.theme) backdrop(400);
}

// Spielstart: Die Kachel springt unten aus dem Bild und landet gross auf dem oberen Bildschirm.
static void drawLaunchTop(void)
{
	const float t = launchTime, in = easeBack((t - 12) / 20), out = ease((t - 38) / 14);
	layer(0);
	C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(18, 16, 30, (u8)(90 * ease(t / 20))));
	if (t < 12) return;
	const float size = (62 + 66 * in) * (1 + 0.12f * out), k = size / 74, y = 300 - 180 * in;
	layer(4);
	for (int i = 0; i < 2; i++) { // zwei Rahmen laufen nach aussen, wenn das Cover ankommt
		const float r = (t - 26 - i * 6) / 22;
		if (r <= 0 || r >= 1) continue;
		sprite(sheet_frameB_idx, 200, y, k * (1 + 0.75f * ease(r)), 0.6f * (1 - r) * (1 - r));
	}
	const bool slotCard = launchItem == CARD_ITEM;
	sprite(slotCard ? sheet_cartbgB_idx : sheet_cardB_idx, 200, y, k, 1);
	if (slotCard) art(launchItem, 200, y + 5.25f * k, 62 * k, true, 1); else art(launchItem, 200, y, size, true, 1);
	sprite(slotCard ? sheet_cartB_idx : sheet_frameB_idx, 200, y, k, 1);
}

static void drawToast(bool first)
{
	char buf[64];
	const char *msg = toastTime > 0 ? toast : NULL;
	if (!msg && net.state == BUSY && net.type == NET_AUTO) {
		snprintf(buf, sizeof buf, T("SteamGridDB: %d / %d Spiele"), autoDone, gameCount + cardIn);
		msg = buf;
	}
	if (!msg && net.state == BUSY && net.type == NET_ANIM) {
		snprintf(buf, sizeof buf, "Animation %s: %d %%", anim.step ? "umwandeln" : "laden", anim.percent);
		msg = buf;
	}
	if (first && toastTime > 0) toastTime--;
	layer(7);
	static int msgTime;
	if (first) msgTime = msg ? msgTime + 1 : 0;
	if (msg) {
		C2D_ViewTranslate(0, -34 * (1 - fminf(easeBack(msgTime / 14.0f), msg == toast ? ease(toastTime / 10.0f) : 1)));
		float w = textWidth(msg, NORMAL) + 8;
		w = fminf(w, 368);
		C2D_DrawRectSolid(200 - w / 2, 38, 0, w, 24, NIGHT);
		C2D_DrawCircleSolid(200 - w / 2, 50, 0, 12, NIGHT);
		C2D_DrawCircleSolid(200 + w / 2, 50, 0, 12, NIGHT);
		text(msg, 200, 50, NORMAL, 360, 1, C2D_Color32(255, 255, 255, 255));
	}
}

#ifdef MIVUU_RESIDENT
#include "../resident/boot.h"
#include "../resident/motion.inc"
#include "../resident/grid.inc"
#include "../resident/power.inc"
#endif

static void drawTop(bool first) // first: linkes Auge, nur da laufen die Animationen weiter
{
#ifdef MIVUU_RESIDENT
	if (powerVisible && powerFrame==POWER_FRAMES) return;
#endif
	const Scene *s = &scenes[cur];
	char buf[64];
	int focus = mode == MODE_PICK ? pick.item : focusItem();
	CellKind kind = inDock() || mode >= MODE_PICK ? CELL_TITLE : cells[sel].kind;
	const char *track = songTitle();
	if (first) juxtTick();
	if (mode == MODE_MUSIC) { drawMusicTop(first); drawToast(first); return; }
	if (first) sceneFade = fminf(1, sceneFade + 0.05f);
	const bool plain = mode >= MODE_LIST;
	layer(0);
	if (plain || ease(sceneFade) < 1) backdrop(400); // sonst deckt drawScene alles ab
	if (!plain) {
		if (eye) { // etwas groesser, damit an den Raendern keine Luecke bleibt
			layer(-5);
			C2D_ViewTranslate(-6, -3.6f);
			C2D_ViewScale(1.03f, 1.03f);
		}
		if (sceneFade < 1) drawScene(&scenes[!cur], 1, 1);
		const float push = launchItem >= 0 ? 0.12f * ease(launchTime / (float)LAUNCH_FRAMES) : 0;
		drawScene(s, ease(sceneFade), 1 + 0.05f * (1 - ease(sceneFade)) + push);
	}
	layer(0);
	image(C2D_SpriteSheetGetImage(topUi, 0), 0, 0, 1, launchItem < 0 ? 1 : fmaxf(0, 1 - launchTime / 8.0f));
	if (launchItem >= 0) { drawLaunchTop(); return; }
	layer(mode == MODE_CHAT ? 0 : 5);

	float pop = 1 - powf(0.82f, hoverTime + 1);
	if (mode == MODE_CHAT) drawChatTop();
	else if (mode == MODE_LIST) drawPageTop();
	else if (mode == MODE_NOTES) drawNotesTop();
	else if (mode == MODE_CARDS) drawCardsTop(first);
	else if (focus >= 0) {
		if (s->hasLogo && s->item == focus) {
			const float k = 0.86f + 0.14f * easeBack(sceneFade);
			const Player *p = playing(focus, ART_LOGO);
			texture((C3D_Tex *)(p ? &p->tex : &s->logo), s->lw, s->lh, roundf(200 - s->lw * k / 2), roundf(108 - s->lh * k / 2), k, sceneFade);
		} else if (s->item == focus) { // solange noch geladen wird, steht nichts da: es koennte ein Logo geben
			headline(items[focus].name, 104);
			if (items[focus].kind == ITEM_FOLDER) snprintf(items[focus].publisher, sizeof items[0].publisher, lists[focus - FOLDER0 + 1].n == 1 ? T("1 Spiel") : T("%d Spiele"), lists[focus - FOLDER0 + 1].n);
			if (items[focus].kind != ITEM_PICTURE) text(items[focus].publisher, 200, textWidth(items[focus].name, TITLE) > 340 ? 154 : 136, NORMAL, 340, 1, SOFT);
		}
		Slot *slot = findSlot(focus);
		if (items[focus].kind != ITEM_THEME && (items[focus].kind != ITEM_PICTURE || (slot && slot->custom))) {
			float k = 0.82f + 0.18f * easeBack(hoverTime / 16.0f), x = 60, y = 184 + (1 - pop) * 14;
			const bool slotCard = focus == CARD_ITEM;
			layer(2.5f);
			sprite(slotCard ? sheet_cartbgB_idx : sheet_cardB_idx, x, y, k, 1);
			int t = pick.sel % perPage();
			if (mode == MODE_PICK && coverTiles() && pick.count && pick.thumb[t].index == pick.sel && pick.thumb[t].state == T_OK)
				texture(&pick.thumb[t].tex, 112, 112, x - 37, y - 37, 74 / 112.0f, 1);
			else if (items[focus].kind == ITEM_FOLDER) folderFace(focus, x, y, 74 * k, true);
			else if (slotCard) art(focus, x, y + 5.25f * k, 62 * k, true, 1);
			else art(focus, x, y, 74 * k, true, 1);
			sprite(slotCard ? sheet_cartB_idx : sheet_frameB_idx, x, y, k, 1);
		}
		if (playKnown && items[focus].kind == ITEM_TITLE && mode != MODE_PICK) playPill(focus);
		if (hasAwards(focus) && mode != MODE_PICK) {
			snprintf(buf, sizeof buf, T("%d von %d Erfolgen"), awardCount[listIndex(focus)].done, awardCount[listIndex(focus)].count);
			pill(buf, playKnown ? 188 : 212);
		}
	} else if (kind == CELL_PULSE) drawPulseTop();
	else if (kind == CELL_CARDUU) {
		if (cardCount || cloudOn()) { cl.reveal = 0; bigCard(cardCount && !cards[0].fresh, 200, 106, first); }
		else { headline("Carduu", 104); text(cloudThere() ? T("Sammle Karten von 3DS-Spielern aus aller Welt") : T("Kommt bald"), 200, 136, NORMAL, 360, 1, SOFT); }
	} else if (kind == CELL_NOTE) {
		const int n = noteFind(cells[sel].item);
		if (n >= 0) {
			sprite(sheet_cardW_idx, 200, 104, 2.05f, 1);
			noteFace(&notes[n], 200, 104, 2.05f, true, true);
		}
	} else if (kind == CELL_MUSIC) {
		sprite(sheet_cardB_idx, 200, 88, 1.1f, 1);
		if (audioOwn()) coverDraw(mu.album, 200, 88, 82, 1, 1);
		else sprite(sheet_disc_idx, 200, 88, 82 / 56.0f, 1);
		sprite(sheet_frameB_idx, 200, 88, 1.1f, 1);
		text(track ? track : T("Kein Ton"), 200, 156, NORMAL, 340, 1, INK);
	} else if (kind == CELL_JUXT) {
		if (juxt.n) {
			const JuxtPost *p = &juxt.post[juxt.cur];
			juxtFaceAt(50, 72, 48);
			text(p->name, 84, 62, NORMAL, 290, 0, INK);
			text(p->game[0] ? p->game : "Juxt", 84, 81, SMALL, 290, 0, SOFT);
			if (juxt.hasPic) {
				const Tex3DS_SubTexture sub = { 320, 120, 0, 1, 320 / 512.0f, 1 - 120 / 128.0f };
				paperSheet(72, 94, 256, 96, C2D_Color32(255, 255, 255, 255));
				image((C2D_Image){ &juxt.picBig, &sub }, 72, 94, 0.8f, 1);
			} else for (int i = 0; i < juxt.topLines && i < 5; i++) text(i == 4 && juxt.topLines > 5 ? "..." : juxt.topLine[i], 30, 114 + i * 18, NORMAL, 344, 0, INK);
		} else {
			headline("Juxt", 104);
			text(juxt.err ? juxt.err : T("Posts werden geladen ..."), 200, 136, NORMAL, 340, 1, SOFT);
		}
	} else if (kind == CELL_STEPS) {
		snprintf(buf, sizeof buf, "%lu", steps);
		headline(buf, 104);
		text(T("Schritte insgesamt"), 200, 136, NORMAL, 340, 1, SOFT);
	} else if (kind == CELL_CLOCK) {
		clockText(buf, sizeof buf, "%H:%M");
		headline(buf, 104);
	} else headline(T("Willkommen"), 104);

	layer(1);
#ifdef MIVUU_RESIDENT
	if (session.paused.id && (mode == MODE_GRID || mode == MODE_MENU)) {
		sprite(sheet_trackpill_idx, 93, 20, 1, 1);
		sprite(sheet_pause_idx, 23, 20, 1, 1);
		text(pausedName(), 34, 20, SMALL, 136, 0, INK);
	} else
#endif
	if (track && kind != CELL_MUSIC && mode != MODE_CHAT) {
		sprite(sheet_trackpill_idx, 93, 20, 1, 1);
		sprite(audioPaused() ? sheet_pause_idx : sheet_play_idx, 23, 20, 1, 1);
		text(track, 34, 20, SMALL, 136, 0, INK);
	}
	int wifi = osGetWifiStrength();
	sprite(sheet_wifi0_idx + (wifi > 3 ? 3 : wifi), 228, 19, 1, 1);
	clockText(buf, sizeof buf, "%H:%M");
	text(buf, 243, 20, NORMAL, 60, 0, INK);
	clockText(buf, sizeof buf, english ? "%b %d" : "%d.%m.");
	text(buf, 297, 20, NORMAL, 60, 0, SOFT);
	battery(373, 20);

	if (miiReady) {
		sprite(sheet_avatarbg_idx, 285, 212, 1, 1);
		texture(&miiTex, AVATAR, AVATAR, 285 - AVATAR / 4.0f, 212 - AVATAR / 4.0f, 0.5f, 1);
	} else sprite(sheet_avatar_idx, 285, 212, 1, 1);
	text(userName, 306, 204, NORMAL, 88, 0, INK);
	if (setup != 1) sprite(mode == MODE_GRID ? sheet_keyX_idx : sheet_keyB_idx, 313, 221, 1, 1);
	text(setup == 1 ? "" : mode == MODE_GRID ? T("Menü") : mode == MODE_MOVE ? T("Fertig") : T("Zurück"), 324, 221, SMALL, 70, 0, SOFT);

	drawToast(first);
}

// --- Unten: Panel mit Kacheln, Dock, Menue und Bildauswahl
static void drawCell(int i, float x, float y, float k)
{
	const Cell *c = &cells[i];
	const bool wide = c->w == 2, s = i == sel, compact = cfg.rows == 3, huge = cfg.rows == 1 && !wide;
	const float w = cellW(c), cx = x + w / 2, cy = y + cellH(c) / 2, z = cellZoom(c);
	const float kc = huge ? k * grid.tile / 84 : k * z; // eine Reihe: Rahmen vom grossen Cover, der ist schaerfer
	const bool slotCard = c->kind == CELL_CARD;
	const int card = slotCard ? huge ? sheet_cartbgB_idx : sheet_cartbgT_idx : huge ? sheet_cardB_idx : wide ? sheet_cardW_idx : sheet_cardT_idx, frm = slotCard ? huge ? sheet_cartB_idx : sheet_cartT_idx : huge ? sheet_frameB_idx : wide ? sheet_frameW_idx : sheet_frameT_idx;
	const float face = (huge ? 74 : 56) * kc;
	char buf[40];
	k *= z;
	sprite(card, cx, cy, kc, 1);
	if (c->kind == CELL_TITLE || (c->kind == CELL_PICTURE && !wide)) art(c->item, cx, cy, face, huge, 1);
	else if (slotCard) art(CARD_ITEM, cx, cy + (huge ? 5.25f : 4) * kc, (huge ? 62 : 47) * kc, huge, 1); // Fenster der Karte
	else if (c->kind == CELL_PICTURE) {
		Slot *t = findSlot(c->item);
		const Player *p = playing(c->item, ART_COVER);
		if (t && t->custom) texture(p ? (C3D_Tex *)&p->tex : &t->big, WIDE_W, WIDE_H, cx - 63 * k, cy - 28 * k, k, 1);
	} else if (c->kind == CELL_RESUME) {
		Slot *t = resumeItem >= 0 ? findSlot(resumeItem) : NULL;
		if (t && (t->custom || items[resumeItem].icon)) { // mittleres Band des Covers
			const Tex3DS_SubTexture sub = { 126, 56, 1 / 128.0f, 1 - 36 / 128.0f, 127 / 128.0f, 1 - 92 / 128.0f };
			image((C2D_Image){ &t->big, &sub }, cx - 63 * k, cy - 28 * k, k, 1);
		}
	} else if (c->kind == CELL_CLOCK) sprite(sheet_clockbg_idx, cx, cy, k, 1);
	else if (c->kind == CELL_FOLDER) folderFace(c->item, cx, cy, face, huge);
	else if (c->kind == CELL_CARDUU) carduuCell(cx, cy, huge ? kc * 74 / 56 : k, z);
	else if (c->kind == CELL_NOTE && noteFind(c->item) >= 0) noteFace(&notes[noteFind(c->item)], cx, cy, huge ? kc * 74 / 56 : k, wide, false);
	if (c->kind == CELL_PICTURE) {
		Slot *t = findSlot(c->item);
		if (t && !t->custom) sprite(sheet_plus_idx, cx, cy, k, 1);
	}
	sprite(frm, cx, cy, kc, 1);

	zoom = z > 1 ? z * 0.92f : compact && c->kind == CELL_CLOCK ? 0.78f : 1;
	if (c->kind == CELL_RESUME) {
		if (resumeItem >= 0 && compact) sprite(sheet_keyA_idx, cx - 29, cy + 7, 1, 1);
		else if (resumeItem >= 0) {
			sprite(sheet_tag_idx, cx + 7 * z, cy + 16 * z, z, 1);
			sprite(sheet_keyA_idx, cx - 34 * z, cy + 16 * z, z, 1);
			text(T("Weiterspielen"), cx - 24 * z, cy + 16 * z, SMALL, 84 * z, 0, INK);
		} else if (compact) text(T("Noch nichts"), cx, cy, SMALL, 76, 1, SOFT);
		else {
			text(T("Noch nichts gespielt"), cx, cy - 7 * z, SMALL, 120 * z, 1, INK);
			text(T("Such dir was aus!"), cx, cy + 9 * z, SMALL, 120 * z, 1, SOFT);
		}
	} else if (c->kind == CELL_MUSIC) {
		const char *track = songTitle();
		const bool play = track && !audioPaused();
		const float dx = compact ? x + 21 : x + 31 * z, dz = compact ? 0.5f : 0.75f * z;
		sprite(sheet_cardT_idx, dx, cy, dz, 1);
		if (audioOwn()) coverDraw(mu.album, dx, cy, 56 * dz, 1, 1); else sprite(sheet_disc_idx, dx, cy, dz, 1);
		sprite(sheet_frameT_idx, dx, cy, dz, 1);
		if (compact) {
			sprite(sheet_button_idx, x + 62, cy, 1, 1);
			sprite(play ? sheet_pause_idx : sheet_play_idx, x + 62, cy, 1, 1);
		} else {
			text(track ? track : T("Kein Ton"), x + 60 * z, cy - 18 * z, SMALL, 68 * z, 0, INK);
			if (play) for (int b = 0; b < 9; b++) { // kleine Pegelbalken
				float h = z * (2 + 3.2f * (1 + sinf(frame * (0.11f + b * 0.017f) + b * 2.1f)));
				C2D_DrawRectSolid(x + (61 + b * 5) * z, cy - z - h / 2, 0, 3 * z, h, C2D_Color32(110 + b * 14, 150 - b * 4, 255, 255));
			} else text("Pause", x + 60 * z, cy - 3 * z, SMALL, 68 * z, 0, SOFT);
			sprite(sheet_button_idx, x + 76 * z, cy + 17 * z, z, 1);
			sprite(play ? sheet_pause_idx : sheet_play_idx, x + 76 * z, cy + 17 * z, z, 1);
		}
	} else if (c->kind == CELL_CLOCK) {
		static const char *days[] = { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" };
		time_t now = time(NULL);
		struct tm *t = localtime(&now);
		clockText(buf, sizeof buf, "%H:%M");
		text(buf, cx, compact ? cy : cy - 8 * z, TITLE, compact ? 86 : 120 * z, 1, INK);
		if (english) strftime(buf, sizeof buf, "%A, %b %d", t);
		else snprintf(buf, sizeof buf, "%s, %d.%d.", days[t->tm_wday], t->tm_mday, t->tm_mon + 1);
		if (!compact) text(buf, cx, cy + 17 * z, SMALL, 116 * z, 1, INK);
	} else if (c->kind == CELL_JUXT) {
		if (!compact) {
			juxtFaceAt(x + 17 * z, cy - 16 * z, 22 * z);
			text(juxt.n ? juxt.post[juxt.cur].name : "Juxt", x + 31 * z, cy - 17 * z, SMALL, 96 * z, 0, SOFT);
		}
		if (!juxt.n) text(juxt.err ? juxt.err : T("Lädt ..."), cx, compact ? cy : cy + 8 * z, SMALL, compact ? 76 : 118 * z, 1, INK);
		const float first = compact ? -12 : 1, top = compact ? -19 : -8, end = compact ? 17 : 30;
		if (juxt.n && juxt.hasPic) { // Zeichnung rollt wie der Text herein und hinaus
			const float s = compact ? 76 / 118.0f : 0.86f * z, a = fmaxf(0, 1 - fabsf(juxt.y) / (juxt.y < 0 ? 20 : 26)), py = cy + (compact ? 0 : 11 * z) - juxt.y * 0.5f * z;
			const Tex3DS_SubTexture sub = { 118, 44, 0, 1, 118 / 128.0f, 1 - 44 / 128.0f };
			C2D_DrawRectSolid(cx - 60 * s, py - 23 * s, 0, 120 * s, 46 * s, C2D_Color32(120, 112, 170, 60 * a));
			image((C2D_Image){ &juxt.picSmall, &sub }, cx - 59 * s, py - 22 * s, s, a);
		} else for (int l = 0; l < juxt.lines && juxt.n; l++) { // Zeilen blenden am Rand vom Feld ein und aus
			const float ly = first + l * 12 - juxt.y, a = fminf(1, fminf((ly - top) / 7, (end - ly) / 6));
			if (a > 0) text(juxt.line[l], x + (compact ? 7 : 9 * z), cy + ly * zoom, SMALL, compact ? 76 : 118 * z, 0, (INK & 0xFFFFFF) | (u32)(255 * a) << 24);
		}
	} else if (c->kind == CELL_PULSE) pulseCell(x, cx, cy, z, compact);
	else if (c->kind == CELL_STEPS) {
		sprite(sheet_foot_idx, cx, cy - 9 * z, 0.8f * z, 1);
		snprintf(buf, sizeof buf, "%lu", steps);
		text(buf, cx, compact ? cy + 11 : cy + 16 * z, SMALL, compact ? 38 : 54 * z, 1, INK);
	}
	zoom = 1;
	if (s && mode != MODE_PICK) {
		if (huge) ring(sheet_ringAB_idx, sheet_ringBB_idx, cx, cy, kc);
		else ring(wide ? sheet_ringAW_idx : sheet_ringAT_idx, wide ? sheet_ringBW_idx : sheet_ringBT_idx, cx, cy, kc);
	}
}

static struct { int cell; float px, py; int cooldown, over, into; } drag = { .cell = -1, .into = -1 };

#define SIZE_X 270 // Knoepfe "kleiner" und "groesser" oben rechts
static void drawGrid(void)
{
	float left = 2 - scroll, right = fmaxf(contentEnd() + 12, 322) - scroll;
	panel(left, right);

	if (view) sprite(sheet_keyB_idx, 16, 17, 1, 1); else sprite(sheet_plus_idx, 17, 17, 0.6f, 1);
	text(view ? T("Zurück") : T("Neu"), 29, 17, SMALL, 60, 0, INK);
	int focus = focusItem();
	const char *name = view && !inDock() ? items[FOLDER0 + view - 1].name : focus >= 0 ? items[focus].name : T(widgetInfo[cells[sel].kind].label);
	text(mode == MODE_MOVE ? T("Kachel verschieben") : name, 178, 17, NORMAL, 144, 1, INK);
	for (int i = 0; i < 2; i++) sprite(i ? sheet_bigger_idx : sheet_smaller_idx, SIZE_X + i * 32, 17, 1, cfg.rows == (i ? 1 : 4) ? 0.3f : 1);

	for (int pass = 0; pass < 2; pass++) // Auswahl zuletzt, damit sie ueber den Nachbarn liegt
		for (int i = 0; i < cellCount; i++) {
			Cell *c = &cells[i];
			bool lifted = i == drag.cell || (mode == MODE_MOVE && i == sel);
			if (!pass) {
				c->x += (cellX(c) - c->x) * 0.22f;
				c->y += (cellY(c) - c->y) * 0.22f;
				const float want = lifted ? 0.1f : i == drag.into ? 0.14f : i == sel ? 0.06f : 0;
				c->k += (want - c->k) * (want > c->k ? 0.3f : 0.16f); // die alte Kachel sinkt langsamer zurueck, als die neue waechst
			}
			if ((i == sel) != pass) continue;
			float x = c->x - scroll, y = c->y;
			if (i == drag.cell) { x = drag.px - cellW(c) / 2; y = drag.py - cellH(c) / 2; }
			else if (lifted) y -= 3 + 2 * sinf(frame * 0.12f);
			if (x < -160 || x > 340) continue;
			float k = 1 + c->k;
			const float in = ((int)frame - (x > 0 ? x * 0.07f : 0) - c->row * 4) / 22; // von links nach rechts
			if (in < 1) { k *= 0.55f + 0.45f * easeBack(in); y += 150 * (1 - ease(in)); }
			if (launchItem >= 0 && i == sel) { // kurz Schwung holen, dann nach oben weg
				const float t = launchTime / 6.0f, up = (launchTime - 6) / 14.0f;
				if (up <= 0) k *= 1 - 0.1f * ease(t);
				else { k *= 0.9f + 0.5f * ease(up); y -= 330 * up * up; }
			}
			drawCell(i, x, y, k);
		}
	if (view && !cellCount) text(T("Der Ordner ist leer"), 160, 112, NORMAL, 260, 1, SOFT);
	if (!gameCount) text(T("Keine Spiele gefunden"), 234, 112, SMALL, 130, 1, SOFT);
	static float dockK[DOCK];
	for (int i = 0; i < DOCK; i++) {
		bool s = sel == cellCount + i;
		dockK[i] += ((s ? 0.1f : 0) - dockK[i]) * 0.25f;
		float x = dockX(i), y = DOCK_Y + 20 - 30 * dockK[i] + 60 * (1 - easeBack(((int)frame - 14 - i * 3) / 18.0f)), k = 1 + dockK[i];
		sprite(sheet_cardD_idx, x, y, k, 1);
		art(gameCount + i, x, y, 30 * k, false, 1);
		sprite(sheet_frameD_idx, x, y, k, 1);
		if (s) ring(sheet_ringAD_idx, sheet_ringBD_idx, x, y, k);
		if (i == 3 && newsUnread || i == 1 && cardsFresh()) { C2D_DrawCircleSolid(x + 15, y - 15, 0, 6, WHITE); C2D_DrawCircleSolid(x + 15, y - 15, 0, 4.5f, C2D_Color32(255, 90, 120, 255)); }
	}
	text("L", 22, DOCK_Y + 13, NORMAL, 40, 1, INK);
	text("Chat", 22, DOCK_Y + 28, SMALL, 44, 1, SOFT);
	text("R", 298, DOCK_Y + 13, NORMAL, 40, 1, INK);
	text(T("Freunde"), 297, DOCK_Y + 28, SMALL, 50, 1, SOFT);
}

// Menue
typedef enum { ACT_COVER, ACT_HERO, ACT_LOGO, ACT_MOVE, ACT_RESET, ACT_REMOVE, ACT_ADD, ACT_NEW, ACT_FOLDER, ACT_OUT, ACT_RENAME, ACT_SYMBOL, ACT_NEWFOLDER, ACT_SETTINGS, ACT_AWARDS, ACT_NOTES, ACT_SWITCH } Action;
static struct { int n, sel; float open; struct { const char *label; Action act; int arg; } e[12]; } menu;

static void entry(const char *label, Action act, int arg)
{
	menu.e[menu.n].label = label;
	menu.e[menu.n].act = act;
	menu.e[menu.n++].arg = arg;
}

static void startMenu(void) { menu.n = menu.sel = 0; menu.open = 0; mode = MODE_MENU; audioTick(false); }

#ifdef MIVUU_RESIDENT
static void switchMenu(void)
{
	startMenu();
	entry(T("Abbrechen"), ACT_SWITCH, 0);
	entry(T("Wechseln"), ACT_SWITCH, 1);
	menu.sel = 1;
}

// Center the verb and title as one line, including when a title is ellipsized.
static void switchLine(const char *verb, const char *name, float cy)
{
	const float label = fit(verb, SMALL, 80, zoom)->w;
	const float room = 204 - label - 5;
	const float width = fit(name, SMALL, room, zoom)->w;
	const float x = 160 - (label + 5 + width) / 2;
	text(verb, x, cy, SMALL, 80, 0, SOFT);
	text(name, x + label + 5, cy, SMALL, room, 0, INK);
}

static void switchHeading(float y)
{
	text(T("Spiel wechseln?"), 160, y + 8, NORMAL, 208, 1, INK);
	switchLine(T("Schließen"), pausedName(), y + 32);
	switchLine(T("Öffnen"), items[pendingItem].name, y + 49);
	text(T("Ungespeichertes geht verloren."), 160, y + 72, SMALL, 210, 1, INK);
	C2D_DrawRectSolid(64, y + 87, 0, 192, 1, (SOFT & 0x00ffffff) | 0x50000000);
}
#endif

static void dismissMenu(void)
{
#ifdef MIVUU_RESIDENT
	if (session.prompt) finishSwitch(false);
#endif
	mode = MODE_GRID;
}

static void openMenu(void)
{
	int focus = focusItem();
	bool dock = inDock();
	CellKind kind = dock ? CELL_TITLE : cells[sel].kind;
	const bool game = (kind == CELL_TITLE && focus >= 0) || (kind == CELL_CARD && cardIn);
	startMenu();
	if (kind == CELL_PICTURE) entry(T("Bild auswählen"), ACT_COVER, 0);
	else if (kind == CELL_FOLDER) {
		entry(T("Umbenennen"), ACT_RENAME, 0);
		entry(T("Symbol wählen"), ACT_SYMBOL, 0);
		entry(T("Bild von SteamGridDB"), ACT_COVER, 0);
	} else if (game) {
		if (hasAwards(focus)) entry(T("Erfolge ansehen"), ACT_AWARDS, focus);
		entry(T("Cover ändern"), ACT_COVER, 0);
		entry(T("Hintergrund ändern"), ACT_HERO, 0);
		entry(T("Logo ändern"), ACT_LOGO, 0);
		if (!dock && kind == CELL_TITLE) entry(view ? T("Aus dem Ordner nehmen") : T("In einen Ordner legen"), view ? ACT_OUT : ACT_FOLDER, focus);
	}
	if (kind == CELL_TITLE && !dock) entry(T("Notizen dazu"), ACT_NOTES, focus);
	if (kind == CELL_RESUME && hasAwards(focus)) entry(T("Erfolge ansehen"), ACT_AWARDS, focus);
	if (!dock) entry(T("Verschieben"), ACT_MOVE, 0);
	if (game) entry(T("Bilder zurücksetzen"), ACT_RESET, 0);
	if (kind != CELL_TITLE) entry(kind == CELL_FOLDER ? T("Ordner auflösen") : T("Widget entfernen"), ACT_REMOVE, 0);
	if (!view) entry(T("Neuer Ordner / Widget"), ACT_ADD, 0);
	entry(T("Einstellungen"), ACT_SETTINGS, 0);
}

static void openWidgetMenu(void)
{
	startMenu();
	entry(T("Neuer Ordner"), ACT_NEWFOLDER, 0);
	entry(T("SteamGridDB-Bild (breit)"), ACT_NEW, 1);
	entry(T("SteamGridDB-Bild (klein)"), ACT_NEW, 0);
	for (int k = CELL_RESUME; k <= CELL_CARD; k++) if (!hasCell(k, -1)) entry(T(widgetInfo[k].label), ACT_NEW, -k);
}

static int menuStep(void) { return menu.n > 8 ? 212 / menu.n : 26; } // viele Zeilen passen nur enger
#ifdef MIVUU_RESIDENT
enum { SWITCH_HEADER = 96, SWITCH_BUTTON_H = 30, SWITCH_BUTTON_W = 102 };
static float switchCenter(int i) { return i ? 215 : 105; }
static int switchHit(touchPosition t)
{
	if (abs((int)t.py - (120 + SWITCH_HEADER / 2)) >= SWITCH_BUTTON_H / 2) return -1;
	for (int i = 0; i < 2; i++)
		if (fabsf(t.px - switchCenter(i)) < SWITCH_BUTTON_W / 2) return i;
	return -1;
}

static void drawSwitch(float y)
{
	switchHeading(y);
	const float cy = y + SWITCH_HEADER + SWITCH_BUTTON_H / 2;
	for (int i = 0; i < 2; i++) {
		const float cx = switchCenter(i);
		C2D_Image row = C2D_SpriteSheetGetImage(sheet, i == menu.sel ? sheet_rowsel_idx : sheet_row_idx);
		// Retain the theme's row padding and shadow around the 284 x 30 face.
		const float scale = SWITCH_BUTTON_W / 284.0f;
		C2D_DrawImageAt(row, cx - 150 * scale, cy - 20, 0, NULL, scale, 1);
		text(menu.e[i].label, cx, cy, NORMAL, SWITCH_BUTTON_W - 8, 1, INK);
	}
}
#endif

static int menuHeight(void)
{
#ifdef MIVUU_RESIDENT
	if (session.prompt) return SWITCH_HEADER + SWITCH_BUTTON_H;
#endif
	return menu.n * menuStep();
}
static float menuTop(void) { return 120 - menuHeight() / 2.0f; }

static void drawMenu(void)
{
	menu.open = fminf(1, menu.open + 1 / 13.0f);
	const float z = 0.8f + 0.2f * easeBack(menu.open);
	C2D_ViewTranslate(160 - 160 * z, 120 - 120 * z);
	C2D_ViewScale(z, z);
	float y = menuTop(), body = menuHeight() - 28;
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_menuT_idx), 30, y - 26, 0, NULL, 1, 1);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_menuM_idx), 30, y + 14, 0, NULL, 1, body / 8);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sheet_menuB_idx), 30, y + 14 + body, 0, NULL, 1, 1);
#ifdef MIVUU_RESIDENT
	if (session.prompt) { drawSwitch(y); C2D_ViewReset(); return; }
#endif
	for (int i = 0; i < menu.n; i++) {
		float cy = y + (i + 0.5f) * menuStep();
		if (i == menu.sel) sprite(sheet_hilite_idx, 160, cy, 1, 1);
		text(menu.e[i].label, 160, cy, NORMAL, 206, 1, INK);
	}
	C2D_ViewReset();
}

static void thumbRect(int k, float *cx, float *cy)
{
	bool t = coverTiles();
	*cx = t ? 53 + k % 4 * 71 : 88 + k % 2 * 144;
	*cy = ROW_Y + 32 + (t ? k / 4 : k / 2) * PITCH;
}

static void drawPicker(void)
{
	static const char *tab[ART_KINDS] = { "Cover", "Hintergründe", "Logos" };
	bool t = coverTiles();
	int first = pick.sel - pick.sel % perPage();
	char buf[64];
	text(T(tab[pick.kind]), 10, 17, SMALL, 80, 0, INK);
	text(pick.gameCount ? pick.games[pick.game].name : pick.term, 208, 17, NORMAL, 180, 1, INK);
	panel(2, 318);
	for (int k = 0; k < perPage() && first + k < pick.count; k++) {
		float cx, cy;
		thumbRect(k, &cx, &cy);
		sprite(t ? sheet_cardT_idx : sheet_cardW_idx, cx, cy, 1, 1);
		if (pick.thumb[k].index == first + k && pick.thumb[k].state == T_OK)
			texture(&pick.thumb[k].tex, t ? 112 : WIDE_W, t ? 112 : WIDE_H, cx - (t ? 28 : 63), cy - 28, t ? 0.5f : 1, 1);
		else if (pick.thumb[k].index == first + k) text(T("Defekt"), cx, cy, SMALL, 56, 1, SOFT);
		else for (int d = 0; d < 3; d++) C2D_DrawCircleSolid(cx - 9 + d * 9, cy, 0, 2 + sinf(frame * 0.14f - d), C2D_Color32(170, 160, 225, 255));
		sprite(t ? sheet_frameT_idx : sheet_frameW_idx, cx, cy, 1, 1);
		if (first + k == pick.sel) ring(t ? sheet_ringAT_idx : sheet_ringAW_idx, t ? sheet_ringBT_idx : sheet_ringBW_idx, cx, cy, 1);
	}
	if (pick.message) {
		bool busy = net.state == BUSY && !pick.count;
		text(pick.message, 160, busy ? 98 : 112, NORMAL, 280, 1, SOFT);
		if (busy) { // zeigt, dass es weitergeht und woran es gerade haengt
			snprintf(buf, sizeof buf, "%s  (%llu s)", netStage, (osGetTime() - netStart) / 1000);
			text(buf, 160, 120, SMALL, 280, 1, SOFT);
		}
	}
	// Fusszeile
	float y = 206;
	sprite(sheet_keyA_idx, 18, y, 1, 1);
	text(T("Nehmen"), 29, y, SMALL, 60, 0, INK);
	sprite(sheet_keyY_idx, 88, y, 1, 1);
	text(T("Suchen"), 99, y, SMALL, 60, 0, INK);
	sprite(sheet_keyX_idx, 154, y, 1, 1);
	if (pick.gameCount > 1) snprintf(buf, sizeof buf, T("Anderes Spiel (%d/%d)"), pick.game + 1, pick.gameCount);
	else strcpy(buf, T("Anderes Spiel"));
	text(buf, 165, y, SMALL, 150, 0, pick.gameCount > 1 ? INK : SOFT);
	if (pick.item != THEME_ITEM) for (int i = 0; i < 2; i++) { // Umschalter, auch mit START
		const float x = 54 + i * 107;
		const bool on = pick.animated == i;
		sprite(sheet_tag_idx, x, 227, 1, 1);
		if (on) {
			const u32 c = lookDark ? C2D_Color32(96, 84, 170, 255) : C2D_Color32(214, 206, 255, 255);
			C2D_DrawRectSolid(x - 43, 219, 0, 86, 16, c);
			C2D_DrawCircleSolid(x - 43, 227, 0, 8, c);
			C2D_DrawCircleSolid(x + 43, 227, 0, 8, c);
		}
		text(i ? T("Animiert") : T("Statisch"), x, 227, SMALL, 86, 1, on ? INK : SOFT);
	}
	if (items[pick.item].kind == ITEM_PICTURE) text(T("SELECT: Bildart"), 268, 227, SMALL, 96, 1, SOFT);
	else if (pick.count > perPage()) {
		snprintf(buf, sizeof buf, T("L / R: %d von %d"), pick.sel / perPage() + 1, (pick.count + perPage() - 1) / perPage());
		text(buf, 268, 227, SMALL, 96, 1, SOFT);
	}
}

static void drawBottom(void)
{
#ifdef MIVUU_RESIDENT
	if (powerVisible && powerFrame==POWER_FRAMES) return;
#endif
	static int was, wasMode, wasView, dir = 1;
	static float in = 1, dim;
	const int full = mode >= MODE_PICK ? mode : MODE_GRID, now = full * 100 + (mode == MODE_LIST ? page.id + 1 : 0) + view * 1000;
	if (now != was) { // Seiten schieben sich von rechts herein und beim Zurueckgehen von links
		dir = full == MODE_GRID && wasMode != MODE_GRID ? -1 : 1;
		if (view != wasView) dir = 0; // Ordner gehen auf
		if (was) in = 0;
		was = now;
		wasMode = full;
		wasView = view;
	}
	in = fminf(1, in + 0.075f);
	const float e = ease(in), z = dir ? 1 : 0.88f + 0.12f * e;
	backdrop(320);
	C2D_ViewTranslate(160 + (1 - e) * 70 * dir - 160 * z, 120 - 120 * z);
	C2D_ViewScale(z, z);
	if (mode == MODE_PICK) drawPicker();
	else if (mode == MODE_LIST) drawPage();
	else if (mode == MODE_CHAT) drawChatBottom();
	else if (mode == MODE_MUSIC) drawMusicBottom();
	else if (mode == MODE_NOTES) drawNotes();
	else if (mode == MODE_CARDS) drawCards();
	else drawGrid();
	C2D_ViewReset();
	if (e < 1) C2D_DrawRectSolid(0, 0, 0, 320, 240, lookDark ? C2D_Color32(32, 32, 42, (u8)(235 * (1 - e))) : C2D_Color32(243, 243, 248, (u8)(235 * (1 - e))));
	dim += ((mode == MODE_MENU) - dim) * 0.25f; // hellt nach dem Menue weich wieder auf
	if (dim > 0.02f) C2D_DrawRectSolid(0, 0, 0, 320, 240, lookDark ? C2D_Color32(14, 14, 22, (u8)(170 * dim)) : C2D_Color32(236, 235, 246, (u8)(190 * dim)));
	if (mode == MODE_MENU) drawMenu();
}

static void blankScreen(bool name)
{
	if (!aptMainLoop()) return;
	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
	C2D_TextBufClear(textBuf);
	for (int i = 0; i < 2; i++) {
		C3D_RenderTarget *to = i ? bottom : top;
		C2D_TargetClear(to, 0);
		C2D_SceneBegin(to);
		backdrop(i ? 320 : 400);
		if (!i && name) text("Mivuu", 200, 112, TITLE, 380, 1, INK);
#ifdef MIVUU_RESIDENT
		if (i && name) text(T("Lädt ..."), 160, 120, NORMAL, 280, 1, INK);
#endif
	}
	C3D_FrameEnd(0);
}
static void loadingScreen(void) { blankScreen(true); } // nur beim allerersten Start, oder wenn viele Spiele dazugekommen sind

// ---------------------------------------------------------------- Eingabe
static void launchApplet(NS_APPID id)
{
#ifdef MIVUU_RESIDENT
    C3D_FrameSync();
    Result rc=residentLaunchApplet(id,NULL,0,0);
    nextTitleScan = 0;
    titleEpoch++;
    hidScanInput();
    if (R_FAILED(rc)) {
        char msg[56];
        snprintf(msg,sizeof msg,"System applet failed (%08lX)",(u32)rc);
        say(msg);
    }
#else
	aptLaunchSystemApplet(id, NULL, 0, 0);
#endif
	hoverTime = 0;
}

static void startAuto(void)
{
	if (net.state == BUSY && net.type == NET_AUTO) { autoCancel = true; return; }
	if (net.state != IDLE) { say(T("Gleich nochmal versuchen")); return; }
	if (!needKey()) return;
	autoDone = autoLoaded = 0;
	autoCancel = false;
	startNet(NET_AUTO);
}

// ---------------------------------------------------------------- Listen-Seiten, Chat und Einrichtung
static void keysChanged(void)
{
	if (sgdbKey[0]) diskText(KEY_FILE, sgdbKey);
	dcSave();
}

// --- Schnellmenue
#define BRIGHT_MIN 16
#define BRIGHT_STEP 14
static int brightness(int change) // Stufe 1 bis 10, 0: geht nicht
{
	u32 v;
	int level = 0;
	if (R_FAILED(gspLcdInit())) return 0;
	if (R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_BOTTOM, &v))) {
		level = ((int)v - BRIGHT_MIN + BRIGHT_STEP / 2) / BRIGHT_STEP + 1;
		level = level < 1 ? 1 : level > 10 ? 10 : level;
		if (change) {
			level += change;
			level = level < 1 ? 1 : level > 10 ? 10 : level;
			GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, BRIGHT_MIN + (level - 1) * BRIGHT_STEP);
		}
	}
	gspLcdExit();
	return level;
}

static bool wifiOff(void) { return OS_SharedConfig->network_state == 7; }

static void playText(char *t, size_t cap, unsigned m)
{
	if (m < 60) snprintf(t, cap, T("%u Min."), m);
	else snprintf(t, cap, T("%u Std. %u Min."), m / 60, m % 60);
}

// --- Sortieren: nur Spiele tauschen die Plaetze, Widgets und Ordner bleiben, wo sie sind
#define ORDER_FILE ROOT "/reihenfolge.txt"
static int sortBy;
static int foldChar(const char **p) // vergleicht ohne Gross/Klein und ohne Akzente
{
	static const char latin[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
	int c = (u8)*(*p)++;
	if (c == 0xC3 && ((u8)**p & 0xC0) == 0x80) return latin[(u8)*(*p)++ & 63];
	return tolower(c);
}
static int foldCompare(const char *a, const char *b)
{
	int x, y;
	do { x = foldChar(&a); y = foldChar(&b); } while (x && x == y);
	return x - y;
}
static bool foldFind(const char *s, const char *what)
{
	for (; *s; foldChar(&s)) {
		const char *a = s, *b = what;
		while (*b) { const char *b2 = b; if (!*a || foldChar(&a) != foldChar(&b2)) break; b = b2; }
		if (!*b) return true;
	}
	return false;
}
static int byChoice(const void *pa, const void *pb)
{
	const int a = *(const int *)pa, b = *(const int *)pb;
	const u32 x = sortBy == 2 ? playMinutes(a) : playLast(a), y = sortBy == 2 ? playMinutes(b) : playLast(b);
	if (sortBy > 1 && x != y) return x < y ? 1 : -1;
	return foldCompare(items[a].name, items[b].name);
}

static void sortTitles(int by) // 1 Name, 2 Spielzeit, 3 zuletzt gespielt, 0 eigene Reihenfolge zurueck
{
	leaveFolder();
	int *order = malloc((cellCount + 1) * sizeof *order), n = 0;
	if (!order) return;
	for (int i = 0; i < cellCount; i++) if (cells[i].kind == CELL_TITLE) order[n++] = cells[i].item;
	if (by) {
		DiskFile d;
		FILE *f = cfg.sorted ? NULL : diskBegin(&d); // eigene Reihenfolge merken
		for (int i = 0; f && i < n; i++) fprintf(f, "%s\n", items[order[i]].dir);
		if (f) diskEnd(&d, ORDER_FILE);
		sortBy = by;
		qsort(order, n, sizeof *order, byChoice);
	} else {
		diskFlush();
		FILE *f = fopen(ORDER_FILE, "r");
		char line[80];
		int at = 0;
		while (f && at < n && fgets(line, sizeof line, f)) { // Gemerktes nach vorn ziehen, Neues bleibt hinten
			line[strcspn(line, "\r\n")] = 0;
			for (int i = at; i < n; i++) if (!strcmp(items[order[i]].dir, line)) {
				const int t = order[i];
				memmove(&order[at + 1], &order[at], (i - at) * sizeof *order);
				order[at++] = t;
				break;
			}
		}
		if (f) fclose(f);
	}
	for (int i = 0, k = 0; i < cellCount; i++) if (cells[i].kind == CELL_TITLE) cells[i].item = order[k++];
	free(order);
	cfg.sorted = by;
	saveSettings();
	saveLayout();
	sel = lastCell = 0;
	scrollTarget = 0;
	mode = MODE_GRID;
	hoverTime = 0;
	sceneAsked = soundAsked = false;
	say(by ? T("Sortiert") : T("Deine Reihenfolge ist zurück"));
}

static void startSearch(void)
{
	char t[40] = "";
	if (!keyboard(T("Welches Spiel suchst du?"), t, sizeof t)) return;
	strcpy(searchTerm, t);
	openPage(PAGE_SEARCH);
}

static void showTitle(int item) // Kachel ansteuern, notfalls in ihrem Ordner
{
	leaveFolder();
	mode = MODE_GRID;
	for (int v = 0; v <= FOLDERS; v++)
		for (int i = 0; i < lists[v].n; i++) if (item == CARD_ITEM ? lists[v].c[i].kind == CELL_CARD : lists[v].c[i].kind == CELL_TITLE && lists[v].c[i].item == item) {
			if (v) openFolder(FOLDER0 + v - 1);
			sel = -1;
			selectCell(i);
			return;
		}
}

static int played(int i) { return i == gameCount ? CARD_ITEM : i; } // Umkehrung von listIndex
static const char *yearName(int i) { return i >= 0 ? items[played(i)].name : T("Gelöschtes Spiel"); }
static const char *months[] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember" };
static int bestMonth(const PlayYear *y) { int b = 0; for (int i = 1; i < 12; i++) if (y->month[i] > y->month[b]) b = i; return b; }
static int yearItem(void) // Spiel zur gewaehlten Zeile, -1: keins
{
	if (!page.n) return -1;
	const PlayYear *y = playYear();
	const int a = page.rows[page.sel].arg;
	return played(a >= 10 ? y->top[a - 10] : a == 2 ? y->longestItem : a == 3 ? y->mostItem : -1);
}

static void row(const char *title, const char *sub, int arg)
{
	if (page.n == ROWS) return;
	Row *r = &page.rows[page.n++];
	memset(r, 0, sizeof *r);
	snprintf(r->title, sizeof r->title, "%s", title);
	snprintf(r->sub, sizeof r->sub, "%s", sub ? sub : "");
	r->arg = arg;
	r->sprite = -1;
	r->mii = -1;
}

static void defaultNames(void) // vorgegebene Namen in die gewaehlte Sprache holen, eigene bleiben
{
	for (int i = 0; i < DOCK; i++) langSwap(items[gameCount + i].name, sizeof items[0].name);
	for (int i = PICTURE0; i < THEME_ITEM; i++) if (!strcmp(items[i].name, "Bild") || !strcmp(items[i].name, "Picture") || !strcmp(items[i].name, "Ordner") || !strcmp(items[i].name, "Folder")) langSwap(items[i].name, sizeof items[0].name);
	langSwap(items[CARD_ITEM].name, sizeof items[0].name);
	langSwap(items[CARD_ITEM].publisher, sizeof items[0].publisher);
	langSwap(miiInfo, sizeof miiInfo);
}

static void setLang(int lang)
{
	english = cfg.lang = lang;
	defaultNames();
	saveSettings();
}

static void tellServer(void) // auf welchen Servern man ist, kurz oben einblenden
{
	server = friendsServer();
	if (server) say(server == SERVER_PRETENDO ? T("Du bist auf den Pretendo-Servern") : T("Du bist auf den Nintendo-Servern"));
}

static void fillPage(void)
{
	char a[100];
	page.n = 0;
	switch (page.id) {
	case PAGE_NEWS:
		for (int i = 0; i < newsCount; i++) {
			strftime(a, sizeof a, english ? "%b %d  %H:%M" : "%d.%m.  %H:%M", localtime(&news[i].when));
			row(news[i].text, news[i].when ? a : T("Eigene News"), i);
		}
		newsUnread = 0;
		break;
	case PAGE_FRIENDS:
		for (int i = 0; i < friendCount; i++) {
			const Friend *f = &friends[i];
			strcpy(a, f->own ? T("Selbst eingetragen") : f->online ? "Online" : "Offline");
			for (int g = 0; f->game && g < gameCount; g++) if (items[g].id == f->game) snprintf(a, sizeof a, T("Spielt %.80s"), items[g].name);
			row(f->name, a, i);
			page.rows[page.n - 1].mii = i;
			page.rows[page.n - 1].dot = f->own ? 0 : f->online ? 1 : 2;
		}
		break;
	case PAGE_CHANNELS:
		for (int i = 0; i < dcChannelCount; i++) {
			snprintf(a, sizeof a, "# %s", dcChannels[i].name);
			row(a, NULL, i);
		}
		row(T("Kanal hinzufügen"), dcChannelCount ? NULL : T("Per Link, am besten am PC oder Handy"), -1);
		break;
	case PAGE_LOGIN:
		row(page.message ? T("Nochmal versuchen") : T("Abbrechen"), page.message, 0);
		break;
	case PAGE_SETTINGS:
		if (up.found.tag[0]) { snprintf(a, sizeof a, T("Mivuu %s ist da!"), up.found.tag); row(a, T("Antippen zum Aktualisieren"), 11); }
		row(cfg.dark ? T("Dark Mode ist an") : T("Light Mode ist an"), T("Antippen zum Umschalten"), 0);
		row(T("Sprache"), english ? "English" : "Deutsch", 10);
		row("Theme", cfg.theme==THEME_LOCAL ? localThemes[themeIndex()].name : cfg.theme == THEME_OWN ? T("Eigenes Bild") : T(themes[cfg.theme].name), 1);
#ifdef MIVUU_HOME
		{ HomeMode home = homeModeRead(HOME_FLAG);
		  row(english ? "HOME Menu" : "HOME-Menü", home == HOME_UNKNOWN ? (english ? "Check SD card" : "SD-Karte prüfen") :
		      home == HOME_MIVUU ? "Mivuu" : "Nintendo HOME", 8); }
#else
		row(T("Autostart und HOME-Taste"), homeOn() ? T("An") : T("Aus"), 8);
#endif
		row(T("Alle Bilder holen"), net.state == BUSY && net.type == NET_AUTO ? T("Läuft, antippen zum Stoppen") : T("Cover, Hintergründe und Logos"), 2);
		row(T("Discord-Kanal"), dcFind(cfg.channel) >= 0 ? dcChannels[dcFind(cfg.channel)].name : T("Noch keiner gewählt"), 3);
		row(T("Mii auswählen"), miiInfo, 4);
		row(T("SteamGridDB-Key"), sgdbKey[0] ? T("Gespeichert") : T("Fehlt"), 5);
		row(dcLoggedIn() ? T("Von Discord abmelden") : T("Bei Discord anmelden"), dcLoggedIn() ? dc.name : NULL, 6);
		{ static const char *track[] = { "Modul fehlt, siehe README", "Antippen zum Einschalten", "Aus, antippen zum Einschalten", "Läuft noch nicht, 3DS neu starten", "An" };
		row(T("Erfolge in Spielen"), T(track[trackState()]), 9); }
		row(T("Carduu und Pulsuu"), cloudOn() ? T("An") : T("Aus"), 12);
		row(T("Einrichtung nochmal starten"), NULL, 7);
		if (!up.found.tag[0]) row("Mivuu " RELEASE, up.state == U_NONE ? T("Neueste Version") : T("Nach Updates suchen"), 11);
		break;
	case PAGE_UPDATE:
		if (up.state == U_LOAD) row(T("Abbrechen"), NULL, 3);
		else if (up.state == U_NEW) { row(T("Jetzt aktualisieren"), T("Danach startet Mivuu neu"), 1); row(T("Später"), NULL, 0); }
		else if (up.state != U_DONE && up.state != U_CHECK) row(T("Nach Updates suchen"), NULL, 2);
		break;
	case PAGE_ONLINE:
		if (!cloudThere()) { page.message = T("Kommt bald"); break; }
		if (!cfg.online || setup) row(T("Weiter"), T("Carduu und Pulsuu starten"), 0);
		snprintf(a, sizeof a, T("Name: %s"), cardName());
		row(a, T("Antippen zum Ändern"), 1);
		row(cfg.hideCountry ? T("Land: nicht zeigen") : T("Land: zeigen"), countryName(consoleCountry), 2);
		if (!cfg.online || setup) break;
		row(T("Karten ansehen"), "Carduu", 3);
		if (cfg.online == 1) row(T("Meine Daten löschen"), T("Vom Server, danach ist beides aus"), 4);
		else row(T("Wieder einschalten"), cfg.online == 2 ? T("Deine alte Karte wird noch gelöscht") : "Carduu, Pulsuu", 0);
		break;
	case PAGE_AWARDS:
		for (int i = 0; i < awards.count; i++) {
			const Award *w = &awards.list[i];
			if (w->done) snprintf(a, sizeof a, T("Freigeschaltet, %d Punkte"), w->points);
			else if (w->parts) snprintf(a, sizeof a, T("%d von %d Teilen, %d Punkte"), w->partsDone, w->parts, w->points);
			else snprintf(a, sizeof a, T("%d Punkte%s"), w->points, w->missable ? T(", verpassbar") : "");
			row(w->name, a, i);
			page.rows[page.n - 1].dot = w->done ? 1 : 2;
		}
		break;
	case PAGE_QUICK: {
		u8 v = 0;
		const int b = brightness(0);
		if (b) snprintf(a, sizeof a, T("Links / Rechts: %d %%"), b * 10); else strcpy(a, T("Geht hier nicht"));
		row(T("Helligkeit"), a, 0);
		row(T("WLAN"), wifiOff() ? T("Aus") : T("An"), 1);
		bool known = R_SUCCEEDED(mcuHwcInit());
		if (known) { known = R_SUCCEEDED(MCUHWC_GetBatteryLevel(&v)); mcuHwcExit(); }
		snprintf(a, sizeof a, "%s%d %%%s", known ? "" : T("etwa "), known ? v : (int)(batteryLevel * 100), charging ? T(", lädt") : "");
		row(T("Akku"), a, 2);
		row(T("Jahresrückblick"), playKnown ? NULL : T("Kein Spielverlauf"), 3);
		row(T("Sortieren und suchen"), NULL, 4);
		row("Carduu", T("Karten anderer Spieler"), 7);
#ifndef MIVUU_RESIDENT
		row("Homebrew Launcher", NULL, 5);
		row(T("Zum HOME-Menü"), T("Mivuu beenden"), 6);
#endif
		break; }
	case PAGE_SORT:
		row(T("Spiel suchen"), T("Geht auch mit SELECT"), 9);
		row(T("Nach Name"), cfg.sorted == 1 ? T("Aktiv") : NULL, 1);
		if (playKnown) {
			row(T("Nach Spielzeit"), cfg.sorted == 2 ? T("Aktiv") : NULL, 2);
			row(T("Zuletzt gespielt"), cfg.sorted == 3 ? T("Aktiv") : NULL, 3);
		}
		if (cfg.sorted) row(T("Meine Reihenfolge"), T("Wie vor dem Sortieren"), 0);
		break;
	case PAGE_SEARCH:
		for (int i = 0; i < gameCount; i++) {
			if (!foldFind(items[i].name, searchTerm)) continue;
			playText(a, sizeof a, playMinutes(i));
			row(items[i].name, playKnown ? playMinutes(i) ? a : T("Noch nicht gespielt") : NULL, i);
		}
		break;
	case PAGE_YEAR: {
		const PlayYear *y = playYear();
		char t[40];
		if (!y->total) break;
		playText(t, sizeof t, y->total);
		snprintf(a, sizeof a, T("an %d %s"), y->days, y->days == 1 ? T("Tag") : T("Tagen"));
		row(t, a, 0);
		if (y->top[0] >= 0) row(T("Spiel des Jahres"), yearName(y->top[0]), 10);
		row(T("Lieblingsmonat"), T(months[bestMonth(y)]), 1);
		row(T("Längste Session"), yearName(y->longestItem), 2);
		if (y->mostItem >= 0) row(T("Am öftesten gestartet"), yearName(y->mostItem), 3);
		for (int i = 1; i < PLAY_TOP && y->top[i] >= 0; i++) { snprintf(t, sizeof t, T("Platz %d"), i + 1); row(t, yearName(y->top[i]), 10 + i); }
		break; }
#ifdef MIVUU_HOME
	case PAGE_HOME: {
		HomeMode home = homeModeRead(HOME_FLAG);
		const char *selected = english ? "Selected" : "Ausgewählt";
		row("Nintendo HOME", home == HOME_NINTENDO ? selected : NULL, HOME_NINTENDO);
		row("Mivuu", home == HOME_MIVUU ? selected : NULL, HOME_MIVUU);
		if (home != HOME_UNKNOWN) page.sel = home;
		break; }
#else
	case PAGE_HOME:
		if (page.message && page.message[0] == 'l') row(T("Autostart ausschalten"), T("Dann starten Spiele sofort wieder"), 1);
		else if (page.message) row(T("3DS neu starten"), T("Danach ist alles aktiv"), 2);
		else row(homeOn() ? T("Ausschalten") : T("Einschalten"), homeOn() ? T("Alles wie vorher") : T("Kann man jederzeit rückgängig machen"), homeOn());
		break;
#endif
	case PAGE_THEMES:
		for (int i = 0; i < THEME_COUNT; i++) row(T(themes[i].name), NULL, i);
        for (int i=0;i<installedCount;i++) row(localThemes[i].name,localThemes[i].author,LOCAL_ROW+i);
        if (installedCount) row(english?"Theme music":"Theme-Musik",themeMusic?(english?"On":"An"):(english?"Off":"Aus"),THEME_LOCAL);
		row(T("Theme suchen ..."), T("Bild zu einem Spiel von SteamGridDB"), THEME_OWN);
		break;
	case PAGE_FOLDERPICK:
		row(T("Neuer Ordner"), NULL, -1);
		for (int i = 0; i < lists[0].n; i++) if (lists[0].c[i].kind == CELL_FOLDER) row(items[lists[0].c[i].item].name, NULL, lists[0].c[i].item);
		break;
	case PAGE_SYMBOL: {
		static const char *names[] = { "Vorschau der Spiele", "Stern", "Herz", "Blitz", "Controller", "Krone", "Blatt", "Flamme", "Diamant" };
		for (int i = 0; i <= 8; i++) { row(T(names[i]), NULL, i); if (i) page.rows[i].sprite = sheet_fold0_idx + i - 1; }
		break; }
	case PAGE_KEYS:
		row(T("Am PC oder Handy einfügen"), T("Am einfachsten, gleiches WLAN nötig"), 0);
		row(T("Hier eintippen"), NULL, 1);
		if (setup) row((page.arg ? dcLoggedIn() : sgdbKey[0]) ? T("Weiter") : T("Überspringen"), T("Geht später in den Einstellungen"), 2);
		break;
	case PAGE_PAIR:
		row(T("Abbrechen"), NULL, 0);
		break;
	case PAGE_LANG:
		row("Deutsch", NULL, 0);
		row("English", NULL, 1);
		break;
	case PAGE_HELLO:
		row(T("Los geht's"), T("Dauert zwei Minuten"), 0);
		break;
	case PAGE_LOOK:
		row("Light Mode", T("Hell und perlig"), 0);
		row("Dark Mode", T("Dunkel, gut für abends"), 1);
		break;
	case PAGE_MII:
		row(T("Mein Mii nehmen"), T("Aus der Freundesliste"), 0);
		row(T("Anderes Mii aussuchen"), NULL, 1);
		break;
	case PAGE_DONE:
		row(T("Mivuu starten"), NULL, 0);
		break;
	}
	if (page.sel >= page.n) page.sel = page.n ? page.n - 1 : 0;
	if (page.first > page.sel) page.first = page.sel;
}

static void openPageArg(Page p, int arg)
{
	page.id = p;
	page.arg = arg;
	page.sel = page.first = 0;
	page.message = NULL;
	mode = MODE_LIST;
	hoverTime = 0;
	audioStopHover();
	if (p == PAGE_FRIENDS) { friendCount = 0; page.want = true; page.message = T("Lade Freunde ..."); }
	if (p == PAGE_LOGIN) { pairStop = false; page.want = true; }
	if (p == PAGE_AWARDS) {
		free(awards.list);
		awardsLoad(AWARD_ROOT, items[arg].id, &awards);
		awardShown = -1;
		awardPic = false;
	}
	if (p == PAGE_THEMES) page.sel = cfg.theme==THEME_LOCAL ? THEME_COUNT+themeIndex() : cfg.theme < THEME_COUNT ? cfg.theme : 0;
	if (p == PAGE_YEAR) playKnown = playLoad(playIds, gameCount + 1, selfId, arg);
	if (p == PAGE_PAIR) {
		u8 r[2] = { 0 };
		if (R_FAILED(sslcGenerateRandomData(r, 2))) { u64 t = svcGetSystemTick(); r[0] = t >> 3; r[1] = t >> 11; }
		snprintf(pairPin, sizeof pairPin, "%04d", (r[0] << 8 | r[1]) % 10000);
		pairStop = false;
		page.want = true;
	}
	fillPage();
}
static void openPage(Page p) { openPageArg(p, 0); }

static void openDiscord(void)
{
	if (!dcHasApp()) { openPageArg(PAGE_KEYS, 1); return; }
	if (!dcLoggedIn()) { openPage(PAGE_LOGIN); return; }
	if (dcFind(cfg.channel) < 0) { openPage(PAGE_CHANNELS); return; }
	mode = MODE_CHAT;
	chat.scroll = 0;
	chat.next = 0;
	audioStopHover();
}

// Einrichtung: feste Reihenfolge, jede Seite ist auch spaeter einzeln erreichbar
static void setupShow(int step)
{
	setup = step;
	audioSetup(step);
	switch (step) {
	case 1: openPage(PAGE_LANG); page.sel = english; break;
	case 2: openPage(PAGE_HELLO); break;
	case 3: openPage(PAGE_LOOK); page.sel = cfg.dark; break;
	case 4: openPageArg(PAGE_KEYS, 0); break;
	case 5: openPage(PAGE_THEMES); break;
	case 6: openPageArg(PAGE_KEYS, 1); break;
	case 7: openPage(PAGE_MII); break;
	case 8: openPage(PAGE_DONE); break;
	default: setup = 0; mode = MODE_GRID; hoverTime = 0; saveSettings(); tellServer();
	}
}

static void pageBack(void)
{
	audioTick(false);
	if (page.id == PAGE_PAIR) { pairStop = true; openPageArg(PAGE_KEYS, page.arg); return; }
	if (page.id == PAGE_LOGIN) pairStop = true;
	if (setup && page.id == PAGE_ONLINE) { setupShow(2); return; }
	if (setup) { if (setup > 1) setupShow(setup - 1); return; }
	if (page.id == PAGE_HOME) {
		openPage(PAGE_SETTINGS);
		for (int i = 0; i < page.n; ++i) if (page.rows[i].arg == 8) {
			page.sel = i;
			if (i >= ROWS_SHOWN) page.first = i - ROWS_SHOWN + 1;
			break;
		}
		return;
	}
	if (page.id == PAGE_THEMES || page.id == PAGE_KEYS || page.id == PAGE_CHANNELS || page.id == PAGE_LOGIN) { openPage(PAGE_SETTINGS); return; }
	if (page.id == PAGE_YEAR) { openPage(PAGE_QUICK); return; }
	if (page.id == PAGE_UPDATE) { 
		if (up.state == U_LOAD && up.want) { up.want = false; up.state = U_NEW; fillPage(); } // wartet noch auf das Netz
		else if (up.state == U_LOAD) netAbort = true;
		else if (up.state != U_DONE) openPage(PAGE_SETTINGS);
		return;
	}
	mode = MODE_GRID;
	hoverTime = 0;
}

#ifdef MIVUU_HOME
static void checkNow(void) { say("Update Mivuu with the full SD package"); }
#else
static void checkNow(void) { up.state = U_CHECK; up.want = true; fillPage(); }
#endif

static void pickMii(void)
{
	MiiSelectorConf conf;
	static MiiSelectorReturn ret;
	miiSelectorInit(&conf);
	miiSelectorSetTitle(&conf, T("Welches Mii bist du?"));
	miiSelectorSetOptions(&conf, MIISELECTOR_CANCEL);
	miiSelectorLaunch(&conf, &ret);
	netNote("Mii-Auswahl: abgebrochen %d, Gast %d, Pruefsumme %d, Version %d", (int)ret.no_mii_selected, (int)ret.guest_mii_was_selected, miiSelectorChecksumIsValid(&ret), *(u8 *)&ret.mii);
	if (ret.no_mii_selected || ret.guest_mii_was_selected) return;
	if (*(u8 *)&ret.mii != 3) { say(T("Das Mii konnte nicht gelesen werden")); return; }
	u8 raw[MII_BYTES] = { 0 };
	memcpy(raw, &ret.mii, sizeof ret.mii);
	FILE *f = fopen(ROOT "/mii.bin", "wb");
	if (f) { fwrite(raw, 1, sizeof raw, f); fclose(f); }
	miiReady = false;
	miiNext = 0;
}

static void newFolder(int withTitle)
{
	char name[40] = "";
	int item = -1;
	for (int i = FOLDERS - 1; i >= 0; i--) if (!hasCell(CELL_FOLDER, FOLDER0 + i)) item = FOLDER0 + i;
	if (item < 0) { say(T("Mehr Ordner gehen nicht")); return; }
	if (!keyboard(T("Name vom Ordner"), name, sizeof name)) return;
	leaveFolder();
	snprintf(items[item].name, sizeof items[item].name, "%s", name);
	items[item].symbol = 0;
	refresh(item);
	int at = inDock() ? cellCount : sel + 1;
	addCell(at, CELL_FOLDER, item);
	if (withTitle >= 0) intoFolder(withTitle, item);
	sel = -1;
	for (int i = 0; i < cellCount; i++) if (cells[i].kind == CELL_FOLDER && cells[i].item == item) selectCell(i);
	saveLayout();
}

static bool typeKey(const char *hint, char *out, size_t cap)
{
	char t[128] = "";
	size_t n = 0;
	if (!keyboard(hint, t, cap < sizeof t ? cap : sizeof t)) return false;
	for (char *p = t; *p && n < cap - 1; p++) if (isalnum((u8)*p) || strchr("._-", *p)) out[n++] = *p;
	out[n] = 0;
	return n;
}

static void pageKey(char key)
{
	const Row *r = page.n ? &page.rows[page.sel] : NULL;
	int arg = r ? r->arg : -1;
	audioTick(key == 'A');
	switch (page.id) {
	case PAGE_NEWS:
		if (key == 'A') { char t[150] = ""; if (keyboard(T("Was gibt's Neues?"), t, sizeof t)) { newsAdd(t); fillPage(); } }
		if (key == 'Y' && r) { newsRemove(arg); fillPage(); }
		if (key == 'X') launchApplet(APPID_NOTIFICATIONS);
		break;
	case PAGE_FRIENDS:
		if (key == 'A') { char t[46] = ""; if (keyboard(T("Name vom Freund"), t, sizeof t)) { friendsAddOwn(FRIENDS_FILE, t); openPage(PAGE_FRIENDS); } }
		if (key == 'Y' && r) {
			if (friends[arg].own) { friendsRemoveOwn(FRIENDS_FILE, friends[arg].name); openPage(PAGE_FRIENDS); }
			else say(T("Diese Freunde bitte im Original löschen"));
		}
		if (key == 'X') launchApplet(APPID_FRIENDS_LIST);
		break;
	case PAGE_CHANNELS:
		if (key == 'Y' && arg >= 0) { page.arg = arg; page.want = true; break; }
		if (key != 'A') break;
		if (arg < 0) { openPageArg(PAGE_KEYS, 2); break; }
		snprintf(cfg.channel, sizeof cfg.channel, "%s", dcChannels[arg].id);
		cfg.lastMsg[0] = 0;
		chat.n = chat.lines = 0;
		chat.newest[0] = 0;
		saveSettings();
		if (setup) setupShow(7); else openDiscord();
		break;
	case PAGE_LOGIN:
		if (page.message) openPage(PAGE_LOGIN); else pageBack();
		break;
	case PAGE_SETTINGS:
		if (key != 'A') break;
		if (arg == 0) { cfg.dark = !cfg.dark; lookNext = 0; saveSettings(); fillPage(); }
		if (arg == 1) openPage(PAGE_THEMES);
		if (arg == 2) { startAuto(); if (mode == MODE_LIST) fillPage(); }
		if (arg == 3) openPage(PAGE_CHANNELS);
		if (arg == 4) { pickMii(); fillPage(); }
		if (arg == 5) openPageArg(PAGE_KEYS, 0);
		if (arg == 6) {
			if (dcLoggedIn()) { dc.access[0] = dc.refresh[0] = 0; dcSave(); say(T("Abgemeldet")); fillPage(); }
			else openPageArg(dcHasApp() ? PAGE_LOGIN : PAGE_KEYS, dcHasApp() ? 0 : 1);
		}
		if (arg == 12) openPage(PAGE_ONLINE);
		if (arg == 7) setupShow(1);
		if (arg == 11) { openPage(PAGE_UPDATE); toastTime = 0; if (up.state == U_IDLE) checkNow(); }
		if (arg == 10) { setLang(!english); fillPage(); }
		if (arg == 8) openPage(PAGE_HOME);
		if (arg == 9) {
			const TrackState s = trackState();
			if (s == TRACK_MISSING) say(T("Erst \"3DS Achievements\" installieren, siehe README"));
			else if (s == TRACK_ON) say(T("Mehr dazu in der App 3DS Achievements"));
			else { const char *why = trackAllow(); say(why ? why : T("An ab dem nächsten Neustart")); fillPage(); }
		}
		break;
	case PAGE_ONLINE:
		if (key != 'A' || !r) break;
		if (arg == 4) { cfg.online = 2; cl.next = 0; say(T("Deine Karte wird gelöscht ...")); }
		else if (arg == 0) {
			const bool first = !cfg.online || setup;
			cfg.online = 1;
			cl.sent = false;
			cl.next = 0;
			if (first) { saveSettings(); if (setup) setupShow(3); else { mode = MODE_GRID; hoverTime = 0; } break; }
		}
		else if (arg == 1) {
			char t[44];
			snprintf(t, sizeof t, "%s", cardName());
			if (!nameKeyboard(t)) break;
			snprintf(cfg.cardName, sizeof cfg.cardName, "%s", t);
			cl.sent = false;
			cl.next = 0;
		} else if (arg == 2) { cfg.hideCountry = !cfg.hideCountry; cl.sent = false; cl.next = 0; }
		else { openCards(); break; }
		saveSettings();
		fillPage();
		break;
	case PAGE_UPDATE:
		if (key != 'A' || !r) break;
		if (arg == 0 || arg == 3) pageBack();
		if (arg == 1) { up.state = U_LOAD; up.want = true; up.error = UP_OK; up.percent = up.step = 0; fillPage(); }
		if (arg == 2) checkNow();
		break;
	case PAGE_QUICK:
		if (key != 'A') break;
		if (arg == 0) { brightness(brightness(0) == 10 ? -9 : 1); fillPage(); }
		if (arg == 1) {
			const bool on = wifiOff();
			Result r = nwmExtInit();
			if (R_SUCCEEDED(r)) { r = NWMEXT_ControlWirelessEnabled(on); nwmExtExit(); }
			say(R_FAILED(r) ? T("WLAN lässt sich hier nicht umschalten") : on ? T("WLAN wird eingeschaltet") : T("WLAN wird ausgeschaltet"));
		}
		if (arg == 3) { if (playKnown) openPageArg(PAGE_YEAR, thisYear); else say(job.state != IDLE && job.type == JOB_START ? T("Einen Moment noch ...") : T("Der 3DS gibt den Spielverlauf nicht her")); }
		if (arg == 4) openPage(PAGE_SORT);
#ifndef MIVUU_RESIDENT
		if (arg == 5) { runNext = hbMenuPath(); leave = true; }
		if (arg == 6) leave = true;
#endif
		break;
	case PAGE_SORT:
		if (key != 'A') break;
		if (arg == 9) startSearch(); else sortTitles(arg);
		break;
	case PAGE_SEARCH:
		if (key == 'A' && r) showTitle(arg);
		if (key == 'Y') startSearch();
		break;
	case PAGE_YEAR:
		if (key == 'Y') openPageArg(PAGE_YEAR, page.arg - 1);
		if (key == 'X' && page.arg < thisYear) openPageArg(PAGE_YEAR, page.arg + 1);
		if (key == 'A' && yearItem() >= 0) showTitle(yearItem());
		break;
#ifdef MIVUU_HOME
	case PAGE_HOME:
		if (key == 'A') {
			bool saved = homeModeSet(arg);
			fillPage();
			say(saved ? (english ? "Saved. Restart to apply." : "Gespeichert. Bitte neu starten.") :
			    (english ? "Could not save. Check SD files." : "Fehler. SD-Dateien prüfen."));
		}
		break;
#else
	case PAGE_HOME: {
		if (key != 'A') break;
		if (arg == 2) { APT_HardwareResetAsync(); break; }
		if (arg) romfsExit(); // laeuft Mivuu aus boot.3dsx, muss die Datei zum Tauschen zu sein
		const char *why = arg ? homeDisable() : homeEnable(self);
		if (arg) { if (!homeMenuUp()) runNext = ROOT "/Mivuu.3dsx"; leave = true; } // romfs ist zu: weiter ins HOME-Menue, nur ohne das frisch starten
		else if (why) say(why);
		else { openPage(PAGE_HOME); page.message = "an"; fillPage(); }
		break; }
#endif
	case PAGE_THEMES:
		if (key != 'A') break;
		if (arg == THEME_OWN) { openPicker(THEME_ITEM, ART_HERO); break; }
        if (arg==THEME_LOCAL) {
            themeMusic=!themeMusic;
            useThemeMusic(); saveSettings(); fillPage(); break;
        }
        newerTheme=0;
        themeReady=false;
        if (arg>=LOCAL_ROW && arg<LOCAL_ROW+installedCount) {
            strcpy(themeDir,localThemes[arg-LOCAL_ROW].dir);
            cfg.theme=THEME_LOCAL;
            wantTheme=true;
        } else cfg.theme=arg;
        useThemeMusic();
		saveSettings();
		if (setup) setupShow(6); else say(T("Theme geändert"));
		break;
	case PAGE_FOLDERPICK: {
		if (key != 'A') break;
		int title = page.arg;
		mode = MODE_GRID;
		if (arg < 0) newFolder(title);
		else { intoFolder(title, arg); saveLayout(); say(T("Verschoben")); }
		break; }
	case PAGE_SYMBOL:
		if (key != 'A') break;
		items[page.arg].symbol = arg;
		{ char base[80]; snprintf(base, sizeof base, ROOT "/%s/cover", items[page.arg].dir); artDelete(base); }
		refresh(page.arg);
		saveLayout();
		mode = MODE_GRID;
		break;
	case PAGE_KEYS:
		if (key != 'A') break;
		if (arg == 0) openPageArg(PAGE_PAIR, page.arg);
		if (arg == 1) {
			if (page.arg == 0 && !typeKey(T("API-Key von SteamGridDB"), sgdbKey, sizeof sgdbKey)) break;
			if (page.arg == 1 && (!typeKey(T("Client ID der App"), dc.app, sizeof dc.app) || !typeKey(T("Client Secret der App"), dc.secret, sizeof dc.secret)
				|| !typeKey(T("Bot-Token der App"), dc.bot, sizeof dc.bot))) break;
			if (page.arg == 2) {
				char id[24] = "", name[31] = "";
				if (!typeKey(T("Kanal-ID"), id, sizeof id) || !keyboard(T("Name vom Kanal"), name, sizeof name)) break;
				if (!dcAdd(id, name)) { say(T("Das ist keine gültige Kanal-ID")); break; }
			}
			keysChanged();
			keysDone(page.arg);
		}
		if (arg == 2) { setupShow(page.arg ? 7 : 5); }
		break;
	case PAGE_PAIR: pageBack(); break;
	case PAGE_AWARDS: break;
	case PAGE_LANG: if (key == 'A') { setLang(arg); setupShow(2); } break;
	case PAGE_HELLO: if (key == 'A') { if (cloudThere()) openPage(PAGE_ONLINE); else setupShow(3); } break;
	case PAGE_LOOK:
		if (key != 'A') break;
		if (cfg.dark != arg) { cfg.dark = arg; lookNext = 0; }
		setupShow(4);
		break;
	case PAGE_MII:
		if (key != 'A') break;
		if (arg) pickMii(); else { remove(ROOT "/mii.bin"); miiReady = false; miiNext = 0; }
		setupShow(8);
		break;
	case PAGE_DONE: if (key == 'A') setupShow(0); break;
	}
}

// Nach dem Eintragen, what: 0 SteamGridDB, 1 Discord-App, 2 Discord-Kanal
static void keysDone(int what)
{
	say(T("Gespeichert"));
	if (what == 1 && dcHasApp()) openPage(dcLoggedIn() ? PAGE_CHANNELS : PAGE_LOGIN);
	else if (what == 1) { say(T("Client ID, Secret und Bot-Token fehlen noch")); openPageArg(PAGE_KEYS, 1); }
	else if (what == 2) openPage(PAGE_CHANNELS);
	else if (setup) setupShow(5);
	else openPage(PAGE_SETTINGS);
}

static const char *pageTitle(void)
{
#ifdef MIVUU_HOME
	if (page.id == PAGE_HOME) return english ? "HOME Menu" : "HOME-Menü";
#endif
	if (page.id == PAGE_AWARDS) return items[page.arg].name;
	static const char *names[] = { [PAGE_NEWS] = "Mitteilungen", [PAGE_FRIENDS] = "Freunde", [PAGE_CHANNELS] = "Discord-Kanäle", [PAGE_LOGIN] = "Anmelden",
		[PAGE_SETTINGS] = "Einstellungen", [PAGE_THEMES] = "Themes", [PAGE_FOLDERPICK] = "In welchen Ordner?", [PAGE_SYMBOL] = "Symbol wählen", [PAGE_KEYS] = "Verbinden",
		[PAGE_PAIR] = "Warte auf Eingabe", [PAGE_QUICK] = "Schnellmenü", [PAGE_SORT] = "Sortieren und suchen", [PAGE_SEARCH] = "Suche", [PAGE_YEAR] = "Jahresrückblick", [PAGE_HOME] = "Autostart", [PAGE_AWARDS] = "Erfolge", [PAGE_UPDATE] = "Update", [PAGE_ONLINE] = "Carduu und Pulsuu", [PAGE_LANG] = "Sprache", [PAGE_HELLO] = "Willkommen", [PAGE_LOOK] = "Aussehen", [PAGE_MII] = "Dein Mii", [PAGE_DONE] = "Fertig" };
	return page.id == PAGE_FRIENDS && server ? T(server == SERVER_PRETENDO ? "Pretendo-Freunde" : "Nintendo-Freunde") : T(names[page.id]);
}

static void drawYearTop(void)
{
	const PlayYear *y = playYear();
	char a[80], t[40];
	const int what = page.n ? page.rows[page.sel].arg : 0, item = yearItem();
	snprintf(a, sizeof a, T("Dein %d"), page.arg);
	layer(0);
	text(a, 200, 52, NORMAL, 300, 1, SOFT);
	layer(3);
	if (!y->total) { headline(T("Nichts gespielt"), 110); return; }
	if (what == 0) {
		snprintf(a, sizeof a, "%lu %s", y->total / 60, y->total / 60 == 1 ? T("Stunde") : T("Stunden"));
		headline(a, 96);
		snprintf(a, sizeof a, T("gespielt an %d %s"), y->days, y->days == 1 ? T("Tag") : T("Tagen"));
		text(a, 200, 134, NORMAL, 340, 1, INK);
		playText(t, sizeof t, y->days ? y->total / y->days : 0);
		snprintf(a, sizeof a, T("Im Schnitt %s pro Spieltag"), t);
		text(a, 200, 154, NORMAL, 340, 1, SOFT);
	} else if (what == 1) {
		const int best = bestMonth(y);
		playText(t, sizeof t, y->month[best]);
		snprintf(a, sizeof a, "%s: %s", T(months[best]), t);
		text(a, 200, 78, NORMAL, 340, 1, INK);
		for (int i = 0; i < 12; i++) {
			const float h = 2 + 62.0f * y->month[i] / y->month[best], x = 64 + i * 23;
			C2D_DrawRectangle(x, 166 - h, 0, 17, h, i == best ? C2D_Color32(120, 200, 255, 255) : C2D_Color32(160, 150, 220, 130), i == best ? C2D_Color32(190, 150, 255, 255) : C2D_Color32(160, 150, 220, 130),
				i == best ? C2D_Color32(190, 150, 255, 255) : C2D_Color32(160, 150, 220, 90), i == best ? C2D_Color32(255, 160, 210, 255) : C2D_Color32(160, 150, 220, 90));
			snprintf(t, sizeof t, "%c", months[i][0]);
			text(t, x + 8.5f, 176, SMALL, 20, 1, SOFT);
		}
	} else {
		sprite(sheet_cardB_idx, 82, 124, 1.25f, 1);
		if (item >= 0) art(item, 82, 124, 92, true, 1); else sprite(sheet_plus_idx, 82, 124, 1, 1);
		sprite(sheet_frameB_idx, 82, 124, 1.25f, 1);
		snprintf(a, sizeof a, "%s", what == 2 ? T("Längste Session") : what == 3 ? T("Am öftesten gestartet") : what == 10 ? T("Spiel des Jahres") : page.rows[page.sel].title);
		text(a, 150, 88, NORMAL, 235, 0, SOFT);
		text(item >= 0 ? items[item].name : yearName(-1), 150, 112, NORMAL, 235, 0, INK);
		if (what == 3) snprintf(t, sizeof t, T("%lu mal"), y->starts); else playText(t, sizeof t, what == 2 ? y->longest : playYearMinutes(listIndex(item)));
		text(t, 150, 142, textWidth(t, TITLE) > 235 ? NORMAL : TITLE, 235, 0, INK);
	}
}

static int awardLine;
static void awardText(const char *s, int kind) { if (awardLine < 4) text(s, 122, 125 + awardLine++ * 17, NORMAL, 262, 0, INK); }

static void drawAwardTop(void)
{
	char a[90];
	if (!page.n) { headline(T("Keine Erfolge"), 110); return; }
	const Award *w = &awards.list[page.rows[page.sel].arg];
	layer(0);
	snprintf(a, sizeof a, T("%d von %d Erfolgen, %d von %d Punkten"), awards.done, awards.count, awards.earned, awards.points);
	text(a, 200, 44, SMALL, 360, 1, SOFT);
	const float full = 300, part = full * awards.done / awards.count;
	C2D_DrawRectSolid(50, 55, 0, full, 5, lookDark ? C2D_Color32(60, 60, 78, 255) : C2D_Color32(222, 221, 236, 255));
	C2D_DrawRectangle(50, 55, 0, part, 5, C2D_Color32(80, 205, 255, 255), C2D_Color32(200, 110, 250, 255), C2D_Color32(80, 205, 255, 255), C2D_Color32(200, 110, 250, 255));
	layer(3);
	sprite(sheet_cardB_idx, 64, 118, 1, 1);
	if (awardPic) texture(&awardTex, AWARD_ICON, AWARD_ICON, 28, 82, 1.5f, 1);
	else sprite(sheet_fold0_idx, 64, 118, 1, w->done ? 1 : 0.35f);
	sprite(sheet_frameB_idx, 64, 118, 1, 1);
	text(w->name, 122, 86, NORMAL, 262, 0, INK);
	text(page.rows[page.sel].sub, 122, 103, SMALL, 262, 0, SOFT);
	awardLine = 0;
	wrapWords(w->text, 262, NORMAL, awardText, 0);
}

static const char *updateWhy(void) { return up.status < 0 ? sgdbError(up.status) : T("GitHub antwortet gerade nicht"); }

static void drawPageTop(void)
{
	if (page.id == PAGE_YEAR) { drawYearTop(); return; }
	if (page.id == PAGE_AWARDS) { drawAwardTop(); return; }
	char a[64];
	const char *head = pageTitle(), *l[4] = { "", "", "", "" };
	switch (page.id) {
	case PAGE_LANG: head = "Hallo! Hello!"; l[0] = "Welche Sprache möchtest du?"; l[1] = "Which language would you like?"; break;
	case PAGE_HELLO: head = T("Hallo!"); l[0] = T("Schön, dass du da bist."); l[1] = T("Wir richten Mivuu kurz ein."); break;
	case PAGE_LOOK: l[0] = T("Hell oder dunkel?"); l[1] = T("Du kannst es jederzeit ändern."); break;
	case PAGE_KEYS:
		if (page.arg == 2) { head = T("Kanal"); l[0] = T("Rechtsklick auf den Kanal in Discord,"); l[1] = T("\"Link kopieren\" und hier einfügen."); }
		else if (page.arg) { head = "Discord"; l[0] = T("Chatte mit deinem eigenen Konto."); l[1] = T("Einmal nötig: eine App bei Discord anlegen."); l[2] = T("Anleitung in der README"); }
		else { head = "SteamGridDB"; l[0] = T("Für Cover, Hintergründe, Logos und Themes."); l[1] = T("Key: steamgriddb.com > Einstellungen > API"); }
		break;
	case PAGE_PAIR:
		if (net.state == BUSY && net.type == NET_PAIR && osGetTime() - netStart > 700) { pairAddress(a, sizeof a); head = a; } else head = T("Moment ...");
		l[0] = T("Im Browser am PC oder Handy öffnen");
		l[1] = "PIN:";
		break;
	case PAGE_ONLINE:
		l[0] = T("Andere sehen Mii, Name, Land, 3 Spiele,");
		l[1] = T("Spielzeit und Erfolge. Pulsuu zählt nur,");
		l[2] = T("was gespielt wird. Kein echter Name!");
		break;
	case PAGE_QUICK: clockText(a, sizeof a, "%H:%M"); head = a; l[0] = T("Hallo"); l[1] = userName; break;
	case PAGE_SORT: head = T("Sortieren"); l[0] = T("Widgets und Ordner bleiben, wo sie sind."); break;
	case PAGE_SEARCH: head = searchTerm; l[0] = page.n == 1 ? T("1 Treffer") : page.n ? T("Mehrere Treffer") : T("Kein Treffer"); break;
#ifdef MIVUU_HOME
	case PAGE_HOME:
		l[0] = english ? "Which menu should open at startup?" : "Welches Menü soll beim Start öffnen?";
		l[1] = english ? "Your choice stays until you change it." : "Die Auswahl bleibt gespeichert.";
		l[2] = english ? "Restart your 3DS to apply." : "Starte den 3DS danach neu.";
		break;
#else
	case PAGE_HOME:
		if (page.message && page.message[0] == 'l') { head = T("Luma updaten"); l[0] = T("Der Autostart braucht Luma3DS 13.5,"); l[1] = T("sonst starten keine Spiele."); break; }
		if (page.message) { head = T("Eingeschaltet!"); l[0] = T("Aktiv ab dem nächsten Neustart."); break; }
		l[0] = T("Mivuu startet beim Einschalten.");
		l[1] = T("HOME im Spiel startet neu und führt hierher.");
		l[2] = T("Vorher im Spiel speichern!");
		if (homeCode()) { static char code[48]; snprintf(code, sizeof code, T("Letzter HOME-Code: %s"), homeCode()); l[0] = code; }
		break;
#endif
	case PAGE_UPDATE: {
		static const char *why[] = { [UP_BROKEN] = "Die Datei kam beschädigt an", [UP_CARD] = "Speichern klappt nicht, SD-Karte voll?", [UP_MEMORY] = "Nicht genug Speicher, 3DS neu starten" };
		static char big[60], small[60];
		head = "Mivuu " RELEASE;
		if (up.state == U_LOAD) {
			snprintf(big, sizeof big, "%d %%", up.step ? 100 : up.percent);
			head = big;
			l[0] = up.step ? T("Wird geprüft und ausgepackt ...") : T("Wird geladen ...");
			l[1] = T("Bitte nicht ausschalten");
			C2D_DrawRectSolid(80, 186, 0, 240, 6, lookDark ? C2D_Color32(60, 60, 78, 255) : C2D_Color32(222, 221, 236, 255));
			C2D_DrawRectangle(80, 186, 0, 2.4f * (up.step ? 100 : up.percent), 6, C2D_Color32(80, 205, 255, 255), C2D_Color32(200, 110, 250, 255), C2D_Color32(80, 205, 255, 255), C2D_Color32(200, 110, 250, 255));
		} else if (up.state == U_DONE) { head = T("Fertig!"); l[0] = homeOn() ? T("Der 3DS startet jetzt neu.") : T("Mivuu startet jetzt neu."); }
		else if (up.state == U_NEW) {
			snprintf(big, sizeof big, T("Mivuu %s ist da!"), up.found.tag);
			snprintf(small, sizeof small, T("Du hast Mivuu %s. Größe: %.1f MB"), RELEASE, up.found.size / 1048576.0);
			head = big;
			l[0] = up.error == UP_NET ? updateWhy() : up.error ? T(why[up.error]) : small;
			l[1] = T("Cover, Ordner und Einstellungen bleiben.");
		} else if (up.state == U_CHECK) l[0] = T("Suche nach Updates ...");
		else l[0] = up.state == U_NONE ? T("Du hast die neueste Version.") : up.status && up.status != 200 ? updateWhy() : "";
		break; }
	case PAGE_THEMES: l[0] = T("Farben oder ein Bild zu einem Spiel"); break;
	case PAGE_MII: l[0] = T("Das Bild kommt von Pretendo oder Nintendo."); break;
	case PAGE_DONE: head = T("Alles bereit!"); l[0] = T("L: Discord-Chat     R: Freunde"); l[1] = T("X: Anpassen     START: Schnellmenü"); l[2] = T("Kachel halten: verschieben"); break;
	case PAGE_NEWS: l[0] = T("Downloads, neue Spiele, eigene News"); break;
	case PAGE_FRIENDS: l[0] = server == SERVER_PRETENDO ? T("Freunde auf Pretendo und eigene Einträge") : server ? T("Freunde bei Nintendo und eigene Einträge") : T("Deine Freunde und eigene Einträge"); break;
	case PAGE_CHANNELS: l[0] = T("Du brauchst dort \"Kanäle verwalten\"."); break;
	case PAGE_LOGIN:
		head = page.message ? T("Hat nicht geklappt") : dcCode[0] ? dcCode : T("Moment ...");
		if (page.message) l[0] = page.message;
		else if (dcCode[0]) { l[0] = T("Am PC oder Handy: discord.com/activate"); l[1] = T("Dort diesen Code eingeben."); }
		else l[0] = netStage;
		break;
	default: break;
	}
	bool pair = page.id == PAGE_PAIR;
	if (pair) text(head, 200, 82, NORMAL, 380, 1, INK); else headline(head, 86);
	for (int i = 0; i < 3; i++) if (l[i][0] && !(pair && i == 1)) text(l[i], 200, (pair ? 106 : 124) + i * 19, NORMAL, 380, 1, SOFT);
	if (pair) headline(pairPin, 146);
	if (setup) for (int i = 1; i <= 8; i++) C2D_DrawCircleSolid(132 + i * 15, 186, 0, i == setup ? 4.5f : 3, i <= setup ? C2D_Color32(150, 130, 250, 255) : C2D_Color32(150, 150, 170, 110));
}

static void footer(char key, const char *label, float x)
{
	int idx = key == 'A' ? sheet_keyA_idx : key == 'B' ? sheet_keyB_idx : key == 'X' ? sheet_keyX_idx : sheet_keyY_idx;
	sprite(idx, x, 212, 1, 1);
	text(label, x + 11, 212, SMALL, 88, 0, INK);
}

static void drawPage(void)
{
	static const struct { const char *a, *y, *x; } hints[PAGE_DONE + 1] = { [PAGE_NEWS] = { "Schreiben", "Löschen", "Original" }, [PAGE_FRIENDS] = { "Neuer Freund", "Entfernen", "Original" },
		[PAGE_CHANNELS] = { "Öffnen", "Entfernen", NULL }, [PAGE_SEARCH] = { "Zeigen", "Neue Suche", NULL }, [PAGE_YEAR] = { "Zeigen", "Jahr davor", "Jahr danach" } };
	panel(2, 318);
	text(setup == 1 ? "" : T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	if (setup != 1) sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(pageTitle(), 208, 17, NORMAL, 180, 1, INK);
	for (int i = page.first; i < page.n && i < page.first + ROWS_SHOWN; i++) {
		const Row *r = &page.rows[i];
		float y = 58 + (i - page.first) * 36, x = 24;
		sprite(i == page.sel ? sheet_rowsel_idx : sheet_row_idx, 160, y, 1, 1);
		if (r->mii >= 0) {
			int s = r->mii % FACES;
			if (faces[s].friend == r->mii && faces[s].ok) texture(&faces[s].tex, AVATAR, AVATAR, x - 2, y - 14, 28.0f / AVATAR, 1);
			else sprite(sheet_avatar_idx, x + 12, y, 0.75f, 1);
			x += 32;
		} else if (r->sprite >= 0) { sprite(r->sprite, x + 11, y, 0.5f, 1); x += 32; }
		float right = 292;
		if (r->dot) { C2D_DrawCircleSolid(286, y, 0, 4.5f, r->dot == 1 ? C2D_Color32(90, 210, 140, 255) : C2D_Color32(150, 150, 170, 150)); right = 274; }
		text(r->title, x, r->sub[0] ? y - 8 : y - 1, r->sub[0] ? SMALL : NORMAL, right - x, 0, INK);
		if (r->sub[0]) text(r->sub, x, y + 5, SMALL, right - x, 0, SOFT);
	}
	if (page.n > ROWS_SHOWN) {
		float h = 140.0f * ROWS_SHOWN / page.n;
		C2D_DrawRectSolid(309, 42 + (140 - h) * page.first / (page.n - ROWS_SHOWN), 0, 3, h, C2D_Color32(160, 150, 220, 200));
	}
	if (!page.n && page.id != PAGE_UPDATE) {
		const char *m = page.message ? page.message : page.id == PAGE_NEWS ? T("Noch nichts los") : page.id == PAGE_FRIENDS ? T("Noch keine Freunde") : page.id == PAGE_YEAR ? T("In diesem Jahr war nichts") : T("Nichts gefunden");
		text(m, 160, 104, NORMAL, 280, 1, SOFT);
		if (net.state == BUSY && page.message) text(netStage, 160, 124, SMALL, 280, 1, SOFT);
	}
	if (page.id != PAGE_AWARDS && (page.n || page.id != PAGE_UPDATE)) footer('A', T(hints[page.id].a ? hints[page.id].a : "Auswählen"), 16);
	if (hints[page.id].y) footer('Y', T(hints[page.id].y), 122);
	if (hints[page.id].x) footer('X', T(hints[page.id].x), 228);
}

static void pageInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	int to = page.sel;
	if (page.n && down & KEY_UP && !to) to = page.n; // von ganz oben nach ganz unten und umgekehrt
	else if (down & KEY_DOWN && to == page.n - 1) to = -1;
	if (rep & KEY_UP) to--;
	if (rep & KEY_DOWN) to++;
	if (page.id == PAGE_QUICK && !page.sel && rep & (KEY_LEFT | KEY_RIGHT)) { brightness(rep & KEY_RIGHT ? 1 : -1); fillPage(); return; }
	if (rep & KEY_LEFT) to = to >= ROWS_SHOWN ? to - ROWS_SHOWN : 0;
	if (rep & KEY_RIGHT) to = to + ROWS_SHOWN < page.n ? to + ROWS_SHOWN : page.n - 1;
	if (to != page.sel && to >= 0 && to < page.n) { page.sel = to; audioTick(false); }
	if (page.sel < page.first) page.first = page.sel;
	if (page.sel >= page.first + ROWS_SHOWN) page.first = page.sel - ROWS_SHOWN + 1;
	char key = down & KEY_A ? 'A' : down & KEY_Y ? 'Y' : down & KEY_X ? 'X' : 0;
	if (up & KEY_TOUCH) {
		int i = page.first + (t.py - 40) / 36;
		if (t.py < 32) { if (t.px < 100) pageBack(); return; }
		if (t.py > 198) key = t.px < 107 ? 'A' : t.px < 214 ? 'Y' : 'X';
		else if (t.py >= 40 && i < page.n && i < page.first + ROWS_SHOWN) {
			bool list = page.id == PAGE_NEWS || page.id == PAGE_FRIENDS || page.id == PAGE_YEAR || page.id == PAGE_AWARDS; // dort waehlt Tippen nur aus
			page.sel = i;
			if (list) audioTick(false); else key = 'A';
		}
	}
	if (key) pageKey(key);
	else if (down & KEY_B) pageBack();
}

// --- Chat: Nachrichten oben, Bedienung unten
static void chatLine(const char *s, int kind)
{
	if (chat.lines == CHAT_LINES) return;
	snprintf(chat.line[chat.lines].s, sizeof chat.line[0].s, "%s", s);
	chat.line[chat.lines++].kind = kind;
}

static void wrapWords(const char *s, float max, int size, void (*emit)(const char *, int), int kind)
{
	char cur[120] = "", word[120], test[244];
	while (*s) {
		size_t n = 0;
		while (*s == ' ' || *s == '\n') s++;
		while (*s && *s != ' ' && *s != '\n' && n < 60) word[n++] = *s++;
		while ((*s & 0xC0) == 0x80 && n < sizeof word - 1) word[n++] = *s++; // kein UTF-8-Zeichen zerteilen
		word[n] = 0;
		if (!n) break;
		snprintf(test, sizeof test, "%s%s%s", cur, cur[0] ? " " : "", word);
		if (cur[0] && (strlen(test) >= sizeof cur || textWidth(test, size) > max)) { emit(cur, kind); strcpy(cur, word); }
		else snprintf(cur, sizeof cur, "%s", test);
	}
	if (cur[0]) emit(cur, kind);
}
static void wrapInto(const char *s, float max, int kind) { wrapWords(s, max, NORMAL, chatLine, kind); }

static void chatTake(void) // neue Nachrichten aus net uebernehmen
{
	chat.err = net.status == 200 ? NULL : dcError(net.status);
	if (net.status != 200) return;
	if (net.count && chat.n == net.count && !strcmp(chat.newest, net.msgs[0].id)) return;
	bool first = !cfg.lastMsg[0];
	int fresh = 0;
	while (fresh < net.count && strcmp(net.msgs[fresh].id, cfg.lastMsg)) fresh++;
	if (!first && mode != MODE_CHAT)
		for (int i = fresh - 1; i >= 0; i--) {
			if (net.msgs[i].mine) continue;
			char msg[160];
			snprintf(msg, sizeof msg, "Discord, %.40s: %.100s", net.msgs[i].author, net.msgs[i].text);
			if (i < 5) newsAdd(msg);
			if (!i) say(msg);
		}
	chat.n = net.count;
	chat.lines = 0;
	snprintf(chat.newest, sizeof chat.newest, "%s", net.count ? net.msgs[0].id : "");
	if (strcmp(cfg.lastMsg, chat.newest)) { strcpy(cfg.lastMsg, chat.newest); saveSettings(); }
	for (int i = net.count - 1; i >= 0; i--) {
		const DcMsg *m = &net.msgs[i];
		if (i == net.count - 1 || strcmp(m->author, net.msgs[i + 1].author)) chatLine(m->author, m->mine ? 1 : 2);
		wrapInto(m->text, 348, 0);
	}
}

static void drawChatTop(void)
{
	char a[140];
	const int ch = dcFind(cfg.channel);
	snprintf(a, sizeof a, "# %s", ch >= 0 ? dcChannels[ch].name : "");
	panel(2, 398);
	sprite(sheet_trackpill_idx, 93, 20, 1, 1);
	text(a, 20, 20, NORMAL, 150, 0, INK);
	int last = chat.lines - chat.scroll;
	float y = 178;
	for (int i = last - 1; i >= 0 && y > 46; i--, y -= 17) {
		int k = chat.line[i].kind;
		text(chat.line[i].s, k ? 22 : 30, y, NORMAL, 356, 0, k == 1 ? C2D_Color32(96, 140, 255, 255) : k == 2 ? C2D_Color32(190, 110, 240, 255) : INK);
	}
	if (!chat.lines) text(chat.err ? chat.err : chat.n ? "" : net.state == BUSY ? netStage : T("Noch keine Nachrichten"), 200, 110, NORMAL, 360, 1, SOFT);
	if (chat.err && chat.lines) text(chat.err, 14, 212, SMALL, 240, 0, SOFT);
}

static void drawChatBottom(void)
{
	panel(2, 318);
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	text("Discord", 208, 17, NORMAL, 180, 1, INK);
	static const struct { int key; const char *title, *sub; } b[3] = { { sheet_keyA_idx, "Nachricht schreiben", "" }, { sheet_keyX_idx, "Anderer Kanal", "" }, { sheet_keyY_idx, "Aktualisieren", "" } };
	for (int i = 0; i < 3; i++) {
		sprite(i ? sheet_row_idx : sheet_rowsel_idx, 160, 66 + i * 42, 1, 1);
		sprite(b[i].key, 34, 66 + i * 42, 1, 1);
		text(T(b[i].title), 160, 66 + i * 42, NORMAL, 220, 1, INK);
	}
	if (chat.sending) strcpy(chat.info, T("Sende ...")); else snprintf(chat.info, sizeof chat.info, T("Du schreibst als %s"), dc.name);
	text(chat.info, 160, 206, SMALL, 300, 1, SOFT);
	text(T("Hoch / Runter: ältere Nachrichten"), 160, 222, SMALL, 300, 1, SOFT);
}

static void chatInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	char key = down & KEY_A ? 'A' : down & KEY_X ? 'X' : down & KEY_Y ? 'Y' : down & (KEY_B | KEY_L) ? 'B' : 0;
	if (up & KEY_TOUCH) {
		if (t.py < 32 && t.px < 100) key = 'B';
		for (int i = 0; i < 3; i++) if (abs(t.py - (66 + i * 42)) < 19) key = "AXY"[i];
	}
	if (rep & KEY_UP && chat.scroll < chat.lines - 8) chat.scroll += 2;
	if (rep & KEY_DOWN) chat.scroll = chat.scroll > 2 ? chat.scroll - 2 : 0;
	if (key == 'B') { mode = MODE_GRID; hoverTime = 0; audioTick(false); }
	if (key == 'X') openPage(PAGE_CHANNELS);
	if (key == 'Y') { chat.next = 0; audioTick(false); }
	if (key == 'A' && !chat.sending) {
		char msg[128] = "";
		if (keyboard(T("Nachricht"), msg, sizeof msg)) { strcpy(chat.out, msg); chat.sending = true; chat.scroll = 0; audioTick(true); }
	}
}

static void activate(void)
{
	int i = focusItem();
	CellKind kind = inDock() ? CELL_TITLE : cells[sel].kind;
	audioTick(true);
	if (kind == CELL_MUSIC) { openMusic(); return; }
	if (kind == CELL_CARDUU) { openCards(); return; }
	if (kind == CELL_PULSE) { if (!cloudOn()) openPage(PAGE_ONLINE); else if (cl.known) cl.next = fmin(cl.next, osGetTime() + 1000); return; }
	if (kind == CELL_NOTE) { openNotes("", cells[sel].item); return; }
	if (kind == CELL_JUXT) { if (juxt.n) juxtShow((juxt.cur + 1) % juxt.n); return; }
	if (i < 0) return;
	audioStopHover();
	if (items[i].kind == ITEM_PICTURE) openPicker(i, ART_COVER);
	else if (items[i].kind == ITEM_TITLE) {
#ifdef MIVUU_RESIDENT
        residentSelect(i);
#else
        launchItem = i; launchTime = 0; saveLast(i);
#endif
    }
	else if (items[i].kind == ITEM_FOLDER) openFolder(i);
	else if (items[i].kind == ITEM_CARD) say(T("Steck erst eine Spielkarte ein"));
	else if (items[i].applet == APPID_NONE) openCards();
	else if (items[i].applet == APPID_GAME_NOTES) openNotes("", 0);
	else if (items[i].applet == APPID_FRIENDS_LIST) openPage(PAGE_FRIENDS);
	else if (items[i].applet == APPID_NOTIFICATIONS) openPage(PAGE_NEWS);
	else launchApplet(items[i].applet);
}

static void runMenu(void)
{
	Action act = menu.e[menu.sel].act;
	int arg = menu.e[menu.sel].arg, focus = focusItem();
	char base[128];
	mode = MODE_GRID;
	audioTick(true);
	switch (act) {
	case ACT_SWITCH:
#ifdef MIVUU_RESIDENT
		finishSwitch(arg != 0);
#endif
		break;
	case ACT_COVER: case ACT_HERO: case ACT_LOGO:
		openPicker(focus, (ArtKind)act); // gleiche Reihenfolge wie ArtKind
		break;
	case ACT_MOVE:
		mode = MODE_MOVE;
		break;
	case ACT_RESET:
		for (int k = 0; k < ART_KINDS; k++) {
			snprintf(base, sizeof base, ROOT "/%s/%s", items[focus].dir, artFile[k]);
			artDelete(base);
		}
		refresh(focus);
		say(T("Wieder wie im Original"));
		break;
	case ACT_REMOVE:
		if (cells[sel].kind == CELL_PICTURE || cells[sel].kind == CELL_FOLDER) {
			snprintf(base, sizeof base, ROOT "/%s/cover", items[focus].dir);
			artDelete(base);
			snprintf(base, sizeof base, ROOT "/%s/name.txt", items[focus].dir);
			remove(base);
			if (cells[sel].kind == CELL_FOLDER) { // die Spiele kommen zurueck auf die Hauptseite
				const int v = focus - FOLDER0 + 1;
				for (int i = 0; i < lists[v].n; i++) addCell(cellCount, CELL_TITLE, lists[v].c[i].item);
				lists[v].n = 0;
			} else strcpy(items[focus].name, T("Bild"));
			refresh(focus);
		}
		dropCell(sel);
		saveLayout();
		break;
	case ACT_FOLDER: openPageArg(PAGE_FOLDERPICK, arg); break;
	case ACT_OUT: {
		int v = view;
		dropCell(sel);
		view = 0;
		addCell(cellCount, CELL_TITLE, arg);
		view = v;
		layout(true);
		saveLayout();
		say(T("Liegt jetzt auf der Hauptseite"));
		break; }
	case ACT_RENAME: {
		char name[40];
		snprintf(name, sizeof name, "%s", items[focus].name);
		if (keyboard(T("Name vom Ordner"), name, sizeof name)) { snprintf(items[focus].name, sizeof items[0].name, "%s", name); saveLayout(); }
		break; }
	case ACT_SYMBOL: openPageArg(PAGE_SYMBOL, focus); break;
	case ACT_NEWFOLDER: newFolder(-1); break;
	case ACT_SETTINGS: openPage(PAGE_SETTINGS); break;
	case ACT_AWARDS: openPageArg(PAGE_AWARDS, arg); break;
	case ACT_NOTES: openNotes(items[arg].dir, 0); break;
	case ACT_ADD:
		openWidgetMenu();
		break;
	case ACT_NEW: {
		int at = inDock() ? cellCount : sel + 1, item = -1;
		CellKind kind = arg < 0 ? (CellKind)-arg : CELL_PICTURE;
		if (kind == CELL_PICTURE) {
			for (int i = PICTURES - 1; i >= 0; i--) if (!hasCell(CELL_PICTURE, PICTURE0 + i)) item = PICTURE0 + i;
			if (item < 0) { say(T("Mehr Bild-Widgets gehen nicht")); break; }
			items[item].wide = arg;
			refresh(item);
		}
		addCell(at, kind, item);
		sel = -1;
		selectCell(at);
		saveLayout();
		if (kind == CELL_PICTURE) openPicker(item, ART_COVER);
		break;
	}
	}
}

// Naechste Kachel in eine Richtung, -1 wenn dort nichts ist
static int neighbor(int from, int dx, int dy)
{
	const Cell *a = &cells[from];
	int best = -1;
	for (int i = 0; i < cellCount; i++) {
		const Cell *c = &cells[i];
		const Cell *b = best < 0 ? NULL : &cells[best];
		if (dy) {
			if (c->col >= a->col + a->cols || a->col >= c->col + c->cols) continue;
			if (dy > 0 && c->row >= a->row + a->rows && (!b || c->row < b->row || (c->row == b->row && c->col < b->col))) best = i;
			if (dy < 0 && c->row < a->row && (!b || c->row > b->row || (c->row == b->row && c->col < b->col))) best = i;
			continue;
		}
		if (c->row >= a->row + a->rows || a->row >= c->row + c->rows) continue;
		if (dx > 0 && c->col > a->col && (!b || c->col < b->col || (c->col == b->col && c->row < b->row))) best = i;
		if (dx < 0 && c->col < a->col && (!b || c->col > b->col || (c->col == b->col && c->row < b->row))) best = i;
	}
	return best;
}

static void startSearch(void);
static void gridKeys(u32 rep, u32 down)
{
	if (inDock()) {
		int d = sel - cellCount;
		if (rep & KEY_LEFT) selectCell(cellCount + (d + DOCK - 1) % DOCK);
		if (rep & KEY_RIGHT) selectCell(cellCount + (d + 1) % DOCK);
		if (down & KEY_UP && cellCount) selectCell(lastCell < cellCount ? lastCell : cellCount - 1);
	} else {
		int to = -1;
		if (rep & KEY_LEFT) to = neighbor(sel, -1, 0);
		if (rep & KEY_RIGHT) to = neighbor(sel, 1, 0);
		if (down & KEY_UP) to = neighbor(sel, 0, -1);
		if (down & KEY_DOWN) {
			to = neighbor(sel, 0, 1);
			if (to < 0) {
				int d = (cellX(&cells[sel]) + cellW(&cells[sel]) / 2 - scrollTarget - dockX(0) + 19) / 38;
				to = cellCount + (d < 0 ? 0 : d >= DOCK ? DOCK - 1 : d);
			}
		}
		selectCell(to);
	}
	if (down & KEY_START) { openPage(PAGE_QUICK); return; }
	if (down & KEY_SELECT) { startSearch(); return; }
	if (down & KEY_L) { openDiscord(); return; }
	if (down & KEY_R) { openPage(PAGE_FRIENDS); return; }
	if (down & KEY_B && view) { leaveFolder(); audioTick(false); return; }
	if (down & KEY_X) openMenu();
	else if (down & KEY_A) activate();
}

static void moveKeys(u32 rep, u32 down)
{
	int to = -1;
	if (rep & KEY_LEFT) to = neighbor(sel, -1, 0);
	if (rep & KEY_RIGHT) to = neighbor(sel, 1, 0);
	if (down & KEY_UP) to = neighbor(sel, 0, -1);
	if (down & KEY_DOWN) to = neighbor(sel, 0, 1);
	if (to >= 0) { moveCell(sel, to); sel = lastCell = to; showCell(sel); audioTick(false); }
	if (down & (KEY_A | KEY_B | KEY_X)) { mode = MODE_GRID; ownOrder(); saveLayout(); audioTick(true); }
}

static int cellAt(float x, float y)
{
	for (int i = 0; i < cellCount; i++)
		if (x >= cellX(&cells[i]) - 3 && x < cellX(&cells[i]) + cellW(&cells[i]) + 4 && y >= cellY(&cells[i]) - 3 && y < cellY(&cells[i]) + cellH(&cells[i]) + 4) return i;
	return -1;
}

static void setRows(int rows)
{
	if (rows < 1 || rows > 4) return;
	cfg.rows = rows;
	saveSettings();
	layout(false); // die Kacheln gleiten an den neuen Platz
	scrollTarget = 0;
	if (!inDock()) showCell(sel);
	if (juxt.n) juxtShow(juxt.cur); // andere Zeilenbreite
	audioTick(true);
}

static void gridTouch(u32 down, u32 held, u32 up)
{
	static float startX, startY, scrollStart;
	static int x, y, holdTime;
	static bool scrolling, began;
	touchPosition t;
	hidTouchRead(&t);
	if (down & KEY_TOUCH) { began = true; x = startX = t.px; y = startY = t.py; scrollStart = scrollTarget; scrolling = false; holdTime = 0; }
	if (held & KEY_TOUCH && began) {
		x = t.px; y = t.py;
		if (drag.cell >= 0) {
			drag.px = x; drag.py = y;
			if (x < 26) scrollTarget -= 4;
			if (x > 294) scrollTarget += 4;
			scrollTarget = fmaxf(0, fminf(maxScroll(), scrollTarget));
			int over = cellAt(x + scroll, y);
			// Spiel ueber der Mitte eines Ordners: hineinlegen statt Plaetze tauschen
			drag.into = over >= 0 && over != drag.cell && cells[over].kind == CELL_FOLDER && cells[drag.cell].kind == CELL_TITLE ? over : -1;
			if (drag.into >= 0) return;
			if (over != drag.over) drag.cooldown = 0; // erst tauschen, wenn der Stift kurz ueber dem Platz bleibt
			drag.over = over;
			if (over >= 0 && over != drag.cell && ++drag.cooldown > 5) {
				moveCell(drag.cell, over);
				drag.cell = sel = lastCell = over;
				drag.over = cellAt(x + scroll, y);
				drag.cooldown = -12;
				audioTick(false);
			}
			return;
		}
		if (!scrolling && (fabsf(x - startX) > 8 || fabsf(y - startY) > 8) && startY < DOCK_Y && startY > 32) scrolling = true;
		if (scrolling) scrollTarget = fmaxf(0, fminf(maxScroll(), scrollStart + startX - x));
		else if (++holdTime == HOLD_FRAMES && y < DOCK_Y) {
			int hit = cellAt(x + scroll, y);
			if (hit >= 0) {
				selectCell(hit);
				drag.cell = drag.over = hit;
				drag.cooldown = 0;
				drag.px = x; drag.py = y;
				audioTick(true);
			}
		}
	}
	if (!(up & KEY_TOUCH) || !began) return; // began: sonst tippt ein Stift, der noch von einer anderen Seite aufliegt, irgendein Spiel an
	began = false;
	if (drag.cell >= 0 && drag.into >= 0) {
		int folder = cells[drag.into].item, title = cells[drag.cell].item;
		drag.cell = drag.into = -1;
		intoFolder(title, folder);
		for (int i = 0; i < cellCount; i++) if (cells[i].kind == CELL_FOLDER && cells[i].item == folder) sel = lastCell = i;
		audioTick(true);
		ownOrder(); saveLayout();
		return;
	}
	if (drag.cell >= 0) {
		Cell *c = &cells[drag.cell];
		c->x = drag.px - cellW(c) / 2 + scroll; // von hier aus an den Platz gleiten
		c->y = drag.py - cellH(c) / 2;
		drag.cell = -1;
		showCell(sel);
		ownOrder(); saveLayout();
		return;
	}
	if (scrolling) return;
	int hit = -1;
	if (y < 32 && x >= SIZE_X - 16) { setRows(cfg.rows + (x < SIZE_X + 16 ? 1 : -1)); return; }
	if (y < 32) { if (x >= 96) openMenu(); else if (view) leaveFolder(); else openWidgetMenu(); return; }
	if (y >= DOCK_Y && x < 42) { openDiscord(); return; }
	if (y >= DOCK_Y && x > 278) { openPage(PAGE_FRIENDS); return; }
	if (y >= DOCK_Y) { for (int i = 0; i < DOCK; i++) if (fabsf(x - dockX(i)) < 19) hit = cellCount + i; }
	else if ((hit = cellAt(x + scroll, y)) >= 0 && cells[hit].kind == CELL_MUSIC && cfg.rows != 3) {
		const float z = cellZoom(&cells[hit]), px = (x + scroll - cellX(&cells[hit])) / z;
		if (px >= 60 && px <= 93 && y > cellY(&cells[hit]) + 38 * z) { // Knopf direkt bedienen
			selectCell(hit);
			playPause();
			return;
		}
	}
	if (hit >= 0 && hit == sel) activate();
	else selectCell(hit);
}

static void menuInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
#ifdef MIVUU_RESIDENT
	if (session.prompt && (down & (KEY_B | KEY_X))) { dismissMenu(); return; }
	// A held direction or a tap during the entrance animation must not confirm a close.
	if (session.prompt) {
		static int pressed = -1;
		if (menu.open < 1) { pressed = -1; return; }
		if (hidKeysHeld() & KEY_TOUCH) {
			hidTouchRead(&t);
			if (down & KEY_TOUCH) pressed = switchHit(t);
			if (pressed != switchHit(t)) pressed = -1;
			return;
		}
		if (up & KEY_TOUCH) {
			int hit = pressed;
			pressed = -1;
			if (hit < 0) { dismissMenu(); return; }
			menu.sel = hit;
			runMenu();
			return;
		}
		int target = down & KEY_LEFT ? 0 : down & KEY_RIGHT ? 1 : menu.sel;
		if (target != menu.sel) { menu.sel = target; audioTick(false); return; }
		if (down & KEY_A) runMenu();
		return;
	}
#endif
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	if (rep & KEY_UP) { menu.sel = (menu.sel + menu.n - 1) % menu.n; audioTick(false); }
	if (rep & KEY_DOWN) { menu.sel = (menu.sel + 1) % menu.n; audioTick(false); }
	if (up & KEY_TOUCH) {
		int i = floorf((t.py - menuTop()) / menuStep());
		if (i >= 0 && i < menu.n && t.px > 42 && t.px < 278) { menu.sel = i; runMenu(); } else dismissMenu();
		return;
	}
	if (down & KEY_A) runMenu();
	else if (down & (KEY_B | KEY_X)) dismissMenu();
}

static void toggleAnimated(bool on)
{
	if (pick.item == THEME_ITEM || on == pick.animated) return;
	pick.animated = cfg.animated = on;
	saveSettings();
	if (pick.gameCount) restartList();
	audioTick(true);
}

static void pickInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	int cols = coverTiles() ? 4 : 2, to = pick.sel, page = perPage();
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	if (rep & KEY_LEFT) to--;
	if (rep & KEY_RIGHT) to++;
	if (rep & KEY_UP) to -= cols;
	if (rep & KEY_DOWN) to += cols;
	if (rep & KEY_L) to = pick.sel - pick.sel % page - page;
	if (rep & KEY_R) to = pick.sel - pick.sel % page + page;
	if (up & KEY_TOUCH)
		for (int k = 0; k < page; k++) {
			float cx, cy;
			thumbRect(k, &cx, &cy);
			if (fabsf(t.px - cx) > (cols == 4 ? 35 : 70) || fabsf(t.py - cy) > 35) continue;
			to = pick.sel - pick.sel % page + k;
			if (to == pick.sel) { takeImage(); return; }
		}
	if (up & KEY_TOUCH && t.py > 216 && t.px < 215) toggleAnimated(t.px > 107);
	if (to != pick.sel && to >= 0 && to < pick.count) { pick.sel = to; audioTick(false); }
	if (down & KEY_B) closePicker();
	else if (down & KEY_A) takeImage();
	else if (down & KEY_START) toggleAnimated(!pick.animated);
	else if (down & KEY_Y) { if (keyboard(T("Welches Spiel?"), pick.term, sizeof pick.term)) restartSearch(); }
	else if (down & KEY_X && pick.gameCount > 1) { pick.game = (pick.game + 1) % pick.gameCount; restartList(); audioTick(false); }
	else if (down & KEY_SELECT && items[pick.item].kind == ITEM_PICTURE && pick.gameCount) {
		pick.kind = (pick.kind + 1) % ART_KINDS;
		restartList();
		audioTick(false);
	}
}

static void input(void)
{
#ifdef MIVUU_RESIDENT
    if (residentHomePressed()) {
        if (session.prompt) dismissMenu();
        if (residentCurrent(&session.paused) && session.paused.id)
            resumePaused();
        return;
    }
#endif
	hidScanInput();
	u32 down = hidKeysDown(), rep = hidKeysDownRepeat(), held = hidKeysHeld(), up = hidKeysUp();
	switch (mode) {
	case MODE_GRID:
		if (drag.cell < 0 && !(held & KEY_TOUCH)) gridKeys(rep, down);
		if (mode == MODE_GRID) gridTouch(down, held, up);
		break;
	case MODE_MOVE: moveKeys(rep, down); break;
	case MODE_MENU: menuInput(rep, down, up); break;
	case MODE_PICK: pickInput(rep, down, up); break;
	case MODE_LIST: pageInput(rep, down, up); break;
	case MODE_CHAT: chatInput(rep, down, up); break;
	case MODE_MUSIC: musicInput(rep, down, up); break;
	case MODE_NOTES: notesInput(rep, down, up); break;
	case MODE_CARDS: cardsInput(rep, down, up); break;
	}
}

#include "title_refresh.inc"

static void background(unsigned tick) // laeuft alle 300 ms neben der Oberflaeche
{
	cardSlot = cardInserted();
	u8 open = 1;
	if (audioOwn()) { bool in = false; lidClosed = R_SUCCEEDED(PTMU_GetShellState(&open)) && !open; headphones = R_SUCCEEDED(DSP_GetHeadphoneStatus(&in)) && in; }
	else lidClosed = false;
	if (tick % 4 == 0) {
		u8 v;
		u32 n;
		if (R_SUCCEEDED(PTMU_GetBatteryLevel(&v))) batteryLevel = v / 5.0f;
		if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&v))) charging = v;
		if (R_SUCCEEDED(PTMU_GetTotalStepCount(&n))) steps = n;
	}
	if (!startNoted && (frame >= 60 || launchItem >= 0)) { homeStarted(); trackStart(); startNoted = true; homeOn(); trackState(); } // beide merken sich die Antwort fuer die Einstellungen
	LightLock_Lock(&folderLock);
	makeFolders();
	LightLock_Unlock(&folderLock);
}

static bool makeTex(C3D_Tex *t, int w, int h, GPU_TEXCOLOR f)
{
	if (!C3D_TexInit(t, w, h, f)) return false;
	C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
	C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE); // sonst mischt der Filter die gegenueberliegende Kante hinein
	return true;
}

static void cloudAddress(void)
{
	char line[100] = "";
	u8 where[4];
	u16 code = 0;
	FILE *f = fopen(ROOT "/cloud.txt", "r");
	if (f) {
		if (!fgets(line, sizeof line, f)) line[0] = 0;
		fclose(f);
		const char *p = !strncmp(line, "https://", 8) ? line + 8 : line;
		snprintf(cloudHost, sizeof cloudHost, "%.*s", (int)strcspn(p, ":/ \r\n"), p);
		if (p[strlen(cloudHost)] == ':') cloudPort = atoi(p + strlen(cloudHost) + 1);
	}
	if (R_SUCCEEDED(CFGU_GetConfigInfoBlk2(4, 0x000B0000, where)) && R_SUCCEEDED(CFGU_GetCountryCodeString(where[3], &code))) { consoleCountry[0] = code & 0xFF; consoleCountry[1] = code >> 8; }
	HIDUSER_EnableAccelerometer();
}

static bool sleepDark(void) // zugeklappt mit eigener Musik: Licht aus und nichts zeichnen. true: dieses Bild auslassen
{
	static bool dark;
	const bool want = lidClosed && headphones && playingOwn();
	if (want != dark && R_SUCCEEDED(gspLcdInit())) {
		if (want) GSPLCD_PowerOffAllBacklights(); else GSPLCD_PowerOnAllBacklights();
		gspLcdExit();
		dark = want;
	}
	if (dark) svcSleepThread(100000000LL);
	return dark;
}

int main(int argc, char **argv)
{
	self = argc ? argv[0] : NULL;
	const u64 began = osGetTime();
#ifdef MIVUU_RESIDENT
	if (!aptIsActive()) { residentBoot("APT inactive",-1); return 1; }
	residentBoot("main",0);
#endif
	osSetSpeedupEnable(true); // New 3DS: volle Taktrate
#ifdef MIVUU_RESIDENT
	residentBoot("starting VRAM display",0);
	gfxInit(GSP_BGR8_OES,GSP_BGR8_OES,true);
#else
	gfxInitDefault();
#endif
#ifndef MIVUU_HOME
	if (updateApply(UPDATE_DIR, ROOT) && self && !strcmp(self, ROOT "/Mivuu.3dsx")) { gfxExit(); hbStart(self); return 0; } // ein abgebrochenes Update zu Ende bringen, der laufende Code ist noch der alte
	if (homeStuck(self)) { gfxExit(); return 0; } // weiter ins normale HOME-Menue
#endif
#ifdef MIVUU_RESIDENT
    residentBoot("graphics ready",0);
    residentStartBackgroundServices();
    Handle assets;
    Result rc = FSUSER_OpenFileDirectly(&assets, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY,""),
        fsMakePath(PATH_ASCII,"/3ds/Mivuu/home.romfs"),FS_OPEN_READ,0);
    residentBoot("open assets",rc);
    if (R_FAILED(rc)) return 1;
    rc = romfsMountFromFile(assets,0,"romfs");
    residentBoot("mount assets",rc);
    if (R_FAILED(rc)) return 1;
    residentCurrent(&session.paused);
#else
    romfsInit();
#endif
#ifdef MIVUU_RESIDENT
	residentBoot("amInit()",amInit());
#else
	amInit();
#endif
#ifdef MIVUU_RESIDENT
	residentBoot("cfguInit()",cfguInit());
#else
	cfguInit();
#endif
#ifdef MIVUU_RESIDENT
	residentBoot("ptmuInit()",ptmuInit());
#else
	ptmuInit();
#endif
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	topRight = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
	bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	bool firstStart = !loadSettings();
	u8 system = CFG_LANGUAGE_EN;
	CFGU_GetSystemLanguage(&system);
	english = cfg.lang < 0 ? system != CFG_LANGUAGE_DE : cfg.lang;
	homeStep(1);
#ifdef MIVUU_RESIDENT
	if (!top || !topRight || !bottom) { residentBoot("missing render target",-1); return 1; }
	residentBoot("VRAM free after stereo targets",vramSpaceFree());
#endif

	{ C2D_SpriteSheet first[4] = { 0 }; if (!lookLoad(first, cfg.dark)) svcBreak(USERBREAK_PANIC); lookUse(first, cfg.dark); }
	if (!(extra = C2D_SpriteSheetLoad("romfs:/extra.t3x"))) svcBreak(USERBREAK_PANIC);
	C3D_TexSetFilter(C2D_SpriteSheetGetImage(extra, 0).tex, GPU_LINEAR, GPU_LINEAR); // hier wird viel gedreht und vergroessert
	textBuf = C2D_TextBufNew(4096);
	measureBuf = C2D_TextBufNew(512);
	if (!textBuf || !measureBuf) svcBreak(USERBREAK_PANIC);
#ifndef MIVUU_RESIDENT
	blankScreen(false); // gleich der Hintergrund statt Schwarz
#endif

	fonts[SMALL] = C2D_FontLoad("romfs:/small.bcfnt"); // fehlt eine, nimmt text() die Systemschrift
	fonts[NORMAL] = C2D_FontLoad("romfs:/normal.bcfnt");
	fonts[TITLE] = C2D_FontLoad("romfs:/title.bcfnt");
#ifdef MIVUU_RESIDENT
	// Prime both buffers so the first swap and the first full grid are visible.
	blankScreen(true);
	blankScreen(true);
	residentShowDisplays();
	residentBoot("loading screen",0);
	residentCheckFramebuffers();
#endif
	hidSetRepeatParameters(18, 7);

	static const char *dirs[] = { "sdmc:/3ds", ROOT, ROOT "/games", ROOT "/system", ROOT "/widgets", ROOT "/folders", ROOT "/miis", ROOT "/notes", ROOT "/music" };
	for (int i = 0; i < 9; i++) mkdir(dirs[i], 0777);
	u16 name16[0x0E] = { 0 };
	u8 name8[32] = { 0 };
	if (R_SUCCEEDED(CFGU_GetConfigInfoBlk2(0x1C, 0x000A0000, name16)) && utf16_to_utf8(name8, name16, sizeof name8 - 1) > 0) memcpy(userName, name8, sizeof userName);
	newsLoad(ROOT "/news.txt");
	homeStep(2);
	titlesLoad(ROOT "/spiele.bin", loadingScreen);
	homeStep(3);
#ifdef MIVUU_RESIDENT
	residentBoot("titles loaded",0);
#endif

	if (cardInserted()) { Item it; if ((cardRead = cardLoad(&it))) items[CARD_ITEM] = it; else free(it.icon); }
	loadLast();
	notesLoad(ROOT "/notes/notes.txt");
	cardsLoad(ROOT "/carduu.txt");
	cloudAddress();
	loadLayout();
	defaultNames();
	netLog = ROOT "/netlog.txt";
#ifndef MIVUU_HOME
	homeRefresh(self);
	if (homeCode()) netNote("HOME-Plugin: %s", homeCode());
#endif
	APT_GetProgramID(&selfId);
	time_t now = time(NULL);
	thisYear = localtime(&now)->tm_year + 1900;
	if ((playIds = malloc((gameCount + 1) * sizeof *playIds))) {
		for (int i = 0; i < gameCount; i++) playIds[i] = items[i].id;
		playIds[gameCount] = items[CARD_ITEM].id;
	}
	loadKey();
	dcLoad(DISCORD_FILE, CHANNEL_FILE);
	wantTheme = cfg.theme == THEME_OWN || cfg.theme==THEME_LOCAL;
	for (int i = 0; i < cellCount; i++) if (resumeItem < 0 ? cells[i].kind == CELL_TITLE : cells[i].kind == CELL_RESUME) { sel = lastCell = i; break; }

	while (slotCount < SLOTS && makeTex(&slots[slotCount].big, TILE, TILE, GPU_RGBA8) && makeTex(&slots[slotCount].small, TILE_SMALL, TILE_SMALL, GPU_RGBA8)) slotCount++;
	bool ok = slotCount == SLOTS;
	for (int i = 0; i < 2; i++) {
		ok &= makeTex(&scenes[i].bg, HERO_TW, HERO_TH, GPU_RGB565) && makeTex(&scenes[i].logo, LOGO_W, LOGO_H, GPU_RGBA8);
		scenes[i].item = -1;
	}
	for (int i = 0; i < THUMBS; i++) { ok &= makeTex(&pick.thumb[i].tex, TILE, TILE, GPU_RGBA8); pick.thumb[i].index = -1; }
	ok &= makeTex(&juxt.tex, TILE, TILE, GPU_RGBA8) && makeTex(&miiTex, TILE, TILE, GPU_RGBA8) && makeTex(&themeTex, HERO_TW, HERO_TH, GPU_RGB565);
    if (installedCount) ok &= makeTex(&themeBottom,HERO_TW,HERO_TH,GPU_RGB565);
	for (int i = 0; i < FACES; i++) { ok &= makeTex(&faces[i].tex, TILE, TILE, GPU_RGBA8); faces[i].friend = -1; }
	for (int k = 0; k < ART_KINDS; k++) {
		static const GPU_TEXCOLOR format[ART_KINDS] = { GPU_RGBA5551, GPU_RGB565, GPU_RGBA4 };
		ok &= makeTex(&play3[k].tex, k ? 256 : TILE, 128, format[k]) && (play3[k].buf = malloc(playBytes(k)));
	}
	if (!ok) svcBreak(USERBREAK_PANIC);
	makeTex(&awardTex, 64, 64, GPU_RGBA5551);
	// Ohne diese hier laeuft alles andere trotzdem
	(void)(makeTex(&juxt.picBig, 512, 128, GPU_RGB565) && makeTex(&juxt.picSmall, 128, 128, GPU_RGB565));
	for (int i = 0; i < NOTE_TEX; i++) makeTex(&noteTex[i].tex, 256, 128, GPU_RGB565);
	for (int i = 0; i < CARD_FACES; i++) makeTex(&cardFace[i].tex, TILE, TILE, GPU_RGBA8);
	mu.texReady = true;
	for (int i = 0; i < COVERS; i++) mu.texReady &= makeTex(&covers[i].big, TILE, TILE, GPU_RGBA8) && makeTex(&covers[i].small, TILE_SMALL, TILE_SMALL, GPU_RGBA8);
	if ((mu.al = calloc(1, sizeof *mu.al))) mu.n = 1;
	srand(svcGetSystemTick());

	homeStep(4);
#ifdef MIVUU_RESIDENT
	residentBoot("linear bytes after textures",linearSpaceFree());
#endif

	audioSetup(firstStart);
    useThemeMusic();
	audioPause(cfg.quiet);
	const bool audioStarted = audioInit();
	if (!audioStarted) say(T("Kein Ton: DSP-Firmware fehlt (siehe README)"));
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	LightEvent_Init(&jobWake, RESET_ONESHOT);
	LightEvent_Init(&netWake, RESET_ONESHOT);
	LightEvent_Init(&playWake, RESET_ONESHOT);
	LightLock_Init(&playLock);
	artBusy = playBusy;
	Thread pt = threadCreate(player, NULL, 16 * 1024, prio, -2, false); // vor dem Netzwerk dran, sonst ruckelt es beim Laden
	Thread th = threadCreate(worker, NULL, 96 * 1024, prio + 1, -2, false);
	// New 3DS: Netzwerk auf den freien dritten Kern, sonst teilt es sich den Kern mit der Oberflaeche.
	bool isNew = false;
	APT_CheckNew3DS(&isNew);
	Thread nt = isNew ? threadCreate(netWorker, NULL, 96 * 1024, prio, 2, false) : NULL;
	bool ownCore = nt != NULL;
	if (!nt) nt = threadCreate(netWorker, NULL, 96 * 1024, prio + 1, -2, false);
	if (!pt || !th || !nt) svcBreak(USERBREAK_PANIC);

	dirKnown = calloc(CARD_ITEM + 1, 1);
	cardSlot = cardIn;
	nextTitleScan = osGetTime() + 3000;
	diskStart(background);
#ifdef MIVUU_RESIDENT
	residentBoot("workers ready",0);
#endif

	homeStep(5);
	netNote("Start: %llu ms", osGetTime() - began);
	if (firstStart) setupShow(1);
	else if (cloudThere() && !cfg.online) openPage(PAGE_ONLINE); // nach dem Update einmal zeigen, vorher wird nichts gesendet
#ifndef MIVUU_HOME
	else if (homeOutdated(self)) say(T("Update kommt beim nächsten Spielstart"));
#endif
	else if (!toastTime) tellServer();
#ifdef MIVUU_RESIDENT
	residentStartMonitor(audioStarted);
	residentBoot("entering UI loop",0);
#endif
	while (aptMainLoop()) {
#ifdef MIVUU_RESIDENT
		residentMark("input",frame);
		if (frame == 0) residentBoot("first UI iteration",0);
		if (frame == 60 || frame == 300) {
			residentBoot("UI frame",frame);
			if (audioStarted) residentBoot("DSP frames",ndspGetFrameCount());
			residentBoot("linear bytes available",linearSpaceFree());
		}
#endif
		if (up.state == U_DONE && osGetTime() >= up.next) break;
		if (up.tell && !toastTime && !setup && mode == MODE_GRID && launchItem < 0) {
			char msg[100];
			snprintf(msg, sizeof msg, T("Mivuu %s ist da: X > Einstellungen"), up.found.tag);
			say(msg);
			toastTime = 420;
			up.tell = false;
		}
#ifdef MIVUU_RESIDENT
		if (residentRedrawing() || powerInput() || advanceMotion()) { /* Wait for a visible frame before accepting input. */ }
		else
#endif
		if (launchItem < 0) {
			input();
			if (leave) break;
		} else if (++launchTime > LAUNCH_FRAMES) {
#ifndef MIVUU_RESIDENT
			if (!homeMenuUp()) { // sonst startet Luma statt des Spiels wieder Mivuu
				launchItem = -1;
#ifdef MIVUU_HOME
				say(english ? "Start from Nintendo HOME first." : "Zuerst Nintendo HOME starten.");
#else
				openPage(PAGE_HOME);
				page.message = "luma";
				fillPage();
#endif
				continue;
			}
#endif
			if (launchItem == CARD_ITEM && !cardInserted()) { launchItem = -1; say(T("Die Spielkarte fehlt")); continue; }
			for (int i = 0; i < 100 && net.state == BUSY && net.type == NET_NOW; i++) svcSleepThread(10000000); // hoechstens eine Sekunde
			for (int i = 0; i < 500 && !startNoted; i++) svcSleepThread(10000000); // das Erfolge-Modul startet gerade noch
			trackStart();
#ifdef MIVUU_RESIDENT
            finishLaunch();
            continue;
#else
#ifndef MIVUU_HOME
			if (items[launchItem].id) homeWatch(items[launchItem].id); // DS-Karten: dort gibt es kein Plugin
#endif
			aptSetChainloader(items[launchItem].id, items[launchItem].media);
			break;
#endif
		}
		scroll += (scrollTarget - scroll) * 0.22f;
#ifdef MIVUU_RESIDENT
		residentMark("audio",frame);
#endif
		audioUpdate();
		musicTick();
		if (sleepDark()) { frame++; continue; }

		const float depth = osGet3DSliderState();
		if ((depth > 0) != gfxIs3D()) gfxSet3D(depth > 0);
#ifdef MIVUU_RESIDENT
		residentMark("GPU wait",frame);
#endif
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

#ifdef MIVUU_RESIDENT
		residentFrameReady();
		if (frame == 2 || frame == 60) {
			residentMark("sample display",frame);
			residentCheckFramebuffers();
		}
		residentMark("finish jobs",frame);
#endif
		finishJob();
		finishNet();
#ifdef MIVUU_RESIDENT
		residentMark("schedule jobs",frame);
#endif
		nextJob();
		nextNet();
#ifdef MIVUU_RESIDENT
		residentMark("playback",frame);
#endif
		playTick();
		awardTick();
		penUpload();
#ifdef MIVUU_RESIDENT
		residentMark("draw",frame);
#endif
		C2D_TextBufClear(textBuf);
		// Beim Start aus dem Hintergrund heraus aufblenden, vor einem Spiel ins Dunkle: Danach ist der Bildschirm kurz schwarz.
#ifdef MIVUU_RESIDENT
		const float open = 0;
#else
		const float open = 1 - ease(frame / 26.0f);
#endif
		const float shut = launchItem < 0 ? 0 : ease((launchTime - 36) / 15.0f);
		const u32 fade = shut > 0 ? C2D_Color32(0, 0, 0, (u8)(255 * shut)) : lookDark ? C2D_Color32(32, 32, 42, (u8)(255 * open)) : C2D_Color32(243, 243, 248, (u8)(255 * open));
		for (int i = 0; i < (depth > 0 ? 2 : 1); i++) {
			C3D_RenderTarget *to = i ? topRight : top;
			eye = i ? -depth : depth;
			C2D_TargetClear(to, 0);
			C2D_SceneBegin(to);
			drawTop(!i);
#ifdef MIVUU_RESIDENT
            drawMotion(i?2:0);
            drawPower(true);
#endif

			layer(0);
			if (fade >> 24) C2D_DrawRectSolid(0, 0, 0, 400, 240, fade); // unsichtbar kostet es die GPU genauso viel
		}
		eye = 0;
		C2D_TargetClear(bottom, 0);
		C2D_SceneBegin(bottom);
		drawBottom();
#ifdef MIVUU_RESIDENT
        drawMotion(1);
        drawPower(false);
#endif
		if (fade >> 24) C2D_DrawRectSolid(0, 0, 0, 320, 240, fade);
#ifdef MIVUU_RESIDENT
		residentMark("submit",frame);
#endif
		C3D_FrameEnd(0);
#ifdef MIVUU_RESIDENT
		residentFrameSubmitted();
		residentMark("post submit",frame);
		if (!frame) {
			residentBoot("first UI frame submitted",0);
			if (audioStarted && !cfg.quiet) audioTick(true);
		}
#endif
		if (net.state == BUSY && !ownCore && netHeavy) svcSleepThread(20000000LL); // Old 3DS: beim Verschluesseln dem Netzwerk Rechenzeit lassen
		frame++;
#ifdef MIVUU_RESIDENT
		residentMark("APT",frame);
#endif
		hoverTime++;
	}

#ifdef MIVUU_RESIDENT
	residentStopMonitor();
#endif
	quitting = netAbort = pairStop = true;
	diskExit();
	LightEvent_Signal(&jobWake);
	LightEvent_Signal(&netWake);
	LightEvent_Signal(&playWake);
	threadJoin(pt, U64_MAX);
	threadFree(pt);
	threadJoin(th, U64_MAX);
	threadFree(th);
	if (job.state == BUSY && job.type == JOB_SAVE) artSave(job.base, job.preview, job.previewLen); // gleich nach dem Aussuchen beendet
	if (saveData) artSave(saveBase, saveData, saveLen);
	if (pen.on) closePen();
	if (job.state == BUSY && job.type == JOB_NOTESAVE) penWrite(job.ptr, job.item);
	for (int i = 0; i < 2; i++) if (penSave[i].px) penWrite(penSave[i].px, penSave[i].id);
	if (R_SUCCEEDED(threadJoin(nt, 3000000000LL))) threadFree(nt); // haengt das Netzwerk, trotzdem beenden
	audioExit();
	C2D_Fini();
	C3D_Fini();
	ptmuExit();
	cfguExit();
	amExit();
	romfsExit();
	gfxExit();
#ifndef MIVUU_HOME
	if (updateApply(UPDATE_DIR, ROOT)) { // erst jetzt ist die eigene Datei zu
		homeNew();
		if (up.state == U_DONE && homeOn()) { APT_HardwareResetAsync(); for (int i = 0; i < 100 && aptMainLoop(); i++) svcSleepThread(100000000LL); } // beim Autostart kommt Mivuu nur ueber den Neustart sauber wieder
		else if (up.state == U_DONE) runNext = ROOT "/Mivuu.3dsx";
	}
	homeLeave(self);
#endif
#ifndef MIVUU_RESIDENT
	if (runNext) hbStart(runNext);
#endif
	return 0;
}
