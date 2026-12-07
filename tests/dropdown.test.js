// every dropdown: scrolls both axes in a tiny window, has an x close button, Esc closes.  node tests/dropdown.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 320, height: 300 } }); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { window.__c = []; window.cefQuery = ({ request, onSuccess }) => { window.__c.push(JSON.parse(request)); onSuccess('{}'); }; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'chrome.html')); await p.waitForTimeout(300);
  await p.evaluate(() => sps.emit('state', { tabs: [1, 2].map(i => ({ id: i, title: 'T' + i, url: 'https://x/' + i, active: i === 1 })), groups: {}, bookmarked: false }));
  await p.waitForTimeout(100);
  await p.evaluate(() => openDrop('t', Array.from({ length: 40 }, (_, i) => '<div class="it"><span>' + 'very long item '.repeat(8) + i + '</span></div>').join('')));
  assert.ok(await p.locator('#drop .dx').isVisible(), 'close button visible');
  const m = await p.evaluate(() => { const d = document.getElementById('drop'); d.scrollTop = 99999; d.scrollLeft = 99999; return { sh: d.scrollHeight > d.clientHeight, sw: d.scrollWidth > d.clientWidth, st: d.scrollTop, sl: d.scrollLeft, ox: getComputedStyle(d).overflowX, oy: getComputedStyle(d).overflowY }; });
  assert.ok(m.sh && m.sw && m.st > 0 && m.sl > 0 && m.ox === 'auto' && m.oy === 'auto', JSON.stringify(m));
  assert.ok(await p.locator('#drop .dx').isVisible(), 'x stays pinned while scrolled');
  await p.click('#drop .dx'); assert.strictEqual(await p.locator('#drop.on').count(), 0);
  await p.locator('.tab[data-id="2"]').click({ button: 'right' }); await p.waitForSelector('#drop .dx');
  await p.keyboard.press('Escape'); assert.strictEqual(await p.locator('#drop.on').count(), 0);
  assert.deepStrictEqual(errs, []); console.log('dropdown ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
