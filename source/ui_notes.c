// Notuu: Notizen schreiben und zeichnen. Teil von main.c (wird dort eingebunden), gespeichert wird in notes.c.
#define NOTE_TEX 8
#define PAPER_W 252 // Zeichnung in halber Aufloesung fuer Kacheln
#define PAPER_H 112
#define CANVAS_X 16
#define CANVAS_Y 35
#define UNDOS 6
static struct { C3D_Tex tex; int id; bool tried, ok; u32 used, born; } noteTex[NOTE_TEX];
static struct {
	char dir[48];                  // nur Notizen zu diesem Spiel, leer: alle
	bool pick;                     // eine fuer die eigene Carduu aussuchen
	int list[NOTES], n, sel, sure; // sel: 0 schreiben, 1 zeichnen, danach die Notizen; sure: hier wurde schon einmal auf Loeschen gedrueckt
	float y;
	u32 opened;
} nu;
static struct {
	bool on, hasTex, touched, dirty;
	int id;                        // 0: neu
	C3D_Tex tex;
	u16 *px, *undo[UNDOS];
	int undos, color, size;
	bool eraser, down;
	float lx, ly;
	int x0, y0, x1, y1;            // geaenderter Bereich, der noch auf die Textur muss
	float pop[14];
} pen;
static const u16 inks[10] = { 0x2125, 0xE948, 0xFC60, 0xFE68, 0x4E0C, 0x2D7A, 0x43BE, 0x939D, 0xF3D6, 0x9327 };
#define PAPER 0xFFFF
static void noteOnCard(int id, bool gone), cardNoteTake(int id); // ui_cloud.c
#define PAPER_INK C2D_Color32(58, 56, 72, 255)

static const char *gameName(const char *dir)
{
	const int i = dir[0] ? titleByDir(dir) : -1;
	return i >= 0 ? items[i].name : NULL;
}

static bool allowNote(const Note *n) { return !nu.dir[0] || !strcmp(n->dir, nu.dir); }
static void listNotes(void)
{
	nu.n = 0;
	for (int i = 0; i < noteCount; i++) if (allowNote(&notes[i])) nu.list[nu.n++] = i;
	if (nu.sel >= nu.n + 2) nu.sel = nu.n + 1;
	nu.sure = -1;
}

static int noteCell(int id) // Kachel auf der Hauptseite, -1: liegt dort nicht
{
	for (int i = 0; i < lists[0].n; i++) if (lists[0].c[i].kind == CELL_NOTE && lists[0].c[i].item == id) return i;
	return -1;
}

// ---------------------------------------------------------------- Darstellung
typedef struct { int id, n, w; char s[8][72]; } NoteLines; // w: Breite, fuer die umgebrochen wurde
static NoteLines *linesTo;
static int linesMax;
static void noteLine(const char *s, int kind) { if (linesTo->n < linesMax) snprintf(linesTo->s[linesTo->n], sizeof linesTo->s[0], "%s", s); linesTo->n++; }
static NoteLines tileLines[NOTES], faceLines = { .id = -1 }, topLines = { .id = -1 };
static void forget(int id) { for (int i = 0; i < NOTES; i++) if (tileLines[i].id == id) tileLines[i].id = 0; topLines.id = faceLines.id = -1; }

static const NoteLines *linesOf(const Note *n, NoteLines *l, int w, int max, int size)
{
	if (l->id == n->id && l->w == w) return l;
	l->id = n->id;
	l->w = w;
	l->n = 0;
	linesTo = l;
	linesMax = max;
	for (const char *p = n->text; *p && l->n < linesMax; ) { // eigene Umbrueche behalten
		char part[NOTE_TEXT];
		const size_t k = strcspn(p, "\n");
		snprintf(part, sizeof part, "%.*s", (int)k, p);
		if (part[strspn(part, " ")]) wrapWords(part, w, size, noteLine, 0);
		p += k + (p[k] == '\n');
	}
	return l;
}

static int texOf(int id)
{
	for (int i = 0; i < NOTE_TEX; i++) if (noteTex[i].tried && noteTex[i].id == id) { noteTex[i].used = frame; return i; }
	return -1;
}

