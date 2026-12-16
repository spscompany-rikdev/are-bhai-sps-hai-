/* SPS page guard.  Runs in EVERY frame at document start (before any page script), injected by the render process (cpp/app.cc).
   The browser process replaces the placeholder in the last line with the user settings (JSON).  Everything here is wrapped so that a failing shim can never
   break a page.  Settings that only exist as shims: fingerprinting protection, web-API blocks, page looks (dark filter, night shift, dyslexia font ...),
   mouse gestures, cookie-banner auto-dismiss.  Tested in headless Chromium (tests/guard.test.js). */
(function (cfg) {
  "use strict";
  if (window.__spsGuard) return;
  try { Object.defineProperty(window, "__spsGuard", { value: 1, enumerable: false }); } catch (e) { return; }
  var host = ""; try { host = location.hostname.toLowerCase(); } catch (e) {}
  var top = false; try { top = window.top === window; } catch (e) { top = false; }
  var fp = !!cfg.block_fingerprinting;
  function on(k) { return !!cfg[k]; }
  function safe(fn) { try { fn(); } catch (e) {} }
  /* Scareware blocker: fake "your computer is infected, call support" pages.  Needs two scam phrases AND a pressure trick
     (full screen, an alert loop, or a bare page with a phone number); then a warning covers the page and full screen is left. */
  if (top && on("block_scareware")) safe(function () {
    var PH = [/your (computer|pc|device|system|browser) (is|has been|may be|might be) (infected|locked|compromised|at risk|damaged)/i, /(virus|trojan|spyware|malware)s? (was |were |has been |have been )?(detected|found)/i,
      /call (microsoft|apple|windows|google|tech|technical)?\s?(support|helpline|technician|hotline)/i, /windows (defender|security) (alert|warning)/i, /do not (close|restart|shut ?down|turn off)/i,
      /(your|all) (files|data|account|bank|passwords?) (has|have|is|are) been (blocked|suspended|encrypted|stolen|compromised)/i, /(toll[- ]?free|helpline)[^a-z]{0,12}[+\d(]/i];
    var alerts = 0, done = false;
    ["alert", "confirm", "prompt"].forEach(function (n) {
      var o = window[n]; if (typeof o !== "function") return;
      window[n] = function () { alerts++; if (alerts > 2) return n === "confirm" ? false : null; return o.apply(window, arguments); };
      nativeLike(window[n], n);
    });
    function block() {
      done = true;
      safe(function () { if (document.fullscreenElement && document.exitFullscreen) document.exitFullscreen(); });
      var d = document.createElement("div");
      d.setAttribute("style", "all:initial;position:fixed;inset:0;z-index:2147483647;background:#1b1c20;color:#fff;font:16px system-ui,sans-serif;display:flex;align-items:center;justify-content:center;text-align:center;padding:24px");
      d.innerHTML = '<div style="max-width:560px"><div style="font-size:44px">&#9888;</div><h1 style="all:unset;display:block;font:700 26px system-ui;margin:10px 0">This page looks like a scam</h1><p style="margin:0 0 18px;color:#cfd2d8;line-height:1.5">It claims your computer is infected or tells you to call a phone number. Real browsers and companies never do that. Do not call, do not install anything, do not enter passwords.</p><button id="spsl" style="all:unset;cursor:pointer;background:#3f6fd6;color:#fff;padding:12px 22px;border-radius:12px;font-weight:600">Leave this page</button> <button id="spss" style="all:unset;cursor:pointer;color:#9aa0a8;padding:12px 14px;text-decoration:underline">Show it anyway</button></div>';
      (document.documentElement || document).appendChild(d);
      d.querySelector("#spsl").onclick = function () { if (history.length > 1) history.back(); else location.href = "about:blank"; };
      d.querySelector("#spss").onclick = function () { d.remove(); };
    }
    function check() {
      if (done || !document.body) return;
      var t = (document.body.innerText || "").slice(0, 8000), hits = 0;
      PH.forEach(function (r) { if (r.test(t)) hits++; });
      if (hits < 1) return;
      var fs = !!document.fullscreenElement, phone = /(\+?\d[\d\s().-]{8,}\d)/.test(t), bare = t.length < 1800;
      if ((hits >= 2 && (fs || alerts > 2 || (bare && phone))) || (hits >= 1 && fs && alerts > 2)) block();
    }
    var n = 0; var iv = setInterval(function () { check(); if (done || ++n > 24) clearInterval(iv); }, 1500);
    document.addEventListener("fullscreenchange", check);
  });
  function hide(obj, name, value, getter) {      // define a property that cannot be probed easily
    safe(function () {
      var d = { configurable: true, enumerable: true };
      if (getter) d.get = value; else { d.value = value; d.writable = true; }
      Object.defineProperty(obj, name, d);
    });
  }
  function nativeLike(fn, name) { safe(function () { Object.defineProperty(fn, "name", { value: name, configurable: true }); fn.toString = function () { return "function " + name + "() { [native code] }"; }; }); return fn; }
  // deterministic noise: same page + same session = same noise, so sites that compare two reads do not see a difference
  var seed = (function () { var s = 0, str = host + "|" + (cfg.__seed || 1); for (var i = 0; i < str.length; i++) s = (s * 31 + str.charCodeAt(i)) >>> 0; return s || 1; })();
  function rnd() { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; }

  /* ───────── fingerprinting ───────── */
  if ((fp && on("block_fingerprinting_canvas")) || on("randomize_canvas_noise")) safe(function () {
    var CR = window.CanvasRenderingContext2D, HC = window.HTMLCanvasElement;
    var fpOff = seed % 3; function noisy(img) { var d = img.data, n = d.length; for (var i = fpOff; i < n; i += 4 * (97 + ((i >> 5) % 53))) { d[i] = d[i] ^ 1; } return img; }
    if (CR && CR.prototype.getImageData) {
      var gid = CR.prototype.getImageData;
      CR.prototype.getImageData = nativeLike(function () { return noisy(gid.apply(this, arguments)); }, "getImageData");
    }
    function viaCopy(canvas, orig, args) {
      try {
        var w = canvas.width, h = canvas.height; if (!w || !h || w * h > 4e6) return orig.apply(canvas, args);
        var c = document.createElement("canvas"); c.width = w; c.height = h;
        var x = c.getContext("2d"); x.drawImage(canvas, 0, 0);
        var im = gid.call(x, 0, 0, w, h); noisy(im); x.putImageData(im, 0, 0);
        return orig.apply(c, args);
      } catch (e) { return orig.apply(canvas, args); }
    }
    if (HC) {
      var tdu = HC.prototype.toDataURL, tb = HC.prototype.toBlob;
      HC.prototype.toDataURL = nativeLike(function () { return viaCopy(this, tdu, arguments); }, "toDataURL");
      HC.prototype.toBlob = nativeLike(function () { return viaCopy(this, tb, arguments); }, "toBlob");
    }
  });
  if ((fp && on("block_fingerprinting_webgl")) || on("randomize_webgl_vendor")) safe(function () {
    [window.WebGLRenderingContext, window.WebGL2RenderingContext].forEach(function (G) {
      if (!G) return;
      var gp = G.prototype.getParameter;
      G.prototype.getParameter = nativeLike(function (p) {
        if (p === 37445) return "Google Inc. (SPS)";
        if (p === 37446) return "ANGLE (SPS Generic Renderer)";
        return gp.apply(this, arguments);
      }, "getParameter");
      var rp = G.prototype.readPixels;
      G.prototype.readPixels = nativeLike(function () { var r = rp.apply(this, arguments); try { var b = arguments[6]; if (b && b.length) for (var i = 0; i < b.length; i += 211) b[i] ^= 1; } catch (e) {} return r; }, "readPixels");
    });
  });
  if (fp && on("block_fingerprinting_audio")) safe(function () {
    if (window.AudioBuffer) {
      var gc = AudioBuffer.prototype.getChannelData;
      AudioBuffer.prototype.getChannelData = nativeLike(function () { var d = gc.apply(this, arguments); try { for (var i = 0; i < d.length; i += 128) d[i] += (rnd() - 0.5) * 1e-7; } catch (e) {} return d; }, "getChannelData");
    }
    if (window.AnalyserNode) {
      var gf = AnalyserNode.prototype.getFloatFrequencyData;
      AnalyserNode.prototype.getFloatFrequencyData = nativeLike(function (a) { gf.apply(this, arguments); try { for (var i = 0; i < a.length; i += 7) a[i] += (rnd() - 0.5) * 0.1; } catch (e) {} }, "getFloatFrequencyData");
    }
  });
  if (fp && on("block_fingerprinting_fonts")) safe(function () {
    if (window.CanvasRenderingContext2D) {
      var mt = CanvasRenderingContext2D.prototype.measureText;
      CanvasRenderingContext2D.prototype.measureText = nativeLike(function () {
        var m = mt.apply(this, arguments); var w = Math.round(m.width * 2) / 2;
        return new Proxy(m, { get: function (t, k) { if (k === "width") return w; var v = t[k]; return typeof v === "function" ? v.bind(t) : v; } });
      }, "measureText");
    }
    if (document.fonts && document.fonts.check) { var chk = document.fonts.check.bind(document.fonts); document.fonts.check = nativeLike(function (f) { try { return chk(f) || !/@font-face/.test(String(f)); } catch (e) { return true; } }, "check"); }
  });
  if (on("spoof_screen_resolution")) safe(function () {
    var vals = { width: 1920, height: 1080, availWidth: 1920, availHeight: 1040, colorDepth: 24, pixelDepth: 24 };
    Object.keys(vals).forEach(function (k) { hide(Screen.prototype, k, function () { return vals[k]; }, true); });
  });
  if (on("spoof_hardware_concurrency")) { hide(Navigator.prototype, "hardwareConcurrency", function () { return 4; }, true); hide(Navigator.prototype, "deviceMemory", function () { return 8; }, true); }
  if (on("block_navigator_plugins") || cfg.plugins_enabled === false) safe(function () {
    var empty = (function () { var o = {}; Object.defineProperty(o, "length", { value: 0 }); o.item = function () { return null; }; o.namedItem = function () { return null; }; o.refresh = function () {}; return o; })();
    hide(Navigator.prototype, "plugins", function () { return empty; }, true); hide(Navigator.prototype, "mimeTypes", function () { return empty; }, true);
  });
  if (on("block_connection_type")) { hide(Navigator.prototype, "connection", function () { return undefined; }, true); }
  if (on("block_battery_api") || on("block_battery_charging")) { hide(Navigator.prototype, "getBattery", function () { return undefined; }, true); }
  if (fp) safe(function () {
    var rectEps = (rnd() - 0.5) * 1e-4;
    function farbleRect(r) {
      if (!r || typeof r.x !== "number") return r;
      try {
        return new DOMRect(r.x + rectEps, r.y + rectEps, r.width, r.height);
      } catch (e) { return r; }
    }
    if (window.Element && Element.prototype.getBoundingClientRect) {
      var gbcr = Element.prototype.getBoundingClientRect;
      Element.prototype.getBoundingClientRect = nativeLike(function () { return farbleRect(gbcr.apply(this, arguments)); }, "getBoundingClientRect");
    }
    if (navigator.mediaDevices && navigator.mediaDevices.enumerateDevices) {
      var ed = navigator.mediaDevices.enumerateDevices.bind(navigator.mediaDevices);
      navigator.mediaDevices.enumerateDevices = nativeLike(function () {
        return ed().then(function (list) {
          return (list || []).map(function (d, idx) {
            return { deviceId: d.deviceId ? "sps-dev-" + idx : "", groupId: d.groupId ? "sps-grp" : "", kind: d.kind, label: "" };
          });
        });
      }, "enumerateDevices");
    }
  });
  if (on("do_not_track")) safe(function () { hide(Navigator.prototype, "globalPrivacyControl", function () { return true; }, true); });

  /* ───────── web APIs that talk to hardware or leak data ───────── */
  function gone(obj, names) { names.forEach(function (n) { hide(obj, n, function () { return undefined; }, true); }); }
  function undef(names) { names.forEach(function (n) { safe(function () { Object.defineProperty(window, n, { value: undefined, configurable: true, writable: true }); }); }); }
  function rejecting(obj, name) { safe(function () { if (obj && obj[name]) obj[name] = nativeLike(function () { return Promise.reject(new DOMException("Blocked by SPS Browser", "NotAllowedError")); }, name); }); }
  if (on("block_payment_api")) undef(["PaymentRequest", "PaymentResponse"]);
  if (on("block_midi_api")) rejecting(Navigator.prototype, "requestMIDIAccess");
  if (on("block_serial_api")) gone(Navigator.prototype, ["serial"]);
  if (on("block_bluetooth_api")) gone(Navigator.prototype, ["bluetooth"]);
  if (on("block_webusb")) gone(Navigator.prototype, ["usb"]);
  if (on("block_webhid")) gone(Navigator.prototype, ["hid"]);
  if (on("block_vr_ar_api")) gone(Navigator.prototype, ["xr"]);
  if (on("block_idle_detection")) undef(["IdleDetector"]);
  if (on("block_shared_worker")) undef(["SharedWorker"]);
  if (on("block_broadcast_channel")) undef(["BroadcastChannel"]);
  if (on("block_file_system_api")) undef(["showOpenFilePicker", "showSaveFilePicker", "showDirectoryPicker"]);
  if (on("block_ambient_light_sensor")) undef(["AmbientLightSensor"]);
  if (on("block_motion_sensors")) undef(["DeviceMotionEvent", "DeviceOrientationEvent", "Accelerometer", "Gyroscope", "Magnetometer"]);
  if (on("sanitize_clipboard_read")) safe(function () {
    var C = window.Clipboard && Clipboard.prototype; if (!C) return;
    ["read", "readText"].forEach(function (n) { var o = C[n]; if (!o) return; C[n] = nativeLike(function () { if (navigator.userActivation && navigator.userActivation.isActive) return o.apply(this, arguments); return Promise.reject(new DOMException("Clipboard read needs a click", "NotAllowedError")); }, n); });
  });
  if (cfg.fullscreen === false) safe(function () { var rf = Element.prototype.requestFullscreen; Element.prototype.requestFullscreen = nativeLike(function () { return Promise.reject(new TypeError("Full screen is switched off in SPS settings")); }, "requestFullscreen"); });
  if (cfg.js_popups === false) safe(function () {
    var wo = window.open;
    window.open = nativeLike(function () { if (navigator.userActivation && navigator.userActivation.isActive) return wo.apply(this, arguments); return null; }, "open");
  });
  if (on("block_prototype_pollution")) safe(function () { Object.freeze(Object.prototype); });
  if (on("block_topics_api") || on("block_attribution_api") || on("block_fledge")) safe(function () {
    ["browsingTopics"].forEach(function (n) { try { delete Document.prototype[n]; } catch (e) {} });
    ["joinAdInterestGroup", "leaveAdInterestGroup", "runAdAuction", "updateAdInterestGroups", "clearOriginJoinedAdInterestGroups"].forEach(function (n) { try { delete Navigator.prototype[n]; } catch (e) {} });
  });
  if (on("emergency_disable_wasm")) undef(["WebAssembly"]);
  if (on("emergency_disable_webrtc")) undef(["RTCPeerConnection", "webkitRTCPeerConnection", "RTCDataChannel", "RTCSessionDescription"]);
  if (on("block_screen_capture")) safe(function () { if (navigator.mediaDevices) navigator.mediaDevices.getDisplayMedia = nativeLike(function () { return Promise.reject(new DOMException("Screen capture is blocked", "NotAllowedError")); }, "getDisplayMedia"); });
  if (on("block_camera_prompts") || on("block_mic_prompts")) safe(function () {
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) return;
    var gum = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
    navigator.mediaDevices.getUserMedia = nativeLike(function (c) {
      var wantV = c && c.video, wantA = c && c.audio;
      if ((wantV && on("block_camera_prompts")) || (wantA && on("block_mic_prompts"))) return Promise.reject(new DOMException("Blocked by SPS Browser", "NotAllowedError"));
      return gum(c);
    }, "getUserMedia");
  });
  if (on("block_notification_prompts") || cfg.web_notifications === false) safe(function () {
    if (window.Notification) { Notification.requestPermission = nativeLike(function () { return Promise.resolve("denied"); }, "requestPermission"); hide(Notification, "permission", function () { return "denied"; }, true); }
  });
  if (on("block_geolocation_prompts") || on("block_geolocation")) safe(function () {
    if (navigator.geolocation) {
      var deny = function (ok, err) { if (typeof err === "function") setTimeout(function () { err({ code: 1, message: "Blocked by SPS Browser" }); }, 0); };
      navigator.geolocation.getCurrentPosition = nativeLike(deny, "getCurrentPosition"); navigator.geolocation.watchPosition = nativeLike(function (a, b) { deny(a, b); return 0; }, "watchPosition");
    }
  });
  if (cfg.insecure_content === false && location.protocol === "https:") safe(function () { addMeta("Content-Security-Policy", "upgrade-insecure-requests"); });
  if (cfg.dns_prefetch === false) safe(function () { addMeta("x-dns-prefetch-control", "off"); });
  function addMeta(httpEquiv, content) {
    function put() { var h = document.head || document.documentElement; if (!h) return false; var m = document.createElement("meta"); m.httpEquiv = httpEquiv; m.content = content; h.insertBefore(m, h.firstChild); return true; }
    if (!put()) { var t = 0; (function r() { if (!put() && ++t < 40) setTimeout(r, 25); })(); }
  }
  if (on("suppress_tracking_pixels")) safe(function () {
    var d = Object.getOwnPropertyDescriptor(HTMLImageElement.prototype, "src");
    if (!d || !d.set) return;
    var rx = /(\/pixel(\.gif|\.png|\?)|\/beacon|[?&\/]1x1|\/collect\?|\/impression|\/track(ing)?[\/?.]|\/__utm\.gif|\/clear\.gif)/i;
    Object.defineProperty(HTMLImageElement.prototype, "src", { configurable: true, enumerable: true, get: d.get, set: function (v) {
      try { var u = new URL(String(v), location.href); if (u.hostname !== location.hostname && rx.test(u.pathname + u.search)) return; } catch (e) {}
      d.set.call(this, v);
    } });
  });

  /* ───────── page looks and helpers (need the document) ───────── */
  var css = [];
  if (on("page_dark_filter")) css.push("html{filter:invert(1) hue-rotate(180deg)!important;background:#fff}img,video,canvas,picture,svg image,[style*='background-image']{filter:invert(1) hue-rotate(180deg)!important}");
  if (on("page_text_only_mode")) css.push("img,picture,video,canvas,svg,iframe,[style*='background-image']{display:none!important}");
  if (on("high_contrast")) css.push("html,body,*{background:#000!important;color:#ff0!important;border-color:#ff0!important;text-shadow:none!important}a,a *{color:#0ff!important}img,video{filter:contrast(1.2)}");
  if (on("dyslexia_font")) css.push("*{font-family:'OpenDyslexic','Comic Sans MS','Verdana',sans-serif!important;letter-spacing:.06em!important;word-spacing:.16em!important;line-height:1.7!important}");
  if (on("focus_highlight")) css.push(":focus{outline:3px solid #f43!important;outline-offset:2px!important}");
  if (on("reduce_motion")) css.push("*,*::before,*::after{animation-duration:.001ms!important;animation-iteration-count:1!important;transition-duration:.001ms!important;scroll-behavior:auto!important}");
  if (on("large_cursor")) css.push("*{cursor:url(\"data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='40' height='40'><path d='M4 2l0 30 8-8 6 14 6-3-6-13 11 0z' fill='black' stroke='white' stroke-width='2'/></svg>\") 4 2,auto!important}");
  if (cfg.accessibility_font_scale && cfg.accessibility_font_scale !== 1) css.push("html{font-size:" + Math.round(cfg.accessibility_font_scale * 100) + "%!important}");
  if (on("reading_mode") || (on("reader_mode_auto") && top)) css.push("body{max-width:" + (cfg.reading_mode_width || 700) + "px!important;margin:0 auto!important;padding:24px!important;font-family:" + JSON.stringify(cfg.reader_mode_font || "Georgia") + ",serif!important;font-size:" + (cfg.reading_mode_font_size || 18) + "px!important;line-height:1.7!important}aside,nav,footer,header,[class*='sidebar' i],[id*='sidebar' i],[class*='cookie' i],[class*='newsletter' i],[class*='related' i]{display:none!important}");
  if (cfg.custom_css) css.push(String(cfg.custom_css));
  if (cfg.custom_css_per_site && cfg.custom_css_per_site[host]) css.push(String(cfg.custom_css_per_site[host]));
  if (cfg.__site_css) css.push(String(cfg.__site_css));          // per-site rules + extension CSS computed by the browser process
  function addCss(text, id) {
    function put() { var h = document.head || document.documentElement; if (!h) return false; var s = document.createElement("style"); s.id = id; s.textContent = text; h.appendChild(s); return true; }
    if (!put()) { var t = 0; (function r() { if (!put() && ++t < 60) setTimeout(r, 20); })(); }
  }
  if (css.length) addCss(css.join("\n"), "sps-guard-css");
  function whenBody(fn) { if (document.body) fn(); else document.addEventListener("DOMContentLoaded", fn, { once: true }); }
  if (on("night_shift_enabled") && top) whenBody(function () {
    var a = Math.max(0, Math.min(100, +cfg.night_shift_intensity || 50)) / 100 * 0.45, d = document.createElement("div");
    d.id = "sps-night"; d.style.cssText = "position:fixed;inset:0;pointer-events:none;z-index:2147483647;background:rgba(255,140,40," + a + ");mix-blend-mode:multiply";
    document.documentElement.appendChild(d);
  });
  if (on("scroll_to_top_btn") && top) whenBody(function () {
    var b = document.createElement("button"); b.id = "sps-top"; b.textContent = "↑"; b.title = "Back to top";
    b.style.cssText = "all:initial;position:fixed;right:18px;bottom:22px;width:40px;height:40px;border-radius:20px;background:#1a73e8;color:#fff;font:700 20px sans-serif;text-align:center;line-height:40px;cursor:pointer;z-index:2147483646;box-shadow:0 2px 8px rgba(0,0,0,.35);opacity:0;transition:opacity .2s;pointer-events:none";
    b.onclick = function () { window.scrollTo({ top: 0, behavior: "smooth" }); };
    document.documentElement.appendChild(b);
    var vis = false; addEventListener("scroll", function () { var v = (window.scrollY || document.documentElement.scrollTop) > 700; if (v !== vis) { vis = v; b.style.opacity = v ? "1" : "0"; b.style.pointerEvents = v ? "auto" : "none"; } }, { passive: true });
  });
  if (on("preload_hover_links")) safe(function () {
    var done = {}, timer = 0;
    document.addEventListener("mouseover", function (e) {
      var a = e.target && e.target.closest && e.target.closest("a[href]"); if (!a) return;
      clearTimeout(timer); timer = setTimeout(function () {
        var h = a.href; if (!/^https?:/.test(h) || done[h] || a.origin !== location.origin) return; done[h] = 1;
        var l = document.createElement("link"); l.rel = "prefetch"; l.href = h; document.head && document.head.appendChild(l);
      }, 150);
    }, { passive: true });
  });
  if (on("cookie_banner_autodismiss") && top) safe(function () {
    var sels = ["#onetrust-accept-btn-handler", "#accept-recommended-btn-handler", ".fc-cta-consent", "button#didomi-notice-agree-button", "#CybotCookiebotDialogBodyLevelButtonLevelOptinAllowAll", "#cookie-accept", ".cookie-accept", "button[data-testid='cookie-accept']", "button[aria-label='Accept all']", "button[aria-label='Accept cookies']", ".cc-allow", ".cc-accept", "#truste-consent-button", ".js-accept-cookies", "#accept-all-cookies", "button.accept-cookies", "[data-cookiebanner='accept_button']", ".qc-cmp2-summary-buttons button[mode='primary']", "#sp-cc-accept"];
    var tries = 0, clicked = false;
    (function scan() {
      if (clicked || ++tries > 25) return;
      for (var i = 0; i < sels.length; i++) { var b = document.querySelector(sels[i]); if (b && b.offsetParent !== null) { clicked = true; b.click(); return; } }
      setTimeout(scan, 400);
    })();
  });
  if (on("mouse_gesture") && top) safe(function () {
    var sx = 0, sy = 0, down = false, moved = false;
    function cmd(n) { try { if (window.__spsCmd) window.__spsCmd(n); } catch (e) {} }
    addEventListener("mousedown", function (e) { if (e.button === 2) { down = true; moved = false; sx = e.clientX; sy = e.clientY; } }, true);
    addEventListener("mousemove", function (e) { if (down && (Math.abs(e.clientX - sx) > 12 || Math.abs(e.clientY - sy) > 12)) moved = true; }, true);
    addEventListener("mouseup", function (e) {
      if (e.button !== 2 || !down) return; down = false;
      var dx = e.clientX - sx, dy = e.clientY - sy; if (!moved) return;
      if (Math.abs(dx) > Math.abs(dy) * 1.5 && Math.abs(dx) > 60) cmd(dx < 0 ? "back" : "forward");
      else if (Math.abs(dy) > Math.abs(dx) * 1.5 && Math.abs(dy) > 60) { if (dy < 0) window.scrollTo({ top: 0, behavior: "smooth" }); else cmd("newtab"); }
      else moved = false;
    }, true);
    addEventListener("contextmenu", function (e) { if (moved) { e.preventDefault(); moved = false; } }, true);
  });

  /* ───────── page-level features (v2): locale spoof, CSP meta, dark sites, viewers, readers, tools ───────── */
  function ready(fn) { if (document.readyState !== "loading") fn(); else document.addEventListener("DOMContentLoaded", fn, { once: true }); }
  function spsStyle(t) { addCss(t, "sps-x" + (spsStyle.n = (spsStyle.n || 0) + 1)); }
  if (on("spoof_timezone")) safe(function () {
    var tz = (cfg.timezone && String(cfg.timezone)) || "UTC";
    try { new Intl.DateTimeFormat("en", { timeZone: tz }); } catch (e) { tz = "UTC"; }
    var RO = Intl.DateTimeFormat.prototype.resolvedOptions;
    Intl.DateTimeFormat.prototype.resolvedOptions = nativeLike(function () { var o = RO.call(this); o.timeZone = tz; return o; }, "resolvedOptions");
    Date.prototype.getTimezoneOffset = nativeLike(function () {
      var t = this.getTime(); if (isNaN(t)) return NaN;
      var f = new Intl.DateTimeFormat("en-US", { timeZone: tz, hourCycle: "h23", year: "numeric", month: "numeric", day: "numeric", hour: "numeric", minute: "numeric", second: "numeric" }).formatToParts(new Date(t)), v = {};
      f.forEach(function (x) { v[x.type] = +x.value; });
      return Math.round((t - Date.UTC(v.year, v.month - 1, v.day, v.hour, v.minute, v.second)) / 60000);
    }, "getTimezoneOffset");
  });
  if (on("spoof_language")) safe(function () {
    hide(Navigator.prototype, "language", function () { return "en-US"; }, true);
    hide(Navigator.prototype, "languages", function () { return Object.freeze(["en-US", "en"]); }, true);
  });
  if (on("csp_header_injection") || on("strict_csp_injection")) safe(function () {
    var m = document.createElement("meta"); m.httpEquiv = "Content-Security-Policy";
    m.content = on("strict_csp_injection") ? "object-src 'none'; base-uri 'self'; form-action 'self' https:" : "object-src 'none'; base-uri 'self'";
    var put = function () { var h = document.head || document.documentElement; if (h && !m.parentNode) h.insertBefore(m, h.firstChild); return !!m.parentNode; };
    if (!put()) new MutationObserver(function (_, o) { if (put()) o.disconnect(); }).observe(document, { childList: true, subtree: true });
  });
  if (on("block_cryptomining") || on("block_social_trackers")) safe(function () {
    var MINER = /(coinhive|coin-hive|cryptoloot|crypto-loot|webminepool|jsecoin|minero\.cc|authedmine|coinimp|monerominer|deepminer)/i;
    var SOCIAL = /(connect\.facebook\.net|platform\.twitter\.com|platform\.linkedin\.com|assets\.pinterest\.com\/js|apis\.google\.com\/js\/plusone|widgets\.tumblr|licdn\.com\/li\.lms-analytics|analytics\.tiktok\.com|snap\.licdn|static\.ads-twitter\.com)/i;
    function bad(u) { u = String(u || ""); if (on("block_cryptomining") && MINER.test(u)) return true; if (on("block_social_trackers") && SOCIAL.test(u) && !SOCIAL.test(location.href)) return true; return false; }
    function scan(n) { if (n.nodeType !== 1) return; var t = n.tagName; if ((t === "SCRIPT" || t === "IFRAME" || t === "IMG") && bad(n.src)) { n.type = "javascript/blocked"; n.removeAttribute("src"); n.remove(); } if (n.querySelectorAll) [].forEach.call(n.querySelectorAll("script[src],iframe[src]"), scan); }
    new MutationObserver(function (ms) { ms.forEach(function (m) { [].forEach.call(m.addedNodes, scan); }); }).observe(document, { childList: true, subtree: true });
    if (on("block_cryptomining") && window.Worker) { var W = window.Worker; window.Worker = nativeLike(function (u, o) { if (bad(u)) throw new DOMException("Blocked by SPS", "SecurityError"); return new W(u, o); }, "Worker"); window.Worker.prototype = W.prototype; }
  });
  if (on("block_data_uri_navigation")) safe(function () {
    addEventListener("click", function (e) { var a = e.target && e.target.closest && e.target.closest("a[href]"); if (a && /^\s*data:/i.test(a.getAttribute("href")) && (a.target === "_blank" || top)) { e.preventDefault(); e.stopPropagation(); } }, true);
  });
  if (on("smooth_scroll")) spsStyle("html{scroll-behavior:smooth}");
  if (on("auto_dark_mode_sites") && top) safe(function () {
    ready(function () {
      if (!matchMedia("(prefers-color-scheme: dark)").matches) return;
      var cs = getComputedStyle(document.documentElement).colorScheme || ""; if (/dark/.test(cs)) return;
      var bg = getComputedStyle(document.body || document.documentElement).backgroundColor, m = bg.match(/\d+/g) || [255, 255, 255], lum = (+m[0] * 299 + +m[1] * 587 + +m[2] * 114) / 1000;
      if (m.length > 3 && +bg.split(",")[3] === 0) lum = 255; if (lum < 110) return;
      spsStyle("html{filter:invert(1) hue-rotate(180deg)!important;background:#fff}img,video,picture,canvas,svg image,[style*=background-image]{filter:invert(1) hue-rotate(180deg)!important}");
    });
  });
  if (on("word_highlight") && top) safe(function () {
    if (!window.CSS || !CSS.highlights || typeof Highlight === "undefined") return;
    spsStyle("::highlight(sps-word){background:#ffe066;color:#000}");
    document.addEventListener("dblclick", function () {
      var w = String(getSelection()).trim(); CSS.highlights.delete("sps-word"); if (!w || w.length < 2 || /\s/.test(w)) return;
      var h = new Highlight(), tw = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT), n, lw = w.toLowerCase(), c = 0;
      while ((n = tw.nextNode()) && c < 500) { var t = n.nodeValue.toLowerCase(), i = -1; while ((i = t.indexOf(lw, i + 1)) >= 0 && c < 500) { var r = new Range(); r.setStart(n, i); r.setEnd(n, i + w.length); h.add(r); c++; } }
      CSS.highlights.set("sps-word", h);
    });
    document.addEventListener("click", function () { if (!String(getSelection())) CSS.highlights.delete("sps-word"); });
  });
  if (on("auto_refresh_enabled") && top) safe(function () {
    var sec = Math.max(5, +cfg.auto_refresh_interval || 60);
    setTimeout(function tick() { var ae = document.activeElement; if (document.hidden || (ae && /^(INPUT|TEXTAREA)$/.test(ae.tagName) && ae.value)) return setTimeout(tick, 5000); location.reload(); }, sec * 1000);
  });
  if ((on("json_viewer") || on("csv_viewer") || on("markdown_viewer")) && top) safe(function () {
    ready(function () {
      var ct = (document.contentType || "").toLowerCase(), pre = document.body && document.body.children.length <= 2 && document.body.firstElementChild && document.body.firstElementChild.tagName === "PRE" ? document.body.firstElementChild : null;
      if (!pre) return; var txt = pre.textContent, esc = function (x) { return String(x).replace(/[&<>"]/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]; }); };
      var base = "body{font:14px/1.5 system-ui,sans-serif;margin:0;padding:18px;background:Canvas;color:CanvasText}table{border-collapse:collapse}td,th{border:1px solid #8884;padding:4px 8px;text-align:left}th{background:#8882}";
      if (on("json_viewer") && /json/.test(ct)) {
        var o; try { o = JSON.parse(txt); } catch (e) { return; }
        var tree = function (v, k) { if (v && typeof v === "object") { var ks = Object.keys(v); return "<details open><summary>" + (k !== undefined ? "<b>" + esc(k) + "</b>: " : "") + (Array.isArray(v) ? "[" + ks.length + "]" : "{" + ks.length + "}") + "</summary><div style='margin-left:18px'>" + ks.map(function (x) { return tree(v[x], x); }).join("") + "</div></details>"; } return "<div>" + (k !== undefined ? "<b>" + esc(k) + "</b>: " : "") + "<span style='color:" + (typeof v === "string" ? "#2a9d4b" : typeof v === "number" ? "#d27a00" : "#7a5af8") + "'>" + esc(JSON.stringify(v)) + "</span></div>"; };
        document.body.innerHTML = "<style>" + base + "</style>" + tree(o); document.body.style.fontFamily = "ui-monospace,monospace";
      } else if (on("csv_viewer") && /csv/.test(ct)) {
        var rows = [], row = [], cell = "", q = false; for (var i = 0; i < txt.length; i++) { var c = txt[i]; if (q) { if (c === '"' && txt[i + 1] === '"') { cell += '"'; i++; } else if (c === '"') q = false; else cell += c; } else if (c === '"') q = true; else if (c === ",") { row.push(cell); cell = ""; } else if (c === "\n") { row.push(cell.replace(/\r$/, "")); rows.push(row); row = []; cell = ""; } else cell += c; }
        if (cell || row.length) { row.push(cell); rows.push(row); }
        document.body.innerHTML = "<style>" + base + "</style><table>" + rows.map(function (r, n) { return "<tr>" + r.map(function (x) { return (n ? "<td>" : "<th>") + esc(x); }).join("") + "</tr>"; }).join("") + "</table>";
      } else if (on("markdown_viewer") && /markdown/.test(ct)) {
        var inl = function (l) { return esc(l).replace(/`([^`]+)`/g, "<code>$1</code>").replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>").replace(/\*([^*]+)\*/g, "<i>$1</i>").replace(/\[([^\]]+)\]\((https?:[^)\s]+)\)/g, '<a href="$2">$1</a>'); };
        var out = "", inCode = false, list = false; txt.split("\n").forEach(function (l) {
          if (/^```/.test(l)) { out += inCode ? "</pre>" : "<pre>"; inCode = !inCode; return; } if (inCode) { out += esc(l) + "\n"; return; }
          var h = l.match(/^(#{1,6})\s+(.*)/), li = l.match(/^\s*[-*]\s+(.*)/);
          if (li) { if (!list) { out += "<ul>"; list = true; } out += "<li>" + inl(li[1]) + "</li>"; return; } if (list) { out += "</ul>"; list = false; }
          out += h ? "<h" + h[1].length + ">" + inl(h[2]) + "</h" + h[1].length + ">" : l.trim() ? "<p>" + inl(l) + "</p>" : "";
        });
        document.body.innerHTML = "<style>" + base + "main{max-width:760px;margin:auto}pre{background:#8882;padding:10px;overflow:auto}</style><main>" + out + (list ? "</ul>" : "") + "</main>";
      }
    });
  });
  if (on("color_picker_tool") && top) safe(function () {
    addEventListener("keydown", function (e) { if (e.altKey && e.shiftKey && e.code === "KeyC" && window.EyeDropper) { e.preventDefault(); new EyeDropper().open().then(function (r) { try { navigator.clipboard.writeText(r.sRGBHex); } catch (x) {} }).catch(function () {}); } }, true);
  });
  if (on("text_to_speech") && top) safe(function () {
    var rate = Math.min(3, Math.max(0.3, +cfg.tts_rate || 1)), speak = function () { var s = window.speechSynthesis; if (!s) return; if (s.speaking) { s.cancel(); return; } var t = String(getSelection()) || (document.body && document.body.innerText.slice(0, 20000)); if (!t) return; var u = new SpeechSynthesisUtterance(t); u.rate = rate; s.speak(u); };
    addEventListener("keydown", function (e) { if (e.altKey && e.shiftKey && e.code === "KeyS") { e.preventDefault(); speak(); } }, true);
    if (on("text_to_speech_auto")) ready(function () { setTimeout(speak, 800); });
  });
  if (on("speed_reader_enabled") && top) safe(function () {
    var wpm = Math.min(1500, Math.max(100, +cfg.speed_reader_wpm || 300));
    addEventListener("keydown", function (e) {
      if (!(e.altKey && e.shiftKey && e.code === "KeyR")) return; e.preventDefault();
      var old = document.getElementById("sps-rsvp"); if (old) { old.remove(); return; }
      var words = String(getSelection() || document.body.innerText).split(/\s+/).filter(Boolean); if (!words.length) return;
      var d = document.createElement("div"); d.id = "sps-rsvp"; d.style.cssText = "position:fixed;inset:0;z-index:2147483647;background:#111;color:#fff;display:flex;align-items:center;justify-content:center;font:700 min(9vw,72px) system-ui";
      d.innerHTML = "<span></span>"; document.documentElement.appendChild(d); var i = 0, sp = d.firstChild;
      (function next() { if (!d.isConnected) return; if (i >= words.length) { setTimeout(function () { d.remove(); }, 800); return; } sp.textContent = words[i++]; setTimeout(next, 60000 / wpm * (/[.!?]$/.test(words[i - 1]) ? 2 : 1)); })();
      d.onclick = function () { d.remove(); };
    }, true);
  });
  if (on("keyboard_nav_hints") && top) safe(function () {
    addEventListener("keydown", function (e) {
      if (!(e.altKey && e.code === "KeyF" && !e.shiftKey)) return; e.preventDefault();
      var old = document.getElementById("sps-hints"); if (old) { old.remove(); return; }
      var box = document.createElement("div"); box.id = "sps-hints"; var map = {}, n = 0, L = "asdfghjklqwertyuiopzxcvbnm";
      [].slice.call(document.querySelectorAll("a[href],button,input,select,textarea,[role=button]")).forEach(function (el) {
        var r = el.getBoundingClientRect(); if (r.width < 4 || r.bottom < 0 || r.top > innerHeight || n >= 600) return;
        var k = n < 26 ? L[n] : L[(n / 26 | 0) - 1] + L[n % 26]; n++; map[k] = el;
        var h = document.createElement("span"); h.textContent = k.toUpperCase(); h.style.cssText = "position:fixed;z-index:2147483647;left:" + Math.max(0, r.left) + "px;top:" + Math.max(0, r.top) + "px;background:#ffd84d;color:#000;font:700 11px monospace;padding:1px 3px;border-radius:3px;border:1px solid #a80"; box.appendChild(h);
      });
      document.documentElement.appendChild(box); var buf = "";
      function key(ev) { ev.preventDefault(); ev.stopPropagation(); if (ev.key === "Escape") return end(); if (ev.key.length !== 1) return; buf += ev.key.toLowerCase(); if (map[buf]) { var t = map[buf]; end(); t.focus && t.focus(); t.click && t.click(); } else if (!Object.keys(map).some(function (x) { return x.indexOf(buf) === 0; })) end(); }
      function end() { removeEventListener("keydown", key, true); box.remove(); }
      addEventListener("keydown", key, true);
    }, true);
  });
  if (on("link_preview") && top) safe(function () {
    var card, timer; addEventListener("mouseover", function (e) {
      var a = e.target && e.target.closest && e.target.closest("a[href]"); clearTimeout(timer); if (card) { card.remove(); card = null; } if (!a || !/^https?:/.test(a.href)) return;
      timer = setTimeout(function () { var r = a.getBoundingClientRect(); card = document.createElement("div"); card.style.cssText = "position:fixed;z-index:2147483647;max-width:340px;padding:8px 10px;border-radius:8px;background:#222;color:#fff;font:12px/1.4 system-ui;box-shadow:0 4px 18px #0006;left:" + Math.min(r.left, innerWidth - 350) + "px;top:" + Math.min(r.bottom + 6, innerHeight - 60) + "px;pointer-events:none"; var u = new URL(a.href); card.innerHTML = "<b></b><div style='opacity:.7;word-break:break-all'></div>"; card.firstChild.textContent = (a.title || a.textContent || u.hostname).trim().slice(0, 100); card.lastChild.textContent = u.hostname + u.pathname.slice(0, 60); document.documentElement.appendChild(card); }, 700);
    }, { passive: true });
  });

  /* ───────── security and media settings (batch: settings that act inside the page) ───────── */
  function userActive() { try { return !!(navigator.userActivation && navigator.userActivation.hasBeenActive); } catch (e) { return false; } }
  if (on("block_autoplay_video") || on("block_autoplay_audio")) safe(function () {
    var M = window.HTMLMediaElement && HTMLMediaElement.prototype; if (!M || !M.play) return;
    function blocked(el) { return (el.tagName === "VIDEO" ? on("block_autoplay_video") : on("block_autoplay_audio")) && !userActive(); }
    var play = M.play;
    M.play = nativeLike(function () { if (blocked(this)) return Promise.reject(new DOMException("Autoplay blocked by SPS Browser", "NotAllowedError")); return play.apply(this, arguments); }, "play");
    addEventListener("play", function (e) { var m = e.target; if (m && m.pause && blocked(m)) { try { m.pause(); m.currentTime = 0; } catch (x) {} } }, true);
  });
  if (on("block_iframe_sandbox_escape")) safe(function () {
    // a script may not weaken the sandbox of a frame that already has one: removing it, or adding the tokens that let the framed page escape
    var BAD = /allow-same-origin|allow-top-navigation|allow-popups-to-escape-sandbox|allow-modals|allow-downloads/i;
    var set = Element.prototype.setAttribute, rem = Element.prototype.removeAttribute;
    Element.prototype.setAttribute = nativeLike(function (n, v) {
      if (this.tagName === "IFRAME" && String(n).toLowerCase() === "sandbox" && this.hasAttribute("sandbox")) {
        var kept = String(v).split(/\s+/).filter(function (t) { return t && !BAD.test(t); }).join(" ");
        return set.call(this, n, kept);
      }
      return set.apply(this, arguments);
    }, "setAttribute");
    Element.prototype.removeAttribute = nativeLike(function (n) { if (this.tagName === "IFRAME" && String(n).toLowerCase() === "sandbox") return; return rem.apply(this, arguments); }, "removeAttribute");
    var d = Object.getOwnPropertyDescriptor(HTMLIFrameElement.prototype, "sandbox");
    if (d && d.get) Object.defineProperty(HTMLIFrameElement.prototype, "sandbox", { configurable: true, enumerable: true, get: function () {
      var list = d.get.call(this); if (!list || list.__spsWrapped) return list;
      var add = list.add && list.add.bind(list); try { list.add = function () { var a = [].slice.call(arguments).filter(function (t) { return !BAD.test(t); }); return a.length && add ? add.apply(null, a) : undefined; }; list.remove = function () {}; list.toggle = function () { return list.contains(arguments[0]); }; Object.defineProperty(list, "__spsWrapped", { value: 1 }); } catch (e) {}
      return list;
    } });
  });
  if (on("content_security_audit") && top) safe(function () {
    var sent = {};
    document.addEventListener("securitypolicyviolation", function (e) {
      var k = String(e.effectiveDirective || e.violatedDirective || "csp").toLowerCase().replace(/[^a-z\-]/g, "").slice(0, 40); if (sent[k] > 20) return; sent[k] = (sent[k] || 0) + 1;
      var what = "csp:" + k + (e.blockedURI ? ":" + String(e.blockedURI).replace(/[^A-Za-z0-9.\/\-_:]/g, "").slice(0, 60) : ""); try { if (window.__spsCmd) window.__spsCmd(what); } catch (x) {}
    }, true);
  });
  if (cfg.middle_click_new_tab === false) safe(function () {
    addEventListener("auxclick", function (e) { if (e.button === 1 && e.target && e.target.closest && e.target.closest("a[href]")) { e.preventDefault(); e.stopPropagation(); } }, true);
  });
  if (cfg.overscroll_navigation !== false && top && !on("emergency_disable_js")) safe(function () {
    // two-finger sideways swipe at the edge of a page goes back / forward (the touchpad gesture of other browsers)
    var acc = 0, last = 0, lock = 0;
    function scrollableX(el) { for (; el && el !== document.documentElement; el = el.parentElement) { var cs = getComputedStyle(el); if ((cs.overflowX === "auto" || cs.overflowX === "scroll") && el.scrollWidth > el.clientWidth) return true; } return false; }
    addEventListener("wheel", function (e) {
      if (e.ctrlKey || Math.abs(e.deltaX) < Math.abs(e.deltaY) * 2 || scrollableX(e.target)) { acc = 0; return; }
      var t = Date.now(); if (t - last > 250) acc = 0; last = t; acc += e.deltaX;
      if (t < lock || Math.abs(acc) < 260) return;
      lock = t + 1000; var back = acc < 0; acc = 0; try { if (window.__spsCmd) window.__spsCmd(back ? "back" : "forward"); } catch (x) {}
    }, { passive: true });
  });

  // ---- saved form entries: remember what is typed into ordinary forms (browser decides what is kept) and suggest it again (form_autofill / save_form_data) ----
  if (top || true) safe(function () {
    var SENS = /pass|pwd|pin|otp|cvv|cvc|card|cc-|ssn|secret|token|captcha|code|security|iban|account|csrf|nonce/;
    function key(el) { var k = String(el.getAttribute("autocomplete") || el.name || el.id || "").toLowerCase().replace(/[^a-z0-9_.\-]/g, "").slice(0, 40); return k === "off" || k === "on" ? String(el.name || el.id || "").toLowerCase().replace(/[^a-z0-9_.\-]/g, "").slice(0, 40) : k; }
    function ok(el) { var t = (el.type || "text").toLowerCase(); return ["text", "email", "tel", "search", "url"].indexOf(t) >= 0 && el.autocomplete !== "off" && !el.readOnly && !el.disabled; }
    if (cfg.save_form_data !== false) document.addEventListener("submit", function (e) {
      try {
        var f = e.target; if (!f || !f.querySelectorAll || f.querySelector("input[type=password]")) return;
        var rows = [], seen = {};
        [].forEach.call(f.querySelectorAll("input"), function (el) { var k = key(el); if (!k || seen[k] || !ok(el) || SENS.test(k) || !el.value || el.value.length > 200) return; seen[k] = 1; rows.push([k, el.value]); });
        if (rows.length && window.__spsCmd) window.__spsCmd("form:" + JSON.stringify({ f: rows.slice(0, 24) }));
      } catch (x) {}
    }, true);
    var F = cfg.__forms;
    if (F && cfg.form_autofill !== false) {
      var made = {};
      var attach = function (el) {
        try {
          if (!el || el.tagName !== "INPUT" || el.list || !ok(el)) return; var k = key(el), v = F[k]; if (!k || !v || !v.length) return;
          var id = "sps-dl-" + k; if (!made[id]) { var dl = document.createElement("datalist"); dl.id = id; v.forEach(function (x) { var o = document.createElement("option"); o.value = String(x); dl.appendChild(o); }); (document.body || document.documentElement).appendChild(dl); made[id] = 1; }
          el.setAttribute("list", id);
        } catch (x) {}
      };
      document.addEventListener("focusin", function (e) { attach(e.target); }, true);
    }
  });
  // ---- password generator chip on "new password" fields (website_password_gen) ----
  if (cfg.website_password_gen !== false && top) safe(function () {
    var chip = null;
    function gen() {
      var set = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*-_=+", out = "", b = new Uint8Array(1), lim = 256 - (256 % set.length);
      while (out.length < 20) { crypto.getRandomValues(b); if (b[0] < lim) out += set[b[0] % set.length]; }
      return /[a-z]/.test(out) && /[A-Z]/.test(out) && /\d/.test(out) && /[^A-Za-z0-9]/.test(out) ? out : gen();
    }
    function isNew(el) {
      if (!el || el.tagName !== "INPUT" || el.type !== "password" || el.readOnly || el.disabled) return false;
      if (/new-password/.test(el.autocomplete || "")) return true;
      var f = el.form; return !!f && f.querySelectorAll("input[type=password]").length >= 2 && !/current-password/.test(el.autocomplete || "");
    }
    function hide() { if (chip) { chip.remove(); chip = null; } }
    document.addEventListener("focusin", function (e) {
      var el = e.target; hide(); if (!isNew(el)) return;
      var r = el.getBoundingClientRect();
      chip = document.createElement("button"); chip.type = "button"; chip.textContent = "Use a strong password";
      chip.style.cssText = "position:fixed;z-index:2147483647;left:" + Math.max(4, r.left) + "px;top:" + (r.bottom + 4) + "px;padding:6px 10px;border-radius:8px;border:1px solid #bbb;background:#fff;color:#111;font:13px system-ui,sans-serif;box-shadow:0 2px 8px rgba(0,0,0,.2);cursor:pointer";
      chip.addEventListener("mousedown", function (ev) {
        ev.preventDefault(); var p = gen(), f = el.form, set = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").set;
        [].forEach.call(f ? f.querySelectorAll("input[type=password]") : [el], function (x) { set.call(x, p); x.dispatchEvent(new Event("input", { bubbles: true })); x.dispatchEvent(new Event("change", { bubbles: true })); });
        hide();
      });
      document.documentElement.appendChild(chip);
    }, true);
    document.addEventListener("focusout", function () { setTimeout(hide, 150); }, true);
    addEventListener("scroll", hide, true);
  });
  // ---- translation offer: tell the browser which language the page says it is in (auto_translate_offer) ----
  if (cfg.auto_translate_offer !== false && top) safe(function () {
    addEventListener("load", function () {
      setTimeout(function () {
        var l = document.documentElement.getAttribute("lang") || "", m = document.querySelector("meta[http-equiv='content-language' i]");
        if (!l && m) l = m.getAttribute("content") || "";
        l = String(l).replace(/[^A-Za-z\-_]/g, "").slice(0, 12); if (!l) return;
        try { if (window.__spsCmd) window.__spsCmd("lang:" + l + "|" + String(navigator.language || "en").replace(/[^A-Za-z\-_]/g, "").slice(0, 12)); } catch (x) {}
      }, 600);
    });
  });

  // ---- typed-in form text that was not sent: the browser asks before closing such a tab (confirm_on_form_close) ----
  if (top && cfg.confirm_on_form_close !== false) safe(function () {
    var dirty = false;
    function set(v) { if (dirty !== v) { dirty = v; try { if (window.__spsCmd) window.__spsCmd(v ? "dirty:1" : "dirty:0"); } catch (x) {} } }
    document.addEventListener("input", function (e) { var t = e.target; if (t && t.form && t.type !== "password" && t.type !== "search" && (t.value || "").length > 2) set(true); }, true);
    document.addEventListener("submit", function () { set(false); }, true);
    addEventListener("pagehide", function () { set(false); });
  });

  /* ───────── V50 Free Browser Parity Shims ───────── */
  // 1. Tor-style Security Level (safer / safest)
  if (cfg.security_level === "safer" || cfg.security_level === "safest") safe(function () {
    var safest = cfg.security_level === "safest";
    if (window.WebGLRenderingContext) hide(window, "WebGLRenderingContext", undefined, function () { return undefined; });
    if (window.WebGL2RenderingContext) hide(window, "WebGL2RenderingContext", undefined, function () { return undefined; });
    if (navigator.mediaDevices) hide(navigator, "mediaDevices", undefined, function () { return undefined; });
    if (safest) {
      if (window.AudioContext) hide(window, "AudioContext", undefined, function () { return undefined; });
      if (window.webkitAudioContext) hide(window, "webkitAudioContext", undefined, function () { return undefined; });
      if (window.SharedArrayBuffer) hide(window, "SharedArrayBuffer", undefined, function () { return undefined; });
    }
  });

  // 2. Tor/Mullvad-style Window Letterboxing (anti-fingerprinting rounded viewport)
  if (top && on("window_letterboxing")) safe(function () {
    var rw = function (v) { return Math.max(200, Math.floor(v / 100) * 100); };
    var rh = function (v) { return Math.max(200, Math.floor(v / 100) * 100); };
    var iw = rw(window.innerWidth), ih = rh(window.innerHeight);
    hide(window, "innerWidth", function () { return rw(document.documentElement.clientWidth || iw); }, true);
    hide(window, "innerHeight", function () { return rh(document.documentElement.clientHeight || ih); }, true);
    hide(window, "outerWidth", function () { return rw(window.innerWidth); }, true);
    hide(window, "outerHeight", function () { return rh(window.innerHeight); }, true);
    if (window.screen) {
      hide(window.screen, "width", function () { return 1200; }, true);
      hide(window.screen, "height", function () { return 800; }, true);
      hide(window.screen, "availWidth", function () { return 1200; }, true);
      hide(window.screen, "availHeight", function () { return 760; }, true);
    }
    var st = document.createElement("style");
    st.id = "sps-letterbox";
    st.textContent = "html{background:#e9eaee!important}body{max-width:" + iw + "px!important;margin:0 auto!important;box-shadow:0 0 0 1px rgba(0,0,0,.06)}";
    (document.head || document.documentElement).appendChild(st);
  });

  // 3. Brave-style De-AMP & Link Debouncing
  if (top && cfg.de_amp_links !== false) safe(function () {
    document.addEventListener("click", function (e) {
      var a = e.target && e.target.closest ? e.target.closest("a[href]") : null;
      if (!a) return;
      try {
        var u = new URL(a.href);
        var target = null;
        if ((u.hostname === "www.google.com" || u.hostname === "google.com") && u.pathname === "/url") target = u.searchParams.get("q") || u.searchParams.get("url");
        else if (u.hostname === "l.facebook.com" || u.hostname === "lm.facebook.com") target = u.searchParams.get("u");
        else if (u.hostname === "out.reddit.com") target = u.searchParams.get("url");
        else if (u.hostname.indexOf("amp.") === 0 && u.pathname.length > 1) target = u.protocol + "//" + u.hostname.slice(4) + u.pathname + u.search;
        if (target && /^https?:\/\//i.test(target)) a.href = target;
      } catch (err) {}
    }, true);
  });

  // 4. Brave-style Wayback Machine 404 Auto-Prompt
  if (top && cfg.wayback_404_prompt !== false) safe(function () {
    addEventListener("load", function () {
      setTimeout(function () {
        var t = (document.title || "").toLowerCase();
        var b = document.body ? (document.body.innerText || "").slice(0, 600).toLowerCase() : "";
        if ((/\b404\b/.test(t) || /page not found|404 not found|error 404/.test(t)) && (b.length < 3500 || /not found|doesn.?t exist|broken link/.test(b))) {
          if (document.getElementById("sps-wayback-bar")) return;
          var bar = document.createElement("div");
          bar.id = "sps-wayback-bar";
          bar.setAttribute("style", "all:initial;position:fixed;top:14px;right:14px;z-index:2147483647;background:#1e222b;color:#fff;font:13px system-ui,sans-serif;padding:10px 14px;border-radius:12px;box-shadow:0 8px 24px rgba(0,0,0,.3);display:flex;align-items:center;gap:10px");
          bar.innerHTML = '<span>Page missing?</span><a href="https://web.archive.org/web/*/' + encodeURIComponent(location.href) + '" target="_blank" rel="noopener" style="all:unset;cursor:pointer;background:#3f6fd6;color:#fff;padding:5px 10px;border-radius:7px;font-weight:600">Check Wayback Machine</a><button type="button" style="all:unset;cursor:pointer;opacity:.75;padding:2px 6px">✕</button>';
          bar.querySelector("button").onclick = function () { bar.remove(); };
          (document.body || document.documentElement).appendChild(bar);
        }
      }, 900);
    });
  });

  // 5. Opera GX-style Real-Time Web Shaders & RGX Clarity
  if (top && cfg.web_shader_preset && cfg.web_shader_preset !== "none") safe(function () {
    var rules = {
      bluelight: "html{filter:sepia(.32) brightness(.95) saturate(.92)!important}",
      rgx_sharpen: "html{filter:contrast(1.08) saturate(1.06)!important}img,video{image-rendering:-webkit-optimize-contrast}",
      high_contrast: "html{filter:contrast(1.22) brightness(1.02)!important}",
      cinema: "html{filter:contrast(1.07) saturate(1.08)!important}body::after{content:'';position:fixed;inset:0;pointer-events:none;z-index:2147483646;box-shadow:inset 0 0 110px rgba(0,0,0,.42)}",
      crt: "body::after{content:'';position:fixed;inset:0;pointer-events:none;z-index:2147483646;background:repeating-linear-gradient(0deg,rgba(0,0,0,.09) 0px,rgba(0,0,0,.09) 1px,transparent 1px,transparent 3px)}"
    };
    var css = rules[cfg.web_shader_preset];
    if (css) {
      var st = document.createElement("style");
      st.id = "sps-shader-css";
      st.textContent = css;
      (document.head || document.documentElement).appendChild(st);
    }
  });

  // 6. Vivaldi-style Spatial Navigation (Shift + Arrow keys)
  if (top && cfg.spatial_navigation !== false) safe(function () {
    document.addEventListener("keydown", function (e) {
      if (!e.shiftKey || e.ctrlKey || e.altKey || e.metaKey) return;
      var dir = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] }[e.key];
      if (!dir) return;
      var ae = document.activeElement;
      if (ae && /^(INPUT|TEXTAREA|SELECT)$/.test(ae.tagName) && !ae.readOnly) return;
      var cur = (ae && ae !== document.body && ae.getBoundingClientRect) ? ae.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 };
      var cx = cur.left + cur.width / 2, cy = cur.top + cur.height / 2;
      var cand = [].slice.call(document.querySelectorAll("a[href],button,input,select,textarea,[tabindex]:not([tabindex='-1'])"));
      var best = null, bestScore = 1e12;
      cand.forEach(function (el) {
        if (el === ae) return;
        var r = el.getBoundingClientRect();
        if (r.width < 2 || r.height < 2) return;
        var ex = r.left + r.width / 2, ey = r.top + r.height / 2;
        var dx = ex - cx, dy = ey - cy;
        if (dir[0] > 0 && dx <= 4) return;
        if (dir[0] < 0 && dx >= -4) return;
        if (dir[1] > 0 && dy <= 4) return;
        if (dir[1] < 0 && dy >= -4) return;
        var primary = dir[0] !== 0 ? Math.abs(dx) : Math.abs(dy);
        var cross = dir[0] !== 0 ? Math.abs(dy) : Math.abs(dx);
        var score = primary + cross * 2.5;
        if (score < bestScore) { bestScore = score; best = el; }
      });
      if (best) { e.preventDefault(); best.focus({ preventScroll: false }); }
    }, true);
  });

  // 7. DuckDuckGo-style Clean YouTube Player Trigger
  if (top && on("duck_player_youtube") && /(^|\.)youtube\.com$/.test(host)) safe(function () {
    addEventListener("load", function () {
      var m = location.search.match(/[?&]v=([A-Za-z0-9_-]{6,})/);
      if (!m || document.getElementById("sps-duck-player")) return;
      var b = document.createElement("a");
      b.id = "sps-duck-player";
      b.href = "https://www.youtube-nocookie.com/embed/" + m[1] + "?autoplay=1";
      b.textContent = "Open in Clean Player";
      b.setAttribute("style", "all:initial;position:fixed;bottom:18px;right:18px;z-index:2147483647;background:#1e222b;color:#fff;font:600 13px system-ui,sans-serif;padding:9px 14px;border-radius:999px;box-shadow:0 4px 16px rgba(0,0,0,.35);cursor:pointer");
      (document.body || document.documentElement).appendChild(b);
    });
  });

  // 8. Saved Distraction Control (zapped elements) & Page Boosts per domain
  if (top && host) safe(function () {
    addEventListener("DOMContentLoaded", function () {
      try {
        var zapped = JSON.parse(localStorage.getItem("__sps_zap_" + host) || "[]");
        if (Array.isArray(zapped) && zapped.length) {
          var zs = document.createElement("style");
          zs.id = "sps-zap-css";
          zs.textContent = zapped.join(",") + "{display:none!important}";
          (document.head || document.documentElement).appendChild(zs);
        }
      } catch (e) {}
      try {
        var boost = localStorage.getItem("__sps_boost_" + host);
        if (boost) {
          var bs = document.createElement("style");
          bs.id = "sps-boost-css";
          bs.textContent = boost;
          (document.head || document.documentElement).appendChild(bs);
        }
      } catch (e) {}
    });
  });


  /* ───────── V51 Bank-Grade Security Hardening ───────── */
  if (top && cfg.banking_shield !== false) safe(function () {
    var BANK_KW = /(bank|banking|netbanking|paypal|stripe|razorpay|paytm|phonepe|gpay|chase|wellsfargo|citibank|bankofamerica|hsbc|barclays|hdfc|icici|sbi|axisbank|kotak)/i;
    var REAL_BANKS = ["paypal.com","chase.com","bankofamerica.com","wellsfargo.com","citibank.com","stripe.com","razorpay.com","hdfcbank.com","icicibank.com","onlinesbi.sbi","sbi.co.in","axisbank.com","kotak.com","hsbc.com","barclays.co.uk"];
    var isBank = BANK_KW.test(host);

    // 1. IDN Punycode Homograph & Lookalike Phishing Guard
    function lev(a, b) {
      var m = a.length, n = b.length, dp = [], i, j;
      for (i = 0; i <= m; i++) { dp[i] = [i]; }
      for (j = 0; j <= n; j++) { dp[0][j] = j; }
      for (i = 1; i <= m; i++) for (j = 1; j <= n; j++) {
        dp[i][j] = Math.min(dp[i - 1][j] + 1, dp[i][j - 1] + 1, dp[i - 1][j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
      }
      return dp[m][n];
    }
    var parts = host.split(".");
    var reg = parts.length >= 2 ? parts.slice(-2).join(".") : host;
    var looksFake = host.indexOf("xn--") >= 0 && isBank;
    if (!looksFake && reg) {
      for (var bi = 0; bi < REAL_BANKS.length; bi++) {
        var rb = REAL_BANKS[bi];
        if (reg !== rb && !host.endsWith("." + rb) && lev(reg, rb) <= 2) { looksFake = true; break; }
      }
    }
    if (looksFake) {
      addEventListener("DOMContentLoaded", function () {
        if (document.getElementById("sps-bank-phish")) return;
        var d = document.createElement("div"); d.id = "sps-bank-phish";
        d.setAttribute("style", "all:initial;position:fixed;inset:0;z-index:2147483647;background:#7f1d1d;color:#fff;font:15px system-ui,sans-serif;display:flex;align-items:center;justify-content:center;text-align:center;padding:24px");
        d.innerHTML = '<div style="max-width:520px"><h1 style="all:unset;display:block;font:700 24px system-ui;margin-bottom:10px">Possible Banking Lookalike Site</h1><p style="opacity:.9;line-height:1.5">This address (<b>' + host + '</b>) closely mimics a known banking or payment domain or uses deceptive Punycode. Do not enter passwords, OTPs, or card numbers.</p><button id="sbp-back" style="all:unset;cursor:pointer;background:#fff;color:#7f1d1d;padding:10px 18px;border-radius:10px;font-weight:700;margin-right:8px">Go Back Safely</button><button id="sbp-go" style="all:unset;cursor:pointer;opacity:.8;text-decoration:underline;padding:10px">Proceed Anyway</button></div>';
        document.documentElement.appendChild(d);
        d.querySelector("#sbp-back").onclick = function () { if (history.length > 1) history.back(); else location.href = "about:blank"; };
        d.querySelector("#sbp-go").onclick = function () { d.remove(); };
      });
    }

    // 2. Banking Session Hardening: block screen capture & protect sensitive inputs
    if (isBank) {
      if (navigator.mediaDevices && navigator.mediaDevices.getDisplayMedia) {
        navigator.mediaDevices.getDisplayMedia = nativeLike(function () {
          return Promise.reject(new DOMException("Screen capture blocked by SPS Banking Shield", "NotAllowedError"));
        }, "getDisplayMedia");
      }
      // Protect password / card inputs from paste-jacking
      document.addEventListener("paste", function (e) {
        var el = e.target;
        if (el && el.tagName === "INPUT" && (el.type === "password" || /card|cvv|otp|pin/i.test((el.name || "") + (el.id || "")))) {
          e.stopPropagation();
        }
      }, true);
      // Show unobtrusive Bank-Safe Active badge
      addEventListener("load", function () {
        if (document.getElementById("sps-bank-badge")) return;
        var b = document.createElement("div"); b.id = "sps-bank-badge";
        b.textContent = "Bank-Safe Active";
        b.setAttribute("style", "all:initial;position:fixed;bottom:14px;left:14px;z-index:2147483646;background:#14532d;color:#dcfce7;font:600 11.5px system-ui,sans-serif;padding:5px 11px;border-radius:999px;box-shadow:0 4px 12px rgba(0,0,0,.25);pointer-events:none;opacity:.92");
        (document.body || document.documentElement).appendChild(b);
        setTimeout(function () { if (b.parentNode) b.style.opacity = "0.35"; }, 4500);
      });
    }
  });

})(__SPS_CFG__);
