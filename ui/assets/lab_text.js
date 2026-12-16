/* SPS Lab text/number tools, run entirely in this page (no helper, no network).  Same results as the Python browser's sps_hub.py.
   LabText.run(name, a, b) -> Promise<string>;  LabText.md5(bytes) ; LabText.hashAll(bytes). */
(function (root, factory) { if (typeof module === 'object' && module.exports) module.exports = factory(); else root.LabText = factory(); })(typeof self !== 'undefined' ? self : this, function () {
  'use strict';
  var enc = new TextEncoder(), dec = new TextDecoder('utf-8');
  var cr = (typeof crypto !== 'undefined') ? crypto : require('crypto').webcrypto;
  function rnd(n) { var a = new Uint32Array(1), lim = 4294967296 - (4294967296 % n); do { cr.getRandomValues(a); } while (a[0] >= lim); return a[0] % n; }
  function choice(s) { return s[rnd(s.length)]; }
  function pad(s, n) { s = String(s); while (s.length < n) s += ' '; return s; }
  function hex(b) { return Array.prototype.map.call(new Uint8Array(b), function (x) { return ('0' + x.toString(16)).slice(-2); }).join(''); }
  function g(x) { return String(+x.toPrecision(6)).replace(/e\+?/, 'e'); }          // like Python %g (close enough for display)
  function f2(x) { return (Math.round(x * 100) / 100).toFixed(2); }
  function nums(s, neg) { return (String(s || '').match(neg ? /-?\d+(?:\.\d+)?/g : /\d+(?:\.\d+)?/g) || []).map(Number); }
  function toInt(s, d, lo, hi) { var n = parseInt(String(s || '').trim(), 10); if (isNaN(n)) n = d; return Math.max(lo, Math.min(hi, n)); }

  /* ---- MD5 (WebCrypto has none) ---- */
  function md5(bytes) {
    var K = [], S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21], i;
    for (i = 0; i < 64; i++) K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 4294967296) >>> 0;
    var n = bytes.length, len = ((n + 8) >> 6) + 1 << 6, m = new Uint8Array(len); m.set(bytes); m[n] = 0x80;
    var dv = new DataView(m.buffer); dv.setUint32(len - 8, (n * 8) >>> 0, true); dv.setUint32(len - 4, Math.floor(n / 536870912), true);
    var a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
    for (var o = 0; o < len; o += 64) {
      var A = a0, B = b0, C = c0, D = d0;
      for (i = 0; i < 64; i++) {
        var F, k;
        if (i < 16) { F = (B & C) | (~B & D); k = i; } else if (i < 32) { F = (D & B) | (~D & C); k = (5 * i + 1) % 16; } else if (i < 48) { F = B ^ C ^ D; k = (3 * i + 5) % 16; } else { F = C ^ (B | ~D); k = (7 * i) % 16; }
        F = (F + A + K[i] + dv.getUint32(o + k * 4, true)) >>> 0; A = D; D = C; C = B;
        var s = S[(i >> 4) * 4 + (i & 3)]; B = (B + ((F << s) | (F >>> (32 - s)))) >>> 0;
      }
      a0 = (a0 + A) >>> 0; b0 = (b0 + B) >>> 0; c0 = (c0 + C) >>> 0; d0 = (d0 + D) >>> 0;
    }
    var out = new Uint8Array(16), od = new DataView(out.buffer); od.setUint32(0, a0, true); od.setUint32(4, b0, true); od.setUint32(8, c0, true); od.setUint32(12, d0, true); return hex(out);
  }
  async function hashAll(bytes) {
    var r = { md5: md5(bytes) };
    for (var p of [['sha1', 'SHA-1'], ['sha256', 'SHA-256'], ['sha512', 'SHA-512']]) r[p[0]] = hex(await cr.subtle.digest(p[1], bytes));
    return r;
  }

  var WORDS = 'amber anchor apple arrow aspen atlas bamboo beacon birch breeze cactus candle canyon cedar cherry cliff cloud clover comet coral crane crystal daisy delta desert dolphin dragon eagle ember falcon fern fjord forest fox galaxy garden glacier granite harbor hazel heron island jade jasmine jungle kernel kettle lagoon lantern lemon lily lotus maple meadow mint mist moon moss nectar nova oak ocean olive onyx orchid otter panda pearl pebble pine planet plum pond prairie quartz quill raven reef ridge river robin sage sand shadow silver sky spark spruce storm summit sun swan thunder tiger topaz tulip valley velvet violet willow wind winter wolf yarrow zephyr'.split(' ');
  var LOREM = 'lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore magna aliqua ut enim ad minim veniam quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur'.split(' ');
  var MORSE = { a: '.-', b: '-...', c: '-.-.', d: '-..', e: '.', f: '..-.', g: '--.', h: '....', i: '..', j: '.---', k: '-.-', l: '.-..', m: '--', n: '-.', o: '---', p: '.--.', q: '--.-', r: '.-.', s: '...', t: '-', u: '..-', v: '...-', w: '.--', x: '-..-', y: '-.--', z: '--..', 0: '-----', 1: '.----', 2: '..---', 3: '...--', 4: '....-', 5: '.....', 6: '-....', 7: '--...', 8: '---..', 9: '----.' };
  var TRACK = /^(utm_.*|fbclid|gclid|dclid|msclkid|mc_eid|mc_cid|igshid|yclid|_hsenc|_hsmi|ref_|ref|referrer|spm|si|feature|pk_.*|vero_.*|oly_.*|s_cid|wt\..*|cmpid|campaign|trk|trkid|ck_subscriber_id)$/i;
  function title(t) { return t.replace(/[A-Za-z]+/g, function (w) { return w[0].toUpperCase() + w.slice(1).toLowerCase(); }); }
  function pyJson(v, ind, sort) { return JSON.stringify(sort ? sortKeys(v) : v, null, ind); }
  function sortKeys(v) { if (Array.isArray(v)) return v.map(sortKeys); if (v && typeof v === 'object') { var o = {}; Object.keys(v).sort().forEach(function (k) { o[k] = sortKeys(v[k]); }); return o; } return v; }
  function isoLocal(d) { var p = function (n) { return ('0' + n).slice(-2); }; return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + ' ' + p(d.getHours()) + ':' + p(d.getMinutes()) + ':' + p(d.getSeconds()); }
  function isoUtc(d) { return d.toISOString().slice(0, 19).replace('T', ' '); }
  function parseDate(s) { var m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(s || '').trim()); if (!m) return null; var d = new Date(Date.UTC(+m[1], +m[2] - 1, +m[3])); return d.getUTCMonth() === +m[2] - 1 ? d : null; }
  function today() { var n = new Date(); return new Date(Date.UTC(n.getFullYear(), n.getMonth(), n.getDate())); }
  var DAYS = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
  function parseCsv(t) { var rows = [], row = [], f = '', q = false; t = t.replace(/\r\n?/g, '\n'); for (var i = 0; i < t.length; i++) { var c = t[i]; if (q) { if (c === '"') { if (t[i + 1] === '"') { f += '"'; i++; } else q = false; } else f += c; } else if (c === '"') q = true; else if (c === ',') { row.push(f); f = ''; } else if (c === '\n') { row.push(f); rows.push(row); row = []; f = ''; } else f += c; } if (f !== '' || row.length) { row.push(f); rows.push(row); } return rows; }
  function csvEsc(v) { v = v == null ? '' : String(v); return /[",\n\r]/.test(v) ? '"' + v.replace(/"/g, '""') + '"' : v; }
  function b64d(s) { s = s.replace(/-/g, '+').replace(/_/g, '/'); while (s.length % 4) s += '='; var bin = atob(s), u = new Uint8Array(bin.length); for (var i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i); return dec.decode(u); }
  function b64e(t) { var u = enc.encode(t), s = ''; for (var i = 0; i < u.length; i++) s += String.fromCharCode(u[i]); return btoa(s); }

  var T = {
    'Password generator': function (a) {
      var t = (a || '20').toLowerCase(), m = /\d+/.exec(t), n = m ? Math.max(8, Math.min(128, +m[0])) : 20, sym = t.indexOf('nosym') < 0, amb = t.indexOf('noamb') >= 0;
      var al = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789' + (sym ? '!@#$%^&*()-_=+[]{}:,.?' : ''); if (amb) al = al.split('').filter(function (c) { return 'O0oIl1|'.indexOf(c) < 0; }).join('');
      var p; for (;;) { p = ''; for (var i = 0; i < n; i++) p += choice(al); if (/[a-z]/.test(p) && /[A-Z]/.test(p) && /\d/.test(p) && (!sym || /[^A-Za-z0-9]/.test(p))) break; }
      return p + '\n\nLength ' + n + ', about ' + Math.floor(n * Math.log2(al.length)) + " bits of strength.\nOptions: add  nosym  (letters+digits only)  and/or  noamb  (no look-alike characters like O0 Il1).\n(made with your computer's secure random generator; never sent anywhere)";
    },
    'Passphrase generator': function (a) { var n = toInt(a, 5, 3, 12), w = []; for (var i = 0; i < n; i++) w.push(choice(WORDS)); return w.join('-') + '\n\n' + n + ' words from a list of ' + WORDS.length + ': about ' + Math.floor(n * Math.log2(WORDS.length)) + ' bits. Easy to type, hard to guess.'; },
    'Hash calculator': async function (a) { var h = await hashAll(enc.encode(a || '')); return ['md5', 'sha1', 'sha256', 'sha512'].map(function (k) { return pad(k.toUpperCase(), 7) + ' ' + h[k]; }).join('\n'); },
    'Base64 encode': function (a) { return b64e(a || ''); },
    'Base64 decode': function (a) { try { return b64d((a || '').trim()); } catch (e) { return 'Not valid Base64: ' + e.message; } },
    'URL encode': function (a) { return encodeURIComponent(a || '').replace(/[!'()*]/g, function (c) { return '%' + c.charCodeAt(0).toString(16).toUpperCase(); }); },
    'URL decode': function (a) { try { return decodeURIComponent((a || '').replace(/%(?![0-9a-fA-F]{2})/g, '%25')); } catch (e) { return a; } },
    'URL inspector': function (a) {
      var u; try { u = new URL((a || '').trim()); } catch (e) { u = null; }
      var o = u ? ['Scheme:   ' + u.protocol.replace(':', ''), 'Host:     ' + u.hostname, 'Port:     ' + (u.port || '-'), 'Path:     ' + u.pathname, 'Fragment: ' + u.hash.replace('#', ''), '', 'Query parameters:'] : ['Scheme:   ', 'Host:     None', 'Port:     -', 'Path:     ' + (a || '').trim(), 'Fragment: ', '', 'Query parameters:'];
      var q = []; if (u) u.searchParams.forEach(function (v, k) { q.push('  ' + k + ' = ' + v); }); return o.concat(q.length ? q : ['  (none)']).join('\n');
    },
    'Clean tracking links': function (a) {
      return (a || '').split(/\r?\n/).map(function (l) { return l.trim(); }).filter(Boolean).map(function (l) {
        try { var u = new URL(l), del = []; u.searchParams.forEach(function (v, k) { if (TRACK.test(k)) del.push(k); }); del.forEach(function (k) { u.searchParams.delete(k); }); return u.toString(); } catch (e) { return l; }
      }).join('\n');
    },
    'JSON formatter': function (a) {
      var d; try { d = JSON.parse(a); } catch (e) { return 'Not valid JSON: ' + e.message; }
      var cnt = function (x) { return 1 + (x && typeof x === 'object' ? Object.keys(x).reduce(function (s, k) { return s + cnt(x[k]); }, 0) : 0); };
      var kind = Array.isArray(d) ? 'list' : d === null ? 'NoneType' : typeof d === 'object' ? 'dict' : typeof d === 'number' ? (Number.isInteger(d) ? 'int' : 'float') : typeof d === 'string' ? 'str' : 'bool';
      return 'Valid JSON (' + kind + ', ' + cnt(d) + ' values)\n\nPretty:\n' + pyJson(d, 2) + '\n\nSorted keys:\n' + pyJson(d, 2, true) + '\n\nMinified:\n' + JSON.stringify(d);
    },
    'Time converter': function (a) {
      var s = (a || '').trim(), t;
      if (!s || s.toLowerCase() === 'now') t = Date.now() / 1000; else if (/^-?\d+(\.\d+)?$/.test(s)) { t = +s; if (t > 1e12) t /= 1000; } else { var d = new Date(s.replace(' ', 'T')); if (isNaN(d)) return "Type a Unix time (e.g. 1700000000), a date like 2026-11-12 10:30, or 'now'."; return 'Unix: ' + Math.floor(d.getTime() / 1000); }
      var dt = new Date(t * 1000); return 'Local: ' + isoLocal(dt) + '\nUTC:   ' + isoUtc(dt) + '\nUnix:  ' + Math.floor(t);
    },
    'Text case': function (a) {
      var t = a || '', w = t.match(/[A-Za-z0-9]+/g) || [], cap = t ? t[0].toUpperCase() + t.slice(1).toLowerCase() : '';
      return 'UPPER:    ' + t.toUpperCase() + '\nlower:    ' + t.toLowerCase() + '\nTitle:    ' + title(t) + '\nSentence: ' + cap + '\nsnake:    ' + t.trim().toLowerCase().replace(/\W+/g, '_') + '\nkebab:    ' + t.trim().toLowerCase().replace(/\W+/g, '-') + '\ncamel:    ' + (w.length ? w[0].toLowerCase() + w.slice(1).map(function (x) { return x[0].toUpperCase() + x.slice(1).toLowerCase(); }).join('') : '');
    },
    'Sort and de-duplicate lines': function (a) {
      var ls = (a || '').split(/\r?\n/); if (ls.length && ls[ls.length - 1] === '') ls.pop(); var seen = []; ls.forEach(function (x) { if (seen.indexOf(x) < 0) seen.push(x); });
      var srt = ls.slice().sort(function (x, y) { var a1 = x.toLowerCase(), b1 = y.toLowerCase(); return a1 < b1 ? -1 : a1 > b1 ? 1 : 0; });
      return 'Sorted:\n' + srt.join('\n') + '\n\nUnique (original order):\n' + seen.join('\n') + '\n\nLines: ' + ls.length + ', unique: ' + seen.length;
    },
    'UUID generator': function (a) { var n = toInt(a, 5, 1, 50), o = []; for (var i = 0; i < n; i++) o.push(cr.randomUUID()); return o.join('\n'); },
    'Color converter': function (a) {
      var s = (a || '').trim().replace(/^#+/, ''), r, gg, b, m;
      if (/^[0-9a-fA-F]{6}$/.test(s)) { r = parseInt(s.slice(0, 2), 16); gg = parseInt(s.slice(2, 4), 16); b = parseInt(s.slice(4), 16); }
      else if (/^[0-9a-fA-F]{3}$/.test(s)) { r = parseInt(s[0] + s[0], 16); gg = parseInt(s[1] + s[1], 16); b = parseInt(s[2] + s[2], 16); }
      else { m = s.match(/\d+/g); if (!m || m.length < 3) return 'Type a color like #1a73e8 or 26,115,232'; r = +m[0]; gg = +m[1]; b = +m[2]; }
      if ([r, gg, b].some(function (v) { return v > 255; })) return 'Type a color like #1a73e8 or 26,115,232';
      var R = r / 255, G = gg / 255, B = b / 255, mx = Math.max(R, G, B), mn = Math.min(R, G, B), l = (mx + mn) / 2, h = 0, sa = 0;
      if (mx !== mn) { var d = mx - mn; sa = l > .5 ? d / (2 - mx - mn) : d / (mx + mn); h = mx === R ? ((G - B) / d + (G < B ? 6 : 0)) : mx === G ? (B - R) / d + 2 : (R - G) / d + 4; h /= 6; }
      var lum = (0.2126 * r + 0.7152 * gg + 0.0722 * b) / 255, x2 = function (v) { return ('0' + v.toString(16)).slice(-2); };
      return 'HEX  #' + x2(r) + x2(gg) + x2(b) + '\nRGB  ' + r + ', ' + gg + ', ' + b + '\nHSL  ' + Math.floor(h * 360) + ', ' + Math.floor(sa * 100) + '%, ' + Math.floor(l * 100) + '%\nText on it should be: ' + (lum > .55 ? 'black' : 'white');
    },
    'Regex tester': function (a, b) {
      var rx; try { rx = new RegExp(a || '', 'g'); } catch (e) { return 'Pattern error: ' + e.message; }
      var ms = [], m, t = b || ''; while ((m = rx.exec(t)) && ms.length < 200) { ms.push(m); if (m[0] === '') rx.lastIndex++; }
      return ms.length + ' match(es)\n\n' + ms.map(function (x, i) { var gr = x.slice(1); return (i + 1) + ': ' + JSON.stringify(x[0]) + (gr.length ? '  groups=' + JSON.stringify(gr) : ''); }).join('\n');
    },
    'Text compare': function (a, b) {
      var x = (a || '').split(/\r?\n/), y = (b || '').split(/\r?\n/), n = x.length, m = y.length, L = [], i, j;
      for (i = 0; i <= n; i++) { L.push(new Array(m + 1).fill(0)); }
      for (i = n - 1; i >= 0; i--) for (j = m - 1; j >= 0; j--) L[i][j] = x[i] === y[j] ? L[i + 1][j + 1] + 1 : Math.max(L[i + 1][j], L[i][j + 1]);
      var o = [], same = true; i = 0; j = 0;
      while (i < n || j < m) { if (i < n && j < m && x[i] === y[j]) { o.push(' ' + x[i]); i++; j++; } else if (i < n && (j >= m || L[i + 1][j] >= L[i][j + 1])) { o.push('-' + x[i++]); same = false; } else { o.push('+' + y[j++]); same = false; } }
      return same ? 'The two texts are identical.' : '--- A\n+++ B\n' + o.join('\n');
    },
    'Text statistics': function (a) { var t = a || '', w = t.split(/\s+/).filter(Boolean), u = {}; w.forEach(function (x) { u[x.toLowerCase()] = 1; }); var ls = t.split(/\r?\n/); if (ls.length && ls[ls.length - 1] === '') ls.pop(); return 'Characters: ' + Array.from(t).length + '\nWithout spaces: ' + Array.from(t.replace(/\s/g, '')).length + '\nWords: ' + w.length + '\nLines: ' + (t ? ls.length : 0) + '\nUnique words: ' + Object.keys(u).length; },
    'Percent calculator': function (a) { var n = nums(a, true); if (n.length < 2) return 'Type two numbers, e.g.  15 200'; var x = n[0], y = n[1]; return g(x) + ' is ' + f2(y ? x / y * 100 : NaN) + '% of ' + g(y) + '\n' + g(y) + ' + ' + Math.round(x) + '% = ' + g(y * (1 + x / 100)) + '\n' + g(y) + ' - ' + Math.round(x) + '% = ' + g(y * (1 - x / 100)); },
    'Unit converter': function (a) {
      var m = /^\s*(-?\d+(?:\.\d+)?)\s*([a-zA-Z°/]+)/.exec(a || ''); if (!m) return 'Type a value with a unit, e.g.  5 km   or   72 f   or  10 kg';
      var v = +m[1], u = m[2].toLowerCase().replace('°', ''), L = { km: 1000, m: 1, cm: .01, mm: .001, mi: 1609.344, ft: .3048, in: .0254, yd: .9144 }, W = { kg: 1, g: .001, lb: .45359237, oz: .028349523 };
      var many = function (S) { return Object.keys(S).filter(function (k) { return k !== u; }).map(function (k) { return g(v) + ' ' + u + ' = ' + g(v * S[u] / S[k]) + ' ' + k; }).join('\n'); };
      if (u in L) return many(L); if (u in W) return many(W);
      if (u === 'c' || u === 'f' || u === 'k') { var c = u === 'c' ? v : u === 'f' ? (v - 32) * 5 / 9 : v - 273.15; return f2(c) + ' C\n' + f2(c * 9 / 5 + 32) + ' F\n' + f2(c + 273.15) + ' K'; }
      return 'Unknown unit. Try km, m, cm, mi, ft, in, kg, lb, oz, c, f, k.';
    },
    'Password strength test': function (a) {
      var p = a || ''; if (!p) return 'Type a password to test (it never leaves your computer).';
      var pool = (/[a-z]/.test(p) ? 26 : 0) + (/[A-Z]/.test(p) ? 26 : 0) + (/\d/.test(p) ? 10 : 0) + (/[^\w]/.test(p) ? 33 : 0) + (p.indexOf('_') >= 0 ? 1 : 0), bits = Array.from(p).length * Math.log2(Math.max(2, pool)), bad = [];
      if (p.length < 12) bad.push('shorter than 12 characters'); if (/(.)\1{2,}/.test(p)) bad.push('repeated characters'); if (/(012|123|234|345|456|567|678|789|abc|qwe|asd|zxc)/.test(p.toLowerCase())) bad.push('keyboard/number sequence');
      if (['password', '123456', 'qwerty', 'admin', 'letmein', 'welcome', 'iloveyou', '12345678', 'abc123'].indexOf(p.toLowerCase()) >= 0) bad.push('one of the most common passwords'); if (/^[A-Za-z]+$/.test(p) || /^\d+$/.test(p)) bad.push('only one kind of character');
      var lab = bits < 28 ? 'very weak' : bits < 40 ? 'weak' : bits < 60 ? 'okay' : bits < 80 ? 'strong' : 'very strong';
      return 'Strength: ' + lab + ' (about ' + Math.floor(bits) + ' bits)\n' + (bad.length ? 'Problems: ' + bad.join('; ') : 'No obvious patterns found.') + '\n\nA rough guess. For leaked-password checks use Password Checkup (it sends only 5 characters of a hash).';
    },
    'JWT decoder': function (a) {
      try { var parts = (a || '').trim().split('.'), h = JSON.parse(b64d(parts[0])), p = JSON.parse(b64d(parts[1])), o = ['Header:\n' + pyJson(h, 2), '', 'Payload:\n' + pyJson(p, 2)];
        ['exp', 'iat', 'nbf'].forEach(function (k) { if (typeof p[k] === 'number') o.push(k + ' = ' + isoLocal(new Date(p[k] * 1000))); });
        o.push('\n(The signature is NOT checked - this only reads the contents. Never paste a live token into a site you do not trust; here it stays on your computer.)'); return o.join('\n'); } catch (e) { return 'Not a JWT: ' + e.message; }
    },
    'CSV to JSON': function (a) { var rows = parseCsv((a || '').trim()); if (rows.length < 2 && !rows.length) return 'Paste CSV with a header row.'; var h = rows[0], out = rows.slice(1).map(function (r) { var o = {}; h.forEach(function (k, i) { o[k] = r[i] !== undefined ? r[i] : null; }); return o; }); return out.length ? pyJson(out, 2) : 'Paste CSV with a header row.'; },
    'JSON to CSV': function (a) {
      try { var d = JSON.parse(a || '[]'); if (!Array.isArray(d)) d = [d]; var keys = []; d.forEach(function (r) { Object.keys(r).forEach(function (k) { if (keys.indexOf(k) < 0) keys.push(k); }); });
        return [keys.map(csvEsc).join(',')].concat(d.map(function (r) { return keys.map(function (k) { var v = r[k]; return csvEsc(v && typeof v === 'object' ? JSON.stringify(v) : v); }).join(','); })).join('\r\n') + '\r\n'; } catch (e) { return 'Needs a JSON list of objects: ' + e.message; }
    },
    'HTML entities': function (a) { var t = a || '', e = t.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;').replace(/'/g, '&#x27;'); var ta = document_decode(t); return 'Encoded:\n' + e + '\n\nDecoded:\n' + ta; },
    'Number bases': function (a) {
      var s = (a || '').trim().toLowerCase().replace(/[_ ]/g, ''), n; try { n = /^-?0x/.test(s) ? BigInt(s) : /^0b/.test(s) ? BigInt(s) : /^0o/.test(s) ? BigInt(s) : /^-?\d+$/.test(s) ? BigInt(s) : null; } catch (e) { n = null; }
      if (n === null) return 'Type a number: 255, 0xff, 0b1010 or 0o17'; var neg = n < 0n, A = neg ? -n : n, sg = neg ? '-' : '';
      return 'Decimal: ' + n + '\nHex:     ' + sg + '0x' + A.toString(16) + '\nBinary:  ' + sg + '0b' + A.toString(2) + '\nOctal:   ' + sg + '0o' + A.toString(8);
    },
    'Roman numerals': function (a) {
      var s = (a || '').trim().toUpperCase(), V = [[1000, 'M'], [900, 'CM'], [500, 'D'], [400, 'CD'], [100, 'C'], [90, 'XC'], [50, 'L'], [40, 'XL'], [10, 'X'], [9, 'IX'], [5, 'V'], [4, 'IV'], [1, 'I']];
      if (/^\d+$/.test(s)) { var n = +s; if (!(n > 0 && n < 4000)) return 'Use a number from 1 to 3999.'; var r = ''; V.forEach(function (p) { while (n >= p[0]) { r += p[1]; n -= p[0]; } }); return r; }
      if (/^[IVXLCDM]+$/.test(s)) { var D = { I: 1, V: 5, X: 10, L: 50, C: 100, D: 500, M: 1000 }, t = 0; for (var i = 0; i < s.length; i++) t += (i + 1 < s.length && D[s[i]] < D[s[i + 1]]) ? -D[s[i]] : D[s[i]]; return String(t); }
      return 'Type a number (1-3999) or a Roman numeral.';
    },
    'Binary and hex text': function (a) {
      var t = a || ''; if (t.trim() && /^[01 \n]+$/.test(t.trim())) { try { var parts = t.split(/\s+/).filter(Boolean); return dec.decode(new Uint8Array(parts.map(function (x) { var v = parseInt(x, 2); if (isNaN(v) || v > 255) throw 0; return v; }))); } catch (e) { } }
      var u = enc.encode(t); return 'Binary: ' + Array.from(u).map(function (x) { return ('00000000' + x.toString(2)).slice(-8); }).join(' ') + '\nHex:    ' + Array.from(u).map(function (x) { return ('0' + x.toString(16)).slice(-2); }).join(' ');
    },
    'Morse code': function (a) {
      var t = (a || '').trim(); if (t && /^[.\- /]+$/.test(t)) { var R = {}; Object.keys(MORSE).forEach(function (k) { R[MORSE[k]] = k; }); return t.split(' ').filter(function (w) { return w !== ''; }).map(function (w) { return w === '/' ? ' ' : (R[w] || '?'); }).join(''); }
      return t.toLowerCase().split('').map(function (c) { return c === ' ' ? '/' : (MORSE[c] || '?'); }).join(' ');
    },
    'ROT13 and Caesar': function (a) {
      var t = a || '', sh = function (k) { return t.replace(/[a-z]/gi, function (c) { var b = c <= 'Z' ? 65 : 97; return String.fromCharCode((c.charCodeAt(0) - b + k) % 26 + b); }); };
      return ['ROT13: ' + sh(13)].concat([1, 3, 5, 7].map(function (k) { return 'Caesar +' + k + ': ' + sh(k); })).join('\n');
    },
    'Slug maker': function (a) { return (a || '').normalize('NFKD').replace(/[^\x00-\x7F]/g, '').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, ''); },
    'Word frequency (text)': function (a) { var ws = (String(a || '').toLowerCase().match(/[\p{L}]{2,}/gu) || []), c = {}; ws.forEach(function (w) { c[w] = (c[w] || 0) + 1; }); var o = Object.keys(c).sort(function (x, y) { return c[y] - c[x] || (x < y ? -1 : 1); }).slice(0, 40).map(function (w) { return ('    ' + c[w]).slice(-4) + '  ' + w; }); return o.join('\n') || 'No words.'; },
    'Tidy text': function (a) { return (a || '').replace(/[ \t]+/g, ' ').replace(/ ?\n ?/g, '\n').replace(/\n{3,}/g, '\n\n').trim(); },
    'Reverse text': function (a) { var t = a || '', ls = t.split(/\r?\n/); if (ls.length && ls[ls.length - 1] === '') ls.pop(); return 'Reversed text:\n' + Array.from(t).reverse().join('') + '\n\nReversed word order:\n' + t.split(/\s+/).filter(Boolean).reverse().join(' ') + '\n\nReversed lines:\n' + ls.reverse().join('\n'); },
    'Lorem ipsum': function (a) { var n = toInt(a, 3, 1, 20), ps = []; for (var i = 0; i < n; i++) { var ss = [], k = [3, 4, 5][rnd(3)]; for (var j = 0; j < k; j++) { var w = [], c = 8 + rnd(8); for (var q = 0; q < c; q++) w.push(choice(LOREM)); var s = w.join(' '); ss.push(s[0].toUpperCase() + s.slice(1) + '.'); } ps.push(ss.join(' ')); } return ps.join('\n\n'); },
    'Date difference': function (a, b) {
      var d1 = parseDate(a), d2 = (b || '').trim() ? parseDate(b) : today(); if (!d1 || !d2) return 'Type dates as YYYY-MM-DD (second one empty = today).';
      var d = Math.round((d2 - d1) / 864e5), ab = Math.abs(d), y = Math.floor(ab / 365); return d + ' days  (' + Math.floor(d / 7) + ' weeks and ' + (((d % 7) + 7) % 7) + ' days, about ' + y + ' years ' + Math.floor((ab % 365) / 30) + ' months)\nWeekday of first date: ' + DAYS[d1.getUTCDay()];
    },
    'Age calculator': function (a) {
      var d = parseDate(a); if (!d) return 'Type your birth date as YYYY-MM-DD.'; var t = today(), bm = d.getUTCMonth(), bd = d.getUTCDate(), tm = t.getUTCMonth(), td = t.getUTCDate();
      var y = t.getUTCFullYear() - d.getUTCFullYear() - ((tm < bm || (tm === bm && td < bd)) ? 1 : 0), upcoming = bm > tm || (bm === tm && bd >= td);
      var nxt = new Date(Date.UTC(t.getUTCFullYear() + (upcoming ? 0 : 1), bm, Math.min(bd, 28)));
      return 'Age: ' + y + ' years\nDays lived: ' + Math.round((t - d) / 864e5) + '\nNext birthday in ' + Math.round((nxt - t) / 864e5) + ' days (' + DAYS[nxt.getUTCDay()] + ')';
    },
    'Tip and bill split': function (a) { var n = nums(a, true); if (n.length < 2) return 'Type: bill percent [people]   e.g.  1200 10 4'; var bill = n[0], pct = n[1], pe = n.length > 2 ? Math.trunc(n[2]) : 1, tip = bill * pct / 100, tot = bill + tip; return 'Tip: ' + f2(tip) + '\nTotal: ' + f2(tot) + '\nPer person (' + pe + '): ' + f2(tot / Math.max(1, pe)); },
    'GST calculator': function (a) { var n = nums(a, true); if (!n.length) return 'Type: amount [rate]   e.g.  1000 18'; var amt = n[0], rate = n.length > 1 ? n[1] : 18, gs = amt * rate / 100, inc = amt - amt / (1 + rate / 100);
      return 'If ' + f2(amt) + ' is WITHOUT GST at ' + g(rate) + '%:\n  GST ' + f2(gs) + '  (CGST ' + f2(gs / 2) + ' + SGST ' + f2(gs / 2) + ')  Total ' + f2(amt + gs) + '\n\nIf ' + f2(amt) + ' already INCLUDES GST:\n  GST part ' + f2(inc) + '  Price without GST ' + f2(amt - inc); },
    'Loan EMI calculator': function (a) { var n = nums(a); if (n.length < 3) return 'Type: loan_amount yearly_interest_percent years   e.g.  500000 9.5 5'; var P = n[0], r = n[1], y = n[2], m = Math.round(y * 12), i = r / 1200, emi = i === 0 ? P / m : P * i * Math.pow(1 + i, m) / (Math.pow(1 + i, m) - 1);
      return 'Monthly payment (EMI): ' + f2(emi) + '\nTotal paid: ' + f2(emi * m) + '\nTotal interest: ' + f2(emi * m - P) + '\nMonths: ' + m; },
    'Dice, coin, random number': function (a) {
      var s = (a || '').trim().toLowerCase(); if (s.indexOf('coin') === 0) return rnd(2) ? 'Heads' : 'Tails';
      var m = /^d(\d+)(?:\s*x\s*(\d+))?$/.exec(s); if (m) { var n = +(m[2] || 1), d = Math.max(2, +m[1]), r = [], sum = 0; for (var i = 0; i < Math.min(n, 50); i++) { var v = rnd(d) + 1; r.push(v); sum += v; } return '[' + r.join(', ') + '] = ' + sum; }
      var ns = s.match(/\d+/g); if (ns && ns.length === 2) { var lo = Math.min(+ns[0], +ns[1]), hi = Math.max(+ns[0], +ns[1]); return String(lo + rnd(hi - lo + 1)); }
      return 'Type:  1 100   (a number between)   or  d6   or  d20 x 3   or  coin';
    },
    'Decision picker': function (a) { var ls = (a || '').split(/\r?\n/).map(function (l) { return l.trim(); }).filter(Boolean); return ls.length ? 'Chosen: ' + choice(ls) + '\n\n(from ' + ls.length + ' option' + (ls.length === 1 ? '' : 's') + ')' : 'Type one option per line.'; }
  };
  function document_decode(t) { if (typeof document !== 'undefined') { var ta = document.createElement('textarea'); ta.innerHTML = t; return ta.value; } return t.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#x27;|&#39;/g, "'").replace(/&amp;/g, '&'); }

  /* ---- Change Radar: what changed since you last looked (same rules as the Python browser) ---- */
  function rnorm(l) { return l.replace(/\d+/g, '#'); }
  function radarCompare(oldT, newT) {
    var ln = function (t) { return String(t || '').split(/\r?\n/).map(function (l) { return l.trim(); }).filter(Boolean); }, a = ln(oldT), b = ln(newT), sa = {}, sb = {};
    a.forEach(function (x) { sa[x] = 1; }); b.forEach(function (x) { sb[x] = 1; });
    var add = b.filter(function (x) { return !sa[x]; }), rem = a.filter(function (x) { return !sb[x]; }), na = {};
    rem.forEach(function (x) { na[rnorm(x)] = (na[rnorm(x)] || 0) + 1; });
    var realAdd = [], numeric = 0;
    add.forEach(function (x) { var k = rnorm(x); if ((na[k] || 0) > 0 && k !== x) { na[k]--; numeric++; } else realAdd.push(x); });
    var realRem = [], used = {};
    rem.forEach(function (x) { var k = rnorm(x), matched = add.filter(function (y) { return rnorm(y) === k; }).length; if (matched && (used[k] || 0) < matched && k !== x) used[k] = (used[k] || 0) + 1; else realRem.push(x); });
    return { added: realAdd, removed: realRem, numeric: numeric };
  }
  function radarReport(old, newText) {
    var c = radarCompare(old.text, newText), w = new Date(old.ts * 1000), when = isoLocal(w).slice(0, 16);
    var extra = c.numeric ? '\n(' + c.numeric + ' line(s) changed only in numbers, e.g. counters or times - not listed.)' : '';
    if (!c.added.length && !c.removed.length) return 'No real change since you remembered this page on ' + when + '.' + extra;
    var lst = function (arr, sg) { var o = arr.slice(0, 60).map(function (l) { return '  ' + sg + ' ' + l.slice(0, 200); }); if (arr.length > 60) o.push('  ... ' + (arr.length - 60) + ' more'); return o; };
    return ['Changes since ' + when + ':  +' + c.added.length + ' new line(s), -' + c.removed.length + ' removed line(s)\n', 'NEW:'].concat(lst(c.added, '+'), ['', 'REMOVED:'], lst(c.removed, '-')).join('\n') + extra;
  }
  function radarKey(url) { try { var u = new URL(url); return (u.host + u.pathname).toLowerCase().replace(/\/+$/, ''); } catch (e) { return url; } }
  function xrayReport(d) {
    var score = 100, notes = [], tr = (d.trackers || []).length, th = (d.third || []).length;
    if (!d.https) { score -= 30; notes.push('Page is not encrypted (http).'); }
    score -= Math.min(40, tr * 8); score -= Math.min(20, th);
    if (d.hidden_iframes) { score -= 8; notes.push(d.hidden_iframes + ' hidden frame(s): invisible boxes that load other sites.'); }
    if ((d.cross_forms || []).length) { score -= 10; notes.push(d.cross_forms.length + ' form(s) send what you type to ANOTHER site.'); }
    if ((d.fingerprint_hints || []).length) { score -= Math.min(10, 3 * d.fingerprint_hints.length); notes.push('Inline scripts mention: ' + d.fingerprint_hints.join(', ') + ' (possible fingerprinting).'); }
    if (d.pixels) { score -= Math.min(10, d.pixels * 2); notes.push(d.pixels + ' 1x1 tracking pixel(s).'); }
    score = Math.max(0, score);
    var label = score >= 85 ? 'Clean' : score >= 65 ? 'Okay' : score >= 40 ? 'Busy' : 'Heavy tracking', hosts = d.hosts || {};
    var top = Object.keys(hosts).filter(function (k) { return (d.third || []).indexOf(k) >= 0; }).sort(function (x, y) { return hosts[y] - hosts[x]; }).slice(0, 15);
    var o = ['Page X-Ray for ' + d.host, 'Privacy score: ' + score + ' / 100  (' + label + ')', '', 'Requests made by this page: ' + (d.requests || 0) + '   Scripts: ' + (d.scripts || 0) + ' (' + (d.ext_scripts || 0) + ' from other sites)',
      'Other sites it talks to: ' + th + '    Known trackers among them: ' + tr, 'Frames: ' + (d.iframes || 0) + ' (hidden: ' + (d.hidden_iframes || 0) + ')   Cookies readable by scripts: ' + (d.cookies_visible || 0) + '   Local storage entries: ' + (d.local_storage || 0), 'Password fields on page: ' + (d.pw_fields || 0), ''];
    if (notes.length) o = o.concat(['Warnings:'], notes.map(function (n) { return '  ! ' + n; }), ['']);
    if (tr) o = o.concat(['Known trackers:'], d.trackers.map(function (k) { return '  x ' + k; }), ['']);
    if (top.length) o = o.concat(['Other sites (requests):'], top.map(function (k) { return '  ' + pad(k, 40) + ' ' + hosts[k]; }));
    o.push('', 'Note: this counts what the page loaded so far, as seen from inside the page. It runs on your computer; nothing is sent anywhere.');
    return o.join('\n');
  }

  T['Math solver'] = function (a) {
    var s = String(a || '').trim();
    if (!s) return 'Enter an expression or quad a b c';
    if (/^quad\s+/i.test(s)) {
      var ns = (s.match(/-?\d+(?:\.\d+)?/g) || []).map(Number);
      if (ns.length < 3) return 'Usage: quad a b c';
      var qa = ns[0], qb = ns[1], qc = ns[2];
      if (!qa) return qb ? ('x = ' + (-qc / qb)) : 'Not an equation';
      var d = qb * qb - 4 * qa * qc;
      if (d > 0) return 'Discriminant = ' + d + '\nx1 = ' + ((-qb + Math.sqrt(d)) / (2 * qa)) + '\nx2 = ' + ((-qb - Math.sqrt(d)) / (2 * qa));
      if (d === 0) return 'Discriminant = 0\nx = ' + (-qb / (2 * qa));
      var rp = -qb / (2 * qa), ip = Math.sqrt(-d) / (2 * qa);
      return 'Complex roots:\nx1 = ' + rp + ' + ' + ip + 'i\nx2 = ' + rp + ' - ' + ip + 'i';
    }
    var expr = s.replace(/\^/g, '**').replace(/\bsqrt\b/g, 'Math.sqrt').replace(/\bsin\b/g, 'Math.sin').replace(/\bcos\b/g, 'Math.cos').replace(/\btan\b/g, 'Math.tan').replace(/\babs\b/g, 'Math.abs').replace(/\bpi\b/gi, 'Math.PI');
    if (/[^0-9a-zA-Z_+\-*/().,\s]/.test(expr)) return 'Unsupported characters';
    try { return s + ' = ' + Function('"use strict";return (' + expr + ')')(); } catch (e) { return 'Error: ' + e.message; }
  };
  T['Data URI maker'] = function (a, b) {
    var mime = String(b || 'text/plain').trim() || 'text/plain';
    var bytes = enc.encode(String(a || ''));
    var bin = ''; bytes.forEach(function (x) { bin += String.fromCharCode(x); });
    return 'data:' + mime + ';charset=utf-8;base64,' + btoa(bin);
  };

  async function run(name, a, b) { var f = T[name]; if (!f) throw new Error('unknown tool ' + name); return String(await f(a, b)); }
  return { run: run, names: Object.keys(T), md5: md5, hashAll: hashAll, radarCompare: radarCompare, radarReport: radarReport, radarKey: radarKey, xrayReport: xrayReport };
});
