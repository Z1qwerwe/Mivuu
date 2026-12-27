#include "discord.h"
#include "disk.h"
#include "lang.h"
#include "json.h"
#include "net.h"
#include "sgdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DC_HOST
#define DC_HOST "discord.com"
#define DC_PORT 443
#endif
#define API "/api/v10"

DcAccount dc;
DcChannel dcChannels[DC_CHANNELS];
int dcChannelCount;
char dcCode[16];
static char accountPath[128], channelPath[128];

// ---------------------------------------------------------------- Speichern
void dcLoad(const char *accountFile, const char *channelFile)
{
	static char line[1200];
	snprintf(accountPath, sizeof accountPath, "%s", accountFile);
	snprintf(channelPath, sizeof channelPath, "%s", channelFile);
	const struct { const char *key; char *to; size_t cap; } f[] = { { "app", dc.app, sizeof dc.app }, { "secret", dc.secret, sizeof dc.secret }, { "bot", dc.bot, sizeof dc.bot },
		{ "access", dc.access, sizeof dc.access }, { "refresh", dc.refresh, sizeof dc.refresh }, { "user", dc.user, sizeof dc.user }, { "name", dc.name, sizeof dc.name } };
	FILE *in = fopen(accountPath, "r");
	while (in && fgets(line, sizeof line, in)) {
		line[strcspn(line, "\r\n")] = 0;
		char *v = strchr(line, '=');
		if (!v) continue;
		*v++ = 0;
		for (int i = 0; i < 7; i++) if (!strcmp(line, f[i].key)) snprintf(f[i].to, f[i].cap, "%s", v);
	}
	if (in) fclose(in);
	in = fopen(channelPath, "r");
	while (in && dcChannelCount < DC_CHANNELS && fgets(line, sizeof line, in)) {
		DcChannel *c = &dcChannels[dcChannelCount];
		memset(c, 0, sizeof *c);
		if (sscanf(line, "%23[0-9]\t%23[0-9-]\t%47[^\r\n]", c->id, c->lobby, c->name) != 3) continue;
		if (c->lobby[0] == '-') c->lobby[0] = 0;
		dcChannelCount++;
	}
	if (in) fclose(in);
}

void dcSave(void)
{
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (f) {
		fprintf(f, "app=%s\nsecret=%s\nbot=%s\naccess=%s\nrefresh=%s\nuser=%s\nname=%s\n", dc.app, dc.secret, dc.bot, dc.access, dc.refresh, dc.user, dc.name);
		diskEnd(&d, accountPath);
	}
	if (!(f = diskBegin(&d))) return;
	for (int i = 0; i < dcChannelCount; i++) fprintf(f, "%s\t%s\t%s\n", dcChannels[i].id, dcChannels[i].lobby[0] ? dcChannels[i].lobby : "-", dcChannels[i].name);
	diskEnd(&d, channelPath);
}

int dcFind(const char *id)
{
	for (int i = 0; i < dcChannelCount; i++) if (!strcmp(dcChannels[i].id, id)) return i;
	return -1;
}

bool dcAdd(const char *id, const char *name)
{
	if (strlen(id) < 15 || strspn(id, "0123456789") != strlen(id)) return false;
	int i = dcFind(id);
	if (i < 0) {
		if (dcChannelCount == DC_CHANNELS) return false;
		i = dcChannelCount++;
		memset(&dcChannels[i], 0, sizeof *dcChannels);
		snprintf(dcChannels[i].id, sizeof dcChannels[i].id, "%s", id);
	}
	snprintf(dcChannels[i].name, sizeof dcChannels[i].name, "%s", name[0] ? name : T("Kanal"));
	dcSave();
	return true;
}

// ---------------------------------------------------------------- Anfragen
static char *call(const char *method, const char *path, const char *auth, const char *body, int *status)
{
	size_t len;
	return (char *)netSend(method, DC_HOST, DC_PORT, path, auth, body, &len, status);
}
static bool good(int status) { return status >= 200 && status < 300; }

