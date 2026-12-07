/* SPS VPN panel of the Settings page (category "VPN, proxy and AI").
   The page only ever sees the public fields of a server (id, kind, name, host, port, user, hasPassword, endpoint, last_ms): passwords and WireGuard keys stay in the
   browser process.  All work is done by the vpnb* bridge commands (cpp/shell_vpn.cc -> Rust core).  The status box is polled every 1.5 s, and only while this
   panel is on screen and the tab is visible.  Icons are inline SVG (icon()); every motion is switched off by data-anim="off" (see the CSS in settings.html). */
(function (w) {
  "use strict";
  var KIND = { socks5: "SOCKS5", http: "HTTP", wireguard: "WireGuard", tor: "Tor" };
  var S = { servers: [], last: "", sel: "", st: null, form: "", os: "", offline: false };
  var timer = 0, C = null, listening = false;

  function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  function $(id) { return document.getElementById(id); }
  function bytes(n) { n = +n || 0; if (n < 1024) return n + " B"; if (n < 1048576) return (n / 1024).toFixed(1) + " KB"; if (n < 1073741824) return (n / 1048576).toFixed(1) + " MB"; return (n / 1073741824).toFixed(2) + " GB"; }
  function ic(n, s) { return C.icon(n, s); }
  function failText(r, dflt) { return (r && (r.error || r.message)) || dflt; }

  /* ---------- small confirm dialog (no native dialogs: they look different on every system and block the page) ---------- */
  function ask(title, body, yes, no) {
    return new Promise(function (resolve) {
      var o = document.createElement("div");
      o.className = "vb-modal";
      o.innerHTML = '<div class="vb-box" role="dialog" aria-modal="true" aria-label="' + esc(title) + '"><h4>' + esc(title) + '</h4><div class="mut" style="margin:6px 0 4px;white-space:pre-line">' + esc(body) +
        '</div><div class="row2" style="justify-content:flex-end"><button class="ghost" data-n>' + esc(no || "Cancel") + '</button><button class="primary" data-y>' + esc(yes || "OK") + "</button></div></div>";
      var done = function (v) { document.removeEventListener("keydown", key, true); o.remove(); resolve(v); };
      var key = function (e) { if (e.key === "Escape") { e.preventDefault(); done(false); } };
      o.addEventListener("click", function (e) { if (e.target === o || e.target.closest("[data-n]")) done(false); else if (e.target.closest("[data-y]")) done(true); });
      document.addEventListener("keydown", key, true);
      document.body.appendChild(o);
      o.querySelector("[data-y]").focus();
    });
  }

  /* ---------- markup ---------- */
  function sw(id, on, label, help) {
    return '<div class="vb-sw"><div><div class="l">' + esc(label) + '</div><div class="h">' + esc(help) + '</div></div><button class="sw' + (on ? " on" : "") + '" role="switch" aria-checked="' + !!on + '" id="' + id + '" aria-label="' + esc(label) + '"></button></div>';
  }
  function html(c) {
    C = c;
    return '<div class="panel" id="vb-root"><h4>' + ic("vpn", 20) + 'SPS VPN <span id="vb-pill" class="pill">...</span></h4>' +
      '<div class="mut">Everything here is free: you bring your own server (a WireGuard .conf file, a SOCKS5 or HTTP proxy) or use Tor. Normal connect protects <b>SPS Browser only</b>. ' +
      'Passwords and keys stay inside the browser program and are never shown here.</div>' +
      '<div id="vb-status" class="vb-status off" role="status" aria-live="polite">Loading...</div>' +
      '<div class="row2"><button class="primary" id="vb-connect">' + ic("vpn", 15) + ' Connect</button><button class="ghost" id="vb-auto">' + ic("bolt", 15) + ' Auto (best server)</button>' +
      '<button class="ghost" id="vb-off">' + ic("close", 15) + ' Disconnect</button></div>' +
      '<h5 class="vb-h">Servers <span class="mut">(choose one, then press Connect)</span></h5><div id="vb-list" class="vb-list" role="listbox" aria-label="Servers"></div>' +
      '<div class="row2" id="vb-adds"><button class="ghost" id="vb-addwgf">' + ic("upload", 15) + ' WireGuard file</button><button class="ghost" id="vb-addwgp">' + ic("plus", 15) + ' Paste config</button>' +
      '<button class="ghost" id="vb-addsocks">' + ic("plus", 15) + ' SOCKS5</button><button class="ghost" id="vb-addhttp">' + ic("plus", 15) + ' HTTP proxy</button><button class="ghost" id="vb-addtor">' + ic("plus", 15) + ' Tor</button>' +
      '<input type="file" id="vb-file" accept=".conf,.txt,text/plain" style="display:none"></div>' +
      '<div id="vb-form"></div>' +
      '<div class="row2"><button class="ghost" id="vb-test">' + ic("refresh", 15) + ' Test all</button><button class="ghost" id="vb-folder">' + ic("folder", 15) + ' Open VPN folder</button></div>' +
      '<h5 class="vb-h">Whole computer <span class="mut">(every program, not only the browser)</span></h5>' +
      '<div class="row2" style="margin-top:4px"><button class="ghost" id="vb-sys">' + ic("shield", 15) + ' Protect WHOLE computer (WireGuard server)</button><button class="ghost" id="vb-sysoff">Stop whole-computer VPN</button>' +
      '<button class="ghost" id="vb-instwg">' + ic("download", 15) + ' Install WireGuard (needed once)</button><button class="ghost" id="vb-help">' + ic("info", 15) + ' How do I get a .conf file?</button></div>' +
      '<div id="vb-sysmsg" class="mut" style="margin-top:8px"></div><div id="vb-helpbox" class="vb-note" style="display:none"></div>' +
      '<div class="vb-sws">' +
      sw("vb-sw-on", c.V().vpn_mode === "browser", "VPN support", "On: the whole browser goes through SPS VPN (no restart needed). Off: the browser connects directly.") +
      sw("vb-sw-ks", c.V().vpn_kill_switch !== false, "Kill switch", "If the VPN drops or cannot start, the browser has no internet instead of using your own address (recommended).") +
      sw("vb-sw-auto", !!c.V().vpn_auto_connect, "Connect automatically when the browser starts", "Picks the best working server; with the kill switch on nothing loads until it is connected.") +
      sw("vb-sw-dns", c.V().vpn_dns_leak_protection !== false, "DNS and WebRTC leak protection", "Names are looked up by the VPN server, WebRTC cannot go around the VPN, and the browser's own secure-DNS and pre-resolving are paused.") +
      '</div><div id="vb-comp" class="vb-comp"></div>' +
      '<div class="vb-note"><b>Please read:</b> SPS VPN is a VPN <b>client</b>, not a VPN service like Proton VPN. It has <b>no servers of its own</b>. Normal connect protects only SPS Browser; ' +
      '"Protect WHOLE computer" protects every program but needs the free WireGuard program, administrator approval and a WireGuard server config (your own server or a provider that gives you one). ' +
      'Random public proxy lists are never used (they can read and change your traffic). Tor is free but slower. The kill switch protects the browser only, not other programs. ' +
      'Server passwords and WireGuard keys are saved <b>encrypted</b> in <i>vpn/servers.json</i> (AES-GCM; the key lives in <i>vpn/store.key</i>, bound to your Windows account where the system allows it, otherwise readable only by you). It needs no master password, so auto-connect works at start. If the browser crashes, helper programs it left running are stopped at the next start.</div>' +
      '<details class="vb-adv"><summary>Advanced: use one WireGuard config for the whole computer without the list</summary>' +
      '<div class="mut" style="margin:6px 0">A browser cannot create a system-wide VPN by itself. SPS checks your WireGuard config, writes it safely and starts the tunnel with the WireGuard app (wireguard.exe / wg-quick). Install WireGuard first (wireguard.com/install).</div>' +
      '<textarea id="wgc" placeholder="[Interface]&#10;PrivateKey = ...&#10;Address = 10.0.0.2/32&#10;DNS = 1.1.1.1&#10;&#10;[Peer]&#10;PublicKey = ...&#10;Endpoint = vpn.example.com:51820&#10;AllowedIPs = 0.0.0.0/0"></textarea>' +
      '<div class="row2"><button class="ghost" id="wgv">Check config</button><button class="primary" id="wgu">Connect</button><button class="ghost" id="wgd">Disconnect</button><button class="ghost" id="wgs">Status</button></div><div id="wgr" class="mut" style="margin-top:8px"></div></details></div>';
  }

  /* ---------- painting (only the parts that change; the add form is never touched by the poll) ---------- */
  function stateLabel(s) { return { off: "Not connected", connecting: "Connecting...", connected: "Connected", error: "Problem" }[s] || "Not connected"; }
  function paintStatus() {
    var el = $("vb-status"); if (!el) return;
    var st = S.st, V = C.V();
    if (S.offline) { el.className = "vb-status off"; el.textContent = "The VPN status is only available inside SPS Browser."; $("vb-pill").textContent = "n/a"; return; }
    if (!st) { return; }
    var s = st.state || "off", h = '<div class="vb-st1"><span class="vb-dot ' + esc(s) + '"></span>' + esc(stateLabel(s)) + "</div>";
    if (st.message) h += '<div class="vb-st2">' + esc(st.message) + "</div>";
    if (s === "connected") {
      var bits = [];
      if (st.exitIp) bits.push("Your address seen by websites: <b>" + esc(st.exitIp) + "</b>" + (st.exitLoc ? " (" + esc(st.exitLoc) + ")" : ""));
      if (st.exitMs) bits.push(esc(st.exitMs) + " ms");
      bits.push("sent " + bytes(st.up) + ", received " + bytes(st.down));
      if (st.refused) bits.push(esc(st.refused) + " connection(s) refused");
      h += '<div class="vb-st2">' + bits.join(" &middot; ") + "</div>";
    }
    if (st.blocking) h += '<div class="vb-st2"><b>Kill switch is blocking the internet</b> until a server is connected. Press Connect or Auto, or press Disconnect to go direct.</div>';
    if (st.testing) h += '<div class="vb-st2">Testing the servers...</div>';
    if (st.unreadable) h += '<div class="vb-st2"><b>The saved servers cannot be read</b> (their encryption key is missing or belongs to another computer user). Delete vpn/servers.json and vpn/store.key in the SPS data folder to start over.</div>';
    if (!st.enabled) h += '<div class="vb-st2">' + (V.vpn_mode === "wireguard" ? "Whole-computer mode is selected in Settings; browser VPN is off." : "VPN support is off. Pressing Connect will ask to switch it on.") + "</div>";
    el.className = "vb-status " + (["off", "connecting", "connected", "error"].indexOf(s) >= 0 ? s : "off");
    el.innerHTML = h;
    $("vb-pill").textContent = s === "connected" ? "connected" : s === "connecting" ? "connecting" : st.enabled ? "ready" : "off";
    $("vb-pill").className = "pill" + (s === "connected" ? " ok" : s === "error" ? " no" : "");
    var busy = s === "connecting";
    $("vb-connect").disabled = busy; $("vb-auto").disabled = busy; $("vb-off").disabled = !(s === "connected" || s === "error" || s === "connecting" || st.blocking);
    $("vb-test").disabled = !!st.testing || !S.servers.length;
    var on = V.vpn_mode === "browser";
    var swon = $("vb-sw-on"); if (swon) { swon.classList.toggle("on", on); swon.setAttribute("aria-checked", on); }
    var comp = $("vb-comp");
    if (comp) {
      comp.innerHTML = "<span>Components</span> " +
        '<span class="pill ' + (st.wireproxy ? "ok" : "no") + '">WireGuard helper (wireproxy): ' + (st.wireproxy ? "found" : "not found") + "</span>" + (st.wireproxy ? "" : '<button class="ghost vb-sm" data-fetch="wireproxy"' + (st.fetching ? " disabled" : "") + ">" + ic("download", 14) + " Download</button>") +
        '<span class="pill ' + (st.tor ? "ok" : "no") + '">Tor: ' + (st.tor ? "found" : "not found") + "</span>" + (st.tor ? "" : '<button class="ghost vb-sm" data-fetch="tor"' + (st.fetching ? " disabled" : "") + ">" + ic("download", 14) + " Download</button>") +
        (st.fetch ? '<div class="mut" style="margin-top:6px">' + esc(st.fetch) + "</div>" : "") +
        '<div class="mut" style="margin-top:6px">The helpers are downloaded once from their official releases (the Tor download is checked against its published SHA-256 list) and are never started without you pressing Connect, Auto or the auto-connect switch.</div>';
    }
  }
  function sub(s) {   // already escaped
    if (s.kind === "wireguard") return esc(s.endpoint || "WireGuard");
    if (s.kind === "tor") return "built-in anonymity network";
    return esc(s.host + ":" + s.port) + (s.user ? " · user " + esc(s.user) + (s.hasPassword ? " + password" : "") : "");
  }
  function paintList() {
    var el = $("vb-list"); if (!el) return;
    var st = S.st || {}, res = st.results || {}, live = st.state === "connected" ? st.server : "";
    if (!S.servers.length) { el.innerHTML = '<div class="vb-empty">No servers yet. Add a WireGuard file, a SOCKS5 or HTTP proxy, or Tor with the buttons below, or press Auto to use Tor.</div>'; return; }
    if (!S.servers.some(function (x) { return x.id === S.sel; })) S.sel = S.servers.some(function (x) { return x.id === S.last; }) ? S.last : S.servers[0].id;
    el.innerHTML = S.servers.map(function (s) {
      var ms = s.last_ms, shown = "";
      if (st.testing && !(s.id in res)) shown = "testing...";
      else if (s.id in res && res[s.id] === null) shown = "no answer";
      else if (s.id in res && res[s.id]) shown = res[s.id] + " ms";
      else if (ms) shown = ms + " ms";
      return '<div class="vb-row' + (s.id === S.sel ? " sel" : "") + '" role="option" aria-selected="' + (s.id === S.sel) + '" tabindex="0" data-id="' + esc(s.id) + '">' +
        '<span class="vb-dot ' + (s.id === live ? "connected" : "idle") + '" title="' + (s.id === live ? "Connected" : "") + '"></span>' +
        '<span class="vb-name">' + esc(s.name) + '</span><span class="vb-kind">' + esc(KIND[s.kind] || s.kind) + '</span><span class="vb-sub">' + sub(s) + "</span>" +
        '<span class="vb-ms">' + esc(shown) + '</span><button class="btn-i" data-del="' + esc(s.id) + '" title="Remove this server" aria-label="Remove ' + esc(s.name) + '">' + ic("trash", 15) + "</button></div>";
    }).join("");
  }
  function paint() { paintStatus(); paintList(); }

  /* ---------- talking to the browser ---------- */
  function refresh() {
    return sps.send("vpnbStatus").then(function (r) {
      if (!r) { S.offline = true; paint(); return; }
      S.offline = false;
      if (r.ok === false) return;
      S.st = r; S.servers = r.servers || []; S.last = r.last || "";
      if (r.mode) C.V().vpn_mode = r.mode;
      paint();
    }).catch(function () { /* the next tick tries again */ });
  }
  function stop() { if (timer) clearInterval(timer); timer = 0; }
  function tick() {
    if (!$("vb-root")) { stop(); return; }   // the panel was replaced by another category: stop polling
    if (document.hidden) return;             // tab not visible: no polling
    refresh();
  }
  function start() { stop(); timer = setInterval(tick, 1500); }

  // Runs a server command. When "VPN support" is off the browser answers needsEnable: ask once, then repeat with enable:true.
  function run(cmd, extra) {
    extra = extra || {};
    return sps.send(cmd, extra).then(function (r) {
      if (r && r.needsEnable) {
        var wg = C.V().vpn_mode === "wireguard";
        return ask("Switch SPS VPN on?", "From now on the whole browser sends its traffic through SPS VPN. No restart is needed." + (wg ? "\n\nThis switches the whole-computer WireGuard mode off." : "") + "\n\nSwitch it on and continue?", "Switch on", "Cancel").then(function (yes) {
          if (!yes) return null;
          extra.enable = true;
          return sps.send(cmd, extra).then(function (r2) { if (r2 && r2.ok !== false) C.V().vpn_mode = "browser"; return r2; });
        });
      }
      return r;
    }).then(function (r) {
      if (r && r.ok === false) C.toast(failText(r, "That did not work."));
      refresh();
      return r;
    }).catch(function (e) { C.toast(e && e.message || "Refused"); });
  }

  /* ---------- add forms ---------- */
  function field(id, label, val, type, ph) { return '<label class="vb-f"><span>' + esc(label) + '</span><input id="' + id + '" type="' + (type || "text") + '" value="' + esc(val || "") + '" placeholder="' + esc(ph || "") + '" autocomplete="off" spellcheck="false"></label>'; }
  function openForm(kind) {
    S.form = kind;
    var el = $("vb-form"); if (!el) return;
    var h = '<div class="vb-formbox" id="vb-formbox"><h5 class="vb-h" style="margin-top:0">' + (kind === "socks5" ? "Add SOCKS5 proxy" : kind === "http" ? "Add HTTP proxy" : "Paste WireGuard config") + "</h5>";
    if (kind === "socks5" || kind === "http") {
      h += '<div class="vb-grid">' + field("vf-name", "Name", "", "text", "optional") + field("vf-host", "Host", "", "text", "proxy.example.com") + field("vf-port", "Port", kind === "socks5" ? "1080" : "8080", "number") +
        field("vf-user", "User (optional)", "") + field("vf-pass", "Password (optional)", "", "password") + "</div>" +
        '<div class="mut">Only use a server you own or fully trust: it can see where your traffic goes.</div>';
    } else {
      h += field("vf-name", "Name", "", "text", "optional (the server address is used)") + '<textarea id="vf-conf" placeholder="Paste the whole config (starts with [Interface])" spellcheck="false"></textarea>';
    }
    h += '<div id="vf-err" class="vb-err" role="alert"></div><div class="row2"><button class="primary" id="vf-ok">Add</button><button class="ghost" id="vf-cancel">Cancel</button></div></div>';
    el.innerHTML = h;
    var first = $(kind === "wireguard" ? "vf-conf" : "vf-host"); if (first) first.focus();
  }
  function closeForm() { S.form = ""; var el = $("vb-form"); if (el) el.innerHTML = ""; }
  function afterAdd(r, kind) {
    S.servers = r.servers || S.servers; S.sel = r.id || S.sel;
    closeForm(); paint();
    C.toast("Server saved");
    if (kind === "wireguard" && S.st && !S.st.wireproxy) $("vb-sysmsg").textContent = "Saved. The WireGuard helper (wireproxy) is not installed yet - SPS downloads it automatically (once, from its official release) the first time you press Connect. Internet is needed for that.";
    refresh();
  }
  function submitForm() {
    var kind = S.form, req = { kind: kind, name: ($("vf-name") || {}).value || "" }, err = $("vf-err");
    if (kind === "socks5" || kind === "http") {
      req.host = ($("vf-host").value || "").trim(); req.port = ($("vf-port").value || "").trim(); req.user = $("vf-user").value; req.password = $("vf-pass").value;
      if (!req.host) { err.textContent = "Enter the host name or IP address."; return; }
    } else {
      req.conf = $("vf-conf").value;
      if (!req.conf.trim()) { err.textContent = "Paste the config first."; return; }
    }
    $("vf-ok").disabled = true;
    sps.send("vpnbAdd", req).then(function (r) {
      req.password = ""; req.conf = "";
      if (!r) { err.textContent = "Only available inside SPS Browser."; $("vf-ok").disabled = false; return; }
      if (r.ok === false) { err.textContent = failText(r, "That server could not be used."); $("vf-ok").disabled = false; return; }
      afterAdd(r, kind);
    }).catch(function (e) { err.textContent = e && e.message || "Refused"; var b = $("vf-ok"); if (b) b.disabled = false; });
  }
  function addFile(file) {
    if (!file) return;
    if (file.size > 60000) { C.toast("That file is too big for a WireGuard config."); return; }
    file.text().then(function (t) {
      return sps.send("vpnbAdd", { kind: "wireguard", name: file.name.replace(/\.[^.]*$/, ""), conf: t });
    }).then(function (r) {
      if (!r) return;
      if (r.ok === false) { C.toast("That file could not be used: " + failText(r, "invalid config")); return; }
      afterAdd(r, "wireguard");
    }).catch(function (e) { C.toast("That file could not be read: " + (e && e.message || "error")); });
  }
  function addTor() {
    sps.send("vpnbAdd", { kind: "tor", name: "Tor (free, anonymous, slower)" }).then(function (r) {
      if (!r) return;
      if (r.ok === false) { C.toast(failText(r, "Tor could not be added.")); return; }
      afterAdd(r, "tor");
    }).catch(function (e) { C.toast(e && e.message || "Refused"); });
  }

  /* ---------- whole computer ---------- */
  function sysMsg(r, dflt) { var el = $("vb-sysmsg"); if (el) el.textContent = r ? (r.message || r.error || dflt || "") : "Only available inside SPS Browser."; }
  function selected() { return S.servers.filter(function (x) { return x.id === S.sel; })[0] || null; }
  function sysOn() {
    var s = selected();
    if (!s || s.kind !== "wireguard") { C.toast("Choose a WireGuard server in the list first (add a .conf file)."); return; }
    ask("Protect whole computer", "This changes the network settings of the WHOLE computer and needs administrator approval.\nUse 'Stop whole-computer VPN' to undo it.\nThe browser-only VPN keeps working on its own; both can run together.\n\nContinue?", "Continue", "Cancel").then(function (yes) {
      if (!yes) return;
      $("vb-sysmsg").textContent = "Starting the WireGuard tunnel... approve the administrator prompt.";
      return sps.send("vpnbSystem", { action: "on", id: s.id }).then(function (r) {
        sysMsg(r, "Done.");
        if (r && r.ok !== false) $("vb-sysmsg").textContent += " Check your IP at a 'what is my IP' site.";
        refresh();
      });
    }).catch(function (e) { C.toast(e && e.message || "Refused"); });
  }
  function sysOff() {
    $("vb-sysmsg").textContent = "Stopping the whole-computer VPN... approve the administrator prompt once.";
    sps.send("vpnbSystem", { action: "off" }).then(function (r) { sysMsg(r, "Done."); refresh(); }).catch(function (e) { C.toast(e && e.message || "Refused"); });
  }
  var HELP = "SPS Browser has no VPN servers of its own, and it never shares one account with everybody (that would be unsafe and the provider would ban it).\n\n" +
    "Easy, free options:\n1. Proton VPN (free plan): log in at account.protonvpn.com > Downloads > WireGuard configuration > pick a free server > Create > Download.\n" +
    "2. Your own server: a cheap VPS with the free PiVPN / wg-easy tool gives you a .conf for each device.\n3. Any paid VPN (Mullvad, IVPN, Proton...) that offers WireGuard files.\n\n" +
    "Then: press 'WireGuard file' (or 'Paste config'), select it in the list, and press 'Protect WHOLE computer'.\nWithout a config you can still use Tor (free) for the browser only.";
  function toggleHelp() {
    var b = $("vb-helpbox"); if (!b) return;
    if (b.style.display !== "none") { b.style.display = "none"; return; }
    b.style.display = "block";
    b.innerHTML = '<div style="white-space:pre-line">' + esc(HELP) + '</div><div class="row2"><button class="ghost" id="vb-proton">' + ic("external", 15) + " Open the Proton VPN downloads page</button></div>";
  }

  /* ---------- events ---------- */
  function onClick(e) {
    var t = e.target, b;
    if ((b = t.closest("[data-del]"))) {
      e.stopPropagation();
      var s = S.servers.filter(function (x) { return x.id === b.dataset.del; })[0]; if (!s) return;
      ask("Remove server", "Remove \"" + s.name + "\" from the list? Its saved password or key is deleted too.", "Remove", "Keep").then(function (yes) {
        if (!yes) return;
        return sps.send("vpnbRemove", { id: s.id }).then(function (r) {
          if (r && r.ok === false) { C.toast(failText(r, "Could not remove it.")); return; }
          if (r) { S.servers = r.servers || []; if (S.sel === s.id) S.sel = ""; paint(); }
          refresh();
        });
      }).catch(function (x) { C.toast(x && x.message || "Refused"); });
      return;
    }
    if ((b = t.closest(".vb-row"))) { S.sel = b.dataset.id; paintList(); return; }
    if ((b = t.closest("[data-fetch]"))) { sps.send("vpnbFetch", { name: b.dataset.fetch }).then(function (r) { if (r && r.ok === false) C.toast(failText(r, "The download could not start.")); refresh(); }); return; }
    var id = t.closest("button") ? t.closest("button").id : "";
    switch (id) {
      case "vb-connect": if (!S.sel) { C.toast("Add or choose a server first (or press Auto)."); return; } run("vpnbConnect", { id: S.sel }); break;
      case "vb-auto": run("vpnbAuto"); break;
      case "vb-off": sps.send("vpnbDisconnect").then(function () { refresh(); }); break;
      case "vb-addwgf": $("vb-file").click(); break;
      case "vb-addwgp": openForm("wireguard"); break;
      case "vb-addsocks": openForm("socks5"); break;
      case "vb-addhttp": openForm("http"); break;
      case "vb-addtor": addTor(); break;
      case "vf-ok": submitForm(); break;
      case "vf-cancel": closeForm(); break;
      case "vb-test": sps.send("vpnbTest").then(function (r) { if (r && r.ok === false) C.toast(failText(r, "The test could not start.")); refresh(); }); break;
      case "vb-folder": sps.send("vpnbOpenFolder"); break;
      case "vb-sys": sysOn(); break;
      case "vb-sysoff": sysOff(); break;
      case "vb-instwg": $("vb-sysmsg").textContent = "Starting the WireGuard installer..."; sps.send("vpnbInstallWg").then(function (r) { sysMsg(r, "Done."); }).catch(function (x) { $("vb-sysmsg").textContent = x && x.message || "Refused"; }); break;
      case "vb-help": toggleHelp(); break;
      case "vb-proton": sps.send("openUrl", { url: "https://account.protonvpn.com/downloads" }); break;
      case "vb-sw-on": setSwitch("vpn_mode", C.V().vpn_mode !== "browser" ? "browser" : "off"); break;
      case "vb-sw-ks": setSwitch("vpn_kill_switch", !(C.V().vpn_kill_switch !== false)); break;
      case "vb-sw-auto": setSwitch("vpn_auto_connect", !C.V().vpn_auto_connect); break;
      case "vb-sw-dns": setSwitch("vpn_dns_leak_protection", !(C.V().vpn_dns_leak_protection !== false)); break;
    }
  }
  function setSwitch(key, value) {
    if (key === "vpn_mode" && value === "browser" && C.V().vpn_mode === "wireguard") {
      ask("Switch to browser VPN?", "The whole-computer WireGuard mode is selected. Switching the browser VPN on turns that mode off (stop the tunnel first with 'Stop whole-computer VPN').", "Switch on", "Cancel").then(function (yes) { if (yes) C.save(key, value, true).then(refreshSwitches); });
      return;
    }
    C.save(key, value, true).then(refreshSwitches);
  }
  function refreshSwitches() {
    var V = C.V();
    [["vb-sw-on", V.vpn_mode === "browser"], ["vb-sw-ks", V.vpn_kill_switch !== false], ["vb-sw-auto", !!V.vpn_auto_connect], ["vb-sw-dns", V.vpn_dns_leak_protection !== false]].forEach(function (p) {
      var el = $(p[0]); if (el) { el.classList.toggle("on", p[1]); el.setAttribute("aria-checked", p[1]); }
    });
    // the generic rows below the panel show the same settings: keep them in step
    [["vpn_kill_switch", V.vpn_kill_switch !== false], ["vpn_auto_connect", !!V.vpn_auto_connect], ["vpn_dns_leak_protection", V.vpn_dns_leak_protection !== false]].forEach(function (p) {
      var row = document.querySelector('[data-sw="' + p[0] + '"]'); if (row) { row.classList.toggle("on", p[1]); row.setAttribute("aria-checked", p[1]); }
    });
    var sel = document.querySelector('[data-k2="vpn_mode"]'); if (sel && V.vpn_mode) sel.value = V.vpn_mode;
    refresh();
  }
  function onKey(e) {
    var row = e.target.closest && e.target.closest(".vb-row");
    if (row && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); S.sel = row.dataset.id; paintList(); if (e.key === "Enter") run("vpnbConnect", { id: S.sel }); }
    if (row && (e.key === "ArrowDown" || e.key === "ArrowUp")) {
      e.preventDefault();
      var i = S.servers.map(function (x) { return x.id; }).indexOf(row.dataset.id) + (e.key === "ArrowDown" ? 1 : -1);
      if (i >= 0 && i < S.servers.length) { S.sel = S.servers[i].id; paintList(); var n = document.querySelector('.vb-row[data-id="' + S.sel.replace(/"/g, "") + '"]'); if (n) n.focus(); }
    }
    if (e.key === "Enter" && (e.target.id === "vf-host" || e.target.id === "vf-port" || e.target.id === "vf-name" || e.target.id === "vf-user" || e.target.id === "vf-pass")) { e.preventDefault(); submitForm(); }
  }

  function after(c) {
    C = c;
    var root = $("vb-root"); if (!root) return;
    S.form = ""; S.st = S.st || null;
    root.addEventListener("click", onClick);
    root.addEventListener("keydown", onKey);
    var lastRow = { id: "", t: 0 }, fired = 0;   // a click repaints the list, so the browser may not deliver a dblclick: two clicks on the same row within 450 ms connect it
    function connectRow(id) { if (Date.now() - fired < 700) return; fired = Date.now(); S.sel = id; run("vpnbConnect", { id: id }); }
    root.addEventListener("click", function (e) {
      var r = e.target.closest(".vb-row"); if (!r || e.target.closest("[data-del]")) return;
      var id = r.dataset.id, now = Date.now();
      if (lastRow.id === id && now - lastRow.t < 450) { lastRow = { id: "", t: 0 }; connectRow(id); } else lastRow = { id: id, t: now };
    }, true);
    root.addEventListener("dblclick", function (e) {
      if (e.target.closest("[data-del]")) return;
      var r = e.target.closest(".vb-row"); if (r) connectRow(r.dataset.id);
    });
    $("vb-file").addEventListener("change", function () { var f = $("vb-file").files[0]; $("vb-file").value = ""; addFile(f); });
    if (!listening) { listening = true; document.addEventListener("visibilitychange", function () { if (!document.hidden && $("vb-root")) refresh(); }); }
    sps.send("vpnbServers").then(function (r) {
      if (!r) { S.offline = true; paint(); return; }
      S.servers = r.servers || []; S.last = r.last || ""; S.os = r.os || "";
      var V = c.V(); if (r.mode) V.vpn_mode = r.mode;
      paintList(); refreshSwitches();
    }).catch(function () {});
    start();
  }

  w.SPS_VPN = { html: html, after: after, _state: S };
})(window);
