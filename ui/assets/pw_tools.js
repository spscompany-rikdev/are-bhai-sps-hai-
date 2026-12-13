/* Password tools of the side panel: generator dialog, live strength meter, edit dialog and the password checkup.
   Uses the globals of panel.html ($, send, esc, toast, icon).  All password logic runs in the browser process (Rust pwcheck.rs): this file only draws what it answers. */
(function (w) {
  "use strict";
  var OPT = { mode: 0, length: 20, upper: true, lower: true, digits: true, symbols: true, noAmbiguous: false, words: 6, sep: "-", capitalize: true, addNumber: true };
  var KIND = { leaked: ["Leaked", "var(--bad)"], reused: ["Reused", "#e0a030"], weak: ["Weak", "#e0a030"] };

  function label(bits) { return bits < 28 ? "Very weak" : bits < 40 ? "Weak" : bits < 60 ? "Fair" : bits < 80 ? "Strong" : "Very strong"; }
  function color(score) { return score <= 1 ? "var(--bad)" : score === 2 ? "#e0a030" : "var(--ok)"; }
  function scoreOf(bits) { return bits < 28 ? 0 : bits < 40 ? 1 : bits < 60 ? 2 : bits < 80 ? 3 : 4; }
  function bar(score, text, extra) {
    return '<div class="pwbar" style="height:6px;border-radius:3px;background:var(--line);overflow:hidden;margin:6px 0 2px"><div style="height:100%;width:' + ((score + 1) * 20) + '%;background:' + color(score) + ';transition:width .2s,background .2s"></div></div>' +
      '<div class="mut" style="font-size:12px">' + esc(text) + (extra ? " · " + esc(extra) : "") + "</div>";
  }

  function overlay(inner, maxw) {
    var o = document.createElement("div");
    o.className = "pwt-modal";
    o.style.cssText = "position:fixed;inset:0;background:rgba(0,0,0,.38);display:grid;place-items:center;z-index:60;padding:16px";
    o.innerHTML = '<div class="card" role="dialog" aria-modal="true" style="width:100%;max-width:' + (maxw || 380) + 'px;max-height:92vh;overflow:auto;box-shadow:var(--shadow);background:var(--bar)">' + inner + "</div>";
    document.body.appendChild(o);
    return o;
  }

  /* ---------- live strength meter under a password input ---------- */
  function meter(input, holder) {
    var t = 0, seq = 0;
    function run() {
      var v = input.value, n = ++seq;
      if (!v) { holder.innerHTML = ""; return; }
      send("pwStrength", { pass: v }).then(function (r) {
        if (n !== seq || !r) return;
        holder.innerHTML = bar(r.score, r.label, Math.round(r.bits) + " bits") + (r.tips && r.tips.length ? '<div class="mut" style="font-size:12px">' + esc(r.tips.slice(0, 2).join("; ")) + "</div>" : "");
      }).catch(function () { holder.innerHTML = ""; });
    }
    input.addEventListener("input", function () { clearTimeout(t); t = setTimeout(run, 150); });
    run();
  }

  /* ---------- generator dialog: resolves to the chosen password, or null ---------- */
  function generate() {
    return new Promise(function (done) {
      var o = overlay('<b style="font-size:15px">Password generator</b>' +
        '<div style="display:flex;gap:6px;margin:10px 0"><button class="ghost" data-m="0">Characters</button><button class="ghost" data-m="1">Passphrase</button></div>' +
        '<div id="gout" style="font-family:ui-monospace,Consolas,monospace;font-size:15px;word-break:break-all;padding:10px;border:1px solid var(--line);border-radius:8px;min-height:22px;user-select:all" aria-live="polite"></div>' +
        '<div id="gbar"></div><div id="gopt" style="margin-top:10px"></div>' +
        '<div style="display:flex;gap:6px;justify-content:space-between;flex-wrap:wrap;margin-top:12px"><div style="display:flex;gap:6px"><button class="ghost" id="gre" title="Generate another">' + icon("reset", 15) + ' New</button><button class="ghost" id="gcp" title="Copy (cleared after 30 s)">' + icon("copy", 15) + ' Copy</button></div>' +
        '<div style="display:flex;gap:6px"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>Use this password</button></div></div>');
      var cur = "", seq = 0;
      function q(s) { return o.querySelector(s); }
      function opts() {
        var h = "";
        function chk(k, t) { return '<label style="display:block;margin:4px 0"><input type="checkbox" data-o="' + k + '"' + (OPT[k] ? " checked" : "") + "> " + t + "</label>"; }
        if (OPT.mode === 0) {
          h = '<label class="mut">Length: <b id="glv">' + OPT.length + '</b></label><input type="range" id="gl" min="8" max="64" value="' + OPT.length + '" style="width:100%">' +
            chk("upper", "Capital letters (A-Z)") + chk("lower", "Small letters (a-z)") + chk("digits", "Digits (0-9)") + chk("symbols", "Symbols (!@#$...)") + chk("noAmbiguous", "Avoid look-alike characters (0 O 1 l I)");
        } else {
          h = '<label class="mut">Words: <b id="glv">' + OPT.words + '</b></label><input type="range" id="gl" min="3" max="12" value="' + OPT.words + '" style="width:100%">' +
            '<label class="mut" style="display:block;margin:6px 0">Separator <select id="gsep">' + [["-", "- (dash)"], [".", ". (dot)"], [" ", "space"], ["_", "_ (underscore)"], ["", "none"]].map(function (s) { return '<option value="' + s[0] + '"' + (OPT.sep === s[0] ? " selected" : "") + ">" + s[1] + "</option>"; }).join("") + "</select></label>" +
            chk("capitalize", "Capitalise each word") + chk("addNumber", "Add a two-digit number");
        }
        q("#gopt").innerHTML = h;
        Array.prototype.forEach.call(o.querySelectorAll("[data-m]"), function (b) { b.style.fontWeight = +b.dataset.m === OPT.mode ? "700" : "400"; b.setAttribute("aria-pressed", String(+b.dataset.m === OPT.mode)); });
        var r = q("#gl"); if (r) r.oninput = function () { OPT[OPT.mode ? "words" : "length"] = +r.value; q("#glv").textContent = r.value; run(); };
        var s = q("#gsep"); if (s) s.onchange = function () { OPT.sep = s.value; run(); };
        Array.prototype.forEach.call(o.querySelectorAll("[data-o]"), function (c) {
          c.onchange = function () {
            OPT[c.dataset.o] = c.checked;
            if (OPT.mode === 0 && !(OPT.upper || OPT.lower || OPT.digits || OPT.symbols)) { OPT[c.dataset.o] = true; c.checked = true; toast("Keep at least one kind of character"); }
            run();
          };
        });
      }
      function run() {
        var n = ++seq;
        send("pwGenerate", { mode: OPT.mode, length: OPT.mode ? OPT.words : OPT.length, upper: OPT.upper, lower: OPT.lower, digits: OPT.digits, symbols: OPT.symbols, noAmbiguous: OPT.noAmbiguous, capitalize: OPT.capitalize, addNumber: OPT.addNumber, sep: OPT.sep }).then(function (r) {
          if (n !== seq) return;
          if (!r || !r.ok) { cur = ""; q("#gout").textContent = "Could not generate. Check the options."; q("#gbar").innerHTML = ""; return; }
          cur = r.password; q("#gout").textContent = cur;
          q("#gbar").innerHTML = bar(scoreOf(r.bits), label(r.bits), Math.round(r.bits) + " bits of randomness");
        }).catch(function () { q("#gout").textContent = "Could not generate."; });
      }
      function close(v) { document.removeEventListener("keydown", key, true); cur = ""; o.remove(); done(v); }
      function key(e) { if (e.key === "Escape") { e.preventDefault(); close(null); } }
      document.addEventListener("keydown", key, true);
      Array.prototype.forEach.call(o.querySelectorAll("[data-m]"), function (b) { b.onclick = function () { OPT.mode = +b.dataset.m; opts(); run(); }; });
      q("#gre").onclick = run;
      q("#gcp").onclick = function () { if (!cur) return; navigator.clipboard.writeText(cur).then(function () { toast("Copied. Clipboard is cleared in 30 s."); setTimeout(function () { navigator.clipboard.writeText("").catch(function () {}); }, 30000); }); };
      q("[data-n]").onclick = function () { close(null); };
      q("[data-y]").onclick = function () { if (cur) close(cur); };
      o.addEventListener("mousedown", function (e) { if (e.target === o) close(null); });
      opts(); run(); q("[data-y]").focus();
    });
  }

  /* ---------- add / edit dialog (e = null for a new login) ---------- */
  function edit(e, saved) {
    var o = overlay('<b style="font-size:15px">' + (e ? "Edit saved login" : "Add a login") + "</b>" +
      '<input type="text" id="eh" placeholder="Website (example.com)" value="' + esc(e ? e.host : "") + '" style="margin-top:10px" aria-label="Website">' +
      '<input type="text" id="eu" placeholder="Username or e-mail" value="' + esc(e ? e.user : "") + '" style="margin-top:8px" aria-label="Username">' +
      '<div style="display:flex;gap:6px;margin-top:8px"><input type="password" id="ep" placeholder="' + (e ? "New password (empty keeps the old one)" : "Password") + '" aria-label="Password" autocomplete="new-password"><button class="btn-i" id="eeye" title="Show / hide">' + icon("eye", 16) + '</button><button class="ghost" id="eg">Generate</button></div>' +
      '<div id="em"></div><div class="mut" id="eerr" style="color:var(--bad);min-height:1.2em"></div>' +
      '<div style="display:flex;gap:8px;justify-content:flex-end;margin-top:8px"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>Save</button></div>');
    function q(s) { return o.querySelector(s); }
    function close() { document.removeEventListener("keydown", key, true); o.remove(); }
    function key(ev) { if (ev.key === "Escape") { ev.preventDefault(); close(); } }
    document.addEventListener("keydown", key, true);
    meter(q("#ep"), q("#em"));
    q("#eeye").onclick = function () { var p = q("#ep"); p.type = p.type === "password" ? "text" : "password"; };
    q("#eg").onclick = function () { generate().then(function (v) { if (v) { var p = q("#ep"); p.value = v; p.type = "text"; p.dispatchEvent(new Event("input")); } }); };
    q("[data-n]").onclick = close;
    q("[data-y]").onclick = function () {
      var host = q("#eh").value.trim(), pass = q("#ep").value;
      if (!host || (!e && !pass)) { q("#eerr").textContent = e ? "Enter a website." : "Enter a website and a password."; return; }
      var req = e ? send("vaultUpdate", { id: e.id, host: host, user: q("#eu").value, pass: pass }) : send("vaultAdd", { host: host, user: q("#eu").value, pass: pass });
      req.then(function (r) {
        if (r && (r.ok || r.added)) { close(); toast("Saved"); if (saved) saved(); } else q("#eerr").textContent = e ? "Could not save." : "Enter a website and a password.";
      }).catch(function (x) { q("#eerr").textContent = (x && x.message) || "Could not save."; });
    };
    q("#eh").focus();
  }

  /* ---------- password checkup ---------- */
  function checkup(host, list, onEdit) {
    var timer = 0, byId = {};
    list.forEach(function (e) { byId[String(e.id)] = e; });
    host.innerHTML = '<h2>Password checkup</h2><div class="card"><div class="mut">Finds saved passwords that are reused, weak or known from data leaks. Reused and weak are found on this computer. The leak check sends only the first 5 characters of each password\'s SHA-1 hash to haveibeenpwned.com (never the password), and only when you press the second button.</div>' +
      '<div style="display:flex;gap:6px;flex-wrap:wrap;margin-top:10px"><button class="ghost" id="cl">Check reused and weak</button><button class="primary" id="cf">Also check leaks online</button><button class="ghost" id="cs" hidden>Stop</button></div><div id="cp" style="margin-top:10px"></div></div>';
    function stop() { clearTimeout(timer); timer = 0; }
    function view(s) {
      var el = document.getElementById("cp");
      if (!el) { stop(); return false; }
      if (!s || !s.started) { el.innerHTML = ""; return false; }
      var by = { leaked: [], reused: [], weak: [] };
      (s.issues || []).forEach(function (i) { if (by[i.kind]) by[i.kind].push(i); });
      var running = !s.finished, h = "";
      if (running) h += '<div class="mut">Checking leaks: ' + s.checked + " of " + s.total + ' passwords...</div><div style="height:5px;border-radius:3px;background:var(--line);margin:6px 0;overflow:hidden"><div style="height:100%;width:' + (s.total ? Math.round(s.checked * 100 / s.total) : 0) + '%;background:var(--accent,#2f6fed);transition:width .3s"></div></div>';
      if (s.offline) h += '<div class="mut" style="color:var(--bad)">Could not reach the leak service (are you online?). Reused and weak passwords are shown below.</div>';
      var total = by.leaked.length + by.reused.length + by.weak.length;
      if (!running) h += total ? '<div><b>' + total + " problem" + (total === 1 ? "" : "s") + ' found in ' + s.entries + ' saved logins.</b></div>' : '<div style="color:var(--ok)"><b>No problems found in ' + s.entries + " saved logins" + (s.checked && !s.stopped ? " (leaks checked too)" : "") + ".</b></div>";
      ["leaked", "reused", "weak"].forEach(function (k) {
        by[k].sort(function (a, b) { return a.site.localeCompare(b.site); }).forEach(function (i) {
          h += '<div class="row" style="cursor:default"><span class="t"><span style="font-size:11px;font-weight:700;color:' + KIND[k][1] + '">' + KIND[k][0].toUpperCase() + "</span> <b>" + esc(i.site) + '</b><br><span class="mut">' + esc(i.user || "(no username)") + " · " + esc(i.why) + '</span></span>' +
            '<button class="btn-i" data-c="open" data-s="' + esc(i.site) + '" title="Open the site">' + icon("globe", 16) + '</button><button class="btn-i" data-c="edit" data-id="' + esc(i.id) + '" title="Change the password">' + icon("edit", 16) + "</button></div>";
        });
      });
      el.innerHTML = h;
      document.getElementById("cs").hidden = !running;
      document.getElementById("cl").disabled = document.getElementById("cf").disabled = running;
      return running;
    }
    function poll() {
      send("vaultCheckupStatus").then(function (s) { if (view(s)) timer = setTimeout(poll, 700); else stop(); }).catch(stop);
    }
    function start(leaks) { stop(); send("vaultCheckup", { leaks: leaks }).then(function (r) { if (r && r.ok === false) { toast(r.error || "Could not start"); return; } poll(); }).catch(function (e) { toast((e && e.message) || "Could not start"); }); }
    document.getElementById("cl").onclick = function () { start(false); };
    document.getElementById("cf").onclick = function () { start(true); };
    document.getElementById("cs").onclick = function () { send("vaultCheckupStop").then(poll); };
    document.getElementById("cp").onclick = function (ev) {
      var b = ev.target.closest("[data-c]"); if (!b) return;
      if (b.dataset.c === "open") send("openUrl", { url: "https://" + b.dataset.s });
      else if (byId[b.dataset.id]) onEdit(byId[b.dataset.id]);
    };
    send("vaultCheckupStatus").then(function (s) { if (s && s.started) { if (view(s)) poll(); } }).catch(function () {});
    return stop;
  }

  /* ---------- export (encrypted backup or CSV) and import of a backup ---------- */
  function download(name, text) {
    var a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([text], { type: "text/plain" }));
    a.download = name; document.body.appendChild(a); a.click(); a.remove();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
  }
  function exportDialog(locked, errText) {
    var o = overlay('<b style="font-size:15px">Export passwords</b>' +
      '<label style="display:block;margin:10px 0 4px"><input type="radio" name="xf" value="encrypted" checked> <b>Encrypted backup</b> (recommended)</label><div class="mut" style="margin-left:22px;font-size:12px">A file only your backup passphrase can open. You can import it back here.</div>' +
      '<label style="display:block;margin:8px 0 4px"><input type="radio" name="xf" value="csv"> CSV for other password managers</label><div class="mut" style="margin-left:22px;font-size:12px;color:var(--bad)">NOT encrypted: anyone who opens the file can read every password. Delete it after use.</div>' +
      '<div id="xenc" style="margin-top:8px"><input type="password" id="xp1" placeholder="Backup passphrase (8 or more characters)" autocomplete="new-password" aria-label="Backup passphrase"><input type="password" id="xp2" placeholder="Repeat the passphrase" autocomplete="new-password" style="margin-top:6px" aria-label="Repeat the passphrase"><div id="xm"></div></div>' +
      (locked ? '<input type="password" id="xlock" placeholder="Your password lock password" autocomplete="current-password" style="margin-top:8px" aria-label="Lock password">' : "") +
      '<div class="mut" id="xerr" style="color:var(--bad);min-height:1.2em;margin-top:6px">' + esc(errText || "") + '</div><div style="display:flex;gap:8px;justify-content:flex-end"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>Export</button></div>');
    function q(s) { return o.querySelector(s); }
    function close() { document.removeEventListener("keydown", key, true); o.remove(); }
    function key(e) { if (e.key === "Escape") { e.preventDefault(); close(); } }
    document.addEventListener("keydown", key, true);
    meter(q("#xp1"), q("#xm"));
    Array.prototype.forEach.call(o.querySelectorAll("[name=xf]"), function (r) { r.onchange = function () { q("#xenc").style.display = q("[name=xf]:checked").value === "encrypted" ? "" : "none"; }; });
    q("[data-n]").onclick = close;
    q("[data-y]").onclick = function () {
      var fmt = q("[name=xf]:checked").value, p1 = q("#xp1").value, p2 = q("#xp2").value, err = q("#xerr");
      if (fmt === "encrypted") {
        if (p1.length < 8) { err.textContent = "The passphrase needs at least 8 characters."; return; }
        if (p1 !== p2) { err.textContent = "The two passphrases are not the same."; return; }
      }
      send("vaultExport", { format: fmt, passphrase: p1, password: locked ? q("#xlock").value : "" }).then(function (r) {
        if (r && r.ok) { close(); download(r.filename, r.text); toast("Exported " + r.count + " login" + (r.count === 1 ? "" : "s") + (fmt === "csv" ? ". The file is NOT encrypted: delete it after use." : ".")); }
        else if (r && r.error === "short") err.textContent = "The passphrase needs at least 8 characters.";
        else err.textContent = typeof lockErr === "function" ? lockErr(r) : "Could not export.";
      }).catch(function (e) { err.textContent = (e && e.message) || "Could not export."; });
    };
    q("#xp1").focus();
  }
  function importBackup(file, done) {
    var rd = new FileReader();
    rd.onload = function () { importBackupText(String(rd.result), done); };
    rd.readAsText(file);
  }
  function importBackupText(text, done) {
    {
      if (text.indexOf("SPSPW1") !== 0) { toast("This is not an SPS Browser encrypted backup."); return; }
      uiPrompt("Backup passphrase:", "", true).then(function (pass) {
        if (pass === null) return;
        send("vaultImportBackup", { text: text, passphrase: pass }).then(function (r) {
          if (r && r.ok) { toast("Imported " + r.added + " login" + (r.added === 1 ? "" : "s") + (r.skipped ? " (" + r.skipped + " already saved)" : "")); if (done) done(); }
          else toast(r && r.error === "wrong" ? "Wrong passphrase, or the file is damaged." : "This is not an SPS Browser encrypted backup.");
        }).catch(function (e) { toast((e && e.message) || "Could not import"); });
      });
    }
  }

  w.PwTools = { generate: generate, meter: meter, edit: edit, checkup: checkup, exportDialog: exportDialog, importBackup: importBackup, importBackupText: importBackupText };
})(window);
