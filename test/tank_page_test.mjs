// Prüft das JavaScript der Handy-Seite mit erfundenen Dateien:
//   node test/tank_page_test.mjs
import {readFileSync} from 'node:fs';
import assert from 'node:assert/strict';
import vm from 'node:vm';

const header = readFileSync(new URL('../core/portal/tank_script.h', import.meta.url), 'utf8');
const source = header.split('R"JS(')[1].split(')JS"')[0];
const page = {};
vm.createContext(page);
vm.runInContext(source, page);

// Werte aus dem Sandkasten vergleichbar machen.
const plain = value => JSON.parse(JSON.stringify(value));
const entry = changes => ({
  device_name: 'SSBT1A2B', sensor_number: 1, capacity_value: 100, capacity_unit: 'liters',
  is_inverted_value: false,
  calibrated_levels: {0: 0, 20: 1400, 40: 1760, 60: 2040, 80: 2300, 100: 2480}, ...changes,
});
const evaluate = changes => plain(page.evaluate(entry(changes)));

assert.deepEqual(evaluate({}), {tank: 100, values: ['0', '1400', '1760', '2040', '2300', '2480']});
assert.equal(evaluate({capacity_value: 92}).tank, 92);
assert.equal(evaluate({capacity_unit: 'L'}).tank, 100);
for (const levels of [null, undefined]) {
  assert.deepEqual(evaluate({calibrated_levels: levels}), {tank: 100, values: ['', '', '', '', '', '']});
}
assert.deepEqual(evaluate({calibrated_levels: {0: 5, 40: null, 100: 2000}}).values,
                 ['5', '', '', '', '', '2000']);
assert.match(evaluate({capacity_unit: 'gallons'}).message, /gallons/);
assert.match(evaluate({capacity_unit: undefined}).message, /Litern/);
assert.match(evaluate({is_inverted_value: true}).message, /umgekehrt/);
assert.match(evaluate({capacity_value: 0}).message, /500/);
assert.match(evaluate({capacity_value: 'viel'}).message, /500/);
assert.match(evaluate({calibrated_levels: {0: 0, 25: 100, 100: 200}}).message, /Stufen/);
assert.match(evaluate({calibrated_levels: [0, 1]}).message, /Stufen/);
for (const raw of [-1, 9999, '12', NaN]) {
  assert.match(evaluate({calibrated_levels: {0: raw}}).message, /Rohwert/);
}

for (const text of ['', 'kein JSON', '{}', '{"configurations": 3}', '{"configurations": []}', 'null']) {
  assert.ok(page.readFile(text).message, text);
}
const list = [entry({device_name: 'SSBT0000'}), entry({sensor_number: 2}), entry({})];
assert.equal(plain(page.readFile(JSON.stringify({configurations: list}))).entries.length, 3);
assert.equal(page.pick(list, 'SSBT1A2B'), 2);
assert.equal(page.pick(list, 'SSBT9999'), -1);
assert.equal(page.pick([list[0]], 'SSBT9999'), 0);
// HTML im Gerätenamen bleibt Text; die Seite setzt nie innerHTML.
assert.equal(page.label(entry({device_name: '<img onerror=x>'})), '<img onerror=x>, Sensor 1');
assert.ok(!/innerHTML|outerHTML|insertAdjacentHTML|document\.write|eval\(/.test(source));

console.log('Handy-Seite: alle Prüfungen bestanden');
