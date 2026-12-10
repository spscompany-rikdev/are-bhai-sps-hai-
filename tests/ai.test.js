// Drives ui/assets/ai.js against a mock OpenAI-compatible streaming server.  node tests/ai.test.js
const http = require('http'); const assert = require('assert'); const AI = require('../ui/assets/ai.js');
let script = [], seen = [];
const srv = http.createServer((q, r) => {
  let b = ''; q.on('data', d => b += d); q.on('end', () => {
    if (q.url === '/v1/models') { r.setHeader('content-type', 'application/json'); return r.end(JSON.stringify({ data: [{ id: 'm1' }] })); }
    const body = JSON.parse(b); seen.push(body);
    if (q.headers.authorization !== 'Bearer k') { r.statusCode = 401; return r.end('no'); }
    const text = script.shift() || 'done';
    r.setHeader('content-type', 'text/event-stream');
    for (let i = 0; i < text.length; i += 7) r.write('data: ' + JSON.stringify({ choices: [{ delta: { content: text.slice(i, i + 7) } }] }) + '\n\n');
    r.end('data: [DONE]\n\n');
  });
});
const host = (asks, calls) => ({ events: [], event(e) { this.events.push(e); }, async ask(i) { asks.push(i.tool); return true; },
  async send(c, x) { calls.push([c, x]); if (c === 'aiSandbox') return { path: x.path, bytes: x.content.length, text: 'x' }; if (c === 'pageText') return { text: 'PAGE', url: 'u' }; if (c === 'aiFetch') return { body: '<a class="result__a" href="https://e.com/a">Hi</a>' }; if (c === 'aiMemory') return { facts: [] }; return {}; } });
