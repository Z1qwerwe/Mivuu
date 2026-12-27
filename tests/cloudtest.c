// gcc -Wall -g -fsanitize=address,undefined -Isource tests/cloudtest.c source/cloud.c source/json.c source/lang.c -o /tmp/ct && /tmp/ct
#include "../source/cloud.h"
#include "../source/disk.h"
#include "../source/net.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char sent[4000];
uint8_t *netPost(const char *h, int p, const char *path, const char *body, size_t *len, int *status) { strcpy(sent, body); *status = 200; return (uint8_t *)strdup("ok"); }
bool netRandom(uint8_t *out, size_t n) { memset(out, 0x5a, n); return true; }
void diskRescue(const char *p) {}
FILE *diskBegin(DiskFile *d) { return d->f = open_memstream(&d->data, &d->size); }
void diskEnd(DiskFile *d, const char *path) { fclose(d->f); FILE *f = fopen(path, "wb"); fwrite(d->data, 1, d->size, f); fclose(f); free(d->data); }
void diskText(const char *path, const char *t) { FILE *f = fopen(path, "wb"); fputs(t, f); fclose(f); }
#define MII10 "abababababababababab"
#define MII94 MII10 MII10 MII10 MII10 "ababababababab"

int main(void)
{
	Pulse p;
	Card c[CARD_NEW];
	int status;
	assert(cloudParse("<html>nein</html>", &p, c, CARD_NEW) == -1 && cloudParse("", &p, c, CARD_NEW) == -1);
	const char *reply = "pulse\t214\t900\ngame\t0004000000030800\t31\tMario Kart 7\ngame\t0004000000030801\t1\t\n"
		"card\t0123456789abcdef0123\t1700000000\tマリオ\t" MII94 "\tJP\t120\t7\t0004000000030800;600;Mario Kart 7~0004000000030801;30;B\n"
		"card\t0123456789abcdef0124\t1700000000\tOhne\t" MII94 "\t\t0\t0\t\n"
		"card\tkaputt\t1\tX\tzz\tJP\t1\t1\t\ncard\t0123456789abcdef0125\t1\n";
	assert(cloudParse(reply, &p, c, CARD_NEW) == 2);
	assert(p.online == 214 && p.today == 900 && p.count == 2 && p.game[0].players == 31 && !strcmp(p.game[0].title, "Mario Kart 7") && !p.game[1].title[0]);
	assert(!strcmp(c[0].name, "マリオ") && c[0].gameCount == 2 && c[0].games[0].minutes == 600 && c[0].games[1].id == 0x0004000000030801ULL && c[0].fresh && !c[1].gameCount);
	assert(cloudParse(reply, &p, c, 1) == 1);
	cloudParse(reply, &p, c, CARD_NEW);
	remove("/tmp/ct.txt");
	cardsLoad("/tmp/ct.txt");
	assert(cardAdd(&c[0]) && cardAdd(&c[1]) && !cardAdd(&c[0]) && cardCount == 2);
	cards[0].fresh = false;
	cardsSave();
	cardsLoad("/tmp/ct.txt");
	assert(cardCount == 2 && !strcmp(cards[1].name, "マリオ") && cards[1].fresh && !cards[0].fresh && cards[1].gameCount == 2 && !strcmp(cards[1].games[1].title, "B"));
	for (int i = 0; i < CARDS + 5; i++) { sprintf(c[0].id, "%020d", i); assert(cardAdd(&c[0])); }
	assert(cardCount == CARDS);
	cardRemove(CARDS - 1);
	assert(cardCount == CARDS - 1 && !strcmp(countryName("AT"), "Österreich") && !*countryName("XX"));
	char key[33];
	remove("/tmp/ct.key");
	assert(cloudKey("/tmp/ct.key", key) && strlen(key) == 32 && cloudKey("/tmp/ct.key", key) && key[0] == '5');
	strcpy(c[1].name, "A\"\\b");
	free(cloudPing("h", 1, key, &c[1], 0x0004000000030800ULL, "Zel\"da", c, 2, &status));
	assert(strstr(sent, "\"name\":\"A\\\"\\\\b\"") && strstr(sent, "\"now\":[\"0004000000030800\",\"Zel\\\"da\"]") && strstr(sent, "\"got\":["));
	puts(sent);
	assert(cloudSay("h", 1, key, "delete", "", &status));
	enum { W = 288, H = 128 };
	static uint8_t a[W * H], b[W * H];
	static char s[W * H * 2];
	for (int t = 0; t < 400; t++) { // vom leeren Blatt bis zum Rauschen
		for (int i = 0; i < W * H; i++) a[i] = t < 2 ? t : rand() % 400 < t ? rand() % INKS : i ? a[i - 1] : 0;
		assert(inkPack(a, W, H, s, sizeof s) && inkUnpack(s, b, W, H) && !memcmp(a, b, sizeof a));
		if (t == 399) assert(!inkPack(a, W, H, s, 500));
		for (int k = 0; k < 20; k++) { s[rand() % strlen(s)] = "Az_9<"[rand() % 5]; inkUnpack(s, b, W, H); } // kaputtes darf nur abgelehnt werden
	}
	free(cards);
	puts("ok");
}
