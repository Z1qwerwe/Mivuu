#include "net.h"
#include "disk.h"
#include "lang.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>

#define TIMEOUT_MS 12000
#define CONNECT_MS 8000
#define HANDSHAKE_MS 40000
#define CONS 6
#define MAX_BODY (3 * 1024 * 1024)

volatile bool netAbort, netHeavy;
const char *volatile netStage = "";
const char *netLog;
char netMoved[2048];
static bool ready;
static mbedtls_ssl_config conf;
static mbedtls_x509_crt roots;
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static struct { char host[64]; int port, sock; bool open; u64 used; mbedtls_ssl_context ssl; } con[CONS]; // Verbindungen bleiben fuer die naechste Anfrage offen

void netNote(const char *fmt, ...)
{
	char line[260];
	if (!netLog) return;
	va_list a;
	va_start(a, fmt);
	int n = snprintf(line, sizeof line, "%9llu ms  ", osGetTime() % 1000000000ULL);
	n += vsnprintf(line + n, sizeof line - n - 1, fmt, a);
	va_end(a);
	if (n > (int)sizeof line - 2) n = sizeof line - 2;
	strcpy(line + n, "\n");
	diskLog(netLog, line);
}

__attribute__((weak)) int mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *olen)
{
	*olen = 0;
	if (R_FAILED(sslcGenerateRandomData(out, len)) && R_FAILED(PS_GenerateRandomBytes(out, len))) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
	*olen = len;
	return 0;
}

