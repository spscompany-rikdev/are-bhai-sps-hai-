// sps://profiles page against a mocked bridge: cards, switch, add and remove.
const { chromium } = require('playwright'); const assert = require('assert'); const path = require('path');
(async () => {
  const b = await chromium.launch(); const errs = [];
  const p = await b.newPage(); p.on('pageerror', e => errs.push(e.message)); p.on('dialog', d => d.accept());
  await p.addInitScript(() => {
    window.__log = [];
    const R = { profileList: { profiles: ['Default', 'Work'], active: 'Default' }, profileSwitch: { ok: true }, profileCreate: { ok: true }, profileDelete: { ok: true } };
    window.cefQuery = o => { const m = JSON.parse(o.request); window.__log.push(m); setTimeout(() => o.onSuccess(JSON.stringify(R[m.cmd] || {})), 0); return 1; };
  });
  await p.goto('file://' + path.resolve(__dirname, '../ui/pages/profiles.html')); await p.waitForTimeout(300);
  const log = () => p.evaluate(() => window.__log);
  assert.strictEqual(await p.locator('.card[data-n]').count(), 2, 'two profile cards');
  assert.ok((await p.innerText('#grid')).includes('Work'), 'Work shown');
  await p.click('.card[data-n="Work"]'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'profileSwitch' && m.name === 'Work'), 'switch sent');
  await p.click('#addc'); await p.fill('#nn', 'Travel'); await p.click('#mk'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'profileCreate' && m.name === 'Travel'), 'create sent');
  await p.click('[data-d="Work"]'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'profileDelete' && m.name === 'Work'), 'delete sent');
  assert.strictEqual(await p.locator('.card[data-n="Default"] .x').count(), 0, 'Default cannot be removed');
  assert.deepStrictEqual(errs, []); console.log('profiles page ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