static void noteFace(const Note *n, float cx, float cy, float k, bool wide, bool top) // top: oberer Bildschirm; Inhalt der Kachel, 126 x 56 oder 56 x 56
{
	const float w = (wide ? 126 : 56) * k, h = 56 * k;
	C2D_DrawRectSolid(cx - w / 2, cy - h / 2, 0, w, h, n->drawing ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(255, 247, 214, 255));
	if (n->drawing) {
		const int t = texOf(n->id);
		if (t < 0) { tinted(extra_i_pen_idx, cx, cy, k, k, 0, C2D_Color32(190, 186, 214, 255)); return; }
		if (!noteTex[t].ok) return;
		const float in = wide ? 0 : (PAPER_W - PAPER_H) / 2.0f;
		const Tex3DS_SubTexture sub = { wide ? PAPER_W : PAPER_H, PAPER_H, in / 256, 1, (in + (wide ? PAPER_W : PAPER_H)) / 256, 1 - PAPER_H / 128.0f };
		image((C2D_Image){ &noteTex[t].tex, &sub }, cx - w / 2, cy - h / 2, k / 2, fminf(1, (frame - noteTex[t].born + 1) / 12.0f));
		return;
	}
	const float z = k > 1 ? k * 0.92f : 1; // in kleinen Kacheln bleibt die Schrift lesbar, dafuer passt weniger hinein
	const int max = k < 0.9f ? 3 : 4;
	const NoteLines *l = linesOf(n, top ? &faceLines : &tileLines[n - notes], (w - 11 * fminf(1, k)) / z, max, SMALL);
	const int show = l->n < max ? l->n : max;
	const float was = zoom;
	zoom = z;
	for (int i = 0; i < show; i++) text(i == max - 1 && l->n > max ? "..." : l->s[i], cx - w / 2 + 6 * k, cy + (i - (show - 1) / 2.0f) * 12 * fmaxf(1, k), SMALL, w - 8 * k, 0, PAPER_INK);
	zoom = was;
}

static bool notesJob(void) // true: ein Auftrag laeuft
{
	const bool here = mode == MODE_NOTES && !pen.on;
	int want[NOTE_TEX], n = 0;
	if (pen.on && pen.dirty) return false;
	if (here) for (int i = 0; i < nu.n && n < NOTE_TEX; i++) { // Auswahl und was gerade zu sehen ist
		const int row = (i + 2) / 2 - (int)nu.y;
		if (notes[nu.list[i]].drawing && (i + 2 == nu.sel || (row >= 0 && row < 3))) want[n++] = notes[nu.list[i]].id;
	}
	if (mode < MODE_PICK && !view) for (int i = 0; i < cellCount && n < NOTE_TEX; i++) {
		if (cells[i].kind != CELL_NOTE) continue;
		const float x = cellX(&cells[i]) - scroll;
		const int k = noteFind(cells[i].item);
		if (k >= 0 && notes[k].drawing && x < 340 && x + cellW(&cells[i]) > -20) want[n++] = notes[k].id;
	}
	for (int i = 0; i < n; i++) {
		if (texOf(want[i]) >= 0) continue;
		prepJob(JOB_NOTE);
		job.item = want[i];
		snprintf(job.base, sizeof job.base, ROOT "/notes/%d", want[i]);
		fireJob();
		return true;
	}
	return false;
}

static void notesDone(void) // laeuft in finishJob: geladen oder frisch gespeichert
{
	int t = texOf(job.item);
	if (job.type == JOB_NOTESAVE && !job.custom) say(T("Speichern hat nicht geklappt"));
	if (t < 0) for (int i = t = 0; i < NOTE_TEX; i++) if (!noteTex[i].tried || (noteTex[t].tried && noteTex[i].used < noteTex[t].used)) t = i;
	if (!noteTex[t].tried || noteTex[t].id != job.item) noteTex[t].born = frame;
	noteTex[t].id = job.item;
	noteTex[t].tried = true;
	noteTex[t].used = frame;
	if ((noteTex[t].ok = job.pixels && noteTex[t].tex.data)) {
		memcpy(noteTex[t].tex.data, job.pixels, 256 * 128 * 2);
		C3D_TexFlush(&noteTex[t].tex);
	}
}

