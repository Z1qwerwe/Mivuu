// The worker reads AM and new icons. Only the UI thread can move item indices.
// A picker, drag, pending launch or artwork download still owns its indices.
static bool canRefreshTitles(void)
{
#ifdef MIVUU_RESIDENT
	if (session.prompt || powerVisible || motion != STILL || residentRedrawing()) return false;
#endif
	return !setup && mode == MODE_GRID && launchItem < 0 && drag.cell < 0 && !(hidKeysHeld() & KEY_TOUCH)
		&& !saveData && !anim.want && (net.state == IDLE || (net.type != NET_AUTO && net.type != NET_ANIM));
}

// Grow before changing any logical sizes. A failed allocation leaves the old
// grid usable and the same change will be picked up by the next poll.
static bool reserveTitles(int count)
{
	int cap = count + PICTURES + FOLDERS + 8 + NOTES;
	if (cap > cellCap) {
		for (int v = 0; v <= FOLDERS; v++) {
			Cell *p = realloc(lists[v].c, cap * sizeof(Cell));
			if (!p) return false;
			lists[v].c = p;
		}
		u8 *p = realloc(taken, cap * 4 + 4);
		if (!p) return false;
		taken = p;
		cellCap = cap;
	}
	if (count > gameCount) {
		Item *p = realloc(items, (count + DOCK + PICTURES + FOLDERS + 2) * sizeof(Item));
		if (!p) return false;
		items = p;
	}
	return true;
}

static bool applyTitles(TitleScan *scan)
{
	int count = scan->kept + scan->added, delta = count - gameCount;
	int dock = inDock() ? sel - cellCount : -1;
	if (!reserveTitles(count)) return false;
	for (int v = 0; v <= FOLDERS; v++) {
		int out = 0;
		for (int i = 0; i < lists[v].n; i++) {
			Cell c = lists[v].c[i];
			if (c.kind == CELL_TITLE) {
				c.item = scan->map[c.item];
				if (c.item < 0) continue;
			} else if (c.kind == CELL_FOLDER || c.kind == CELL_PICTURE) c.item += delta;
			if (v == view && i == sel) sel = out;
			if (v == view && i == lastCell) lastCell = out;
			if (!v && view && i == rootSel) rootSel = out;
			lists[v].c[out++] = c;
		}
		lists[v].n = out;
	}
	for (int i = 0; i < gameCount; i++) {
		if (scan->map[i] < 0) free(items[i].icon);
		else items[scan->map[i]] = items[i];
	}
	// Move dock, widgets, folders, theme and the live cartridge together.
	memmove(items + count, items + gameCount, (CARD_ITEM + 1 - gameCount) * sizeof(Item));
	if (scan->added) memcpy(items + scan->kept, scan->fresh, scan->added * sizeof(Item));
	gameCount = count;
#ifdef MIVUU_RESIDENT
	pendingItem = -1;
#endif
	int active = view;
	view = 0;
	for (int i = scan->kept; i < count; i++) {
		addCell(cellCount, CELL_TITLE, i);
		char msg[160];
		snprintf(msg, sizeof msg, T("Neu installiert: %s"), items[i].name);
		newsAdd(msg);
	}
	view = active;
	layout(true);
	if (lastCell >= cellCount) lastCell = cellCount ? cellCount - 1 : 0;
	if (dock >= 0) sel = cellCount + dock;
	else if (sel >= cellCount) sel = lastCell;
	scrollTarget = fminf(scrollTarget, maxScroll());
	if (!inDock()) showCell(sel);
	scroll = scrollTarget;
	findResume();
	saveLayout();

	free(dirKnown);
	dirKnown = calloc(CARD_ITEM + 1, 1);
	free(playIds);
	playIds = malloc((gameCount + 1) * sizeof *playIds);
	if (playIds) {
		for (int i = 0; i < gameCount; i++) playIds[i] = items[i].id;
		playIds[gameCount] = items[CARD_ITEM].id;
	}
	free(awardCount);
	awardCount = NULL;
	startAsked = playKnown = false;
	for (int i = 0; i < slotCount; i++) slots[i].loaded = false;
	for (int i = 0; i < 2; i++) {
		scenes[i].item = -1;
		scenes[i].hasLogo = scenes[i].hasBg = false;
	}
	playBusy(true);
	for (int k = 0; k < ART_KINDS; k++) play3[k].has = false;
	playBusy(false);
	audioStopHover();
	hoverTime = 0;
	sceneAsked = soundAsked = false;
	foldersDone = false;
	return true;
}

static void finishTitleScan(void)
{
	if (!job.custom) return;
	bool applied = false;
	if (canRefreshTitles() && !LightLock_TryLock(&folderLock)) {
		applied = applyTitles(&job.scan);
		LightLock_Unlock(&folderLock);
	}
	titlesFinishScan(&job.scan, applied);
}
