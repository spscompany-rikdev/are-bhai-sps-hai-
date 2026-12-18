/* SPS Browser — Universal Custom <select> Dropdown Menu
   Fixes native OS <select> popups failing to open or disappearing inside CEF OSR/layered/child windows
   (Settings side panel, 3-dot menu, AI sidebar, Print dialog, full Settings page, Extensions, Bookmarks, etc.).
   Preserves the real <select> element, value, options, and native input/change events so all existing code and tests stay 100% compatible. */
(function (w, d) {
  "use strict";
  if (w.__spsSelectFixInstalled) return;
  w.__spsSelectFixInstalled = true;

  var STYLE_ID = "sps-select-fix-css";
  var MENU_CLASS = "sps-sel-menu";
  var CHECK_SVG = '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M20 6 9 17l-5-5"/></svg>';

  var activeMenu = null;
  var activeSel = null;
  var activeIdx = -1;
  var typeBuf = "";
  var typeTimer = 0;

  function ensureCss() {
    if (d.getElementById(STYLE_ID)) return;
    var st = d.createElement("style");
    st.id = STYLE_ID;
    st.textContent = [
      "." + MENU_CLASS + "{position:fixed;z-index:2147483647;box-sizing:border-box;min-width:120px;max-width:min(420px,calc(100vw - 16px));max-height:min(300px,calc(100vh - 20px));overflow-y:auto;padding:5px;border-radius:12px;background:var(--card,var(--bar,#ffffff));color:var(--fg,#1f2328);border:1px solid var(--line,rgba(0,0,0,.14));box-shadow:0 14px 36px rgba(0,0,0,.22),0 2px 8px rgba(0,0,0,.1);font:13px/1.35 var(--font,\"Segoe UI\",system-ui,sans-serif);scrollbar-width:thin;outline:0}",
      "." + MENU_CLASS + "::-webkit-scrollbar{width:6px}",
      "." + MENU_CLASS + "::-webkit-scrollbar-thumb{background:rgba(128,128,128,.4);border-radius:3px}",
      "." + MENU_CLASS + " .sps-sel-grp{padding:6px 10px 3px;font-size:10.5px;font-weight:700;letter-spacing:.05em;text-transform:uppercase;color:var(--mut,#656d76);user-select:none}",
      "." + MENU_CLASS + " .sps-sel-opt{display:flex;align-items:center;gap:8px;width:100%;box-sizing:border-box;padding:7px 10px;border:0;border-radius:8px;background:transparent;color:inherit;font:inherit;text-align:left;cursor:pointer;user-select:none;transition:background .1s ease}",
      "." + MENU_CLASS + " .sps-sel-opt:hover,." + MENU_CLASS + " .sps-sel-opt.hi{background:var(--hover,rgba(128,128,128,.14))}",
      "." + MENU_CLASS + " .sps-sel-opt.on{color:var(--acc,#2563eb);font-weight:600;background:color-mix(in srgb,var(--acc,#2563eb) 10%,transparent)}",
      "." + MENU_CLASS + " .sps-sel-opt.on.hi,." + MENU_CLASS + " .sps-sel-opt.on:hover{background:color-mix(in srgb,var(--acc,#2563eb) 16%,transparent)}",
      "." + MENU_CLASS + " .sps-sel-opt[disabled]{opacity:.42;cursor:not-allowed;pointer-events:none}",
      "." + MENU_CLASS + " .sps-sel-lbl{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}",
      "." + MENU_CLASS + " .sps-sel-chk{width:14px;height:14px;display:inline-flex;align-items:center;justify-content:center;flex:none;color:var(--acc,#2563eb)}",
      "select.sps-sel-open{border-color:var(--acc,#2563eb)!important;box-shadow:0 0 0 3px var(--acc-soft,rgba(37,99,235,.18))!important}"
    ].join("\n");
    (d.head || d.documentElement).appendChild(st);
  }

  function isEnhanceable(el) {
    if (!el || el.tagName !== "SELECT") return false;
    if (el.disabled || el.multiple) return false;
    if (Number(el.size || 0) > 1) return false;
    if (el.dataset && el.dataset.nativeSelect === "1") return false;
    return true;
  }

  function getButtons() {
    return activeMenu ? [].slice.call(activeMenu.querySelectorAll(".sps-sel-opt:not([disabled])")) : [];
  }

  function setHighlight(idx) {
    var btns = getButtons();
    if (!btns.length) return;
    if (idx < 0) idx = 0;
    if (idx >= btns.length) idx = btns.length - 1;
    btns.forEach(function (b, i) { b.classList.toggle("hi", i === idx); });
    activeIdx = idx;
    var cur = btns[idx];
    if (cur && cur.scrollIntoView) cur.scrollIntoView({ block: "nearest" });
  }

  function closeMenu(refocus) {
    if (activeMenu) {
      activeMenu.remove();
      activeMenu = null;
    }
    if (activeSel) {
      activeSel.classList.remove("sps-sel-open");
      activeSel.setAttribute("aria-expanded", "false");
      if (refocus) {
        try { activeSel.focus({ preventScroll: true }); } catch (_) {}
      }
      activeSel = null;
    }
    activeIdx = -1;
    typeBuf = "";
    if (typeTimer) { clearTimeout(typeTimer); typeTimer = 0; }
  }

  function commitOption(optIdx) {
    var sel = activeSel;
    if (!sel) { closeMenu(false); return; }
    var changed = sel.selectedIndex !== optIdx;
    sel.selectedIndex = optIdx;
    closeMenu(true);
    if (changed) {
      try { sel.dispatchEvent(new Event("input", { bubbles: true })); } catch (_) {}
      try { sel.dispatchEvent(new Event("change", { bubbles: true })); } catch (_) {}
    }
  }

  function positionMenu(sel, menu) {
    var r = sel.getBoundingClientRect();
    var vw = w.innerWidth || d.documentElement.clientWidth || 800;
    var vh = w.innerHeight || d.documentElement.clientHeight || 600;
    var width = Math.max(r.width, 132);
    if (width > vw - 16) width = vw - 16;
    menu.style.width = Math.round(width) + "px";

    var left = r.left;
    if (left + width > vw - 8) left = vw - width - 8;
    if (left < 8) left = 8;
    menu.style.left = Math.round(left) + "px";

    // Measure natural height after attaching
    menu.style.top = "0px";
    var mh = Math.min(menu.scrollHeight + 2, 300, vh - 20);
    var spaceBelow = vh - r.bottom - 8;
    var spaceAbove = r.top - 8;
    var top;
    if (spaceBelow >= mh || spaceBelow >= spaceAbove) {
      top = Math.min(r.bottom + 4, vh - mh - 8);
      menu.style.maxHeight = Math.max(90, Math.min(300, spaceBelow)) + "px";
    } else {
      top = Math.max(8, r.top - mh - 4);
      menu.style.maxHeight = Math.max(90, Math.min(300, spaceAbove)) + "px";
    }
    menu.style.top = Math.round(Math.max(8, top)) + "px";
  }

  function buildOptionButton(opt, flatIdx, selectedIdx) {
    var btn = d.createElement("button");
    btn.type = "button";
    btn.className = "sps-sel-opt" + (flatIdx === selectedIdx ? " on" : "");
    btn.setAttribute("role", "option");
    btn.setAttribute("aria-selected", flatIdx === selectedIdx ? "true" : "false");
    btn.dataset.idx = String(flatIdx);
    if (opt.disabled) btn.disabled = true;

    var lbl = d.createElement("span");
    lbl.className = "sps-sel-lbl";
    lbl.textContent = opt.textContent || opt.label || opt.value || "";
    btn.appendChild(lbl);

    var chk = d.createElement("span");
    chk.className = "sps-sel-chk";
    if (flatIdx === selectedIdx) chk.innerHTML = CHECK_SVG;
    btn.appendChild(chk);

    btn.addEventListener("mousedown", function (ev) {
      ev.preventDefault();
      ev.stopPropagation();
    });
    btn.addEventListener("click", function (ev) {
      ev.preventDefault();
      ev.stopPropagation();
      if (!opt.disabled) commitOption(flatIdx);
    });
    return btn;
  }

  function openMenu(sel) {
    if (!isEnhanceable(sel)) return;
    if (activeSel === sel && activeMenu) { closeMenu(true); return; }
    closeMenu(false);
    ensureCss();

    var menu = d.createElement("div");
    menu.className = MENU_CLASS;
    menu.setAttribute("role", "listbox");
    menu.tabIndex = -1;

    var flatIdx = 0;
    var curSelIdx = sel.selectedIndex;
    var curBtnPos = -1;
    var enabledCounter = 0;

    [].slice.call(sel.children).forEach(function (child) {
      if (child.tagName === "OPTGROUP") {
        var grp = d.createElement("div");
        grp.className = "sps-sel-grp";
        grp.textContent = child.label || "";
        menu.appendChild(grp);
        [].slice.call(child.children).forEach(function (opt) {
          if (opt.tagName !== "OPTION") return;
          if (!opt.disabled && flatIdx === curSelIdx) curBtnPos = enabledCounter;
          if (!opt.disabled) enabledCounter++;
          menu.appendChild(buildOptionButton(opt, flatIdx, curSelIdx));
          flatIdx++;
        });
      } else if (child.tagName === "OPTION") {
        if (!child.disabled && flatIdx === curSelIdx) curBtnPos = enabledCounter;
        if (!child.disabled) enabledCounter++;
        menu.appendChild(buildOptionButton(child, flatIdx, curSelIdx));
        flatIdx++;
      }
    });

    if (flatIdx === 0) return;

    d.body.appendChild(menu);
    activeMenu = menu;
    activeSel = sel;
    sel.classList.add("sps-sel-open");
    sel.setAttribute("aria-expanded", "true");
    positionMenu(sel, menu);
    setHighlight(curBtnPos >= 0 ? curBtnPos : 0);
    try { menu.focus({ preventScroll: true }); } catch (_) {}
  }

  // Capture mousedown so native OS popup never opens in CEF
  d.addEventListener("mousedown", function (ev) {
    var t = ev.target;
    if (activeMenu && activeMenu.contains(t)) return;
    var sel = t && t.closest ? t.closest("select") : null;
    if (sel && isEnhanceable(sel)) {
      ev.preventDefault();
      ev.stopPropagation();
      openMenu(sel);
      return;
    }
    if (activeMenu) closeMenu(false);
  }, true);

  d.addEventListener("click", function (ev) {
    var t = ev.target;
    if (activeMenu && activeMenu.contains(t)) return;
    var sel = t && t.closest ? t.closest("select") : null;
    if (sel && isEnhanceable(sel)) {
      ev.preventDefault();
      ev.stopPropagation();
    }
  }, true);

  d.addEventListener("keydown", function (ev) {
    if (activeMenu) {
      if (ev.key === "Escape") {
        ev.preventDefault();
        ev.stopPropagation();
        closeMenu(true);
        return;
      }
      if (ev.key === "ArrowDown") {
        ev.preventDefault();
        ev.stopPropagation();
        setHighlight(activeIdx + 1);
        return;
      }
      if (ev.key === "ArrowUp") {
        ev.preventDefault();
        ev.stopPropagation();
        setHighlight(activeIdx - 1);
        return;
      }
      if (ev.key === "Home") {
        ev.preventDefault();
        setHighlight(0);
        return;
      }
      if (ev.key === "End") {
        ev.preventDefault();
        setHighlight(getButtons().length - 1);
        return;
      }
      if (ev.key === "Enter" || ev.key === " ") {
        ev.preventDefault();
        ev.stopPropagation();
        var btns = getButtons();
        var pick = btns[activeIdx];
        if (pick) commitOption(Number(pick.dataset.idx));
        return;
      }
      if (ev.key === "Tab") {
        closeMenu(false);
        return;
      }
      if (ev.key.length === 1 && !ev.ctrlKey && !ev.metaKey && !ev.altKey) {
        typeBuf += ev.key.toLowerCase();
        if (typeTimer) clearTimeout(typeTimer);
        typeTimer = setTimeout(function () { typeBuf = ""; }, 700);
        var list = getButtons();
        for (var i = 0; i < list.length; i++) {
          if ((list[i].textContent || "").trim().toLowerCase().indexOf(typeBuf) === 0) {
            setHighlight(i);
            break;
          }
        }
      }
      return;
    }

    var focused = d.activeElement;
    if (focused && isEnhanceable(focused)) {
      if (ev.key === " " || ev.key === "Enter" || ev.key === "ArrowDown" || ev.key === "ArrowUp" || (ev.altKey && ev.key === "ArrowDown")) {
        ev.preventDefault();
        ev.stopPropagation();
        openMenu(focused);
      }
    }
  }, true);

  // Reposition or close on outside scroll (never close when scrolling inside the menu itself)
  w.addEventListener("scroll", function (ev) {
    if (!activeMenu || !activeSel) return;
    if (ev.target && activeMenu.contains(ev.target)) return;
    var r = activeSel.getBoundingClientRect();
    var vh = w.innerHeight || d.documentElement.clientHeight || 600;
    if (r.bottom < 0 || r.top > vh) { closeMenu(false); return; }
    positionMenu(activeSel, activeMenu);
  }, true);

  w.addEventListener("resize", function () {
    if (activeMenu && activeSel) positionMenu(activeSel, activeMenu);
  });

  w.SPSSelectFix = { open: openMenu, close: closeMenu };
})(window, document);
