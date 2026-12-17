/* SPSMulti: multi-select for side-panel lists.
   attach(root, {actions:[{id,label,run(ids)}], onOpen(id)}) — rows are `.row[data-id]`.
   Checkbox, Ctrl/Meta-click toggles, Shift-click range, select all, Esc clears, sticky bulk bar. */
(function(g){
  "use strict";
  function attach(root, o){
    o = o || {};
    var sel = {}, last = null;
    var bar = document.createElement("div");
    bar.className = "mbar"; bar.hidden = true;
    bar.style.cssText = "position:sticky;top:0;z-index:5;display:flex;gap:6px;align-items:center;flex-wrap:wrap;padding:8px;margin-bottom:8px;border-radius:10px;background:var(--card,#fff);color:var(--fg,#1f2937);border:1px solid var(--line,#d8dee9);box-shadow:0 4px 14px rgba(0,0,0,.08)";
    root.parentNode.insertBefore(bar, root);
    function rows(){ return [].slice.call(root.querySelectorAll(".row[data-id]")); }
    function ids(){ return rows().map(function(r){ return r.dataset.id; }).filter(function(i){ return sel[i]; }); }
    function paint(){
      var n = 0;
      rows().forEach(function(r){
        var on = !!sel[r.dataset.id]; if (on) n++;
        r.classList.toggle("sel", on);
        r.style.outline = on ? "2px solid var(--accent,#4d8dff)" : "";
        var c = r.querySelector("input.mchk"); if (c) c.checked = on;
      });
      bar.hidden = n === 0;
      var bs = 'style="color:var(--fg,#1f2937);border-color:var(--line,#d8dee9);background:var(--bg,#f8fafc)"';
      bar.innerHTML = '<b style="margin-right:4px;color:var(--fg,#1f2937)">' + n + ' selected</b>' +
        '<button class="ghost" ' + bs + ' data-m="all">Select all</button>' +
        (o.actions || []).map(function(a){ return '<button class="ghost" ' + bs + ' data-m="' + a.id + '">' + a.label + '</button>'; }).join("") +
        '<button class="ghost" data-m="none" aria-label="Clear selection" style="margin-left:auto;color:var(--fg,#1f2937);border-color:var(--line,#d8dee9);background:var(--bg,#f8fafc)">✕</button>';
    }
    function setRange(a, b, on){
      var rs = rows(), i = -1, j = -1;
      rs.forEach(function(r, k){ if (r.dataset.id === a) i = k; if (r.dataset.id === b) j = k; });
      if (i < 0 || j < 0) return;
      for (var k = Math.min(i, j); k <= Math.max(i, j); k++) sel[rs[k].dataset.id] = on;
    }
    function toggle(id, shift){
      if (shift && last && last !== id) setRange(last, id, true);
      else sel[id] = !sel[id];
      last = id; paint();
    }
    function decorate(){
      rows().forEach(function(r){
        if (r.querySelector("input.mchk")) return;
        r.insertAdjacentHTML("afterbegin", '<input type="checkbox" class="mchk" aria-label="Select" style="flex:none;margin-right:6px">');
      });
      var keep = {}; rows().forEach(function(r){ keep[r.dataset.id] = sel[r.dataset.id]; }); sel = keep;
      paint();
    }
    root.addEventListener("click", function(e){
      var r = e.target.closest(".row[data-id]"); if (!r) return;
      var id = r.dataset.id;
      if (e.target.classList.contains("mchk")) { e.stopPropagation(); toggle(id, e.shiftKey); return; }
      if (e.target.closest("button,a,input")) return;
      if (e.ctrlKey || e.metaKey || e.shiftKey || ids().length) { e.preventDefault(); e.stopPropagation(); toggle(id, e.shiftKey); return; }
      if (o.onOpen) o.onOpen(id, r);
    }, true);
    bar.addEventListener("click", function(e){
      var b = e.target.closest("[data-m]"); if (!b) return;
      var m = b.dataset.m;
      if (m === "all") { rows().forEach(function(r){ sel[r.dataset.id] = true; }); paint(); }
      else if (m === "none") { sel = {}; paint(); }
      else { var a = (o.actions || []).filter(function(x){ return x.id === m; })[0]; if (a) a.run(ids()); }
    });
    document.addEventListener("keydown", function(e){
      if (e.key === "Escape" && ids().length) { sel = {}; paint(); }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "a" && root.isConnected && !/input|textarea/i.test((e.target.tagName || ""))) { e.preventDefault(); rows().forEach(function(r){ sel[r.dataset.id] = true; }); paint(); }
    });
    decorate();
    return { refresh: decorate, ids: ids, clear: function(){ sel = {}; paint(); }, destroy: function(){ bar.remove(); } };
  }
  g.SPSMulti = { attach: attach };
})(typeof window !== "undefined" ? window : globalThis);
