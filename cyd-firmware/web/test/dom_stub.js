// A forgiving stand-in for the browser so app.js can be loaded and its init run under jsc.
var __listeners = {};
function __stub(name) {
  var target = function () { return __stub(name + "()"); };
  return new Proxy(target, {
    get: function (t, k) {
      if (k === Symbol.toPrimitive) return function () { return ""; };
      if (k === "toString" || k === "valueOf") return function () { return ""; };
      if (k === "length") return 0;
      if (k === "value" || k === "textContent" || k === "innerHTML" || k === "className") return t[k] !== undefined ? t[k] : "";
      if (k === "addEventListener") return function (ev, fn) { (__listeners[name + ":" + ev] = __listeners[name + ":" + ev] || []).push(fn); };
      if (k === "getContext") return function () { return __stub("ctx"); };
      if (k === "width") return 512;
      if (k === "height") return 200;
      if (k === "dataset" || k === "style" || k === "classList") return __stub(name + "." + String(k));
      if (k in t) return t[k];
      return __stub(name + "." + String(k));
    },
    set: function (t, k, v) { t[k] = v; return true; },
    apply: function () { return __stub(name + "()"); }
  });
}
var document = __stub("document");
document.getElementById = function (id) { return __stub("#" + id); };
document.querySelectorAll = function () { return []; };
document.createElement = function (tag) { return __stub("<" + tag + ">"); };
document.addEventListener = function (ev, fn) { (__listeners["document:" + ev] = __listeners["document:" + ev] || []).push(fn); };
document.body = __stub("body");
var window = this;
var location = {hostname: "cyd-dds.local", protocol: "http:", host: "cyd-dds.local"};
var localStorage = {getItem: function () { return null; }, setItem: function () {}};
var __timers = [];
function setTimeout(fn, ms) { __timers.push(fn); return __timers.length; }
function clearTimeout() {}
function setInterval(fn, ms) { return 1; }
var __sockets = [];
function WebSocket(url) { this.url = url; this.readyState = 0; this.sent = []; __sockets.push(this); }
WebSocket.prototype.send = function (m) { this.sent.push(m); };
WebSocket.prototype.close = function () {};
WebSocket.OPEN = 1;
function fetch(url) { return {then: function (f) { var r = f({ok: true, status: 200, text: function () { return {then: function (g) { g("tok"); return {catch: function () {}}; }}; }}); return {then: function (g) { if (r && r.then) r.then(g); return {catch: function () {}}; }, catch: function () {}}; }, catch: function () {}}; }
var FileReader = function () {};
var console = {log: print, error: print, warn: print};
function getComputedStyle() { return {getPropertyValue: function () { return ""; }}; }