// ---------------------------------------------------------------- Seite
static void openNotes(const char *dir, int id) // id: diese Notiz gleich waehlen, 0: keine
{
	mode = MODE_NOTES;
	snprintf(nu.dir, sizeof nu.dir, "%s", dir);
	nu.sel = 0;
	nu.pick = false;
	nu.y = 0;
	nu.opened = frame;
	listNotes();
	for (int i = 0; i < nu.n; i++) if (notes[nu.list[i]].id == id) nu.sel = i + 2;
	hoverTime = 0;
	audioStopHover();
}

static void penMark(int x0, int y0, int x1, int y1)
{
	x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0;
	x1 = x1 > NOTE_W ? NOTE_W : x1; y1 = y1 > NOTE_H ? NOTE_H : y1;
	if (x0 >= x1 || y0 >= y1) return;
	if (pen.x1 <= pen.x0) { pen.x0 = x0; pen.y0 = y0; pen.x1 = x1; pen.y1 = y1; return; }
	pen.x0 = x0 < pen.x0 ? x0 : pen.x0; pen.y0 = y0 < pen.y0 ? y0 : pen.y0;
	pen.x1 = x1 > pen.x1 ? x1 : pen.x1; pen.y1 = y1 > pen.y1 ? y1 : pen.y1;
}

static bool openPen(int id) // 0: neue Zeichnung
{
	if (!pen.hasTex && !(pen.hasTex = makeTex(&pen.tex, 512, 128, GPU_RGB565))) { say(T("Zu wenig Speicher")); return false; }
	free(pen.px);
	pen.px = NULL;
	if (id) {
		char base[80];
		snprintf(base, sizeof base, ROOT "/notes/%d", id);
		pen.px = paperPixels((ImageSrc){ base }, NOTE_W, NOTE_H);
		if (!pen.px) { say(T("Die Zeichnung lässt sich nicht öffnen")); return false; }
	} else if ((pen.px = malloc(NOTE_W * NOTE_H * 2))) for (int i = 0; i < NOTE_W * NOTE_H; i++) pen.px[i] = PAPER;
	if (!pen.px) { say(T("Zu wenig Speicher")); return false; }
	pen.on = true;
	pen.id = id;
	pen.touched = pen.dirty = pen.down = pen.eraser = false;
	pen.undos = 0;
	pen.x0 = pen.x1 = 0;
	if (!pen.size) pen.size = 2;
	penMark(0, 0, NOTE_W, NOTE_H);
	hoverTime = 0;
	return true;
}

static void penUpload(void) // laeuft nach C3D_FrameBegin
{
	if (!pen.on || pen.x1 <= pen.x0) return;
	u16 *to = pen.tex.data;
	for (int y = pen.y0 & ~7; y < pen.y1; y += 8)
		for (int x = pen.x0 & ~7; x < pen.x1; x += 8) {
			u16 *b = to + ((y >> 3) * 64 + (x >> 3)) * 64;
			for (int i = 0; i < 64; i++) { // Bildpunkte liegen in 8er Bloecken verschachtelt
				const int bx = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4), by = (i >> 1 & 1) | (i >> 2 & 2) | (i >> 3 & 4);
				b[i] = pen.px[(y + by) * NOTE_W + x + bx];
			}
		}
	C3D_TexFlush(&pen.tex);
	pen.x0 = pen.x1 = 0;
}

static void penLine(float ax, float ay, float bx, float by) // weicher runder Strich
{
	static const float radius[4] = { 0, 1.1f, 2.4f, 5.5f };
	const float r = radius[pen.size] * (pen.eraser ? 1.8f : 1), dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
	const u16 c = pen.eraser ? PAPER : inks[pen.color];
	int x0 = floorf(fminf(ax, bx) - r - 1), x1 = ceilf(fmaxf(ax, bx) + r + 1), y0 = floorf(fminf(ay, by) - r - 1), y1 = ceilf(fmaxf(ay, by) + r + 1);
	penMark(x0, y0, x1, y1);
	x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > NOTE_W ? NOTE_W : x1; y1 = y1 > NOTE_H ? NOTE_H : y1;
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) {
			const float px = x + 0.5f - ax, py = y + 0.5f - ay, t = l2 > 0 ? fmaxf(0, fminf(1, (px * dx + py * dy) / l2)) : 0, qx = px - t * dx, qy = py - t * dy, d2 = qx * qx + qy * qy;
			if (d2 >= (r + 0.5f) * (r + 0.5f)) continue;
			u16 *p = &pen.px[y * NOTE_W + x];
			const int a = d2 <= (r - 0.5f) * (r - 0.5f) && r > 0.5f ? 32 : (int)((r + 0.5f - sqrtf(d2)) * 32), o = *p;
			if (a >= 32) { *p = c; continue; }
			const int R = (o >> 11) + (((c >> 11) - (o >> 11)) * a >> 5), G = (o >> 5 & 63) + (((c >> 5 & 63) - (o >> 5 & 63)) * a >> 5), B = (o & 31) + (((c & 31) - (o & 31)) * a >> 5);
			*p = R << 11 | G << 5 | B;
		}
	pen.touched = true;
}

