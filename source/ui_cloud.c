// Carduu und Pulsuu. Teil von main.c (wird dort eingebunden), Daten und Server-Sprache stehen in cloud.c.
#define CARD_FACES 16 // mehr als cloudNet auf einmal haben will (12), sonst werfen sie sich gegenseitig raus
#define PING_MS 300000
static struct { C3D_Tex tex; char id[21]; bool tried, ok; u32 used, born; } cardFace[CARD_FACES];
static struct {
	Pulse pulse;
	bool known, told;              // told: dem Server beim Spielstart Bescheid gesagt
	u64 next;
	Card me;
	bool sent;                     // eigene Karte ist in dieser Sitzung schon angekommen
	Card got[CARD_NEW];            // beim naechsten Mal bestaetigen, sonst schickt der Server sie wieder
	int gotCount;
	char report[21];
	const char *err;
	int sel, sure, sureKey;
	float y, flip, sheen;          // flip: 0..1, von der Seite from zu side
	int from, side;                // 0 vorn, 1 Spiele, 2 Notiz
	bool pulsuu;                   // oben statt der eigenen Karte
	struct { char id[21]; enum { N_NONE, N_LOAD, N_EMPTY, N_TEXT, N_DRAWING, N_FAIL } state; C3D_Tex tex; bool hasTex; Note text; } note; // von der gewaehlten Karte, id "me": die eigene
	u64 noteNext;
	bool noteErr;                  // Hochladen hat nicht geklappt, wird wiederholt
	u32 opened, reveal;
} cl = { .sure = -1 };

static bool cloudThere(void) { return cloudHost[0]; }
static bool cloudOn(void) { return cloudThere() && cfg.online == 1; }
static const char *cardName(void) { return cfg.cardName[0] ? cfg.cardName : userName; }

static void openCards(void);
static void ownCard(void) // aus Name, Spielzeit und Erfolgen; das Mii ergaenzt der Netzwerk-Thread
{
	Card *c = &cl.me;
	unsigned all = 0;
	int best[3] = { -1, -1, -1 };
	memset(c, 0, sizeof *c);
	snprintf(c->name, sizeof c->name, "%s", cardName());
	if (!cfg.hideCountry) strcpy(c->country, consoleCountry);
	for (int i = 0; playKnown && i < gameCount; i++) {
		const unsigned m = playMinutes(i);
		all += m;
		for (int k = 0; k < 3; k++) if (m && (best[k] < 0 || m > playMinutes(best[k]))) { for (int j = 2; j > k; j--) best[j] = best[j - 1]; best[k] = i; break; }
	}
	c->hours = all / 60;
	for (int i = 0; awardCount && i < gameCount; i++) c->awards += awardCount[i].done;
	for (int k = 0; k < 3 && best[k] >= 0; k++) {
		CardGame *g = &c->games[c->gameCount++];
		g->id = items[best[k]].id;
		g->minutes = playMinutes(best[k]);
		snprintf(g->title, sizeof g->title, "%.90s", items[best[k]].name);
	}
}

static void noteOnCard(int id, bool gone) // die Notiz wurde geaendert oder geloescht
{
	if (!id || id != cfg.cardNote) return;
	if (gone) cfg.cardNote = 0;
	cfg.noteSent = false;
	cl.noteNext = 0;
	saveSettings();
}

static const char *notePack(void) // im Netzwerk-Thread: die Notiz aus net.text und net.index fuer den Server. NULL: geht nicht
{
	static char out[INK_MAX];
	char base[80];
	if (!net.index) return net.text;
	snprintf(base, sizeof base, ROOT "/notes/%d", net.index);
	u16 *px = paperPixels((ImageSrc){ base }, NOTE_W, NOTE_H);
	u8 *ink = px ? malloc(NOTE_W * NOTE_H) : NULL;
	bool ok = false;
	if (ink) {
		for (int i = 0; i < NOTE_W * NOTE_H; i++) {
			ink[i] = 255; // Rand eines Strichs, kommt gleich dran
			if (px[i] == PAPER) ink[i] = 0;
			for (int c = 0; c < 10; c++) if (px[i] == inks[c]) ink[i] = c + 1;
		}
		for (int i = 0; i < NOTE_W * NOTE_H; i++) if (ink[i] == 255) { // Papier oder die Farbe des Strichs daneben, je nachdem, was naeher ist
			const int x = i % NOTE_W, y = i / NOTE_W, R = px[i] >> 11, G = px[i] >> 6 & 31, B = px[i] & 31;
			int best = 1 << 20, to = 0;
			bool beside = false;
			for (int pass = 0; pass < 2 && !beside; pass++) for (int c = 0; c <= 10; c++) {
				bool near = !c || pass;
				for (int v = y - 2; v <= y + 2 && !near; v++) for (int u = x - 2; u <= x + 2; u++)
					if (v >= 0 && v < NOTE_H && u >= 0 && u < NOTE_W && ink[v * NOTE_W + u] == c) near = beside = true;
				if (!near) continue;
				const u16 q = c ? inks[c - 1] : PAPER;
				const int d = (R - (q >> 11)) * (R - (q >> 11)) + (G - (q >> 6 & 31)) * (G - (q >> 6 & 31)) + (B - (q & 31)) * (B - (q & 31));
				if (d < best) { best = d; to = c; }
			}
			ink[i] = 128 | to;
		}
		for (int i = 0; i < NOTE_W * NOTE_H; i++) ink[i] &= 127;
		strcpy(out, "z1");
		if (!(ok = inkPack(ink, NOTE_W, NOTE_H, out + 2, sizeof out - 2))) { // zu voll: halb so gross
			for (int y = 0; y < NOTE_H / 2; y++) for (int x = 0; x < NOTE_W / 2; x++) {
				const u8 *p = &ink[y * 2 * NOTE_W + x * 2];
				ink[y * (NOTE_W / 2) + x] = p[0] ? p[0] : p[1] ? p[1] : p[NOTE_W] ? p[NOTE_W] : p[NOTE_W + 1];
			}
			strcpy(out, "z2");
			ok = inkPack(ink, NOTE_W / 2, NOTE_H / 2, out + 2, sizeof out - 2);
		}
	}
	free(ink);
	free(px);
	return ok ? out : NULL;
}

