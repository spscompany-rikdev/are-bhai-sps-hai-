// Batch 3 and Batch E pages: all images, task manager, site information, lockdown pill, AI hub, clipboard history, extension drop-down.
// node tests/batch3.test.js  (needs Playwright)
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
const ui = f => 'file://' + path.join(__dirname, '..', 'ui', f);
(async () => {
  const b = await chromium.launch(); const errs = [];
  const mk = async (file, R, vp) => {
    const p = await b.newPage({ viewport: vp || { width: 1100, height: 700 } }); p.on('pageerror', e => errs.push(file + ': ' + e.message));
    await p.addInitScript(R => { window.__log = []; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); window.__log.push(m); onSuccess(JSON.stringify(R[m.cmd] === undefined ? {} : R[m.cmd])); }; }, R);
    await p.goto(ui(file)); await p.waitForTimeout(400); return p;
  };
  const log = p => p.evaluate(() => window.__log);
  // all images
  let p = await mk('pages/images.html', { uiSettings: { anim: true }, imagesCollect: { page: 'https://a.example/', title: 'Demo', images: [
    { u: 'https://a.example/big.png', w: 800, h: 600, k: 'image' }, { u: 'https://a.example/small.png', w: 40, h: 40, k: 'icon' }, { u: 'data:image/png;base64,AAAA', w: 10, h: 10, k: 'image' }] } });
  assert.strictEqual(await p.locator('.c').count(), 3, 'three cards'); assert.ok((await p.innerText('#src')).includes('Demo'));
  await p.selectOption('#min', '300'); assert.strictEqual(await p.locator('.c').count(), 1, 'size filter');
  await p.selectOption('#min', '0'); await p.fill('#q', 'small'); assert.strictEqual(await p.locator('.c').count(), 1, 'text filter'); await p.fill('#q', '');
  await p.locator('.c').first().locator('[data-a=lens]').click(); await p.locator('.c').first().locator('[data-a=save]').click(); await p.waitForTimeout(100);
  const l1 = await log(p); assert.ok(l1.some(m => m.cmd === 'lensImage' && m.url === 'https://a.example/big.png') && l1.some(m => m.cmd === 'imageSave'), 'lens and save sent');
  assert.strictEqual(await p.locator('.c[data-i="2"] [data-a=open]').count(), 0, 'no Open for embedded pictures'); await p.close();
  p = await mk('pages/images.html', { imagesCollect: { error: 'The page is no longer open.' } }); assert.ok((await p.innerText('#err')).includes('no longer open')); await p.close();
  // task manager
  p = await mk('pages/tasks.html', { uiSettings: {}, errorLog: { text: 'boom line' }, taskList: { memoryMb: 512, monitor: true, energy: true, wake: false, tabs: [
    { id: 1, title: 'Front', url: 'https://x.example/', state: 'active', audible: false, priv: false, pinned: false, internal: false },
    { id: 2, title: 'Back', url: 'https://y.example/', state: 'background', audible: true, priv: false, pinned: true, internal: false }] } });
  assert.strictEqual(await p.locator('#list .row').count(), 2); assert.ok((await p.innerText('#sum')).includes('512 MB')); assert.ok((await p.innerText('#log')).includes('boom line'));
  assert.ok(await p.locator('#list .row').first().locator('[data-a=taskSleep]').isDisabled(), 'front tab cannot sleep');
  await p.locator('#list .row').nth(1).locator('[data-a=taskSleep]').click(); await p.waitForTimeout(100);
  assert.ok((await log(p)).some(m => m.cmd === 'taskSleep' && m.id === 2), 'sleep sent'); await p.close();
  p = await mk('pages/tasks.html', { taskList: { disabled: true } }); assert.ok(await p.locator('#off').isVisible(), 'off notice'); await p.close();
  // browser chrome
  p = await mk('chrome.html', { siteInfo: { host: 'bank.example', scheme: 'https', secure: true, tls: 'TLS 1.3', issuer: 'Good CA', subject: 'bank.example', hsts: true, blocked: 3, blocker: true, check: '', level: 'none' },
    siteRuleGet: { own: { js: 'block' } }, uiSettings: { cbh: true, cbhMax: 5 }, profileList: { profiles: ['Work'], active: 'Default' }, getSettings: { profile_display_name: 'Sam' } }, { width: 1100, height: 400 });
  await p.evaluate(() => sps.emit('state', { tabs: [{ id: 1, title: 'Bank', url: 'https://bank.example/', active: true }], groups: {}, address: 'https://bank.example/', lockdown: true, lockReason: 'Testing', nav: {} }));
  await p.waitForTimeout(100);
  assert.ok(await p.locator('#sitebtn').isVisible(), 'site button on web pages'); assert.ok(await p.locator('#lockpill').isVisible(), 'lockdown pill');
  await p.click('#sitebtn'); await p.waitForSelector('#drop.on'); await p.waitForTimeout(200);
  const t = await p.innerText('#drop'); assert.ok(t.includes('bank.example') && t.includes('Connection is secure') && t.includes('Good CA') && t.includes('HSTS'), t);
  const nsel = await p.locator('#siteRules select').count(); assert.ok(nsel >= 35, 'many site switches (grouped list), got ' + nsel); assert.strictEqual(await p.locator('#siteRules select[data-k=js]').inputValue(), 'block');
  await p.selectOption('#siteRules select[data-k=camera]', 'allow'); await p.waitForTimeout(100);
  assert.ok((await log(p)).some(m => m.cmd === 'siteRuleSet' && m.key === 'camera' && m.value === 'allow' && m.host === 'bank.example'), 'rule saved');
  await p.keyboard.press('Escape'); await p.click('#lockpill'); await p.waitForSelector('#drop.on'); assert.ok((await p.innerText('#drop')).includes('Testing'));
  await p.click('#drop [data-a=lockoff]'); await p.waitForTimeout(100); assert.ok((await log(p)).some(m => m.cmd === 'lockdownOff'), 'lockdown off sent');
  await p.evaluate(() => showAiHub()); const ai = await p.innerText('#drop'); assert.ok(ai.includes('ChatGPT') && ai.includes('Claude') && ai.includes('local AI sidebar')); await p.keyboard.press('Escape');
  await p.evaluate(() => showProfiles()); await p.waitForSelector('#pdn'); const pt = await p.innerText('#drop'); assert.ok(pt.includes('Work') && pt.includes('(current)'), pt);
  assert.strictEqual(await p.inputValue('#pdn'), 'Sam'); await p.click('#drop [data-a=psw][data-n=Work]'); await p.waitForTimeout(100);
  assert.ok((await log(p)).some(m => m.cmd === 'profileSwitch' && m.name === 'Work'), 'switch sent');
  await p.evaluate(() => { window.SPS_UI = Object.assign(window.SPS_UI || {}, { cbh: true, cbhMax: 5 }); CBH.length = 0; CBH.push('first copy', 'second copy'); showClipHistory(); }); assert.ok((await p.innerText('#drop')).includes('second copy'));
  await p.click('#drop [data-a=cbc]'); await p.evaluate(() => showClipHistory()); assert.ok((await p.innerText('#drop')).includes('Nothing yet'), 'cleared');
  await p.close();
  // extensions: two unpinned extensions collapse into one puzzle button with a drop-down
  p = await mk('chrome.html', { uiSettings: { pinned: [] }, extList: { enabled: true, store: true, list: [
    { id: 'aaaaaaaa', name: 'Alpha Tool', version: '1.0', enabled: true, source: 'store', note: '' }, { id: 'bbbbbbbb', name: 'Beta Tool', version: '2.1', enabled: false, source: 'custom', custom: true, note: '' }] } }, { width: 1100, height: 500 });
  await p.evaluate(() => sps.emit('state', { tabs: [{ id: 1, title: 'x', url: 'https://x.example/', active: true }], groups: {}, address: 'https://x.example/', nav: {} }));
  await p.waitForTimeout(400);
  assert.ok(await p.locator('#xall').isVisible(), 'one extension button'); assert.strictEqual((await p.innerText('.xw .xn')).trim(), '2', 'count badge');
  await p.click('#xall'); await p.waitForSelector('#drop.on'); const xt = await p.innerText('#drop'); assert.ok(xt.includes('Alpha Tool') && xt.includes('Beta Tool'), xt); await p.close();
  assert.deepStrictEqual(errs, []); console.log('batch3 pages ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