(async () => {
  await new Promise(r => srv.listen(0, r)); const base = 'http://127.0.0.1:' + srv.address().port + '/v1';
  const cfg = { base, key: 'k', model: 'm1' }; let n = 0; const ok = s => { console.log('ok  ', s); n++; };
  assert.deepStrictEqual(await AI.listModels(cfg), ['m1']); ok('model list');
  assert.strictEqual(AI.calc('(12+8)*3'), '60'); assert.throws(() => AI.calc('process.exit()')); assert.throws(() => AI.calc('1;2')); ok('calc safe');
  assert.deepStrictEqual(AI.splitThink('<think>a</think>b'), { think: 'a', answer: 'b', open: false }); assert.ok(AI.splitThink('x<think>abc').open); ok('think split');
  assert.ok(AI.isPrivateHost('http://192.168.1.1/') && AI.isPrivateHost('http://localhost/') && !AI.isPrivateHost('https://example.com/')); ok('private hosts');
  assert.deepStrictEqual(AI.toolsFor('think'), []); assert.ok(!AI.toolsFor('chat').includes('write_file')); assert.ok(AI.toolsFor('agent').includes('write_file')); assert.ok(!Object.keys(AI.TOOLS).some(k => AI.NEVER.test(k))); ok('mode tool gating');
  // chat: plain answer with page context + params
  let asks = [], calls = []; let s = new AI.Session(host(asks, calls), { cfg }); script = ['Hello there, friend!'];
  let r = await s.send('chat', 'hi', { page: 'PAGETEXT', url: 'https://a' }); assert.strictEqual(r.text, 'Hello there, friend!');
  assert.ok(seen.at(-1).messages[0].content.includes('PAGETEXT')); assert.strictEqual(seen.at(-1).temperature, 0.7); ok('chat streams + page context');
  // chat tool loop: calc then answer
  script = ['```tool\n{"name":"calc","args":{"expr":"6*7"}}\n```', 'It is 42.']; r = await s.send('chat', 'six times seven', {}); assert.strictEqual(r.text, 'It is 42.');
  assert.ok(seen.at(-1).messages.at(-1).content.includes('42')); ok('tool loop');
  // chat cannot write files / refuses exec
  script = ['```tool\n{"name":"write_file","args":{"path":"a.txt","content":"x"}}\n```', 'ok']; await s.send('chat', 'w', {}); assert.ok(!calls.some(c => c[0] === 'aiSandbox')); ok('chat denied os_write');
  script = ['```tool\n{"name":"run_command","args":{"cmd":"ls"}}\n```', 'ok']; let h2 = host([], []); s = new AI.Session(h2, { cfg }); await s.send('agent', 'x', {}); assert.ok(h2.events.some(e => e.type === 'toolResult' && e.status === 'blocked')); ok('exec refused');
  // net tool asks once
  asks = []; calls = []; s = new AI.Session(host(asks, calls), { cfg }); script = ['```tool\n{"name":"web_search","args":{"query":"x"}}\n```', '```tool\n{"name":"web_search","args":{"query":"y"}}\n```', 'done']; await s.send('chat', 'news', {});
  assert.deepStrictEqual(asks, ['web_search']); assert.strictEqual(calls.filter(c => c[0] === 'aiFetch').length, 2); ok('net asks once per session');
  // agent writes file after asking
  asks = []; calls = []; let hh = host(asks, calls); s = new AI.Session(hh, { cfg }); script = ['```tool\n{"name":"write_file","args":{"path":"a.txt","content":"hello"}}\n```', 'Made it.']; r = await s.send('agent', 'make file', {});
  assert.ok(asks.includes('write_file')); assert.ok(hh.events.some(e => e.type === 'file')); assert.strictEqual(seen.at(-1).temperature, 0.2); ok('agent sandbox write');
  // think: no tools, think shown
  s = new AI.Session(host([], []), { cfg }); script = ['<think>2+2 is 4</think>The answer is 4.']; r = await s.send('think', '2+2?', {}); assert.strictEqual(r.think, '2+2 is 4'); assert.strictEqual(r.text, 'The answer is 4.'); assert.strictEqual(seen.at(-1).max_tokens, 2500); ok('think mode');
  // special: plan then work, retries on failed tool
  asks = []; calls = []; hh = host(asks, calls); s = new AI.Session(hh, { cfg }); const before = seen.length;
  script = ['<think>plan</think>1. do it', '```tool\n{"name":"nope","args":{}}\n```', 'bad', '```tool\n{"name":"calc","args":{"expr":"1+1"}}\n```', 'Two.'];
  r = await s.send('special', 'go', {}); assert.strictEqual(r.text, 'Two.'); const used = seen.slice(before);
  assert.strictEqual(used[0].temperature, 0.6); assert.strictEqual(used[1].temperature, 0.2); assert.ok(used[1].messages[0].content.includes('1. do it')); ok('special: think → work → retry');
  // errors
  s = new AI.Session(host([], []), { cfg: { base, key: 'wrong', model: 'm' } }); r = await s.send('chat', 'x', {}); assert.ok(/401/.test(r.error)); ok('server error reported');
  s = new AI.Session(host([], []), { cfg: { base: 'http://127.0.0.1:9/v1', key: 'k' } }); r = await s.send('chat', 'x', {}); assert.ok(/Cannot reach/.test(r.error)); ok('unreachable reported');
  // stop
  s = new AI.Session(host([], []), { cfg }); script = ['x'.repeat(5000)]; const p = s.send('chat', 'long', {}); setTimeout(() => s.stop(), 1); r = await p; assert.ok(r.stopped || r.text.length); ok('stop');
  console.log(n + ' checks passed'); srv.close();
})().catch(e => { console.error(e); process.exit(1); });

// context window handling
(function () {
  const A = require('../ui/assets/ai.js');
  const big = 'x'.repeat(3500);
  const msgs = [{ role: 'system', content: 'sys' }, { role: 'user', content: big }, { role: 'assistant', content: big }, { role: 'user', content: 'latest question' }];
  const out = A.fitContext(msgs, 1500, 500);
  if (out[0].role !== 'system' || out[out.length - 1].content !== 'latest question') throw new Error('fitContext must keep system prompt and newest message');
  if (A.estTokens(out) > 1000) throw new Error('fitContext did not trim');
  const o = A.setOptions({ ctx: 999999, turns: 0, temp: 9, max: -4 });
  if (o.ctx !== 32768 || o.turns !== 1 || o.temp !== 2 || o.max !== 0) throw new Error('setOptions must clamp');
  A.setOptions({});
  console.log('ai context tests ok');
})();