static void penKeep(void) // Stand vor dem naechsten Strich merken
{
	u16 *spare = NULL;
	if (pen.undos == UNDOS) { // das Aelteste faellt weg
		spare = pen.undo[0];
		memmove(&pen.undo[0], &pen.undo[1], (UNDOS - 1) * sizeof *pen.undo);
		pen.undo[--pen.undos] = spare;
	}
	if (!pen.undo[pen.undos] && !(pen.undo[pen.undos] = malloc(NOTE_W * NOTE_H * 2))) return;
	memcpy(pen.undo[pen.undos++], pen.px, NOTE_W * NOTE_H * 2);
}

static void penUndo(void)
{
	if (!pen.undos) return;
	memcpy(pen.px, pen.undo[--pen.undos], NOTE_W * NOTE_H * 2);
	penMark(0, 0, NOTE_W, NOTE_H);
	pen.touched = true;
	audioTick(false);
}

static void penClear(void)
{
	penKeep();
	for (int i = 0; i < NOTE_W * NOTE_H; i++) pen.px[i] = PAPER;
	penMark(0, 0, NOTE_W, NOTE_H);
	pen.touched = true;
	audioTick(false);
}

static struct { u16 *px; int id; } penSave[2]; // fertige Zeichnungen, die noch auf die SD-Karte muessen
static bool penSaveJob(void)
{
	if (!penSave[0].px) return false;
	prepJob(JOB_NOTESAVE);
	job.item = penSave[0].id;
	job.ptr = penSave[0].px;
	penSave[0] = penSave[1];
	penSave[1].px = NULL;
	snprintf(job.base, sizeof job.base, ROOT "/notes/%d", job.item);
	fireJob();
	return true;
}

static void penWrite(u16 *px, int id) // direkt, nur beim Beenden
{
	char base[80];
	int len = 0;
	u8 *png = paperPng(px, NOTE_W, NOTE_H, &len);
	snprintf(base, sizeof base, ROOT "/notes/%d", id);
	if (png) artSave(base, png, len);
	free(png);
}

static void closePen(void)
{
	pen.on = false;
	hoverTime = 0;
	for (int i = 0; i < UNDOS; i++) { free(pen.undo[i]); pen.undo[i] = NULL; }
	if (pen.touched && penSave[1].px) say(T("Moment, es wird noch gespeichert"));
	else if (pen.touched) {
		if (!pen.id) {
			const Note *n = noteAdd(true, nu.dir, "");
			if (n) pen.id = n->id;
		}
		if (pen.id) {
			const int k = noteFind(pen.id);
			if (k >= 0) notes[k].when = time(NULL);
			const int at = penSave[0].px ? 1 : 0;
			penSave[at].px = pen.px;
			penSave[at].id = pen.id;
			pen.px = NULL;
			notesSave();
			noteOnCard(pen.id, false);
			forget(pen.id);
			say(T("Gespeichert!"));
		}
		listNotes();
		for (int i = 0; i < nu.n; i++) if (notes[nu.list[i]].id == pen.id) nu.sel = i + 2;
	}
	free(pen.px);
	pen.px = NULL;
}

static bool noteKeyboard(char *to) // mehrere Zeilen
{
	SwkbdState kb;
	static char out[NOTE_TEXT];
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, 300);
	swkbdSetFeatures(&kb, SWKBD_MULTILINE);
	swkbdSetHintText(&kb, T("Was willst du dir merken?"));
	swkbdSetInitialText(&kb, to);
	swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM) return false;
	strcpy(to, out);
	return true;
}

