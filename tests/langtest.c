// gcc -Wall -Itests -Isource tests/langtest.c -o /tmp/ln && /tmp/ln
#include "../source/lang.c"
#include <assert.h>
static void specs(const char *s, char *out) { for (; *s; s++) if (*s == '%') { do *out++ = *s++; while (*s && !strchr("%dsuXcf", *s)); *out++ = *s; } *out = 0; }
int main(void)
{
	char a[200], b[200], t[96];
	for (int i = 0; i < WORDS; i++) {
		const char *de = words[i].in[LANG_DE];
		assert(!i || strcmp(words[i - 1].in[LANG_DE], de) < 0);
		for (int l = 1; l < LANGS; l++) {
			specs(de, a); specs(words[i].in[l], b);
			if (strcmp(a, b)) { printf("Platzhalter: %s\n", de); return 1; }
		}
		assert(!strstr(words[i].in[LANG_EN], "ä") && !strstr(words[i].in[LANG_EN], "ü") && !strstr(words[i].in[LANG_EN], "ß"));
	}
	assert(!strcmp(T("Neu"), "Neu"));
	for (language = 1; language < LANGS; language++) for (int i = 0; i < WORDS; i++) assert(T(words[i].in[LANG_DE]) == words[i].in[language]);
	language = LANG_FR;
	assert(!strcmp(T("Zelda"), "Zelda") && langIs("Dossier", "Ordner") && langIs("Picture", "Bild") && !langIs("Zelda", "Bild"));
	// Was in Kacheln steht, muss jeden Wechsel ueberstehen
	static const char *kept[] = { "Ordner", "Bild", "Freundesliste", "Mitteilungen", "Internetbrowser", "Keine Spielkarte", "Steck einfach ein Spiel ein", "Karte nicht lesbar", "Nimm sie heraus und steck sie neu ein", "System", "Wird angezeigt", "Eigenes Bild (avatar.png)" };
	for (int k = 0; k < (int)(sizeof kept / sizeof *kept); k++) for (int from = 0; from < LANGS; from++) for (int to = 0; to < LANGS; to++) {
		language = from; snprintf(t, sizeof t, "%s", T(kept[k]));
		language = to; langSwap(t, sizeof t);
		if (strcmp(t, T(kept[k]))) { printf("Wechsel %d-%d: %s wird %s\n", from, to, kept[k], t); return 1; }
	}
	// eigene Texte
	FILE *f = fopen("/tmp/lang.txt", "w");
	fputs("\xEF\xBB\xBF# Kommentar\nfr\tOrdner\tClasseur\r\nde\tNeu\tFrisch\nfr\tZeile %d, Spalte %d\tL%d C%d\nen\tZeile %d, Spalte %d\t%s!\nfr\tNeu\t100 %\nfr\tBild\t\nxx\tNeu\tx\nfr\tgibt es nicht\tx\nfr\tkaputt\nfr\tKopieren\tDupliquer", f);
	fclose(f);
	assert(langLoad("/tmp/fehlt.txt") == 0 && langLoad("/tmp/lang.txt") == 5);
	language = LANG_FR;
	assert(!strcmp(T("Ordner"), "Classeur") && !strcmp(T("Zeile %d, Spalte %d"), "L%d C%d") && !strcmp(T("Neu"), "Nouveau") && !*T("Bild") && !strcmp(T("Kopieren"), "Dupliquer"));
	strcpy(t, "Dossier"); langSwap(t, sizeof t); assert(!strcmp(t, "Classeur") && langIs("Classeur", "Ordner") && !langIs("", "Bild"));
	*t = 0; language = LANG_EN; langSwap(t, sizeof t); assert(!*t && !strcmp(T("Zeile %d, Spalte %d"), "Line %d, column %d"));
	language = LANG_DE; assert(!strcmp(T("Neu"), "Frisch"));
	printf("%d Texte ok\n", WORDS);
	return 0;
}
