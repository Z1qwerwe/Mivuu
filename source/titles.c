#include "titles.h"
#include "lang.h"
#include "media.h"
#include "sheet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

Item *items;
int gameCount;

u8 *exefsRead(const Item *it, const char *section, u32 maxSize, u32 *size)
{
	u32 arch[4] = { (u32)it->id, (u32)(it->id >> 32), it->media, 0 };
	struct { u32 zero[2], type; char name[8]; } file = { { 0, 0 }, 2, "" };
	memcpy(file.name, section, strlen(section)); // immer kuerzer als 8 Zeichen
	Handle h;
	if (!it->id) return NULL; // DS-Karten haben keine Title-ID und keinen solchen Bereich
	if (R_FAILED(FSUSER_OpenFileDirectly(&h, ARCHIVE_SAVEDATA_AND_CONTENT, (FS_Path){ PATH_BINARY, sizeof arch, arch },
		(FS_Path){ PATH_BINARY, sizeof file, &file }, FS_OPEN_READ, 0))) return NULL;
	u64 len = 0;
	u32 got = 0;
	u8 *buf = NULL;
	if (R_SUCCEEDED(FSFILE_GetSize(h, &len)) && len && len <= maxSize && (buf = malloc(len))
		&& (R_FAILED(FSFILE_Read(h, &got, 0, buf, len)) || got != len)) { free(buf); buf = NULL; }
	FSFILE_Close(h);
	*size = got;
	return buf;
}

