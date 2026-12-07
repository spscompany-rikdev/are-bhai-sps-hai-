// The 3-dot button spins and becomes the SPS logo while the menu is open.  node tests/morph.test.js [shotdir]
const { chromium } = require('playwright'); const path = require('path'); const fs = require('fs');
(async () => {
  const root = 'file://' + path.resolve(__dirname, '..', 'ui') + '/'; const out = process.argv[2];
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 900, height: 90 } });
  await p.addInitScript(`window.cefQuery=function(o){setTimeout(function(){o.onSuccess('{}')},2)}`);
  await p.goto(root + 'chrome.html'); await p.waitForTimeout(100);
  const tabs = { tabs: [{ id: 1, title: 'Example', active: true }], nav: {}, groups: {}, address: 'https://example.com' };
  const st = () => p.evaluate(() => { const b = document.getElementById('p-menu'); return { on: b.classList.contains('on'), dots: getComputedStyle(b.querySelector('.ic-dots')).opacity, logo: getComputedStyle(b.querySelector('.mlogo')).opacity }; });
  await p.evaluate(s => sps.emit('state', s), Object.assign({ panel: '' }, tabs)); await p.waitForTimeout(700);
  const closed = await st();
  await p.evaluate(s => sps.emit('state', s), Object.assign({ panel: 'menu' }, tabs)); await p.waitForTimeout(120);
  if (out) { fs.mkdirSync(out, { recursive: true }); await p.screenshot({ path: path.join(out, 'morph-mid.png'), clip: { x: 760, y: 0, width: 140, height: 60 } }); }
  await p.waitForTimeout(700);
  const open = await st(); if (out) await p.screenshot({ path: path.join(out, 'morph-open.png'), clip: { x: 760, y: 0, width: 140, height: 60 } });
  let bad = 0; const ok = (c, m) => { console.log(c ? 'ok  ' : 'FAIL', m); if (!c) bad++; };
  ok(closed.dots === '1' && closed.logo === '0' && !closed.on, 'closed: dots visible, logo hidden');
  ok(open.on && open.dots === '0' && open.logo === '1', 'open: dots gone, logo shown');
  await b.close(); process.exit(bad ? 1 : 0);
})();
