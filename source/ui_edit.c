// Textuu: Textdateien auf der SD-Karte bearbeiten. Teil von main.c (wird dort eingebunden), der Text selbst steckt in edit.c.
#define TEXTS ROOT "/texts"
#define ED_FILES 500
#define ED_SHOWN 5
#define ED_X 14                    // Blatt auf dem oberen Bildschirm
#define ED_W 372.0f
#define ED_TOP 28
#define ED_ROWS 16                 // so viele passen hoechstens untereinander
typedef enum { ES_FILES, ES_TEXT, ES_MENU, ES_ASK } EdScreen; // Dateien; Tastatur; Menue; vor dem Schliessen fragen
static Edit ed;
static struct {
	EdScreen at;
	char dir[256], path[384];
	struct { char *name; bool dir; } file[ED_FILES];
	int n, sel, first, sure;       // sure: hier wurde schon einmal auf Loeschen gedrueckt
	bool full;                     // nicht alle Dateien passen in die Liste
	long size;                     // der gewaehlten Datei, -1: noch nicht nachgesehen
	int top, row[ED_ROWS + 1], rows, line, col; // sichtbare Bildschirmzeilen; row[rows]: Ende der letzten
	bool more;                     // darunter geht es weiter
	float goal;                    // hoch und runter behaelt diese Spalte, < 0: neu merken
	u32 moved, pressed;
	bool big;
	int layer, shift, key, held, item; // Tastatur: Ebene, Umschalten (2: fest), gedrueckte Taste, wie lange; item: Zeile im Menue
	int rowsAt;                    // Navigation: wie lange die Richtung schon gehalten wird
	char find[64];
	char *clip;
} tx = { .key = -1, .sure = -1, .goal = -1, .item = -1 };

#define ED_SIZE (tx.big ? NORMAL : SMALL)
#define ED_LINE (tx.big ? 17 : 14)
#define ED_FIT (tx.big ? 12 : 14)

// ---------------------------------------------------------------- Schrift: Breiten einzeln, weil der Cursor genau sitzen muss
static float edWidthOf(unsigned cp, int size, bool *own)
{
	static const float systemScale[3] = { 0.45f, 0.58f, 1.1f };
	static struct { float w; bool own; } known[3][256];
	if (cp == '\t') return 4 * edWidthOf(' ', size, own);
	if (cp < 32) { if (own) *own = true; return 0; }
	if (cp < 256 && known[size][cp].w) { if (own) *own = known[size][cp].own; return known[size][cp].w; }
	C2D_Font f = fonts[size];
	int g = f ? C2D_FontGlyphIndexFromCodePoint(f, cp) : 0;
	const bool mine = f && (cp == '?' || cp == ' ' || g != C2D_FontGlyphIndexFromCodePoint(f, 0xFFFF));
	if (!mine) { f = NULL; g = C2D_FontGlyphIndexFromCodePoint(NULL, cp); }
	const charWidthInfo_s *c = C2D_FontGetCharWidthInfo(f, g);
	const float w = mine ? c->charWidth : c->charWidth * 30.0f / C2D_FontGetInfo(NULL)->tglp->cellHeight * systemScale[size];
	if (cp < 256) { known[size][cp].w = w; known[size][cp].own = mine; }
	if (own) *own = mine;
	return w;
}
static float edWidth(unsigned cp) { return edWidthOf(cp, ED_SIZE, NULL); }

static float edDraw(const char *s, int n, float x, float cy, int size, u32 color) // ohne Kuerzen und ohne Zwischenspeicher
{
	static const float systemScale[3] = { 0.45f, 0.58f, 1.1f };
	char run[164];
	const float from = x;
	for (int i = 0; i < n; ) {
		int k, len = 0;
		bool own = true, first = true;
		const float start = x;
		while (i < n && len < 150) {
			bool mine;
			const unsigned cp = edChar(s + i, &k);
			const float w = edWidthOf(cp, size, &mine);
			if (!first && mine != own) break;
			own = mine;
			first = false;
			if (cp == '\t') { memcpy(run + len, "    ", 4); len += 4; }
			else if (cp >= 32) { memcpy(run + len, s + i, k); len += k; }
			x += w;
			i += k;
		}
		run[len] = 0;
		if (!run[strspn(run, " ")]) continue;
		C2D_Text t;
		C2D_Font f = own ? fonts[size] : NULL;
		const float z = own ? C2D_FontGetInfo(f)->tglp->cellHeight / 30.0f : systemScale[size];
		float w, h;
		C2D_TextFontParse(&t, f, textBuf, run);
		C2D_TextOptimize(&t);
		C2D_TextGetDimensions(&t, z, z, &w, &h);
		C2D_DrawText(&t, C2D_WithColor, roundf(start), roundf(cy - h / 2), 0, z, z, color);
	}
	return x - from;
}
static void edLabel(const char *s, float cx, float cy, int size, u32 color)
{
	const int n = strlen(s);
	float w = 0;
	for (int i = 0, k; i < n; i += k) w += edWidthOf(edChar(s + i, &k), size, NULL);
	edDraw(s, n, cx - w / 2, cy, size, color);
}

// ---------------------------------------------------------------- Dateien
static bool edIsText(const char *name) // nur solche duerfen hier umbenannt und geloescht werden
{
	static const char *ends[] = { "txt", "md", "ini", "cfg", "conf", "json", "xml", "csv", "log", "lua", "py", "js", "html", "htm", "css", "yml", "yaml", "toml", "c", "h", "cpp", "sh", "bat", "srt", "nfo", "lst", "gm9", "neu" };
	const char *dot = strrchr(name, '.');
	for (int i = 0; dot && i < (int)(sizeof ends / sizeof *ends); i++) if (!strcasecmp(dot + 1, ends[i])) return true;
	return false;
}