static u32 *noteWork(const char *s) // im Netzwerk-Thread: Zeichnung vom Server als Textur, 512 x 128
{
	const int half = s[1] == '2' ? 2 : 1;
	u8 *ink = malloc(NOTE_W * NOTE_H);
	u16 *to = NULL;
	if (ink && s[1] && inkUnpack(s + 2, ink, NOTE_W / half, NOTE_H / half) && (to = calloc(512 * 128, 2)))
		for (int y = 0; y < NOTE_H; y++) for (int x = 0; x < NOTE_W; x++) {
			const int c = ink[y / half * (NOTE_W / half) + x / half], m = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
			to[((y >> 3) * 64 + (x >> 3)) * 64 + m] = c ? inks[c - 1] : PAPER;
		}
	free(ink);
	return (u32 *)to;
}

static bool noteNet(u64 now)
{
	if (cloudOn() && cl.sent && !cfg.noteSent && now >= cl.noteNext && !penSave[0].px && !(job.state != IDLE && job.type == JOB_NOTESAVE)) {
		const int i = cfg.cardNote ? noteFind(cfg.cardNote) : -1;
		cl.noteNext = now + 20000;
		net.index = i >= 0 && notes[i].drawing ? notes[i].id : 0;
		if (i >= 0) snprintf(net.text, sizeof net.text, "t%s", notes[i].text); else net.text[0] = 0;
		net.game = cfg.cardNote;
		startNet(NET_MYNOTE);
		return true;
	}
	if (mode != MODE_CARDS || !cloudOn() || frame - cl.opened < 24 || (!cl.sel && !cfg.noteSent)) return false; // erst wenn man auf einer Karte stehen bleibt
	const char *id = cl.sel ? cards[cl.sel - 1].id : "me";
	if (cl.note.state && !strcmp(cl.note.id, id)) return false;
	strcpy(cl.note.id, id);
	cl.note.state = N_LOAD;
	strcpy(net.id, cl.sel ? id : "");
	startNet(NET_NOTE);
	return true;
}

static void noteDone(void)
{
	if (net.type == NET_MYNOTE) {
		const char *r = (char *)net.data;
		if ((cl.noteErr = net.status != NET_TOO_BIG && !r)) return; // spaeter nochmal
		if (r && !strcmp(r, "card?")) { cl.sent = false; cl.next = 0; return; }
		if (net.game != cfg.cardNote) return;        // inzwischen eine andere
		if (!strcmp(cl.note.id, "me")) cl.note.state = N_NONE;
		if (r && !strcmp(r, "ok")) { cfg.noteSent = true; if (cfg.cardNote) say(T("Deine Notiz ist auf der Karte")); }
		else {
			say(r ? T("Ohne Links, Nummern, Schimpfwörter") : T("Die Zeichnung ist dafür zu voll"));
			cfg.cardNote = 0;
			cl.noteNext = 0;
		}
		saveSettings();
		return;
	}
	const char *id = cl.sel ? cards[cl.sel - 1].id : "me";
	if (strcmp(cl.note.id, id) || strcmp(net.id, cl.sel ? id : "")) { cl.note.state = N_NONE; return; }
	const char *s = (char *)net.data;
	cl.note.state = !s ? N_FAIL : !s[0] ? N_EMPTY : N_FAIL;
	if (s && s[0] == 't') {
		cl.note.text = (Note){ .id = 1 };
		snprintf(cl.note.text.text, sizeof cl.note.text.text, "%s", s + 1);
		cl.note.state = N_TEXT;
	} else if (net.pixels && (cl.note.hasTex || (cl.note.hasTex = makeTex(&cl.note.tex, 512, 128, GPU_RGB565)))) {
		memcpy(cl.note.tex.data, net.pixels, 512 * 128 * 2);
		C3D_TexFlush(&cl.note.tex);
		cl.note.state = N_DRAWING;
	}
}

static void cardNoteTake(int id) // aus Notuu zurueck, 0: keine genommen
{
	openCards();
	cl.sel = 0;
	cl.side = cl.from = 2;
	if (!id) return;
	cfg.cardNote = id;
	cfg.noteSent = false;
	cl.noteNext = 0;
	cl.note.state = N_NONE;
	saveSettings();
}

