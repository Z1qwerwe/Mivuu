#include "cloud.h"
#include "disk.h"
#include "json.h"
#include "lang.h"
#include "net.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Card *cards;
int cardCount;
static char path[128];

static void take(char *to, size_t cap, const char *s, size_t n) // ohne mitten in ein Zeichen zu schneiden
{
	if (n >= cap) for (n = cap - 1; n && (s[n] & 0xC0) == 0x80; ) n--;
	memcpy(to, s, n);
	to[n] = 0;
}

static int fields(const char *s, const char *end, char sep, const char **at, size_t *len, int max)
{
	int n = 0;
	for (; n < max; n++) {
		const char *stop = memchr(s, sep, end - s);
		at[n] = s;
		len[n] = (stop ? stop : end) - s;
		if (!stop) return n + 1;
		s = stop + 1;
	}
	return n;
}

static bool only(const char *s, size_t n, const char *set) { for (size_t i = 0; i < n; i++) if (!strchr(set, s[i])) return false; return true; }
#define HEX "0123456789abcdef"

// Kennung, Zeit, Name, Mii, Land, Stunden, Erfolge, Spiele: so schickt es der Server, so liegt es auch auf der Karte
static bool readCard(Card *c, const char **f, const size_t *n)
{
	const char *g[3], *p[3];
	size_t gn[3], pn[3];
	memset(c, 0, sizeof *c);
	if (n[0] != 20 || !only(f[0], 20, HEX) || !n[2] || n[3] != MII_CODE - 1 || !only(f[3], n[3], HEX) || (n[4] && n[4] != 2)) return false;
	take(c->id, sizeof c->id, f[0], n[0]);
	c->when = atoll(f[1]);
	take(c->name, sizeof c->name, f[2], n[2]);
	take(c->mii, sizeof c->mii, f[3], n[3]);
	take(c->country, sizeof c->country, f[4], n[4]);
	c->hours = strtoul(f[5], NULL, 10);
	c->awards = strtoul(f[6], NULL, 10);
	const int k = n[7] ? fields(f[7], f[7] + n[7], '~', g, gn, 3) : 0;
	for (int i = 0; i < k; i++) {
		if (fields(g[i], g[i] + gn[i], ';', p, pn, 3) != 3 || pn[0] != 16) continue;
		CardGame *t = &c->games[c->gameCount++];
		t->id = strtoull(p[0], NULL, 16);
		t->minutes = strtoul(p[1], NULL, 10);
		take(t->title, sizeof t->title, p[2], pn[2]);
	}
	return true;
}

int cloudParse(const char *s, Pulse *p, Card *out, int max)
{
	const char *f[9];
	size_t n[9];
	int count = 0;
	bool ours = false;
	while (*s) {
		const char *end = s + strcspn(s, "\r\n");
		const int k = fields(s, end, '\t', f, n, 9);
		if (k == 3 && n[0] == 5 && !memcmp(f[0], "pulse", 5)) {
			memset(p, 0, sizeof *p);
			p->online = atoi(f[1]);
			p->today = atoi(f[2]);
			ours = true;
		} else if (ours && k == 4 && n[0] == 4 && !memcmp(f[0], "game", 4) && p->count < PULSE_GAMES) {
			p->game[p->count].id = strtoull(f[1], NULL, 16);
			p->game[p->count].players = atoi(f[2]);
			take(p->game[p->count++].title, sizeof p->game[0].title, f[3], n[3]);
		} else if (ours && k == 9 && n[0] == 4 && !memcmp(f[0], "card", 4) && count < max && readCard(&out[count], f + 1, n + 1)) out[count++].fresh = true;
		s = end + strspn(end, "\r\n");
	}
	return ours ? count : -1;
}

// ---------------------------------------------------------------- Sammlung
void cardsLoad(const char *file)
{
	static char line[700];
	const char *f[9];
	size_t n[9];
	snprintf(path, sizeof path, "%s", file);
	diskRescue(path);
	if (!cards && !(cards = calloc(CARDS, sizeof *cards))) return;
	cardCount = 0;
	FILE *in = fopen(path, "r");
	while (in && cardCount < CARDS && fgets(line, sizeof line, in)) {
		const size_t len = strcspn(line, "\r\n");
		if (fields(line, line + len, '\t', f, n, 9) != 9 || !readCard(&cards[cardCount], f + 1, n + 1)) continue;
		cards[cardCount++].fresh = f[0][0] == '1';
	}
	if (in) fclose(in);
}