static int edByName(const void *a, const void *b)
{
	const __typeof__(tx.file[0]) *x = a, *y = b;
	if (x->dir != y->dir) return x->dir ? -1 : 1;
	return strcasecmp(x->name, y->name);
}

static bool edRoot(void) { return !strcmp(tx.dir, "sdmc:"); }
static void edName(char *out, size_t cap, const char *name) { snprintf(out, cap, "%s/%s", tx.dir, name); }

static void edList(const char *want) // Ordner lesen und diese Datei waehlen
{
	for (int i = 0; i < tx.n; i++) free(tx.file[i].name);
	tx.n = tx.sel = tx.first = 0;
	tx.full = false;
	tx.sure = -1;
	tx.size = -1;
	char path[260];
	snprintf(path, sizeof path, "%s/", tx.dir); // "sdmc:" allein ist kein Ordner
	DIR *d = opendir(path);
	if (!d && !edRoot()) { strcpy(tx.dir, "sdmc:"); d = opendir("sdmc:/"); }
	for (struct dirent *e; d && (e = readdir(d)); ) {
		if (e->d_name[0] == '.' && (!e->d_name[1] || e->d_name[1] == '.')) continue;
		if (tx.n == ED_FILES) { tx.full = true; break; }
		if (!(tx.file[tx.n].name = strdup(e->d_name))) break;
		tx.file[tx.n++].dir = e->d_type == DT_DIR;
	}
	if (d) closedir(d);
	qsort(tx.file, tx.n, sizeof *tx.file, edByName);
	if (tx.n && !edRoot()) tx.sel = 1; // gleich auf etwas Eigenes statt auf den uebergeordneten Ordner
	for (int i = 0; want && i < tx.n; i++) if (!strcasecmp(tx.file[i].name, want)) tx.sel = i + !edRoot();
	hoverTime = 0;
}
// Zeile 0 ist ausser ganz oben immer der uebergeordnete Ordner
static int edRowsAll(void) { return tx.n + !edRoot(); }
static int edIndex(int row) { return row - !edRoot(); } // -1: uebergeordneter Ordner

static void edUp(void)
{
	char was[256];
	char *slash = strrchr(tx.dir, '/');
	if (!slash) return;
	snprintf(was, sizeof was, "%s", slash + 1);
	*slash = 0;
	edList(was);
}

static void openEdit(void)
{
	mode = MODE_EDIT;
	hoverTime = 0;
	audioStopHover();
	if (tx.at != ES_FILES) return;
	if (!tx.dir[0]) { mkdir(TEXTS, 0777); strcpy(tx.dir, TEXTS); }
	diskFlush(); // eigene Dateien koennten noch unterwegs sein
	edList(NULL);
}

static bool edNameOk(char *name) // Zeichen, die auf der SD-Karte nicht gehen, fallen weg
{
	char *to = name;
	for (const char *p = name; *p; p++) if ((u8)*p >= 32 && !strchr("\\/:*?\"<>|", *p)) *to++ = *p;
	while (to > name && (to[-1] == ' ' || to[-1] == '.')) to--;
	*to = 0;
	while (*name == ' ') memmove(name, name + 1, strlen(name));
	return name[0];
}

static bool edAsk(char *name, size_t cap, char *path, size_t pathCap) // Dateiname fuer etwas Neues
{
	if (!keyboard(T("Name der Datei"), name, cap)) return false;
	if (!edNameOk(name)) { say(T("Dieser Name geht leider nicht")); return false; }
	if (!strchr(name, '.') && strlen(name) + 4 < cap) strcat(name, ".txt");
	if (strlen(tx.dir) + strlen(name) + 6 > 250) { say(T("Der Name ist zu lang")); return false; }
	edName(path, pathCap, name);
	struct stat s;
	if (!stat(path, &s)) { say(T("Den Namen gibt es hier schon")); return false; }
	return true;
}

static bool edWrite(const char *path) // erst daneben schreiben, dann tauschen: geht etwas schief, bleibt das Alte
{
	char tmp[400];
	size_t n;
	char *data = edBytes(&ed, &n);
	if (!data) return false;
	snprintf(tmp, sizeof tmp, "%s.neu", path);
	FILE *f = fopen(tmp, "wb");
	if (f) setvbuf(f, NULL, _IONBF, 0);
	bool ok = f && (!n || fwrite(data, 1, n, f) == n);
	if (f && fclose(f)) ok = false;
	free(data);
	if (!ok) { remove(tmp); return false; }
	remove(path);
	return !rename(tmp, path);
}

static void edLook(void); // sichtbare Zeilen neu bestimmen
static bool edSave(void)
{
	if (!edWrite(tx.path)) { say(T("Speichern klappt nicht, SD-Karte voll?")); return false; }
	edSaved(&ed);
	say(T("Gespeichert!"));
	audioTick(true);
	return true;
}

static void edStart(void)
{
	tx.at = ES_TEXT;
	tx.top = 0;
	tx.goal = -1;
	tx.layer = tx.shift = 0;
	tx.key = -1;
	hoverTime = 0;
	edLook();
}