static bool cloudNet(void) // Hauptthread: braucht der Server etwas? true: Auftrag laeuft
{
	const u64 now = osGetTime();
	if (!cloudThere() || setup) return false;
	if (cfg.online == 2 && now >= cl.next) { cl.next = now + 60000; strcpy(net.id, ""); strcpy(net.text, "delete"); startNet(NET_SAY); return true; }
	if (cl.report[0]) { strcpy(net.text, "report"); snprintf(net.id, sizeof net.id, "%s", cl.report); cl.report[0] = 0; startNet(NET_SAY); return true; }
	if (cloudOn() && frame > 200 && now >= cl.next && (playKnown || frame > 900)) {
		cl.next = now + PING_MS;
		ownCard();
		net.game = !cl.sent;
		net.card = cl.me;
		memcpy(net.cards, cl.got, sizeof net.cards);
		net.count = cl.gotCount;
		startNet(NET_CLOUD);
		return true;
	}
	if (noteNet(now)) return true;
	if (mode == MODE_CARDS) for (int k = 0; k < 12; k++) { // Gesichter: erst die gewaehlte, dann was zu sehen ist
		const int i = k ? (int)roundf(cl.y) * 4 + k - 2 : cl.sel - 1;
		if (i < 0 || i >= cardCount) continue;
		bool there = false;
		for (int j = 0; j < CARD_FACES; j++) if (cardFace[j].tried && !strcmp(cardFace[j].id, cards[i].id) && (cardFace[j].ok || frame - cardFace[j].born < 900)) { there = true; cardFace[j].used = frame; } // nicht geladen: nach 15 Sekunden nochmal
		if (there) continue;
		net.card = cards[i];
		startNet(NET_CARDMII);
		return true;
	}
	return false;
}

static bool cloudNow(void) // ein Spiel startet: noch schnell Bescheid geben
{
	if (!cloudOn() || cl.told || !items[launchItem].id) return false;
	cl.told = true;
	net.card.games[0].id = items[launchItem].id;
	snprintf(net.card.games[0].title, sizeof net.card.games[0].title, "%.90s", items[launchItem].name);
	startNet(NET_NOW);
	return true;
}

static void cloudDone(void) // laeuft in finishNet
{
	if (net.type == NET_NOTE || net.type == NET_MYNOTE) { noteDone(); return; }
	if (net.type == NET_CARDMII) {
		int t = 0;
		for (int i = 0; i < CARD_FACES; i++) if (!cardFace[i].tried || (cardFace[t].tried && cardFace[i].used < cardFace[t].used)) t = i;
		for (int i = 0; i < CARD_FACES; i++) if (cardFace[i].tried && !strcmp(cardFace[i].id, net.card.id)) t = i; // zweiter Versuch
		strcpy(cardFace[t].id, net.card.id);
		cardFace[t].tried = true;
		cardFace[t].used = cardFace[t].born = frame;
		if ((cardFace[t].ok = net.pixels && cardFace[t].tex.data)) { memcpy(cardFace[t].tex.data, net.pixels, TILE * TILE * 4); C3D_TexFlush(&cardFace[t].tex); }
		return;
	}
	if (net.type == NET_SAY) {
		if (net.ok && !strcmp(net.text, "delete") && cfg.online == 2) {
			cfg.online = 3; // aus, bis man es selbst wieder einschaltet
			cl.sent = cl.known = cfg.noteSent = false; // kommt beim Wiedereinschalten neu
			cl.note.state = N_NONE;
			saveSettings();
			say(T("Deine Karte ist gelöscht"));
			if (mode == MODE_LIST && page.id == PAGE_ONLINE) fillPage();
		}
		return;
	}
	if (!cloudOn()) return;
	if (net.count == -2) { cl.sent = false; cl.next = 0; return; } // der Server kennt uns nicht mehr
	if (net.count == -3) { cfg.online = 0; saveSettings(); say(T("Dieser Name geht leider nicht")); openPage(PAGE_ONLINE); return; }
	cl.err = net.count >= 0 ? NULL : net.status == NET_NO_WIFI ? T("WLAN ist aus") : net.count == -4 ? T("Kein Mii gefunden") : T("Server nicht erreichbar");
	if (net.count < 0) { cl.next = osGetTime() + 60000; return; }
	cl.pulse = net.pulse;
	cl.known = cl.sent = true;
	memcpy(cl.got, net.cards, sizeof cl.got);
	cl.gotCount = net.count;
	for (int i = net.count - 1; i >= 0; i--) {
		char msg[160];
		if (!cardAdd(&net.cards[i])) continue;
		if (mode == MODE_CARDS && cl.sel) cl.sel++;
		const char *land = countryName(net.cards[i].country);
		snprintf(msg, sizeof msg, land[0] ? T("Neue Carduu: %s aus %s") : T("Neue Carduu: %s%s"), net.cards[i].name, land);
		say(msg);
		newsAdd(msg);
	}
	if (net.count) cardsSave();
}

// ---------------------------------------------------------------- Karte zeichnen
static int tier(unsigned hours) { return hours >= 1500 ? 3 : hours >= 500 ? 2 : hours >= 100 ? 1 : 0; }
static void tierColors(int t, float a[3], float b[3])
{
	static const float c[3][2][3] = { { { 136, 124, 230 }, { 214, 130, 214 } }, { { 58, 140, 238 }, { 78, 208, 204 } }, { { 255, 176, 62 }, { 250, 104, 104 } } };
	for (int i = 0; i < 3; i++) {
		a[i] = t < 3 ? c[t][0][i] : 160 + 90 * sinf(frame * 0.012f + i * 2.1f); // ab 1500 Stunden schillert sie
		b[i] = t < 3 ? c[t][1][i] : 160 + 90 * sinf(frame * 0.012f + 2.2f + i * 2.1f);
	}
}
static u32 between(const float *a, const float *b, float k, float alpha) { return mixed(a, b[0], b[1], b[2], k, alpha); }

