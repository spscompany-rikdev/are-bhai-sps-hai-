// chrome.html: Quick panel, Easy access (media / photo / page), Install-as-app box, Name-this-window box.  node tests/quick_easy.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1000, height: 700 } }); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(() => {
    window.__c = []; window.__probe = { url: 'https://v.example/watch', title: 'Clip', imgs: 3, media: { kind: 'video', paused: false, muted: false, vol: 0.5, rate: 1, loop: false, t: 12, d: 100 } };
    const R = { getSettings: { adblock: true, youtube_shield: false, tab_sleep_minutes: 15 }, storeGet: { value: [{ url: 'https://a.example/', title: 'Alpha' }] }, appList: { apps: [{ name: 'Mail', url: 'https://m.example/' }] }, appInstall: { ok: true, message: 'Clip is installed as an app.', apps: [] }, internalsInfo: { sleeping: 1, memoryMb: 300 } };
    window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); window.__c.push(m);
      if (m.cmd === 'runJs') { onSuccess(JSON.stringify({ value: m.code.indexOf('JSON.stringify(r)') >= 0 ? JSON.stringify(window.__probe) : '[]' })); return; }
      onSuccess(JSON.stringify(R[m.cmd] || {})); };
  });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'chrome.html')); await p.waitForTimeout(300);
  await p.evaluate(() => sps.emit('state', { tabs: [1, 2].map(i => ({ id: i, title: 'T' + i, url: 'https://x/' + i, active: i === 1 })), groups: {}, bookmarked: false, address: 'https://v.example/watch', nav: {} }));
  const log = () => p.evaluate(() => window.__c);
  await p.click('#b-quick'); await p.waitForSelector('#drop .qp'); await p.waitForTimeout(150);
  assert.ok((await p.innerText('#drop')).includes('Alpha'), 'bookmark listed');
  await p.click('#drop [data-k=youtube_shield]'); await p.waitForTimeout(80);
  assert.ok((await log()).some(m => m.cmd === 'setSetting' && m.key === 'youtube_shield' && m.value === true), 'switch saved');
  await p.fill('#qq', 'zzz'); assert.ok((await p.innerText('#ql')).includes('No match'), 'search no match');
  await p.keyboard.press('Escape');
  await p.click('#b-easy'); await p.waitForSelector('#drop .qp'); await p.waitForTimeout(150);
  assert.ok((await p.innerText('#drop')).includes('Clip'), 'media title');
  await p.click('#drop [data-k=toggle]'); await p.waitForTimeout(80);
  assert.ok((await log()).some(m => m.cmd === 'runJs' && m.code.indexOf('m.paused') >= 0 && m.code.indexOf('play()') >= 0), 'play/pause script sent');
  await p.keyboard.press('Escape');
  await p.evaluate(() => { window.__probe = { url: 'https://p.example/a.png', title: 'a.png', isImg: true, imgs: 1 }; });
  await p.click('#b-easy'); await p.waitForSelector('#drop .qp'); await p.waitForTimeout(150);
  assert.ok((await p.innerText('#drop')).includes('PHOTO'), 'photo tools'); await p.click('#drop [data-k=rot]'); await p.waitForTimeout(80);
  assert.ok((await log()).some(m => m.cmd === 'runJs' && m.code.indexOf('__spsimg') >= 0), 'rotate script sent');
  await p.keyboard.press('Escape');
  await p.evaluate(() => { showInstallApp(); }); await p.waitForSelector('#apn'); await p.waitForTimeout(100);
  assert.ok((await p.innerText('#drop')).includes('Mail'), 'installed app listed');
  await p.click('#drop [data-a=apinst]'); await p.waitForTimeout(100);
  assert.ok((await log()).some(m => m.cmd === 'appInstall' && m.url === 'https://v.example/watch'), 'install sent');
  await p.keyboard.press('Escape');
  await p.evaluate(() => showNameWindow()); await p.fill('#nwn', 'Work'); await p.press('#nwn', 'Enter'); await p.waitForTimeout(80);
  assert.ok((await log()).some(m => m.cmd === 'nameWindow' && m.name === 'Work'), 'name sent');
  assert.deepStrictEqual(errs, []); console.log('quick + easy access ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
