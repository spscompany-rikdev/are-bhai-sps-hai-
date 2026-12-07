// sps://tools page against a mocked bridge: every section renders and sends the right command.
const { chromium } = require('playwright'); const assert = require('assert'); const path = require('path');
(async () => {
  const b = await chromium.launch(); const errs = [];
  const p = await b.newPage(); p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => {
    window.__log = [];
    const R = { mediaList: { items: [{ id: 3, title: 'Song', playing: true, muted: false, speed: 1 }] }, priceList: { items: [{ url: 'https://s.example/p', title: 'Shoe', first: 50, last: 40, prev: 50, cur: 'USD' }] },
      historyGroups: { total: 2, groups: [{ host: 'a.example', count: 2, items: [{ url: 'https://a.example/', title: 'A' }] }] }, browserImportList: { browsers: [{ name: 'Chrome', path: '/x/Bookmarks' }] },
      internalsInfo: { chromium: '1.2', cef: '3', app: '1', dataDir: '/d', memoryMb: 200, tabs: 2, sleeping: 0, frozen: 0, net: { dns_mode: 'auto' }, sync: {}, policy: {}, bookmarks: 1, history: 2, extensions: 0, siteRules: 0, hsts: 0 },
      mediaControl: { ok: true }, priceRemove: { ok: true }, backupExport: { path: '/b.json' }, browserImport: { ok: true, added: 4 }, historyExport: { path: '/h.json' }, uiSettings: {} };
    window.cefQuery = o => { const m = JSON.parse(o.request); window.__log.push(m); setTimeout(() => o.onSuccess(JSON.stringify(R[m.cmd] || {})), 0); return 1; };
  });
  await p.goto('file://' + path.resolve(__dirname, '../ui/pages/tools.html')); await p.waitForTimeout(300);
  assert.ok((await p.innerText('#body')).includes('Song'), 'media row');
  await p.click('#body [data-a=pause]'); await p.waitForTimeout(100);
  const log = () => p.evaluate(() => window.__log);
  assert.ok((await log()).some(m => m.cmd === 'mediaControl' && m.action === 'pause' && m.id === 3), 'pause sent');
  await p.click('nav [data-s=prices]'); await p.waitForTimeout(150); assert.ok((await p.innerText('#body')).includes('Shoe'), 'price row: ' + (await p.innerText('#body')) + errs.join());
  await p.click('[data-r]'); await p.waitForTimeout(100); assert.ok((await log()).some(m => m.cmd === 'priceRemove'), 'remove sent');
  await p.click('nav [data-s=journeys]'); await p.waitForTimeout(150); assert.ok((await p.innerText('#body')).includes('a.example'), 'journey');
  await p.click('[data-f=html]'); await p.waitForTimeout(100); assert.ok((await log()).some(m => m.cmd === 'historyExport' && m.format === 'html'), 'export sent');
  await p.click('nav [data-s=backup]'); await p.click('#ex'); await p.waitForTimeout(100); assert.ok((await log()).some(m => m.cmd === 'backupExport'), 'backup sent');
  await p.click('nav [data-s=import]'); await p.waitForTimeout(150); await p.click('[data-p="0"]'); await p.waitForTimeout(100); assert.ok((await log()).some(m => m.cmd === 'browserImport' && m.path === '/x/Bookmarks'), 'import sent');
  await p.click('nav [data-s=internals]'); await p.waitForTimeout(150); assert.ok((await p.innerText('#body')).includes('200 MB'), 'internals');
  assert.deepStrictEqual(errs, []); console.log('tools page ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
