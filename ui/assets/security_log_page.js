// sps://security-log: the in-memory security event log of this session (secLogGet / secLogClear).
(function () {
  "use strict";
  var $ = function (i) { return document.getElementById(i); };
  function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  var kinds = {};
  function load() {
    var k = $("kind").value;
    return sps.send("secLogGet", { kind: k }).then(function (r) {
      var L = (r && r.events) || [];
      L.forEach(function (e) { kinds[e.kind] = 1; });
      var cur = $("kind").value;
      $("kind").innerHTML = '<option value="">All events</option>' + Object.keys(kinds).sort().map(function (x) { return '<option value="' + esc(x) + '">' + esc(x) + "</option>"; }).join("");
      $("kind").value = cur;
      $("count").textContent = L.length + (L.length === 1 ? " event" : " events");
      $("rows").innerHTML = L.length ? L.map(function (e) {
        return "<tr><td>" + esc(new Date(e.t).toLocaleTimeString()) + '</td><td><span class="k">' + esc(e.kind) + "</span></td><td>" + esc(e.host) + '</td><td class="d">' + esc(e.detail) + "</td></tr>";
      }).join("") : '<tr><td colspan="4" class="mut">Nothing logged yet.</td></tr>';
    });
  }
  $("kind").onchange = load;
  $("refresh").onclick = load;
  $("clear").onclick = function () { sps.send("secLogClear", {}).then(function () { kinds = {}; load(); }); };
  load();
})();
