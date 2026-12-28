// sps:// pages: Dino rules, What's New, Support (form validation, clipboard, diagnostics), and every settings alias really lands on its section.
const { chromium } = require('playwright'); const path = require('path'); const fs = require('fs');
const ui = path.resolve(__dirname, '..', 'ui'); const root = 'file://' + ui + '/';
let n = 0; const ok = (c, m) => { if (!c) { console.error('FAIL: ' + m); process.exit(1); } n++; };

// ---------- Dino rules (pure module)
const D = require(path.join(ui, 'assets/dino_core.js'));
(function () {
  let s = 11; const rnd = () => { s = (s * 16807) % 2147483647; return s / 2147483647; };
  let g = D.create(rnd); ok(!g.running && !g.dead, 'dino starts idle'); g.jump(); ok(g.running, 'first jump starts the game');
  g.jump(); let apex = g.dino.y, frames = 0; while (g.dino.jumping && frames < 120) { g.step(); apex = Math.min(apex, g.dino.y); frames++; if (!g.running) break; }
  ok(D.GROUND - g.dino.h - apex > 100 && D.GROUND - g.dino.h - apex < 160, 'jump height is about 133px, was ' + (D.GROUND - g.dino.h - apex));
  ok(g.dino.y === D.GROUND - g.dino.h || !g.running, 'dino lands exactly on the ground');
  // everything stands on the ground (bug of the original: obstacles stood below it)
  g = D.create(rnd); g.reset(); for (let i = 0; i < 200; i++) g.step();
  ok(g.obstacles.every(o => Math.abs(o.y + o.h - D.GROUND) < 1e-9), 'obstacles stand on the ground');
  // idle dino must die when the first obstacle arrives, and best score is kept
  g = D.create(rnd); g.reset(); g.score = 0; for (let i = 0; i < 400 && g.running; i++) g.step(); ok(g.dead && !g.running, 'idle dino is hit');
  // a simple bot that jumps in time gets a real score, and spawning never stops at any score (bug of the original with score not divisible by 5)
  for (const start of [1, 7, 101, 133, 199, 203]) {   // the original stopped spawning for scores below 200 that are not multiples of 5
    g = D.create(rnd); g.reset(); g.score = start; let spawns = 0;
    for (let i = 0; i < 1000; i++) { const before = g.obstacles.length; g.step(); if (g.dead) { g.dead = false; g.running = true; } if (g.obstacles.length > before) spawns++; }   // god mode: only spawning is measured
    ok(spawns >= 8, 'obstacles keep spawning at score ' + start + ': spawned ' + spawns);
  }
  g = D.create(rnd); g.reset();
  for (let i = 0; i < 4000 && g.running; i++) { const o = g.obstacles.find(q => q.x + q.w > g.dino.x); if (o && o.x - (g.dino.x + g.dino.w) < g.speed * 10 && !g.dino.jumping) g.jump(); g.step(); }
  console.log('bot score', g.score); ok(g.score >= 30, 'the game is playable: a bot that jumps 10 frames before contact scores ' + g.score);
  const sc = g.score; g.reset(); ok(g.score === 0 && g.obstacles.length === 0 && g.speed === 4 && g.running, 'reset restores the start state'); ok(sc >= 0 && g.best >= 0, 'best score kept');
  g = D.create(rnd); g.reset(); g.score = 100; g.step(); ok(Math.abs(g.speed - 6) < 1e-9, 'speed grows with score (4 + score/50)');
})();

