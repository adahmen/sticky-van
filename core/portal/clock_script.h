// JavaScript der Handy-Seite "Uhr stellen": liest die Zeitzone des Handys und
// sendet die Uhrzeit beim Öffnen von selbst. Getestet mit
// test/clock_page_test.mjs.
#pragma once

namespace portal {

constexpr char kClockScript[] = R"JS(
var DAYS = ['Sonntag', 'Montag', 'Dienstag', 'Mittwoch', 'Donnerstag', 'Freitag', 'Samstag'];
var MONTHS = ['Januar', 'Februar', 'März', 'April', 'Mai', 'Juni', 'Juli', 'August', 'September',
  'Oktober', 'November', 'Dezember'];

// Abstand zu UTC in Minuten, östlich positiv.
function offsetAt(ms) { return 0 - new Date(ms).getTimezoneOffset(); }

// Letzter Sonntag im März bzw. Oktober, 01:00 UTC.
function changeAt(year, month) {
  var last = new Date(Date.UTC(year, month, 31, 1));
  return Date.UTC(year, month, 31 - last.getUTCDay(), 1);
}

// {abstand, regel}: "EU" nur, wenn der Winterabstand 0, 60 oder 120 ist und
// die Umstellung dieses Jahres genau an beiden EU-Zeitpunkten liegt.
function zoneOf(ms) {
  var year = new Date(ms).getUTCFullYear();
  var winter = offsetAt(Date.UTC(year, 0, 15));
  if (winter === 0 || winter === 60 || winter === 120) {
    var spring = changeAt(year, 2), autumn = changeAt(year, 9);
    if (offsetAt(spring - 60000) === winter && offsetAt(spring) === winter + 60 &&
        offsetAt(autumn - 60000) === winter + 60 && offsetAt(autumn) === winter) {
      return {abstand: winter, regel: 'EU'};
    }
  }
  return {abstand: offsetAt(ms), regel: 'fest'};
}

// Der Inhalt der Form; die Zeit erst jetzt lesen.
function body() {
  var ms = Date.now(), zone = zoneOf(ms);
  return 'zeit=' + Math.round(ms / 1000) + '&abstand=' + zone.abstand + '&regel=' + zone.regel;
}

function two(n) { return (n < 10 ? '0' : '') + n; }
function timeText(d) { return two(d.getHours()) + ':' + two(d.getMinutes()); }
function dateText(d) {
  return DAYS[d.getDay()] + ', ' + d.getDate() + '. ' + MONTHS[d.getMonth()] + ' ' + d.getFullYear();
}

function start() {
  var el = function (id) { return document.getElementById(id); };
  var done = false, busy = false;
  var show = function (id) {
    ['wait', 'manual', 'done'].forEach(function (other) { el(other).hidden = other !== id; });
  };
  var tick = function () {
    var now = new Date();
    el('now').textContent = timeText(now);
    el('today').textContent = dateText(now);
  };
  var manual = function (message) {
    if (done) return;
    el('error').textContent = message;
    el('error').hidden = !message;
    show('manual');
  };
  var send = function () {
    if (busy || done) return;
    busy = true;
    var request = new XMLHttpRequest();
    var fail = function () { busy = false; manual(''); };
    request.open('POST', '/');
    request.timeout = 5000;
    request.setRequestHeader('Content-Type', 'application/x-www-form-urlencoded');
    request.onerror = request.ontimeout = fail;
    request.onload = function () {
      busy = false;
      var lines = request.responseText.split('\n');
      if (request.status !== 200 || (lines[0] !== 'ok' && lines[0] !== 'fehler')) return fail();
      if (lines[0] === 'fehler') return manual(lines[1]);
      done = true;
      el('title').textContent = 'Uhr gestellt.';
      el('time').textContent = lines[1];
      el('date').textContent = lines[2];
      el('auto').hidden = lines[3] !== 'EU';
      show('done');
    };
    request.send(body());
  };
  tick();
  setInterval(tick, 1000);
  el('send').onclick = send;
  send();
}
)JS";

}  // namespace portal
