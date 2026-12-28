/* Catalog-driven settings page.  Every setting in window.SPS_CATALOG (generated from the Python browser's 348 settings + the CEF additions) gets a row,
   so nothing can be "forgotten": the generator is the single source of truth.  Special panels (lockdown, sandbox, VPN, sync, extensions, per-site, filters) sit on top of their category. */
(function () {
  "use strict";
  var $ = function (i) { return document.getElementById(i); };
  var CAT = window.SPS_CATALOG || [], V = {}, DEF = {}, ITEM = {}, cur = "security", needRestart = false, timers = {};
  var ST = { live: ["Works now", "Applied immediately."], guard: ["Page guard", "Applied by the script that runs before every page (takes effect on the next page load)."], restart: ["Restart", "Applied the next time SPS Browser starts."], ui: ["Browser UI", "Changes how the browser itself behaves or looks."], saved: ["Saved only", "Stored, but not enforced by this engine yet. See SPS_ALL.txt."] };
  var LONG = { lockdown_whitelist: 1, emergency_block_domains: 1, custom_css: 1, vpn_conf: 1, trusted_download_domains: 1, popup_exceptions: 1, custom_error_pages_html: 1 };
  CAT.forEach(function (c) { c.items.forEach(function (it) { DEF[it.k] = it.d; ITEM[it.k] = it; }); });
  function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  function toast(t) { var e = document.createElement("div"); e.className = "toast"; e.textContent = t; document.body.appendChild(e); e.style.pointerEvents = "none"; setTimeout(function () { e.remove(); }, 2600); }
  function same(a, b) { return JSON.stringify(a) === JSON.stringify(b); }
  function save(k, v, quiet) {
    V[k] = v;
    return sps.send("setSetting", { key: k, value: v }).then(function (r) {
      if (r && r.needs_restart) { needRestart = true; $("banner").classList.add("on"); }
      if (!quiet) { var row = document.querySelector('[data-k="' + k + '"]'); if (row) row.classList.toggle("chg", !same(v, DEF[k])); }
      return r;
    }).catch(function (e) { toast("Not saved: " + (e && e.message || "refused")); return null; });
  }
  function ctl(it) {
    var v = V[it.k], k = esc(it.k);
    if (it.t === "bool") return '<button class="sw ' + (v ? "on" : "") + '" role="switch" aria-checked="' + !!v + '" data-sw="' + k + '"></button>';
    if (it.o) return '<select data-k2="' + k + '">' + it.o.map(function (o) { return '<option value="' + esc(o[0]) + '"' + (String(o[0]) === String(v) ? " selected" : "") + ">" + esc(o[1]) + "</option>"; }).join("") + "</select>";
    if (it.t === "int" || it.t === "num") {
      var r = it.r, step = it.t === "int" ? 1 : 0.05;
      var nv = esc(Number.isFinite(Number(v)) ? Number(v) : 0);
      var rng = r && r[1] - r[0] <= 400 ? '<input type="range" data-rg="' + k + '" min="' + esc(r[0]) + '" max="' + esc(r[1]) + '" step="' + step + '" value="' + nv + '">' : "";
      return rng + '<input type="number" style="width:90px" data-n="' + k + '" value="' + nv + '"' + (r ? ' min="' + esc(r[0]) + '" max="' + esc(r[1]) + '"' : "") + ' step="' + step + '">';
    }
    if (it.t === "dict" || it.t === "list") return '<textarea data-j="' + k + '" spellcheck="false">' + esc(JSON.stringify(v, null, 1)) + "</textarea>";
    if (LONG[it.k] || String(v).indexOf("\n") >= 0) return '<textarea data-t="' + k + '" spellcheck="false" placeholder="one per line">' + esc(v) + "</textarea>";
    return '<input type="text" style="width:300px;max-width:42vw" data-t="' + k + '" value="' + esc(v) + '">';
  }
  function row(it) {
    var wide = it.t === "dict" || it.t === "list" || LONG[it.k] || String(V[it.k]).indexOf("\n") >= 0;
    var s = ST[it.s] || ST.saved, stKey = ST[it.s] ? it.s : "saved";
    return '<div class="set' + (wide ? " wide" : "") + (same(V[it.k], DEF[it.k]) ? "" : " chg") + '" data-k="' + esc(it.k) + '"><div class="l">' + esc(it.l || it.k) +
      ' <span class="bd ' + esc(stKey) + '" title="' + esc(s[1]) + '">' + esc(s[0]) + '</span></div>' + (it.h ? '<div class="h">' + esc(it.h) + "</div>" : "") +
      '<div class="k">' + esc(it.k) + (it.py && it.py !== it.k ? " · Python: " + esc(it.py) : "") + (it.v ? " · " + esc(it.v) : "") + '</div><div class="c">' + ctl(it) +
      '<button class="btn-i reset" title="Reset to default" data-rs="' + esc(it.k) + '">' + icon("reset", 15) + '</button></div></div>';
  }
  function vpnCtx() { return { icon: icon, toast: toast, save: save, sps: sps, V: function () { return V; } }; }
  /* ---------- special panels ---------- */
  var PANELS = {
    lockdown: function () {
      var on = !!V.lockdown_mode;
      return '<div class="panel ' + (on ? "red" : "") + '"><h4>' + icon("siren", 20) + 'Emergency lockdown ' + (on ? '<span class="pill no">ACTIVE</span>' : '<span class="pill">off</span>') + '</h4>' +
        '<div class="mut">One switch that makes the browser safest right now: only https, no downloads, optional whitelist-only browsing, WebRTC/WebAssembly off, scripts off if you choose. ' +
        'The emergency block list works even when lockdown is off.</div><div class="row2"><button class="' + (on ? "primary" : "danger") + '" id="lk">' + (on ? "Turn lockdown OFF" : "Turn lockdown ON") + '</button>' +
        '<input type="text" id="lkr" style="width:260px" placeholder="Reason (optional, shown on the block page)" value="' + esc(V.lockdown_reason || "") + '"></div>' +
        '<div class="row2"><input type="text" id="lkt" style="width:340px" placeholder="Test an address, e.g. http://example.com"><button class="ghost" id="lktb">Check</button><span id="lkres" class="mut"></span></div></div>';
    },
    defapp: function () { return '<div class="panel"><h4>' + icon("globe", 20) + 'Default browser and system integration</h4><div id="dbs" class="mut">Checking...</div>' +
      '<div class="mut" style="margin-top:8px">Registers SPS Browser for web links (http, https, ftp) and for .html, .htm, .xhtml, .pdf, .svg, .webp and .mhtml files, and adds <b>Open with SPS Browser</b> to the right-click menu. No administrator rights are needed.</div>' +
      '<div class="row2"><button class="primary" id="dbset">Set as default browser</button><button class="ghost" id="dbreg">Register with the system</button><button class="ghost" id="dbun">Remove registration</button><button class="ghost" id="dbopen">Open the guide</button></div><div id="dbm" class="mut" style="margin-top:8px"></div></div>'; },
    sandbox: function () { return '<div class="panel"><h4>' + icon("layers", 20) + 'Sandbox status</h4><div id="sbx" class="mut">Loading...</div></div>'; },
    adblock: function () { return '<div class="panel"><h4>' + icon("shield", 20) + 'Ad and tracker blocker</h4><div id="fst" class="mut">Loading...</div>' +
      '<div class="mut" style="margin-top:8px">Built-in strict rules + EasyList, EasyPrivacy, uBlock filters/privacy/unbreak and Fanboy cookie notices, compiled into a token index (Rust) so checking a request takes microseconds. Cosmetic filters hide leftover ad boxes. YouTube ads are removed by a dedicated shield.</div>' +
      '<div class="row2"><button class="ghost" id="fref">Update filter lists now</button></div><h4 style="margin-top:14px">My filters</h4><textarea id="myf" placeholder="||ads.example.com^&#10;example.com##.banner&#10;! lines starting with ! are comments"></textarea><div class="row2"><button class="primary" id="myfs">Save my filters</button></div></div>'; },
    security: function () { return window.SPS_SAFE ? SPS_SAFE.html(vpnCtx()) : ""; },   // Safe video player panel: ui/assets/safe_panel.js
    network: function () { return window.SPS_VPN ? SPS_VPN.html(vpnCtx()) : ""; },   // SPS VPN panel: ui/assets/vpn_panel.js
    sync: function () { return '<div class="panel"><h4>' + icon("sync", 20) + 'Folder sync (encrypted)</h4><div class="mut">There is no SPS cloud. Pick a folder that your own sync tool already shares (OneDrive, Syncthing, Dropbox, a USB drive). SPS writes one encrypted file (AES-256-GCM, key from your passphrase, PBKDF2) into it and reads it on your other computers.</div>' +
      '<div class="row2"><input type="password" id="syp" placeholder="Sync passphrase" style="width:220px"><button class="primary" id="syup">Upload now</button><button class="ghost" id="sydn">Download and merge</button></div><div id="syr" class="mut" style="margin-top:8px"></div></div>'; },
    extensions: function () { return '<div class="panel"><h4>' + icon("puzzle", 20) + 'Extensions</h4><div class="mut">Chrome-style (Manifest V3) extensions: content scripts, CSS and declarativeNetRequest block rules. Pick an unpacked folder with a manifest.json. Extensions run with no access to your passwords, bookmarks or the browser itself.</div>' +
      '<div class="row2"><input type="text" id="extp" style="width:380px" placeholder="Folder path of the unpacked extension"><button class="primary" id="exta">Add</button></div><div id="extl" style="margin-top:10px"></div></div>'; },
    persite: function () { return '<div class="panel"><h4>' + icon("globe", 20) + 'Rules for one website</h4><div class="mut">Over 45 switches per site: location, camera, microphone, notifications, screen sharing, clipboard, USB, Bluetooth, sound, JavaScript, images, pop-ups, cookies, ad blocker, fingerprint shield can be set for a single site. The most specific rule wins (a.b.com beats b.com).</div>' +
      '<div class="row2"><input type="text" id="psh" style="width:280px" placeholder="example.com"><button class="primary" id="psa">Add site</button></div><div id="psl" style="margin-top:10px"></div></div>'; },
    system: function () { return '<div class="panel"><h4>' + icon("sliders", 20) + 'Back up and reset</h4><div class="row2"><button class="ghost" id="sex">Export settings</button><button class="ghost" id="sim">Import settings</button><button class="danger" id="srs">Reset ALL settings</button><button class="ghost" id="shd">Apply recommended safe settings</button></div><input type="file" id="sfile" accept=".json" hidden></div>'; }
  };
  PANELS.sync = (function (a, b) { return function () { return a() + b(); }; })(PANELS.sync, PANELS.extensions);
  var SITE_KEYS = window.SPS_SITE_FLAT, SITE_L = window.SPS_SITE_LABELS;
  function siteTable(rules) {
    var hs = Object.keys(rules).sort();
    if (!hs.length) return '<div class="mut">No site rules yet.</div>';
    return hs.map(function (h) {
      var n = Object.keys(rules[h]).length;
      return '<details class="sitecard" style="border:1px solid var(--line);border-radius:12px;margin-bottom:8px;padding:6px 12px"><summary style="cursor:pointer;display:flex;gap:10px;align-items:center;min-height:34px"><b style="flex:1">' + esc(h) + '</b><span class="mut">' + n + ' rule' + (n === 1 ? "" : "s") + '</span><button class="btn-i" data-sdel="' + esc(h) + '" title="Remove all rules">' + icon("trash", 15) + '</button></summary>' +
        window.SPS_SITE_PERMS.map(function (g) {
          return '<div class="mut" style="margin:10px 0 4px;font-weight:700">' + g.g + '</div><div style="display:grid;grid-template-columns:repeat(auto-fill,minmax(250px,1fr));gap:6px 18px">' + g.items.map(function (s) {
            return '<label style="display:flex;align-items:center;gap:8px;justify-content:space-between" title="' + esc(s[2]) + '"><span>' + s[1] + '</span><select data-sh="' + esc(h) + '" data-sk="' + s[0] + '">' + s[3].map(function (o) { return '<option value="' + o + '"' + ((rules[h][s[0]] || "") === o ? " selected" : "") + ">" + SITE_L[o] + "</option>"; }).join("") + "</select></label>";
          }).join("") + "</div>";
        }).join("") + "</details>";
    }).join("");
  }
  var AFTER = {
    security: function () { if (window.SPS_SAFE) SPS_SAFE.after(vpnCtx()); },
    lockdown: function () {
      $("lk").onclick = function () { sps.send(V.lockdown_mode ? "lockdownOff" : "lockdownOn", { reason: $("lkr").value }).then(function () { V.lockdown_mode = !V.lockdown_mode; render(); toast(V.lockdown_mode ? "Lockdown is ON" : "Lockdown is off"); }); };
      $("lktb").onclick = function () { sps.send("lockdownCheck", { url: $("lkt").value }).then(function (r) { $("lkres").textContent = r ? (r.action === "allow" ? "Allowed" : r.action === "upgrade" ? "Would be upgraded to https" : "Blocked: " + (r.reason || "")) : ""; }); };
    },
    defapp: function () {
      var show = function (i) { i = i || {}; $("dbs").innerHTML = (i.isDefault ? '<span class="pill ok">Default browser</span> ' : '<span class="pill no">Not the default</span> ') + (i.registered ? '<span class="pill ok">Registered</span> ' : '<span class="pill no">Not registered</span> ') + (i.current ? 'Now used for web links: <b>' + esc(i.current) + '</b>' : '');
        $("dbset").disabled = !i.supported || !!i.isDefault; $("dbun").disabled = !i.registered || i.os === "macos"; };
      var run = function (c) { $("dbm").textContent = "Working..."; sps.send(c).then(function (r) { r = r || {}; $("dbm").textContent = r.message || ""; show(r); }); };
      sps.send("defaultBrowserInfo").then(show);
      $("dbset").onclick = function () { run("defaultBrowserSet"); };
      $("dbreg").onclick = function () { run("defaultBrowserRegister"); };
      $("dbun").onclick = function () { run("defaultBrowserUnregister"); };
      $("dbopen").onclick = function () { sps.send("defaultBrowserOpen"); };
    },
    sandbox: function () {
      sps.send("sandboxStatus").then(function (s) {
        if (!s || !s.os) { $("sbx").textContent = "Status is only available inside the browser."; return; }
        $("sbx").innerHTML = "<div>System: <b>" + esc(s.os) + "</b> · Level: <b>" + esc(s.level) + "</b></div><div style='margin-top:8px'>" + (s.layers.length ? s.layers.map(function (l) { return '<span class="pill ok">' + esc(l) + "</span>"; }).join("") : "<span class='pill no'>no extra layer active</span>") + "</div>" +
          (s.notes.length ? "<ul style='margin:8px 0 0 18px'>" + s.notes.map(function (n) { return "<li>" + esc(n) + "</li>"; }).join("") + "</ul>" : "");
      });
    },
    adblock: function () {
      sps.send("filterStats").then(function (s) { $("fst").innerHTML = s ? "<b>" + s.rules + "</b> filter rules loaded · <b>" + s.blocked_total + "</b> requests blocked this session" : ""; });
      $("fref").onclick = function () { sps.send("listsRefresh").then(function () { toast("Updating lists in the background"); }); };
      sps.send("storeGet", { key: "my_filters" }).then(function (r) { $("myf").value = r && r.value || ""; });
      $("myfs").onclick = function () { sps.send("storeSet", { key: "my_filters", value: $("myf").value }).then(function () { return sps.send("filtersReload"); }).then(function () { toast("Filters saved"); }); };
    },
    network: function () {
      $("wgc").value = V.vpn_conf || "";
      var out = function (r) { $("wgr").innerHTML = r ? esc(typeof r === "string" ? r : r.message || JSON.stringify(r)) : ""; };
      $("wgv").onclick = function () { sps.send("vpnCheck", { conf: $("wgc").value }).then(function (r) { if (!r) return; var l = function (a, f) { return (a || []).map(f).join(""); };
        $("wgr").innerHTML = r.ok ? '<span class="pill ok">Config looks valid</span> ' + (r.fullTunnel ? "<b>All traffic of this PC goes through the VPN.</b>" : "<b>Only the listed networks use the VPN (split tunnel).</b>") +
          '<div class="mut">Address: ' + esc((r.addresses || []).join(", ")) + (r.dns && r.dns.length ? " · DNS: " + esc(r.dns.join(", ")) : "") + "</div>" +
          l(r.endpoints, function (e) { return '<div class="mut">Server: ' + esc(e) + "</div>"; }) + '<div class="mut">Peers: ' + (typeof r.peers === "number" ? r.peers : (r.peers || []).length) + "</div>" +
          l(r.warnings, function (e) { return '<div class="mut">⚠ ' + esc(e) + "</div>"; })
          : '<span class="pill no">Not valid</span> <div>' + esc(r.error || "unknown error") + "</div>"; }); };
      $("wgu").onclick = function () { save("vpn_conf", $("wgc").value, true).then(function (r) { if (!r) return; sps.send("vpnConnect").then(out); }); };
      $("wgd").onclick = function () { sps.send("vpnDisconnect").then(out); };
      $("wgs").onclick = function () { sps.send("vpnStatus").then(out); };
      if (window.SPS_VPN) SPS_VPN.after(vpnCtx());
    },
    sync: function () {
      $("sydn").onclick = function () { sps.send("syncDownload", { passphrase: $("syp").value }).then(function (r) { $("syr").textContent = r ? r.message : ""; }); };
      $("syup").onclick = function () { sps.send("syncUpload", { passphrase: $("syp").value }).then(function (r) { $("syr").textContent = r ? r.message : ""; }); };
    },
    extensions: function () {
      var load = function () { sps.send("extList").then(function (L) { L = (L && L.list) || []; $("extl").innerHTML = L.length ? L.map(function (e) { return '<div class="set"><div class="l">' + esc(e.name) + ' <span class="mut">v' + esc(e.version) + '</span></div><div class="h">' + esc(e.description || "") + ' · ' + e.scripts + ' script(s), ' + e.rules + ' block rule(s)</div><div class="c"><button class="sw ' + (e.enabled ? "on" : "") + '" data-ext="' + esc(e.id) + '"></button><button class="btn-i" data-extdel="' + esc(e.id) + '">' + icon("trash", 15) + '</button></div></div>'; }).join("") : '<div class="mut">No extensions installed.</div>';
        [].forEach.call($("extl").querySelectorAll("[data-ext]"), function (b) { b.onclick = function () { sps.send("extToggle", { id: b.dataset.ext, enabled: !b.classList.contains("on") }).then(load); }; });
        [].forEach.call($("extl").querySelectorAll("[data-extdel]"), function (b) { b.onclick = function () { sps.send("extRemove", { id: b.dataset.extdel }).then(load); }; }); }); };
      $("exta").onclick = function () { sps.send("extAdd", { path: $("extp").value }).then(function (r) { toast(r && r.message || "Done"); load(); }); };
      load();
    },
    persite: function () {
      var load = function () { sps.send("siteRuleList").then(function (r) { $("psl").innerHTML = siteTable(r || {});
        [].forEach.call($("psl").querySelectorAll("select"), function (s) { s.onchange = function () { sps.send("siteRuleSet", { host: s.dataset.sh, key: s.dataset.sk, value: s.value }).then(load); }; });
        [].forEach.call($("psl").querySelectorAll("[data-sdel]"), function (b) { b.onclick = function () { sps.send("siteRuleReset", { host: b.dataset.sdel }).then(load); }; }); }); };
      $("psa").onclick = function () { var h = $("psh").value.trim().toLowerCase().replace(/^https?:\/\//, "").replace(/\/.*$/, ""); if (!h) return; sps.send("siteRuleSet", { host: h, key: "js", value: "allow" }).then(function () { $("psh").value = ""; load(); }); };
      load();
    },
    system: function () {
      $("sex").onclick = function () { sps.send("exportSettings").then(function (r) { var a = document.createElement("a"); a.href = URL.createObjectURL(new Blob([JSON.stringify(r, null, 1)], { type: "application/json" })); a.download = "sps-settings.json"; a.click(); }); };
      $("sim").onclick = function () { $("sfile").click(); };
      $("sfile").onchange = function () { var f = $("sfile").files[0]; if (!f) return; f.text().then(function (t) { return sps.send("importSettings", { text: t }); }).then(function (r) { toast(r ? "Imported " + r.imported + " settings" : "Failed"); load(); }).catch(function (e) { toast(e.message); }); };
      $("srs").onclick = function () { if (confirm("Reset every setting to its default?")) sps.send("resetSetting", { key: "" }).then(function () { load(); toast("All settings reset"); }); };
      $("shd").onclick = function () { sps.send("harden").then(function () { load(); toast("Recommended safe settings applied"); }); };
    }
  };
  AFTER.sync = (function (a, b) { return function () { a(); b(); }; })(AFTER.sync, AFTER.extensions);
  /* ---------- rendering ---------- */
  var HIDDEN = { safe_player_pin: 1, safe_player_on: 1 };   // holds a hash: changed only through the PIN dialog
  function matches(it, q, fs, ch) {
    if (HIDDEN[it.k]) return false;
    if (fs && it.s !== fs) return false;
    if (ch && same(V[it.k], DEF[it.k])) return false;
    if (!q) return true;
    var hay = (it.l + " " + it.k + " " + (it.py || "") + " " + (it.h || "") + " " + (it.sub || "")).toLowerCase();
    return q.split(/\s+/).every(function (w) { return hay.indexOf(w) >= 0; });
  }
  function nav() {
    var q = $("q").value.trim().toLowerCase(), fs = $("fstat").value, ch = $("fchg").checked;
    $("nav").innerHTML = CAT.map(function (c) {
      var n = c.items.filter(function (it) { return matches(it, q, fs, ch); }).length;
      if ((q || fs || ch) && !n) return "";
      return '<div class="nav-i' + (c.id === cur && !q ? " on" : "") + '" data-c="' + esc(c.id) + '"><span>' + esc(c.title) + "</span><small>" + esc(n) + "</small></div>";
    }).join("");
  }
  function render() {
    var q = $("q").value.trim().toLowerCase(), fs = $("fstat").value, ch = $("fchg").checked, h = "", filtering = q || fs || ch;
    CAT.forEach(function (c) {
      if (!filtering && c.id !== cur) return;
      var items = c.items.filter(function (it) { return matches(it, q, fs, ch); });
      if (!items.length) return;
      h += '<h2 class="cat page-in">' + esc(c.title) + "</h2>";
      if (!filtering) Object.keys(PANELS).forEach(function (pk) { if (pk === c.id && typeof PANELS[pk] === "function") h += PANELS[pk](); });
      var sub = null, open = false;
      items.forEach(function (it) {
        if (it.sub !== sub) { if (open) h += "</div>"; sub = it.sub; h += (sub ? '<h3 class="sub">' + esc(sub) + "</h3>" : "") + '<div class="group">'; open = true; }
        h += row(it);
      });
      if (open) h += "</div>";
    });
    var ct = $("content"); if (ct) ct.innerHTML = h || '<div class="empty">No setting matches.</div>';
    nav();
    if (!filtering) Object.keys(AFTER).forEach(function (ak) { if (ak === cur && typeof AFTER[ak] === "function") AFTER[ak](); });
  }
  document.addEventListener("click", function (e) {
    var n = e.target.closest("[data-c]"); if (n) { cur = n.dataset.c; $("q").value = ""; location.hash = cur; render(); window.scrollTo(0, 0); return; }
    var s = e.target.closest("[data-sw]"); if (s) { var k = s.dataset.sw; V[k] = !V[k]; s.classList.toggle("on", V[k]); s.setAttribute("aria-checked", V[k]); save(k, V[k]).then(function () { if (k === "lockdown_mode") render(); }); return; }
    var r = e.target.closest("[data-rs]"); if (r) { sps.send("resetSetting", { key: r.dataset.rs }).then(function () { V[r.dataset.rs] = DEF[r.dataset.rs]; render(); }); }
  });
  document.addEventListener("input", function (e) {
    var t = e.target, k = t.dataset.t || t.dataset.n || t.dataset.rg; if (!k) return;
    var it = ITEM[k], v = t.value;
    if (t.dataset.n || t.dataset.rg) { v = Number(v); if (isNaN(v)) return; if (it.t === "int") v = Math.round(v); var other = document.querySelector('[data-' + (t.dataset.n ? "rg" : "n") + '="' + k + '"]'); if (other) other.value = v; }
    clearTimeout(timers[k]); timers[k] = setTimeout(function () { save(k, v); }, 350);
  });
  document.addEventListener("change", function (e) {
    var t = e.target;
    if (t.dataset.k2) { save(t.dataset.k2, t.value); return; }
    if (t.dataset.j) { try { save(t.dataset.j, JSON.parse(t.value)); t.style.borderColor = ""; } catch (x) { t.style.borderColor = "var(--bad)"; toast("That is not valid JSON"); } }
  });
  $("q").addEventListener("input", render); $("fstat").addEventListener("change", render); $("fchg").addEventListener("change", render);
  function load() {
    sps.send("getSettings").then(function (s) {
      V = s || {};
      CAT.forEach(function (c) { c.items.forEach(function (it) { if (V[it.k] === undefined) V[it.k] = it.d; }); });
      render();
    });
  }
  var h = location.hash.slice(1); if (h && CAT.some(function (c) { return c.id === h; })) cur = h;
  V = {}; CAT.forEach(function (c) { c.items.forEach(function (it) { V[it.k] = it.d; }); });
  render(); load();
  window.__spsSettings = { render: render, V: function () { return V; } };
})();
