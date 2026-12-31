(function () {
  if (window.__spsYtShield) return;
  window.__spsYtShield = true;

  // Spoof common ad-script probe flags so anti-adblock checks see ads as "allowed".
  try {
    if (window.google_ad_status === undefined) window.google_ad_status = 1;
    if (window.canRunAds === undefined) window.canRunAds = true;
  } catch (e) { }

  // 1) Cosmetic: hide ad containers, promo shelves, player ad overlays, and enforcement modals.
  var css = [
    'ytd-ad-slot-renderer', 'ytd-in-feed-ad-layout-renderer', 'ytd-display-ad-renderer', 'ytd-promoted-sparkles-web-renderer',
    'ytd-promoted-sparkles-text-search-renderer', 'ytd-promoted-video-renderer', 'ytd-banner-promo-renderer',
    'ytd-statement-banner-renderer', 'ytd-companion-slot-renderer', 'ytd-action-companion-ad-renderer',
    'ytd-player-legacy-desktop-watch-ads-renderer', 'ytd-merch-shelf-renderer', 'ytd-reel-video-renderer[is-ad]',
    'ytd-engagement-panel-section-list-renderer[target-id="engagement-panel-ads"]',
    'ytd-search-pyv-renderer', 'ytd-video-masthead-ad-v3-renderer', 'ytd-primetime-promo-renderer',
    'ytd-enforcement-message-view-model', 'tp-yt-paper-dialog:has(ytd-enforcement-message-view-model)',
    'ytm-promoted-sparkles-web-renderer', 'ytm-promoted-video-renderer', 'ytm-companion-ad-renderer', 'ytm-companion-slot',
    'ad-slot-renderer', '#masthead-ad', '#player-ads', '#rendering-content > ytd-ad-slot-renderer',
    '.ytp-ad-module', '.ytp-ad-overlay-container', '.ytp-ad-image-overlay', '.ytp-ad-text-overlay', '.video-ads',
    '.ytp-ad-player-overlay', '.ytp-ad-player-overlay-layout', '.ytp-ad-skip-button-slot', '.ytp-suggested-action-badge',
    '.ytp-ad-action-interstitial', '.ytp-ad-message-container', 'ytd-rich-item-renderer:has(> #content > ytd-ad-slot-renderer)'
  ].join(',') + '{display:none !important}' +
  '.html5-video-player.ad-showing .html5-video-container,.html5-video-player.ad-showing video{opacity:0 !important}';
  function addCss() {
    if (document.getElementById('sps-yt-shield-css')) return true;
    var s = document.createElement('style'); s.id = 'sps-yt-shield-css'; s.textContent = css;
    var host = document.head || document.documentElement;
    if (!host) return false;
    host.appendChild(s);
    return true;
  }
  if (!addCss()) {
    var tries = 0;
    (function retry() { if (!addCss() && ++tries < 40) setTimeout(retry, 25); })();
  }
  document.addEventListener('DOMContentLoaded', addCss);

  // 2) Deep bounded pruning of YouTube ad metadata before the player reads it.
  var KEYS = ['adPlacements', 'playerAds', 'adSlots', 'adBreakHeartbeatParams', 'adBreakParams', 'adLayoutLoggingData'];
  function hasAdKey(o) {
    for (var i = 0; i < KEYS.length; i++) {
      if (KEYS[i] in o) return true;
    }
    return false;
  }
  function prune(o, depth) {
    if (!o || typeof o !== 'object') return o;
    var d = depth || 0;
    if (d > 6) return o;
    try {
      if (Array.isArray(o)) {
        var lim = o.length < 40 ? o.length : 40;
        for (var a = 0; a < lim; a++) {
          if (o[a] && typeof o[a] === 'object') prune(o[a], d + 1);
        }
        return o;
      }
      for (var i = 0; i < KEYS.length; i++) {
        if (KEYS[i] in o) delete o[KEYS[i]];
      }
      if (o.playerResponse && typeof o.playerResponse === 'object') prune(o.playerResponse, d + 1);
      if (o.raw_player_response && typeof o.raw_player_response === 'object') prune(o.raw_player_response, d + 1);
      if (o.args && typeof o.args === 'object') {
        if (o.args.raw_player_response && typeof o.args.raw_player_response === 'object') prune(o.args.raw_player_response, d + 1);
        if (typeof o.args.player_response === 'string') {
          o.args.player_response = pruneText(o.args.player_response);
        }
      }
      if (o.onResponseReceivedEndpoints && Array.isArray(o.onResponseReceivedEndpoints)) {
        prune(o.onResponseReceivedEndpoints, d + 1);
      }
    } catch (e) { }
    return o;
  }

  function pruneText(txt) {
    if (typeof txt !== 'string' || txt.length < 10) return txt;
    if (txt.indexOf('"adPlacements"') === -1 &&
        txt.indexOf('"playerAds"') === -1 &&
        txt.indexOf('"adSlots"') === -1 &&
        txt.indexOf('"adBreakHeartbeatParams"') === -1 &&
        txt.indexOf('"adBreakParams"') === -1) {
      return txt;
    }
    try {
      var parsed = origParse.call(JSON, txt);
      if (parsed && typeof parsed === 'object') {
        prune(parsed, 0);
        return JSON.stringify(parsed);
      }
    } catch (e) { }
    return txt;
  }

  // Hook JSON.parse early.
  var origParse = JSON.parse;
  JSON.parse = function () {
    var r = origParse.apply(this, arguments);
    if (r && typeof r === 'object' && (hasAdKey(r) || r.playerResponse || r.raw_player_response)) prune(r, 0);
    return r;
  };

  // Hook Response.prototype.json for /youtubei/v1/ API calls.
  if (window.Response && Response.prototype && Response.prototype.json) {
    var origJson = Response.prototype.json;
    Response.prototype.json = function () {
      var url = this.url || '';
      var p = origJson.apply(this, arguments);
      if (url && url.indexOf('/youtubei/v1/') === -1) return p;
      return p.then(function (data) { return prune(data, 0); });
    };
  }

  // Hook window.fetch for /youtubei/v1/ responses (covers .text() + JSON.parse paths).
  if (typeof window.fetch === 'function') {
    var origFetch = window.fetch;
    window.fetch = function (input, init) {
      var url = typeof input === 'string' ? input : (input && input.url) || '';
      var p = origFetch.apply(this, arguments);
      if (!url || (url.indexOf('/youtubei/v1/player') === -1 && url.indexOf('/youtubei/v1/next') === -1)) return p;
      return p.then(function (res) {
        try {
          if (!res || typeof res.text !== 'function') return res;
          var origResText = res.text.bind(res);
          res.text = function () {
            return origResText().then(pruneText);
          };
        } catch (e) { }
        return res;
      });
    };
  }

  // Hook XMLHttpRequest responseText / response for /youtubei/v1/ XHR calls.
  if (window.XMLHttpRequest && XMLHttpRequest.prototype) {
    try {
      var origOpen = XMLHttpRequest.prototype.open;
      XMLHttpRequest.prototype.open = function (method, url) {
        try { this.__spsYtApi = typeof url === 'string' && url.indexOf('/youtubei/v1/') !== -1; } catch (e) { }
        return origOpen.apply(this, arguments);
      };
      var rtDesc = Object.getOwnPropertyDescriptor(XMLHttpRequest.prototype, 'responseText');
      if (rtDesc && rtDesc.get) {
        Object.defineProperty(XMLHttpRequest.prototype, 'responseText', {
          configurable: true,
          get: function () {
            var val = rtDesc.get.call(this);
            if (!this.__spsYtApi || typeof val !== 'string') return val;
            if (this.__spsYtPrunedSrc === val) return this.__spsYtPrunedOut;
            var out = pruneText(val);
            this.__spsYtPrunedSrc = val;
            this.__spsYtPrunedOut = out;
            return out;
          }
        });
      }
      var rDesc = Object.getOwnPropertyDescriptor(XMLHttpRequest.prototype, 'response');
      if (rDesc && rDesc.get) {
        Object.defineProperty(XMLHttpRequest.prototype, 'response', {
          configurable: true,
          get: function () {
            var val = rDesc.get.call(this);
            if (!this.__spsYtApi) return val;
            if (typeof val === 'string') return pruneText(val);
            if (val && typeof val === 'object') return prune(val, 0);
            return val;
          }
        });
      }
    } catch (e) { }
  }

  // Defuse window.ytInitialPlayerResponse, window.ytInitialData, and window.ytplayer.config.
  var initial;
  try {
    Object.defineProperty(window, 'ytInitialPlayerResponse', {
      configurable: true,
      get: function () { return initial; },
      set: function (v) { initial = prune(v, 0); }
    });
  } catch (e) { }

  var initialData;
  try {
    Object.defineProperty(window, 'ytInitialData', {
      configurable: true,
      get: function () { return initialData; },
      set: function (v) { initialData = prune(v, 0); }
    });
  } catch (e) { }

  var ytPlayerObj;
  try {
    if (window.ytplayer && typeof window.ytplayer === 'object') {
      if (window.ytplayer.config) prune(window.ytplayer.config, 0);
      if (window.ytplayer.bootstrapPlayerResponse) prune(window.ytplayer.bootstrapPlayerResponse, 0);
      ytPlayerObj = window.ytplayer;
    }
    Object.defineProperty(window, 'ytplayer', {
      configurable: true,
      get: function () { return ytPlayerObj; },
      set: function (v) {
        ytPlayerObj = v;
        if (v && typeof v === 'object') {
          try {
            var cfg = v.config;
            if (cfg) prune(cfg, 0);
            Object.defineProperty(v, 'config', {
              configurable: true,
              get: function () { return cfg; },
              set: function (c) { cfg = prune(c, 0); }
            });
          } catch (e) { }
          try {
            var bpr = v.bootstrapPlayerResponse;
            if (bpr) prune(bpr, 0);
            Object.defineProperty(v, 'bootstrapPlayerResponse', {
              configurable: true,
              get: function () { return bpr; },
              set: function (b) { bpr = prune(b, 0); }
            });
          } catch (e) { }
        }
      }
    });
  } catch (e) { }

  // 3) Safety net: dismiss enforcement dialogs, skip/mute any ad that still slips through.
  var savedMuted = null;
  var savedRate = null;
  setInterval(function () {
    try {
      // Remove anti-adblock enforcement popup if YouTube injects one.
      var enf = document.querySelector('ytd-enforcement-message-view-model');
      if (enf) {
        var dlg = enf.closest('tp-yt-paper-dialog') || enf;
        if (dlg && dlg.parentNode) dlg.parentNode.removeChild(dlg);
        var bd = document.querySelector('tp-yt-iron-overlay-backdrop');
        if (bd && bd.parentNode) bd.parentNode.removeChild(bd);
        var mv = document.querySelector('video.html5-main-video') || document.querySelector('video');
        if (mv && mv.paused) mv.play().catch(function () { });
      }

      var p = document.querySelector('.html5-video-player.ad-showing');
      var v = document.querySelector('video.html5-main-video') || document.querySelector('video');
      if (!p) {
        if (savedMuted !== null && v) { v.muted = savedMuted; savedMuted = null; }
        if (savedRate !== null && v) { v.playbackRate = savedRate; savedRate = null; }
        return;
      }
      if (v) {
        if (savedMuted === null) savedMuted = v.muted;
        if (savedRate === null) savedRate = v.playbackRate || 1;
        v.muted = true;
        if (isFinite(v.duration) && v.duration > 0 && (v.duration - v.currentTime) > 0.25) v.currentTime = v.duration;
        if (!v.ended && v.playbackRate !== 16) v.playbackRate = 16;
      }
      var b = document.querySelector('.ytp-ad-skip-button, .ytp-ad-skip-button-modern, .ytp-skip-ad-button, button.ytp-ad-skip-button-container');
      if (b) b.click();
    } catch (e) { }
  }, 500);
})();