static bool init(void)
{
	static bool soc;
	if (ready) return true;
	srvSetBlockingPolicy(true); // Fehler statt ewig warten, falls ein Systemdienst belegt ist
	Result ssl = sslcInit(0), ps = R_FAILED(ssl) ? psInit() : 0;
	srvSetBlockingPolicy(false);
	netNote("ssl:C 0x%08lX, ps:ps 0x%08lX", ssl, ps);
	if (!soc) {
		u32 *buf = memalign(0x1000, 0x80000);
		Result r = buf ? socInit(buf, 0x80000) : -1;
		netNote("soc:U 0x%08lX", r);
		if (R_FAILED(r)) { free(buf); return false; }
		soc = true;
	}
	mbedtls_ssl_config_init(&conf);
	mbedtls_x509_crt_init(&roots);
	mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_init(&drbg);
	FILE *f = fopen("romfs:/ca.pem", "rb");
	if (!f) return false;
	char *pem = calloc(1, 300 * 1024);
	size_t n = pem ? fread(pem, 1, 300 * 1024 - 1, f) : 0;
	fclose(f);
	int r = n ? mbedtls_x509_crt_parse(&roots, (u8 *)pem, n + 1) : -1;
	free(pem);
	netNote("Zertifikate: %d", r);
	if (r < 0) return false;
	r = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const u8 *)"Mivuu", 8);
	netNote("Zufall: %d", r);
	if (r) return false;
	if (mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return false;
	mbedtls_ssl_conf_min_version(&conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
	mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
	mbedtls_ssl_conf_ca_chain(&conf, &roots, NULL);
	mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
	// Nur schnelle Verfahren anbieten: der Old 3DS rechnet sonst laenger, als Server beim Handshake warten.
	static const int suites[] = { MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
		MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
		MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, 0 };
	static const mbedtls_ecp_group_id curves[] = { MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_SECP384R1, MBEDTLS_ECP_DP_NONE };
	mbedtls_ssl_conf_ciphersuites(&conf, suites);
	mbedtls_ssl_conf_curves(&conf, curves);
	return ready = true;
}

static int bioSend(void *ctx, const unsigned char *buf, size_t len)
{
	int n = send(*(int *)ctx, buf, len, 0);
	return n < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : n;
}

static int bioRecv(void *ctx, unsigned char *buf, size_t len)
{
	struct pollfd p = { *(int *)ctx, POLLIN, 0 };
	// Mit Timeout 0 fragen und selbst schlafen: ein im Dienst wartendes poll() liess sich nicht abbrechen.
	for (int t = 0, r; !(r = poll(&p, 1, 0)) || r < 0; t += 10) {
		if (r < 0 || netAbort || t >= TIMEOUT_MS) return MBEDTLS_ERR_SSL_TIMEOUT;
		svcSleepThread(10000000LL);
	}
	int n = recv(p.fd, buf, len, 0);
	return n < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : n;
}

static void drop(int c)
{
	if (!con[c].open) return;
	mbedtls_ssl_close_notify(&con[c].ssl);
	mbedtls_ssl_free(&con[c].ssl);
	close(con[c].sock);
	con[c].open = false;
}

void netClose(void)
{
	for (int c = 0; c < CONS; c++) drop(c);
	if (ready) socExit();
}

// Der 3DS bricht ein haengendes connect() sonst erst nach Minuten ab.
static bool connectTimeout(int s, const struct sockaddr *a, socklen_t n)
{
	int fl = fcntl(s, F_GETFL, 0);
	fcntl(s, F_SETFL, fl | O_NONBLOCK);
	if (connect(s, a, n) && errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EAGAIN) return false;
	struct pollfd p = { s, POLLOUT, 0 };
	int r = 0;
	for (int t = 0; t < CONNECT_MS && !netAbort && !(r = poll(&p, 1, 0)); t += 50) svcSleepThread(50000000LL);
	if (r <= 0 || p.revents & (POLLERR | POLLHUP) || !(p.revents & POLLOUT)) return false;
	fcntl(s, F_SETFL, fl & ~O_NONBLOCK);
	return true;
}

static int openCon(const char *host, int port, int *err)
{
	for (int c = 0; c < CONS; c++) if (con[c].open && con[c].port == port && !strcmp(con[c].host, host)) return c;
	int c = 0;
	for (int i = 1; i < CONS; i++) if (con[c].open && (!con[i].open || con[i].used < con[c].used)) c = i; // freier Platz, sonst die am laengsten unbenutzte
	drop(c);
	char ps[8];
	struct addrinfo hint = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *ai = NULL;
	snprintf(ps, sizeof ps, "%d", port);
	*err = NET_CONNECT;
	netStage = T("Suche Server");
	netNote("DNS %s ...", host);
	int dns = getaddrinfo(host, ps, &hint, &ai);
	netNote("DNS: %d", dns);
	if (dns || !ai) return -1;
	int s = -1;
	bool up = false;
	netStage = T("Verbinde");
	for (struct addrinfo *a = ai; a && !up && !netAbort; a = a->ai_next) { // antwortet eine Adresse nicht, die naechste
		if (s >= 0) close(s);
		s = socket(AF_INET, SOCK_STREAM, 0);
		up = s >= 0 && connectTimeout(s, a->ai_addr, a->ai_addrlen);
	}
	freeaddrinfo(ai);
	netNote("Verbinden %s: %s (errno %d)", host, up ? "ok" : "fehlgeschlagen", up ? 0 : errno);
	if (!up) { if (s >= 0) close(s); return -1; }
	con[c].sock = s;
	con[c].port = port;
	snprintf(con[c].host, sizeof con[c].host, "%s", host);
	con[c].open = true;
	mbedtls_ssl_init(&con[c].ssl);
	*err = NET_TLS;
	netStage = T("Sichere Verbindung");
	netHeavy = true;
	u64 start = osGetTime();
	int r = mbedtls_ssl_setup(&con[c].ssl, &conf);
	if (!r) r = mbedtls_ssl_set_hostname(&con[c].ssl, host);
	mbedtls_ssl_set_bio(&con[c].ssl, &con[c].sock, bioSend, bioRecv, NULL);
	while (!r && con[c].ssl.state != MBEDTLS_SSL_HANDSHAKE_OVER) {
		int state = con[c].ssl.state;
		u64 t = osGetTime();
		r = mbedtls_ssl_handshake_step(&con[c].ssl);
		if (osGetTime() - t > 100) netNote("  Schritt %d: %llu ms", state, osGetTime() - t);
		if (!r && (netAbort || osGetTime() - start > HANDSHAKE_MS)) r = MBEDTLS_ERR_SSL_TIMEOUT;
	}
	netHeavy = false;
	netNote("Handshake: -0x%04X, Pruefung 0x%lX, %llu ms, %s", -r, mbedtls_ssl_get_verify_result(&con[c].ssl), osGetTime() - start, r ? "-" : mbedtls_ssl_get_ciphersuite(&con[c].ssl));
	if (r) { drop(c); return -1; }
	return c;
}

typedef struct { mbedtls_ssl_context *ssl; u8 buf[4096]; int pos, len; bool eof; } Reader;

static int readByte(Reader *r)
{
	if (r->pos == r->len) {
		int n;
		do n = mbedtls_ssl_read(r->ssl, r->buf, sizeof r->buf); while (n == MBEDTLS_ERR_SSL_WANT_READ);
		if (n <= 0) { r->eof = true; return -1; }
		r->pos = 0;
		r->len = n;
	}
	return r->buf[r->pos++];
}

static bool readLine(Reader *r, char *out, int cap)
{
	int n = 0, c;
	while ((c = readByte(r)) >= 0 && c != '\n') if (c != '\r' && n < cap - 1) out[n++] = c;
	out[n] = 0;
	return c >= 0;
}

// Fuer netPart und netFile, das Netzwerk laeuft nur in einem Thread
static size_t partMax, fileMax;
static FILE *fileTo;
static volatile int *filePercent;

static bool toFile(Reader *r, size_t n)
{
	for (size_t done = 0; done < n;) {
		if (r->pos == r->len) {
			if (netAbort || readByte(r) < 0) return false;
			r->pos--;
		}
		size_t k = r->len - r->pos;
		if (k > n - done) k = n - done;
		if (fwrite(r->buf + r->pos, 1, k, fileTo) != k) return false;
		r->pos += k;
		done += k;
		*filePercent = (u64)done * 100 / n;
	}
	return true;
}

static bool append(u8 **body, size_t *len, size_t *cap, Reader *r, size_t n)
{
	if (n > MAX_BODY || *len + n > MAX_BODY) return false;
	if (*len + n + 1 > *cap) {
		size_t want = (*len + n) * 3 / 2 + 1024;
		u8 *p = realloc(*body, want);
		if (!p) return false;
		*body = p;
		*cap = want;
	}
	for (size_t i = 0; i < n; i++) {
		int c = readByte(r);
		if (c < 0) return false;
		(*body)[(*len)++] = c;
	}
	return true;
}

static u8 *request(int c, const char *method, const char *host, const char *path, const char *auth, const char *payload, size_t *len, int *status)
{
	static char head[9000];
	static Reader r;
	static char line[2100]; // die Weiterleitungen von GitHub sind lang
	int n = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\n", method, path, host,
		strstr(host, "discord") ? "DiscordBot (Mivuu 3DS, 6)" : "Mivuu/6 (Nintendo 3DS)");
	if (auth && n < (int)sizeof head) n += snprintf(head + n, sizeof head - n, "Authorization: %s\r\n", auth);
	if (payload && n < (int)sizeof head) n += snprintf(head + n, sizeof head - n, "Content-Type: application/%s\r\nContent-Length: %u\r\n",
		payload[0] == '{' ? "json" : "x-www-form-urlencoded", (unsigned)strlen(payload));
	if (partMax && n < (int)sizeof head) n += snprintf(head + n, sizeof head - n, "Range: bytes=0-%u\r\n", (unsigned)partMax - 1);
	if (n < (int)sizeof head) n += snprintf(head + n, sizeof head - n, "Connection: keep-alive\r\n\r\n%s", payload ? payload : "");
	if (n >= (int)sizeof head) return NULL;
	for (int off = 0; off < n;) {
		int w = mbedtls_ssl_write(&con[c].ssl, (u8 *)head + off, n - off);
		if (w <= 0) return NULL;
		off += w;
	}
	memset(&r, 0, sizeof r);
	r.ssl = &con[c].ssl;
	long size = -1;
	bool chunked = false, keep = true, ok = false;
	netMoved[0] = 0;
	if (!readLine(&r, line, sizeof line) || sscanf(line, "HTTP/1.%*d %d", status) != 1) return NULL;
	while (readLine(&r, line, sizeof line) && line[0]) {
		if (!strncasecmp(line, "Content-Length:", 15)) size = strtol(line + 15, NULL, 10);
		if (!strncasecmp(line, "Transfer-Encoding:", 18) && strstr(line, "chunked")) chunked = true;
		if (!strncasecmp(line, "Connection:", 11) && strstr(line, "close")) keep = false;
		if (!strncasecmp(line, "Location:", 9)) snprintf(netMoved, sizeof netMoved, "%s", line + 9 + strspn(line + 9, " "));
	}
	if (*status == 206) *status = 200;
	if (partMax && size > (long)partMax) { size = partMax; keep = false; } // Server kennt Range nicht: nach dem Anfang auflegen
	size_t cap = 1024;
	u8 *body = malloc(cap);
	*len = 0;
	if (!body || r.eof) { free(body); return NULL; }
	if (fileTo && *status == 200) {
		if (size > (long)fileMax) *status = NET_TOO_BIG;
		ok = size > 0 && size <= (long)fileMax && toFile(&r, size);
	} else if (chunked) {
		for (;;) {
			if (!readLine(&r, line, sizeof line)) break;
			unsigned long k = strtoul(line, NULL, 16);
			if (!k) { readLine(&r, line, sizeof line); ok = true; break; }
			if (!append(&body, len, &cap, &r, k) || !readLine(&r, line, sizeof line)) break;
		}
	} else if (*status == 204) ok = true;
	else if (size >= 0) ok = append(&body, len, &cap, &r, size);
	else { // ohne Laengenangabe endet die Antwort mit der Verbindung
		while (!r.eof && *len < MAX_BODY) if (!append(&body, len, &cap, &r, 1)) break;
		ok = r.eof && *len;
		keep = false;
	}
	if (!ok) { free(body); return NULL; }
	body[*len] = 0;
	if (!keep) drop(c);
	return body;
}

