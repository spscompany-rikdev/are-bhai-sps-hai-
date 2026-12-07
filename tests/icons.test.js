// Rule A1: brand logo identical to the original Python logo.  Rule A2: every UI icon is an inline modern <svg>, animated, no bitmaps/emoji/masks.
const { chromium } = require('playwright'); const path = require('path'), fs = require('fs'), crypto = require('crypto');
const root = path.resolve(__dirname, '..'); const sha = f => crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex');
let n = 0; const ok = (c, m) => { if (!c) { console.error('FAIL: ' + m); process.exit(1); } n++; };
// ---- A1
const ref = path.join(root, 'python_reference/../assets');   // original files were restored byte-identical into assets/
ok(sha(path.join(root, 'assets/sps.ico')) === sha(path.join(root, 'assets/sps_browser.ico')), 'sps.ico must equal sps_browser.ico');
ok(sha(path.join(root, 'assets/logo_256.png')) === sha(path.join(root, 'assets/sps_browser_256.png')), 'logo_256.png must be the original 256 logo');
ok(sha(path.join(root, 'ui/assets/logo.png')) === sha(path.join(root, 'assets/sps_browser_256.png')), 'ui logo must be the original 256 logo');
ok(/ICON\s+"\.\.\/assets\/sps\.ico"/i.test(fs.readFileSync(path.join(root, 'cpp/sps.rc'), 'utf8')), 'exe resource must embed sps.ico');
ok(/SetupIconFile=\.\.\\assets\\sps\.ico/.test(fs.readFileSync(path.join(root, 'installer/SPS_Browser_Setup.iss'), 'utf8')), 'installer icon');
// ---- A2 static
const files = ['chrome.html', 'panel.html', 'settings.html', 'newtab.html', 'print.html'].map(f => path.join(root, 'ui', f)).concat(fs.readdirSync(path.join(root, 'ui/assets')).filter(f => f.endsWith('.js') && f !== 'icons.js').map(f => path.join(root, 'ui/assets', f)));
for (const f of files) { const t = fs.readFileSync(f, 'utf8'); ok(!/class=\\?"ic ic-/.test(t), 'legacy <i class="ic ic-*"> markup left in ' + path.basename(f)); ok(path.basename(f) === 'guard.js' || !/\.(png|gif|jpg)['")]/.test(t.replace(/logo[_0-9a-z]*\.png/g, '').replace(/\.download="[^"]*"/g, '')) || /favicon/.test(t), 'bitmap icon reference in ' + path.basename(f)); }
const css = fs.readFileSync(path.join(root, 'ui/assets/icons.css'), 'utf8'); ok(!/mask|url\(/.test(css), 'icons.css must not use masks or bitmaps');
// ---- A2 runtime
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = [];
  p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
  await p.goto('file://' + path.join(root, 'ui/chrome.html')); await p.waitForTimeout(150);
  const r = await p.evaluate(() => { const all = ICONS.map(n => { const d = document.createElement('div'); d.innerHTML = icon(n, 20); const s = d.firstChild; return { n, tag: s.tagName, d: s.querySelector('path').getAttribute('d').length, cls: s.getAttribute('class') }; }); return { all, menu: !!document.querySelector('#p-menu svg.ic-dots'), unknown: icon('does-not-exist') }; });
  ok(r.all.length >= 91 && r.all.every(i => i.tag === 'svg' && i.d > 5 && i.cls === 'ic ic-' + i.n), 'every icon must render as an inline svg with a path'); ok(r.menu, 'menu button must hold the inline svg'); ok(r.unknown === '' && errs.length === 1, 'unknown icon names must be reported, never silently replaced');
  // animation: hover moves the icon, press shrinks it, anim=off disables motion
  const T = async sel => p.evaluate(s => getComputedStyle(document.querySelector(s)).transform, sel);
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<button id=tb style="position:fixed;left:300px;top:300px;width:40px;height:40px">' + icon('gear', 20) + '</button><button id=tb2 style="position:fixed;left:360px;top:300px;width:40px;height:40px">' + icon('back', 20) + '</button>'); });
  ok((await T('#tb svg')) === 'none' || /matrix\(1, 0, 0, 1, 0, 0\)/.test(await T('#tb svg')), 'icon at rest has no transform');
  await p.hover('#tb'); await p.waitForTimeout(450); const hov = await T('#tb svg'); ok(hov !== 'none' && !/matrix\(1, 0, 0, 1, 0, 0\)/.test(hov), 'gear must animate on hover: ' + hov);
  await p.mouse.down(); await p.waitForTimeout(250); const prs = await T('#tb svg'); ok(prs !== hov, 'icon must react to press'); await p.mouse.up();
  await p.hover('#tb2'); await p.waitForTimeout(450); ok(/matrix\(1\.1.*-2/.test(await T('#tb2 svg')) || /-2, 0\)/.test(await T('#tb2 svg')), 'back arrow nudges left on hover: ' + await T('#tb2 svg'));
  await p.evaluate(() => document.documentElement.setAttribute('data-anim', 'off')); await p.mouse.move(0, 0); await p.hover('#tb'); await p.waitForTimeout(100);
  ok(/matrix\(1, 0, 0, 1, 0, 0\)|none/.test(await T('#tb svg')), 'animations off => icons stay still');
  // every page that shows icons has them resolved (no unknown-name errors while walking the side panel)
  const q = await b.newPage(); const perr = [];
  q.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) perr.push(m.text()); }); q.on('pageerror', () => {});
  await q.addInitScript(() => { window.cefQuery = function (o) { try { o.onSuccess && o.onSuccess('{}'); } catch (e) {} }; });
  await q.goto('file://' + path.join(root, 'ui/panel.html')); await q.waitForTimeout(300);
  await q.evaluate(() => { TABS.forEach(t => { try { show(t[0]); } catch (e) {} }); });
  ok(perr.length === 0, 'unknown icon names in side panel: ' + perr.join(','));
  await b.close(); console.log('icons ok (' + n + ' checks, ' + r.all.length + ' inline svg icons)');
})();
