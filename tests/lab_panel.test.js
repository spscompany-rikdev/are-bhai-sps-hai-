// panel.html Lab view: text tool, xray, Change Radar, checksum, timer, with a fake bridge.  node tests/lab_panel.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert'); const fs = require('fs'), os = require('os');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => { let store = {}; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); let r = {};
    if (m.cmd === 'pageText') r = { text: 'line one\n5 comments', url: 'https://ex.com/a' }; if (m.cmd === 'storeGet') r = { value: store[m.key] }; if (m.cmd === 'storeSet') store[m.key] = m.value; onSuccess(JSON.stringify(r)); }; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300); await p.evaluate(() => show('lab')); await p.waitForSelector('.tool');
  assert.ok(await p.locator('.tool').count() >= 95, 'tools: ' + await p.locator('.tool').count());
  await p.click('[data-tx]:has-text("Roman numerals")'); await p.click('#go'); await p.waitForFunction(() => document.getElementById('res').textContent === 'MMXXVI');
  await p.click('[data-ex=radar_remember]'); await p.waitForTimeout(200); await p.click('[data-ex=radar_check]'); await p.waitForFunction(() => /No real change/.test(document.getElementById('out').textContent));
  const td = fs.mkdtempSync(path.join(os.tmpdir(), 'sps-lab-')); const f = path.join(td, 'ck.txt'); fs.writeFileSync(f, 'abc'); await p.click('[data-ex=checksum]'); await p.setInputFiles('#cf', f); await p.fill('#ce', 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'); await p.click('#cg');
  await p.waitForFunction(() => /MATCH/.test(document.getElementById('cr').textContent));
  await p.click('[data-ex=timer]'); await p.click('#t2'); await p.waitForFunction(() => document.getElementById('tl').textContent !== '00:00', null, { timeout: 3000 });
  fs.rmSync(td, { recursive: true, force: true });
  assert.deepStrictEqual(errs, []); console.log('lab panel ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
