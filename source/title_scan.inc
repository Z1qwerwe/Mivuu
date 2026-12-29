// Keep AM's full list, including hidden system titles, so an unchanged poll
// never opens any ExeFS files. Compare IDs even if the counts have not changed.
static const FS_MediaType stores[] = { MEDIATYPE_SD, MEDIATYPE_NAND };
static u64 *knownIds[2];
static u32 knownCount[2];

static int compareId(const void *a, const void *b)
{
	u64 x = *(const u64 *)a, y = *(const u64 *)b;
	return (x > y) - (x < y);
}

static bool containsId(const u64 *ids, u32 count, u64 id)
{
	return count && bsearch(&id, ids, count, sizeof id, compareId);
}

static void rememberIds(int store, u64 *ids, u32 count)
{
	free(knownIds[store]);
	knownIds[store] = ids;
	knownCount[store] = count;
}

void titlesFinishScan(TitleScan *scan, bool applied)
{
	for (int m = 0; m < 2; m++) {
		if (applied) rememberIds(m, scan->ids[m], scan->count[m]);
		else free(scan->ids[m]);
	}
	if (!applied) for (int i = 0; i < scan->added; i++) free(scan->fresh[i].icon);
	free(scan->fresh);
	free(scan->map);
	*scan = (TitleScan){0};
}

bool titlesScan(TitleScan *scan)
{
	bool changed = false;
	unsigned candidates = 0;
	for (int m = 0; m < 2; m++) {
		u32 count = 0, got = 0, after = 0;
		if (R_FAILED(AM_GetTitleCount(stores[m], &count))) goto fail;
		if (count) {
			scan->ids[m] = calloc(count, sizeof(u64));
			if (!scan->ids[m] || R_FAILED(AM_GetTitleList(&got, stores[m], count, scan->ids[m])) || got != count) goto fail;
			qsort(scan->ids[m], count, sizeof(u64), compareId);
		}
		// An install or removal may have raced the list request.
		if (R_FAILED(AM_GetTitleCount(stores[m], &after)) || count != after) goto fail;
		scan->count[m] = count;
		if (count != knownCount[m] || (count && memcmp(scan->ids[m], knownIds[m], count * sizeof(u64)))) changed = true;
		for (u32 i = 0; i < count; i++) {
			u64 id = scan->ids[m][i];
			if (!id || (i && scan->ids[m][i-1] == id)) goto fail;
			if (!containsId(knownIds[m], knownCount[m], id)) candidates++;
		}
	}
	if (!changed) goto fail;
	scan->map = calloc(gameCount + 1, sizeof(int));
	if (candidates) scan->fresh = calloc(candidates, sizeof(Item));
	if (!scan->map || (candidates && !scan->fresh)) goto fail;
	for (int i = 0; i < gameCount; i++) {
		int m = items[i].media == MEDIATYPE_SD ? 0 : 1;
		scan->map[i] = containsId(scan->ids[m], scan->count[m], items[i].id) ? scan->kept++ : -1;
	}
	for (int m = 0; m < 2; m++) {
		u32 accepted = 0;
		for (u32 i = 0; i < scan->count[m]; i++) {
			u64 id = scan->ids[m][i];
			scan->ids[m][accepted++] = id;
			if (containsId(knownIds[m], knownCount[m], id)) continue;
			Item it = { .id = id, .media = stores[m] };
			u32 cat = id >> 32;
			bool readable = false, visible;
			if (cat == 0x00040000 || cat == 0x00040002 || cat == 0x00040010)
				visible = readSmdh(&it, lang, &readable);
			else if (cat == 0x00048004 || cat == 0x00048005)
				visible = loadLegacy(&it, lang);
			else continue;
			if (!visible) {
				// Keep hidden titles, but retry incomplete installs next poll.
				if (!readable) accepted--;
				continue;
			}
			if (!it.name[0]) snprintf(it.name, sizeof it.name, "%016llX", id);
			snprintf(it.dir, sizeof it.dir, "games/%016llX", id);
			scan->fresh[scan->added++] = it;
		}
		scan->count[m] = accepted;
	}
	if (scan->kept == gameCount && !scan->added) {
		titlesFinishScan(scan, true);
		return false;
	}
	return true;
fail:
	titlesFinishScan(scan, false);
	return false;
}
