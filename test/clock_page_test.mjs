// Prüft das JavaScript der Handy-Seite "Uhr stellen" in mehreren Zeitzonen:
//   node test/clock_page_test.mjs
import {readFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
import vm from 'node:vm';

const ZONES = {
  'Europe/London': {abstand: 0, regel: 'EU'},
  'Europe/Berlin': {abstand: 60, regel: 'EU'},
  'Europe/Athens': {abstand: 120, regel: 'EU'},
  // Fester Abstand zum Zeitpunkt des Sendens.
  'America/New_York': {regel: 'fest', winter: -300, summer: -240},
  'Asia/Kolkata': {regel: 'fest', winter: 330, summer: 330},
};

if (!process.env.ZONE) {
  for (const zone of Object.keys(ZONES)) {
    const run = spawnSync(process.execPath, [process.argv[1]], {env: {...process.env, TZ: zone, ZONE: zone},
                                                              stdio: 'inherit'});
    assert.equal(run.status, 0, zone);
  }
  console.log('clock_page_test: ok');
  process.exit(0);
}

const header = readFileSync(new URL('../core/portal/clock_script.h', import.meta.url), 'utf8');
const source = header.split('R"JS(')[1].split(')JS"')[0];

// Sandkasten mit erfundener Seite, Uhr und Anfrage.
let now = Date.UTC(2027, 0, 15, 12, 0, 0, 400);
const elements = {};
const element = id => (elements[id] ??= {hidden: id === 'manual' || id === 'done' || id === 'error', textContent: ''});
const requests = [];
class FakeDate extends Date {
  constructor(...args) { super(...(args.length ? args : [now])); }
  static now() { return now; }
}
let tick;
const page = {
  Date: FakeDate,
  document: {getElementById: element},
  setInterval: f => { tick = f; },
  XMLHttpRequest: class {
    constructor() { requests.push(this); }
    open(method, url) { this.url = method + ' ' + url; }
    setRequestHeader() {}
    send(body) { this.body = body; }
  },
};
vm.createContext(page);
vm.runInContext(source, page);

const expected = ZONES[process.env.ZONE];
for (const month of [0, 6]) {
  const zone = page.zoneOf(Date.UTC(2027, month, 15, 12));
  assert.equal(zone.regel, expected.regel);
  assert.equal(zone.abstand, expected.abstand ?? (month ? expected.summer : expected.winter));
}

page.start();
assert.equal(requests.length, 1);  // sendet beim Öffnen von selbst
assert.equal(requests[0].url, 'POST /');
assert.equal(requests[0].timeout, 5000);
const offset = expected.abstand ?? expected.winter;
assert.equal(requests[0].body, `zeit=${Math.round(now / 1000)}&abstand=${offset}&regel=${expected.regel}`);
assert.equal(element('wait').hidden, false);

// Nach 5 s ohne Antwort: Knopf, die Handyzeit läuft weiter.
requests[0].ontimeout();
assert.equal(element('manual').hidden, false);
assert.equal(element('wait').hidden, true);
const before = element('now').textContent;
now += 60000;
tick();
assert.notEqual(element('now').textContent, before);
assert.match(element('now').textContent, /^\d\d:\d\d$/);
assert.match(element('today').textContent, /^\p{L}+, \d+\. \p{L}+ 2027$/u);

// Die Zeit wird erst beim Senden gelesen.
element('send').onclick();
assert.equal(requests[1].body.split('&')[0], `zeit=${Math.round(now / 1000)}`);
element('send').onclick();
assert.equal(requests.length, 2);  // nicht doppelt
requests[1].onerror();
function answer(request, status, text) {
  request.status = status;
  request.responseText = text;
  request.onload();
}
element('send').onclick();
answer(requests.at(-1), 200, 'fehler\nDie Uhr ließ sich nicht stellen.');
assert.equal(element('manual').hidden, false);
assert.equal(element('error').textContent, 'Die Uhr ließ sich nicht stellen.');
assert.equal(element('done').hidden, true);
element('send').onclick();
answer(requests.at(-1), 200, '<html>irgendetwas</html>');
assert.equal(element('done').hidden, true);
element('send').onclick();
answer(requests.at(-1), 200, `ok\n14:32\nMontag, 28. Dezember 2026\n${expected.regel}`);
assert.equal(element('done').hidden, false);
assert.equal(element('manual').hidden, true);
assert.equal(element('time').textContent, '14:32');
assert.equal(element('title').textContent, 'Uhr gestellt.');
assert.equal(element('auto').hidden, expected.regel !== 'EU');