static void edOpen(int i)
{
	char path[384];
	struct stat s;
	edName(path, sizeof path, tx.file[i].name);
	if (tx.file[i].dir) {
		if (strlen(path) > 200) { say(T("Der Name ist zu lang")); return; }
		strcpy(tx.dir, path);
		edList(NULL);
		audioTick(true);
		return;
	}
	EdResult r = ED_MEMORY;
	char *data = NULL;
	FILE *f = stat(path, &s) ? NULL : fopen(path, "rb");
	if (!f) { say(T("Die Datei lässt sich nicht öffnen")); return; }
	if (s.st_size > ED_MAX) r = ED_BIG;
	else if ((data = malloc(s.st_size + 1))) {
		const size_t n = fread(data, 1, s.st_size, f);
		if (n != (size_t)s.st_size) { fclose(f); free(data); say(T("Die Datei lässt sich nicht öffnen")); return; } // sonst ginge beim Speichern der Rest verloren
		r = edLoad(&ed, data, n);
	}
	fclose(f);
	free(data);
	if (r != ED_OK) { edFree(&ed); say(r == ED_BIG ? T("Datei ist zu groß") : r == ED_BINARY ? T("Das ist keine Textdatei") : T("Zu wenig Speicher")); return; }
	strcpy(tx.path, path);
	edStart();
	audioTick(true);
}

static void edNew(void)
{
	char name[100] = "", path[384];
	if (!edAsk(name, sizeof name, path, sizeof path)) return;
	FILE *f = fopen(path, "wb");
	if (!f || fclose(f)) { say(T("Speichern klappt nicht, SD-Karte voll?")); return; }
	edList(name);
	if (edLoad(&ed, "", 0) != ED_OK) { say(T("Zu wenig Speicher")); return; }
	strcpy(tx.path, path);
	edStart();
	audioTick(true);
}

static void edSaveAs(void)
{
	char name[100], path[384];
	snprintf(name, sizeof name, "%s", strrchr(tx.path, '/') + 1);
	if (!edAsk(name, sizeof name, path, sizeof path)) return;
	char was[384];
	strcpy(was, tx.path);
	strcpy(tx.path, path);
	if (!edSave()) strcpy(tx.path, was);
}

static void edRename(int i)
{
	char name[100], from[384], to[384];
	if (!edIsText(tx.file[i].name) || tx.file[i].dir) { say(T("Geht nur bei Textdateien")); return; }
	snprintf(name, sizeof name, "%s", tx.file[i].name);
	edName(from, sizeof from, tx.file[i].name);
	if (!edAsk(name, sizeof name, to, sizeof to)) return;
	if (rename(from, to)) { say(T("Hat nicht geklappt")); return; }
	edList(name);
	audioTick(true);
}

static void edDelete(int i)
{
	char path[384];
	if (!edIsText(tx.file[i].name) || tx.file[i].dir) { say(T("Geht nur bei Textdateien")); return; }
	if (tx.sure != tx.sel) { tx.sure = tx.sel; audioTick(false); return; }
	const int was = tx.sel;
	edName(path, sizeof path, tx.file[i].name);
	if (remove(path)) { say(T("Hat nicht geklappt")); return; }
	edList(NULL);
	tx.sel = was < edRowsAll() ? was : was - 1;
	audioTick(false);
}

static void edClose(void) // zurueck zur Liste
{
	const char *name = strrchr(tx.path, '/') + 1;
	tx.at = ES_FILES;
	edFree(&ed);
	edList(name);
	audioTick(false);
}

static void edQuit(void) // Mivuu wird beendet: Ungespeichertes daneben ablegen, das Original bleibt
{
	if (tx.at != ES_FILES && edDirty(&ed)) edWrite(TEXTS "/recovery.txt");
}

// ---------------------------------------------------------------- Cursor und Ausschnitt
static void edLook(void)
{
	const int home = edRowStart(&ed, ed.cur, ED_W - 12, edWidth);
	if (home < tx.top || tx.top > ed.len) tx.top = home;
	tx.top = edRowStart(&ed, tx.top, ED_W - 12, edWidth);
	for (int pass = 0; pass < 2; pass++) {
		bool seen = false;
		int s = tx.top;
		tx.rows = 0;
		for (;;) {
			int next;
			tx.row[tx.rows++] = s;
			seen |= s == home;
			tx.more = edRowNext(&ed, s, ED_W - 12, edWidth, &next);
			s = tx.row[tx.rows] = tx.more ? next : ed.len;
			if (!tx.more || tx.rows == ED_FIT) break;
		}
		if (seen) break;
		tx.top = edRowsBack(&ed, home, ED_FIT - 1, ED_W - 12, edWidth); // zu weit unten: die Zeile mit dem Cursor wird die letzte
	}
	tx.line = edLine(&ed, ed.cur, &tx.col);
	tx.moved = frame;
}

static void edMove(int to, bool mark)
{
	if (mark && ed.mark < 0) ed.mark = ed.cur;
	else if (!mark) ed.mark = -1;
	ed.cur = to;
	edLook();
}

static void edStep1(int dx, int dy, bool mark, bool far) // far: Zeilenanfang, Zeilenende, ganze Seite
{
	const float max = ED_W - 12;
	int a, b, row = edRowStart(&ed, ed.cur, max, edWidth), next;
	if (dx) {
		tx.goal = -1;
		if (far) edMove(dx < 0 ? row : edRowAt(&ed, row, 1e6f, max, edWidth), mark);
		else if (!mark && edRange(&ed, &a, &b)) edMove(dx < 0 ? a : b, false);
		else edMove(dx < 0 ? edPrev(&ed, ed.cur) : edNext(&ed, ed.cur), mark);
		return;
	}
	if (tx.goal < 0) tx.goal = edRowX(&ed, row, ed.cur, edWidth);
	if (dy < 0) {
		if (!row) { edMove(0, mark); return; }
		row = edRowsBack(&ed, row, far ? ED_FIT - 1 : 1, max, edWidth);
	} else for (int i = 0; i < (far ? ED_FIT - 1 : 1); i++) {
		if (!edRowNext(&ed, row, max, edWidth, &next)) { if (!i) { edMove(ed.len, mark); return; } break; }
		row = next;
	}
	edMove(edRowAt(&ed, row, tx.goal, max, edWidth), mark);
}

static void edDone(bool ok) // nach jeder Aenderung
{
	if (!ok) say(T("Der Text ist zu lang"));
	tx.goal = -1;
	edLook();
}

