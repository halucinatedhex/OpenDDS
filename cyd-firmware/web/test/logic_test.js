// jsc tests for web/js/logic.js (run by test_web.py)
var failures = 0;
function eq(name, got, want) {
  var g = JSON.stringify(got), w = JSON.stringify(want);
  if (g !== w) { print("FAIL " + name + ": got " + g + " want " + w); failures++; }
}
function ok(name, cond) { if (!cond) { print("FAIL " + name); failures++; } }

// formatting matches cyd-firmware/lib/ui_model/format.cpp
eq("f1000", DDS.formatFreq(1000), ["1.000000", "kHz"]);
eq("f250k", DDS.formatFreq(250000), ["250.0000", "kHz"]);
eq("f999.5", DDS.formatFreq(999.5), ["999.5000", "Hz"]);
eq("f0.01", DDS.formatFreq(0.01), ["0.010000", "Hz"]);
eq("f12345", DDS.formatFreq(12345.678), ["12.34568", "kHz"]);
eq("fcarry", DDS.formatFreq(999.99999), ["1.000000", "kHz"]);
eq("off", DDS.formatVolts(-0.5, true), "-0.500");
eq("off+", DDS.formatVolts(0.25, true), "+0.250");
eq("vpp", DDS.formatVolts(2, false), "2.000");

// wave tables
ok("sin len", DDS.waveTable("SIN").length === 256);
ok("sin peak", DDS.waveTable("SIN")[64] >= 250);
ok("all tables", ["SIN","SQU","TRI","RAMP","NRAM","ECG","NOIS"].every(function (w) { return DDS.waveTable(w).length === 256; }));
ok("unknown", DDS.waveTable("USER") === null);

// CSV
var good = []; for (var i = 0; i < 256; i++) good.push(i);
var r = DDS.parseCsv(good.join(","));
ok("csv ok", r.ok && r.values.length === 256 && r.values[255] === 255);
r = DDS.parseCsv(good.join("\n") + "\n");
ok("csv newlines + trailing", r.ok);
r = DDS.parseCsv(good.join(", "));
ok("csv spaces", r.ok);
r = DDS.parseCsv(good.slice(0, 255).join(","));
ok("csv 255", !r.ok && /256/.test(r.error));
r = DDS.parseCsv(good.concat([1]).join(","));
ok("csv 257", !r.ok);
var bad = good.slice(); bad[10] = 256;
r = DDS.parseCsv(bad.join(","));
ok("csv 256 value", !r.ok && /0.*255/.test(r.error));
bad[10] = -1;
ok("csv -1", !DDS.parseCsv(bad.join(",")).ok);
bad[10] = "a";
ok("csv letter", !DDS.parseCsv(bad.join(",")).ok);
bad[10] = "";
ok("csv blank", !DDS.parseCsv(bad.join(",")).ok);
bad[10] = 1.5;
ok("csv fraction", !DDS.parseCsv(bad.join(",")).ok);
eq("toCsv", DDS.toCsv([1, 2, 3]), "1,2,3");

// value entry -> SCPI parameter
eq("p1", DDS.scpiParam("1.5k", "freq"), {ok: true, param: "1.5KHZ"});
eq("p2", DDS.scpiParam("1.5 kHz", "freq"), {ok: true, param: "1.5KHZ"});
eq("p3", DDS.scpiParam("250000", "freq"), {ok: true, param: "250000"});
eq("p4", DDS.scpiParam("500m", "volt"), {ok: true, param: "500MV"});
eq("p5", DDS.scpiParam("-2.5", "volt"), {ok: true, param: "-2.5"});
eq("p6", DDS.scpiParam("2 s", "time"), {ok: true, param: "2S"});
ok("p7", !DDS.scpiParam("abc", "freq").ok);
ok("p8", !DDS.scpiParam("1;*RST", "freq").ok);
ok("p9", !DDS.scpiParam("", "volt").ok);
ok("p10", !DDS.scpiParam("5 kHz", "volt").ok);

// strings and messages
eq("str", DDS.scpiString('a"b'), '"a""b"');
eq("msg", JSON.parse(DDS.msg(3, 'FREQ 1')), {id: 3, cmd: "FREQ 1"});
eq("sum", DDS.parseSummary("1234,SIN,2,0.5"), {freq: 1234, wave: "SIN", vpp: 2, offset: 0.5});
eq("sum empty", DDS.parseSummary('""'), null);
eq("themes", DDS.THEMES.length, 7);

print(failures ? failures + " FAILURES" : "ALL PASS");
