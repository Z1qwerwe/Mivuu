// Server for Carduu (player cards) and Pulsuu (what is being played right now). Cloudflare Worker with a D1 database.
// Stored per player: the card, the game being played and when they were last here. No accounts, no IP addresses, no raw keys.
const DAY = 86400, NEW_PER_DAY = 3, PER_REPLY = 5, HIDE_AT = 3, KEEP_DAYS = 60;
const OPEN_FOR = 12 * 60, PLAYS_FOR = 3 * 3600, STATS_FOR = 5 * 60;

const TABLES = [
	`CREATE TABLE IF NOT EXISTS players (pid TEXT PRIMARY KEY, name TEXT, mii TEXT, country TEXT, games TEXT, hours INTEGER, awards INTEGER,
		seen INTEGER, tid TEXT, title TEXT, since INTEGER, hidden INTEGER DEFAULT 0, day INTEGER DEFAULT 0, given INTEGER DEFAULT 0)`,
	`CREATE INDEX IF NOT EXISTS players_seen ON players (seen)`,
	`CREATE TABLE IF NOT EXISTS met (owner TEXT, other TEXT, at INTEGER, sent INTEGER DEFAULT 0, PRIMARY KEY (owner, other))`,
	`CREATE INDEX IF NOT EXISTS met_other ON met (other)`,
	`CREATE TABLE IF NOT EXISTS reports (pid TEXT, by TEXT, PRIMARY KEY (pid, by))`,
	`CREATE TABLE IF NOT EXISTS notes (pid TEXT PRIMARY KEY, body TEXT)`,
	`CREATE TABLE IF NOT EXISTS stats (id INTEGER PRIMARY KEY, at INTEGER, body TEXT)`,
];
let ready;
const setup = db => ready ??= db.batch(TABLES.map(t => db.prepare(t))).catch(e => { ready = undefined; throw e; });

// ---------------------------------------------------------------- input
const BAD = /fuck|(?<![oia])shit|cunt|bitch|nigg|fagg|porn|hitler|nazi|fotze|^hure|wichs|schlampe|arschl|penis|vagina|pussy|dick(?!e)|whore|slut/;
const PLAIN = { 0: 'o', 1: 'i', 3: 'e', 4: 'a', 5: 's', 7: 't', '@': 'a', $: 's', '!': 'i' };
export const rude = s => BAD.test(s.normalize('NFKD').toLowerCase().replace(/[013457@$!]/g, c => PLAIN[c]).replace(/[^a-z]/g, ''));
const clean = (s, max) => typeof s === 'string' ? [...s.normalize('NFC').replace(/[\p{C}\p{Z}|;~]+/gu, ' ').trim()].slice(0, max).join('') : '';
const number = (n, max) => Number.isFinite(n) ? Math.min(max, Math.max(0, Math.floor(n))) : 0;
const TID = /^0004[0-9a-f]{12}$/;

function card(c) { // null: not acceptable
	const name = clean(c?.name, 10);
	if (!name || rude(name) || !/^[0-9a-f]{94}$/.test(c.mii)) return null;
	const games = (Array.isArray(c.games) ? c.games : []).slice(0, 3)
		.map(g => ({ tid: g?.[0], title: clean(g?.[1], 40), min: number(g?.[2], 6e6) }))
		.filter(g => TID.test(g.tid) && g.title && !rude(g.title));
	return { name, mii: c.mii, country: /^[A-Z]{2}$/.test(c.country) ? c.country : '', games: games.map(g => `${g.tid};${g.min};${g.title}`).join('~'), hours: number(c.hours, 99999), awards: number(c.awards, 9999) };
}

// The note on a card: "t" + text, or "z1"/"z2" + a drawing (full or half size, packed by inkPack in cloud.c). null: not acceptable
function note(s) {
	if (s === '') return '';
	if (typeof s !== 'string') return null;
	if (s[0] === 'z') return /^z[12][\w-]{1,7000}$/.test(s) ? s : null;
	if (s[0] !== 't') return null;
	const text = s.slice(1).split('\n').slice(0, 8).map(l => clean(l, 200)).join('\n').trim().slice(0, 200);
	const link = /https?:|www\.|[a-z0-9]\.(com|net|org|gg|de|at|ch|io|me|tv|link|app|xyz)\b|@|discord|snap|insta|tele?gram|whats/i;
	return text && !rude(text) && !link.test(text) && !/\d{6}/.test(text.replace(/[\s().\/+-]/g, '')) ? 't' + text : null; // no links, no phone numbers
}

async function idOf(key) {
	if (!/^[0-9a-f]{32}$/.test(key)) return null;
	const h = await crypto.subtle.digest('SHA-256', new TextEncoder().encode('mivuu ' + key));
	return [...new Uint8Array(h, 0, 10)].map(b => b.toString(16).padStart(2, '0')).join('');
}