static void roundRect(float x, float y, float w, float h, float r, const float *a, const float *b) // Verlauf von links nach rechts
{
	const float k = r / w;
	for (int i = 0; i < 4; i++) C2D_DrawCircleSolid(i & 1 ? x + w - r : x + r, i & 2 ? y + h - r : y + r, 0, r, between(a, b, i & 1 ? 1 - k : k, 1));
	C2D_DrawRectangle(x + r, y, 0, w - 2 * r, h, between(a, b, k, 1), between(a, b, 1 - k, 1), between(a, b, k, 1), between(a, b, 1 - k, 1));
	C2D_DrawRectSolid(x, y + r, 0, r, h - 2 * r, between(a, b, k, 1));
	C2D_DrawRectSolid(x + w - r, y + r, 0, r, h - 2 * r, between(a, b, 1 - k, 1));
}

static void faceOf(int i, float x, float y, float size) // -1: das eigene Mii
{
	const float in = size / AVATAR;
	C2D_DrawCircleSolid(x, y, 0, size / 2 + size * 0.04f, C2D_Color32(255, 255, 255, 235));
	C2D_DrawCircleSolid(x, y, 0, size / 2, C2D_Color32(226, 230, 255, 255));
	if (i < 0) { if (miiReady) texture(&miiTex, AVATAR, AVATAR, x - size / 2, y - size / 2, in, 1); else sprite(sheet_avatar_idx, x, y, size / 34, 1); return; }
	for (int k = 0; k < CARD_FACES; k++) if (cardFace[k].tried && !strcmp(cardFace[k].id, cards[i].id)) {
		cardFace[k].used = frame;
		if (cardFace[k].ok) texture(&cardFace[k].tex, AVATAR, AVATAR, x - size / 2, y - size / 2, in, fminf(1, (frame - cardFace[k].born + 1) / 12.0f));
		else sprite(sheet_avatar_idx, x, y, size / 34, 1);
		return;
	}
}

static bool cardsFresh(void) { for (int i = 0; i < cardCount; i++) if (cards[i].fresh) return true; return false; }
static const Card *cardAt(int sel) { return sel ? &cards[sel - 1] : &cl.me; }
static int installed(u64 id) { for (int i = 0; i < gameCount; i++) if (items[i].id == id) return i; return -1; }

static void sheenBand(float x, float w, float a, u32 rgb) // schraeger Lichtstreifen, bleibt innerhalb der Karte
{
	const float h = 73, lean = 34, l = -143, r = 143;
	for (int s = 0; s < 2; s++) { // weich zu beiden Seiten
		const float x0 = x + (s ? 0 : -w), x1 = x0 + w;
		if (x0 - lean < l || x1 + lean > r) continue;
		const u32 on = rgb | (u32)(255 * a) << 24, off = rgb, c0 = s ? on : off, c1 = s ? off : on;
		C2D_DrawTriangle(x0 + lean, -h, c0, x1 + lean, -h, c1, x0 - lean, h, c0, 0);
		C2D_DrawTriangle(x1 + lean, -h, c1, x1 - lean, h, c1, x0 - lean, h, c0, 0);
	}
}

static int noteOf(int sel) { return strcmp(cl.note.id, sel ? cards[sel - 1].id : "me") ? N_NONE : cl.note.state; }

static void cardNote(int sel) // Rueckseite mit dem Zettel aus Notuu
{
	static NoteLines lines;
	const int s = noteOf(sel);
	const float x = -127, y = -46, w = 254, h = w * NOTE_H / NOTE_W;
	if (s == N_DRAWING) {
		const Tex3DS_SubTexture sub = { NOTE_W, NOTE_H, 0, 1, NOTE_W / 512.0f, 0 };
		image((C2D_Image){ &cl.note.tex, &sub }, x, y, w / NOTE_W, 1);
		return;
	}
	C2D_DrawRectSolid(x, y, 0, w, h, C2D_Color32(255, 247, 214, 255));
	if (s != N_TEXT) {
		const bool set = !sel && cfg.cardNote;
		const char *t = s == N_FAIL ? T("Die Notiz lädt gerade nicht") : set && !cfg.noteSent && (cl.noteErr || cl.err) ? T("Server nicht erreichbar") : set && !cfg.noteSent ? T("Wird auf die Karte gelegt ...") : s == N_EMPTY && set ? T("Wurde entfernt, such eine andere aus") : s == N_EMPTY || (!sel && !set) ? T("Noch keine Notiz") : T("Moment ...");
		text(t, 0, !sel && !set ? 2 : 11, NORMAL, w - 16, 1, PAPER_INK);
		if (!sel && !set) text(T("Such eine aus. Alle mit deiner Karte sehen sie."), 0, 22, SMALL, w - 12, 1, PAPER_INK);
		return;
	}
	const NoteLines *l = (lines.id = -1, linesOf(&cl.note.text, &lines, 236, 6, NORMAL));
	const int show = l->n < 6 ? l->n : 6;
	for (int i = 0; i < show; i++) text(l->s[i], x + 9, 11 + (i - (show - 1) / 2.0f) * 17, NORMAL, 238, 0, PAPER_INK);
}

