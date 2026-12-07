// Site icons without a favicon: an inline SVG with the first letter of the site name on a colour that comes from the name,
// or the globe icon when there is no site name (internal pages, empty hosts, plain IP addresses).
// Used by the tab strip, the new-tab tiles and the address-bar suggestions.  Pure functions: window.SPSFav / require().
(function (root) {
  "use strict";
  function hostOf(u) {
    var s = String(u || "").trim();
    var m = /^[a-z][a-z0-9+.-]*:\/\/(?:[^\/?#@]*@)?([^\/?#:]+)/i.exec(s);
    var b = m ? null : /^([^\s\/?#:@]+\.[^\s\/?#:@]+)(?:[\/?#:]|$)/.exec(s);
    var h = m ? m[1] : (b ? b[1] : "");
    return h.toLowerCase().replace(/^www\./, "");
  }
  function hue(s) { var n = 0; for (var i = 0; i < s.length; i++) n = (n * 31 + s.charCodeAt(i)) >>> 0; return n % 360; }
  function letterOf(host) {
    var chars = Array.from(String(host || "")), i;
    for (i = 0; i < chars.length; i++) if (/[\p{L}\p{N}]/u.test(chars[i])) return chars[i].toUpperCase();
    return "";
  }
  function esc(s) { return String(s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; }); }
  // Which site name an icon is made for: a host, or an address.
  function html(target, size) {
    size = size || 16;
    var host = hostOf(target) || (/^[\p{L}\p{N}][\p{L}\p{N}.-]*$/u.test(String(target || "")) ? String(target).toLowerCase() : "");
    var isIp = /^\d{1,3}(\.\d{1,3}){3}$/.test(host) || host.indexOf(":") >= 0;
    var L = host && !isIp ? letterOf(host) : "";
    if (!L) {
      return typeof root.icon === "function" ? root.icon("globe", size) :
        '<svg class="lf globe" viewBox="0 0 24 24" width="' + size + '" height="' + size + '" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c2.6 2.6 4 5.7 4 9s-1.4 6.4-4 9c-2.6-2.6-4-5.7-4-9s1.4-6.4 4-9z"/></svg>';
    }
    return '<svg class="lf" viewBox="0 0 24 24" width="' + size + '" height="' + size + '" style="--h:' + hue(host) + '" aria-hidden="true"><rect width="24" height="24" rx="7"/><text x="12" y="12" dy=".36em" text-anchor="middle">' + esc(L) + '</text></svg>';
  }
  // A letter icon for any name (an extension, a profile ...): first letter, colour from the whole name.
  function letter(name, size) {
    size = size || 16;
    var n = String(name || "").trim(), L = letterOf(n) || "?";
    return '<svg class="lf" viewBox="0 0 24 24" width="' + size + '" height="' + size + '" style="--h:' + hue(n.toLowerCase()) + '" aria-hidden="true"><rect width="24" height="24" rx="7"/><text x="12" y="12" dy=".36em" text-anchor="middle">' + esc(L) + '</text></svg>';
  }
  var api = { hostOf: hostOf, hue: hue, letterOf: letterOf, html: html, letter: letter };
  root.SPSFav = api;
  if (typeof module !== "undefined" && module.exports) module.exports = api;
})(typeof window !== "undefined" ? window : globalThis);