void cardsSave(void)
{
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (!f) return;
	for (int i = 0; i < cardCount; i++) {
		const Card *c = &cards[i];
		fprintf(f, "%d\t%s\t%lld\t%s\t%s\t%s\t%u\t%u\t", c->fresh, c->id, (long long)c->when, c->name, c->mii, c->country, c->hours, c->awards);
		for (int k = 0; k < c->gameCount; k++) fprintf(f, "%s%016llx;%u;%s", k ? "~" : "", (unsigned long long)c->games[k].id, c->games[k].minutes, c->games[k].title);
		fputc('\n', f);
	}
	diskEnd(&d, path);
}

bool cardAdd(const Card *c)
{
	if (!cards) return false;
	for (int i = 0; i < cardCount; i++) if (!strcmp(cards[i].id, c->id)) {
		const bool fresh = cards[i].fresh;
		cards[i] = *c;
		cards[i].fresh = fresh;
		return false;
	}
	if (cardCount == CARDS) cardCount--; // die aelteste faellt heraus
	memmove(&cards[1], &cards[0], cardCount++ * sizeof *cards);
	cards[0] = *c;
	return true;
}

void cardRemove(int i) { memmove(&cards[i], &cards[i + 1], (--cardCount - i) * sizeof *cards); }

const char *countryName(const char *code)
{
	static const struct { char code[3]; const char *name; } all[] = { { "AR", "Argentinien" }, { "AT", "Österreich" }, { "AU", "Australien" }, { "BE", "Belgien" }, { "BG", "Bulgarien" }, { "BR", "Brasilien" },
		{ "CA", "Kanada" }, { "CH", "Schweiz" }, { "CL", "Chile" }, { "CN", "China" }, { "CO", "Kolumbien" }, { "CR", "Costa Rica" }, { "CY", "Zypern" }, { "CZ", "Tschechien" }, { "DE", "Deutschland" },
		{ "DK", "Dänemark" }, { "EC", "Ecuador" }, { "EE", "Estland" }, { "ES", "Spanien" }, { "FI", "Finnland" }, { "FR", "Frankreich" }, { "GB", "Großbritannien" }, { "GR", "Griechenland" }, { "HK", "Hongkong" },
		{ "HR", "Kroatien" }, { "HU", "Ungarn" }, { "IE", "Irland" }, { "IL", "Israel" }, { "IN", "Indien" }, { "IT", "Italien" }, { "JP", "Japan" }, { "KR", "Südkorea" }, { "LT", "Litauen" }, { "LU", "Luxemburg" },
		{ "LV", "Lettland" }, { "MT", "Malta" }, { "MX", "Mexiko" }, { "MY", "Malaysia" }, { "NL", "Niederlande" }, { "NO", "Norwegen" }, { "NZ", "Neuseeland" }, { "PA", "Panama" }, { "PE", "Peru" }, { "PL", "Polen" },
		{ "PT", "Portugal" }, { "RO", "Rumänien" }, { "RU", "Russland" }, { "SA", "Saudi-Arabien" }, { "SE", "Schweden" }, { "SG", "Singapur" }, { "SI", "Slowenien" }, { "SK", "Slowakei" }, { "TR", "Türkei" },
		{ "TW", "Taiwan" }, { "UA", "Ukraine" }, { "US", "USA" }, { "UY", "Uruguay" }, { "VE", "Venezuela" }, { "ZA", "Südafrika" } };
	for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(all[i].code, code)) return T(all[i].name);
	return "";
}

// ---------------------------------------------------------------- Server
bool cloudKey(const char *file, char key[33])
{
	uint8_t r[16];
	FILE *f = fopen(file, "r");
	key[0] = 0;
	if (f) { if (!fgets(key, 33, f)) key[0] = 0; fclose(f); }
	if (strlen(key) == 32 && only(key, 32, HEX)) return true;
	key[0] = 0;
	if (!netRandom(r, sizeof r)) return false;
	for (int i = 0; i < 16; i++) sprintf(key + i * 2, "%02x", r[i]);
	diskText(file, key);
	return true;
}

static void add(char *b, size_t cap, size_t *n, const char *fmt, ...)
{
	va_list a;
	va_start(a, fmt);
	if (*n < cap) *n += vsnprintf(b + *n, cap - *n, fmt, a);
	va_end(a);
}
static void quoted(char *b, size_t cap, size_t *n, const char *s) { if (*n + 10 < cap) *n += jsonQuote(b + *n, cap - *n, s); else *n = cap; }

