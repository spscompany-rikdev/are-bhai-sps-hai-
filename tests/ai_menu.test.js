// AI sidebar menu + chat history buttons in real Chromium (menu must be on top and clickable; delete uses the panel's own dialog).  node tests/ai_menu.test.js
const assert = require('assert');
const { chromium } = require('playwright'); const path = require('path');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 392, height: 700 } }); const errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error') errs.push('console:' + m.text()); });
  await p.addInitScript(() => { const st = {}; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); const R = {
    aiModels: { binary: true, binaryPath: 'x', dirs: ['/m', '/m'], catalog: [], found: [], server: { running: false }, url: 'http://127.0.0.1:1/v1', model: 'm' }, aiTerms: { accepted: true }, aiMemory: { facts: ['likes tea'] }, pageText: {}, getSettings: {},
    storeGet: { value: st[m.key] }, storeSet: (st[m.key] = m.value, {}) }; onSuccess(JSON.stringify(R[m.cmd] || {})); }; window.confirm = () => true; });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300);
  await p.evaluate(() => show('ai')); await p.waitForSelector('.aimode');
  await p.click('#aimore'); await p.waitForTimeout(200);
  console.log('menu items', await p.locator('.aimi').count(), 'visible', await p.locator('#aimenu').isVisible());
  await p.screenshot({ path: '/tmp/menu.png' });
  const bb = await p.locator('.aimi').first().boundingBox(); console.log('first item box', JSON.stringify(bb));
  const cs = await p.locator('.aimi').first().evaluate(e => { const c = getComputedStyle(e); const m = getComputedStyle(document.getElementById('aimenu')); return [c.color, c.backgroundColor, m.backgroundColor, m.opacity, m.zIndex]; }); console.log(cs.join(' | '));
  await p.click('.aimi >> text=Chat history'); await p.waitForTimeout(200); console.log('view', await p.evaluate(() => SPSAIPanel._state.view));
  await p.fill('#aihq', 'zzz'); await p.fill('#aihq', '');
  await p.evaluate(() => { const st = SPSAIPanel._state; st.chats = [{ id: 'a', title: 'First', pinned: false, ts: Date.now(), mode: 'chat', msgs: [{ role: 'user', text: 'hello' }] }, { id: 'b', title: 'Second', pinned: false, ts: Date.now() - 5000, mode: 'chat', msgs: [{ role: 'user', text: 'yo' }] }]; });
  await p.evaluate(() => document.getElementById('aihq').dispatchEvent(new Event('input')));
  console.log('cards', await p.locator('.aichat').count());
  await p.click('[data-pin=b]'); console.log('pinned first', (await p.locator('.aichat b').first().textContent()));
  await p.click('[data-del=a]'); await p.click('#aidyes'); await p.waitForTimeout(100); console.log('after delete', await p.locator('.aichat').count());
  await p.click('#aidelall'); await p.click('#aidyes'); await p.waitForTimeout(100); console.log('after delete all', await p.locator('.aichat').count(), await p.evaluate(() => SPSAIPanel._state.chats.length));
  await p.click('#aiback'); await p.click('#aimore'); await p.click('.aimi >> text=Memory'); await p.waitForTimeout(200); console.log('memory shows', await p.locator('#aimemlist').innerText());
  await p.screenshot({ path: '/tmp/menu2.png' });
  assert.deepStrictEqual(errs, []); console.log('ai menu ok'); await b.close();
})();
