#include "edit.h"
#include <stdlib.h>
#include <string.h>

unsigned edChar(const char *s, int *len) // ungueltige Bytes zaehlen einzeln
{
	const unsigned char *p = (const unsigned char *)s;
	int n = p[0] < 0x80 ? 1 : p[0] >= 0xC2 && p[0] < 0xE0 ? 2 : p[0] >= 0xE0 && p[0] < 0xF0 ? 3 : p[0] >= 0xF0 && p[0] < 0xF5 ? 4 : 0;
	unsigned cp = n < 2 ? p[0] : p[0] & (0x7F >> n);
	for (int i = 1; i < n; i++) {
		if ((p[i] & 0xC0) != 0x80) { n = 0; break; }
		cp = cp << 6 | (p[i] & 0x3F);
	}
	if (n == 3 && (cp < 0x800 || (cp >= 0xD800 && cp < 0xE000))) n = 0;
	if (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) n = 0;
	if (len) *len = n ? n : 1;
	return n ? cp : 0xFFFD;
}

int edPut(unsigned cp, char *to)
{
	if (cp < 0x80) { to[0] = cp; return 1; }
	if (cp < 0x800) { to[0] = 0xC0 | cp >> 6; to[1] = 0x80 | (cp & 0x3F); return 2; }
	if (cp < 0x10000) { to[0] = 0xE0 | cp >> 12; to[1] = 0x80 | (cp >> 6 & 0x3F); to[2] = 0x80 | (cp & 0x3F); return 3; }
	to[0] = 0xF0 | cp >> 18; to[1] = 0x80 | (cp >> 12 & 0x3F); to[2] = 0x80 | (cp >> 6 & 0x3F); to[3] = 0x80 | (cp & 0x3F);
	return 4;
}

unsigned edUpper(unsigned cp)
{
	if (cp >= 'a' && cp <= 'z') return cp - 32;
	if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
	return cp == 0x153 ? 0x152 : cp == 0xFF ? 0x178 : cp;
}

static bool room(Edit *e, int len)
{
	if (len < e->cap) return true;
	const int cap = len + len / 4 + 1024;
	char *p = realloc(e->text, cap);
	if (!p) return false;
	e->text = p;
	e->cap = cap;
	return true;
}

static void drop(EdStep *s) { free(s->del); free(s->ins); memset(s, 0, sizeof *s); }

void edFree(Edit *e)
{
	for (int i = 0; i < e->steps; i++) drop(&e->step[i]);
	free(e->text);
	memset(e, 0, sizeof *e);
	e->mark = -1;
}

EdResult edLoad(Edit *e, const char *data, size_t n)
{
	edFree(e);
	if (n > ED_MAX) return ED_BIG;
	if (n >= 3 && !memcmp(data, "\xEF\xBB\xBF", 3)) { e->bom = true; data += 3; n -= 3; }
	if (n && memchr(data, 0, n)) return ED_BINARY; // auch UTF-16
	int bad = 0, odd = 0, lines = 0, pairs = 0;
	char *copy = malloc(n + 4); // edChar darf bis zu drei Bytes weiter schauen
	if (!copy || !room(e, n * 2 + 1)) { free(copy); edFree(e); return ED_MEMORY; }
	memcpy(copy, data, n);
	memset(copy + n, 0, 4);
	for (size_t i = 0; i < n; ) {
		int k;
		const unsigned char c = copy[i];
		if (edChar(copy + i, &k) == 0xFFFD && k == 1) bad++;
		if (c < 32 && c != '\n' && c != '\r' && c != '\t' && c != '\f' && c != 27) odd++;
		if (c == '\n') { lines++; pairs += i && copy[i - 1] == '\r'; }
		i += k;
	}
	if (odd > (int)n / 50) { free(copy); edFree(e); return ED_BINARY; }
	e->latin = bad;
	e->crlf = lines && lines == pairs; // gemischte Dateien bleiben Byte fuer Byte, wie sie sind
	for (size_t i = 0; i < n; i++) {
		if (e->crlf && copy[i] == '\r' && copy[i + 1] == '\n') continue;
		if (e->latin) e->len += edPut((unsigned char)copy[i], e->text + e->len);
		else e->text[e->len++] = copy[i];
	}
	e->text[e->len] = 0;
	free(copy);
	return ED_OK;
}

char *edBytes(const Edit *e, size_t *n)
{
	int lines = 0;
	bool latin = e->latin;
	for (int i = 0, k; i < e->len; i += k) {
		if (edChar(e->text + i, &k) > 0xFF) latin = false; // passt nicht mehr hinein, dann eben UTF-8
		lines += e->text[i] == '\n';
	}
	char *out = malloc(e->len + lines + 4);
	if (!out) return NULL;
	*n = 0;
	if (e->bom) { memcpy(out, "\xEF\xBB\xBF", 3); *n = 3; }
	for (int i = 0, k; i < e->len; i += k) {
		const unsigned cp = edChar(e->text + i, &k);
		if (cp == '\n' && e->crlf) out[(*n)++] = '\r';
		if (latin) out[(*n)++] = cp;
		else { memcpy(out + *n, e->text + i, k); *n += k; }
	}
	return out;
}