static void noteWrite(int i) // -1: neue Notiz
{
	static char t[NOTE_TEXT];
	strcpy(t, i >= 0 ? notes[i].text : "");
	if (i < 0 && noteCount == NOTES) { say(T("Alle Plätze sind voll, lösch erst eine Notiz")); return; }
	if (!noteKeyboard(t)) return;
	if (i < 0) { noteAdd(false, nu.dir, t); i = 0; }
	else { strcpy(notes[i].text, t); notes[i].when = time(NULL); noteOnCard(notes[i].id, false); }
	forget(notes[i].id);
	for (int k = 0; k < NOTES; k++) tileLines[k].id = 0; // die Plaetze sind verrutscht
	notesSave();
	listNotes();
	for (int k = 0; k < nu.n; k++) if (nu.list[k] == i) nu.sel = k + 2;
	audioTick(true);
}

static void notePin(int id) // Kachel: breit, klein, weg
{
	const int at = noteCell(id), was = view;
	view = 0;
	if (at < 0) {
		int to = 0;
		while (to < cellCount && cells[to].kind != CELL_TITLE && cells[to].kind != CELL_FOLDER) to++;
		addCell(to, CELL_NOTE, id);
		if (sel >= to) sel++;
		say(T("Liegt jetzt auf dem Homescreen"));
	} else if (cells[at].w == 2) { cells[at].w = 1; layout(false); say(T("Kleine Kachel")); }
	else {
		const int s = sel;
		dropCell(at);
		sel = s > at ? s - 1 : s;
		say(T("Vom Homescreen genommen"));
	}
	if (sel >= cellCount + DOCK) sel = cellCount;
	lastCell = sel < cellCount ? sel : 0;
	view = was;
	saveLayout();
	audioTick(true);
}

static void noteDelete(int i)
{
	const int id = notes[i].id, at = noteCell(id);
	char path[80];
	if (at >= 0) { const int s = sel; dropCell(at); sel = s > at ? s - 1 : s; lastCell = sel < cellCount ? sel : 0; saveLayout(); }
	noteOnCard(id, true);
	if (notes[i].drawing) {
		snprintf(path, sizeof path, ROOT "/notes/%d.png", id);
		remove(path);
		const int t = texOf(id);
		if (t >= 0) noteTex[t].tried = false;
	}
	noteRemove(i);
	for (int k = 0; k < NOTES; k++) tileLines[k].id = 0;
	topLines.id = faceLines.id = -1;
	notesSave();
	listNotes();
	audioTick(false);
}

// ---------------------------------------------------------------- Zeichnen
static void paperSheet(float x, float y, float w, float h, u32 color) // Blatt mit Schatten
{
	for (int i = 3; i > 0; i--) C2D_DrawRectSolid(x - i, y - i + 3, 0, w + 2 * i, h + 2 * i, C2D_Color32(60, 54, 110, 16));
	C2D_DrawRectSolid(x, y, 0, w, h, color);
}

