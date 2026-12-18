// After app.js loads: run DOMContentLoaded, open the socket, feed it messages as the CYD would.
var failures = 0;
function ok(name, cond) { if (!cond) { print("FAIL " + name); failures++; } }
(__listeners["document:DOMContentLoaded"] || []).forEach(function (f) { f(); });
for (var i = 0; i < 5 && __sockets.length === 0; i++) __timers.splice(0).forEach(function (f) { f(); });
ok("socket opened", __sockets.length >= 1);
var ws = __sockets[__sockets.length - 1];
ok("socket on port 81", /:81\//.test(ws.url));
ws.readyState = 1;
if (ws.onopen) ws.onopen();
var st = {t: "state", freq: 1234.5, wave: "TRI", vpp: 2, offset: -0.5, output: true, sync: false, hs: false,
          hs_freq: 1000, sweep: false, sw_start: 100, sw_stop: 1000, sw_time: 1, sw_log: false};
ws.onmessage({data: JSON.stringify(st)});
ws.onmessage({data: JSON.stringify({t: "info", cyd: "0.5.0-dev", avr: "0.1", theme: "SYNTH", cal: "NOMINAL",
                                     ip: "1.2.3.4", net: "CONNECTED x", pw: false})});
ws.onmessage({data: JSON.stringify({t: "r", id: 1, r: "", e: -222, m: "Data out of range"})});
ws.onmessage({data: "garbage"});
ok("page sent requests", ws.sent.length >= 1);
ws.sent.forEach(function (m) { var o = JSON.parse(m); ok("msg shape " + m, typeof o.id === "number" && typeof o.cmd === "string"); });
print(failures ? failures + " FAILURES" : "ALL PASS");
