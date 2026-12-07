// history/bookmarks multi-select with a fake bridge.  node tests/multilist.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { window.__sent = []; const store = { history: [1,2,3,4,5].map(i => ({ url: 'https://s' + (i % 2) + '.com/p' + i, title: 'Page ' + i, ts: 1700000000 + i })), bookmarks: [{ url: 'https://a.com/', title: 'A' }, { url: 'https://b.com/', title: 'B' }] };
    window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); let r = {}; window.__sent.push(m);
      if (m.cmd === 'storeGet') r = { value: store[m.key] }; if (m.cmd === 'storeSet') store[m.key] = m.value; onSuccess(JSON.stringify(r)); }; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300);
  await p.evaluate(() => show('history')); await p.waitForSelector('#hl .row');
  assert.strictEqual(await p.locator('#hl .mchk').count(), 5);
  await p.locator('#hl .row').nth(0).locator('.mchk').click();
  await p.locator('#hl .row').nth(3).locator('.mchk').click({ modifiers: ['Shift'] });
  assert.strictEqual(await p.locator('#hl .row.sel').count(), 4);
  assert.ok(/4 selected/.test(await p.locator('.mbar').textContent()));
  await p.click('.mbar [data-m=none]'); assert.strictEqual(await p.locator('#hl .row.sel').count(), 0);
  await p.locator('#hl .row').nth(1).click({ modifiers: ['Control'] }); await p.locator('#hl .row').nth(2).click();
  assert.strictEqual(await p.locator('#hl .row.sel').count(), 2);
  await p.click('.mbar [data-m=del]'); await p.waitForFunction(() => document.querySelectorAll('#hl .row').length === 3);
  await p.evaluate(() => show('bookmarks')); await p.waitForSelector('#bl .row');
  await p.keyboard.press('Control+a'); assert.strictEqual(await p.locator('#bl .row.sel').count(), 2);
  await p.click('.mbar [data-m=del]'); await p.waitForFunction(() => !document.querySelector('#bl .row'));
  await p.evaluate(() => store.set('reading', [{url:'https://r1.com/',title:'R1'},{url:'https://r2.com/',title:'R2'}]).then(() => show('reading'))); await p.waitForSelector('#rl .row');
  await p.locator('#rl .row').nth(0).locator('.mchk').click(); await p.click('.mbar [data-m=del]'); await p.waitForFunction(() => document.querySelectorAll('#rl .row').length === 1);
  assert.deepStrictEqual(errs, []); console.log('multilist ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
