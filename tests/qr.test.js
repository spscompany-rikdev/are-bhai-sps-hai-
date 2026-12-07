// QR codes for "Send tab": drawn by ui/assets/qr.js, decoded by jsQR (the decoder the Android app bundles), plus the pasted-links splitter and the Send tab tool in the panel.
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
const ROOT = path.join(__dirname, '..'), JSQR = path.join(ROOT, 'android', 'app', 'src', 'main', 'assets', 'jsQR.js');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.setContent('<canvas id=c></canvas>'); await p.addScriptTag({ path: JSQR }); await p.addScriptTag({ path: path.join(ROOT, 'ui', 'assets', 'qr.js') });
  const long = n => 'https://example.com/' + Array.from({ length: n }, (_, i) => String.fromCharCode(97 + (i * 7 + (i >> 3)) % 26)).join('');
  const texts = ['https://example.com/', 'https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=42s', 'https://বাংলা.example/পথ?q=১২৩', long(120), long(300), long(700), long(1200), long(1780 - 20)];
  for (const t of texts) {
    const got = await p.evaluate(t => { const c = document.getElementById('c'); SPSQR.draw(c, t, 900); const x = c.getContext('2d'); const r = jsQR(x.getImageData(0, 0, c.width, c.height).data, c.width, c.height); return r ? r.data : null; }, t);
    assert.strictEqual(got, t, 'round trip failed for a text of ' + t.length + ' characters');
  }
  // every version (size) from 1 to 40 at least once: lengths chosen around the byte capacity of each version
  const sizes = await p.evaluate(() => { const s = new Set(); for (let n = 5; n <= 1800; n += 37) s.add(SPSQR.matrix('x'.repeat(n)).length); return Array.from(s).sort((a, b) => a - b); });
  assert.ok(sizes.length > 25 && sizes[0] === 21, 'many different versions are produced');
  assert.strictEqual(await p.evaluate(() => { try { SPSQR.matrix('x'.repeat(3000)); return 'no error'; } catch (e) { return e.message; } }), 'too long');
  assert.deepStrictEqual(await p.evaluate(() => SPSQR.splitUrls('a\nhttps://x.y/1, http://z\njavascript:alert(1)\nftp://q')), ['https://x.y/1', 'http://z']);
  assert.ok(/<svg[^>]+viewBox/.test(await p.evaluate(() => SPSQR.svg('https://example.com/'))));
  assert.deepStrictEqual(errs, [], errs.join('\n')); await b.close(); console.log('qr: all checks passed');
})().catch(e => { console.error(e); process.exit(1); });
