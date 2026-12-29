// JavaScript der Handy-Seite "Wassertank". Liest die .cwsettings-Datei im
// Browser; an den Sticky gehen nur die Formularfelder. Texte aus der Datei
// erscheinen nur über textContent. Getestet mit test/tank_page_test.mjs.
#pragma once

namespace portal {

constexpr char kTankScript[] = R"JS(
var STEPS = ['0', '20', '40', '60', '80', '100'];

// Liefert {entries} oder {message}.
function readFile(text) {
  var data;
  try { data = JSON.parse(text); } catch (e) { return {message: 'Das ist keine Einstellungsdatei der SuperSense-App.'}; }
  var list = data && data.configurations;
  if (!Array.isArray(list)) return {message: 'Das ist keine Einstellungsdatei der SuperSense-App.'};
  list = list.filter(function (e) { return e && typeof e === 'object'; });
  if (!list.length) return {message: 'In der Datei steht kein Sensor.'};
  return {entries: list};
}

// Index des passenden Eintrags oder -1: auswählen lassen.
function pick(entries, sensor) {
  var found = [];
  entries.forEach(function (e, i) {
    if (e.device_name === sensor && Number(e.sensor_number) === 1) found.push(i);
  });
  if (found.length === 1) return found[0];
  return entries.length === 1 ? 0 : -1;
}

function label(entry) {
  return String(entry.device_name || 'ohne Namen') + ', Sensor ' + String(entry.sensor_number);
}

// Liefert {tank, values} (values: '' für leere Felder) oder {message}.
function evaluate(entry) {
  var unit = String(entry.capacity_unit);
  if (!/^(l|liters?|litres?)$/i.test(unit)) {
    return {message: 'Die Datei rechnet in „' + unit + '“, nicht in Litern. Bitte die Werte selbst eintragen.'};
  }
  if (entry.is_inverted_value === true) {
    return {message: 'Dieser Sensor zählt umgekehrt. Das kann der Sticky nicht.'};
  }
  var tank = Math.round(Number(entry.capacity_value));
  if (!(tank >= 5 && tank <= 500)) return {message: 'Die Tankgröße in der Datei liegt nicht zwischen 5 und 500 Litern.'};
  var values = STEPS.map(function () { return ''; });
  var levels = entry.calibrated_levels;
  if (levels === null || levels === undefined) return {tank: tank, values: values};
  var steps = 'Die Datei enthält andere Stufen als 0, 20, 40, 60, 80 und 100 %.';
  if (typeof levels !== 'object' || Array.isArray(levels)) return {message: steps};
  var keys = Object.keys(levels);
  if (keys.some(function (k) { return STEPS.indexOf(k) < 0; })) return {message: steps};
  for (var i = 0; i < STEPS.length; i++) {
    var value = levels[STEPS[i]];
    if (value === null || value === undefined) continue;
    var raw = typeof value === 'number' ? Math.round(value) : NaN;
    if (!(raw >= 0 && raw <= 9998)) return {message: 'Die Datei enthält einen ungültigen Rohwert.'};
    values[i] = String(raw);
  }
  return {tank: tank, values: values};
}

if (typeof document !== 'undefined') {
  var el = function (id) { return document.getElementById(id); };
  var sensor = el('form').getAttribute('data-sensor');
  var entries = [], fileName = '';
  var say = function (message) { el('status').textContent = message; };
  var fill = function (entry) {
    var result = evaluate(entry);
    el('status').className = result.message ? 'error' : 'note';
    if (result.message) { say(result.message); return; }
    el('t').value = result.tank;
    STEPS.forEach(function (step, i) { el('p' + step).value = result.values[i]; });
    say('Geladen: ' + fileName + ', Sensor ' + String(entry.device_name || 'ohne Namen') +
        '. Du kannst die Werte auch selbst eintragen.');
  };
  el('pick').addEventListener('click', function () { el('file').click(); });
  el('choice').addEventListener('change', function () {
    var i = Number(el('choice').value);
    if (entries[i]) fill(entries[i]);
  });
  el('file').addEventListener('change', function () {
    var file = el('file').files[0];
    if (!file) return;
    fileName = file.name;
    var reader = new FileReader();
    reader.onload = function () {
      var result = readFile(String(reader.result));
      el('choice').textContent = '';
      el('choice').style.display = 'none';
      if (result.message) { el('status').className = 'error'; say(result.message); return; }
      entries = result.entries;
      var index = pick(entries, sensor);
      if (index >= 0) { fill(entries[index]); return; }
      [{label: 'Bitte wählen', value: ''}].concat(entries.map(function (e, i) {
        return {label: label(e), value: String(i)};
      })).forEach(function (option) {
        var node = document.createElement('option');
        node.textContent = option.label;
        node.value = option.value;
        el('choice').appendChild(node);
      });
      el('choice').style.display = 'block';
      el('status').className = 'note';
      say('Die Datei enthält mehrere Sensoren. Welcher ist es?');
    };
    reader.readAsText(file);
  });
}
)JS";

}  // namespace portal
