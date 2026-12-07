/* Safe video player panel of the Settings page (category "Security and privacy").
   The switch and the PIN rules are enforced by the browser process (setSetting / resetSetting / pinCheck / pinChange in C++): this panel only asks for the PIN
   and shows the answer, so a page script cannot switch the filter off without it.  The PIN hash never reaches the page: only "is a PIN set" is known. */
(function (w) {
  "use strict";
  var C = null, pinSet = false;
  function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  function $(id) { return document.getElementById(id); }

  /* Modal with 1-3 password fields. Resolves {values} or null (cancel). */
  function dialog(title, body, fields, yes) {
    return new Promise(function (resolve) {
      var o = document.createElement("div");
      o.className = "vb-modal";
      o.innerHTML = '<div class="vb-box" role="dialog" aria-modal="true" aria-label="' + esc(title) + '"><h4>' + esc(title) + '</h4><div class="mut" style="margin:6px 0 8px">' + esc(body) + "</div>" +
        fields.map(function (f, i) { return '<div class="row2"><input type="password" autocomplete="off" data-f="' + i + '" placeholder="' + esc(f) + '" aria-label="' + esc(f) + '" style="width:100%"></div>'; }).join("") +
        '<div class="mut" data-e style="color:var(--bad,#c0392b);min-height:1.2em"></div><div class="row2" style="justify-content:flex-end"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>' + esc(yes || "OK") + "</button></div></div>";
      var done = function (v) { document.removeEventListener("keydown", key, true); o.remove(); resolve(v); };
      var key = function (e) { if (e.key === "Escape") { e.preventDefault(); done(null); } else if (e.key === "Enter") { e.preventDefault(); go(); } };
      var go = function () { done({ values: Array.prototype.map.call(o.querySelectorAll("[data-f]"), function (i) { return i.value; }), error: function (t) { } }); };
      o.addEventListener("click", function (e) { if (e.target === o || e.target.closest("[data-n]")) done(null); else if (e.target.closest("[data-y]")) go(); });
      document.addEventListener("keydown", key, true);
      document.body.appendChild(o);
      var f = o.querySelector("[data-f]");
      if (f) f.focus(); else o.querySelector("[data-y]").focus();
    });
  }
  function waitText(r) { return r && r.wait ? "Too many wrong PINs. Try again in " + r.wait + " seconds." : "Wrong PIN."; }

  function html(c) {
    C = c;
    var on = !!c.V().safe_player_on;
    return '<div class="panel" id="sp-root"><h4>' + c.icon("shield", 20) + 'Safe video player <span id="sp-pill" class="pill' + (on ? "" : "") + '">' + (on ? "ON" : "off") + "</span></h4>" +
      '<div class="mut">Blocks adult websites, forces SafeSearch on Google, Bing and DuckDuckGo, and turns on YouTube Restricted Mode. A PIN stops anyone else from switching it off.</div>' +
      '<div class="vb-sw"><div><div class="l">Safe video player</div><div class="h">Applies at once to every tab.</div></div><button class="sw' + (on ? " on" : "") + '" role="switch" aria-checked="' + on + '" id="sp-sw" aria-label="Safe video player"></button></div>' +
      '<div class="row2"><span id="sp-pin" class="mut">Checking PIN...</span><button class="ghost" id="sp-set">Set PIN</button></div>' +
      '<div class="mut" style="margin-top:8px">The filter uses a list of adult sites (built in and downloaded with the other lists) and keywords in the address. It is a safety net, not a guarantee: new sites can slip through, and a normal word can occasionally be blocked by mistake.</div></div>';
  }

  function refresh() {
    return C.sps.send("pinCheck", { pin: "" }).then(function (r) {
      pinSet = !!(r && r.set);
      var t = $("sp-pin"), b = $("sp-set");
      if (t) t.textContent = pinSet ? "A PIN is set." : "No PIN set.";
      if (b) b.textContent = pinSet ? "Change or remove PIN" : "Set PIN";
    }).catch(function () { var t = $("sp-pin"); if (t) t.textContent = "PIN status unavailable."; });
  }

  function setPin() {
    return dialog(pinSet ? "Change or remove PIN" : "Set a PIN", "4 to 12 characters. " + (pinSet ? "Leave the new PIN empty to remove it." : ""), (pinSet ? ["Current PIN"] : []).concat(["New PIN", "Repeat new PIN"]), "Save").then(function (d) {
      if (!d) return;
      var v = d.values, cur = pinSet ? v.shift() : "", nw = v[0], again = v[1];
      if (nw !== again) { C.toast("The two new PINs are different."); return; }
      if (nw && (nw.length < 4 || nw.length > 12)) { C.toast("The PIN must be 4 to 12 characters."); return; }
      return C.sps.send("pinChange", { current: cur, "new": nw }).then(function (r) {
        if (r && r.ok) { C.toast(r.set ? "PIN saved." : "PIN removed."); return refresh(); }
        C.toast(r && r.error ? r.error : waitText(r));
      }).catch(function (e) { C.toast("PIN not changed: " + (e && e.message || "refused")); });
    });
  }

  function toggle() {
    var btn = $("sp-sw"), want = !btn.classList.contains("on");
    function apply(pin) {
      return C.sps.send("setSetting", { key: "safe_player_on", value: want, pin: pin || "" }).then(function () {
        C.V().safe_player_on = want; btn.classList.toggle("on", want); btn.setAttribute("aria-checked", String(want));
        $("sp-pill").textContent = want ? "ON" : "off";
        C.toast(want ? "Safe video player is ON" : "Safe video player is off");
        if (want && !pinSet) C.toast("Tip: set a PIN so it cannot be switched off by someone else.");
      }).catch(function (e) { C.toast(e && e.message || "Not changed"); });
    }
    if (want || !pinSet) return apply("");
    return dialog("Switch off Safe video player", "Enter the PIN to switch it off.", ["PIN"], "Switch off").then(function (d) { if (d) return apply(d.values[0]); });
  }

  function after(c) {
    C = c;
    if (!$("sp-root")) return;
    $("sp-sw").onclick = toggle;
    $("sp-set").onclick = setPin;
    refresh();
  }
  w.SPS_SAFE = { html: html, after: after };
})(window);
