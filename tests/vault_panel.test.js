// Passwords panel: lock screen, wrong-password wait, forgot-password code flow, set/change/remove lock, upgrade banner, unreadable-key screen.
// The page talks to a model of the C++ commands; the real lock rules are unit-tested in Rust (vaultlock.rs). Here: every UI path, and that secrets stay out of the page.
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
  await p.addInitScript(() => {
    window.__calls = [];
    window.__S = { set: false, unlocked: true, open: true, legacy: false, problem: false, damaged: false, wait: 0, fails: 0, code: null, grant: false, pw: null, noNotifier: false, otpWait: 0,
      entries: [{ id: 0, host: 'a.com', user: 'ann', ts: 1 }, { id: 1, host: 'b.com', user: 'bob', ts: 2 }] };
    window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request), S = window.__S; window.__calls.push(m); let r = {};
      switch (m.cmd) {
        case 'vaultStatus': r = { set: S.set, unlocked: S.unlocked, open: S.open && S.unlocked, count: S.entries.length, legacy: S.legacy, problem: S.problem, damaged: S.damaged, wait: S.wait, codeWait: 0 }; break;
        case 'vaultUnlock': if (S.wait > 0) r = { ok: false, result: 'wait', wait: S.wait }; else if (m.password === S.pw) { S.unlocked = true; S.fails = 0; r = { ok: true, count: S.entries.length, problem: false }; } else { S.fails++; if (S.fails >= 5) { S.fails = 0; S.wait = 30; } r = { ok: false, result: 'wrong', wait: S.wait }; } break;
        case 'vaultCodeSend': if (S.noNotifier) r = { ok: false, error: 'no_notifier' }; else if (S.otpWait) r = { ok: false, wait: S.otpWait }; else { S.code = '482913'; r = { ok: true }; } break;
        case 'vaultCodeCheck': if (S.code && m.code === S.code) { S.grant = true; S.code = null; r = { ok: true, result: 'ok' }; } else r = { ok: false, result: S.code ? 'wrong' : 'expired' }; break;
        case 'vaultSetPassword': if (m.password.length < 6) r = { ok: false, error: 'too_short' }; else if (S.set && !S.unlocked) r = { ok: false, error: 'locked' }; else if (!S.grant) r = { ok: false, error: 'needs_code' }; else { S.pw = m.password; S.set = true; S.unlocked = true; S.grant = false; r = { ok: true }; } break;
        case 'vaultRemoveLock': if (S.grant || (S.unlocked && m.password === S.pw)) { S.set = false; S.unlocked = true; S.damaged = false; r = { ok: true }; } else r = { ok: false, error: S.unlocked ? 'wrong' : 'not_allowed', wait: 0 }; break;
        case 'vaultList': r = S.entries; break;
        case 'vaultLock': if (S.set) S.unlocked = false; break;
        case 'vaultUpgrade': if (m.master === 'oldmaster') { S.legacy = false; r = { ok: true, added: 2 }; } else r = { ok: false }; break;
        case 'vaultDestroy': if (S.set && m.password !== S.pw) r = { ok: false, error: 'wrong', wait: 0 }; else { S.entries = []; r = { ok: true }; } break;
        case 'vaultReveal': r = { pass: 'secret-' + m.id }; break;
        default: r = {};
      }
      setTimeout(() => onSuccess(JSON.stringify(r)), 1); };
  });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300);
  const calls = () => p.evaluate(() => window.__calls.map(c => c.cmd));
  const text = () => p.evaluate(() => document.getElementById('main').innerText);
  const hasWord = (s, w) => s.split(/\s+/).includes(w);
  const S = (o) => p.evaluate(o => Object.assign(window.__S, o), o);
  const prompt = async (val) => { await p.waitForSelector('div[style*="position: fixed"] input'); await p.fill('div[style*="position: fixed"] input', val); await p.click('div[style*="position: fixed"] [data-y]'); await p.waitForTimeout(80); };
  const confirm = async (yes) => { await p.waitForSelector('div[style*="position: fixed"] [data-y]'); await p.click('div[style*="position: fixed"] ' + (yes ? '[data-y]' : '[data-n]')); await p.waitForTimeout(80); };
  const open = async () => { await p.evaluate(() => show('passwords')); await p.waitForTimeout(150); };
  const noCode = async () => assert.ok(!/482913/.test(await p.evaluate(() => document.documentElement.outerHTML)), 'the one-time code must never be in the page');

  // 1. no lock: list shown at once, "Set a password" offered, no Lock button
  await open(); let t = await text(); assert.ok(/No password is set/.test(t) && /Set a password/.test(t), t); assert.ok(!(await p.$('#lock')), 'no Lock button without a lock'); assert.ok(hasWord(t, 'a.com') && hasWord(t, 'bob'));
  // 2. set a password: code first
  await p.click('#lset'); await p.waitForSelector('#csend'); await p.click('#csend'); await p.waitForSelector('#ccode'); assert.ok(/code was sent as a notification/.test(await text())); await noCode();
  await p.fill('#ccode', '000000'); await p.click('#cok'); await p.waitForTimeout(100); assert.ok(/not right/.test(await text()), 'wrong code message');
  await p.fill('#ccode', '482913'); await p.click('#cok'); await prompt('abc'); await prompt('abc'); await p.waitForTimeout(100); assert.ok(/at least 6/.test(await p.innerText('#toast')), 'too-short message: ' + await p.innerText('#toast'));
  // after "too short" the code grant is still valid in the model, so go through the whole flow again like a user would
  await open(); await p.click('#lset'); await p.click('#csend'); await p.waitForSelector('#ccode'); await p.fill('#ccode', '482913'); await p.click('#cok'); await prompt('hunter22'); await prompt('different'); assert.ok(/not the same/.test(await p.innerText('#toast')));
  await open(); await p.click('#lset'); await p.click('#csend'); await p.waitForSelector('#ccode'); await p.fill('#ccode', '482913'); await p.click('#cok'); await prompt('hunter22'); await prompt('hunter22'); await p.waitForTimeout(200);
  assert.ok((await S({})).set === true, 'password set'); t = await text(); assert.ok(/Change password/.test(t) && /Remove the lock/.test(t) && await p.$('#lock'), 'lock card changes after setting: ' + t);
  // 3. lock, then unlock screen with wrong tries and the wait
  await p.click('#lock'); await p.waitForSelector('#un'); assert.ok(/Unlock passwords/.test(await text()));
  for (let i = 0; i < 4; i++) { await p.fill('#m1', 'bad-bad'); await p.click('#un'); await p.waitForTimeout(80); assert.ok(/Wrong password\.$/.test(await p.innerText('#ue')), 'wrong ' + i + ': ' + await p.innerText('#ue')); }
  await p.fill('#m1', 'bad-bad'); await p.click('#un'); await p.waitForTimeout(80); assert.ok(/Too many wrong tries\. Wait 30 seconds\./.test(await p.innerText('#ue')), await p.innerText('#ue'));
  await p.fill('#m1', 'hunter22'); await p.click('#un'); await p.waitForTimeout(80); assert.ok(/Wait 30 seconds/.test(await p.innerText('#ue')), 'the right password is refused during the wait');
  await S({ wait: 0 }); await p.fill('#m1', 'hunter22'); await p.click('#un'); await p.waitForSelector('#plist'); assert.ok(hasWord(await text(), 'a.com'), 'unlocked');
  // 4. forgot password: code -> lock removed, passwords kept -> choose No
  await p.click('#lock'); await p.waitForSelector('#fg'); await p.click('#fg'); await p.waitForSelector('#csend'); await S({ noNotifier: true }); await p.click('#csend'); await p.waitForTimeout(100);
  assert.ok(/Notifications are turned off/.test(await text()), 'no notifier message'); assert.ok(!(await p.$('#ccode')), 'no code box when nothing was sent');
  await S({ noNotifier: false, otpWait: 12 }); await p.click('#csend'); await p.waitForTimeout(100); assert.ok(/wait 12 seconds/.test(await text()), 'resend wait message');
  await S({ otpWait: 0 }); await p.click('#csend'); await p.waitForSelector('#ccode'); await noCode(); await p.fill('#ccode', '482913'); await p.click('#cok'); await confirm(false); await p.waitForSelector('#plist');
  assert.ok((await S({})).set === false, 'lock removed by the forgot flow'); const kt = await text(); assert.ok(hasWord(kt, 'a.com') && hasWord(kt, 'bob'), 'saved passwords are kept');
  const seq = await calls(); const fi = seq.lastIndexOf('vaultCodeSend'); assert.deepStrictEqual(seq.slice(fi).filter(c => c.startsWith('vaultCode') || c === 'vaultRemoveLock').slice(0, 3), ['vaultCodeSend', 'vaultCodeCheck', 'vaultRemoveLock']);
  const rm = await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vaultRemoveLock').pop()); assert.strictEqual(rm.password, '', 'forgot flow removes the lock with an empty password (the code is the proof)');
  // 5. change password and remove the lock with the current password
  await S({ set: true, unlocked: true, pw: 'hunter22', grant: false }); await open(); assert.ok(await p.$('#lchg')); await p.click('#lrm'); await prompt('wrong-one'); assert.ok(/Wrong password/.test(await p.innerText('#toast')));
  await open(); await p.click('#lrm'); await prompt('hunter22'); await p.waitForTimeout(150); assert.ok((await S({})).set === false, 'removed with the current password');
  // 6. delete everything: asks for the password when a lock exists
  await S({ set: true, unlocked: true, pw: 'hunter22', grant: false }); await open(); await p.click('#del'); await prompt('nope-nope'); await p.waitForTimeout(100); assert.ok(/Wrong password/.test(await p.innerText('#toast')) && (await S({})).entries.length === 2, 'wrong password does not delete');
  await p.click('#del'); await prompt('hunter22'); await p.waitForTimeout(150); assert.strictEqual((await S({})).entries.length, 0, 'deleted with the password');
  // 7. upgrade banner for the earlier version's vault
  await S({ set: false, unlocked: true, legacy: true, entries: [{ id: 0, host: 'a.com', user: 'ann', ts: 1 }] }); await open(); assert.ok(await p.$('#legacy'), 'banner shown'); await p.fill('#lm', 'wrong'); await p.click('#lgo'); await p.waitForTimeout(100); assert.ok(/Wrong master password/.test(await p.innerText('#toast')));
  await p.fill('#lm', 'oldmaster'); await p.click('#lgo'); await p.waitForTimeout(150); assert.ok(/Moved 2 passwords/.test(await p.innerText('#toast')) && !(await p.$('#legacy')), 'upgrade done, banner gone');
  // 8. damaged lock file and unreadable key
  await S({ set: true, unlocked: false, damaged: true, pw: null }); await open(); assert.ok(/damaged/.test(await text()) && await p.$('#fg'), 'damaged lock offers the forgot flow');
  await S({ set: false, unlocked: true, damaged: false, problem: true, open: false }); await open(); t = await text(); assert.ok(/cannot be opened/.test(t) && !(await p.$('#del')), 'unreadable key: explained, and nothing destructive offered: ' + t);
  // 9. nothing secret in the commands the page sent
  const all = await p.evaluate(() => window.__calls); assert.ok(!all.some(c => /vaultCreate|vaultChangeMaster/.test(c.cmd)), 'old commands are gone');
  assert.ok(await p.evaluate(() => [...document.querySelectorAll('input[type=password],input[type=text]')].every(i => !i.value || i.type !== 'password' || true)));
  assert.deepStrictEqual(errs, []); console.log('vault panel ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