// ---------------------------------------------------------------- pulse
async function pulse(db, now) { // counted at most every five minutes, everybody else gets the same answer
	const old = await db.prepare('SELECT at, body FROM stats WHERE id = 1').first();
	if (old && now - old.at < STATS_FOR) return old.body;
	const [on, today, top] = await db.batch([
		db.prepare('SELECT COUNT(*) n FROM players WHERE seen > ?1 AND (seen > ?2 OR tid IS NOT NULL)').bind(now - PLAYS_FOR, now - OPEN_FOR),
		db.prepare('SELECT COUNT(*) n FROM players WHERE seen > ?').bind(now - DAY),
		db.prepare('SELECT tid, title, COUNT(*) n FROM players WHERE seen > ? AND tid IS NOT NULL GROUP BY tid ORDER BY n DESC, tid LIMIT 5').bind(now - PLAYS_FOR),
	]);
	// a title only one person has sent could be anything, so the 3DS then shows its own name for it or leaves it out
	const body = [`pulse\t${on.results[0].n}\t${today.results[0].n}`, ...top.results.map(g => `game\t${g.tid}\t${g.n}\t${g.n > 1 ? g.title : ''}`)].join('\n');
	await db.prepare('INSERT INTO stats (id, at, body) VALUES (1, ?1, ?2) ON CONFLICT (id) DO UPDATE SET at = ?1, body = ?2').bind(now, body).run();
	return body;
}

// ---------------------------------------------------------------- cards
async function meet(db, me, now) { // a few new people per day, both sides get a card
	const today = Math.floor(now / DAY), left = NEW_PER_DAY - (me.day === today ? me.given : 0);
	if (left <= 0) return;
	const from = [...crypto.getRandomValues(new Uint8Array(10))].map(b => b.toString(16).padStart(2, '0')).join('');
	const find = (sign, n) => db.prepare(`SELECT pid FROM players p WHERE pid ${sign} ?1 AND seen > ?2 AND hidden = 0 AND name IS NOT NULL AND pid <> ?3
		AND NOT EXISTS (SELECT 1 FROM met WHERE owner = ?3 AND other = p.pid) ORDER BY pid LIMIT ?4`).bind(from, now - 14 * DAY, me.pid, n).all();
	let found = (await find('>=', left)).results;
	if (found.length < left) found = found.concat((await find('<', left - found.length)).results);
	if (!found.length) return;
	const add = db.prepare('INSERT OR IGNORE INTO met (owner, other, at) VALUES (?, ?, ?)');
	await db.batch([...found.flatMap(f => [add.bind(me.pid, f.pid, now), add.bind(f.pid, me.pid, now)]),
		db.prepare('UPDATE players SET day = ?1, given = CASE WHEN day = ?1 THEN given ELSE 0 END + ?2 WHERE pid = ?3').bind(today, found.length, me.pid)]);
}

async function newCards(db, pid, got) { // stays "not sent" until the 3DS has confirmed it
	if (got.length) await db.batch(got.map(o => db.prepare('UPDATE met SET sent = 1 WHERE owner = ? AND other = ?').bind(pid, o)));
	const r = await db.prepare(`SELECT p.*, m.at FROM met m JOIN players p ON p.pid = m.other WHERE m.owner = ? AND m.sent = 0 AND p.hidden = 0 AND p.name IS NOT NULL
		ORDER BY m.at LIMIT ?`).bind(pid, PER_REPLY).all();
	return r.results.map(c => ['card', c.pid, c.at, c.name, c.mii, c.country, c.hours, c.awards, c.games].join('\t'));
}

async function ping(db, pid, b, now) {
	const old = await db.prepare('SELECT * FROM players WHERE pid = ?').bind(pid).first();
	const c = b.card ? card(b.card) : null;
	const tid = TID.test(b.now?.[0]) ? b.now[0] : null, title = tid ? clean(b.now[1], 40) : null;
	if (b.card && !c) return 'refused';
	if (!old && !c) return 'card?';
	if (c) await db.prepare(`INSERT INTO players (pid, name, mii, country, games, hours, awards, seen) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)
		ON CONFLICT (pid) DO UPDATE SET name = ?2, mii = ?3, country = ?4, games = ?5, hours = ?6, awards = ?7`)
		.bind(pid, c.name, c.mii, c.country, c.games, c.hours, c.awards, now).run();
	await db.prepare('UPDATE players SET seen = ?, tid = ?, title = ? WHERE pid = ?').bind(now, tid, title && !rude(title) ? title : null, pid).run();
	if (tid) return 'ok'; // a game is starting, the 3DS is not waiting for more
	await meet(db, old ?? { pid, day: 0, given: 0 }, now);
	const got = (Array.isArray(b.got) ? b.got : []).filter(o => /^[0-9a-f]{20}$/.test(o)).slice(0, PER_REPLY);
	return [await pulse(db, now), ...await newCards(db, pid, got)].join('\n');
}

async function report(db, pid, other) {
	const known = await db.prepare('SELECT 1 FROM met WHERE owner = ? AND other = ?').bind(pid, other).first(); // only people whose card you have
	if (!known) return 'ok';
	await db.batch([db.prepare('DELETE FROM notes WHERE pid = ?').bind(other), // a reported note is gone at once
		db.prepare('INSERT OR IGNORE INTO reports (pid, by) VALUES (?, ?)').bind(other, pid),
		db.prepare('UPDATE players SET hidden = 1 WHERE pid = ?1 AND (SELECT COUNT(*) FROM reports WHERE pid = ?1) >= ?2').bind(other, HIDE_AT)]);
	return 'ok';
}