static void bigCard(int sel, float cx, float cy, bool first)
{
	const Card *c = cardAt(sel);
	const int age = frame - cl.reveal, t = tier(c->hours);
	const int side = cl.flip < 0.5f ? cl.from : cl.side;
	const bool secret = cl.reveal && age < 34;
	float a[3], b[3], wobble = 0.05f * sinf((frame - cl.opened) * 0.22f) * expf(-(float)(frame - cl.opened) / 14), jump = 0;
	char line[120];
	if (cl.reveal && age < 46) { // neue Karte: zittert, dreht sich um, Funken
		if (age < 24) wobble += 0.05f * age / 24 * sinf(age * 1.3f);
		else jump = sinf(fminf(1, (age - 24) / 20.0f) * 3.14159f);
	}
	const float half = cl.reveal && age >= 24 && age < 44 ? cosf((age - 24) / 20.0f * 3.14159f) : 1; // eine halbe Drehung, in der Mitte wird getauscht
	const float squeeze = fmaxf(0.02f, fabsf(half * cosf(cl.flip * 3.14159f))), size = (0.9f + 0.1f * easeBack((frame - cl.opened) / 16.0f)) * (1 + 0.08f * jump);
	tierColors(t, a, b);
	C2D_ViewReset();
	C2D_ViewTranslate(cx + 5 * eye, cy - 10 * jump);
	C2D_ViewRotate(wobble);
	C2D_ViewScale(size * squeeze, size);
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, 0.8f);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(extra, extra_shadow_idx), -189, -96, 0, &tint, 2.25f, 1.16f);
	if (secret) { // Rueckseite vom Stapel
		const float n0[3] = { 58, 52, 104 }, n1[3] = { 104, 78, 160 };
		roundRect(-145, -73, 290, 146, 14, n0, n1);
		for (int i = 0; i < 3; i++) tinted(extra_pulse_idx, 0, 0, 0.35f + i * 0.2f, 0.35f + i * 0.2f, 0, C2D_Color32(255, 255, 255, 60));
		text("?", 0, 0, TITLE, 100, 1, WHITE);
	} else {
		roundRect(-145, -73, 290, 146, 14, a, b);
		tinted(extra_glow_idx, -84, 4, 2.4f, 1.5f, 0, C2D_Color32(255, 255, 255, 70));
		const u32 faint = C2D_Color32(255, 255, 255, 190);
		text("Carduu", -132, -58, SMALL, 90, 0, faint);
		if (sel) snprintf(line, sizeof line, "#%d", cardCount - sel + 1); else snprintf(line, sizeof line, "%s", T("Deine Karte"));
		text(line, 132, -58, SMALL, 110, 2, faint);
		if (side == 2) cardNote(sel);
		else if (!side) {
			faceOf(sel - 1, -84, 6, 92);
			const bool big = textWidth(c->name, TITLE) < 160;
			text(c->name, -26, -26, big ? TITLE : NORMAL, 162, 0, WHITE);
			const char *land = countryName(c->country);
			text(land, -26, 0, NORMAL, 162, 0, C2D_Color32(255, 255, 255, 225));
			snprintf(line, sizeof line, T("%u Std. gespielt"), c->hours);
			text(line, -26, 26, SMALL, 162, 0, WHITE);
			snprintf(line, sizeof line, T("%u Erfolge"), c->awards);
			text(line, -26, 44, SMALL, 162, 0, WHITE);
			if (noteOf(sel) >= N_TEXT && cl.note.state != N_FAIL) { // hier haengt eine Notiz dran
				C2D_DrawCircleSolid(122, 52, 0, 12, C2D_Color32(255, 255, 255, 235));
				tinted(extra_i_text_idx, 122, 52, 0.6f, 0.6f, 0, between(a, b, 0.9f, 1));
			}
		} else {
			text(c->gameCount ? T("Meistgespielt") : T("Noch nichts gespielt"), 0, -40, NORMAL, 260, 1, WHITE);
			for (int i = 0; i < c->gameCount; i++) {
				const int at = installed(c->games[i].id);
				const float y = -14 + i * 30;
				char time[40];
				C2D_DrawRectSolid(-128, y - 13, 0, 256, 26, C2D_Color32(255, 255, 255, 46));
				if (at >= 0) art(at, -113, y, 22, false, 1); else tinted(extra_dot_idx, -113, y, 2, 2, 0, faint);
				playText(time, sizeof time, c->games[i].minutes);
				text(time, 122, y, SMALL, 90, 2, WHITE);
				text(at >= 0 ? items[at].name : c->games[i].title, -96, y, SMALL, 126, 0, WHITE);
			}
		}
		if (first) { // Neigung des 3DS bewegt den Glanz
			accelVector v = { 0 };
			hidAccelRead(&v);
			cl.sheen += (v.x * 0.5f - cl.sheen) * 0.1f;
		}
		const float sweep = fmodf(frame * 1.1f + cl.sheen + 4000, 420) - 210;
		sheenBand(sweep, 26, 0.26f, 0xFFFFFF);
		if (t >= 2) { sheenBand(sweep - 46, 14, 0.2f, 0xB4F0FF); sheenBand(sweep + 46, 14, 0.2f, 0xFFD2B4); }
	}
	C2D_ViewReset();
	if (cl.reveal && age >= 32 && age < 80) {
		const float k = (age - 32) / 48.0f;
		C2D_ViewTranslate(7 * eye, 0);
		tinted(extra_pulse_idx, cx, cy, 1 + 1.5f * ease(k), 1 + 1.5f * ease(k), 0, C2D_Color32(255, 255, 255, 200 * (1 - k)));
		for (int i = 0; i < 22; i++) {
			const float w = i * 0.2856f, r = (60 + i * 37 % 110) * ease(k) + 60;
			tinted(extra_dot_idx, cx + cosf(w) * r * 1.4f, cy + sinf(w) * r * 0.8f + 40 * k * k, 1.6f * (1 - k) + 0.3f, 1.6f * (1 - k) + 0.3f, 0, between(a, b, i / 21.0f, 1 - k));
		}
		C2D_ViewReset();
	}
}

