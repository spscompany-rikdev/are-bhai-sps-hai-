/* SPS animation controller: reads the animation settings and sets the attributes anim.css listens to.
   Public: SPSAnim.apply(settingsObject), SPSAnim.enterNew(container, selector, idAttr), SPSAnim.ripple(root). */
(function (w) {
  var doc = document.documentElement, known = {}, rippleOn = true;
  function b(v, d) { return v === undefined || v === null ? d : !!v; }
  function apply(s) {
    s = s || {};
    var master = b(s.animations, true) && !b(s.reduce_motion, false) && !b(s.flags_reduce_ui_animations, false);
    var style = s.animation_style || "smooth";
    doc.setAttribute("data-anim", master && style !== "none" ? "on" : "off");
    doc.setAttribute("data-anim-style", style);
    var sp = Number(s.animation_speed); if (!(sp >= 0.25 && sp <= 3)) sp = 1;
    doc.style.setProperty("--as", String(sp));
    doc.setAttribute("data-anim-force", b(s.reduce_motion, false) ? "" : "1");
    var on = master && style !== "none";
    function flag(name, val) { if (on && val) doc.setAttribute("data-a-" + name, "1"); else doc.removeAttribute("data-a-" + name); }
    flag("tab-open", b(s.tab_open_animation, true));
    flag("tab-close", b(s.tab_close_animation, true));
    flag("panel", b(s.panel_slide_animation, true));
    flag("page", b(s.page_transition_animation, true));
    flag("dropdown", b(s.dropdown_windows, true));
    flag("tabswitch", b(s.smooth_tab_switch, true));
    rippleOn = on && b(s.ripple_effect, true);
    var rad = Number(s.window_corner_radius); if (rad >= 0 && rad <= 24) doc.style.setProperty("--r", rad + "px");
    doc.setAttribute("data-icons", s.icon_style === "filled" ? "filled" : "outline");
    var dens = s.ui_density || "normal"; doc.setAttribute("data-density", dens);
    theme(s);
  }
  /* custom_theme: {"surface":"#rrggbb","bar":"#rrggbb","text":"#rrggbb","accent":"#rrggbb"} replaces those colours of any theme */
  var CT = { surface: "--surface", bar: "--bar", text: "--fg", muted: "--mut", line: "--line", accent: "--acc" };
  function customTheme(ct) {
    Object.keys(CT).forEach(function (k) { if (k !== "accent") doc.style.removeProperty(CT[k]); });   // accent is owned by theme() (accent_color), which already cleared it
    if (!ct || typeof ct !== "object") return;
    Object.keys(CT).forEach(function (k) { if (/^#[0-9a-f]{6}$/i.test(String(ct[k] || ""))) doc.style.setProperty(CT[k], ct[k]); });
  }
  /* colours: theme, dark mode, follow-system, accent, compact, font size */
  var DARK_THEMES = { "SPS Dark": 1, Midnight: 1, Forest: 1 };
  function theme(s) {
    var th = s.theme || "SPS Light", scheme = "";
    if (b(s.dark_mode, false)) scheme = "dark";
    else if (b(s.follow_system_dark_mode, true) && (th === "SPS Light" || th === "SPS Dark")) scheme = "";
    else scheme = DARK_THEMES[th] ? "dark" : "light";
    if (scheme) doc.setAttribute("data-scheme", scheme); else doc.removeAttribute("data-scheme");
    if (th && th !== "SPS Light" && th !== "SPS Dark") doc.setAttribute("data-theme", th); else doc.removeAttribute("data-theme");
    var ac = String(s.accent_color || ""), m = /^#([0-9a-f]{6})$/i.exec(ac);
    if (m && ac.toLowerCase() !== "#1a73e8") {
      var n = parseInt(m[1], 16), r = n >> 16, g = (n >> 8) & 255, bl = n & 255;
      doc.style.setProperty("--acc", ac); doc.style.setProperty("--acc-soft", "rgba(" + r + "," + g + "," + bl + ",.15)");
      doc.style.setProperty("--acc-fg", (0.2126 * r + 0.7152 * g + 0.0722 * bl) / 255 > .6 ? "#0b1220" : "#fff");
    } else { doc.style.removeProperty("--acc"); doc.style.removeProperty("--acc-soft"); doc.style.removeProperty("--acc-fg"); }
    if (b(s.compact_mode, false)) doc.setAttribute("data-compact", "1"); else doc.removeAttribute("data-compact");
    var fs = Number(s.font_size); if (fs >= 8 && fs <= 40) doc.style.setProperty("font-size", Math.round(fs * 13 / 16 * 10) / 10 + "px"); else doc.style.removeProperty("font-size");
    w.SPS_UI = { tabWheel: b(s.scroll_tabs_with_wheel, true), dblClose: b(s.double_click_tab_close, false), fullUrl: b(s.tab_tooltip_full_url, true), tabCount: b(s.show_tab_count, true),
      instant: b(s.instant_answers, true), calc: b(s.omnibox_calculator, true), units: b(s.unit_converter, true), emoji: b(s.emoji_picker, true), keys: b(s.shortcuts_cheatsheet, true),
      addr: b(s.address_suggestions, true), web: b(s.search_suggestions, true), voice: b(s.voice_search, true), etld: b(s.url_bar_show_etld, false), smartPaste: b(s.smart_paste_url, true),
      vertical: b(s.vertical_tabs, false) && b(s.sidebar_visible, true), tabPos: s.tab_position || "top", bmBar: b(s.show_bookmarks_bar, true), bmBg: b(s.open_bookmarks_in_background, false),
      exts: b(s.extensions_toolbar_visible, true), extOverflow: b(s.ext_toolbar_overflow, true), pinned: Array.isArray(s.pinned_extensions) ? s.pinned_extensions : [], custom: b(s.toolbar_customizable, true),
      groups: b(s.enable_tab_groups, true), emojiFav: b(s.tab_emoji_favicon, true), preview: b(s.tab_preview_hover, true), audio: b(s.tab_audio_indicator, true), wave: b(s.tab_audio_waveform, true),
      colorTab: b(s.color_per_tab, false), confirmBulk: b(s.confirm_bulk_tab_actions, true), split: b(s.split_view_enabled, false), qr: String(s.default_qr_service || ""), cbh: b(s.clipboard_history_enabled, false), cbhMax: Math.max(1, Math.min(200, +s.clipboard_history_max || 20)), bmTree: b(s.sidebar_bookmarks_tree, true) };
    doc.setAttribute("data-touch", b(s.touch_mode, false) ? "1" : "0");
    customTheme(s.custom_theme);
    try { w.dispatchEvent(new Event("spsui")); } catch (e) {}
  }
  /* mark tabs that were not there on the last render ("enter") */
  function enterNew(container, selector, idAttr) {
    var cur = {}, els = container.querySelectorAll(selector);
    [].forEach.call(els, function (e) { var id = e.getAttribute(idAttr); cur[id] = 1; if (!known[id] && Object.keys(known).length) e.classList.add("enter"); });
    known = cur;
  }
  /* keep a ghost of a removed tab so it can play its close animation */
  function leaveGhosts(container, selector, idAttr, prevHtmlEls) {
    if (doc.getAttribute("data-a-tab-close") !== "1") return;
    prevHtmlEls.forEach(function (old) {
      if (container.querySelector(selector + "[" + idAttr + '="' + old.getAttribute(idAttr) + '"]')) return;
      var g = old.cloneNode(true); g.classList.remove("act", "enter"); g.classList.add("leave");
      g.addEventListener("animationend", function () { g.remove(); });
      container.insertBefore(g, container.querySelector("#newtab"));
    });
  }
  function ripple(root) {
    (root || document).addEventListener("pointerdown", function (e) {
      if (!rippleOn || e.button !== 0) return;
      var t = e.target.closest && e.target.closest(".btn-i,button.primary,button.ghost,.it,.tab,.row,.nav-i,.btn");
      if (!t) return;
      var r = t.getBoundingClientRect(), d = Math.max(r.width, r.height) * 2;
      t.classList.add("ripple-host");
      var s = document.createElement("span"); s.className = "rip";
      s.style.cssText = "width:" + d + "px;height:" + d + "px;left:" + (e.clientX - r.left - d / 2) + "px;top:" + (e.clientY - r.top - d / 2) + "px";
      t.appendChild(s); setTimeout(function () { s.remove(); }, 700 / (parseFloat(getComputedStyle(doc).getPropertyValue("--as")) || 1));
    }, true);
  }
  w.SPSAnim = { apply: apply, enterNew: enterNew, leaveGhosts: leaveGhosts, ripple: ripple };
  ripple(document);
  // initial settings (in the design preview there is no bridge: defaults apply)
  apply({});
  if (w.sps && w.sps.send) {
    w.sps.send(w.SPS_SETTINGS_CMD || "getSettings").then(function (s) { if (s) apply(s); }).catch(function () {});
    var prev = w.sps.handlers && w.sps.handlers.settings;
    w.sps.on("settings", function (s) { apply(s); if (prev) prev(s); });
  }
})(window);
