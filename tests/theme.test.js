// Theme settings reach the UI pages through anim.js.  node tests/theme.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { window.cefQuery = ({ request, onSuccess }) => onSuccess('{}'); });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'newtab.html')); await p.waitForTimeout(200);
  const bg = () => p.evaluate(() => getComputedStyle(document.documentElement).getPropertyValue('--bar').trim() + '|' + getComputedStyle(document.documentElement).getPropertyValue('--acc').trim());
  await p.evaluate(() => SPSAnim.apply({ dark_mode: true })); assert.ok((await bg()).startsWith('#24262c'), 'dark ' + await bg());
  await p.evaluate(() => SPSAnim.apply({ theme: 'Ocean', follow_system_dark_mode: false })); assert.ok((await bg()).startsWith('#f4fafe'), 'ocean ' + await bg());
  await p.evaluate(() => SPSAnim.apply({ theme: 'Midnight', follow_system_dark_mode: false })); assert.ok((await bg()).startsWith('#121a30'), 'midnight');
  await p.evaluate(() => SPSAnim.apply({ accent_color: '#ff0000', compact_mode: true, font_size: 20 })); assert.ok((await bg()).endsWith('#ff0000')); assert.strictEqual(await p.evaluate(() => document.documentElement.dataset.compact), '1');
  assert.strictEqual(await p.evaluate(() => document.documentElement.style.fontSize), '16.3px');
  assert.deepStrictEqual(errs, []); console.log('theme ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