static bool edCopy(void)
{
	int a, b;
	if (!edRange(&ed, &a, &b)) { say(T("Erst Text auswählen: L halten")); return false; }
	char *p = malloc(b - a + 1);
	if (!p) { say(T("Zu wenig Speicher")); return false; }
	memcpy(p, ed.text + a, b - a);
	p[b - a] = 0;
	free(tx.clip);
	tx.clip = p;
	return true;
}

static void edSeek(bool ask)
{
	if ((ask || !tx.find[0]) && !keyboard(T("Suchen"), tx.find, sizeof tx.find)) return;
	const int at = edFind(&ed, tx.find, ask ? ed.cur : edNext(&ed, ed.mark >= 0 && ed.mark < ed.cur ? ed.mark : ed.cur));
	if (at < 0) { say(T("Nichts gefunden")); return; }
	ed.mark = at;
	ed.cur = at;
	for (const char *p = tx.find; *p; p++) if ((*p & 0xC0) != 0x80) ed.cur = edNext(&ed, ed.cur);
	tx.goal = -1;
	edLook();
}

static void edSwapAll(void)
{
	char with[64] = "", msg[80];
	if (!keyboard(T("Suchen"), tx.find, sizeof tx.find)) return;
	SwkbdState kb; // hier darf das Feld leer bleiben
	swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 60);
	swkbdSetHintText(&kb, T("Ersetzen durch"));
	if (swkbdInputText(&kb, with, sizeof with) != SWKBD_BUTTON_CONFIRM) return;
	const int n = edReplaceAll(&ed, tx.find, with);
	edDone(n >= 0);
	if (n < 0) return;
	snprintf(msg, sizeof msg, T("%d mal ersetzt"), n);
	say(msg);
}

static void edBigKeyboard(void) // Tastatur des 3DS, fuer laengere Stuecke und andere Schriften
{
	SwkbdState kb;
	static char out[1600];
	int a, b;
	out[0] = 0;
	if (edRange(&ed, &a, &b) && b - a < 500) { memcpy(out, ed.text + a, b - a); out[b - a] = 0; }
	swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 500);
	swkbdSetFeatures(&kb, SWKBD_MULTILINE);
	swkbdSetInitialText(&kb, out);
	if (swkbdInputText(&kb, out, sizeof out) == SWKBD_BUTTON_CONFIRM && out[0]) edDone(edInsert(&ed, out, false));
}

