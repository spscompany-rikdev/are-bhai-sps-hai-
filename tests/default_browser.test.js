// sps://default-browser page against a mocked bridge: status, the three buttons and the reminder switch send the right commands.
const { chromium } = require('playwright'); const assert = require('assert'); const path = require('path');
(async () => {
  const b = await chromium.launch(); const errs = [];
  const p = await b.newPage(); p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => {
    window.__log = [];
    const info = { ok: true, supported: true, isDefault: false, registered: true, os: 'windows', current: 'Google Chrome', how: 'x', check: true, seen: false, message: 'SPS Browser is registered.', needsUserStep: true };
    window.cefQuery = o => { const m = JSON.parse(o.request); window.__log.push(m); setTimeout(() => o.onSuccess(JSON.stringify(info)), 0); return 1; };
  });
  await p.goto('file://' + path.resolve(__dirname, '../ui/pages/default_browser.html')); await p.waitForTimeout(300);
  const log = () => p.evaluate(() => window.__log);
  assert.ok((await p.innerText('#st')).includes('not your default'), 'status text');
  assert.ok((await p.innerText('#sd')).includes('Google Chrome'), 'current browser shown');
  assert.ok((await p.innerText('#steps')).includes('Windows'), 'windows steps');
  assert.ok((await log()).some(m => m.cmd === 'defaultBrowserInfo'), 'info asked');
  await p.click('#reg'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'defaultBrowserRegister'), 'register sent');
  await p.click('#set'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'defaultBrowserSet'), 'set sent');
  await p.click('#unreg'); await p.waitForTimeout(150);
  assert.ok((await log()).some(m => m.cmd === 'defaultBrowserUnregister'), 'unregister sent');
  await p.click('#chk'); await p.waitForTimeout(100);
  assert.ok((await log()).some(m => m.cmd === 'defaultBrowserCheck' && m.on === false), 'reminder switch sent');
  assert.deepStrictEqual(errs, []); console.log('default browser page ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
