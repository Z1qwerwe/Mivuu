#define _GNU_SOURCE // strcasestr
#include "pair.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

PairData pairData;

// Holt ein Formularfeld. Ohne text kommen nur Zeichen durch, die in Keys und Links vorkommen.
static void field(const char *body, const char *name, char *out, size_t cap, bool text)
{
	size_t n = 0, len = strlen(name);
	out[0] = 0;
	for (const char *p = body; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
		if (strncmp(p, name, len) || p[len] != '=') continue;
		for (p += len + 1; *p && *p != '&' && n + 1 < cap; p++) {
			int c = *p == '+' && text ? ' ' : (unsigned char)*p;
			if (c == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
				char hex[3] = { p[1], p[2], 0 };
				c = strtol(hex, NULL, 16);
				p += 2;
			}
			if (text ? c >= ' ' && c != 127 : c < 128 && (isalnum(c) || (c && strchr("._-/", c)))) out[n++] = c;
		}
		out[n] = 0;
		return;
	}
}

bool pairParse(const char *body, const char *pin)
{
	char got[8];
	field(body, "pin", got, sizeof got, false);
	if (strcmp(got, pin)) return false;
	char link[160];
	field(body, "sgdb", pairData.sgdb, sizeof pairData.sgdb, false);
	field(body, "app", pairData.app, sizeof pairData.app, false);
	field(body, "secret", pairData.secret, sizeof pairData.secret, false);
	field(body, "bot", pairData.bot, sizeof pairData.bot, false);
	field(body, "name", pairData.name, sizeof pairData.name, true);
	field(body, "channel", link, sizeof link, false);
	const char *id = strrchr(link, '/'); // Kanal-Link: .../channels/<Server>/<Kanal>
	id = id ? id + 1 : link;
	snprintf(pairData.channel, sizeof pairData.channel, "%.*s", (int)strspn(id, "0123456789"), id);
	return true;
}

#ifdef __3DS__
#include <3ds.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "net.h"
#include "lang.h"

static const char page[] =
	"<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Mivuu verbinden</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN vom 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>SteamGridDB API-Key</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Einstellungen &rarr; API</small>"
	"<h3>Discord</h3><small>Einmal eine eigene App anlegen, die Schritte stehen in der README. Dein Passwort oder der Token deines Kontos geh&ouml;ren hier nicht rein.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client Secret</label><input id=c name=secret type=password>"
	"<label for=b>Bot-Token der App</label><input id=b name=bot type=password>"
	"<h3>Discord-Kanal hinzuf&uuml;gen</h3><label for=k>Link zum Kanal</label><input id=k name=channel placeholder='Rechtsklick auf den Kanal, Link kopieren'>"
	"<label for=n>Name</label><input id=n name=name maxlength=30 placeholder='zum Beispiel zocken'>"
	"<button>An den 3DS senden</button></form><p><small>Was du leer l&auml;sst, bleibt wie es ist.</small></main>";
static const char done[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Fertig!</h2>Schau auf deinen 3DS.";
static const char wrong[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Falsche PIN</h2><a href=/>Nochmal</a>";

static const char pageEn[] =
	"<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Connect Mivuu</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN from the 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>SteamGridDB API key</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>Create your own app once, the steps are in the README. Never enter your password or your account token here.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>Bot token of the app</label><input id=b name=bot type=password>"
	"<h3>Add a Discord channel</h3><label for=k>Link to the channel</label><input id=k name=channel placeholder='Right-click the channel, Copy Link'>"
	"<label for=n>Name</label><input id=n name=name maxlength=30 placeholder='for example gaming'>"
	"<button>Send to the 3DS</button></form><p><small>Anything you leave empty stays as it is.</small></main>";
static const char doneEn[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Done!</h2>Look at your 3DS.";
static const char wrongEn[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Wrong PIN</h2><a href=/>Try again</a>";

static const char pageFr[] =
	"<!doctype html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Connecter Mivuu</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN affich&eacute; par la 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>Cl&eacute; API SteamGridDB</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>Cr&eacute;e une fois ta propre application, les &eacute;tapes sont dans le README. Ne saisis jamais ici ton mot de passe ni le token de ton compte.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>Token du bot de l&#39;application</label><input id=b name=bot type=password>"
	"<h3>Ajouter un salon Discord</h3><label for=k>Lien du salon</label><input id=k name=channel placeholder='Clic droit sur le salon, Copier le lien'>"
	"<label for=n>Nom</label><input id=n name=name maxlength=30 placeholder='par exemple jeux'>"
	"<button>Envoyer &agrave; la 3DS</button></form><p><small>Ce que tu laisses vide reste inchang&eacute;.</small></main>";
static const char doneFr[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Termin&eacute; !</h2>Regarde ta 3DS.";
static const char wrongFr[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>PIN incorrect</h2><a href=/>R&eacute;essayer</a>";

static bool ready(int s, int events, int ms, volatile bool *stop)
{
	struct pollfd p = { s, events, 0 };
	for (int t = 0; t < ms && !*stop && !netAbort; t += 20) {
		int r = poll(&p, 1, 0);
		if (r) return r > 0;
		svcSleepThread(20000000LL);
	}
	return false;
}

static void reply(int c, const char *html, volatile bool *stop)
{
	char head[160];
	int len = strlen(html), n = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", len);
	send(c, head, n, 0);
	for (int off = 0; off < len;) {
		int w = ready(c, POLLOUT, 3000, stop) ? send(c, html + off, len - off > 1024 ? 1024 : len - off, 0) : -1;
		if (w <= 0) break;
		off += w;
	}
}

void pairAddress(char *out, int cap)
{
	struct in_addr a = { gethostid() };
	snprintf(out, cap, "http://%s:%d", inet_ntoa(a), PAIR_PORT);
}

bool pairRun(const char *pin, volatile bool *stop)
{
	static char req[4097];
	bool got = false;
	if (!netReady()) return false;
	int s = socket(AF_INET, SOCK_STREAM, 0), wrongPins = 0;
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PAIR_PORT), .sin_addr.s_addr = gethostid() };
	if (s < 0) return false;
	if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) { close(s); return false; }
	while (!got && !*stop && !netAbort && wrongPins < 5) { // nach fuenf falschen PINs ist Schluss
		if (!ready(s, POLLIN, 500, stop)) continue;
		int c = accept(s, NULL, NULL), n = 0, need = -1;
		if (c < 0) continue;
		while (n < (int)sizeof req - 1 && ready(c, POLLIN, 3000, stop)) {
			int r = recv(c, req + n, sizeof req - 1 - n, 0);
			if (r <= 0) break;
			req[n += r] = 0;
			char *body = strstr(req, "\r\n\r\n"), *cl = strcasestr(req, "Content-Length:");
			if (!body) continue;
			need = (int)(body + 4 - req) + (cl && cl < body ? atoi(cl + 15) : 0);
			if (n >= need) break;
		}
		req[n] = 0;
		char *body = strstr(req, "\r\n\r\n");
		if (body && !strncmp(req, "POST ", 5) && n >= need) {
			got = pairParse(body + 4, pin);
			if (!got) wrongPins++;
			reply(c, got ? byLang(done, doneEn, doneFr) : byLang(wrong, wrongEn, wrongFr), stop);
		} else if (body) reply(c, byLang(page, pageEn, pageFr), stop);
		svcSleepThread(100000000LL); // Rest noch rausschicken
		close(c);
	}
	memset(req, 0, sizeof req);
	close(s);
	return got;
}
#endif
