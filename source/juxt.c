#include "juxt.h"
#include "lang.h"
#include "net.h"
#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JUXT_HOST
#define JUXT_HOST "juxt.pretendo.network"
#define JUXT_PORT 443
#endif
#define COMMUNITIES 400

// HTML bis end in lesbaren Text wandeln: Tags weg, Entities aufloesen, Leerraum zusammenfassen.
static void plain(const char *p, const char *end, char *out, size_t cap)
{
	static const struct { const char *name; char c; } named[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&nbsp;", ' ' } };
	size_t n = 0;
	bool gap = false;
	while (p < end && n + 6 < cap) {
		unsigned c = (unsigned char)*p;
		if (c == '<') {
			if (!strncmp(p, "<br", 3) || !strncmp(p, "</p", 3)) gap = true;
			while (p < end && *p != '>') p++;
			if (p < end) p++;
			continue;
		}
		int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
		if (c >= 0x80 && c < 0xC0) { p++; continue; }          // verirrtes Folgebyte
		if (len > end - p) break;
		if (len == 4 || (c == 0xEF && (unsigned char)p[1] == 0xB8)) { p += len; gap = true; continue; } // Emojis hat keine Schrift auf dem 3DS
		if (c == '&') {
			char *stop;
			unsigned code = p[1] == '#' ? strtoul(p + (p[2] == 'x' ? 3 : 2), &stop, p[2] == 'x' ? 16 : 10) : 0;
			if (code && *stop == ';' && stop < end) {
				p = stop + 1;
				if (code < 32 || code > 0xFFFF) { gap = true; continue; }
				if (gap && n) out[n++] = ' ';
				gap = false;
				if (code < 0x80) out[n++] = code;
				else if (code < 0x800) { out[n++] = 0xC0 | code >> 6; out[n++] = 0x80 | (code & 63); }
				else { out[n++] = 0xE0 | code >> 12; out[n++] = 0x80 | (code >> 6 & 63); out[n++] = 0x80 | (code & 63); }
				continue;
			}
			for (int i = 0; i < 5; i++) if (!strncmp(p, named[i].name, strlen(named[i].name))) { c = named[i].c; p += strlen(named[i].name) - 1; break; }
		}
		if (len == 1 && c <= ' ') { gap = true; p++; continue; }
		if (gap && n) out[n++] = ' ';
		gap = false;
		if (len == 1) { out[n++] = c; p++; }
		else while (len--) out[n++] = *p++;
	}
	out[n] = 0;
}

static const char *find(const char *p, const char *end, const char *what) // strstr nur bis end, liefert die Stelle dahinter
{
	const char *hit = p ? strstr(p, what) : NULL;
	return hit && hit + strlen(what) <= end ? hit + strlen(what) : NULL;
}

int juxtParse(const char *html, JuxtPost *out, int max)
{
	static const char mark[] = "<div class=\"posts-wrapper";
	int n = 0;
	for (const char *p = strstr(html, mark), *next; p && n < max; p = next) {
		next = strstr(p + 1, mark);
		const char *end = next ? next : p + strlen(p), *cls = p + sizeof mark - 1, *q = strchr(cls, '"'), *a, *b;
		if (!q) break;
		if (find(cls, q, "removed") || find(cls, q, "spoiler")) continue;
		JuxtPost *o = &out[n];
		memset(o, 0, sizeof *o);
		if ((a = find(p, end, "class=\"user-icon")) && (a = find(a, end, "src=\"")) && (b = strchr(a, '"')) && b < end) plain(a, b, o->face, sizeof o->face);
		if (!(a = find(p, end, "<h3>")) || !(b = find(a, end, "</h3>"))) continue;
		plain(a, b, o->name, sizeof o->name);
		if ((a = find(p, end, "class=\"extra-info\"")) && (a = find(a, end, "href=\"/titles/")) && (a = find(a, end, ">")) && (b = find(a, end, "</a>"))) plain(a, b, o->game, sizeof o->game);
		if ((a = find(p, end, "class=\"post-content-text-container")) && (a = find(a, end, ">")) && (b = find(a, end, "</div>"))) plain(a, b, o->text, sizeof o->text);
		if ((a = find(p, end, "class=\"painting\"")) && (a = find(a, end, "src=\"")) && (b = strchr(a, '"')) && b < end && b - a < (int)sizeof o->drawing - 6) plain(a, b, o->drawing, sizeof o->drawing);
		if (!o->text[0]) strcpy(o->text, find(p, end, "class=\"painting\"") ? T("hat etwas gezeichnet") : T("hat einen Screenshot gepostet"));
		if (o->name[0]) n++;
	}
	return n;
}

static char *page(const char *path, int *status)
{
	size_t len;
	char *b = (char *)netGet(JUXT_HOST, JUXT_PORT, path, NULL, &len, status);
	if (b && *status != 200) { free(b); b = NULL; }
	return b;
}

int juxtLoad(JuxtPost *out, unsigned seed, int *status)
{
	static char ids[COMMUNITIES][24];
	static int count; // die Liste reicht einmal pro Start
	char path[64];
	int n = 0;
	srand(seed);
	if (!count) {
		netNote("Juxt: %u KB Speicher frei", (unsigned)(envGetHeapSize() - mallinfo().arena + mallinfo().fordblks) / 1024);
		char *b = page("/titles/all", status);
		if (!b) return 0;
		for (const char *p = b; count < COMMUNITIES && (p = strstr(p, "class=\"community-list-wrapper\" href=\"/titles/")); p++)
			if (sscanf(p, "class=\"community-list-wrapper\" href=\"/titles/%23[0-9]/new\"", ids[count]) == 1) count++;
		free(b);
		netNote("Juxt: %d Communitys", count);
		if (!count) { *status = NET_BAD_REPLY; return 0; }
	}
	for (int tries = 0; tries < 5 && n < JUXT_POSTS && !netAbort; tries++) { // aus jeder Community hoechstens vier
		snprintf(path, sizeof path, "/titles/%s/new?pjax=true", ids[rand() % count]);
		char *b = page(path, status);
		if (!b) break;
		int got = juxtParse(b, &out[n], JUXT_POSTS - n < 4 ? JUXT_POSTS - n : 4);
		free(b);
		for (int i = 0; i < got; i++) { // dieselbe Community kann zweimal dran sein
			bool twice = false;
			for (int k = 0; k < n; k++) twice |= !strcmp(out[k].name, out[n + i].name) && !strcmp(out[k].text, out[n + i].text);
			if (twice) { got = i; break; }
		}
		n += got;
	}
	for (int i = n - 1; i > 0; i--) {
		int k = rand() % (i + 1);
		JuxtPost t = out[i];
		out[i] = out[k];
		out[k] = t;
	}
	if (n) *status = 200;
	return n;
}

static bool ends(const char *s, const char *tail)
{
	size_t n = strlen(s), m = strlen(tail);
	return n >= m && !strcmp(s + n - m, tail);
}

uint8_t *juxtFace(const char *url, size_t *len, int *status)
{
	char host[64], path[140] = "/";
	*status = NET_BAD_REPLY;
	if (sscanf(url, "https://%63[^/:]/%138s", host, path + 1) != 2) return NULL;
	int port = 443;
	if (strcmp(host, JUXT_HOST) && !ends(host, ".pretendo.network") && !ends(host, ".pretendo.cc")) return NULL; // nur Pretendos eigene Server
#ifdef JUXT_TEST
	port = JUXT_PORT;
#endif
	uint8_t *b = netGet(host, port, path, NULL, len, status);
	if (b && *status != 200) { free(b); b = NULL; }
	return b;
}

const char *juxtError(int status)
{
	switch (status) {
	case 200: return T("Gerade keine Posts");
	case NET_NO_WIFI: return T("WLAN ist aus");
	case 301: case 302: case 401: return T("Nur mit Anmeldung");
	case 403: return T("Zugriff blockiert");
	case 429: return T("Juxt-Limit erreicht");
	default: return status < 0 ? T("Keine Verbindung") : T("Juxt antwortet nicht");
	}
}