bool netReady(void) { return init(); }

static bool harmless;              // darf doppelt ankommen, deshalb auch ueber eine offene Verbindung
uint8_t *netSend(const char *method, const char *host, int port, const char *path, const char *auth, const char *payload, size_t *len, int *status)
{
	const bool get = !strcmp(method, "GET") || harmless;
	*len = 0;
	netStage = T("Starte Netzwerk");
	if (!init()) { *status = NET_NO_WIFI; return NULL; }
	// Der Server darf eine alte Verbindung inzwischen geschlossen haben: GET einfach wiederholen,
	// alles andere gleich ueber eine frische Verbindung, damit nichts doppelt ankommt.
	if (!get) for (int c = 0; c < CONS; c++) if (con[c].open && !strcmp(con[c].host, host)) drop(c);
	for (int try = 0; try < (get ? 2 : 1) && !netAbort; try++) {
		int c = openCon(host, port, status);
		if (c < 0) return NULL;
		netStage = T("Warte auf Antwort");
		con[c].used = osGetTime();
		u8 *b = request(c, method, host, path, auth, payload, len, status);
		netNote("%s %.60s: %d, %u Bytes", method, path, b ? *status : NET_BAD_REPLY, (unsigned)*len);
		if (b) return b;
		drop(c);
		if (*status == NET_TOO_BIG) return NULL;
		if (fileTo) rewind(fileTo);
	}
	*status = NET_BAD_REPLY;
	return NULL;
}

uint8_t *netGet(const char *host, int port, const char *path, const char *auth, size_t *len, int *status) { return netSend("GET", host, port, path, auth, NULL, len, status); }

uint8_t *netPart(const char *host, int port, const char *path, size_t want, size_t *len, int *status)
{
	partMax = want;
	uint8_t *b = netGet(host, port, path, NULL, len, status);
	partMax = 0;
	return b;
}

bool netFile(const char *host, int port, const char *path, FILE *to, size_t max, volatile int *percent, int *status)
{
	size_t len;
	fileTo = to;
	fileMax = max;
	filePercent = percent;
	uint8_t *b = netGet(host, port, path, NULL, &len, status);
	fileTo = NULL;
	free(b);
	return b && *status == 200;
}

uint8_t *netPost(const char *host, int port, const char *path, const char *body, size_t *len, int *status)
{
	harmless = true;
	uint8_t *b = netSend("POST", host, port, path, NULL, body, len, status);
	harmless = false;
	return b;
}

bool netRandom(uint8_t *out, size_t n) { return init() && !mbedtls_ctr_drbg_random(&drbg, out, n); }