char *cloudPing(const char *host, int port, const char *key, const Card *me, uint64_t playing, const char *title, const Card *got, int gotCount, int *status)
{
	static char b[2800];
	size_t n = 0, len;
	add(b, sizeof b, &n, "{\"key\":\"%s\"", key);
	if (me) {
		add(b, sizeof b, &n, ",\"card\":{\"name\":");
		quoted(b, sizeof b, &n, me->name);
		add(b, sizeof b, &n, ",\"mii\":\"%s\",\"country\":\"%s\",\"hours\":%u,\"awards\":%u,\"games\":[", me->mii, me->country, me->hours, me->awards);
		for (int i = 0; i < me->gameCount; i++) {
			add(b, sizeof b, &n, "%s[\"%016llx\",", i ? "," : "", (unsigned long long)me->games[i].id);
			quoted(b, sizeof b, &n, me->games[i].title);
			add(b, sizeof b, &n, ",%u]", me->games[i].minutes);
		}
		add(b, sizeof b, &n, "]}");
	}
	if (title) {
		add(b, sizeof b, &n, ",\"now\":[\"%016llx\",", (unsigned long long)playing);
		quoted(b, sizeof b, &n, title);
		add(b, sizeof b, &n, "]");
	}
	if (gotCount) {
		add(b, sizeof b, &n, ",\"got\":[");
		for (int i = 0; i < gotCount; i++) add(b, sizeof b, &n, "%s\"%s\"", i ? "," : "", got[i].id);
		add(b, sizeof b, &n, "]");
	}
	add(b, sizeof b, &n, "}");
	if (n >= sizeof b) { *status = NET_TOO_BIG; return NULL; }
	char *r = (char *)netPost(host, port, "/v1/ping", b, &len, status);
	if (r && *status != 200) { free(r); r = NULL; }
	return r;
}

bool cloudSay(const char *host, int port, const char *key, const char *what, const char *other, int *status)
{
	char b[120], at[24];
	size_t len;
	snprintf(b, sizeof b, "{\"key\":\"%s\",\"other\":\"%s\"}", key, other);
	snprintf(at, sizeof at, "/v1/%s", what);
	char *r = (char *)netPost(host, port, at, b, &len, status);
	const bool ok = r && *status == 200 && !strcmp(r, "ok");
	free(r);
	return ok;
}

char *cloudNote(const char *host, int port, const char *key, const char *other, int *status)
{
	char b[120];
	size_t len;
	snprintf(b, sizeof b, "{\"key\":\"%s\",\"other\":\"%s\"}", key, other);
	char *r = (char *)netPost(host, port, "/v1/note", b, &len, status);
	if (r && *status != 200) { free(r); r = NULL; }
	return r;
}

char *cloudSetNote(const char *host, int port, const char *key, const char *note, int *status)
{
	static char b[INK_MAX + 100];
	size_t n = 0, len;
	add(b, sizeof b, &n, "{\"key\":\"%s\",\"note\":", key);
	quoted(b, sizeof b, &n, note);
	add(b, sizeof b, &n, "}");
	if (n >= sizeof b) { *status = NET_TOO_BIG; return NULL; }
	char *r = (char *)netPost(host, port, "/v1/mynote", b, &len, status);
	if (r && *status != 200) { free(r); r = NULL; }
	return r;
}

// Zeichen 0..43: Farbe + 11 * k, Laenge k + 1, bei k = 3 folgt die Laenge ab 4. 44..63: so viele Punkte wie in der Zeile darueber, 1..19, bei 63 folgt die Laenge ab 20.
// Eine folgende Laenge ist eine Reihe von Zeichen, jedes 63 zaehlt voll und geht weiter.
static const char ALPHA[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

bool inkPack(const uint8_t *px, int w, int h, char *out, size_t cap)
{
	size_t n = 0;
	for (int i = 0; i < w * h; ) {
		int same = 0, up = 0, rest;
		while (i + same < w * h && px[i + same] == px[i]) same++;
		while (i + up < w * h && px[i + up] == (i + up < w ? 0 : px[i + up - w])) up++;
		if (n + 4 >= cap) return false;
		if (up >= same) { out[n++] = ALPHA[44 + (up < 20 ? up - 1 : 19)]; rest = up - 20; i += up; }
		else { out[n++] = ALPHA[px[i] + INKS * (same < 4 ? same - 1 : 3)]; rest = same - 4; i += same; }
		if (rest >= 0) for (;; rest -= 63) {
			if (n + 2 >= cap) return false;
			out[n++] = ALPHA[rest < 63 ? rest : 63];
			if (rest < 63) break;
		}
	}
	out[n] = 0;
	return true;
}

bool inkUnpack(const char *in, uint8_t *px, int w, int h)
{
	int i = 0;
	while (*in) {
		const char *at = strchr(ALPHA, *in++);
		if (!at) return false;
		const int c = at - ALPHA;
		const bool up = c >= 44;
		int len = up ? c - 43 : c / INKS + 1;
		if (c == 63 || (!up && len == 4)) for (int more = 63; more == 63; len += more) {
			if (!*in || !(at = strchr(ALPHA, *in++))) return false;
			more = at - ALPHA;
			if (len > w * h) return false;
		}
		if (len > w * h - i) return false;
		for (; len; len--, i++) px[i] = !up ? c % INKS : i < w ? 0 : px[i - w];
	}
	return i == w * h;
}