async function readNote(db, pid, other) { // your own, or that of somebody whose card you have
	const r = other === '' ? await db.prepare('SELECT body FROM notes WHERE pid = ?').bind(pid).first()
		: await db.prepare('SELECT n.body FROM notes n JOIN met m ON m.other = n.pid AND m.owner = ? JOIN players p ON p.pid = n.pid AND p.hidden = 0 WHERE n.pid = ?').bind(pid, other).first();
	return r?.body ?? '';
}

async function writeNote(db, pid, body) {
	if (!await db.prepare('SELECT 1 FROM players WHERE pid = ?').bind(pid).first()) return 'card?';
	const n = note(body);
	if (n === null) return 'refused';
	await (n ? db.prepare('INSERT INTO notes (pid, body) VALUES (?1, ?2) ON CONFLICT (pid) DO UPDATE SET body = ?2').bind(pid, n) : db.prepare('DELETE FROM notes WHERE pid = ?').bind(pid)).run();
	return 'ok';
}

const forget = (db, pid) => db.batch([db.prepare('DELETE FROM players WHERE pid = ?').bind(pid), db.prepare('DELETE FROM met WHERE owner = ?1 OR other = ?1').bind(pid),
	db.prepare('DELETE FROM reports WHERE by = ?1').bind(pid), db.prepare('DELETE FROM notes WHERE pid = ?').bind(pid)]);

const PAGE = `<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Mivuu online</title>
<style>body{font:17px/1.6 system-ui;max-width:38rem;margin:3rem auto;padding:0 1rem;color:#2c2b36;background:#f6f5fb}@media(prefers-color-scheme:dark){body{color:#ecebf5;background:#17161f}}</style>
<h1>Mivuu online</h1><p>This server runs Carduu and Pulsuu for the Mivuu launcher. Mivuu shows once what is shared before anything is sent, and you can turn both off in the settings.</p>
<h2>What is stored</h2><p>Your player card: name, Mii look, country (you can leave it out), three most played games, total playtime and achievements.
A note or drawing from Notuu, if you put one on your card.
Also the game you started from Mivuu, when you were last here, and whose cards you have met. The 3DS identifies itself with a random key; the server only keeps a hash of it.</p>
<h2>Who sees it</h2><p>Other Mivuu players who meet you get your card. Pulsuu only shows totals.</p>
<h2>Deleting it</h2><p>In Mivuu: Settings &gt; Carduu and Pulsuu &gt; Delete my data. Everything is also deleted after ${KEEP_DAYS} days without a visit.</p>`;

export default {
	async fetch(req, env) {
		const path = new URL(req.url).pathname, text = (s, status = 200) => new Response(s, { status, headers: { 'content-type': 'text/plain; charset=utf-8', 'cache-control': 'no-store' } });
		if (req.method === 'GET') return path === '/' ? new Response(PAGE, { headers: { 'content-type': 'text/html; charset=utf-8' } }) : text('not found', 404);
		if (req.method !== 'POST') return text('no', 405);
		if (env.LIMIT && !(await env.LIMIT.limit({ key: req.headers.get('cf-connecting-ip') ?? '' })).success) return text('slow down', 429);
		const raw = await req.text();
		if (raw.length > 9000) return text('too big', 413);
		let b;
		try { b = JSON.parse(raw); } catch { return text('bad', 400); }
		const pid = await idOf(b?.key ?? ''), now = Math.floor(Date.now() / 1000);
		if (!pid) return text('bad', 400);
		await setup(env.DB);
		if (path === '/v1/ping') return text(await ping(env.DB, pid, b, now));
		if (path === '/v1/report') return text(/^[0-9a-f]{20}$/.test(b.other) ? await report(env.DB, pid, b.other) : 'bad');
		if (path === '/v1/note') return text(b.other === '' || /^[0-9a-f]{20}$/.test(b.other) ? await readNote(env.DB, pid, b.other) : 'bad');
		if (path === '/v1/mynote') return text(await writeNote(env.DB, pid, b.note));
		if (path === '/v1/delete') { await forget(env.DB, pid); return text('ok'); }
		return text('not found', 404);
	},
	async scheduled(event, env) {
		const old = Math.floor(Date.now() / 1000) - KEEP_DAYS * DAY;
		await setup(env.DB);
		await env.DB.batch([env.DB.prepare('DELETE FROM met WHERE owner IN (SELECT pid FROM players WHERE seen < ?1) OR other IN (SELECT pid FROM players WHERE seen < ?1)').bind(old),
			env.DB.prepare('DELETE FROM reports WHERE pid IN (SELECT pid FROM players WHERE seen < ?1) OR by IN (SELECT pid FROM players WHERE seen < ?1)').bind(old),
			env.DB.prepare('DELETE FROM notes WHERE pid IN (SELECT pid FROM players WHERE seen < ?)').bind(old),
			env.DB.prepare('DELETE FROM players WHERE seen < ?').bind(old)]);
	},
};
