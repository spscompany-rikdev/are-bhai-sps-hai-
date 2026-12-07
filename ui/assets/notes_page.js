/* sps://notes: the notes of this profile.  Plain text, saved automatically (half a second after typing stops and when the page is hidden), kept in the profile's store by
   the browser process (notesGet / notesSave).  "#quick" shows a compact single-note view (opens in its own small window when the setting "quick_notes_floating" is on). */
(function () {
  "use strict";
  var $ = function (i) { return document.getElementById(i); };
  var N = [], cur = "", timer = 0, dirty = false, loaded = false, filter = "";
  if (/quick/.test(location.hash)) document.body.className = "quick";

  function toast(t) { var e = $("toast"); e.textContent = t; e.classList.add("on"); clearTimeout(toast.h); toast.h = setTimeout(function () { e.classList.remove("on"); }, 2400); }
  function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  function id() { var a = new Uint8Array(6); crypto.getRandomValues(a); return Array.prototype.map.call(a, function (b) { return ("0" + b.toString(16)).slice(-2); }).join(""); }
  function now() { return new Date().toISOString(); }
  function find(i) { for (var k = 0; k < N.length; k++) if (N[k].id === i) return N[k]; return null; }
  function words(t) { var m = String(t).trim().match(/\S+/g); return m ? m.length : 0; }
  function when(s) { var d = new Date(s); return isNaN(d) ? "" : d.toLocaleString([], { dateStyle: "medium", timeStyle: "short" }); }
  function ordered() { return N.slice().sort(function (a, b) { return (b.pinned ? 1 : 0) - (a.pinned ? 1 : 0) || String(b.updated || b.created).localeCompare(String(a.updated || a.created)); }); }

  function save() {
    clearTimeout(timer); timer = 0;
    if (!dirty || !loaded) return Promise.resolve();
    dirty = false;
    return sps.send("notesSave", { notes: N }).then(function (r) {
      if (r && r.ok === false) { dirty = true; toast(r.error || "Could not save the notes."); }
    }).catch(function (e) { dirty = true; toast("Could not save: " + (e && e.message || "refused")); });
  }
  function later() { dirty = true; clearTimeout(timer); timer = setTimeout(save, 500); }

  function list() {
    var q = filter.toLowerCase(), L = ordered().filter(function (n) { return !q || (n.title + "\n" + n.content).toLowerCase().indexOf(q) >= 0; });
    $("list").innerHTML = L.length ? L.map(function (n) {
      return '<button class="n' + (n.id === cur ? " on" : "") + '" role="option" aria-selected="' + (n.id === cur) + '" data-id="' + n.id + '"><b>' + (n.pinned ? "&#9733; " : "") + esc(n.title || "Untitled") + "</b><span>" + esc((n.content || "").replace(/\s+/g, " ").slice(0, 70) || "(empty)") + "</span></button>";
    }).join("") : '<div class="mut" style="padding:10px">' + (N.length ? "No note matches." : "No notes yet.") + "</div>";
  }
  function quickList() {
    var h = ordered().map(function (n) { return '<button class="b' + (n.id === cur ? " pri" : "") + '" data-id="' + n.id + '">' + esc((n.title || "Untitled").slice(0, 18)) + "</button>"; }).join("");
    var e = $("quicklist"); if (e) e.innerHTML = h;
  }
  function editor() {
    var n = find(cur), m = $("main");
    if (!n) {
      m.innerHTML = '<div id="empty"><div style="font-size:44px">&#128221;</div><p>' + (N.length ? "Pick a note on the left." : "Write your first note.") + '</p><button class="b pri" id="new2">New note</button></div>';
      $("new2").onclick = create; return;
    }
    m.innerHTML = '<div id="quicklist"></div><input id="title" type="text" placeholder="Note title" aria-label="Note title" maxlength="200" value="' + esc(n.title) + '">' +
      '<textarea id="body" placeholder="Start writing your note..." aria-label="Note text" spellcheck="true">' + esc(n.content) + "</textarea>" +
      '<div class="bar"><span class="mut" id="info"></span><span class="grow"></span><button class="b" id="pin"></button><button class="b" id="copy"><span data-i="copy" data-s="16"></span>Copy all</button>' +
      '<button class="b" id="exp"><span data-i="download" data-s="16"></span>Export TXT</button><button class="b dng" id="del"><span data-i="trash" data-s="16"></span>Delete</button></div>';
    if (typeof fillIcons === "function") fillIcons();
    quickList();
    function info() { $("info").textContent = words(n.content) + " words · " + (n.content || "").length + " characters · saved " + when(n.updated || n.created); }
    function pinText() { $("pin").textContent = n.pinned ? "Unpin" : "Pin to top"; }
    info(); pinText();
    $("title").oninput = function () { n.title = this.value; n.updated = now(); later(); list(); quickList(); info(); };
    $("body").oninput = function () { n.content = this.value; n.updated = now(); later(); list(); info(); };
    $("pin").onclick = function () { n.pinned = !n.pinned; n.updated = now(); pinText(); later(); list(); quickList(); };
    $("copy").onclick = function () { navigator.clipboard.writeText(n.content || "").then(function () { toast("Copied"); }, function () { toast("Could not copy"); }); };
    $("exp").onclick = function () { download((n.title || "note").replace(/[^\w\- ]+/g, "_").slice(0, 60) + ".txt", (n.title ? n.title + "\n\n" : "") + (n.content || ""), "text/plain"); };
    $("del").onclick = function () { confirmBox("Delete this note?", "\"" + (n.title || "Untitled") + "\" will be removed for good.", "Delete").then(function (y) { if (!y) return; N = N.filter(function (x) { return x.id !== n.id; }); cur = ordered().length ? ordered()[0].id : ""; dirty = true; save(); list(); editor(); toast("Deleted"); }); };
    if ($("quicklist")) $("quicklist").onclick = pick;
    if (/Android|Mobi/i.test(navigator.userAgent) === false && !$("title").value && !n.content) $("title").focus();
  }
  function select(i) { save(); cur = i; list(); editor(); }
  function pick(e) { var b = e.target.closest("[data-id]"); if (b) select(b.dataset.id); }
  function create() {
    save();
    var n = { id: id(), title: "New note", content: "", created: now(), updated: now(), pinned: false };
    N.push(n); cur = n.id; dirty = true; save(); list(); editor(); var t = $("title"); if (t) { t.focus(); t.select(); }
  }
  function download(name, text, type) {
    var a = document.createElement("a"); a.href = URL.createObjectURL(new Blob([text], { type: type })); a.download = name; document.body.appendChild(a); a.click(); a.remove();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
  }
  function confirmBox(title, body, yes) {
    return new Promise(function (res) {
      var o = document.createElement("div"); o.className = "modal";
      o.innerHTML = '<div class="box" role="dialog" aria-modal="true"><b>' + esc(title) + '</b><p class="mut" style="font-size:13px">' + esc(body) + '</p><div class="bar" style="justify-content:flex-end"><button class="b" data-n>Cancel</button><button class="b dng" data-y>' + esc(yes) + "</button></div></div>";
      var done = function (v) { document.removeEventListener("keydown", key, true); o.remove(); res(v); };
      var key = function (e) { if (e.key === "Escape") { e.preventDefault(); done(false); } };
      o.onclick = function (e) { if (e.target === o || e.target.closest("[data-n]")) done(false); else if (e.target.closest("[data-y]")) done(true); };
      document.addEventListener("keydown", key, true); document.body.appendChild(o); o.querySelector("[data-n]").focus();
    });
  }

  $("new").onclick = create;
  $("list").onclick = pick;
  $("q").oninput = function () { filter = this.value; list(); };
  $("expall").onclick = function () { download("sps_notes.json", JSON.stringify({ app: "SPS Browser notes", version: 1, notes: N }, null, 1), "application/json"); toast("Exported " + N.length + " note" + (N.length === 1 ? "" : "s")); };
  $("imp").onclick = function () { $("file").click(); };
  $("file").onchange = function () {
    var f = this.files[0]; this.value = ""; if (!f) return;
    if (f.size > 8 * 1024 * 1024) { toast("That file is too big."); return; }
    var rd = new FileReader();
    rd.onload = function () {
      var d; try { d = JSON.parse(String(rd.result)); } catch (e) { toast("This is not a notes file."); return; }
      var L = Array.isArray(d) ? d : d && d.notes; if (!Array.isArray(L)) { toast("This is not a notes file."); return; }
      var added = 0;
      L.forEach(function (x) {
        if (!x || typeof x !== "object" || (typeof x.content !== "string" && typeof x.title !== "string")) return;
        var k = (x.id && typeof x.id === "string" && !find(x.id)) ? x.id : id();
        N.push({ id: k, title: String(x.title || "Untitled").slice(0, 200), content: String(x.content || ""), created: String(x.created || now()), updated: String(x.updated || x.created || now()), pinned: !!x.pinned }); added++;
      });
      if (added) { dirty = true; save(); list(); if (!cur) { cur = ordered()[0].id; editor(); } }
      toast(added ? "Imported " + added + " note" + (added === 1 ? "" : "s") : "No notes found in that file.");
    };
    rd.readAsText(f);
  };
  document.addEventListener("visibilitychange", function () { if (document.hidden) save(); });
  window.addEventListener("pagehide", save);
  document.addEventListener("keydown", function (e) { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "s") { e.preventDefault(); save().then(function () { toast("Saved"); }); } });

  sps.send("notesGet").then(function (r) {
    N = r && Array.isArray(r.notes) ? r.notes : [];
    loaded = !!r && Array.isArray(r.notes);   // private and guest tabs get an empty answer: nothing is shown or saved there
    if (!loaded) { $("main").innerHTML = '<div id="empty"><p>Notes are not kept in private or guest tabs.<br>Open this page in a normal tab.</p></div>'; $("new").disabled = $("imp").disabled = true; return; }
    cur = ordered().length ? ordered()[0].id : "";
    list(); editor(); if (typeof fillIcons === "function") fillIcons();
  }).catch(function () { loaded = false; $("main").innerHTML = '<div id="empty"><p>The notes could not be loaded.</p></div>'; });
})();
