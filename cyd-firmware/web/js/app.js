// CYD-DDS page: one WebSocket to the CYD (port 81) carries SCPI lines out and state back.
// Logic without the DOM lives in logic.js; this file is the page's wiring.
(function () {
  "use strict";

  function $(id) { return document.getElementById(id); }

  var ws = null, nextId = 1, pending = {}, connected = false;
  var state = null, info = null, userTable = null, draft = null, drawing = false;
  var entryTarget = null;

  // ---------- connection ----------
  function connect() {
    fetch("/api/token")
      .then(function (r) { return r.ok ? r.text() : ""; })
      .then(open)
      .catch(function () { open(""); });
  }

  function open(token) {
    var url = "ws://" + location.hostname + ":81/" + (token ? "?t=" + encodeURIComponent(token) : "");
    ws = new WebSocket(url);
    ws.onopen = function () {
      connected = true;
      showConn();
      loadPresets();
      send("DISP:BRIG?", function (r, e) { if (!e) $("bright").value = r; });
    };
    ws.onclose = function () {
      connected = false;
      pending = {};
      showConn();
      setTimeout(connect, 2000);
    };
    ws.onerror = function () {};
    ws.onmessage = function (ev) {
      var m;
      try { m = JSON.parse(ev.data); } catch (x) { return; }
      if (!m || typeof m !== "object") return;
      if (m.t === "state") { state = m; render(); }
      else if (m.t === "info") { info = m; renderInfo(); }
      else if (m.t === "r") reply(m);
    };
  }

  function send(cmd, cb) {
    if (!ws || ws.readyState !== 1) { toast("Not connected to the generator", true); return; }
    var id = nextId++;
    if (cb) pending[id] = cb;
    ws.send(DDS.msg(id, cmd));
  }

  function reply(m) {
    var cb = pending[m.id];
    delete pending[m.id];
    if (m.e && !(cb && cb.quiet)) toast(m.m || ("Error " + m.e), true);
    if (cb) cb(m.r, m.e, m.m);
  }

  function showConn() {
    $("conn").className = "conn" + (connected ? "" : " bad");
    $("conntxt").textContent = connected ? (info && info.ip ? info.ip : "connected") : "reconnecting…";
    banner();
  }

  // ---------- rendering ----------
  function wavesBar() {
    var html = "";
    DDS.WAVES.forEach(function (w) {
      var t = DDS.waveTable(w[0]);
      var icon = "";
      if (t) {
        var pts = [];
        for (var i = 0; i < 256; i += 8) pts.push((i / 255 * 22).toFixed(1) + "," + (13 - t[i] / 255 * 12).toFixed(1));
        pts.push("22," + (13 - t[255] / 255 * 12).toFixed(1));
        icon = '<svg viewBox="0 0 22 14"><polyline fill="none" stroke="currentColor" stroke-width="1.4" points="' + pts.join(" ") + '"/></svg>';
      }
      html += '<button data-w="' + w[0] + '" title="' + w[1] + '">' + icon + (t ? "" : "USR") + "</button>";
    });
    $("waves").innerHTML = html;
  }

  function freqHtml(hz) {
    var f = DDS.formatFreq(hz);
    return f[0] + '<span class="unit">' + f[1] + "</span>";
  }

  function render() {
    var s = state;
    if (!s) return;
    $("freq").innerHTML = freqHtml(s.freq);
    $("vpp").textContent = DDS.formatVolts(s.vpp, false);
    $("offset").textContent = DDS.formatVolts(s.offset, true);
    var hs = DDS.formatFreq(s.hs_freq);
    $("hsfreq").textContent = hs[0] + " " + hs[1];
    $("output").textContent = s.output ? "OUTPUT ON" : "OUTPUT OFF";
    $("output").className = "btn big" + (s.output ? " on" : "");
    $("sync").className = "btn" + (s.sync ? " on" : "");
    $("hs").textContent = s.hs ? "HS ON" : "HS OFF";
    $("hs").className = "btn" + (s.hs ? " on" : "");
    var buttons = $("waves").children || [];
    for (var i = 0; i < buttons.length; i++)
      buttons[i].className = buttons[i].getAttribute("data-w") === s.wave ? "on" : "";
    var a = DDS.formatFreq(s.sw_start), b = DDS.formatFreq(s.sw_stop);
    $("swstart").innerHTML = a[0] + "<small>" + a[1] + "</small>";
    $("swstop").innerHTML = b[0] + "<small>" + b[1] + "</small>";
    $("swtime").innerHTML = s.sw_time.toFixed(2) + "<small>s</small>";
    var sp = $("spacing").children || [];
    for (var k = 0; k < sp.length; k++)
      sp[k].className = (sp[k].getAttribute("data-v") === "LOG") === !!s.sw_log ? "on" : "";
    $("sweep").textContent = s.sweep ? "SWEEP ON" : "SWEEP OFF";
    $("sweep").className = "btn big" + (s.sweep ? " on" : "");
    $("sweepnote").textContent = s.sweep ? "sweeping " + a.join(" ") + " → " + b.join(" ") : "";
    if (s.wave === "USER" && !userTable) loadUser();
    if (!draft) drawPreview(currentTable());
  }

  function renderInfo() {
    var i = info;
    applyTheme(String(i.theme || "bench").toLowerCase());
    $("vercyd").textContent = i.cyd || "–";
    $("veravr").textContent = i.avr || "not answering";
    $("avrstate").textContent = i.avr ? "" : "waveform chip not answering";
    $("netstat").textContent = i.net || "–";
    $("netip").textContent = i.ip || "–";
    $("calstat").textContent = i.cal === "NOMINAL" ? "Nominal (computed from design values)" : (i.cal || "–");
    $("caltag").hidden = i.cal !== "NOMINAL";
    $("pwclear").disabled = !i.pw;
    showConn();
  }

  function banner() {
    var b = $("banner"), text = "";
    if (!connected) text = "Lost the connection to the generator. Retrying every 2 seconds…";
    else if (info && !info.avr) text = "The waveform chip (AVR) isn't answering, so settings can't be changed. Check the AVR board's power.";
    b.textContent = text;
    b.className = "banner" + (text ? " on" : "");
  }

  // ---------- themes ----------
  function themeBar() {
    var html = "";
    DDS.THEMES.forEach(function (t) { html += '<span data-t="' + t[0] + '">' + t[1] + "</span>"; });
    $("theme").innerHTML = html;
  }

  function applyTheme(name) {
    document.body.setAttribute("data-theme", name);
    try { localStorage.setItem("cyd-dds-theme", name); } catch (x) {}
    var items = $("theme").children || [];
    for (var i = 0; i < items.length; i++) items[i].className = items[i].getAttribute("data-t") === name ? "on" : "";
    if (!draft) drawPreview(currentTable()); else drawPreview(draft);
  }

  // ---------- value entry ----------
  var FIELDS = {
    freq: {label: "Frequency", kind: "freq", cmd: "FREQ", hint: "e.g. 1.5k, 440, 250 kHz"},
    vpp: {label: "Amplitude (Vpp)", kind: "volt", cmd: "VOLT", hint: "e.g. 2, 500m"},
    offset: {label: "Offset (V)", kind: "volt", cmd: "VOLT:OFFS", hint: "e.g. -1.2, 300m"},
    hsfreq: {label: "HS frequency", kind: "freq", cmd: "HS:FREQ", hint: "e.g. 1M, 8 MHz"},
    swstart: {label: "Sweep start", kind: "freq", cmd: "SWE:STAR", hint: "e.g. 100"},
    swstop: {label: "Sweep stop", kind: "freq", cmd: "SWE:STOP", hint: "e.g. 10k"},
    swtime: {label: "Sweep time", kind: "time", cmd: "SWE:TIME", hint: "e.g. 2 s, 500 ms"}
  };

  function startEntry(id) {
    var f = FIELDS[id];
    if (!f || !state) return;
    entryTarget = id;
    var cur = {freq: state.freq, vpp: state.vpp, offset: state.offset, hsfreq: state.hs_freq,
               swstart: state.sw_start, swstop: state.sw_stop, swtime: state.sw_time}[id];
    $("entrylbl").textContent = f.label;
    $("entrybox").value = String(cur);
    $("entrybox").placeholder = f.hint;
    $("entrymsg").textContent = f.hint;
    $("entrymsg").className = "msg";
    $("entry").hidden = false;
    $("entrybox").focus();
    $("entrybox").select();
  }

  function commitEntry() {
    var f = FIELDS[entryTarget];
    if (!f) return;
    var p = DDS.scpiParam($("entrybox").value, f.kind);
    if (!p.ok) { entryError(p.error); return; }
    var cb = function (r, e, m) {
      if (e) entryError(m || ("Error " + e));
      else cancelEntry();
    };
    cb.quiet = true;
    send(f.cmd + " " + p.param, cb);
  }

  function entryError(text) {
    $("entrymsg").textContent = text;
    $("entrymsg").className = "msg bad";
  }

  function cancelEntry() {
    entryTarget = null;
    $("entry").hidden = true;
  }

  // ---------- waveform preview, drawing and upload ----------
  function currentTable() {
    if (!state) return null;
    if (state.wave === "USER") return userTable;
    return DDS.waveTable(state.wave);
  }

  function cssVar(name) {
    return getComputedStyle(document.body).getPropertyValue(name).trim() || "#38bdf8";
  }

  function drawPreview(t) {
    var c = $("preview"), ctx = c.getContext("2d");
    var w = c.width, h = c.height;
    ctx.clearRect(0, 0, w, h);
    ctx.strokeStyle = cssVar("--line");
    ctx.lineWidth = 1;
    for (var g = 1; g < 4; g++) {
      ctx.beginPath(); ctx.moveTo(0, g * h / 4); ctx.lineTo(w, g * h / 4); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(g * w / 4, 0); ctx.lineTo(g * w / 4, h); ctx.stroke();
    }
    if (!t) return;
    ctx.strokeStyle = cssVar("--accent");
    ctx.lineWidth = 2;
    ctx.beginPath();
    for (var i = 0; i < 256; i++) {
      var x = i / 255 * w, y = h - 6 - t[i] / 255 * (h - 12);
      if (i) ctx.lineTo(x, y); else ctx.moveTo(x, y);
    }
    ctx.stroke();
  }

  function loadUser() {
    send("DATA:USER?", function (r, e) {
      if (e) return;
      var p = DDS.parseCsv(r);
      if (p.ok) { userTable = p.values; if (!draft) drawPreview(currentTable()); }
    });
  }

  function startDraft(values, note) {
    draft = values;
    drawPreview(draft);
    $("senduser").hidden = false;
    $("canceluser").hidden = false;
    $("usermsg").textContent = note;
    $("usermsg").className = "msg";
  }

  function endDraft() {
    draft = null;
    drawing = false;
    $("preview").className = "";
    $("senduser").hidden = true;
    $("canceluser").hidden = true;
    $("draw").className = "btn";
    drawPreview(currentTable());
  }

  function sendDraft() {
    var values = draft;
    if (!values) return;
    send("DATA:USER " + DDS.toCsv(values), function (r, e) {
      if (e) return;
      userTable = values;
      send("FUNC USER");
      endDraft();
      $("usermsg").textContent = "Sent: now playing the user wave.";
    });
  }

  var lastDraw = null;
  function drawAt(ev) {
    var c = $("preview"), rect = c.getBoundingClientRect();
    var i = Math.round((ev.clientX - rect.left) / rect.width * 255);
    var v = Math.round((1 - (ev.clientY - rect.top - 3) / (rect.height - 6)) * 255);
    i = Math.max(0, Math.min(255, i));
    v = Math.max(0, Math.min(255, v));
    if (lastDraw && lastDraw[0] !== i) {   // fill the columns between two pointer samples
      var step = i > lastDraw[0] ? 1 : -1;
      for (var k = lastDraw[0]; k !== i; k += step)
        draft[k] = Math.round(lastDraw[1] + (v - lastDraw[1]) * (k - lastDraw[0]) / (i - lastDraw[0]));
    }
    draft[i] = v;
    lastDraw = [i, v];
    drawPreview(draft);
  }

  function readCsvFile(file) {
    var fr = new FileReader();
    fr.onload = function () {
      var p = DDS.parseCsv(fr.result);
      if (!p.ok) {
        $("usermsg").textContent = file.name + ": " + p.error;
        $("usermsg").className = "msg bad";
        return;
      }
      startDraft(p.values, file.name + ": 256 values loaded. Check the preview, then send it.");
    };
    fr.readAsText(file);
  }

  // ---------- presets ----------
  function loadPresets() {
    var html = "";
    for (var n = 0; n < 10; n++)
      html += '<div class="slot empty" data-n="' + n + '"><div class="n">' + n +
              ' <button class="btn" data-save="' + n + '">Save</button></div><div class="s" id="slot' + n + '">empty</div></div>';
    $("slots").innerHTML = html;
    for (var k = 0; k < 10; k++) loadSlot(k);
  }

  function loadSlot(n) {
    send("MEM:STAT:SUMM? " + n, function (r, e) {
      if (e) return;
      var s = DDS.parseSummary(r), el = document.getElementById("slot" + n);
      if (!el) return;
      el.parentNode.className = "slot" + (s ? "" : " empty");
      el.textContent = s ? DDS.formatFreq(s.freq).join(" ") + " · " + s.wave + " · " + s.vpp + " V" : "empty";
    });
  }

  // ---------- updates ----------
  var updTimer = null;
  function pollUpdate() {
    send("SYST:UPD:STAT?", function (r, e) {
      if (e) return;
      var m = /^"([A-Z]*)","(.*)"$/.exec(r) || [];
      var phase = m[1] || "", words = m[2] || "";
      $("updwords").textContent = words || "Checks GitHub for a newer release, only when you ask.";
      $("checkupd").disabled = phase === "CHECKING" || phase === "INSTALLING";
      var busy = phase === "CHECKING" || phase === "INSTALLING";
      if (phase === "AVAILABLE" || phase === "UPTODATE") {
        send("SYST:UPD:LAT?", function (r2, e2) {
          if (e2) return;
          var p = r2.split(",");
          var cyd = p[2] === "1", avr = p[3] === "1";
          $("updoffer").hidden = !(cyd || avr);
          $("instcyd").hidden = !cyd;
          $("instavr").hidden = cyd || !avr;   // the CYD first, then the AVR
          $("instcyd").textContent = "Update to " + p[0].replace(/"/g, "");
          $("updofferwords").textContent = cyd ? "The CYD restarts into the new version." : "Updates the waveform chip.";
        });
      } else {
        $("updoffer").hidden = true;
      }
      clearTimeout(updTimer);
      if (busy) updTimer = setTimeout(pollUpdate, 1000);
    });
  }

  function installPart(part) {
    $("updmsg").textContent = "Installing… the page reconnects when the CYD restarts.";
    $("updmsg").className = "msg";
    var cb = function (r, e, m) {
      if (e) { $("updmsg").textContent = m; $("updmsg").className = "msg bad"; }
      pollUpdate();
    };
    cb.quiet = true;
    send("SYST:UPD:INST " + part, cb);
    setTimeout(pollUpdate, 500);
  }

  // ---------- drawer, console, password ----------
  function drawer(openIt) {
    document.body.className = openIt ? "open" : "";
    if (openIt && connected) {
      pollUpdate();
      send("SYST:UPD:URL?", function (r, e) { if (!e) $("devurl").value = r.replace(/^"|"$/g, ""); });
    }
  }

  function consoleLine(text, cls) {
    var c = $("console"), d = document.createElement("div");
    d.className = cls || "";
    d.textContent = text;
    c.appendChild(d);
    c.scrollTop = c.scrollHeight;
  }

  function consoleSend() {
    var line = $("scpibox").value.trim();
    if (!line) return;
    consoleLine("> " + line, "q");
    var cb = function (r, e, m) {
      if (r) consoleLine(r);
      if (e) consoleLine(e + ', "' + m + '"', "e");
      if (!r && !e) consoleLine("(ok)");
    };
    cb.quiet = true;
    send(line, cb);
    $("scpibox").value = "";
  }

  function setPassword(pw) {
    var cb = function (r, e, m) {
      $("pwmsg").className = "msg" + (e ? " bad" : "");
      $("pwmsg").textContent = e ? m : pw ? "Password set. Browsers will ask for it (user name: cyd) when they next open the page."
                                          : "Password cleared. The page is open to anyone on the network.";
      $("pwbox").value = "";
    };
    cb.quiet = true;
    send("SYST:COMM:LAN:WPAS " + DDS.scpiString(pw), cb);
  }

  var toastTimer = null;
  function toast(text, bad) {
    var t = $("toast");
    t.textContent = text;
    t.className = "toast on" + (bad ? " bad" : "");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(function () { t.className = "toast"; }, 3000);
  }

  // ---------- wiring ----------
  function attr(ev, name) {
    var el = ev.target;
    while (el && el.getAttribute) {
      var v = el.getAttribute(name);
      if (v !== null && v !== undefined && v !== "") return v;
      el = el.parentNode;
    }
    return null;
  }

  function wire() {
    $("waves").addEventListener("click", function (ev) { var w = attr(ev, "data-w"); if (w) send("FUNC " + w); });
    $("theme").addEventListener("click", function (ev) {
      var t = attr(ev, "data-t");
      if (t) { applyTheme(t); send("DISP:THEM " + t.toUpperCase()); }
    });
    $("spacing").addEventListener("click", function (ev) { var v = attr(ev, "data-v"); if (v) send("SWE:SPAC " + v); });
    ["freq", "vpp", "offset", "hsfreq", "swstart", "swstop", "swtime"].forEach(function (id) {
      $(id).addEventListener("click", function () { startEntry(id); });
    });
    $("entryok").addEventListener("click", commitEntry);
    $("entrycancel").addEventListener("click", cancelEntry);
    $("entrybox").addEventListener("keydown", function (ev) {
      if (ev.key === "Enter") commitEntry();
      else if (ev.key === "Escape") cancelEntry();
    });
    $("output").addEventListener("click", function () { if (state) send("OUTP " + (state.output ? "OFF" : "ON")); });
    $("sync").addEventListener("click", function () { if (state) send("OUTP:SYNC " + (state.sync ? "OFF" : "ON")); });
    $("hs").addEventListener("click", function () { if (state) send("HS:STAT " + (state.hs ? "OFF" : "ON")); });
    $("sweep").addEventListener("click", function () { if (state) send("SWE:STAT " + (state.sweep ? "OFF" : "ON")); });

    $("slots").addEventListener("click", function (ev) {
      var save = attr(ev, "data-save");
      if (save !== null) {
        ev.stopPropagation();
        send("*SAV " + save, function (r, e) { if (!e) { toast("Saved to slot " + save); loadSlot(+save); } });
        return;
      }
      var n = attr(ev, "data-n");
      if (n !== null && document.getElementById("slot" + n).textContent !== "empty")
        send("*RCL " + n, function (r, e) { if (!e) toast("Recalled slot " + n); });
    });

    $("draw").addEventListener("click", function () {
      drawing = !drawing;
      $("draw").className = "btn" + (drawing ? " on" : "");
      $("preview").className = drawing ? "drawing" : "";
      if (drawing && !draft) startDraft((currentTable() || DDS.waveTable("SIN")).slice(), "Draw on the preview, then send it.");
    });
    $("preview").addEventListener("pointerdown", function (ev) {
      if (!drawing) return;
      lastDraw = null;
      $("preview").setPointerCapture(ev.pointerId);
      drawAt(ev);
    });
    $("preview").addEventListener("pointermove", function (ev) { if (drawing && ev.buttons) drawAt(ev); });
    $("preview").addEventListener("pointerup", function () { lastDraw = null; });
    $("upload").addEventListener("click", function () { $("csvfile").click(); });
    $("csvfile").addEventListener("change", function () {
      var f = $("csvfile").files[0];
      if (f) readCsvFile(f);
      $("csvfile").value = "";
    });
    $("senduser").addEventListener("click", sendDraft);
    $("canceluser").addEventListener("click", function () { endDraft(); $("usermsg").textContent = ""; });

    $("gear").addEventListener("click", function () { drawer(true); });
    $("closedrawer").addEventListener("click", function () { drawer(false); });
    $("scrim").addEventListener("click", function () { drawer(false); });
    $("scpisend").addEventListener("click", consoleSend);
    $("scpibox").addEventListener("keydown", function (ev) { if (ev.key === "Enter") consoleSend(); });
    $("pwset").addEventListener("click", function () {
      var pw = $("pwbox").value;
      if (!pw) { $("pwmsg").textContent = "Type a password first."; $("pwmsg").className = "msg bad"; return; }
      setPassword(pw);
    });
    $("pwclear").addEventListener("click", function () { setPassword(""); });
    $("bright").addEventListener("change", function () { send("DISP:BRIG " + $("bright").value); });
    $("checkupd").addEventListener("click", function () {
      $("updmsg").textContent = "";
      send("SYST:UPD:CHEC");
      setTimeout(pollUpdate, 300);
    });
    $("instcyd").addEventListener("click", function () { installPart("CYD"); });
    $("instavr").addEventListener("click", function () { installPart("AVR"); });
    $("devurlset").addEventListener("click", function () {
      var cb = function (r, e, m) {
        $("updmsg").className = "msg" + (e ? " bad" : "");
        $("updmsg").textContent = e ? "Not a usable URL (http:// or https://, no spaces or quotes)." : "Saved. Check now uses it.";
      };
      cb.quiet = true;
      send("SYST:UPD:URL " + DDS.scpiString($("devurl").value.trim()), cb);
    });
  }

  document.addEventListener("DOMContentLoaded", function () {
    var saved = null;
    try { saved = localStorage.getItem("cyd-dds-theme"); } catch (x) {}
    themeBar();
    wavesBar();
    if (saved) applyTheme(saved);
    wire();
    drawPreview(null);
    showConn();
    connect();
  });
})();
