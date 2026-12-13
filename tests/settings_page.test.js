// Settings page: every catalog setting is reachable, search/filter/toggle/save/reset work, special panels render.  node tests/settings_page.test.js [shotdir]
const { chromium } = require('playwright'); const path = require('path'); const fs = require('fs');
const root = 'file://' + path.resolve(__dirname, '..', 'ui') + '/';
let bad = 0; const ok = (c, m) => { if (!c) { bad++; console.log('FAIL', m); } else console.log('ok  ', m); };
const mock = `
window.__store={};window.__saved={};window.__log=[];
window.cefQuery=function(o){var m=JSON.parse(o.request),r={};window.__log.push(m);
 if(m.cmd==='getSettings')r=Object.assign({},window.__saved);
 else if(m.cmd==='setSetting'){window.__saved[m.key]=m.value;r={ok:true,needs_restart:m.key==='hardware_accel'}}
 else if(m.cmd==='resetSetting'){if(m.key)delete window.__saved[m.key];else window.__saved={};r={ok:true}}
 else if(m.cmd==='siteRuleList')r=window.__rules||{};
 else if(m.cmd==='siteRuleSet'){window.__rules=window.__rules||{};(window.__rules[m.host]=window.__rules[m.host]||{})[m.key]=m.value;r={ok:true}}
 else if(m.cmd==='sandboxStatus')r={os:'linux',level:'high',layers:['bubblewrap','seccomp'],notes:['bwrap missing']};
 else if(m.cmd==='filterStats')r={rules:81234,blocked_total:12};
 else if(m.cmd==='lockdownCheck')r={action:'block',reason:'Lockdown: x is not on your whitelist.'};
 else if(m.cmd==='lockdownOn'||m.cmd==='lockdownOff')r={ok:true};
 else if(m.cmd==='extList')r={list:[{id:'a',name:'Dark Reader',version:'1.0',description:'d',scripts:2,rules:0,enabled:true}]};
 else if(m.cmd==='vpnCheck')r={ok:true,summary:'1 peer',errors:[],warnings:['no kill switch']};
 else if(m.cmd==='storeGet')r={};
 setTimeout(function(){o.onSuccess(JSON.stringify(r))},2)};`;
(async () => {
  const b = await chromium.launch(); const shots = process.argv[2]; if (shots) fs.mkdirSync(shots, { recursive: true });
  const ctx = await b.newContext({ viewport: { width: 1280, height: 900 } }); const p = await ctx.newPage();
  const errs = []; p.on('pageerror', e => errs.push(e.message)); await p.addInitScript(mock);
  await p.goto(root + 'settings.html'); await p.waitForTimeout(150);
  const cat = await p.evaluate(() => SPS_CATALOG); const total = cat.reduce((n, c) => n + c.items.length, 0);
  ok(total >= 372, 'catalog has ' + total + ' settings');
  ok(await p.locator('#nav .nav-i').count() === cat.length, 'one nav entry per category (' + cat.length + ')');
  // search finds a v34 setting and a Python-only name
  await p.fill('#q', 'lockdown'); await p.waitForTimeout(50);
  ok(await p.locator('.set').count() >= 6, 'search "lockdown" shows the lockdown settings');
  await p.fill('#q', 'js_enabled'); await p.waitForTimeout(50);
  ok(await p.locator('.set[data-k="javascript"]').count() === 1, 'search by old Python key finds JavaScript');
  await p.fill('#q', '');
  // every setting renders when walking all categories
  let seen = 0; for (const c of cat) { await p.click('[data-c="' + c.id + '"]'); await p.waitForTimeout(30); seen += await p.locator('.group .set[data-k]').count(); }
  ok(seen + 2 === total, 'all ' + total + ' settings have a row (' + seen + '; safe_player_on and safe_player_pin live in the Safe video player panel)');
  // toggle persists + changed marker + reset
  await p.click('[data-c="security"]'); await p.click('.set[data-k="javascript"] .sw'); await p.waitForTimeout(40);
  ok(await p.evaluate(() => window.__saved.javascript === false), 'toggle saves javascript=false');
  ok(await p.locator('.set[data-k="javascript"].chg').count() === 1, 'changed marker shown');
  await p.click('.set[data-k="javascript"] .reset', { force: true }); await p.waitForTimeout(60);
  ok(await p.evaluate(() => !('javascript' in window.__saved)), 'reset removes the stored value');
  // restart banner
  await p.click('[data-c="performance"]'); const hw = p.locator('.set[data-k="hardware_accel"] .sw'); if (await hw.count()) { await hw.click(); await p.waitForTimeout(40); ok(await p.locator('#banner.on').count() === 1, 'restart banner appears'); }
  // number + select + text
  await p.click('[data-c="anim"]'); await p.waitForTimeout(30);
  await p.selectOption('[data-k2="animation_style"]', 'bouncy'); await p.waitForTimeout(40);
  ok(await p.evaluate(() => window.__saved.animation_style === 'bouncy'), 'select saves animation_style');
  await p.fill('[data-n="animation_speed"]', '2'); await p.waitForTimeout(450);
  ok(await p.evaluate(() => window.__saved.animation_speed === 2), 'number saves animation_speed');
  // panels
  await p.click('[data-c="lockdown"]'); ok(await p.locator('#lk').count() === 1, 'lockdown panel'); await p.fill('#lkt', 'http://x.com'); await p.click('#lktb'); await p.waitForTimeout(40);
  ok((await p.textContent('#lkres')).includes('Blocked'), 'lockdown check shows result');
  if (shots) await p.screenshot({ path: path.join(shots, 'settings-lockdown.png') });
  await p.click('[data-c="sandbox"]'); await p.waitForTimeout(60); ok((await p.textContent('#sbx')).includes('bubblewrap'), 'sandbox status panel');
  await p.click('[data-c="adblock"]'); await p.waitForTimeout(60); ok((await p.textContent('#fst')).includes('81234'), 'filter stats panel');
  await p.click('[data-c="network"]'); ok(await p.locator('#wgc').count() === 1, 'wireguard panel'); await p.evaluate(() => { document.querySelector('.vb-adv').open = true; }); await p.fill('#wgc', '[Interface]'); await p.click('#wgv'); await p.waitForTimeout(250);
  ok((await p.textContent('#wgr')).includes('valid'), 'wireguard check result');
  await p.click('[data-c="extensions"]').catch(() => {}); 
  await p.click('[data-c="persite"]'); await p.fill('#psh', 'example.com'); await p.click('#psa'); await p.waitForTimeout(80);
  ok(await p.locator('#psl select').count() >= 40, 'per-site rule table has all switches');
  await p.locator('#psl summary').first().click();
  await p.selectOption('#psl select[data-sk="images"]', 'block'); await p.waitForTimeout(60);
  ok(await p.evaluate(() => window.__rules['example.com'].images === 'block'), 'per-site images rule saved');
  if (shots) { await p.click('[data-c="security"]'); await p.screenshot({ path: path.join(shots, 'settings-security.png'), fullPage: false }); await p.emulateMedia({ colorScheme: 'dark' }); await p.screenshot({ path: path.join(shots, 'settings-dark.png') }); }
  ok(errs.length === 0, 'no page errors ' + errs.join('|'));
  await b.close(); console.log(bad ? bad + ' FAILED' : 'ALL OK'); process.exit(bad ? 1 : 0);
})();
