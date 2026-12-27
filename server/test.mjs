// npm install && npm test
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { Miniflare } from 'miniflare';

const mf = new Miniflare({ modules: true, script: readFileSync(new URL('worker.js', import.meta.url), 'utf8'), d1Databases: ['DB'], compatibilityDate: '2025-09-01' });
const db = await mf.getD1Database('DB');
const key = n => n.toString(16).padStart(32, 'a');
const post = async (path, body) => { const r = await mf.dispatchFetch('http://x' + path, { method: 'POST', body: typeof body === 'string' ? body : JSON.stringify(body) }); return [r.status, await r.text()]; };
const card = (name, more) => ({ name, mii: 'ab'.repeat(47), country: 'AT', games: [['0004000000030800', 'Mario Kart 7', 600]], hours: 10, awards: 3, ...more });
const cards = t => t.split('\n').filter(l => l.startsWith('card\t')).map(l => l.split('\t'));
const fresh = () => db.prepare('DELETE FROM stats').run();

assert.equal((await post('/v1/ping', 'x'))[0], 400);
assert.equal((await post('/v1/ping', { key: 'short' }))[0], 400);
assert.equal((await post('/v1/ping', { key: key(1), pad: 'x'.repeat(9999) }))[0], 413);
assert.equal((await post('/v1/ping', { key: key(1) }))[1], 'card?');
for (const bad of ['', '   ', 'F.u.c.k', 'sh1t', '\u202e']) assert.equal((await post('/v1/ping', { key: key(1), card: card(bad) }))[1], 'refused', bad);
assert.equal((await post('/v1/ping', { key: key(1), card: card('Ana', { mii: "';--" }) }))[1], 'refused');

for (const [i, good] of ['Yoshito', 'Grape', 'Thure', 'マリオ', 'Jörg'].entries()) assert.notEqual((await post('/v1/ping', { key: key(200 + i), card: card(good) }))[1], 'refused', good);
for (let i = 0; i < 5; i++) await post('/v1/delete', { key: key(200 + i) });
await fresh();

let r = (await post('/v1/ping', { key: key(1), card: card('Ana\t|x\n', { country: 'austria', games: [['x', 'y', 1], ['0004000000030800', 'Mario;Kart~7', -5]] }) }))[1];
assert.match(r, /^pulse\t1\t1$/);
r = (await post('/v1/ping', { key: key(2), card: card('Dickens') }))[1]; // "Dicke..." is a normal word
let got = cards(r);
assert.equal(got.length, 1);
assert.deepEqual(got[0].slice(3), ['Ana x', 'ab'.repeat(47), '', '10', '3', '0004000000030800;0;Mario Kart 7']);
assert.equal(cards((await post('/v1/ping', { key: key(2) }))[1]).length, 1, 'comes again until confirmed');
assert.equal(cards((await post('/v1/ping', { key: key(2), got: [got[0][1]] }))[1]).length, 0);
assert.equal(cards((await post('/v1/ping', { key: key(1) }))[1])[0][3], 'Dickens', 'the other side gets one too');

for (let i = 3; i < 13; i++) await post('/v1/ping', { key: key(i), card: card('P' + i) });
await post('/v1/ping', { key: key(20), card: card('Late') });
const late = (await db.prepare("SELECT given FROM players WHERE name = 'Late'").first()).given;
await post('/v1/ping', { key: key(20) });
assert.equal(late, 3);
assert.equal((await db.prepare("SELECT given FROM players WHERE name = 'Late'").first()).given, 3, 'three new people per day');

assert.equal((await post('/v1/ping', { key: key(3), now: ['0004000000030800', 'Mario Kart 7'] }))[1], 'ok');
await fresh();
assert.match((await post('/v1/ping', { key: key(1) }))[1], /pulse\t13\t13\ngame\t0004000000030800\t1\t(\n|$)/, 'a single title stays unnamed');
await post('/v1/ping', { key: key(4), now: ['0004000000030800', 'Mario Kart 7'] });
await fresh();
assert.match((await post('/v1/ping', { key: key(1) }))[1], /game\t0004000000030800\t2\tMario Kart 7/);
await post('/v1/ping', { key: key(4) }); // back in Mivuu
await fresh();
assert.match((await post('/v1/ping', { key: key(1) }))[1], /game\t0004000000030800\t1\t/);

const note = async (n, body) => (await post('/v1/mynote', { key: key(n), note: body }))[1], read = async (n, other) => (await post('/v1/note', { key: key(n), other }))[1];
const ana = (await db.prepare("SELECT pid FROM players WHERE name = 'Ana x'").first()).pid;
assert.equal(await note(99, 'tHi'), 'card?');
assert.equal(await note(1, 'tHello!\nWho plays 3DS?'), 'ok');
assert.equal(await read(1, ''), 'tHello!\nWho plays 3DS?');
assert.equal(await read(2, ana), 'tHello!\nWho plays 3DS?');
assert.equal(await read(77, ana), '', 'only people who have the card');
for (const bad of ['tfuck you', 'tsee www.x.y', 'tfoo.com', 'tcall 0664 123 45 67', 'tme@x', 'z3abc', 'z1<b>', 'x', 't', 5, null, 'z1' + 'a'.repeat(7001)]) assert.equal(await note(1, bad), 'refused', String(bad).slice(0, 20));
assert.equal(await note(1, 'z1AbC-_9'), 'ok');
assert.equal(await read(2, ana), 'z1AbC-_9');
await post('/v1/report', { key: key(2), other: ana });
assert.equal(await read(1, ''), '', 'gone after a report');
assert.equal(await note(1, 'tAgain'), 'ok');
assert.equal(await note(1, ''), 'ok');
assert.equal(await read(1, ''), '');
await note(1, 'tAgain');

const id = (await db.prepare("SELECT pid FROM players WHERE name = 'Late'").first()).pid;
for (let i = 1; i < 5; i++) await post('/v1/report', { key: key(100 + i), other: id });
assert.equal((await db.prepare('SELECT hidden FROM players WHERE pid = ?').bind(id).first()).hidden, 0, 'strangers cannot hide anybody');
const who = await db.prepare('SELECT owner FROM met WHERE other = ?').bind(id).all();
assert.ok(who.results.length >= 3);
for (let i = 1; i < 13; i++) for (let k = 0; k < 2; k++) await post('/v1/report', { key: key(i), other: id });
assert.equal((await db.prepare('SELECT hidden FROM players WHERE pid = ?').bind(id).first()).hidden, 1);

await post('/v1/delete', { key: key(1) });
assert.equal((await db.prepare("SELECT COUNT(*) n FROM players WHERE name = 'Ana x'").first()).n, 0);
assert.equal((await db.prepare('SELECT COUNT(*) n FROM notes').first()).n, 0);
await db.prepare("UPDATE players SET seen = 5 WHERE name = 'P5'").run();
await (await mf.getWorker()).scheduled({ cron: '17 4 * * *' });
assert.equal((await db.prepare("SELECT COUNT(*) n FROM players WHERE name = 'P5'").first()).n, 0);
assert.ok((await (await mf.dispatchFetch('http://x/')).text()).includes('Delete my data'));
console.log('ok');
await mf.dispose();
