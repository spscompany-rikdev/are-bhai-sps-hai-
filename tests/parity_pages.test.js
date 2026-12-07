// dashboard, tools pack + organizer, privacy guide, bookmark manager, recently closed, sync pages against a mocked bridge
const { chromium } = require('playwright'); const assert = require('assert'); const path = require('path');
(async () => {
  const b = await chromium.launch(); const errs = [];
  const mk = async (file, hash = '') => {
    const p = await b.newPage({ viewport: { width: 1100, height: 800 } }); p.on('pageerror', e => errs.push(file + ': ' + e.message)); p.on('dialog', d => d.accept('Folder'));
    await p.addInitScript(() => { window.__log = []; window.cefQuery = o => { const m = JSON.parse(o.request); window.__log.push(m);
      const tabs = [{ id: 1, title: 'A', url: 'https://a.example/', active: true }, { id: 2, title: 'B', url: 'https://b.example/', active: false }];
      const R = { getSettings: { adblock: true, sync_mode: 'folder', sync_folder: '/s', sync_encrypt: true }, stats: { blockedSession: 12, ads: 7, trackers: 3, crypto: 1, social: 1, other: 0 }, filterStats: { rules: 99 },
        taskList: { tabs }, storeGet: { value: [{ title: 'One', url: 'https://one.example/' }, { title: 'Two', url: 'https://two.example/', folder: 'Work' }] },
        profileList: { profiles: ['Default'], active: 'Default' }, internalsInfo: { app: '1', chromium: '2' }, errorLog: { text: 'boom' },
        closedList: { tabs: [{ i: 0, title: 'Gone', url: 'https://g.example/' }], windows: [{ i: 0, count: 2, first: 'https://w.example/' }] }, snapshotInfo: { count: 2, time: 1700000000 }, snapshotSave: { ok: true, message: 'saved' } };
      setTimeout(() => o.onSuccess(JSON.stringify(R[m.cmd] || {})), 0); return 1; }; });
    await p.goto('file://' + path.resolve(__dirname, '../ui/pages/' + file) + hash); await p.waitForTimeout(300); return p;
  };
  const log = p => p.evaluate(() => window.__log);
  let p = await mk('dashboard.html');
  assert.ok((await p.innerText('#v')).includes('Trackers'), 'privacy dashboard categories'); assert.ok((await p.innerText('#v')).includes('12'), 'blocked total');
  await p.click('[data-t=stats]'); await p.waitForTimeout(300); assert.ok((await p.innerText('#v')).includes('Open tabs'), 'stats page');
  await p.click('[data-t=crashes]'); await p.waitForTimeout(300); assert.ok((await p.innerText('#v')).includes('boom'), 'crash log shown');
  await p.click('[data-t=threat]'); await p.waitForTimeout(300); assert.ok((await p.innerText('#v')).toLowerCase().includes('attacks on the web engine'), 'threat watch tab');
  await p.click('#tw'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'threatWatchRun'), 'threat check sent');
  p = await mk('toolspack.html');
  assert.ok((await p.locator('.act .btn').count()) >= 30, 'tools pack buttons');
  await p.click('.btn:has-text("Close duplicate tabs")'); await p.waitForTimeout(150); assert.ok((await log(p)).some(m => m.cmd === 'closeDuplicates'), 'duplicates');
  await p.click('.btn:has-text("Pin all tabs")'); await p.waitForTimeout(200); assert.ok((await log(p)).some(m => m.cmd === 'tabsBulk' && m.act === 'pin' && m.ids.length === 2), 'bulk pin');
  await p.click('.btn:has-text("Sort tabs by site")'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'sortTabsBy' && m.by === 'domain'), 'sort by site');
  await p.click('[data-t=organizer]'); await p.waitForTimeout(300); assert.strictEqual(await p.locator('.chk').count(), 2, 'organizer rows');
  await p.check('.chk[data-id="2"]'); await p.click('[data-o=close]'); await p.waitForTimeout(200);
  assert.ok((await log(p)).some(m => m.cmd === 'tabsBulk' && m.act === 'close' && m.ids.length === 1 && m.ids[0] === 2), 'organizer close');
  p = await mk('privacy_guide.html'); assert.ok((await p.innerText('#step')).includes('Block trackers'), 'guide step 1');
  await p.click('#step .sw'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'setSetting'), 'guide saves');
  for (let i = 0; i < 6; i++) await p.click('#next'); assert.ok((await p.innerText('#step')).includes('saved'), 'guide finish');
  p = await mk('bookmarks.html'); assert.strictEqual(await p.locator('#l .row').count(), 2, 'bookmark rows');
  await p.fill('#q', 'two'); assert.strictEqual(await p.locator('#l .row').count(), 1, 'bookmark search');
  await p.fill('#q', ''); await p.click('#l .row >> nth=0 >> [data-a=del]'); await p.waitForTimeout(150);
  assert.ok((await log(p)).some(m => m.cmd === 'storeSet' && m.key === 'bookmarks' && m.value.length === 1), 'bookmark delete saved');
  p = await mk('recent.html'); assert.ok((await p.innerText('#t')).includes('Gone'), 'closed tab listed'); assert.ok((await p.innerText('#w')).includes('2 tabs'), 'closed window listed');
  await p.click('[data-t="0"]'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'closedOpen' && m.i === 0), 'reopen tab');
  p = await mk('sync.html'); assert.ok((await p.innerText('#st')).includes('On'), 'sync status');
  await p.fill('#pp', 'x'); await p.click('#up'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'syncUpload' && m.passphrase === 'x'), 'sync upload');
  p = await mk('controls.html'); assert.ok((await p.innerText('#v')).toLowerCase().includes('banking shield'), 'banking tab is the first');
  await p.click('#v .sw >> nth=0'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'setSetting' && m.key === 'banking_shield'), 'banking switch');
  await p.fill('#bx', 'mybank.example'); await p.click('#bxs'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'setSetting' && m.key === 'banking_extra_hosts' && m.value === 'mybank.example'), 'own bank list saved');
  await p.click('[data-t=emergency]'); await p.waitForTimeout(250); assert.ok((await p.innerText('#v')).includes('Lockdown'), 'emergency page');
  await p.click('#v .sw >> nth=0'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'setSetting' && m.key === 'emergency_disable_webrtc'), 'webrtc switch');
  await p.click('[data-t=themes]'); await p.waitForTimeout(250); await p.click('[data-th="2"]'); await p.waitForTimeout(200); assert.ok((await log(p)).some(m => m.cmd === 'setSetting' && m.key === 'theme' && m.value === 'Ocean'), 'theme applied');
  await p.click('[data-t=autoopen]'); await p.waitForTimeout(250); await p.fill('#at', 'exe'); await p.click('#aa'); await p.waitForTimeout(100); assert.ok((await p.innerText('#msg')).includes('never'), 'exe refused');
  await p.click('[data-t=wipe]'); await p.waitForTimeout(250); await p.click('#wp'); await p.waitForTimeout(150); assert.ok((await log(p)).some(m => m.cmd === 'clearData' && m.cookies === true), 'wipe sent');
  await p.click('[data-t=drm]'); await p.waitForTimeout(250); assert.ok((await p.innerText('#v')).includes('Widevine'), 'drm section');
  await p.click('[data-t=scan]'); await p.waitForTimeout(250); await p.click('#sc'); await p.waitForTimeout(150); assert.ok((await log(p)).some(m => m.cmd === 'scanFileDialog'), 'scan dialog requested');
  assert.deepStrictEqual(errs, []); console.log('parity pages ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
