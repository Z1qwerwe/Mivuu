// gcc -Wall -g -fsanitize=address,undefined -Isource tests/edittest.c -o /tmp/ed && /tmp/ed
#include "../source/edit.c"
#include <assert.h>
#include <stdio.h>
static float one(unsigned cp) { return cp == '\r' ? 0 : 1; }
static void trip(const char *s, size_t n) // unveraendert speichern gibt dieselben Bytes
{
	Edit e = { 0 };
	size_t m;
	assert(edLoad(&e, s, n) == ED_OK && !edDirty(&e));
	char *b = edBytes(&e, &m);
	assert(m == n && !memcmp(b, s, n));
	free(b);
	edFree(&e);
}
#define TRIP(s) trip(s, sizeof s - 1)
int main(void)
{
	static Edit e;
	int a, b, next;
	size_t n;
	TRIP(""); TRIP("a"); TRIP("a\nb\n"); TRIP("a\r\nb\r\n"); TRIP("a\r\nb\nc\r\n"); TRIP("\xEF\xBB\xBFhé\r\n"); TRIP("caf\xE9 \x80\n"); TRIP("\r\r\n"); TRIP("é€😀");
	assert(edLoad(&e, "a\0b", 3) == ED_BINARY && edLoad(&e, "\1\2\3\4", 4) == ED_BINARY);
	char *big = calloc(1, ED_MAX + 1); memset(big, 'x', ED_MAX + 1);
	assert(edLoad(&e, big, ED_MAX + 1) == ED_BIG && edLoad(&e, big, ED_MAX) == ED_OK && !edInsert(&e, "x", true) && !edDirty(&e));
	free(big);
	// Latin-1 mit neuem Zeichen wird UTF-8
	assert(edLoad(&e, "\xE9", 1) == ED_OK && !strcmp(e.text, "é"));
	e.cur = e.len; assert(edInsert(&e, "€", true));
	char *out = edBytes(&e, &n); assert(n == 5 && !memcmp(out, "é€", 5)); free(out);
	// tippen, zusammenfassen, rueckgaengig
	assert(edLoad(&e, "", 0) == ED_OK);
	for (const char *s = "Bon jour"; *s; s++) { char t[2] = { *s }; assert(edInsert(&e, t, true)); }
	assert(!strcmp(e.text, "Bon jour") && e.steps == 2 && edDirty(&e));
	assert(edUndo(&e) && !strcmp(e.text, "Bon") && edUndo(&e) && !e.len && !edDirty(&e) && !edUndo(&e));
	assert(edRedo(&e) && edRedo(&e) && !edRedo(&e) && !strcmp(e.text, "Bon jour") && e.cur == 8);
	edSaved(&e); assert(!edDirty(&e));
	assert(edInsert(&e, "s", true) && edDirty(&e) && edUndo(&e) && !edDirty(&e)); // nach dem Speichern faengt ein neuer Schritt an
	assert(edUndo(&e) && edInsert(&e, "x", true) && edDirty(&e)); while (edUndo(&e)); assert(edDirty(&e)); // der gespeicherte Stand ist weg
	// loeschen
	assert(edLoad(&e, "aéb", 4) == ED_OK); e.cur = 3;
	assert(edErase(&e, false) && !strcmp(e.text, "ab") && e.cur == 1 && edErase(&e, true) && !strcmp(e.text, "a") && edErase(&e, false) && edErase(&e, false) && !e.len);
	while (edUndo(&e)); assert(!strcmp(e.text, "aéb"));
	e.mark = 0; e.cur = 3; assert(edInsert(&e, "Z", true) && !strcmp(e.text, "Zb") && e.mark < 0 && edUndo(&e) && !strcmp(e.text, "aéb"));
	// Umbruch
	const char *t = "eins zwei drei\n\nabcdefghijkl\n";
	const int rows[] = { 0, 5, 10, 15, 16, 24, 29 };
	assert(edLoad(&e, t, strlen(t)) == ED_OK);
	int r = 0, s = 0;
	for (;; s = next) { assert(s == rows[r++]); if (!edRowNext(&e, s, 8, one, &next)) break; }
	assert(r == 7 && s == e.len);
	for (int i = 0; i <= e.len; i++) { int k = 6; while (rows[k] > i) k--; assert(edRowStart(&e, i, 8, one) == rows[k]); assert(edRowX(&e, rows[k], i, one) == i - rows[k]); }
	for (int k = 0; k < 7; k++) assert(edRowPrev(&e, rows[k], 8, one) == (k ? rows[k - 1] : -1));
	for (int k = 0; k < 7; k++) for (int n = 0; n < 9; n++) assert(edRowsBack(&e, rows[k], n, 8, one) == rows[k > n ? k - n : 0]);
	assert(edRowAt(&e, 0, 99, 8, one) == 4 && edRowAt(&e, 0, 2.2f, 8, one) == 2 && edRowAt(&e, 15, 99, 8, one) == 15 && edRowAt(&e, 16, 99, 8, one) == 23 && edRowAt(&e, 29, 5, 8, one) == 29);
	// Zeilen, Suche, Ersetzen
	assert(edLine(&e, 0, &a) == 1 && a == 1 && edLine(&e, 18, &a) == 3 && a == 3 && edLine(&e, e.len, &a) == 4 && a == 1 && edGoto(&e, 3) == 16 && edGoto(&e, 99) == e.len);
	t = "Été, été et ete";
	assert(edLoad(&e, t, strlen(t)) == ED_OK && edFind(&e, "ÉTÉ", 0) == 0 && edFind(&e, "été", 1) == 7 && edFind(&e, "été", 8) == 0 && edFind(&e, "xyz", 0) == -1 && edFind(&e, "", 0) == -1);
	assert(edReplaceAll(&e, "été", "hiver") == 2 && !strcmp(e.text, "hiver, hiver et ete") && edUndo(&e) && !strcmp(e.text, t) && edReplaceAll(&e, "zz", "a") == 0 && edReplaceAll(&e, "e", "") == 3);
	// Zufall: am Ende fuehrt Rueckgaengig genau zum Anfang, Wiederholen genau zum Schluss
	srand(1);
	for (int round = 0; round < 300; round++) {
		assert(edLoad(&e, "Start é\n", 9) == ED_OK);
		static const char *bits[] = { "a", " ", "\n", "é", "€uro", "Zeile\nzwei ", "😀" };
		for (int i = 0; i < 150; i++) {
			e.cur = e.len ? rand() % (e.len + 1) : 0;
			while (e.cur < e.len && (e.text[e.cur] & 0xC0) == 0x80) e.cur++;
			if (rand() % 4) e.cur = i & 1 ? e.len : e.cur;
			if (rand() % 6 == 0) { e.mark = 0; }
			if (rand() % 3) edInsert(&e, bits[rand() % 7], rand() % 2); else edErase(&e, rand() % 2);
			if (rand() % 9 == 0) edUndo(&e);
			assert(strlen(e.text) == (size_t)e.len && e.cur <= e.len);
			for (int p = 0; p < e.len; p += b) assert(edChar(e.text + p, &b) != 0xFFFD);
		}
		while (edRedo(&e));
		char *end = strdup(e.text);
		while (edUndo(&e));
		assert(!strcmp(e.text, "Start é\n") && !edDirty(&e));
		while (edRedo(&e));
		assert(!strcmp(e.text, end));
		free(end);
	}
	// eine einzige riesige Zeile
	char *wide = malloc(50000);
	for (int i = 0; i < 50000; i++) wide[i] = i % 7 ? 'a' + i % 26 : ' ';
	assert(edLoad(&e, wide, 50000) == ED_OK);
	free(wide);
	int at = edRowStart(&e, 49000, 60, one), up = at;
	for (int i = 0; i < 12; i++) up = edRowPrev(&e, up, 60, one);
	assert(edRowsBack(&e, at, 12, 60, one) == up);
	// mehr Schritte als hineinpassen
	assert(edLoad(&e, "", 0) == ED_OK);
	for (int i = 0; i < ED_STEPS + 50; i++) edInsert(&e, "ab", false);
	while (edUndo(&e)); assert(e.len == 100 && edDirty(&e));
	edFree(&e);
	puts("Textuu ok");
	return 0;
}
