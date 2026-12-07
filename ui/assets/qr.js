/* QR code encoder for "Send tab": byte mode, error correction level M, versions 1-40, all eight masks tried (lowest penalty wins).
   Pure JavaScript, no network, no library.  tests/qr.test.js draws codes with this file and decodes them with jsQR (the decoder the Android app bundles). */
(function (w) {
  "use strict";
  var MAX_BYTES = 1800;   // larger texts are not reliably scannable (same limit as the Python browser)
  /* level M: [EC codewords per block, blocks in group 1, data codewords per block in group 1, blocks in group 2, data codewords per block in group 2] */
  var EC = [null,
    [10, 1, 16, 0, 0], [16, 1, 28, 0, 0], [26, 1, 44, 0, 0], [18, 2, 32, 0, 0], [24, 2, 43, 0, 0], [16, 4, 27, 0, 0], [18, 4, 31, 0, 0], [22, 2, 38, 2, 39], [22, 3, 36, 2, 37], [26, 4, 43, 1, 44],
    [30, 1, 50, 4, 51], [22, 6, 36, 2, 37], [22, 8, 37, 1, 38], [24, 4, 40, 5, 41], [24, 5, 41, 5, 42], [28, 7, 45, 3, 46], [28, 10, 46, 1, 47], [26, 9, 43, 4, 44], [26, 3, 44, 11, 45], [26, 3, 41, 13, 42],
    [26, 17, 42, 0, 0], [28, 17, 46, 0, 0], [28, 4, 47, 14, 48], [28, 6, 45, 14, 46], [28, 8, 47, 13, 48], [28, 19, 46, 4, 47], [28, 22, 45, 3, 46], [28, 3, 45, 23, 46], [28, 21, 45, 7, 46], [28, 19, 47, 10, 48],
    [28, 2, 46, 29, 47], [28, 10, 46, 23, 47], [28, 14, 46, 21, 47], [28, 14, 46, 23, 47], [28, 12, 47, 26, 48], [28, 6, 47, 34, 48], [28, 29, 46, 14, 47], [28, 13, 46, 32, 47], [28, 40, 47, 7, 48], [28, 18, 47, 31, 48]];

  function dataCodewords(v) { var e = EC[v]; return e[1] * e[2] + e[3] * e[4]; }
  function utf8(text) { return Array.prototype.slice.call(new TextEncoder().encode(String(text))); }

  /* ---------- Reed-Solomon over GF(256), polynomial 0x11D ---------- */
  var EXP = new Array(512), LOG = new Array(256);
  (function () { var x = 1; for (var i = 0; i < 255; i++) { EXP[i] = x; LOG[x] = i; x <<= 1; if (x & 256) x ^= 0x11D; } for (i = 255; i < 512; i++) EXP[i] = EXP[i - 255]; })();
  function gmul(a, b) { return a && b ? EXP[LOG[a] + LOG[b]] : 0; }
  function rsGenerator(deg) {
    var g = [1];
    for (var i = 0; i < deg; i++) { var n = new Array(g.length + 1).fill(0); for (var j = 0; j < g.length; j++) { n[j] ^= g[j]; n[j + 1] ^= gmul(g[j], EXP[i]); } g = n; }
    return g;   // highest power first, leading 1
  }
  function rsRemainder(data, deg) {
    var g = rsGenerator(deg), r = new Array(deg).fill(0);
    data.forEach(function (b) {
      var f = b ^ r[0]; r.shift(); r.push(0);
      for (var i = 0; i < deg; i++) r[i] ^= gmul(g[i + 1], f);
    });
    return r;
  }

  /* ---------- bit stream -> codewords (data + error correction, interleaved) ---------- */
  function buildCodewords(bytes, v) {
    var bits = [], cap = dataCodewords(v) * 8;
    function put(val, n) { for (var i = n - 1; i >= 0; i--) bits.push((val >>> i) & 1); }
    put(4, 4); put(bytes.length, v < 10 ? 8 : 16);
    bytes.forEach(function (b) { put(b, 8); });
    put(0, Math.min(4, cap - bits.length));
    while (bits.length % 8) bits.push(0);
    for (var pad = 0xEC; bits.length < cap; pad ^= 0xEC ^ 0x11) put(pad, 8);
    var data = []; for (var i = 0; i < bits.length; i += 8) { var x = 0; for (var j = 0; j < 8; j++) x = (x << 1) | bits[i + j]; data.push(x); }
    var e = EC[v], blocks = [], pos = 0;
    for (var b = 0; b < e[1] + e[3]; b++) { var n = b < e[1] ? e[2] : e[4]; blocks.push(data.slice(pos, pos + n)); pos += n; }
    var ecs = blocks.map(function (bl) { return rsRemainder(bl, e[0]); }), out = [], maxLen = e[3] ? e[4] : e[2];
    for (i = 0; i < maxLen; i++) blocks.forEach(function (bl) { if (i < bl.length) out.push(bl[i]); });
    for (i = 0; i < e[0]; i++) ecs.forEach(function (bl) { out.push(bl[i]); });
    return out;
  }

  /* ---------- matrix ---------- */
  function alignPositions(v) {
    if (v === 1) return [];
    var n = Math.floor(v / 7) + 2, size = 17 + 4 * v, step = v === 32 ? 26 : Math.ceil((v * 4 + 4) / (n * 2 - 2)) * 2, r = [6];
    for (var p = size - 7; r.length < n; p -= step) r.splice(1, 0, p);
    return r;
  }
  function Grid(v) {
    this.v = v; this.size = 17 + 4 * v;
    this.m = []; this.fn = [];
    for (var y = 0; y < this.size; y++) { this.m.push(new Array(this.size).fill(false)); this.fn.push(new Array(this.size).fill(false)); }
  }
  Grid.prototype.set = function (x, y, dark) { if (x >= 0 && y >= 0 && x < this.size && y < this.size) { this.m[y][x] = !!dark; this.fn[y][x] = true; } };
  Grid.prototype.finder = function (cx, cy) { for (var dy = -4; dy <= 4; dy++) for (var dx = -4; dx <= 4; dx++) { var d = Math.max(Math.abs(dx), Math.abs(dy)); this.set(cx + dx, cy + dy, d !== 2 && d !== 4); } };
  Grid.prototype.align = function (cx, cy) { for (var dy = -2; dy <= 2; dy++) for (var dx = -2; dx <= 2; dx++) this.set(cx + dx, cy + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1); };
  Grid.prototype.formatBits = function (mask) {
    var data = mask, rem = data, i;   // level M = 00
    for (i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
    var bits = ((data << 10) | rem) ^ 0x5412, bit = function (k) { return ((bits >>> k) & 1) !== 0; }, s = this.size;
    for (i = 0; i <= 5; i++) this.set(8, i, bit(i));
    this.set(8, 7, bit(6)); this.set(8, 8, bit(7)); this.set(7, 8, bit(8));
    for (i = 9; i < 15; i++) this.set(14 - i, 8, bit(i));
    for (i = 0; i < 8; i++) this.set(s - 1 - i, 8, bit(i));
    for (i = 8; i < 15; i++) this.set(8, s - 15 + i, bit(i));
    this.set(8, s - 8, true);
  };
  Grid.prototype.functionPatterns = function () {
    var s = this.size, i;
    for (i = 0; i < s; i++) { this.set(6, i, i % 2 === 0); this.set(i, 6, i % 2 === 0); }
    this.finder(3, 3); this.finder(s - 4, 3); this.finder(3, s - 4);
    var ap = alignPositions(this.v), last = ap.length - 1;
    for (var a = 0; a < ap.length; a++) for (var b = 0; b < ap.length; b++) { if ((a === 0 && b === 0) || (a === 0 && b === last) || (a === last && b === 0)) continue; this.align(ap[a], ap[b]); }
    this.formatBits(0);
    if (this.v >= 7) {
      var rem = this.v; for (i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >>> 11) * 0x1F25);
      var bits = (this.v << 12) | rem;
      for (i = 0; i < 18; i++) { var d = ((bits >>> i) & 1) !== 0, p = s - 11 + i % 3, q = Math.floor(i / 3); this.set(p, q, d); this.set(q, p, d); }
    }
  };
  Grid.prototype.place = function (cw) {
    var s = this.size, i = 0, total = cw.length * 8;
    for (var right = s - 1; right >= 1; right -= 2) {
      if (right === 6) right = 5;
      for (var vert = 0; vert < s; vert++) for (var j = 0; j < 2; j++) {
        var x = right - j, up = ((right + 1) & 2) === 0, y = up ? s - 1 - vert : vert;
        if (!this.fn[y][x] && i < total) { this.m[y][x] = ((cw[i >>> 3] >>> (7 - (i & 7))) & 1) !== 0; i++; }
      }
    }
  };
  function maskBit(mask, x, y) {
    switch (mask) {
      case 0: return (x + y) % 2 === 0; case 1: return y % 2 === 0; case 2: return x % 3 === 0; case 3: return (x + y) % 3 === 0;
      case 4: return (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0; case 5: return x * y % 2 + x * y % 3 === 0;
      case 6: return (x * y % 2 + x * y % 3) % 2 === 0; default: return ((x + y) % 2 + x * y % 3) % 2 === 0;
    }
  }
  Grid.prototype.applyMask = function (mask) { for (var y = 0; y < this.size; y++) for (var x = 0; x < this.size; x++) if (!this.fn[y][x] && maskBit(mask, x, y)) this.m[y][x] = !this.m[y][x]; };
  Grid.prototype.penalty = function () {
    var s = this.size, m = this.m, p = 0, x, y, k, dark = 0;
    var P1 = [1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0], P2 = [0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1];
    function line(get) {
      var run = 1, i, j, hit;
      for (i = 1; i <= s; i++) {
        if (i < s && get(i) === get(i - 1)) run++; else { if (run >= 5) p += 3 + run - 5; run = 1; }
      }
      for (i = 0; i + 11 <= s; i++) {
        hit = 1; for (j = 0; j < 11 && hit; j++) if ((get(i + j) ? 1 : 0) !== P1[j]) hit = 0; if (hit) p += 40;
        hit = 1; for (j = 0; j < 11 && hit; j++) if ((get(i + j) ? 1 : 0) !== P2[j]) hit = 0; if (hit) p += 40;
      }
    }
    for (y = 0; y < s; y++) (function (yy) { line(function (i) { return m[yy][i]; }); })(y);
    for (x = 0; x < s; x++) (function (xx) { line(function (i) { return m[i][xx]; }); })(x);
    for (y = 0; y < s - 1; y++) for (x = 0; x < s - 1; x++) if (m[y][x] === m[y][x + 1] && m[y][x] === m[y + 1][x] && m[y][x] === m[y + 1][x + 1]) p += 3;
    for (y = 0; y < s; y++) for (x = 0; x < s; x++) if (m[y][x]) dark++;
    k = Math.ceil(Math.abs(dark * 20 - s * s * 10) / (s * s)) - 1;
    return p + Math.max(0, k) * 10;
  };

  /** Returns the module matrix (array of rows of booleans, true = dark). Throws Error("too long") when the text does not fit version 40. */
  function matrix(text) {
    var bytes = utf8(text), v = 1;
    for (; v <= 40; v++) if (4 + (v < 10 ? 8 : 16) + bytes.length * 8 <= dataCodewords(v) * 8) break;
    if (v > 40) throw new Error("too long");
    var g = new Grid(v); g.functionPatterns(); g.place(buildCodewords(bytes, v));
    var best = 0, bestP = Infinity;
    for (var mk = 0; mk < 8; mk++) { g.applyMask(mk); g.formatBits(mk); var p = g.penalty(); if (p < bestP) { bestP = p; best = mk; } g.applyMask(mk); }
    g.applyMask(best); g.formatBits(best);
    return g.m;
  }

  /** SVG markup of the code (white quiet zone of 4 modules, crisp edges). */
  function svg(text, px, border) {
    var m = matrix(text), b = border == null ? 4 : border, n = m.length + 2 * b, d = "";
    m.forEach(function (row, y) { var x = 0; while (x < row.length) { if (!row[x]) { x++; continue; } var s = x; while (x < row.length && row[x]) x++; d += "M" + (s + b) + " " + (y + b) + "h" + (x - s) + "v1h-" + (x - s) + "z"; } });
    px = px || 280;
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ' + n + " " + n + '" width="' + px + '" height="' + px + '" shape-rendering="crispEdges" role="img" aria-label="QR code"><rect width="' + n + '" height="' + n + '" fill="#fff"/><path d="' + d + '" fill="#000"/></svg>';
  }
  /** Draws the code on a canvas element (whole-pixel modules) and returns the canvas. */
  function draw(canvas, text, px, border) {
    var m = matrix(text), b = border == null ? 4 : border, n = m.length + 2 * b, cell = Math.max(2, Math.floor((px || 280) / n));
    canvas.width = canvas.height = cell * n;
    var c = canvas.getContext("2d"); c.fillStyle = "#fff"; c.fillRect(0, 0, canvas.width, canvas.height); c.fillStyle = "#000";
    m.forEach(function (row, y) { row.forEach(function (v, x) { if (v) c.fillRect((x + b) * cell, (y + b) * cell, cell, cell); }); });
    return canvas;
  }
  /** Web links (http/https) from pasted text: one per line or comma separated; anything else is ignored. */
  function splitUrls(text) {
    var out = [];
    String(text || "").replace(/,/g, "\n").split(/\r?\n/).forEach(function (l) { l = l.trim(); if (/^https?:\/\//i.test(l)) out.push(l); });
    return out;
  }
  w.SPSQR = { matrix: matrix, svg: svg, draw: draw, splitUrls: splitUrls, MAX_BYTES: MAX_BYTES, byteLength: function (t) { return utf8(t).length; } };
})(typeof window !== "undefined" ? window : this);