static void drawPulseTop(void);
static void drawCardsTop(bool first)
{
	if (first) {
		cl.flip += (1 - cl.flip) * 0.16f;
		if (cl.sel && cards[cl.sel - 1].fresh && frame - cl.opened > 20 && !cl.reveal) { cl.reveal = frame; audioTick(true); }
		if (cl.reveal && frame - cl.reveal == 40 && cl.sel) { cards[cl.sel - 1].fresh = false; cardsSave(); }
		if (cl.reveal && frame - cl.reveal > 90) cl.reveal = 0;
	}
	if (cl.pulsuu) { drawPulseTop(); return; }
	bigCard(cl.sel, 200, 112, first);
	if (cl.sel) {
		char day[60], line[90];
		strftime(day, sizeof day, english ? "%b %d, %Y" : "%d.%m.%Y", localtime(&cards[cl.sel - 1].when));
		snprintf(line, sizeof line, T("Getroffen am %s"), day);
		text(line, 20, 212, SMALL, 235, 0, SOFT);
	} else if (cl.err) text(cl.err, 20, 212, SMALL, 235, 0, SOFT);
}

static void drawCards(void)
{
	const int all = cardCount + 1, rows = (all + 3) / 4, row = cl.sel / 4;
	static int top4;
	if (row < top4) top4 = row;
	if (row > top4 + 1) top4 = row - 1;
	if (top4 > rows - 2) top4 = rows > 2 ? rows - 2 : 0;
	cl.y += (top4 - cl.y) * 0.25f;
	char line[60];
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	snprintf(line, sizeof line, cardCount == 1 ? T("Carduu  ·  1 Karte") : T("Carduu  ·  %d Karten"), cardCount);
	text(line, 208, 17, NORMAL, 190, 1, INK);
	panel(2, 318);
	clip(34, 188);
	for (int i = 0; i < all; i++) {
		const float cx = 53 + i % 4 * 71, cy = 68 + (i / 4 - cl.y) * 72;
		if (cy < -10 || cy > 230) continue;
		const float in = easeBack(((int)(frame - cl.opened) - i % 8) / 16.0f), k = 0.7f + 0.3f * in;
		float a[3], b[3];
		const bool fresh = i && cards[i - 1].fresh;
		tierColors(tier(cardAt(i)->hours), a, b);
		sprite(sheet_cardT_idx, cx, cy, k, 1);
		C2D_DrawRectangle(cx - 28 * k, cy - 28 * k, 0, 56 * k, 56 * k, between(a, b, 0, 1), between(a, b, 0.7f, 1), between(a, b, 0.4f, 1), between(a, b, 1, 1));
		if (fresh) text("?", cx, cy, TITLE, 50, 1, WHITE); else faceOf(i - 1, cx, cy + 1, 42 * k);
		sprite(sheet_frameT_idx, cx, cy, k, 1);
		if (i == cl.sel) ring(sheet_ringAT_idx, sheet_ringBT_idx, cx, cy, k);
	}
	if (!cardCount) {
		text(T("Noch keine Karten."), 160, 128, NORMAL, 280, 1, SOFT);
		text(cloudOn() ? T("Neue kommen von selbst, bis zu drei am Tag.") : T("Ausgeschaltet"), 160, 148, SMALL, 290, 1, SOFT);
	}
	clipOff();
	if (rows > 2) C2D_DrawRectSolid(311, 42 + (140 - 280.0f / rows) * cl.y / (rows - 2), 0, 3, 280.0f / rows, C2D_Color32(160, 150, 220, 200));
	footer('A', T("Umdrehen"), 16);
	if (!cl.sel && cl.side == 2) { footer('Y', T("Aussuchen"), 114); if (cfg.cardNote) footer('X', T("Entfernen"), 236); }
	else if (!cl.sel) { footer('Y', T("Einstellen"), 114); footer('X', cl.pulsuu ? T("Karte") : "Pulsuu", 236); }
	else {
		footer('Y', cl.sure == cl.sel && cl.sureKey == 'Y' ? T("Wirklich?") : T("Melden"), 114);
		footer('X', cl.sure == cl.sel && cl.sureKey == 'X' ? T("Wirklich?") : T("Entfernen"), 236);
	}
}

static void openCards(void)
{
	if (!cloudOn() && !cardCount) { openPage(PAGE_ONLINE); return; }
	mode = MODE_CARDS;
	cl.sel = 0;
	for (int i = cardCount; i > 0; i--) if (cards[i - 1].fresh) cl.sel = i; // zuerst die neueste, die man noch nicht kennt
	cl.y = 0;
	cl.flip = 1;
	cl.from = cl.side = 0;
	cl.pulsuu = false;
	cl.sure = -1;
	cl.reveal = 0;
	cl.opened = frame;
	toastTime = 0;
	ownCard();
	hoverTime = 0;
	audioStopHover();
}

