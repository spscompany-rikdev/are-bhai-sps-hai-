// Lab text tools: known answers (same as the Python browser).  node tests/lab_text.test.js
const L = require('../ui/assets/lab_text.js'), assert = require('assert');
(async () => {
  const r = (n, a, b) => L.run(n, a, b); let c = 0; const ok = (x, m) => { assert.ok(x, m); c++; };
  ok(L.md5(new TextEncoder().encode('')) === 'd41d8cd98f00b204e9800998ecf8427e', 'md5 empty');
  ok(L.md5(new TextEncoder().encode('a'.repeat(1000))) === 'cabe45dcc9ae5b66ba86600cca6b8ba8', 'md5 1000a');
  ok((await r('Hash calculator', 'abc')).includes('ba7816bf8f01cfea41414'), 'sha256');
  ok(await r('Roman numerals', '1994') === 'MCMXCIV'); ok(await r('Roman numerals', 'MCMXCIV') === '1994');
  ok((await r('Number bases', '0xff')).startsWith('Decimal: 255'));
  ok(await r('Base64 encode', 'héllo') === 'aMOpbGxv'); ok(await r('Base64 decode', 'aMOpbGxv') === 'héllo');
  ok(await r('URL encode', 'a b&c') === 'a%20b%26c'); ok(await r('URL decode', 'a%20b') === 'a b');
  ok(await r('Slug maker', 'Héllo, World!') === 'hello-world');
  ok((await r('Clean tracking links', 'https://a.com/x?utm_source=t&id=5&fbclid=z')) === 'https://a.com/x?id=5');
  ok((await r('Unit converter', '72 f')).startsWith('22.22 C'));
  ok((await r('Loan EMI calculator', '500000 9.5 5')).includes('10500.93'));
  ok((await r('Password generator', '24 nosym')).split('\n')[0].length === 24 && !/[^A-Za-z0-9]/.test((await r('Password generator', '24 nosym')).split('\n')[0]));
  ok((await r('UUID generator', '3')).split('\n').length === 3);
  ok((await r('Text compare', 'a\nb', 'a\nc')).includes('-b\n+c')); ok((await r('Text compare', 'x', 'x')).includes('identical'));
  ok((await r('Dice, coin, random number', 'd6')).match(/= [1-6]$/));
  ok((await r('JWT decoder', 'eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIiwiZXhwIjoxNzAwMDAwMDAwfQ.x')).includes('"sub": "1"'));
  ok((await r('CSV to JSON', 'a,b\n1,"x,y"')).includes('"b": "x,y"'));
  ok((await r('JSON to CSV', '[{"a":1,"b":"x,y"}]')) === 'a,b\r\n1,"x,y"\r\n');
  ok((await r('Morse code', 'sos')) === '... --- ...' && (await r('Morse code', '... --- ...')) === 'sos');
  ok((await r('Number bases', 'zz')).startsWith('Type a number'));
  for (const n of L.names) { await r(n, '1 2 3', 'b'); c++; }   // nothing throws on odd input
  const rc = L.radarCompare('5 comments\nhello\nold line', '6 comments\nhello\nnew line'); ok(rc.numeric === 1 && rc.added.join() === 'new line' && rc.removed.join() === 'old line');
  ok(L.xrayReport({ host: 'a.com', https: false, trackers: ['x.com'], third: ['x.com'], hosts: { 'x.com': 3 } }).includes('Privacy score: 61'));
  console.log(c + ' checks passed; ' + L.names.length + ' tools');
})().catch(e => { console.error(e); process.exit(1); });
