// Loads ui/panel.html in Chromium with a fake C++ bridge + mock model server, uses the AI view in all 4 modes.  node tests/ai_panel.test.js
const { chromium } = require('playwright'); const http = require('http'); const path = require('path'); const assert = require('assert');
let script = [];
const srv = http.createServer((q, r) => { let b = ''; q.on('data', d => b += d); q.on('end', () => {
  r.setHeader('access-control-allow-origin', '*'); r.setHeader('access-control-allow-headers', '*'); if (q.method === 'OPTIONS') return r.end();
  if (q.url.endsWith('/models')) return r.end(JSON.stringify({ data: [{ id: 'x' }] }));
  const t = script.shift() || 'ok'; r.setHeader('content-type', 'text/event-stream'); r.write('data: ' + JSON.stringify({ choices: [{ delta: { content: t } }] }) + '\n\n'); r.end('data: [DONE]\n\n'); }); });
(async () => {
  await new Promise(r => srv.listen(0, r)); const url = 'http://127.0.0.1:' + srv.address().port + '/v1';
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.addInitScript(u => { const files = {}; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); if (m.cmd === 'aiHttp') { fetch(m.url, { method: m.method, body: m.method === 'POST' ? m.body : undefined, headers: { 'Content-Type': 'application/json' } }).then(async r => { sps.emit('aihttp', { id: m.id, t: 'head', status: r.status }); const rd = r.body.getReader(); for (;;) { const s = await rd.read(); if (s.done) break; let b = ''; for (const c of s.value) b += String.fromCharCode(c); sps.emit('aihttp', { id: m.id, t: 'data', b: btoa(b) }); } sps.emit('aihttp', { id: m.id, t: 'end', ok: true }); }); onSuccess('{}'); return; } const R = {
      aiModels: { binary: true, binaryPath: 'x', dirs: ['/m'], catalog: [], found: [], server: { running: false }, url: u, model: 'm' }, aiTerms: { accepted: true }, aiMemory: { facts: [] }, pageText: { text: 'PAGE', url: 'https://a.test' },
      storeGet: {}, aiSandbox: { path: m.path, bytes: (m.content || '').length, text: 'x' }, getSettings: {} }; onSuccess(JSON.stringify(R[m.cmd] || {})); }; }, url);
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300);
  await p.evaluate(() => show('ai')); await p.waitForSelector('.aimode');
  assert.strictEqual(await p.locator('.aimode').count(), 5);
  const say = async (txt) => { await p.fill('#aiq', txt); await p.click('#aisend'); await p.waitForFunction(() => document.getElementById('aisend').textContent === 'Send'); };
  script = ['Hello from chat']; await say('hi'); assert.ok((await p.textContent('#aichat')).includes('Hello from chat')); console.log('ok   chat');
  await p.click('[data-m=think]'); script = ['<think>reasoning here</think>Final 4']; await say('2+2'); assert.ok((await p.textContent('#aichat')).includes('Final 4')); assert.ok((await p.textContent('.aith')).includes('reasoning here')); console.log('ok   think');
  await p.click('[data-m=agent]'); script = ['```tool\n{"name":"write_file","args":{"path":"a.txt","content":"hi"}}\n```', 'Done file']; await p.fill('#aiq', 'make'); await p.click('#aisend');
  await p.waitForSelector('.aiask'); await p.click('[data-ans="1"]'); await p.waitForFunction(() => document.getElementById('aisend').textContent === 'Send');
  assert.ok(await p.locator('.aifile').count() === 1); console.log('ok   agent + permission + file card');
  await p.click('[data-m=special]'); script = ['<think>p</think>plan', 'Special done']; await say('go'); assert.ok((await p.textContent('#aichat')).includes('Special done')); console.log('ok   special');
  script = ['Hello again']; await p.click('[data-m=chat]'); script = ['x']; await p.fill('#aiq', 'q'); await p.click('#aisend');
  assert.deepStrictEqual(errs, []); console.log('ai panel ok'); await b.close(); srv.close();
})().catch(e => { console.error(e); process.exit(1); });