// ---------------------------------------------------------------- Bildschirmtastatur
enum { K_SHIFT = 1, K_BACK, K_SYMBOLS, K_ACCENTS, K_SPACE, K_ENTER }; // alles darueber ist ein Zeichen
typedef struct { float x, y, w, h; unsigned code; } Key;
#define PAD_Y 34
#define PAD_ROW 41
static int edKeys(Key *k)
{
	static const char *letters[3][4] = { { "1234567890", "qwertzuiop", "asdfghjkl'", "yxcvbnm" }, { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm" }, { "1234567890", "azertyuiop", "qsdfghjklm", "wxcvbn'" } };
	static const char *more[2][4] = { { "1234567890", "@#&_-+()/*", "\"':;!?=%<>", "[]{}\\|~" }, { "«»“”€£$°§…", "éèêëàâçùûü", "îïôöœæäñßÿ", "^`·×²³¿" } };
	const char *const *rows = tx.layer ? more[tx.layer - 1] : letters[language];
	int n = 0;
	for (int r = 0; r < 4; r++) {
		const float left = r == 3 ? 50 : 4, step = r == 3 ? 31.6f : 31.3f;
		int i = 0, len;
		for (const char *p = rows[r]; *p; p += len, i++) {
			unsigned cp = edChar(p, &len);
			if (tx.shift && tx.layer != 1) cp = edUpper(cp);
			k[n++] = (Key){ left + i * step, PAD_Y + r * PAD_ROW, step - 3, PAD_ROW - 4, cp };
		}
	}
	const float y = PAD_Y + 3 * PAD_ROW, y2 = y + PAD_ROW, h = PAD_ROW - 4;
	k[n++] = (Key){ 4, y, 43, h, K_SHIFT };
	k[n++] = (Key){ 272, y, 44, h, K_BACK };
	k[n++] = (Key){ 4, y2, 43, h, K_SYMBOLS };
	k[n++] = (Key){ 50, y2, 38, h, K_ACCENTS };
	k[n++] = (Key){ 91, y2, 29, h, ',' };
	k[n++] = (Key){ 123, y2, 112, h, K_SPACE };
	k[n++] = (Key){ 238, y2, 29, h, '.' };
	k[n++] = (Key){ 270, y2, 46, h, K_ENTER };
	return n;
}

static void edType(unsigned code)
{
	char s[8] = "";
	if (code == K_SHIFT) { tx.shift = tx.shift == 1 && frame - tx.pressed < 24 ? 2 : !tx.shift; tx.pressed = frame; audioTick(false); return; }
	if (code == K_SYMBOLS || code == K_ACCENTS) { const int to = code == K_SYMBOLS ? 1 : 2; tx.layer = tx.layer == to ? 0 : to; audioTick(false); return; }
	if (code == K_BACK) edDone(edErase(&ed, false));
	else {
		s[edPut(code == K_SPACE ? ' ' : code == K_ENTER ? '\n' : code, s)] = 0;
		edDone(edInsert(&ed, s, true));
		if (tx.shift == 1) tx.shift = 0;
	}
	audioTick(false);
}

static u32 edTint(int what) // 0 Taste, 1 Sondertaste, 2 gedrueckt oder an
{
	static const u8 c[2][3][3] = { { { 255, 255, 255 }, { 228, 226, 244 }, { 190, 178, 250 } }, { { 66, 66, 84 }, { 50, 50, 66 }, { 108, 94, 186 } } };
	return C2D_Color32(c[lookDark][what][0], c[lookDark][what][1], c[lookDark][what][2], 255);
}

static void edPads(const Key *k, int n, const u8 *tint) // runde Ecken, alle Kreise zuerst: das spart der GPU Umschalten
{
	const float r = 5;
	for (int i = 0; i < n; i++) for (int c = 0; c < 4; c++) C2D_DrawCircleSolid(k[i].x + (c & 1 ? k[i].w - r : r), k[i].y + (c & 2 ? k[i].h - r : r), 0, r, edTint(tint[i]));
	for (int i = 0; i < n; i++) { C2D_DrawRectSolid(k[i].x + r, k[i].y, 0, k[i].w - 2 * r, k[i].h, edTint(tint[i])); C2D_DrawRectSolid(k[i].x, k[i].y + r, 0, k[i].w, k[i].h - 2 * r, edTint(tint[i])); }
}

#define BAR 6
static void edBar(Key *k) { for (int i = 0; i < BAR; i++) k[i] = (Key){ 4 + i * 52.4f, 4, 49.4f, 25, i }; }
#define MENU 12
static const char *edMenuName(int i)
{
	static const char *names[MENU] = { "Speichern", "Speichern als ...", "Suchen ...", "Weitersuchen", "Alles ersetzen ...", "Zu Zeile ...", "Alles auswählen", "Wiederholen", "Datum und Uhrzeit", "Schriftgröße", "3DS-Tastatur", "Datei schließen" };
	return T(names[i]);
}
static void edMenuKeys(Key *k) { for (int i = 0; i < MENU; i++) k[i] = (Key){ 8 + i % 2 * 153, 38 + i / 2 * 33, 150, 30, i }; }
static void edAskKeys(Key *k) { for (int i = 0; i < 3; i++) k[i] = (Key){ 40, 92 + i * 42, 240, 36, i }; }
static int edHit(const Key *k, int n, const touchPosition *t, float slack)
{
	for (int i = 0; i < n; i++) if (t->px >= k[i].x - slack && t->px < k[i].x + k[i].w + slack && t->py >= k[i].y - slack && t->py < k[i].y + k[i].h + slack) return i;
	return -1;
}

// ---------------------------------------------------------------- Zeichnen
static void editTile(float cx, float cy, float k) // Kachel auf der Hauptseite
{
	C2D_DrawRectangle(cx - 28 * k, cy - 28 * k, 0, 56 * k, 56 * k, C2D_Color32(90, 215, 200, 255), C2D_Color32(80, 190, 235, 255), C2D_Color32(80, 190, 235, 255), C2D_Color32(110, 140, 245, 255));
	C2D_DrawRectSolid(cx - 16 * k, cy - 19 * k, 0, 32 * k, 38 * k, C2D_Color32(255, 255, 255, 240));
	static const float w[5] = { 22, 24, 15, 24, 11 };
	for (int i = 0; i < 5; i++) C2D_DrawRectSolid(cx - 12 * k, cy + (-14 + i * 6.4f) * k, 0, w[i] * k, 2.4f * k, i ? C2D_Color32(150, 165, 205, 255) : C2D_Color32(90, 130, 240, 255));
	if (frame / 32 % 2) C2D_DrawRectSolid(cx + 1 * k, cy + 9 * k, 0, 2 * k, 7 * k, C2D_Color32(255, 110, 140, 255));
}

static void edFolder(float x, float cy) // kleines Ordnersymbol
{
	const u32 c = C2D_Color32(255, 190, 90, 255);
	C2D_DrawRectSolid(x, cy - 7, 0, 9, 4, c);
	C2D_DrawRectSolid(x, cy - 5, 0, 19, 12, c);
}

static void drawEditTop(void)
{
	char a[300];
	backdrop(400);
	if (tx.at == ES_FILES) {
		const int i = edIndex(tx.sel);
		const float in = easeBack((hoverTime + 1) / 14.0f), k = 1.5f * (0.8f + 0.2f * in);
		layer(4);
		if (hoverTime > 8 && tx.size < 0 && i >= 0 && i < tx.n && !tx.file[i].dir) { // erst wenn die Auswahl steht
			char path[384];
			struct stat s;
			edName(path, sizeof path, tx.file[i].name);
			tx.size = stat(path, &s) ? 0 : s.st_size;
		}
		editTile(200, 72, k);
		text(edRowsAll() ? i < 0 ? T("Übergeordneter Ordner") : tx.file[i].name : "Textuu", 200, 138, TITLE, 372, 1, INK);
		if (i >= 0 && i < tx.n && !tx.file[i].dir && tx.size >= 0) snprintf(a, sizeof a, tx.size < 1024 ? T("%ld Bytes") : T("%ld KB"), tx.size < 1024 ? tx.size : (tx.size + 512) / 1024);
		else snprintf(a, sizeof a, "%s", i >= 0 && i < tx.n && tx.file[i].dir ? T("Ordner") : i < 0 || !tx.n ? T("Textdateien auf der SD-Karte bearbeiten") : "");
		text(a, 200, 168, NORMAL, 372, 1, SOFT);
		if (i >= 0 && i < tx.n && !tx.file[i].dir && edIsText(tx.file[i].name)) text(T("SELECT: Umbenennen"), 200, 214, SMALL, 372, 1, SOFT);
		return;
	}
	const u32 paper = lookDark ? C2D_Color32(38, 38, 50, 255) : C2D_Color32(255, 255, 255, 255);
	int from = 0, to = 0;
	const bool marked = edRange(&ed, &from, &to);
	layer(2);
	if (edDirty(&ed)) C2D_DrawCircleSolid(18, 14, 0, 4, C2D_Color32(255, 130, 90, 255));
	text(strrchr(tx.path, '/') + 1, edDirty(&ed) ? 28 : 14, 14, NORMAL, 210, 0, INK);
	if (marked) {
		int count = 0;
		for (int i = from; i < to; i++) count += (ed.text[i] & 0xC0) != 0x80;
		snprintf(a, sizeof a, T("%d ausgewählt"), count);
	} else snprintf(a, sizeof a, T("Zeile %d, Spalte %d"), tx.line, tx.col);
	text(a, 386, 14, SMALL, 140, 2, SOFT);
	layer(3);
	paperSheet(ED_X, ED_TOP, ED_W, 206, paper);
	const float x = ED_X + 6, y0 = ED_TOP + 5 + ED_LINE / 2.0f;
	for (int r = 0; r < tx.rows; r++) {
		const int s = tx.row[r], e = tx.row[r + 1];
		const float cy = y0 + r * ED_LINE;
		const bool last = r == tx.rows - 1 && !tx.more, here = ed.cur >= s && (ed.cur < e || (last && ed.cur == e));
		if (here && !marked) C2D_DrawRectSolid(ED_X, cy - ED_LINE / 2.0f, 0, ED_W, ED_LINE, lookDark ? C2D_Color32(50, 50, 68, 255) : C2D_Color32(244, 242, 253, 255));
		if (marked && from < e && to > s) {
			const int f = from > s ? from : s, t = to < e ? to : e;
			const float left = edRowX(&ed, s, f, edWidth), w = edRowX(&ed, f, t, edWidth) + (t > f && ed.text[t - 1] == '\n' ? 5 : 0);
			C2D_DrawRectSolid(x + left, cy - ED_LINE / 2.0f, 0, fminf(w, ED_W - 6 - left), ED_LINE, lookDark ? C2D_Color32(96, 84, 170, 255) : C2D_Color32(208, 200, 255, 255));
		}
		edDraw(ed.text + s, e - s, x, cy, ED_SIZE, lookDark ? C2D_Color32(232, 232, 244, 255) : PAPER_INK);
		if (here && (frame - tx.moved < 32 || frame / 32 % 2)) C2D_DrawRectSolid(roundf(fminf(x + edRowX(&ed, s, ed.cur, edWidth), ED_X + ED_W - 6)) - 1, cy - ED_LINE / 2.0f, 0, 2, ED_LINE, C2D_Color32(120, 104, 240, 255));
	}
	if (ed.len && (tx.top || tx.more)) { // Balken rechts
		const float part = fmaxf(0.08f, (float)(tx.row[tx.rows] - tx.top) / ed.len), at = fminf(1 - part, (float)tx.top / ed.len);
		C2D_DrawRectSolid(ED_X + ED_W - 4, ED_TOP + 3 + 200 * at, 0, 3, 200 * part, C2D_Color32(160, 150, 220, 200));
	}
}

static void drawEditFiles(void)
{
	const int all = edRowsAll();
	if (tx.sel < tx.first) tx.first = tx.sel;
	if (tx.sel >= tx.first + ED_SHOWN) tx.first = tx.sel - ED_SHOWN + 1;
	panel(2, 318);
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	const char *dir = strrchr(tx.dir, '/');
	text(dir ? dir + 1 : T("SD-Karte"), 208, 17, NORMAL, 180, 1, INK);
	for (int r = tx.first; r < all && r < tx.first + ED_SHOWN; r++) {
		const int i = edIndex(r);
		const float y = 56 + (r - tx.first) * 29;
		if (r == tx.sel) { const Key k = { 12, y - 13, 292, 27, 0 }; const u8 t = 2; edPads(&k, 1, &t); }
		if (i < 0 || tx.file[i].dir) edFolder(22, y);
		else tinted(extra_i_text_idx, 31, y, 0.7f, 0.7f, 0, edIsText(tx.file[i].name) ? C2D_Color32(110, 140, 245, 255) : SOFT);
		text(i < 0 ? T("Übergeordneter Ordner") : tx.file[i].name, 50, y, NORMAL, 246, 0, i < 0 || tx.file[i].dir || edIsText(tx.file[i].name) || r == tx.sel ? INK : SOFT);
	}
	if (all > ED_SHOWN) {
		const float h = fmaxf(10, 144.0f * ED_SHOWN / all);
		C2D_DrawRectSolid(309, 42 + (144 - h) * tx.first / (all - ED_SHOWN), 0, 3, h, C2D_Color32(160, 150, 220, 200));
	}
	if (!tx.n) text(T("Hier ist noch nichts"), 160, 120, NORMAL, 280, 1, SOFT);
	if (all) footer('A', T("Öffnen"), 16);
	footer('Y', T("Neue Datei"), 114);
	const int i = edIndex(tx.sel);
	if (i >= 0 && i < tx.n && !tx.file[i].dir && edIsText(tx.file[i].name)) footer('X', tx.sure == tx.sel ? T("Wirklich?") : T("Löschen"), 226);
}

static void drawEdit(void)
{
	static const char *bar[BAR] = { "Zurück", "Rückgängig", "Kopieren", "Schneiden", "Einfügen", "Menü" };
	Key k[48];
	u8 tint[48] = { 0 };
	if (tx.at == ES_FILES) { drawEditFiles(); return; }
	if (tx.at == ES_ASK) {
		static const char *ask[3] = { "Speichern", "Nicht speichern", "Abbrechen" };
		static const int icon[3] = { sheet_keyA_idx, sheet_keyX_idx, sheet_keyB_idx };
		text(T("Änderungen speichern?"), 160, 46, NORMAL, 300, 1, INK);
		text(strrchr(tx.path, '/') + 1, 160, 66, SMALL, 300, 1, SOFT);
		edAskKeys(k);
		tint[0] = 2;
		edPads(k, 3, tint);
		for (int i = 0; i < 3; i++) { sprite(icon[i], k[i].x + 20, k[i].y + 18, 1, 1); text(T(ask[i]), 160, k[i].y + 18, NORMAL, 180, 1, INK); }
		return;
	}
	edBar(k);
	int from, to;
	const bool some = edRange(&ed, &from, &to);
	for (int i = 0; i < BAR; i++) tint[i] = i == 5 && tx.at == ES_MENU ? 2 : 1;
	edPads(k, BAR, tint);
	for (int i = 0; i < BAR; i++) {
		const bool can = i == 1 ? ed.now : i == 2 || i == 3 ? some : i == 4 ? tx.clip != NULL : true;
		text(T(bar[i]), k[i].x + k[i].w / 2, k[i].y + 12, SMALL, 48, 1, can ? INK : (INK & 0xFFFFFF) | 0x60000000);
	}
	if (tx.at == ES_MENU) {
		edMenuKeys(k);
		for (int i = 0; i < MENU; i++) tint[i] = i == tx.item ? 2 : 0;
		edPads(k, MENU, tint);
		for (int i = 0; i < MENU; i++) text(edMenuName(i), k[i].x + 75, k[i].y + 15, SMALL, 144, 1, i == 7 && ed.now == ed.steps ? SOFT : INK);
		return;
	}
	const int n = edKeys(k);
	for (int i = 0; i < n; i++) tint[i] = i == tx.key || (k[i].code == K_SHIFT && tx.shift) || (k[i].code == K_SYMBOLS && tx.layer == 1) || (k[i].code == K_ACCENTS && tx.layer == 2) ? 2 : k[i].code && k[i].code <= K_ENTER && k[i].code != K_SPACE ? 1 : 0;
	edPads(k, n, tint);
	for (int i = 0; i < n; i++) {
		const float cx = k[i].x + k[i].w / 2, cy = k[i].y + k[i].h / 2;
		char s[8] = "";
		switch (k[i].code) {
		case K_SHIFT: // Pfeil nach oben, mit Strich darunter: bleibt an
			C2D_DrawTriangle(cx, cy - 8, INK, cx - 8, cy + 1, INK, cx + 8, cy + 1, INK, 0);
			C2D_DrawRectSolid(cx - 3.5f, cy + 1, 0, 7, 5, INK);
			if (tx.shift == 2) C2D_DrawRectSolid(cx - 6, cy + 8, 0, 12, 2, INK);
			break;
		case K_BACK: // Pfeil nach links
			C2D_DrawTriangle(cx - 10, cy, INK, cx - 1, cy - 8, INK, cx - 1, cy + 8, INK, 0);
			C2D_DrawRectSolid(cx - 1, cy - 3, 0, 11, 6, INK);
			break;
		case K_ENTER:
			C2D_DrawTriangle(cx - 10, cy + 3, INK, cx - 2, cy - 4, INK, cx - 2, cy + 10, INK, 0);
			C2D_DrawRectSolid(cx - 2, cy + 1, 0, 11, 4, INK);
			C2D_DrawRectSolid(cx + 6, cy - 8, 0, 3, 10, INK);
			break;
		case K_SPACE: C2D_DrawRectSolid(cx - 22, cy + 5, 0, 44, 2, SOFT); break;
		case K_SYMBOLS: edLabel(tx.layer == 1 ? "abc" : "#+=", cx, cy, NORMAL, INK); break;
		case K_ACCENTS: edLabel(tx.layer == 2 ? "abc" : language == LANG_DE ? "äöü" : "éàç", cx, cy, NORMAL, INK); break;
		default:
			s[edPut(k[i].code, s)] = 0;
			edLabel(s, cx, cy, NORMAL, INK);
		}
	}
}

// ---------------------------------------------------------------- Eingabe
static void edLeave(void)
{
	if (edDirty(&ed)) { tx.at = ES_ASK; audioTick(false); } else edClose();
}

static void edBarDo(int i)
{
	switch (i) {
	case 0: edLeave(); return;
	case 1: if (edUndo(&ed)) edDone(true); break;
	case 2: if (edCopy()) say(T("Kopiert")); break;
	case 3: if (edCopy()) edDone(edErase(&ed, false)); break;
	case 4: if (tx.clip) edDone(edInsert(&ed, tx.clip, false)); break;
	case 5: tx.at = tx.at == ES_MENU ? ES_TEXT : ES_MENU; tx.item = -1; break;
	}
	audioTick(false);
}

static void edMenuDo(int i)
{
	char t[40] = "";
	tx.at = ES_TEXT;
	audioTick(true);
	switch (i) {
	case 0: edSave(); break;
	case 1: edSaveAs(); break;
	case 2: edSeek(true); break;
	case 3: edSeek(false); break;
	case 4: edSwapAll(); break;
	case 5: {
		SwkbdState kb;
		swkbdInit(&kb, SWKBD_TYPE_NUMPAD, 2, 7);
		swkbdSetHintText(&kb, T("Zeile"));
		if (swkbdInputText(&kb, t, sizeof t) == SWKBD_BUTTON_CONFIRM && atoi(t) > 0) { tx.goal = -1; edMove(edGoto(&ed, atoi(t)), false); }
		break; }
	case 6: ed.mark = 0; ed.cur = ed.len; tx.goal = -1; edLook(); break;
	case 7: if (edRedo(&ed)) edDone(true); break;
	case 8: clockText(t, sizeof t, byLang("%d.%m.%Y %H:%M", "%Y-%m-%d %H:%M", "%d/%m/%Y %H:%M")); edDone(edInsert(&ed, t, false)); break;
	case 9: tx.big = !tx.big; tx.goal = -1; edLook(); break;
	case 10: edBigKeyboard(); break;
	case 11: edLeave(); break;
	}
}

static void edAnswer(int i)
{
	if (i == 2) { tx.at = ES_TEXT; audioTick(false); }
	else if (i == 1 || edSave()) edClose();
}

static void editFilesInput(u32 rep, u32 down, u32 up, const touchPosition *t)
{
	const int all = edRowsAll();
	int to = tx.sel;
	bool go = down & KEY_A;
	if (rep & KEY_UP) to = to ? to - 1 : down & KEY_UP ? all - 1 : 0;
	if (rep & KEY_DOWN) to = to < all - 1 ? to + 1 : down & KEY_DOWN ? 0 : to;
	if (rep & KEY_LEFT) to = to > ED_SHOWN ? to - ED_SHOWN : 0;
	if (rep & KEY_RIGHT) to = to + ED_SHOWN < all ? to + ED_SHOWN : all - 1;
	if (up & KEY_TOUCH) {
		const int r = tx.first + (t->py - 42) / 29;
		if (t->py < 32) { if (t->px < 100) down |= KEY_B; }
		else if (t->py > 198) { if (t->px < 98) go = true; else down |= t->px < 210 ? KEY_Y : KEY_X; }
		else if (t->py >= 42 && r < all && r < tx.first + ED_SHOWN) { go = r == tx.sel; to = r; }
	}
	if (to != tx.sel && to >= 0 && to < all) { tx.sel = to; tx.sure = -1; tx.size = -1; hoverTime = 0; audioTick(false); }
	const int i = edIndex(tx.sel);
	if (down & KEY_B) { mode = MODE_GRID; hoverTime = 0; audioTick(false); }
	else if (down & KEY_Y) edNew();
	else if (go && all) { if (i < 0) { edUp(); audioTick(true); } else edOpen(i); }
	else if (i >= 0 && i < tx.n && down & KEY_X) edDelete(i);
	else if (i >= 0 && i < tx.n && down & KEY_SELECT) edRename(i);
}

static void editInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	static bool began;                 // ein Druck, der auf der vorigen Seite anfing, zaehlt nicht
	const u32 held = hidKeysHeld();
	Key k[48];
	if (held & KEY_TOUCH) hidTouchRead(&t);
	if (down & KEY_TOUCH) began = true;
	if (up & KEY_TOUCH && !began) up &= ~KEY_TOUCH;
	if (up & KEY_TOUCH) began = false;
	if (tx.at == ES_FILES) { editFilesInput(rep, down, up, &t); if (tx.at != ES_FILES) began = false; return; }
	if (tx.at == ES_ASK) {
		edAskKeys(k);
		int i = up & KEY_TOUCH ? edHit(k, 3, &t, 2) : -1;
		if (down & KEY_A) i = 0;
		if (down & KEY_X) i = 1;
		if (down & KEY_B) i = 2;
		if (i >= 0) edAnswer(i);
		return;
	}
	if (down & KEY_TOUCH && t.py < 32) { // Leiste oben, gilt auch im Menue
		edBar(k);
		const int i = edHit(k, BAR, &t, 2);
		began = false;
		if (i >= 0) edBarDo(i);
		return;
	}
	if (down & KEY_START) { edSave(); tx.at = ES_TEXT; return; }
	if (down & KEY_X) { edBarDo(5); return; }
	if (tx.at == ES_MENU) {
		edMenuKeys(k);
		if (down & KEY_B) { edBarDo(5); return; }
		int to = tx.item;
		if (rep & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) to = to < 0 ? 0 : to + (rep & KEY_DOWN ? 2 : rep & KEY_UP ? -2 : rep & KEY_RIGHT ? 1 : -1);
		if (to != tx.item && to >= 0 && to < MENU) { tx.item = to; audioTick(false); }
		if (down & KEY_TOUCH) tx.item = edHit(k, MENU, &t, 1);
		if (up & KEY_TOUCH) { const int i = edHit(k, MENU, &t, 1); if (i >= 0 && i == tx.item) edMenuDo(i); }
		else if (down & KEY_A && tx.item >= 0) edMenuDo(tx.item);
		return;
	}
	if (down & KEY_B) { edLeave(); return; }
	if (down & KEY_Y) { edBarDo(1); return; }
	if (down & KEY_SELECT) { edBigKeyboard(); return; }
	if (down & KEY_A) { edType(K_ENTER); return; }
	// Bildschirmtastatur: getippt wird schon beim Beruehren, Loeschen und Leertaste wiederholen sich
	if (down & KEY_TOUCH) {
		const int n = edKeys(k);
		tx.key = edHit(k, n, &t, 2);
		tx.held = 0;
		if (tx.key >= 0) edType(k[tx.key].code);
	} else if (!(held & KEY_TOUCH)) tx.key = -1;
	else if (tx.key >= 0) {
		const int n = edKeys(k);
		if (tx.key < n && (k[tx.key].code == K_BACK || k[tx.key].code == K_SPACE) && ++tx.held > 22 && tx.held % 3 == 0) edType(k[tx.key].code);
	}
	// Cursor: L haelt die Auswahl fest, R springt weit. Laenger halten wird schneller als die normale Wiederholung
	const int dx = !!(held & KEY_RIGHT) - !!(held & KEY_LEFT), dy = !!(held & KEY_DOWN) - !!(held & KEY_UP);
	if (!dx && !dy) { tx.rowsAt = 0; return; }
	const int at = tx.rowsAt++, wait = held & KEY_R ? 10 : dx ? 2 : 3;
	if (at == 0 || (at > 16 && at % wait == 0)) edStep1(dy ? 0 : dx, dy, held & KEY_L, held & KEY_R);
}