bool edDirty(const Edit *e) { return e->text && e->now != e->saved; }
void edSaved(Edit *e) { e->saved = e->now; }

int edPrev(const Edit *e, int i)
{
	if (i <= 0) return 0;
	do i--; while (i > 0 && (e->text[i] & 0xC0) == 0x80);
	return i;
}

int edNext(const Edit *e, int i)
{
	if (i >= e->len) return e->len;
	do i++; while (i < e->len && (e->text[i] & 0xC0) == 0x80);
	return i;
}

static bool swap(Edit *e, int at, int del, const char *ins, int n)
{
	if (!room(e, e->len - del + n + 1)) return false;
	memmove(e->text + at + n, e->text + at + del, e->len - at - del + 1);
	if (n) memcpy(e->text + at, ins, n);
	e->len += n - del;
	return true;
}

static char *copyOf(const char *s, int n)
{
	char *p = malloc(n + 1);
	if (p) { if (n) memcpy(p, s, n); p[n] = 0; }
	return p;
}

static void oldest(Edit *e) // aeltesten Schritt vergessen
{
	drop(&e->step[0]);
	memmove(&e->step[0], &e->step[1], (e->steps - 1) * sizeof *e->step);
	memset(&e->step[--e->steps], 0, sizeof *e->step);
	e->now--;
	e->saved = e->saved > 0 ? e->saved - 1 : -1;
}

static bool grow(char **s, int *len, const char *add, int n, bool front)
{
	char *p = realloc(*s, *len + n + 1);
	if (!p) return false;
	if (front) { memmove(p + n, p, *len); memcpy(p, add, n); } else memcpy(p + *len, add, n);
	*len += n;
	p[*len] = 0;
	*s = p;
	return true;
}

bool edReplace(Edit *e, int at, int del, const char *ins, int n, bool typed)
{
	if (!del && !n) return true;
	if (!e->text || e->len - del + n > ED_MAX || !room(e, e->len - del + n + 1)) return false;
	EdStep *last = e->now ? &e->step[e->now - 1] : NULL;
	bool joined = false;
	if (typed && last && last->typed && e->now == e->steps && e->now != e->saved) { // Getipptes zusammenfassen, bis zum Wortende
		if (!del && last->insLen && at == last->at + last->insLen && last->insLen < 60 && ins[0] != '\n' && !(ins[0] == ' ' && last->ins[last->insLen - 1] != ' ')) joined = grow(&last->ins, &last->insLen, ins, n, false);
		else if (!n && !last->insLen && last->delLen < 60 && at + del == last->at) { if ((joined = grow(&last->del, &last->delLen, e->text + at, del, true))) last->at = at; }
	}
	if (!joined) {
		EdStep s = { at, del, n, copyOf(e->text + at, del), copyOf(ins, n), typed };
		if (!s.del || !s.ins) { drop(&s); return false; }
		while (e->steps > e->now) drop(&e->step[--e->steps]); // was rueckgaengig gemacht war, ist jetzt weg
		if (e->saved > e->now) e->saved = -1;
		size_t held = del + n;
		for (int i = 0; i < e->steps; i++) held += e->step[i].delLen + e->step[i].insLen;
		while (e->steps && (e->steps == ED_STEPS || held > ED_KEEP)) { held -= e->step[0].delLen + e->step[0].insLen; oldest(e); }
		e->step[e->steps++] = s;
		e->now = e->steps;
	}
	swap(e, at, del, ins, n); // der Platz ist oben schon gesichert
	e->cur = at + n;
	e->mark = -1;
	return true;
}

bool edRange(const Edit *e, int *from, int *to)
{
	if (e->mark < 0 || e->mark == e->cur) return false;
	*from = e->mark < e->cur ? e->mark : e->cur;
	*to = e->mark < e->cur ? e->cur : e->mark;
	return true;
}

bool edInsert(Edit *e, const char *s, bool typed)
{
	int a = e->cur, b = e->cur;
	edRange(e, &a, &b);
	return edReplace(e, a, b - a, s, strlen(s), typed && a == b);
}

bool edErase(Edit *e, bool forward)
{
	int a, b;
	if (edRange(e, &a, &b)) return edReplace(e, a, b - a, "", 0, false);
	a = forward ? e->cur : edPrev(e, e->cur);
	b = forward ? edNext(e, e->cur) : e->cur;
	return edReplace(e, a, b - a, "", 0, !forward);
}

bool edUndo(Edit *e)
{
	if (!e->now) return false;
	const EdStep *s = &e->step[e->now - 1];
	if (!swap(e, s->at, s->insLen, s->del, s->delLen)) return false;
	e->now--;
	e->cur = s->at + s->delLen;
	e->mark = -1;
	return true;
}

bool edRedo(Edit *e)
{
	if (e->now == e->steps) return false;
	const EdStep *s = &e->step[e->now];
	if (!swap(e, s->at, s->delLen, s->ins, s->insLen)) return false;
	e->now++;
	e->cur = s->at + s->insLen;
	e->mark = -1;
	return true;
}

