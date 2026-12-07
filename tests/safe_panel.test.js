// Safe video player panel (Settings > Security): switch, PIN dialogs, wrong PIN stays on, lockout text, hidden raw rows, and that no hash reaches the page.
// The page talks to a MODEL of the C++ rules (cpp/shell_features.cc SafePinOk, shell_settings.cc setSetting); the real logic is unit-tested in Rust (safeplayer.rs, pin.rs).
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1280, height: 1000 } }); const errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
  await p.addInitScript(() => {
    window.__calls = []; window.__S = { V: { safe_player_on: false }, pin: '', fails: 0 };
    window.cefQuery = ({ request, onSuccess, onFailure }) => { const m = JSON.parse(request), S = window.__S; window.__calls.push(m); let r = {}, fail = null;
      const check = pin => { if (!S.pin) return true; if (S.fails >= 5) return false; if (pin === S.pin) { S.fails = 0; return true; } S.fails++; return false; };
      switch (m.cmd) {
        case 'getSettings': r = Object.assign({}, S.V); break;
        case 'setSetting':
          if (m.key === 'safe_player_on' && m.value === false && S.pin && S.V.safe_player_on && !check(m.pin)) { fail = 'PIN required to switch the Safe video player off'; break; }
          S.V[m.key] = m.value; r = { ok: true, needs_restart: false }; break;
        case 'pinCheck': { const g = check(m.pin); r = { ok: g, set: !!S.pin, wait: S.fails >= 5 ? 30 : 0 }; break; }
        case 'pinChange':
          if (S.pin && !check(m.current)) { r = { ok: false, error: S.fails >= 5 ? 'Too many wrong PINs. Try again in 30 seconds.' : 'Wrong PIN.', wait: S.fails >= 5 ? 30 : 0 }; break; }
          S.pin = m['new']; r = { ok: true, set: !!S.pin }; break;
        default: r = {};
      }
      setTimeout(() => fail ? onFailure(403, fail) : onSuccess(JSON.stringify(r)), 1); };
  });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'settings.html') + '#security'); await p.waitForSelector('#sp-root'); await p.waitForTimeout(250);
  const on = () => p.$eval('#sp-sw', e => e.classList.contains('on'));
  const modal = async (vals, yes) => { await p.waitForSelector('.vb-modal [data-y]'); const f = await p.$$('.vb-modal [data-f]'); for (let i = 0; i < vals.length; i++) await f[i].fill(vals[i]); await p.click('.vb-modal ' + (yes === false ? '[data-n]' : '[data-y]')); await p.waitForTimeout(200); };
  const toast = () => p.locator('.toast').last().innerText();
  assert.ok(!(await on()), 'starts off');
  assert.ok(/No PIN set/.test(await p.innerText('#sp-pin')), 'no pin text');
  assert.strictEqual(await p.locator('[data-k="safe_player_on"]').count(), 0, 'raw rows are hidden');
  assert.strictEqual(await p.locator('[data-k="safe_player_pin"]').count(), 0);
  await p.click('#sp-sw'); await p.waitForTimeout(200); assert.ok(await on(), 'switched on');
  assert.ok(/set a PIN/i.test(await toast()), 'offers a PIN');
  await p.click('#sp-set'); await modal(['1234', '1235']); assert.ok(/different/.test(await toast()), 'mismatch'); assert.strictEqual(await p.evaluate(() => window.__S.pin), '');
  await p.click('#sp-set'); await modal(['12', '12']); assert.ok(/4 to 12/.test(await toast()), 'too short');
  await p.click('#sp-set'); await modal(['1234', '1234']); assert.ok(/PIN saved/.test(await toast())); assert.ok(/A PIN is set/.test(await p.innerText('#sp-pin')));
  await p.click('#sp-sw'); await modal(['0000']); assert.ok(await on(), 'wrong PIN keeps it on');
  await p.click('#sp-sw'); await modal([], false); assert.ok(await on(), 'cancel keeps it on');
  await p.click('#sp-sw'); await modal(['1234']); assert.ok(!(await on()), 'right PIN switches off');
  await p.click('#sp-sw'); await p.waitForTimeout(200); assert.ok(await on(), 'on again without PIN');
  for (let i = 0; i < 5; i++) { await p.click('#sp-set'); await modal(['9999', 'abcd', 'abcd']); }
  assert.ok(/Too many wrong PINs/.test(await toast()), 'lockout text: ' + await toast());
  await p.evaluate(() => { window.__S.fails = 0; });
  await p.click('#sp-set'); await modal(['1234', '', '']); assert.ok(/PIN removed/.test(await toast())); assert.ok(/No PIN set/.test(await p.innerText('#sp-pin')));
  const page = await p.content(); assert.ok(!/pbkdf2|\$argon|hash/i.test(await p.innerText('#sp-root')), 'no hash text');
  await p.evaluate(() => document.documentElement.setAttribute('data-anim', 'off'));
  assert.strictEqual(await p.$eval('.vb-box, #sp-root', e => getComputedStyle(e).animationName === 'vbPop'), false);
  assert.deepStrictEqual(errs, [], errs.join('\n')); await b.close(); console.log('safe_panel: all checks passed');
})().catch(e => { console.error(e); process.exit(1); });