static void cardsInput(u32 rep, u32 down, u32 up)
{
	static touchPosition t;
	static bool began;
	if (hidKeysHeld() & KEY_TOUCH) hidTouchRead(&t);
	if (down & KEY_TOUCH) began = true;
	const int all = cardCount + 1;
	int to = cl.sel;
	bool go = down & KEY_A;
	if (rep & KEY_LEFT) to--;
	if (rep & KEY_RIGHT) to++;
	if (rep & KEY_UP) to -= 4;
	if (rep & KEY_DOWN) to = to + 4 < all ? to + 4 : to / 4 < (all - 1) / 4 ? all - 1 : to;
	if (up & KEY_TOUCH && began) {
		began = false;
		if (t.py < 32) { if (t.px < 100) down |= KEY_B; }
		else if (t.py > 198) { if (t.px < 98) go = true; else down |= t.px < 222 ? KEY_Y : KEY_X; }
		else {
			const int i = (int)((t.py - 34) / 72 + roundf(cl.y)) * 4 + (t.px - 18) / 71;
			if (t.px >= 18 && t.px < 302 && i < all) { if (i == cl.sel) go = true; else to = i; }
		}
	}
	if (to != cl.sel && to >= 0 && to < all && !(cl.reveal && frame - cl.reveal < 42)) { cl.sel = to; cl.sure = -1; cl.pulsuu = false; cl.from = cl.side = 0; cl.flip = 1; cl.reveal = 0; cl.opened = frame - 8; audioTick(false); }
	if (down & KEY_B) { mode = MODE_GRID; hoverTime = 0; audioTick(false); return; }
	if (go && !cl.reveal) { cl.pulsuu = false; cl.from = cl.side; cl.side = (cl.side + 1) % (!cl.sel || noteOf(cl.sel) == N_TEXT || noteOf(cl.sel) == N_DRAWING ? 3 : 2); cl.flip = 0; audioTick(true); return; }
	const char key = down & KEY_Y ? 'Y' : down & KEY_X ? 'X' : 0;
	if (!key || cl.reveal) return;
	if (!cl.sel && cl.side == 2) { // die eigene Notiz
		if (key == 'Y') { openNotes("", cfg.cardNote); nu.pick = true; }
		else if (cfg.cardNote) { noteOnCard(cfg.cardNote, true); cl.note.state = N_NONE; say(T("Notiz von der Karte genommen")); }
		audioTick(true);
		return;
	}
	if (!cl.sel) { if (key == 'Y') { audioTick(true); openPage(PAGE_ONLINE); } else { cl.pulsuu = !cl.pulsuu; cl.opened = frame - 8; audioTick(true); } return; }
	if (cl.sure != cl.sel || cl.sureKey != key) { cl.sure = cl.sel; cl.sureKey = key; audioTick(false); return; }
	if (key == 'Y') { snprintf(cl.report, sizeof cl.report, "%s", cards[cl.sel - 1].id); say(T("Gemeldet und entfernt")); }
	cardRemove(cl.sel - 1);
	cardsSave();
	cl.sure = -1;
	if (cl.sel > cardCount) cl.sel = cardCount;
	audioTick(true);
}

// ---------------------------------------------------------------- Pulsuu
static const char *pulseTitle(int i) { const int at = installed(cl.pulse.game[i].id); return at >= 0 ? items[at].name : cl.pulse.game[i].title; }

static float heart(float t) { t = fmodf(t, 1); return t < 0.1f ? 0 : t < 0.16f ? (t - 0.1f) * 40 : t < 0.24f ? 2.4f - (t - 0.16f) * 62 : t < 0.32f ? -2.6f + (t - 0.24f) * 40 : t < 0.38f ? 0.6f - (t - 0.32f) * 10 : 0; }

static void drawPulseTop(void)
{
	char line[120];
	if (!cloudOn()) { headline("Pulsuu", 104); text(cloudThere() ? T("Sieh, was gerade auf echten 3DS gespielt wird") : T("Kommt bald"), 200, 136, NORMAL, 360, 1, SOFT); return; }
	if (!cl.known) { headline("Pulsuu", 104); text(cl.err ? cl.err : T("Verbinde ..."), 200, 136, NORMAL, 340, 1, SOFT); return; }
	const float page[3] = { lookDark ? 44 : 252, lookDark ? 44 : 251, lookDark ? 60 : 255 };
	roundRect(28, 40, 344, 160, 16, page, page);
	snprintf(line, sizeof line, "%d", cl.pulse.online);
	text(line, 200, 60, TITLE, 300, 1, INK);
	snprintf(line, sizeof line, T("gerade online, %d heute"), cl.pulse.today);
	text(line, 200, 82, SMALL, 300, 1, SOFT);
	for (int i = 0; i < 70; i++) { // Herzschlag laeuft durch
		const float x = 60 + i * 4, p = fmodf(frame * 0.011f, 1.25f) * 70 - i, a = p < 0 ? 0.12f : fmaxf(0.12f, 1 - p / 45);
		C2D_DrawLine(x, 104 - 5 * heart(i / 35.0f), between((float[]){ 255, 110, 150 }, (float[]){ 130, 110, 255 }, i / 70.0f, a), x + 4, 104 - 5 * heart((i + 1) / 35.0f), between((float[]){ 255, 110, 150 }, (float[]){ 130, 110, 255 }, (i + 1) / 70.0f, a), 2.5f, 0);
	}
	int shown = 0;
	for (int i = 0; i < cl.pulse.count && shown < 4; i++) {
		const char *name = pulseTitle(i);
		if (!name[0]) continue;
		const float y = 126 + shown * 19, w = 226.0f * cl.pulse.game[i].players / cl.pulse.game[0].players * ease(((mode == MODE_CARDS ? (int)(frame - cl.opened) : hoverTime) - shown * 4) / 24.0f);
		const int at = installed(cl.pulse.game[i].id);
		C2D_DrawRectSolid(60, y - 8, 0, w, 16, C2D_Color32(150, 130, 255, lookDark ? 90 : 60));
		if (at >= 0) art(at, 48, y, 16, false, 1); else tinted(extra_dot_idx, 48, y, 1.5f, 1.5f, 0, C2D_Color32(255, 110, 150, 255));
		text(name, 66, y, SMALL, 230, 0, INK);
		snprintf(line, sizeof line, "%d", cl.pulse.game[i].players);
		text(line, 344, y, NORMAL, 60, 2, INK);
		shown++;
	}
	if (!shown) text(T("Gerade spielt niemand"), 200, 140, NORMAL, 300, 1, SOFT);
}