// ---------------------------------------------------------------- Bildschirmzeilen
static int rowEnd(const Edit *e, int from, float max, EdWidth w)
{
	float x = 0;
	int space = -1;
	for (int i = from, k; i < e->len; i += k) {
		const unsigned cp = edChar(e->text + i, &k);
		if (cp == '\n') return i + 1;
		x += w(cp);
		if (cp == ' ') { space = i + 1; continue; } // Leerzeichen duerfen ueber den Rand haengen
		if (x > max && i > from) return space > from ? space : i;
	}
	return e->len;
}

bool edRowNext(const Edit *e, int from, float max, EdWidth w, int *next)
{
	const int n = rowEnd(e, from, max, w);
	if (n == e->len && (n == from || e->text[n - 1] != '\n')) return false;
	*next = n;
	return true;
}

int edRowStart(const Edit *e, int at, float max, EdWidth w)
{
	int s = at, n;
	while (s > 0 && e->text[s - 1] != '\n') s--;
	while (edRowNext(e, s, max, w, &n) && n <= at) s = n;
	return s;
}

int edRowPrev(const Edit *e, int from, float max, EdWidth w) { return from > 0 ? edRowStart(e, edPrev(e, from), max, w) : -1; }

int edRowsBack(const Edit *e, int from, int n, float max, EdWidth w) // jede Zeile nur einmal messen, auch wenn sie sehr lang ist
{
	while (n > 0 && from > 0) {
		int ring[ED_BACK], count = 0, s = from, next;
		while (s > 0 && e->text[s - 1] != '\n') s--;
		const int start = s;
		while (s < from) { ring[count++ % ED_BACK] = s; if (!edRowNext(e, s, max, w, &next)) break; s = next; }
		if (count >= n) return ring[(count - n) % ED_BACK];
		n -= count;
		if (!start) return 0;
		from = edRowStart(e, start - 1, max, w);
		n--;
	}
	return from;
}

float edRowX(const Edit *e, int from, int to, EdWidth w)
{
	float x = 0;
	for (int i = from, k; i < to; i += k) x += w(edChar(e->text + i, &k));
	return x;
}

int edRowAt(const Edit *e, int from, float x, float max, EdWidth w)
{
	int next, i = from;
	const bool more = edRowNext(e, from, max, w, &next);
	const int end = more ? edPrev(e, next) : e->len; // der Umbruch selbst gehoert zur Zeile, dahinter beginnt die naechste
	for (float at = 0; i < end; ) {
		int k;
		const float c = w(edChar(e->text + i, &k));
		if (at + c / 2 > x) break;
		at += c;
		i += k;
	}
	return i;
}

int edLine(const Edit *e, int at, int *col)
{
	int line = 1, start = 0;
	for (const char *p = e->text, *q; (q = memchr(p, '\n', e->text + at - p)); p = q + 1) { line++; start = q + 1 - e->text; }
	if (col) { *col = 1; for (int i = start; i < at; i = edNext(e, i)) ++*col; }
	return line;
}

int edGoto(const Edit *e, int line)
{
	int at = 0;
	while (--line > 0) {
		const char *q = memchr(e->text + at, '\n', e->len - at);
		if (!q) break;
		at = q + 1 - e->text;
	}
	return at;
}

static int same(const Edit *e, int at, const char *what) // Laenge des Treffers in Bytes, 0: keiner
{
	int i = at;
	while (*what) {
		int a, b;
		if (i >= e->len || edUpper(edChar(e->text + i, &a)) != edUpper(edChar(what, &b))) return 0;
		i += a;
		what += b;
	}
	return i - at;
}

int edFind(const Edit *e, const char *what, int from)
{
	if (!*what) return -1;
	for (int i = from; i < e->len; i = edNext(e, i)) if (same(e, i, what)) return i;
	for (int i = 0; i < from && i < e->len; i = edNext(e, i)) if (same(e, i, what)) return i;
	return -1;
}

int edReplaceAll(Edit *e, const char *what, const char *with)
{
	const int n = strlen(with);
	int count = 0, first = -1, end = 0;
	long size = 0;
	if (!*what) return 0;
	for (int i = 0, k; i < e->len; ) { // erst messen
		if (!(k = same(e, i, what))) { i = edNext(e, i); continue; }
		if (first < 0) first = i;
		size += n - k;
		count++;
		end = i += k;
	}
	if (!count) return 0;
	size += end - first;
	if (e->len - (end - first) + size > ED_MAX) return -1;
	char *out = malloc(size + 1);
	if (!out) return -1;
	int to = 0;
	for (int i = first, k; i < end; ) {
		if ((k = same(e, i, what))) { memcpy(out + to, with, n); to += n; i += k; }
		else { const int next = edNext(e, i); memcpy(out + to, e->text + i, next - i); to += next - i; i = next; }
	}
	const bool ok = edReplace(e, first, end - first, out, to, false);
	free(out);
	return ok ? count : -1;
}