static void basic(char *out, size_t cap) // Authorization: Basic app:secret
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char in[96];
	size_t n = snprintf(in, sizeof in, "%s:%s", dc.app, dc.secret), o = snprintf(out, cap, "Basic ");
	for (size_t i = 0; i < n && o + 5 < cap; i += 3) {
		unsigned v = (unsigned char)in[i] << 16 | (i + 1 < n ? (unsigned char)in[i + 1] << 8 : 0) | (i + 2 < n ? (unsigned char)in[i + 2] : 0);
		out[o++] = abc[v >> 18];
		out[o++] = abc[v >> 12 & 63];
		out[o++] = i + 1 < n ? abc[v >> 6 & 63] : '=';
		out[o++] = i + 2 < n ? abc[v & 63] : '=';
	}
	out[o] = 0;
}

static bool takeTokens(const char *json)
{
	char access[sizeof dc.access], refresh[sizeof dc.refresh];
	if (!jsonGet(json, "access_token", access, sizeof access) || !jsonGet(json, "refresh_token", refresh, sizeof refresh)) return false;
	strcpy(dc.access, access);
	strcpy(dc.refresh, refresh);
	return true;
}

static bool renew(int *status)
{
	char auth[160], body[1200];
	basic(auth, sizeof auth);
	snprintf(body, sizeof body, "grant_type=refresh_token&refresh_token=%s", dc.refresh);
	char *b = call("POST", API "/oauth2/token", auth, body, status);
	bool ok = b && good(*status) && takeTokens(b);
	free(b);
	if (!ok && (*status == 400 || *status == 401)) { dc.access[0] = dc.refresh[0] = 0; *status = DC_LOGIN; } // Anmeldung abgelaufen oder widerrufen
	if (ok || *status == DC_LOGIN) dcSave();
	return ok;
}

// Anfrage als angemeldeter Nutzer; erneuert den Zugang einmal, wenn er abgelaufen ist.
static char *asUser(const char *method, const char *path, const char *body, int *status)
{
	char auth[1120];
	for (int try = 0; try < 2; try++) {
		if (!dc.access[0]) { *status = DC_LOGIN; return NULL; }
		snprintf(auth, sizeof auth, "Bearer %s", dc.access);
		char *b = call(method, path, auth, body, status);
		if (b && good(*status)) return b;
		free(b);
		if (*status != 401 || try || !renew(status)) return NULL;
	}
	return NULL;
}

static char *asApp(const char *method, const char *path, const char *body, int *status)
{
	char auth[140];
	snprintf(auth, sizeof auth, "Bot %s", dc.bot);
	char *b = call(method, path, auth, body, status);
	if (b && good(*status)) return b;
	free(b);
	if (*status == 401) *status = DC_APP;
	return NULL;
}

// ---------------------------------------------------------------- Anmeldung
static void pauseSeconds(int s, volatile bool *stop);
#ifdef __3DS__
#include <3ds.h>
static void pauseSeconds(int s, volatile bool *stop) { for (int i = 0; i < s * 10 && !*stop && !netAbort; i++) svcSleepThread(100000000LL); }
#else
static void pauseSeconds(int s, volatile bool *stop) { (void)s; (void)stop; }
#endif