static void drawNotesTop(void)
{
	const float in = easeBack((hoverTime + 1) / 14.0f), y0 = (1 - in) * 14;
	char line[180], day[40];
	if (pen.on) {
		const Tex3DS_SubTexture sub = { NOTE_W, NOTE_H, 0, 1, NOTE_W / 512.0f, 0 };
		layer(3);
		paperSheet(29, 38 + y0, 342, 152, C2D_Color32(255, 255, 255, 255));
		image((C2D_Image){ &pen.tex, &sub }, 29, 38 + y0, 342.0f / NOTE_W, 1);
		return;
	}
	const Note *n = nu.sel >= 2 ? &notes[nu.list[nu.sel - 2]] : NULL;
	layer(4);
	if (!n) {
		const float k = 0.8f + 0.2f * in;
		tinted(extra_bigsh_idx, 200, 76, 1.5f * k, 1.5f * k, 0, C2D_Color32(40, 30, 90, 255));
		tinted(extra_big_idx, 200, 74, 1.5f * k, 1.5f * k, 0, nu.sel ? C2D_Color32(120, 130, 240, 255) : C2D_Color32(255, 150, 100, 255));
		tinted(nu.sel ? extra_i_pen_idx : extra_i_text_idx, 200, 73, 2 * k, 2 * k, 0, WHITE);
		text(nu.sel ? T("Neue Zeichnung") : T("Neue Notiz"), 200, 138, TITLE, 372, 1, INK);
		const char *g = gameName(nu.dir);
		if (g) snprintf(line, sizeof line, T("Zu %s"), g); else snprintf(line, sizeof line, "%s", T("Notizen und Zeichnungen, auch als Kachel"));
		text(line, 200, 168, NORMAL, 372, 1, SOFT);
		return;
	}
	const float w = 324;
	paperSheet(38, 40 + y0, w, 144, n->drawing ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(255, 247, 214, 255));
	if (n->drawing) {
		const int t = texOf(n->id);
		const Tex3DS_SubTexture sub = { PAPER_W, PAPER_H, 0, 1, PAPER_W / 256.0f, 1 - PAPER_H / 128.0f };
		if (t >= 0 && noteTex[t].ok) image((C2D_Image){ &noteTex[t].tex, &sub }, 38, 40 + y0, w / PAPER_W, 1);
	} else {
		const NoteLines *l = linesOf(n, &topLines, 300, 8, NORMAL);
		const int show = l->n < 8 ? l->n : 8;
		for (int i = 0; i < show; i++) text(i == 7 && l->n > 8 ? "..." : l->s[i], 50, 53 + i * 17 + y0, NORMAL, 302, 0, PAPER_INK);
	}
	const char *g = gameName(n->dir);
	strftime(day, sizeof day, english ? "%b %d, %H:%M" : "%d.%m., %H:%M", localtime(&n->when));
	snprintf(line, sizeof line, "%s%s%s", g ? g : "", g ? "  ·  " : "", day);
	text(line, 20, 212, SMALL, 235, 0, SOFT);
}

