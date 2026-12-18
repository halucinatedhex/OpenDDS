// CYD-DDS page logic with no DOM: formatting, wave previews, CSV and value parsing, messages.
// Tested under jsc by web/test/logic_test.js.
var DDS = (function () {
  "use strict";

  var THEMES = [
    ["bench", "Bench"], ["studio", "Studio"], ["synth", "Synthwave"], ["paper", "Paper"],
    ["phosphor", "Phosphor"], ["dark", "Dark"], ["amber", "Amber"]
  ];
  var WAVES = [
    ["SIN", "Sine"], ["SQU", "Square"], ["TRI", "Triangle"], ["RAMP", "Ramp"],
    ["NRAM", "Ramp down"], ["ECG", "ECG"], ["NOIS", "Noise"], ["USER", "User"]
  ];

  // 7 significant digits, decimals fixed by the integer part (as lib/ui_model/format.cpp)
  function sig7(v) {
    for (var d = 6; d >= 0; d--) {
      var s = v.toFixed(d);
      var dot = s.indexOf(".");
      var intdigits = dot < 0 ? s.length : dot;
      if (intdigits + d <= 7 || d === 0) return s;
    }
    return String(v);
  }

  function formatFreq(hz) {
    var s = sig7(hz);
    if (hz < 1000 && parseFloat(s) < 1000) return [s, "Hz"];
    return [sig7(hz / 1000), "kHz"];
  }

  function formatVolts(v, signed) {
    if (Math.abs(v) < 0.0005) v = 0;
    var s = v.toFixed(3);
    return signed && v >= 0 ? "+" + s : s;
  }

  function waveTable(name) {
    var t = (typeof TABLES !== "undefined") && TABLES[name];
    return t ? t.slice() : null;
  }

  function parseCsv(text) {
    var parts = String(text).trim().split(/[\s,;]+/);
    if (parts.length === 1 && parts[0] === "") parts = [];
    // a blank between commas ("1,,2") is an error, not a skipped value
    if (/,\s*,/.test(text)) return {ok: false, error: "A value is blank. Give 256 values, each 0 to 255."};
    if (parts.length !== 256)
      return {ok: false, error: "Found " + parts.length + " values; a user wave needs exactly 256."};
    var vals = [];
    for (var i = 0; i < parts.length; i++) {
      if (!/^\d+$/.test(parts[i]) || +parts[i] > 255)
        return {ok: false, error: "Value " + (i + 1) + " (\"" + parts[i] + "\") must be a whole number 0 to 255."};
      vals.push(+parts[i]);
    }
    return {ok: true, values: vals};
  }

  function toCsv(values) { return values.join(","); }

  // "1.5k", "1.5 kHz", "500m", "2 s" -> SCPI parameter text, or an error.
  // Only a number and a unit pass, so nothing typed can add a second command.
  var UNITS = {
    freq: {"": "", "hz": "", "k": "KHZ", "khz": "KHZ", "m": "MHZ", "mhz": "MHZ"},
    volt: {"": "", "v": "", "m": "MV", "mv": "MV"},
    time: {"": "", "s": "S", "ms": "MS", "m": "MS"}
  };
  function scpiParam(text, kind) {
    var m = /^\s*([+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)\s*([a-zA-Z]*)\s*$/.exec(String(text));
    if (!m) return {ok: false, error: "Type a number, with a unit if you like."};
    var u = m[2].toLowerCase(), table = UNITS[kind];
    if (kind === "freq" && m[2] === "M") u = "m";   // "M" alone means mega for frequency
    if (!(u in table)) return {ok: false, error: "Unknown unit \"" + m[2] + "\"."};
    return {ok: true, param: m[1] + table[u]};
  }

  function scpiString(s) { return "\"" + String(s).replace(/"/g, "\"\"") + "\""; }

  function msg(id, cmd) { return JSON.stringify({id: id, cmd: cmd}); }

  function parseSummary(r) {
    if (!r || r === "\"\"") return null;
    var p = r.split(",");
    if (p.length !== 4) return null;
    return {freq: +p[0], wave: p[1], vpp: +p[2], offset: +p[3]};
  }

  return {
    THEMES: THEMES, WAVES: WAVES, formatFreq: formatFreq, formatVolts: formatVolts, waveTable: waveTable,
    parseCsv: parseCsv, toCsv: toCsv, scpiParam: scpiParam, scpiString: scpiString, msg: msg,
    parseSummary: parseSummary
  };
})();