bool dcLogin(volatile bool *stop, int *status)
{
	char auth[160], device[256], body[400], text[24];
	basic(auth, sizeof auth);
	dcCode[0] = 0;
	char *b = call("POST", API "/oauth2/device/authorize", auth, "scope=openid%20identify%20sdk.social_layer", status);
	bool ok = b && good(*status) && jsonGet(b, "device_code", device, sizeof device) && jsonGet(b, "user_code", dcCode, sizeof dcCode);
	int wait = ok && jsonGet(b, "interval", text, sizeof text) ? atoi(text) : 5, left = ok && jsonGet(b, "expires_in", text, sizeof text) ? atoi(text) : 300;
	free(b);
	if (!ok) { if (*status == 400 || *status == 401 || *status == 403) *status = DC_APP; else if (good(*status)) *status = NET_BAD_REPLY; dcCode[0] = 0; return false; }
	if (wait < 1 || wait > 60) wait = 5;
	snprintf(body, sizeof body, "grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code&device_code=%s", device);
	ok = false;
	for (*status = DC_EXPIRED; left > 0 && !*stop && !netAbort; left -= wait) {
		int code;
		char error[40];
		pauseSeconds(wait, stop);
		if (*stop || netAbort) break;
		b = call("POST", API "/oauth2/token", auth, body, &code);
		if (b && good(code)) ok = takeTokens(b);
		else if (b && jsonGet(b, "error", error, sizeof error)) {
			if (!strcmp(error, "slow_down")) wait += 5;
			else if (!strcmp(error, "access_denied")) { *status = DC_DENIED; left = 0; }
			else if (!strcmp(error, "expired_token")) left = 0;
		}
		free(b);
		if (ok) break;
	}
	dcCode[0] = 0;
	if (!ok) return false;
	if (!(b = asUser("GET", API "/users/@me", NULL, status))) { dc.access[0] = dc.refresh[0] = 0; return false; }
	char id[24], old[24];
	strcpy(old, dc.user);
	ok = jsonGet(b, "id", id, sizeof id);
	if (ok) strcpy(dc.user, id);
	if (!jsonGet(b, "global_name", dc.name, sizeof dc.name)) jsonGet(b, "username", dc.name, sizeof dc.name);
	free(b);
	if (!ok) { dc.access[0] = dc.refresh[0] = 0; *status = NET_BAD_REPLY; }
	else if (old[0] && strcmp(old, dc.user)) for (int i = 0; i < dcChannelCount; i++) dcChannels[i].lobby[0] = 0; // anderes Konto, andere Lobby
	dcSave();
	return ok;
}

// ---------------------------------------------------------------- Kanaele
static bool openLobby(DcChannel *c, int *status) // Lobby anlegen und mit dem Kanal verknuepfen
{
	char body[160], path[80], id[24];
	snprintf(body, sizeof body, "{\"idle_timeout_seconds\":604800,\"members\":[{\"id\":\"%s\",\"flags\":1}]}", dc.user);
	char *b = asApp("POST", API "/lobbies", body, status);
	bool ok = b && jsonGet(b, "id", id, sizeof id);
	free(b);
	if (!ok) return false;
	snprintf(path, sizeof path, API "/lobbies/%s/channel-linking", id);
	snprintf(body, sizeof body, "{\"channel_id\":\"%s\"}", c->id);
	b = asUser("PATCH", path, body, status);
	if (!b) { // aufraeumen, sonst bleiben leere Lobbys liegen
		int ignore, s = *status;
		snprintf(path, sizeof path, API "/lobbies/%s", id);
		free(asApp("DELETE", path, NULL, &ignore));
		*status = s >= 400 && s < 500 && s != 429 ? DC_LINK : s;
		return false;
	}
	free(b);
	strcpy(c->lobby, id);
	dcSave();
	return true;
}

// Nach einer Woche ohne Nutzung loescht Discord die Lobby, dann einmal neu verknuepfen.
static char *lobbyCall(DcChannel *c, const char *method, const char *tail, const char *body, int *status)
{
	char path[100];
	for (int try = 0; try < 2; try++) {
		if (!c->lobby[0] && !openLobby(c, status)) return NULL;
		snprintf(path, sizeof path, API "/lobbies/%s/messages%s", c->lobby, tail);
		char *b = asUser(method, path, body, status);
		if (b || *status != 404) return b;
		c->lobby[0] = 0;
	}
	return NULL;
}