static void pulseCell(float x, float cx, float cy, float z, bool compact)
{
	const float beat = 1 + 0.45f * fmaxf(0, heart(frame * 0.011f)) / 2.4f;
	const u32 green = C2D_Color32(74, 214, 140, 255);
	char line[80];
	if (!cloudOn() || !cl.known) {
		text("Pulsuu", cx, compact ? cy : cy - 8 * z, NORMAL, compact ? 80 : 118 * z, 1, INK);
		if (!compact) text(!cloudThere() ? T("Kommt bald") : !cloudOn() ? T("Ausgeschaltet") : cl.err ? cl.err : T("Verbinde ..."), cx, cy + 10 * z, SMALL, 120 * z, 1, SOFT);
		return;
	}
	snprintf(line, sizeof line, "%d", cl.pulse.online);
	const float dx = compact ? x + 16 : x + 16 * z, dy = compact ? cy : cy - 13 * z;
	C2D_DrawCircleSolid(dx, dy, 0, 7 * beat * fmaxf(1, z), (green & 0xFFFFFF) | 0x40000000);
	C2D_DrawCircleSolid(dx, dy, 0, 4 * fmaxf(1, z), green);
	const float w = text(line, dx + 12 * fmaxf(1, z), dy, NORMAL, 60 * z, 0, INK);
	if (compact) return;
	text(T("online"), dx + 12 * z + w + 5 * z, dy + z, SMALL, 60 * z, 0, SOFT);
	int have[PULSE_GAMES], n = 0;
	for (int i = 0; i < cl.pulse.count; i++) if (pulseTitle(i)[0]) have[n++] = i;
	if (!n) { text(T("Gerade spielt niemand"), x + 9 * z, cy + 10 * z, SMALL, 118 * z, 0, SOFT); return; }
	const int t = frame % 260, i = have[frame / 260 % n]; // ein Spiel nach dem anderen
	const float a = fminf(1, fminf(t / 16.0f, (260 - t) / 16.0f)), up = (1 - fminf(1, t / 16.0f)) * 6 * z;
	text(pulseTitle(i), x + 9 * z, cy + 7 * z + up, SMALL, 116 * z, 0, (INK & 0xFFFFFF) | (u32)(255 * a) << 24);
	snprintf(line, sizeof line, cl.pulse.game[i].players == 1 ? T("1 spielt gerade") : T("%d spielen gerade"), cl.pulse.game[i].players);
	text(line, x + 9 * z, cy + 20 * z + up, SMALL, 116 * z, 0, (SOFT & 0xFFFFFF) | (u32)(255 * a) << 24);
}

static void carduuCell(float cx, float cy, float k, float z)
{
	const Card *c = cardCount ? &cards[0] : &cl.me;
	float a[3], b[3];
	int fresh = 0;
	char n[12];
	for (int i = 0; i < cardCount; i++) fresh += cards[i].fresh;
	tierColors(tier(c->hours), a, b);
	C2D_DrawRectangle(cx - 28 * k, cy - 28 * k, 0, 56 * k, 56 * k, between(a, b, 0, 1), between(a, b, 0.7f, 1), between(a, b, 0.4f, 1), between(a, b, 1, 1));
	for (int i = 0; i < 2; i++) { // zwei Karten auf dem Stapel
		const float w = 15 * k, h = 20 * k, x = cx + (i ? 4 : -6) * k, y = cy + (i ? 1 : -3) * k + 1.2f * k * sinf(frame * 0.03f + i);
		C2D_DrawRectSolid(x - w, y - h * 0.8f, 0, 2 * w * 0.8f, h * 1.6f, C2D_Color32(255, 255, 255, i ? 240 : 120));
	}
	text("?", cx + 1 * k, cy + 1 * k, NORMAL, 30 * k, 1, between(a, b, 0.5f, 1));
	snprintf(n, sizeof n, "%d", fresh ? fresh : cardCount);
	if (!cardCount) return;
	const float bx = cx + 19 * k, by = cy - 19 * k;
	C2D_DrawCircleSolid(bx, by, 0, 9 * fmaxf(1, z), fresh ? C2D_Color32(255, 90, 120, 255) : C2D_Color32(40, 36, 72, 200));
	text(n, bx, by, SMALL, 16 * fmaxf(1, z), 1, WHITE);
}
