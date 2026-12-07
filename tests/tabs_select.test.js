// chrome.html multi-select: ctrl/shift click, bulk menu sends tabsBulk.  node tests/tabs_select.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { window.__c = []; window.cefQuery = ({ request, onSuccess }) => { window.__c.push(JSON.parse(request)); onSuccess('{}'); }; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'chrome.html')); await p.waitForTimeout(300);
  await p.evaluate(() => sps.emit('state', { tabs: [1, 2, 3, 4].map(i => ({ id: i, title: 'T' + i, url: 'https://x/' + i, active: i === 1 })), groups: {}, bookmarked: false }));
  await p.waitForTimeout(200);
  const tab = i => p.locator('.tab[data-id="' + i + '"]');
  await tab(2).click({ modifiers: ['Control'] }); await tab(4).click({ modifiers: ['Control'] });
  assert.strictEqual(await p.locator('.tab.sel').count(), 2);
  await tab(2).click({ modifiers: ['Shift'] }); assert.strictEqual(await p.locator('.tab.sel').count(), 3);
  await tab(2).click({ button: 'right' }); await p.waitForSelector('#drop .it[data-a=pin]');
  await p.click('#drop [data-a=mute]');
  const c = await p.evaluate(() => window.__c.filter(x => x.cmd === 'tabsBulk').pop()); assert.ok(c && c.action === 'mute' && c.ids.length === 3, JSON.stringify(c));
  await tab(1).click(); assert.strictEqual(await p.locator('.tab.sel').count(), 0);
  await tab(3).click({ button: 'right' }); await p.waitForSelector('#drop [data-a=tabNewWindow]');
  assert.deepStrictEqual(errs, []); console.log('tab multi-select ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