static void drawPen(void)
{
	const Tex3DS_SubTexture sub = { NOTE_W, NOTE_H, 0, 1, NOTE_W / 512.0f, 0 };
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Fertig"), 28, 17, SMALL, 60, 0, INK);
	text(T("Zeichnen"), 208, 17, NORMAL, 180, 1, INK);
	paperSheet(CANVAS_X, CANVAS_Y, NOTE_W, NOTE_H, C2D_Color32(255, 255, 255, 255));
	image((C2D_Image){ &pen.tex, &sub }, CANVAS_X, CANVAS_Y, 1, 1);
	for (int i = 0; i < 14; i++) pen.pop[i] *= 0.85f;
	for (int i = 0; i < 10; i++) {
		const bool on = !pen.eraser && pen.color == i;
		const float x = 28 + i * 29.3f, y = 181, r = (on ? 11 : 8.5f) * (1 + 0.35f * pen.pop[i]);
		const u16 c = inks[i];
		if (on) C2D_DrawCircleSolid(x, y, 0, r + 2.5f, C2D_Color32(255, 255, 255, 255));
		C2D_DrawCircleSolid(x, y, 0, r, C2D_Color32((c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31, 255));
	}
	for (int i = 1; i <= 3; i++) { // Strichstaerke
		const float x = 28 + (i - 1) * 30, k = 1 + 0.3f * pen.pop[10];
		if (pen.size == i) C2D_DrawCircleSolid(x, 214, 0, 13 * k, lookDark ? C2D_Color32(96, 84, 170, 255) : C2D_Color32(214, 206, 255, 255));
		C2D_DrawCircleSolid(x, 214, 0, 1.6f + i * 1.9f, INK);
	}
	static const int icon[3] = { extra_i_erase_idx, extra_i_undo_idx, extra_i_trash_idx };
	for (int i = 0; i < 3; i++) {
		const float x = 142 + i * 60, k = 1 + 0.3f * pen.pop[11 + i];
		if (!i && pen.eraser) C2D_DrawCircleSolid(x, 214, 0, 15, lookDark ? C2D_Color32(96, 84, 170, 255) : C2D_Color32(214, 206, 255, 255));
		tinted(icon[i], x, 214, 1.1f * k, 1.1f * k, 0, i == 1 && !pen.undos ? (INK & 0xFFFFFF) | 0x50000000 : INK);
		text(!i ? "X" : i == 1 ? "Y" : "START", x + (i == 2 ? 34 : 22), 214, SMALL, 46, 1, SOFT);
	}
}

static void noteCard(float *cx, float *cy, int i) { *cx = 88 + i % 2 * 144; *cy = 68 + (i / 2 - nu.y) * 72; }
static void drawNotes(void)
{
	if (pen.on) { drawPen(); return; }
	char line[120];
	const int row = nu.sel / 2, rows = (nu.n + 3) / 2;
	static int first;
	if (row < first) first = row;
	if (row > first + 1) first = row - 1;
	if (first > rows - 2) first = rows > 2 ? rows - 2 : 0;
	if (nu.opened == frame) nu.y = first;
	nu.y += (first - nu.y) * 0.25f;
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	const char *g = gameName(nu.dir);
	if (g) snprintf(line, sizeof line, "Notuu  ·  %s", g); else strcpy(line, "Notuu");
	text(nu.pick ? T("Für deine Karte") : line, 208, 17, NORMAL, 190, 1, INK);
	panel(2, 318);
	clip(34, 188);
	for (int i = 0; i < nu.n + 2; i++) {
		float cx, cy;
		noteCard(&cx, &cy, i);
		if (cy < -10 || cy > 230) continue;
		const float in = easeBack(((int)(frame - nu.opened) - i * 2) / 16.0f), k = 0.7f + 0.3f * in;
		cy += (1 - in) * 60;
		sprite(sheet_cardW_idx, cx, cy, k, 1);
		if (i < 2) {
			C2D_DrawRectSolid(cx - 63 * k, cy - 28 * k, 0, 126 * k, 56 * k, i ? C2D_Color32(120, 130, 240, 255) : C2D_Color32(255, 150, 100, 255));
			tinted(i ? extra_i_pen_idx : extra_i_text_idx, cx - 40 * k, cy, 1.3f * k, 1.3f * k, 0, WHITE);
			text(i ? T("Zeichnen") : T("Schreiben"), cx - 20, cy, NORMAL, 82, 0, WHITE);
		} else noteFace(&notes[nu.list[i - 2]], cx, cy, k, true, false);
		sprite(sheet_frameW_idx, cx, cy, k, 1);
		if (i >= 2 && noteCell(notes[nu.list[i - 2]].id) >= 0) { C2D_DrawCircleSolid(cx + 58, cy - 26, 0, 9, C2D_Color32(120, 104, 220, 255)); tinted(extra_i_pin_idx, cx + 58, cy - 26, 0.6f, 0.6f, 0, WHITE); }
		if (i == nu.sel) ring(sheet_ringAW_idx, sheet_ringBW_idx, cx, cy, k);
	}
	clipOff();
	if (rows > 2) C2D_DrawRectSolid(311, 42 + (140 - 280.0f / rows) * nu.y / (rows - 2), 0, 3, 280.0f / rows, C2D_Color32(160, 150, 220, 200));
	footer('A', nu.sel < 2 ? T("Los") : nu.pick ? T("Auf die Karte") : T("Bearbeiten"), 16);
	if (nu.sel >= 2 && !nu.pick) {
		const int at = noteCell(notes[nu.list[nu.sel - 2]].id);
		footer('Y', at < 0 ? T("Anpinnen") : lists[0].c[at].w == 2 ? T("Kachel kleiner") : T("Kachel weg"), 114);
		footer('X', nu.sure == nu.sel ? T("Wirklich?") : T("Löschen"), 236);
	}
}

// ---------------------------------------------------------------- Eingabe
static void penInput(u32 down, u32 up)
{
	static touchPosition t;
	const u32 held = hidKeysHeld();
	if (held & KEY_TOUCH) hidTouchRead(&t);
	const float x = t.px - CANVAS_X + 0.5f, y = t.py - CANVAS_Y + 0.5f;
	const bool inside = x >= -4 && y >= -2 && x < NOTE_W + 4 && y < NOTE_H + 4;
	if (down & KEY_TOUCH) {
		if (inside) { penKeep(); pen.down = true; pen.lx = x; pen.ly = y; penLine(x, y, x, y); }
		else if (t.py < 32) { if (t.px < 100) { audioTick(true); closePen(); return; } }
		else if (t.py > 166 && t.py < 197) {
			const int i = (t.px - 13) / 29.3f;
			if (i >= 0 && i < 10) { pen.color = i; pen.eraser = false; pen.pop[i] = 1; audioTick(false); }
		} else if (t.py >= 197) {
			if (t.px < 104) { pen.size = 1 + t.px / 35; pen.size = pen.size > 3 ? 3 : pen.size; pen.pop[10] = 1; audioTick(false); }
			else if (t.px < 180) down |= KEY_X;
			else if (t.px < 242) down |= KEY_Y;
			else down |= KEY_START;
		}
	} else if (pen.down && (fabsf(x - pen.lx) > 0.3f || fabsf(y - pen.ly) > 0.3f)) {
		const float k = held & KEY_TOUCH ? 0.45f : 1, nx = pen.lx + (x - pen.lx) * k, ny = pen.ly + (y - pen.ly) * k; // der Touchscreen kennt nur ganze Punkte, das glaettet die Zacken
		penLine(pen.lx, pen.ly, nx, ny);
		pen.lx = nx; pen.ly = ny;
	}
	if (up & KEY_TOUCH) pen.down = false;
	if (pen.down) return; // mitten im Strich keine Tasten
	if (down & KEY_X) { pen.eraser = !pen.eraser; pen.pop[11] = 1; audioTick(false); }
	if (down & KEY_Y) { pen.pop[12] = 1; penUndo(); }
	if (down & KEY_START) { pen.pop[13] = 1; penClear(); }
	if (down & (KEY_L | KEY_LEFT) && pen.color) { pen.color--; pen.eraser = false; pen.pop[pen.color] = 1; }
	if (down & (KEY_R | KEY_RIGHT) && pen.color < 9) { pen.color++; pen.eraser = false; pen.pop[pen.color] = 1; }
	if (down & KEY_UP && pen.size < 3) pen.size++;
	if (down & KEY_DOWN && pen.size > 1) pen.size--;
	if (down & (KEY_A | KEY_B)) { audioTick(true); closePen(); }
}

static void notesInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	static bool began;
	if (pen.on) { penInput(down, up); return; }
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	if (down & KEY_TOUCH) began = true;
	const int all = nu.n + 2;
	int to = nu.sel;
	bool go = down & KEY_A;
	if (rep & KEY_LEFT) to--;
	if (rep & KEY_RIGHT) to++;
	if (rep & KEY_UP) to -= 2;
	if (rep & KEY_DOWN) to += to + 2 >= all && to / 2 < (all - 1) / 2 ? 1 : 2;
	if (up & KEY_TOUCH && began) {
		began = false;
		if (t.py < 32) { if (t.px < 100) down |= KEY_B; }
		else if (t.py > 198) { if (t.px < 98) go = true; else down |= t.px < 222 ? KEY_Y : KEY_X; }
		else for (int i = 0; i < all; i++) {
			float cx, cy;
			noteCard(&cx, &cy, i);
			if (fabsf(t.px - cx) > 68 || fabsf(t.py - cy) > 34) continue;
			if (i == nu.sel || i < 2) go = true;
			to = i;
		}
	}
	if (to != nu.sel && to >= 0 && to < all) { nu.sel = to; nu.sure = -1; hoverTime = 0; audioTick(false); }
	if (down & KEY_B) { if (nu.pick) cardNoteTake(0); else { mode = MODE_GRID; hoverTime = 0; } audioTick(false); return; }
	const int i = nu.sel >= 2 ? nu.list[nu.sel - 2] : -1;
	if (go) {
		if (nu.sel == 0) noteWrite(-1);
		else if (nu.sel == 1) { if (noteCount == NOTES) say(T("Alle Plätze sind voll, lösch erst eine Notiz")); else if (openPen(0)) audioTick(true); }
		else if (nu.pick) { cardNoteTake(notes[i].id); audioTick(true); }
		else if (notes[i].drawing) { if (!penSave[0].px && !(job.state == BUSY && job.type == JOB_NOTESAVE) && openPen(notes[i].id)) audioTick(true); }
		else noteWrite(i);
	} else if (nu.pick) return;
	else if (i >= 0 && down & KEY_Y) notePin(notes[i].id);
	else if (i >= 0 && down & KEY_X) { if (nu.sure == nu.sel) noteDelete(i); else { nu.sure = nu.sel; audioTick(false); } }
}
