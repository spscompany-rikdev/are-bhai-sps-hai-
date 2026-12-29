// Address bar helpers: instant answers (calculator, unit converter), emoji by name, the shortcut cheat sheet and the suggestion list.
// Pure functions are exported as window.SPSOmni so tests can run them in Node; the DOM part is in SPSOmni.attach().
(function (root) {
  "use strict";

  // ---------------- calculator: a small recursive-descent parser (no eval) ----------------
  function calc(src) {
    var s = String(src).replace(/^\s*=/, "").replace(/×/g, "*").replace(/÷/g, "/").replace(/,/g, "."), i = 0;
    var FN = { sqrt: Math.sqrt, abs: Math.abs, sin: Math.sin, cos: Math.cos, tan: Math.tan, ln: Math.log, log: Math.log10, exp: Math.exp, round: Math.round, floor: Math.floor, ceil: Math.ceil };
    var CONST = { pi: Math.PI, e: Math.E };
    function ws() { while (i < s.length && /\s/.test(s[i])) i++; }
    function num() {
      ws(); var m = /^(\d+\.?\d*|\.\d+)(e[+-]?\d+)?/i.exec(s.slice(i));
      if (!m) throw 0; i += m[0].length; return parseFloat(m[0]);
    }
    function atom() {
      ws();
      if (s[i] === "(") { i++; var v = add(); ws(); if (s[i] !== ")") throw 0; i++; return v; }
      if (s[i] === "-") { i++; return -pow(); }
      if (s[i] === "+") { i++; return pow(); }
      var m = /^[a-z]+/i.exec(s.slice(i));
      if (m) {
        var w = m[0].toLowerCase(); i += w.length; ws();
        if (CONST[w] !== undefined && s[i] !== "(") return CONST[w];
        if (FN[w] && s[i] === "(") { i++; var a = add(); ws(); if (s[i] !== ")") throw 0; i++; return FN[w](a); }
        throw 0;
      }
      return num();
    }
    function pct() { var v = atom(); ws(); while (s[i] === "%") { i++; v = v / 100; ws(); } return v; }
    function pow() { var b = pct(); ws(); if (s[i] === "^") { i++; return Math.pow(b, pow()); } return b; }
    function mul() { var v = pow(); for (;;) { ws(); if (s[i] === "*") { i++; v *= pow(); } else if (s[i] === "/") { i++; v /= pow(); } else return v; } }
    function add() { var v = mul(); for (;;) { ws(); if (s[i] === "+") { i++; v += mul(); } else if (s[i] === "-") { i++; v -= mul(); } else return v; } }
    if (/^\s*\d{4}-\d{1,2}-\d{1,2}\s*$/.test(s)) return null;   // a date, not a subtraction
    if (!/\d/.test(s) || !/[-+*\/^%(]|sqrt|sin|cos|tan|ln|log|exp|abs|round|floor|ceil/i.test(s.replace(/^\s*-/, ""))) return null;
    if (/^[\s\d.]*$/.test(s)) return null;
    try { var r = add(); ws(); if (i !== s.length || !isFinite(r)) return null; return r; } catch (e) { return null; }
  }
  function fmt(n) {
    if (Math.abs(n) >= 1e15 || (Math.abs(n) < 1e-7 && n !== 0)) return n.toExponential(6).replace(/\.?0+e/, "e");
    return String(Math.round(n * 1e10) / 1e10);
  }

  // ---------------- units ----------------
  var U = {
    length: { m: 1, km: 1000, cm: 0.01, mm: 0.001, mi: 1609.344, mile: 1609.344, miles: 1609.344, yd: 0.9144, ft: 0.3048, foot: 0.3048, feet: 0.3048, in: 0.0254, inch: 0.0254, inches: 0.0254, nmi: 1852 },
    mass: { kg: 1, g: 0.001, mg: 0.000001, t: 1000, lb: 0.45359237, lbs: 0.45359237, oz: 0.028349523125, st: 6.35029318 },
    volume: { l: 1, ml: 0.001, gal: 3.785411784, qt: 0.946352946, pt: 0.473176473, cup: 0.2365882365, floz: 0.0295735295625, tbsp: 0.01478676478125, tsp: 0.00492892159375, m3: 1000 },
    speed: { "m/s": 1, "km/h": 1 / 3.6, kmh: 1 / 3.6, kph: 1 / 3.6, mph: 0.44704, kn: 0.514444, knot: 0.514444, knots: 0.514444 },
    data: { b: 1, kb: 1000, mb: 1e6, gb: 1e9, tb: 1e12, kib: 1024, mib: 1048576, gib: 1073741824, tib: 1099511627776 },
    time: { s: 1, sec: 1, min: 60, h: 3600, hr: 3600, day: 86400, days: 86400, week: 604800, weeks: 604800 }
  };
  var TEMP = { c: 1, f: 1, k: 1, "°c": 1, "°f": 1 };
  function unitOf(u) { u = u.toLowerCase().replace(/\.$/, ""); for (var k in U) if (Object.prototype.hasOwnProperty.call(U[k], u)) return { kind: k, f: U[k][u], name: u }; return null; }
  function temp(v, from, to) {
    from = from.replace("°", ""); to = to.replace("°", "");
    var c = from === "c" ? v : from === "f" ? (v - 32) * 5 / 9 : v - 273.15;
    return to === "c" ? c : to === "f" ? c * 9 / 5 + 32 : c + 273.15;
  }
  function convert(src) {
    var m = /^\s*(-?\d+(?:[.,]\d+)?)\s*([a-z°\/0-9]+)\s+(?:to|in|into|as|=)\s+([a-z°\/0-9]+)\s*$/i.exec(String(src));
    if (!m) return null;
    var v = parseFloat(m[1].replace(",", ".")), a = m[2].toLowerCase(), b = m[3].toLowerCase();
    if (TEMP[a] && TEMP[b]) { var r = temp(v, a, b); return { text: fmt(r) + " " + b.replace("°", "").toUpperCase(), value: fmt(r) }; }
    var x = unitOf(a), y = unitOf(b);
    if (!x || !y || x.kind !== y.kind) return null;
    var out = v * x.f / y.f;
    return { text: fmt(out) + " " + y.name, value: fmt(out) };
  }

  // ---------------- emoji by name ( ":heart" ) ----------------
  var EMOJI = { smile: "😄", grin: "😁", joy: "😂", laugh: "😆", wink: "😉", blush: "😊", heart: "❤️", love: "😍", kiss: "😘", cool: "😎", think: "🤔", cry: "😢", sad: "😞", angry: "😠", scream: "😱", sleep: "😴", party: "🥳", clap: "👏", thumbsup: "👍", thumbsdown: "👎", ok: "👌", wave: "👋", pray: "🙏", muscle: "💪", fire: "🔥", star: "⭐", sparkles: "✨", rocket: "🚀", tada: "🎉", gift: "🎁", cake: "🎂", pizza: "🍕", coffee: "☕", beer: "🍺", apple: "🍎", sun: "☀️", moon: "🌙", cloud: "☁️", rain: "🌧️", snow: "❄️", rainbow: "🌈", flower: "🌸", tree: "🌳", dog: "🐶", cat: "🐱", bird: "🐦", fish: "🐟", bug: "🐛", check: "✅", cross: "❌", warning: "⚠️", question: "❓", bulb: "💡", lock: "🔒", key: "🔑", shield: "🛡️", bell: "🔔", book: "📖", pencil: "✏️", phone: "📱", computer: "💻", camera: "📷", music: "🎵", money: "💰", gem: "💎", trophy: "🏆", flag: "🚩", home: "🏠", car: "🚗", plane: "✈️", ship: "🚢", bike: "🚲", clock: "🕒", hourglass: "⌛", globe: "🌍", eyes: "👀", skull: "💀", ghost: "👻", robot: "🤖", poop: "💩", hundred: "💯", boom: "💥", zzz: "💤", arrowright: "➡️", arrowleft: "⬅️", arrowup: "⬆️", arrowdown: "⬇️" };
  function emoji(src) {
    var m = /^\s*:([a-z]{1,16})\s*$/i.exec(String(src));
    if (!m) return [];
    var q = m[1].toLowerCase(), r = [];
    Object.keys(EMOJI).sort().forEach(function (k) { if (k.indexOf(q) === 0) r.push({ name: k, ch: EMOJI[k] }); });
    Object.keys(EMOJI).sort().forEach(function (k) { if (k.indexOf(q) > 0) r.push({ name: k, ch: EMOJI[k] }); });
    return r.slice(0, 12);
  }

  // ---------------- keyboard shortcuts ----------------
  var KEYS = [["Ctrl+T", "New tab"], ["Ctrl+W", "Close tab"], ["Ctrl+Shift+T", "Reopen closed tab"], ["Ctrl+N", "New window"], ["Ctrl+Shift+N", "New private window"], ["Ctrl+L", "Address bar"], ["Ctrl+F", "Find in page"], ["Ctrl+D", "Bookmark this page"], ["Ctrl+J", "Downloads"], ["Ctrl+H", "History"], ["Ctrl+Shift+P", "Command palette"], ["F5", "Reload"], ["Alt+Left / Alt+Right", "Back / forward"], ["Ctrl+Tab", "Next tab"], ["Ctrl++ / Ctrl+- / Ctrl+0", "Zoom in / out / reset"], ["F11", "Full screen"], ["F12", "Developer tools"]];
  function wantsKeys(src) { return /^\s*(\?|\/keys|\/shortcuts)\s*$/i.test(String(src)); }

  // ---------------- weather question: "weather paris", "weather in paris", "paris weather" -> the city ----------------
  function weatherCity(src) {
    var t = String(src || "").trim(), m;
    var NAME = "([\\p{L}][\\p{L}\\s.,'-]{1,60})";
    m = new RegExp("^weather(?:\\s+(?:in|for|at))?\\s+" + NAME + "$", "iu").exec(t) || new RegExp("^" + NAME + "\\s+weather$", "iu").exec(t);
    if (!m) return null;
    var c = m[1].replace(/\s+/g, " ").trim();
    return c.length >= 2 && !/^(today|now|tomorrow|forecast|report)$/i.test(c) ? c : null;
  }
  function weatherRow(w) {
    if (!w || !w.ok || typeof w.temp !== "number") return null;
    var label = Math.round(w.temp) + "\u00b0C \u00b7 " + String(w.text || "");
    return { kind: "answer", label: label, hint: "Weather \u00b7 " + String(w.city || ""), copy: label };
  }
  // "wiki cats" with the keyword "wiki" -> a row that says which engine will be used.  keywords: [{k, n}]
  function keywordRow(text, keywords) {
    var m = /^(\S+)\s+(\S.*)$/.exec(String(text || "").trim());
    if (!m || !keywords) return null;
    var k = m[1].toLowerCase();
    for (var i = 0; i < keywords.length; i++) if (keywords[i].k === k) return { kind: "keyword", label: "Search " + keywords[i].n + " for \u201c" + m[2] + "\u201d", hint: "Keyword \u00b7 " + k, text: String(text).trim() };
    return null;
  }

  function isSerpUrl(u) {
    return /^https?:\/\/([^/]+\.)?(google\.[a-z.]+\/search|duckduckgo\.com\/\?|bing\.com\/search|search\.brave\.com\/search|startpage\.com\/do\/search|ecosia\.org\/search)/i.test(u || "");
  }
  function looksLikeAddress(t) {
    return /^https?:\/\/\S+$/i.test(t) || /^sps:\/\/\S+$/i.test(t) || /^[^\s\/?#@]+\.[a-z]{2,}(?:[\/?#]\S*)?$/i.test(t) || /^localhost(?::\d+)?(?:\/\S*)?$/i.test(t);
  }
  function scoreMatch(item, q) {
    var url = String(item.url || ""), title = String(item.title || "");
    var lowTitle = title.toLowerCase(), host = "";
    try { host = new URL(url).hostname.toLowerCase().replace(/^www\./, ""); } catch (e) { host = url.replace(/^https?:\/\//i, "").split("/")[0].toLowerCase(); }
    var path = url.replace(/^https?:\/\/[^/]+/i, "").toLowerCase();
    if (!q) return 0;
    if (host.indexOf(q) === 0) return 100 - Math.min(20, host.length - q.length);
    if (q.length < 2) return 0;   // single-letter queries only match site starts, not random history
    if (lowTitle.indexOf(q) === 0) return 85;
    if (host.indexOf("." + q) >= 0) return 72;
    if ((" " + lowTitle).indexOf(" " + q) >= 0) return 60;
    if (q.length >= 3 && path.indexOf("/" + q) >= 0 && !isSerpUrl(url)) return 30;
    return 0;
  }

  // ---------------- what the list shows for a typed text ----------------
  // opts: {answers, calc, units, emoji, keys, history:[{url,title}], bookmarks:[{url,title}], web:[string], addr: bool, keywords:[{k,n}], weather: row, chrome: bool, engine: string}
  function build(text, opts) {
    var t = String(text || "").trim(), out = [];
    if (!t) return out;
    if (opts.keys && wantsKeys(t)) { KEYS.forEach(function (k) { out.push({ kind: "key", label: k[1], hint: k[0] }); }); return out; }
    if (opts.answers) {
      if (opts.calc) { var c = calc(t); if (c !== null) out.push({ kind: "answer", label: fmt(c), hint: "Calculator · Enter copies", copy: fmt(c) }); }
      if (opts.units) { var u = convert(t); if (u) out.push({ kind: "answer", label: u.text, hint: "Conversion · Enter copies", copy: u.value }); }
    }
    if (opts.weather) out.push(opts.weather);
    var kr = keywordRow(t, opts.keywords); if (kr) out.push(kr);
    if (opts.emoji) emoji(t).forEach(function (e) { out.push({ kind: "emoji", label: e.ch + "  :" + e.name, hint: "Enter copies", copy: e.ch }); });
    var isAddr = looksLikeAddress(t);
    var localRows = [];
    if (opts.addr) {
      var q = t.toLowerCase(), seen = {};
      var collect = function (list, kind) {
        (list || []).forEach(function (x, idx) {
          if (!x || !x.url || seen[x.url]) return;
          if (isSerpUrl(x.url) && q.indexOf("://") < 0) return;
          var sc = scoreMatch(x, q);
          if (sc > 0) {
            seen[x.url] = 1;
            localRows.push({ sc: sc + (kind === "bookmark" ? 12 : 0), idx: idx, row: { kind: kind, label: x.title || x.url, hint: x.url.replace(/^https?:\/\//, "").slice(0, 60), url: x.url } });
          }
        });
      };
      collect(opts.bookmarks, "bookmark");
      collect((opts.history || []).slice().reverse(), "history");
      localRows.sort(function (a, b) { return b.sc - a.sc || a.idx - b.idx; });
    }
    if (opts.chrome) {
      var leadAction = isAddr
        ? { kind: "go", label: t, hint: "Open address", text: t }
        : { kind: "search", label: t, hint: (opts.engine || "Google") + " Search", text: t };
      if (!kr) out.push(leadAction);
      if (isAddr) {
        localRows.slice(0, 4).forEach(function (m) { out.push(m.row); });
      } else {
        var engLbl = (opts.engine || "Google") + " Suggestion";
        var webList = Array.isArray(opts.web) ? opts.web : [];
        var webSeen = {}; webSeen[t.toLowerCase()] = 1;
        webList.forEach(function (s) {
          var k = String(s || "").toLowerCase();
          if (!k || webSeen[k] || out.length >= 8) return;
          webSeen[k] = 1;
          out.push({ kind: "search", label: s, hint: engLbl, text: s });
        });
        var maxLocal = webList.length ? 2 : 3;
        localRows.filter(function (m) { return m.sc >= 60; }).slice(0, maxLocal).forEach(function (m) {
          if (out.length < 11) out.push(m.row);
        });
      }
      return out.slice(0, 12);
    }
    localRows.slice(0, 4).forEach(function (m) { if (out.length < 14) out.push(m.row); });
    (opts.web || []).forEach(function (s) { if (out.length < 14) out.push({ kind: "search", label: s, hint: "Search", text: s }); });
    return out.slice(0, 14);
  }

  // ---------------- the drop-down under a search box (used by the new-tab page) ----------------
  // cfg: {input, box, send(cmd, args) -> Promise, opts() -> build options, ui() -> {web, weather: bool}, engine: "DuckDuckGo", onPick(row)}
  // Local rows (answers, keywords, bookmarks, history) appear at once; web suggestions and the weather answer arrive a moment later.
  function attach(cfg) {
    var list = [], sel = -1, seq = 0, timer = 0, wxTimer = 0, webRows = [], wxRow = null, doc = root.document;
    function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
    function looksLikeAddress(t) { return /^https?:\/\/\S+$/i.test(t) || /^[^\s\/?#@]+\.[a-z]{2,}(?:[\/?#]\S*)?$/i.test(t) || /^localhost(?::\d+)?(?:\/\S*)?$/i.test(t); }
    function rows(t) {
      var o = cfg.opts(); o.web = webRows; o.weather = wxRow;
      var r = build(t, o), lead = 0, i;
      for (i = 0; i < r.length; i++) { if (r[i].kind === "answer" || r[i].kind === "emoji" || r[i].kind === "key" || r[i].kind === "keyword") lead = i + 1; else break; }
      if (r.length && r[0].kind === "key") return r;
      var first = looksLikeAddress(t) ? { kind: "go", label: t, hint: "Open this address", text: t } : { kind: "search", label: t, hint: "Search with " + (cfg.engine || "your search engine"), text: t };
      r.splice(lead, 0, first);
      var seen = {}; return r.filter(function (x) { var k = x.kind + "|" + (x.url || x.text || x.label); if (seen[k]) return false; seen[k] = 1; return true; }).slice(0, 12);
    }
    function icon(x) {
      if (x.url && root.SPSFav) return root.SPSFav.html(x.url, 18);
      var names = { answer: "spark", emoji: "smile", key: "keyboard", search: "search", keyword: "search", go: "globe", bookmark: "star", history: "clock" };
      return typeof root.icon === "function" ? root.icon(names[x.kind] || "search", 18) : "";
    }
    function draw() {
      if (!list.length) { cfg.box.classList.remove("on"); cfg.box.innerHTML = ""; cfg.input.setAttribute("aria-expanded", "false"); return; }
      cfg.box.innerHTML = list.map(function (x, i) {
        return '<div class="row' + (i === sel ? " sel" : "") + '" role="option" data-n="' + i + '" aria-selected="' + (i === sel) + '">' + icon(x) + '<span class="lbl">' + esc(x.label) + '</span><small>' + esc(x.hint || "") + "</small></div>";
      }).join("");
      cfg.box.classList.add("on"); cfg.input.setAttribute("aria-expanded", "true");
    }
    function close() { seq++; list = []; sel = -1; webRows = []; wxRow = null; draw(); }
    function refresh(t) { list = rows(t); draw(); }
    function update() {
      var t = cfg.input.value, my = ++seq; sel = -1; webRows = []; wxRow = null;
      if (!t.trim()) { list = []; draw(); return; }
      refresh(t);
      var u = cfg.ui ? cfg.ui() : {};
      var city = u.answers !== false && u.web ? weatherCity(t) : null;
      if (city) { clearTimeout(wxTimer); wxTimer = setTimeout(function () { cfg.send("weather", { city: city, omni: true }).then(function (w) { var r = weatherRow(w); if (my === seq && r) { wxRow = r; refresh(cfg.input.value); } }).catch(function () {}); }, 350); }
      if (u.web && t.trim().length >= 1 && !/^[a-z]+:\/\//i.test(t.trim()) && !/^[=:?\/]/.test(t.trim()) && !looksLikeAddress(t.trim()))
        cfg.send("suggest", { q: t.trim() }).then(function (r) { if (my !== seq || !r || !r.s || !r.s.length) return; webRows = r.s; refresh(cfg.input.value); }).catch(function () {});
    }
    function pick(n) {
      var x = list[n]; if (!x) return;
      if (x.kind === "key") return;
      if (x.copy) { try { root.navigator.clipboard.writeText(x.copy); } catch (e) {} cfg.input.value = ""; close(); return; }
      close(); cfg.onPick(x);
    }
    cfg.input.setAttribute("role", "combobox"); cfg.input.setAttribute("aria-autocomplete", "list"); cfg.input.setAttribute("aria-expanded", "false"); cfg.box.setAttribute("role", "listbox");
    cfg.input.addEventListener("input", function () { clearTimeout(timer); timer = setTimeout(update, 50); });
    cfg.input.addEventListener("keydown", function (e) {
      if (e.key === "Escape") { if (list.length) { e.preventDefault(); close(); } return; }
      if (!list.length) return;
      if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); sel += e.key === "ArrowDown" ? 1 : -1; if (sel >= list.length) sel = -1; if (sel < -1) sel = list.length - 1; draw(); return; }
      if (e.key === "Enter" && sel >= 0) { e.preventDefault(); pick(sel); }
    });
    cfg.box.addEventListener("mousedown", function (e) { e.preventDefault(); });   // keep the focus in the input
    cfg.box.addEventListener("click", function (e) { var r = e.target.closest ? e.target.closest(".row") : null; if (r) pick(+r.getAttribute("data-n")); });
    cfg.input.addEventListener("blur", function () { setTimeout(function () { if (doc.activeElement !== cfg.input) close(); }, 150); });
    return { update: update, close: close, rows: rows, pick: pick };
  }

  var api = { calc: calc, convert: convert, emoji: emoji, keys: KEYS, wantsKeys: wantsKeys, build: build, fmt: fmt, weatherCity: weatherCity, weatherRow: weatherRow, keywordRow: keywordRow, attach: attach };
  root.SPSOmni = api;
  if (typeof module !== "undefined" && module.exports) module.exports = api;
})(typeof window !== "undefined" ? window : globalThis);