// Aus <@123>, <#123> und <:name:123> etwas Lesbares machen
static void tidy(char *s)
{
	char *out = s;
	while (*s) {
		char *end = *s == '<' ? strchr(s, '>') : NULL;
		if (end && end - s > 2 && end - s < 80 && s[1] == '@') { memcpy(out, "@...", 4); out += 4; s = end + 1; }
		else if (end && end - s > 2 && end - s < 80 && s[1] == '#') { memcpy(out, "#...", 4); out += 4; s = end + 1; }
		else if (end && end - s < 80 && (s[1] == ':' || (s[1] == 'a' && s[2] == ':'))) {
			for (s = strchr(s, ':'), *out++ = *s++; s < end && *s != ':'; ) *out++ = *s++;
			*out++ = ':';
			s = end + 1;
		} else *out++ = *s++;
	}
	*out = 0;
}

static void msgField(void *ctx, int i, const char *key, const char *v)
{
	DcMsg *m = (DcMsg *)ctx + i;
	if (!strcmp(key, "id")) jsonString(v, m->id, sizeof m->id);
	else if (!strcmp(key, "content")) jsonString(v, m->text, sizeof m->text);
	else if (!strcmp(key, "author.username") && !m->author[0]) jsonString(v, m->author, sizeof m->author);
	else if (!strcmp(key, "author.global_name") && *v == '"') jsonString(v, m->author, sizeof m->author);
	else if (!strcmp(key, "author.id")) {
		char id[24];
		jsonString(v, id, sizeof id);
		m->mine = dc.user[0] && !strcmp(id, dc.user);
	}
}

static int newestFirst(const void *a, const void *b) // IDs wachsen mit der Zeit
{
	const char *x = ((const DcMsg *)a)->id, *y = ((const DcMsg *)b)->id;
	size_t n = strlen(x), m = strlen(y);
	return n != m ? (n < m) - (n > m) : strcmp(y, x);
}

int dcMessages(int channel, DcMsg *out, int *status)
{
	char tail[16];
	snprintf(tail, sizeof tail, "?limit=%d", DC_MSGS);
	char *b = lobbyCall(&dcChannels[channel], "GET", tail, NULL, status);
	if (!b) return 0;
	memset(out, 0, sizeof *out * DC_MSGS);
	int n = jsonEach(b, DC_MSGS, msgField, out);
	free(b);
	qsort(out, n, sizeof *out, newestFirst);
	for (int i = 0; i < n; i++) {
		tidy(out[i].text);
		if (!out[i].text[0]) snprintf(out[i].text, sizeof out[i].text, "%s", T("(Bild oder Datei)"));
	}
	return n;
}

bool dcPost(int channel, const char *text, int *status)
{
	char quoted[1500], json[1530];
	jsonQuote(quoted, sizeof quoted, text);
	snprintf(json, sizeof json, "{\"content\":%s}", quoted);
	char *b = lobbyCall(&dcChannels[channel], "POST", "", json, status);
	free(b);
	return b != NULL;
}

bool dcRemove(int channel, int *status)
{
	DcChannel *c = &dcChannels[channel];
	*status = 200;
	if (c->lobby[0]) { // sonst bliebe der Kanal bei Discord verknuepft
		char path[60];
		snprintf(path, sizeof path, API "/lobbies/%s", c->lobby);
		char *b = asApp("DELETE", path, NULL, status);
		free(b);
		if (!b && *status != 404) return false;
	}
	memmove(c, c + 1, (--dcChannelCount - channel) * sizeof *c);
	dcSave();
	return true;
}

const char *dcError(int status)
{
	switch (status) {
	case DC_LOGIN: case 401: return T("Bitte neu bei Discord anmelden");
	case DC_DENIED: return T("Anmeldung abgelehnt");
	case DC_EXPIRED: return T("Der Code ist abgelaufen");
	case DC_APP: return T("Discord nimmt die App-Daten nicht an");
	case DC_LINK: return T("Kanal nicht verknüpfbar, Rechte prüfen");
	case 403: return T("Das erlaubt Discord hier nicht");
	case 429: return T("Discord-Limit erreicht, später weiter");
	default: return status < 0 ? sgdbError(status) : T("Discord antwortet nicht");
	}
}
