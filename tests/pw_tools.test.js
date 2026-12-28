// Side panel > Passwords: generator dialog (characters and passphrase), strength meter, add / edit dialog, password checkup (local, leaks, progress, stop, offline) with a model of the C++ commands.
// The real rules (strength, generator, weak/reused, SHA-1 range matching) are unit-tested in Rust (rust/sps_safety/src/pwcheck.rs).  node tests/pw_tools.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 900, height: 1000 } }); const errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
  await p.addInitScript(() => {
    window.__calls = [];
    window.__S = { list: [{ host: 'a.com', user: 'ann', pass: 'Same-pw-1234!' }, { host: 'b.com', user: 'ann', pass: 'Same-pw-1234!' }, { host: 'c.com', user: 'bob', pass: '123456' }, { host: 'd.com', user: 'cy', pass: 'vK2#9mQ!xT7pLw' }],
      polls: 0, offline: false, started: false, leaks: false };
    const pub = () => window.__S.list.map((e, i) => ({ id: i, host: e.host, user: e.user, ts: 1 }));
    const issues = (S) => { const o = []; S.list.forEach((e, i) => { if (S.list.filter(x => x.pass === e.pass).length > 1) o.push({ kind: 'reused', id: String(i), site: e.host, user: e.user, why: 'Same password on 2 saved logins' }); });
      S.list.forEach((e, i) => { if (e.pass === '123456') o.push({ kind: 'weak', id: String(i), site: e.host, user: e.user, why: 'Weak: one of the most common passwords' }); });
      if (S.leaks && !S.offline) o.push({ kind: 'leaked', id: '3', site: 'd.com', user: 'cy', why: 'Found in 9,545,824 known data leaks - change it now' }); return o; };
    window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request), S = window.__S; window.__calls.push(m); let r = {};
      switch (m.cmd) {
        case 'vaultStatus': r = { set: false, unlocked: true, open: true, problem: false, count: S.list.length, legacy: false }; break;
        case 'vaultList': r = pub(); break;
        case 'pwGenerate': {
          const sel = m.mode ? 'words' : [m.upper && 'U', m.lower && 'l', m.digits && 'd', m.symbols && 's'].filter(Boolean).join('');
          if (!m.mode && !sel) { r = { ok: false, error: 'bad_options' }; break; }
          r = m.mode ? { ok: true, password: Array.from({ length: m.length }, (_, i) => (m.capitalize ? 'Word' : 'word') + i).join(m.sep) + (m.addNumber ? m.sep + '42' : ''), bits: m.length * 8 + (m.addNumber ? 6.6 : 0) }
                     : { ok: true, password: ('Ab3$'.repeat(40)).slice(0, m.length), bits: m.length * 5 }; break; }
        case 'pwStrength': r = m.pass === 'password' ? { bits: 0, score: 0, label: 'Very weak', tips: ['one of the most common passwords', 'use at least 12 characters'] } : { bits: 100, score: 4, label: 'Very strong', tips: ['use a different password on every site'] }; break;
        case 'vaultAdd': S.list.push({ host: m.host, user: m.user, pass: m.pass }); r = { added: 1 }; break;
        case 'vaultUpdate': { const e = S.list[m.id]; e.host = m.host; e.user = m.user; if (m.pass) e.pass = m.pass; r = { ok: true }; break; }
        case 'vaultExport': r = m.format === 'encrypted' && (m.passphrase || '').length < 8 ? { ok: false, error: 'short' } : { ok: true, filename: m.format === 'csv' ? 'sps_passwords.csv' : 'sps_passwords.spspw', text: m.format === 'csv' ? 'name,url,username,password\r\n' : 'SPSPW1\nBLOB\n', count: S.list.length }; break;
        case 'vaultImportBackup': r = m.passphrase === 'right-pass-1' ? { ok: true, added: 2, skipped: 1 } : { ok: false, error: 'wrong' }; break;
        case 'vaultReveal': r = { pass: S.list[m.id].pass }; break;
        case 'vaultCheckup': S.started = true; S.leaks = !!m.leaks; S.polls = 0; r = { ok: true }; break;
        case 'vaultCheckupStop': S.polls = 99; S.stopped = true; r = {}; break;
        case 'vaultCheckupStatus': {
          if (!S.started) { r = { started: false }; break; }
          S.polls++; const fin = !S.leaks || S.polls > 3;
          r = { started: true, finished: fin, offline: fin && S.leaks && S.offline, stopped: !!S.stopped, checked: fin ? 3 : S.polls, total: 3, entries: S.list.length, issues: issues(S) }; break; }
        default: r = {};
      }
      setTimeout(() => onSuccess(JSON.stringify(r)), 1); };
  });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'panel.html')); await p.waitForTimeout(300);
  await p.evaluate(() => show('passwords')); await p.waitForSelector('#plist .row'); assert.strictEqual(await p.locator('#plist .row').count(), 4);
  const calls = () => p.evaluate(() => window.__calls.map(c => c.cmd));
  // ---- generator ----
  await p.click('#add'); await p.waitForSelector('.pwt-modal #ep'); await p.click('#eg'); await p.waitForSelector('#gout');
  await p.waitForFunction(() => document.getElementById('gout').textContent.length === 20);
  assert.ok(/Very strong|Strong/.test(await p.innerText('#gbar')), 'strength shown');
  await p.fill('#gl', '32'); await p.waitForFunction(() => document.getElementById('gout').textContent.length === 32);
  await p.uncheck('[data-o=upper]'); await p.uncheck('[data-o=lower]'); await p.uncheck('[data-o=symbols]'); await p.click('[data-o=digits]');
  assert.ok(await p.isChecked('[data-o=digits]'), 'the last kind cannot be switched off');
  await p.click('[data-m="1"]'); await p.waitForFunction(() => /^Word0-Word1-Word2-Word3-Word4-Word5-42$/.test(document.getElementById('gout').textContent));
  await p.selectOption('#gsep', '.'); await p.waitForFunction(() => document.getElementById('gout').textContent.indexOf('Word0.Word1') === 0);
  await p.uncheck('[data-o=capitalize]'); await p.uncheck('[data-o=addNumber]'); await p.waitForFunction(() => /^word0\.word1\.word2\.word3\.word4\.word5$/.test(document.getElementById('gout').textContent));
  const gen = await p.innerText('#gout'); await p.click('.pwt-modal [data-y]:has-text("Use this")'); await p.waitForSelector('#gout', { state: 'detached' });
  assert.strictEqual(await p.inputValue('#ep'), gen, 'generated password goes into the field');
  assert.strictEqual(await p.getAttribute('#ep', 'type'), 'text');
  // ---- meter + add ----
  await p.fill('#ep', 'password'); await p.waitForFunction(() => /Very weak/.test(document.getElementById('em').innerText));
  await p.click('#eeye'); assert.strictEqual(await p.getAttribute('#ep', 'type'), 'password');
  await p.click('.pwt-modal [data-y]:has-text("Save")'); await p.waitForFunction(() => /Enter a website/.test(document.getElementById('eerr').textContent));
  await p.fill('#eh', 'new.example'); await p.fill('#eu', 'me'); await p.click('.pwt-modal [data-y]:has-text("Save")'); await p.waitForSelector('.pwt-modal', { state: 'detached' });
  await p.waitForFunction(() => document.querySelectorAll('#plist .row').length === 5);
  // ---- edit ----
  await p.click('#plist .row:nth-child(3) [data-a=edit]'); await p.waitForSelector('#eh'); assert.strictEqual(await p.inputValue('#eh'), 'c.com');
  assert.ok(/empty keeps/.test(await p.getAttribute('#ep', 'placeholder')));
  await p.fill('#eu', 'bobby'); await p.click('.pwt-modal [data-y]:has-text("Save")'); await p.waitForSelector('.pwt-modal', { state: 'detached' });
  const upd = await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vaultUpdate').pop()); assert.strictEqual(upd.user, 'bobby'); assert.strictEqual(upd.pass, '', 'empty password keeps the old one');
  assert.strictEqual(await p.evaluate(() => window.__S.list[2].pass), '123456');
  await p.keyboard.press('Escape');
  // ---- checkup: local only ----
  await p.click('#brc'); await p.waitForSelector('#cl'); await p.click('#cl'); await p.waitForFunction(() => /problems? found/.test(document.getElementById('cp').innerText));
  let t = await p.innerText('#cp'); assert.ok(/REUSED/.test(t) && /WEAK/.test(t) && !/LEAKED/.test(t), t);
  assert.strictEqual(await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vaultCheckup').pop().leaks), false);
  assert.ok(!/Same-pw-1234|123456|vK2#/.test(await p.evaluate(() => document.body.innerText.replace(/Weak: one of the most common passwords/, ''))), 'no password text in the page');
  // ---- checkup: leaks with progress ----
  await p.click('#cf'); await p.waitForFunction(() => /Checking leaks/.test(document.getElementById('cp').innerText));
  await p.waitForFunction(() => /LEAKED/.test(document.getElementById('cp').innerText), null, { timeout: 8000 });
  assert.ok(/9,545,824/.test(await p.innerText('#cp')));
  await p.click('#cp [data-c=open]'); assert.ok((await calls()).includes('openUrl'));
  await p.click('#cp [data-c=edit][data-id="3"]'); await p.waitForSelector('#eh'); assert.strictEqual(await p.inputValue('#eh'), 'd.com'); await p.keyboard.press('Escape');
  // ---- checkup: offline ----
  await p.evaluate(() => { window.__S.offline = true; }); await p.click('#cf'); await p.waitForFunction(() => /Could not reach the leak service/.test(document.getElementById('cp').innerText), null, { timeout: 8000 });
  assert.ok(!/LEAKED/.test(await p.innerText('#cp')));
  // ---- export / import backup ----
  await p.click('#xp'); await p.waitForSelector('#xp1'); await p.click('.pwt-modal [data-y]'); await p.waitForFunction(() => /at least 8/.test(document.getElementById('xerr').textContent));
  await p.fill('#xp1', 'right-pass-1'); await p.fill('#xp2', 'different-pass'); await p.click('.pwt-modal [data-y]'); await p.waitForFunction(() => /not the same/.test(document.getElementById('xerr').textContent));
  await p.fill('#xp2', 'right-pass-1'); const dl = p.waitForEvent('download'); await p.click('.pwt-modal [data-y]'); const d = await dl; assert.strictEqual(d.suggestedFilename(), 'sps_passwords.spspw');
  await p.waitForSelector('.pwt-modal', { state: 'detached' });
  await p.click('#xp'); await p.waitForSelector('#xp1'); await p.check('[name=xf][value=csv]'); assert.strictEqual(await p.isVisible('#xp1'), false);
  const dl2 = p.waitForEvent('download'); await p.click('.pwt-modal [data-y]'); assert.strictEqual((await dl2).suggestedFilename(), 'sps_passwords.csv');
  const fs = require('fs'), os = require('os'); const td = fs.mkdtempSync(path.join(os.tmpdir(), 'sps-pw-')); const bf = path.join(td, 'b.spspw'); fs.writeFileSync(bf, 'SPSPW1\nBLOB\n');
  await p.setInputFiles('#bfile', bf); await p.waitForSelector('.modal input, input[type=password]'); await p.fill('.card input[type=password]', 'bad'); await p.click('[data-y]');
  await p.waitForFunction(() => /Wrong passphrase/.test(document.body.innerText));
  await p.setInputFiles('#bfile', bf); await p.waitForSelector('.card input[type=password]'); await p.fill('.card input[type=password]', 'right-pass-1'); await p.click('[data-y]');
  await p.waitForFunction(() => /Imported 2 logins \(1 already saved\)/.test(document.body.innerText));
  // ---- animations off ----
  await p.evaluate(() => document.documentElement.setAttribute('data-anim', 'off'));
  fs.rmSync(td, { recursive: true, force: true });
  assert.deepStrictEqual(errs, [], errs.join('\n')); await b.close(); console.log('pw_tools: all checks passed');
})().catch(e => { console.error(e); process.exit(1); });
