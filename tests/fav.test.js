// Letter icons for pages without a favicon.  node tests/fav.test.js
const assert = require('assert'); const F = require('../ui/assets/fav.js'); let n = 0;
const t = (name, fn) => { fn(); n++; console.log('ok -', name); };
t('host names', () => { assert.strictEqual(F.hostOf('https://www.GitHub.com/a/b?x=1'), 'github.com'); assert.strictEqual(F.hostOf('http://user@a.b.c:8080/x'), 'a.b.c'); assert.strictEqual(F.hostOf('example.org/page'), 'example.org'); assert.strictEqual(F.hostOf(''), ''); });
t('letter icon', () => { const h = F.html('https://www.github.com/', 16); assert.ok(h.includes('<svg') && h.includes('>G<') && h.includes('class="lf"')); assert.ok(!/[\u{1F300}-\u{1FAFF}]/u.test(h)); });
t('same site, same colour', () => assert.strictEqual(F.html('https://a.test/x'), F.html('https://a.test/y')));
t('globe for IP addresses and empty names', () => { assert.ok(F.html('http://127.0.0.1:8080/').includes('globe')); assert.ok(F.html('').includes('globe')); });
t('letter() for any name', () => { assert.ok(F.letter('uBlock Origin', 20).includes('>U<')); assert.ok(F.letter('', 20).includes('>?<')); });
t('names are escaped', () => assert.ok(!F.letter('"><script>', 16).includes('<script>')));
console.log(n + ' passed');
