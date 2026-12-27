#include "friends.h"
#include "lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Nimbus legt fuer Pretendo ein eigenes Freunde-Konto mit der Umgebung "Test" an. Das aktive Konto bestimmt Server und Freundesliste.
Server friendsServer(void)
{
	u8 where = 0xFF, type = 0, no = 0;
	if (R_FAILED(frdInit(false))) return SERVER_UNKNOWN;
	const Result r = FRD_GetServerTypes(&where, &type, &no);
	frdExit();
	return R_FAILED(r) ? SERVER_UNKNOWN : where == NASC_PRODUCTION ? SERVER_NINTENDO : where == NASC_TESTING ? SERVER_PRETENDO : SERVER_UNKNOWN;
}

int friendsLoad(Friend *out, const char *file)
{
	int n = 0;
	memset(out, 0, sizeof *out * FRIENDS_MAX);
	if (R_SUCCEEDED(frdInit(false))) {
		static FriendKey keys[100];
		static FriendInfo info[100]; // Name und Mii. Nicht FRD_GetMiiScreenName: libctru meldet dort den zweiten Antwortpuffer nicht an, der Kernel stuerzt ab
		static FriendPresence presence[100];
		static FriendPlayingGame games[100];
		u32 count = 0;
		if (R_FAILED(FRD_GetFriendKeyList(keys, &count, 0, 100)) || count > 100) count = 0;
		bool haveInfo = count && R_SUCCEEDED(FRD_GetFriendInfo(info, keys, count, false, false));
		bool havePresence = count > 0;
		for (u32 at = 0; at < count && havePresence; at += 20) havePresence = R_SUCCEEDED(FRD_GetFriendPresence(presence + at, keys + at, count - at < 20 ? count - at : 20));
		bool haveGame = count && R_SUCCEEDED(FRD_GetFriendPlayingGame(games, keys, count));
		for (u32 i = 0; i < count; i++) {
			if (!keys[i].principalId) continue;
			Friend *f = &out[n++];
			u16 name[MII_NAME_LEN + 1] = { 0 };
			if (haveInfo) memcpy(name, info[i].screenName, sizeof info[i].screenName);
			ssize_t len = utf16_to_utf8((u8 *)f->name, name, sizeof f->name - 1);
			f->name[len > 0 ? len : 0] = 0;
			if (!f->name[0]) snprintf(f->name, sizeof f->name, "%s", T("Freund"));
			if (haveInfo && *(u8 *)&info[i].mii == 3) { f->hasMii = true; memcpy(f->mii, &info[i].mii, MII_BYTES); }
			f->online = havePresence && presence[i].isPresenceLoaded;
			if (haveGame && f->online) f->game = games[i].game.titleId;
		}
		frdExit();
	}
	FILE *f = fopen(file, "r");
	char line[64];
	while (f && n < FRIENDS_MAX && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!line[0]) continue;
		snprintf(out[n].name, sizeof out[n].name, "%s", line);
		out[n++].own = true;
	}
	if (f) fclose(f);
	return n;
}

void friendsAddOwn(const char *file, const char *name)
{
	FILE *f = fopen(file, "a");
	if (f) { fprintf(f, "%s\n", name); fclose(f); }
}

void friendsRemoveOwn(const char *file, const char *name)
{
	char line[64], (*keep)[64] = calloc(FRIENDS_MAX, 64);
	int n = 0;
	bool removed = false;
	FILE *f = keep ? fopen(file, "r") : NULL;
	while (f && n < FRIENDS_MAX && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!removed && !strncmp(line, name, 47)) { removed = true; continue; }
		strcpy(keep[n++], line);
	}
	if (f) fclose(f);
	if (removed && (f = fopen(file, "w"))) {
		for (int i = 0; i < n; i++) fprintf(f, "%s\n", keep[i]);
		fclose(f);
	}
	free(keep);
}
