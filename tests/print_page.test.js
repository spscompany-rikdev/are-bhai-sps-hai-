// ui/print.html with a fake bridge: options are sent as the C++ expects.  node tests/print_page.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { window.__calls = []; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); window.__calls.push(m);
    const R = { printInfo: { ok: true, title: 'T', url: 'https://a', area: '', os: 'linux', paper: 'Letter', margins: 'none', scale: 100, landscape: false, background: false, headers: true }, printers: { list: ['HP_1'] }, printPreview: { ok: true, url: 'about:blank' }, printSave: { ok: true, path: '/x.pdf' } }; onSuccess(JSON.stringify(R[m.cmd] || {})); }; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'print.html')); await p.waitForTimeout(600);
  assert.strictEqual(await p.inputValue('#paper'), 'Letter'); assert.strictEqual(await p.locator('#dest option').count(), 3); assert.strictEqual(await p.inputValue('#dest'), 'default');
  await p.selectOption('#dest', 'pdf');
  await p.selectOption('#paper', 'custom'); await p.fill('#pw', '5'); await p.selectOption('#lay', 'l'); await p.selectOption('#pgsel', 'range'); await p.fill('#pages', '1-2'); await p.check('#bg'); await p.selectOption('#mar', 'custom');
  await p.click('#go'); await p.waitForTimeout(300);
  const c = await p.evaluate(() => window.__calls.filter(x => x.cmd === 'printSave').pop());
  assert.ok(c && c.paper === 'custom' && c.paper_w === 5 && c.landscape === true && c.pages === '1-2' && c.background === true && c.margins === 'custom', JSON.stringify(c));
  await p.selectOption('#dest', 'HP_1'); assert.strictEqual(await p.isVisible('#rowcopies'), true); await p.fill('#copies', '3'); await p.click('#go'); await p.waitForTimeout(200);
  const d = await p.evaluate(() => window.__calls.filter(x => x.cmd === 'printDevice').pop()); assert.ok(d && d.printer === 'HP_1' && d.copies === 3, JSON.stringify(d));
  assert.deepStrictEqual(errs, []); console.log('print page ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