(async () => {
  const b = await chromium.launch(); const ctx = await b.newContext({ viewport: { width: 1100, height: 800 }, permissions: ['clipboard-read', 'clipboard-write'] });
  const mk = async (replies) => {
    const p = await ctx.newPage(); p.errs = [];
    p.on('pageerror', e => p.errs.push(e.message));
    p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) p.errs.push(m.text()); });
    await p.addInitScript((map) => {
      window.__log = [];
      window.cefQuery = function (o) {
        var m = JSON.parse(o.request); window.__log.push(m);
        var r = Object.prototype.hasOwnProperty.call(map, m.cmd) ? map[m.cmd] : {};
        setTimeout(function () { o.onSuccess(JSON.stringify(r)); }, 1);
      };
    }, replies || {});
    return p;
  };

  // ---------- What's New
  let p = await mk({ appVersion: { version: '9.8.7' } });
  await p.goto(root + 'pages/whats-new.html'); await p.waitForTimeout(150);
  const wn = await p.evaluate(() => ({ title: document.getElementById('ttl').textContent, cards: document.querySelectorAll('.card').length, svgs: document.querySelectorAll('.card h3 svg').length, groups: document.querySelectorAll('h2').length, support: document.querySelector('.cta a').getAttribute('href'), cmds: window.__log.map(x => x.cmd) }));
  ok(wn.title.includes('9.8.7'), "What's New shows the app version: " + wn.title); ok(wn.cards >= 10 && wn.svgs === wn.cards && wn.groups === 4, 'every card has an inline svg icon (' + wn.cards + ' cards)');
  ok(wn.support === 'sps://support', 'support link'); ok(wn.cmds.every(c => ['uiSettings', 'appVersion'].includes(c)), 'What\'s New asks only for uiSettings/appVersion: ' + wn.cmds); ok(p.errs.length === 0, 'no errors on What\'s New: ' + p.errs);

  // ---------- Support: 4 situations
  const info = (o) => ({ supportInfo: Object.assign({ version: '1.2.3', os: 'Linux', engine: 'Chromium 140 (CEF 140.1)', errors: 'boom at line 5\nsecond error' }, o) });
  const sup = async (o) => { const q = await mk(info(o)); await q.goto(root + 'pages/support.html'); await q.waitForTimeout(200); return q; };
  p = await sup({ form: 'https://docs.google.com/forms/d/e/AAA/viewform', embed: 'https://docs.google.com/forms/d/e/AAA/viewform?embedded=true' });
  let s = await p.evaluate(() => { const f = document.querySelector('iframe'); return { diag: document.getElementById('diag').textContent, src: f && f.src, sandbox: f && f.getAttribute('sandbox'), openShown: !document.getElementById('open').hidden, warn: !!document.querySelector('.warn') }; });
  ok(/SPS Browser 1\.2\.3/.test(s.diag) && /OS: Linux/.test(s.diag) && /Engine: Chromium 140/.test(s.diag) && /boom at line 5/.test(s.diag), 'diagnostics show version, OS, engine and errors');
  ok(s.src === 'https://docs.google.com/forms/d/e/AAA/viewform?embedded=true' && /allow-forms/.test(s.sandbox) && !/allow-top-navigation/.test(s.sandbox), 'form is framed with a sandbox that cannot navigate the page'); ok(s.openShown && !s.warn, 'open-in-tab button shown, no warning');
  await p.click('#copy'); await p.waitForTimeout(150); const clip = await p.evaluate(() => navigator.clipboard.readText()); ok(clip.startsWith('SPS Browser 1.2.3') && clip.includes('second error'), 'Copy details puts the diagnostics on the clipboard'); ok(await p.evaluate(() => document.getElementById('toast').classList.contains('on')), 'toast shown after copy');
  await p.click('#open'); const sent = await p.evaluate(() => window.__log.filter(x => x.cmd === 'openUrl')); ok(sent.length === 1 && sent[0].url === 'https://docs.google.com/forms/d/e/AAA/viewform', 'open button sends the exact validated link');
  ok(p.errs.length === 0, 'no errors on Support: ' + p.errs);
  p = await sup({ form: 'https://forms.gle/AbC', embed: '' }); s = await p.evaluate(() => ({ iframe: !!document.querySelector('iframe'), open: !document.getElementById('open').hidden, warn: !!document.querySelector('.warn') }));
  ok(!s.iframe && s.open && !s.warn, 'short forms.gle link: button only, no frame');
  p = await sup({ form: 'https://evil.example/x', embed: 'https://evil.example/x?embedded=true' }); s = await p.evaluate(() => ({ iframe: !!document.querySelector('iframe'), open: !document.getElementById('open').hidden, warn: !!document.querySelector('.warn') }));
  ok(!s.iframe && !s.open && s.warn, 'a foreign link is never framed or offered, even if the core sent it (second check in the page)');
  p = await sup({ form: '', embed: '', errors: '' }); s = await p.evaluate(() => ({ warn: document.querySelector('.warn') && document.querySelector('.warn').textContent, diag: document.getElementById('diag').textContent }));
  ok(/support_form\.txt/.test(s.warn) && /no recent errors/.test(s.diag), 'no form: clear instructions, and the diagnostics say there are no errors');
  const ev = await mk(info({ errors: '<img src=x onerror=window.__xss=1>', form: '', embed: '' })); await ev.goto(root + 'pages/support.html'); await ev.waitForTimeout(200);
  ok(!(await ev.evaluate(() => window.__xss)) && (await ev.evaluate(() => document.getElementById('diag').textContent)).includes('<img'), 'error text is shown as text, never as HTML');

  // ---------- Dino page
  p = await mk({ uiSettings: {} }); await p.goto(root + 'pages/dino.html'); await p.waitForTimeout(250);
  ok(await p.evaluate(() => !window.__dino.running), 'dino page waits for the player');
  const painted = () => p.evaluate(() => { const c = document.getElementById('c'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let k = 0; for (let i = 3; i < d.length; i += 4) if (d[i]) k++; return k; });
  ok((await painted()) > 500, 'canvas is drawn'); await p.keyboard.press('Space'); await p.waitForTimeout(120); ok(await p.evaluate(() => window.__dino.running), 'Space starts the game');
  await p.waitForFunction(() => window.__dino.dead, null, { timeout: 15000 }); ok((await p.locator('#msg').textContent()).includes('Game over'), 'game-over message shown'); ok((await p.evaluate(() => localStorage.getItem('sps_dino_best'))) !== null, 'best score saved'); ok(p.errs.length === 0, 'no errors on Dino: ' + p.errs);
  await p.keyboard.press('Space'); await p.waitForTimeout(80); ok(await p.evaluate(() => window.__dino.running && !window.__dino.dead), 'Space restarts after game over');
  ok(await p.evaluate(() => window.cefQuery && window.__log.every(x => x.cmd === 'uiSettings')), 'Dino page asks only for uiSettings');

  // ---------- every settings alias lands on its section (registry targets checked against the real page)
  const reg = fs.readFileSync(path.resolve(__dirname, '../cpp/internal_pages.cc'), 'utf8'); const targets = [...reg.matchAll(/Kind::kSettings, "([a-z]+)"/g)].map(m => m[1]).filter((v, i, a) => v && a.indexOf(v) === i);
  ok(targets.length >= 4, 'registry has settings targets: ' + targets);
  for (const t of targets) { const q = await mk({ getSettings: {} }); await q.goto(root + 'settings.html#' + t); await q.waitForTimeout(250); ok(await q.evaluate(x => !!document.querySelector('.nav-i.on[data-c="' + x + '"]'), t), 'sps:// settings alias opens section "' + t + '"'); }
  await b.close(); console.log('internal pages ok (' + n + ' checks)');
})().catch(e => { console.error('FAIL (exception): ' + e.message); process.exit(1); });