static void utf8(char *dst, size_t cap, const u8 *src, int units)
{
	u16 tmp[257] = { 0 };
	memcpy(tmp, src, units * 2);
	ssize_t n = utf16_to_utf8((u8 *)dst, tmp, cap - 1);
	if (n < 0) n = 0;
	if (n > (ssize_t)cap - 1) n = cap - 1;
	dst[n] = 0;
	for (char *p = dst; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
}

static bool readSmdh(Item *it, int lang, bool *readable)
{
	u32 size;
	u8 *s = exefsRead(it, "icon", 0x8000, &size);
	if (!s) return false;
	bool valid = size >= 0x36C0 && !memcmp(s, "SMDH", 4);
	if (readable) *readable = valid;
	bool ok = valid && (s[0x2028] & 1); // Bit 0: im HOME-Menue sichtbar
	if (ok) {
		int order[3] = { lang, CFG_LANGUAGE_EN, CFG_LANGUAGE_JP };
		for (int i = 0; i < 3 && !it->name[0]; i++) {
			const u8 *t = s + 8 + order[i] * 0x200;
			utf8(it->name, sizeof it->name, t, 0x40);
			utf8(it->publisher, sizeof it->publisher, t + 0x180, 0x40);
		}
		it->iconSize = 48;
		if ((it->icon = malloc(48 * 48 * 2))) detile565((u16 *)(s + 0x24C0), it->icon, 48);
	}
	free(s);
	return ok;
}

// DSiWare und DS-Forwarder: Name und Icon stehen im DS-Banner.
static bool loadLegacy(Item *it, int lang)
{
	static u8 b[0x23C0];
	if (R_FAILED(FSUSER_GetLegacyBannerData(it->media, it->id, b))) return false;
	if (lang > CFG_LANGUAGE_ES) lang = CFG_LANGUAGE_EN;
	utf8(it->name, sizeof it->name, b + 0x240 + lang * 0x100, 0x80);
	strcpy(it->publisher, "Nintendo DSi");
	it->iconSize = 32;
	if ((it->icon = malloc(32 * 32 * 2)))
		for (int i = 0; i < 1024; i++) {
			int tile = i / 64, px = i % 64, c = b[0x20 + i / 2] >> (i & 1 ? 4 : 0) & 15;
			u16 v = c ? b[0x220 + c * 2] | b[0x221 + c * 2] << 8 : 0x7FFF;
			it->icon[(tile / 4 * 8 + px / 8) * 32 + tile % 4 * 8 + px % 8] = (v & 31) << 11 | (v >> 5 & 31) << 6 | (v >> 10 & 31);
		}
	return true;
}

static u8 lang = CFG_LANGUAGE_EN;

// Read the installed contents even if AM reports the same ID and version.
// Never replace a working tile with a partial read during installation.
bool titleReadInstalled(const Item *current, Item *fresh)
{
	*fresh = (Item){ .id = current->id, .media = current->media };
	u32 category = current->id >> 32;
	bool legacy = category == 0x00048004 || category == 0x00048005;
	if (!(legacy ? loadLegacy(fresh, lang) : readSmdh(fresh, lang, NULL)) || !fresh->icon) return false;
	if (!fresh->name[0]) snprintf(fresh->name, sizeof fresh->name, "%016llX", fresh->id);
	strcpy(fresh->dir, current->dir);
	return true;
}

void cardEmpty(Item *it)
{
	memset(it, 0, sizeof *it);
	it->kind = ITEM_CARD;
	it->media = MEDIATYPE_GAME_CARD;
	strcpy(it->name, T("Keine Spielkarte"));
	strcpy(it->publisher, T("Steck einfach ein Spiel ein"));
	strcpy(it->dir, "system/card");
}

bool cardLoad(Item *it)
{
	FS_CardType type;
	memset(it, 0, sizeof *it);
	it->media = MEDIATYPE_GAME_CARD;
	if (R_FAILED(FSUSER_GetCardType(&type))) return false;
	if (type == CARD_CTR) {
		u32 n = 0;
		if (R_FAILED(AM_GetTitleList(&n, MEDIATYPE_GAME_CARD, 1, &it->id)) || !n || !readSmdh(it, lang, NULL)) return false;
		snprintf(it->dir, sizeof it->dir, "games/%016llX", it->id);
	} else { // DS-Karten haben keine Title-ID, nur ein Kuerzel aus vier Zeichen
		static u8 head[0x3B4];
		if (R_FAILED(FSUSER_GetLegacyRomHeader(MEDIATYPE_GAME_CARD, 0, head)) || !loadLegacy(it, lang)) return false;
		char code[5] = "";
		for (int i = 0; i < 4; i++) code[i] = isalnum(head[0x0C + i]) ? head[0x0C + i] : '_';
		snprintf(it->dir, sizeof it->dir, "games/ds-%s", code);
		strcpy(it->publisher, "Nintendo DS");
	}
	if (!it->name[0]) strcpy(it->name, T("Spielkarte"));
	return true;
}

static int byName(const void *a, const void *b)
{
	const Item *x = a, *y = b;
	int sx = (x->id >> 32) == 0x00040010, sy = (y->id >> 32) == 0x00040010; // System-Programme ans Ende
	return sx != sy ? sx - sy : strcasecmp(x->name, y->name);
}

// ---------- Zwischenspeicher: jedes Spiel einzeln zu oeffnen dauert, bei vielen Spielen mehrere Sekunden
#define CACHE_MAGIC 0x31544841 // Zahl aendern, wenn sich Known aendert
typedef struct { u32 magic, lang, count, bytes; } CacheHead;
typedef struct { u64 id; u32 media, size; char name[128], publisher[96]; } Known; // dahinter size * size Pixel

static const Known *nextKnown(const Known *k) { return (const Known *)((const u8 *)(k + 1) + k->size * k->size * 2); }

static CacheHead *cacheRead(const char *path, u32 lang) // NULL: gibt es nicht, andere Sprache oder kaputt
{
	CacheHead h, *all = NULL;
	FILE *f = fopen(path, "rb");
	if (f && fread(&h, sizeof h, 1, f) == 1 && h.magic == CACHE_MAGIC && h.lang == lang && h.bytes < 16 << 20 && (all = malloc(sizeof h + h.bytes))) {
		*all = h;
		bool ok = fread(all + 1, 1, h.bytes, f) == h.bytes;
		const u8 *p = (u8 *)(all + 1), *end = p + h.bytes;
		for (u32 i = 0; ok && i < h.count; i++) {
			const Known *k = (const Known *)p;
			ok = end - p >= (int)sizeof *k && (k->size == 32 || k->size == 48) && end - (p = (const u8 *)nextKnown(k)) >= 0;
		}
		if (!ok) { free(all); all = NULL; }
	}
	if (f) fclose(f);
	return all;
}

static const Known *cacheFind(const CacheHead *all, const Known **at, u64 id, u32 media) // meist ist es gleich der naechste Eintrag
{
	const Known *first = (const Known *)(all + 1), *end = (const Known *)((const u8 *)first + all->bytes), *k = *at;
	for (u32 i = 0; i < all->count; i++, k = nextKnown(k)) {
		if (k >= end) k = first;
		if (k->id == id && k->media == media) { *at = nextKnown(k); return k; }
	}
	return NULL;
}

static void cacheAdd(FILE *f, CacheHead *h, const Item *it)
{
	Known k = { .id = it->id, .media = it->media, .size = it->iconSize };
	if (!it->icon) return;
	memcpy(k.name, it->name, sizeof k.name);
	memcpy(k.publisher, it->publisher, sizeof k.publisher);
	fwrite(&k, sizeof k, 1, f);
	fwrite(it->icon, 2, k.size * k.size, f);
	h->count++;
	h->bytes += sizeof k + k.size * k.size * 2;
}

static void fromKnown(Item *it, const Known *k)
{
	memcpy(it->name, k->name, sizeof it->name - 1);
	memcpy(it->publisher, k->publisher, sizeof it->publisher - 1);
	it->iconSize = k->size;
	if ((it->icon = malloc(k->size * k->size * 2))) memcpy(it->icon, k + 1, k->size * k->size * 2);
}

#include "title_scan.inc"

void titlesLoad(const char *cache, void (*progress)(void))
{
	static const FS_MediaType media[3] = { MEDIATYPE_GAME_CARD, MEDIATYPE_SD, MEDIATYPE_NAND };
	u64 *ids[3] = { 0 };
	u32 count[3] = { 0 }, total = 0, fresh = 0, hits = 0, added = 0;
	CFGU_GetSystemLanguage(&lang);
	if (lang > 11) lang = CFG_LANGUAGE_EN;
	for (int m = 1; m < 3; m++) { // die Spielkarte hat ihren eigenen Platz
		if (R_FAILED(AM_GetTitleCount(media[m], &count[m])) || !count[m]) { count[m] = 0; continue; }
		ids[m] = malloc(count[m] * 8);
		if (!ids[m] || R_FAILED(AM_GetTitleList(&count[m], media[m], count[m], ids[m]))) count[m] = 0;
		total += count[m];
	}
	items = calloc(total + DOCK + PICTURES + FOLDERS + 2, sizeof *items);
	if (!items) svcBreak(USERBREAK_PANIC);
	CacheHead *all = cacheRead(cache, lang);
	const Known *at = all ? (const Known *)(all + 1) : NULL;
	for (int m = 1; m < 3; m++) { // die Spielkarte hat ihren eigenen Platz
		for (u32 i = 0; i < count[m]; i++) {
			Item *it = &items[gameCount];
			memset(it, 0, sizeof *it);
			it->id = ids[m][i];
			it->media = media[m];
			u32 cat = it->id >> 32;
			bool ok = false;
			const bool smdh = cat == 0x00040000 || cat == 0x00040002 || cat == 0x00040010, legacy = cat == 0x00048004 || cat == 0x00048005;
			if (!smdh && !legacy) continue;
			const Known *k = all ? cacheFind(all, &at, it->id, it->media) : NULL;
			if (k) { hits++; ok = true; fromKnown(it, k); }
			else {
				if (++fresh % 12 == 0) progress(); // ein paar unsichtbare Systemtitel werden jedes Mal gelesen
				ok = smdh ? readSmdh(it, lang, NULL) : loadLegacy(it, lang);
				added += ok;
			}
			if (!ok) continue;
			if (!it->name[0]) snprintf(it->name, sizeof it->name, "%016llX", it->id);
			snprintf(it->dir, sizeof it->dir, "games/%016llX", it->id);
			gameCount++;
		}
		if (count[m]) qsort(ids[m], count[m], sizeof(u64), compareId);
		rememberIds(m-1, ids[m], count[m]);
	}
	FILE *f = !all || added || hits != all->count ? fopen(cache, "wb") : NULL; // etwas installiert oder geloescht
	if (f) {
		CacheHead h = { 0, lang, 0, 0 }; // die Kennung kommt zuletzt, eine halbe Datei gilt so nicht
		setvbuf(f, NULL, _IOFBF, 64 * 1024);
		fwrite(&h, sizeof h, 1, f);
		for (int i = 0; i < gameCount; i++) cacheAdd(f, &h, &items[i]);
		h.magic = CACHE_MAGIC;
		const bool ok = !ferror(f) && !fseek(f, 0, SEEK_SET) && fwrite(&h, sizeof h, 1, f) == 1;
		if (fclose(f) || !ok) remove(cache);
	}
	free(all);
	qsort(items, gameCount, sizeof *items, byName);

	static const struct { NS_APPID id; int glyph, small; const char *name, *dir; } dock[DOCK] = {
		{ APPID_GAME_NOTES, sheet_sys_notes_idx, sheet_sml_notes_idx, "Notuu", "system/notes" },
		{ APPID_NONE, sheet_sys_carduu_idx, sheet_sml_carduu_idx, "Carduu", "system/carduu" },
		{ APPID_FRIENDS_LIST, sheet_sys_friends_idx, sheet_sml_friends_idx, "Freundesliste", "system/friends" },
		{ APPID_NOTIFICATIONS, sheet_sys_news_idx, sheet_sml_news_idx, "Mitteilungen", "system/notifications" },
		{ APPID_WEB, sheet_sys_web_idx, sheet_sml_web_idx, "Internetbrowser", "system/browser" },
		{ APPID_MIIVERSE, sheet_sys_miiverse_idx, sheet_sml_miiverse_idx, "Miiverse", "system/miiverse" },
	};
	for (int i = 0; i < DOCK; i++) {
		Item *it = &items[gameCount + i];
		memset(it, 0, sizeof *it);
		it->kind = ITEM_APPLET;
		it->applet = dock[i].id;
		it->glyph = dock[i].glyph;
		it->small = dock[i].small;
		strcpy(it->name, T(dock[i].name));
		strcpy(it->publisher, i > 1 ? "System" : "Mivuu");
		strcpy(it->dir, dock[i].dir);
	}
	for (int i = 0; i < PICTURES; i++) {
		Item *it = &items[gameCount + DOCK + i];
		memset(it, 0, sizeof *it);
		it->kind = ITEM_PICTURE;
		strcpy(it->name, T("Bild"));
		snprintf(it->dir, sizeof it->dir, "widgets/%d", i + 1);
	}
	for (int i = 0; i <= FOLDERS; i++) { // der letzte ist das Theme
		Item *it = &items[gameCount + DOCK + PICTURES + i];
		memset(it, 0, sizeof *it);
		it->kind = i < FOLDERS ? ITEM_FOLDER : ITEM_THEME;
		strcpy(it->name, i < FOLDERS ? T("Ordner") : "Theme");
		if (i < FOLDERS) snprintf(it->dir, sizeof it->dir, "folders/%d", i + 1);
		else strcpy(it->dir, "theme");
	}
	cardEmpty(&items[gameCount + DOCK + PICTURES + FOLDERS + 1]);
}
