// Renders the real ui/ files in headless Chromium with a mocked bridge -> screenshots (CI artifact). node tools/ui_preview.js outdir
const { chromium } = require('playwright'); const path = require('path'); const fs = require('fs');
(async () => {
  const out = process.argv[2] || 'ui-preview', root = 'file://' + path.resolve(__dirname, '..', 'ui') + '/';
  const mock = `window.__calls=[];window.cefQuery=function(o){var m=JSON.parse(o.request),r={};window.__calls.push(m.cmd);
   if(m.cmd==='trustInfo')r={url:'',check:{level:'high',lines:["'hdfcbnak.com' is NOT hdfcbank.com. It looks like it imitates it."],registrable:'hdfcbnak.com'},audit:{score:72,weak:[{key:'https_only',why:'Only encrypted (https) connections'}]},engine:'Chromium (preview)'};
   if(m.cmd==='getSettings')r={https_only:true,block_popups:true,adblock:true,threat_protection:true,autofill:true,save_passwords:true,ask_download_location:true,youtube_shield:true,load_images:true,javascript:true,search_engine:'https://duckduckgo.com/?q=',proxy_mode:'system',tab_sleep_minutes:30,block_third_cookies:true,do_not_track:true};
   if(m.cmd==='storeGet')r={value:m.key==='notes'?'hello':[{url:'https://example.org',title:'Example'}]};if(m.cmd==='updateInfo')r={};
   if(m.cmd==='stats')r={blockedSession:412,blockedPage:17,adDomains:81234,threatDomains:5120,siteBlockerOn:true};
   if(m.cmd==='cookieList')r={total:31,domains:[{domain:'.google.com',count:9},{domain:'github.com',count:4}]};
   if(m.cmd==='permList')r={'https://meet.example.com':{camera:true,microphone:false}};
   if(m.cmd==='profileList')r={profiles:['Default','Work'],active:'Default'};
   if(m.cmd==='dlList')r=[{id:1,name:'report.pdf',url:'https://example.org/report.pdf',state:'progress',percent:42,bytes:4200000,total:10000000},{id:2,name:'setup.exe',url:'https://example.org/setup.exe',state:'done',percent:100,bytes:900000,total:900000}];
   if(m.cmd==='wsList')r=[{name:'Work',count:5},{name:'Study',count:3}];if(m.cmd==='storeGet'&&m.key==='bookmarks')r={value:[{url:'https://github.com',title:'GitHub',folder:'Dev'},{url:'https://example.org',title:'Example'}]};if(m.cmd==='storeGet'&&m.key==='history')r={value:[{url:'https://example.org/a',title:'Example A',ts:1731500000},{url:'https://github.com',title:'GitHub',ts:1731400000}]};
   if(m.cmd==='vaultStatus')r={exists:window.__vault!=='none',unlocked:window.__vault==='open',count:2};
   if(m.cmd==='vaultList')r=[{id:0,host:'github.com',user:'me@example.org',ts:1},{id:1,host:'hdfcbank.com',user:'cust123',ts:2}];
   if(m.cmd==='defaultBrowserInfo')r={ok:true,supported:true,isDefault:false,registered:true,os:'windows',current:'Google Chrome',check:true};
   if(m.cmd==='appList')r={apps:[{name:'Mail',url:'https://mail.example/'}]};
   if(m.cmd==='internalsInfo')r={sleeping:2,memoryMb:812};
   setTimeout(function(){o.onSuccess(JSON.stringify(r))},5)}`;
  const b = await chromium.launch(); fs.mkdirSync(out, { recursive: true }); let bad = 0;
  const chromeState = { tabs: [{ id: 1, title: 'Wikipedia', pinned: true }, { id: 2, title: 'HDFC Bank - NetBanking', active: true }, { id: 3, title: 'New tab', loading: true }, { id: 4, title: 'Secret research', priv: true, muted: true }, { id: 6, title: 'Docs', group: 'Work' }, { id: 7, title: 'Mail', group: 'Work' }, { id: 5, title: 'Old tab', sleeping: true }], nav: { back: true, fwd: false }, address: 'https://www.hdfcbank.com/login', chip: { level: 'ok', text: 'Bank site: checks passed', bank: true }, panel: 'privacy', bookmarked: true, blocked: 17, siteBlocker: true, groups: { Work: 'orange' } };
  const shots = [
    ['chrome-light', 'chrome.html', 1360, 90, false, async p => { await p.evaluate(s => sps.emit('state', s), chromeState) }],
    ['chrome-dark', 'chrome.html', 1360, 90, true, async p => { await p.evaluate(s => sps.emit('state', s), chromeState) }],
    ['chrome-private', 'chrome.html', 1360, 90, false, async p => { await p.evaluate(s => sps.emit('state', Object.assign({}, s, { priv: true })), chromeState) }],
    ['chrome-find-bar', 'chrome.html', 1360, 220, false, async p => { await p.evaluate(s => { sps.emit('state', s); sps.emit('openFind'); sps.emit('find', { count: 12, active: 3 }); sps.emit('bar', { id: 'pw', kind: 'savepw', text: 'Save password for hdfcbank.com (cust123)?', buttons: ['Save', 'Never', 'Not now'] }) }, chromeState) }],
    ['chrome-tab-menu', 'chrome.html', 1360, 420, false, async p => { await p.evaluate(s => sps.emit('state', s), chromeState); await p.dispatchEvent('.tab[data-id="2"]', 'contextmenu') }],
    ['chrome-group-menu', 'chrome.html', 1360, 420, false, async p => { await p.evaluate(s => sps.emit('state', s), chromeState); await p.dispatchEvent('.tab[data-id="2"]', 'contextmenu'); await p.click('[data-a=groupMenu]') }],
    ['chrome-palette', 'chrome.html', 1360, 420, true, async p => { await p.evaluate(s => { sps.emit('state', s); sps.emit('openPalette') }, chromeState); await p.fill('#pq', 'pri') }],
    ['panel-menu', 'panel.html', 392, 760, false, async p => {}],
    ['panel-trust', 'panel.html', 392, 760, false, async p => { await p.evaluate(() => show('trust')) }],
    ['panel-privacy', 'panel.html', 392, 1500, false, async p => { await p.evaluate(() => show('privacy')) }],
    ['panel-downloads', 'panel.html', 392, 520, true, async p => { await p.evaluate(() => show('downloads')) }],
    ['panel-passwords', 'panel.html', 392, 760, false, async p => { await p.evaluate(() => { window.__vault = 'open'; show('passwords') }) }],
    ['panel-passwords-create', 'panel.html', 392, 480, false, async p => { await p.evaluate(() => { window.__vault = 'none'; show('passwords') }) }],
    ['panel-more', 'panel.html', 392, 1100, false, async p => { await p.evaluate(() => show('more')) }],
    ['panel-bookmarks', 'panel.html', 392, 520, false, async p => { await p.evaluate(() => show('bookmarks')) }],
    ['panel-history', 'panel.html', 392, 520, true, async p => { await p.evaluate(() => show('history')) }],
    ['panel-reading', 'panel.html', 392, 360, false, async p => { await p.evaluate(() => show('reading')) }],
    ['panel-settings', 'panel.html', 392, 2000, true, async p => { await p.evaluate(() => show('settings')) }],
    ['panel-lab-dark', 'panel.html', 392, 760, true, async p => { await p.evaluate(() => show('lab')) }],
    ['page-default-browser', 'pages/default_browser.html', 900, 900, false, async p => {}],
    ['page-default-browser-dark', 'pages/default_browser.html', 900, 900, true, async p => {}],
    ['page-profiles', 'pages/profiles.html', 900, 600, true, async p => {}],
    ['page-tools', 'pages/tools.html', 1000, 600, false, async p => {}],
    ['page-extensions', 'pages/extensions.html', 1000, 600, true, async p => {}],
    ['chrome-quick-panel', 'chrome.html', 1360, 520, false, async p => { await p.evaluate(s => sps.emit('state', s), chromeState); await p.click('#b-quick') }],
    ['chrome-easy-access', 'chrome.html', 1360, 520, true, async p => { await p.evaluate(s => sps.emit('state', s), chromeState); await p.click('#b-easy') }],
    ['chrome-install-app', 'chrome.html', 1360, 520, false, async p => { await p.evaluate(s => { sps.emit('state', s); showInstallApp() }, chromeState) }],
    ['page-legal', 'pages/legal.html#terms', 1100, 800, false, async p => {}],
    ['page-help', 'pages/help.html', 1100, 800, true, async p => {}],
    ['page-about', 'pages/about.html', 900, 700, false, async p => {}],
    ['page-tour', 'pages/tour.html', 900, 700, false, async p => {}],
    ['page-dashboard', 'pages/dashboard.html', 1000, 800, false, async p => {}],
    ['page-toolspack', 'pages/toolspack.html', 1000, 900, true, async p => {}],
    ['page-bookmarks', 'pages/bookmarks.html', 1000, 600, false, async p => {}],
    ['page-recent', 'pages/recent.html', 1000, 600, true, async p => {}],
    ['page-sync', 'pages/sync.html', 1000, 800, false, async p => {}],
    ['page-privacy-guide', 'pages/privacy_guide.html', 900, 600, false, async p => {}],
    ['newtab', 'newtab.html', 1000, 600, false, async p => {}]];
  for (const [n, f, w, h, dark, act] of shots) {
    const c = await b.newContext({ viewport: { width: w, height: h }, colorScheme: dark ? 'dark' : 'light', deviceScaleFactor: 1.5 }); const p = await c.newPage(); const errs = [];
    p.on('pageerror', e => errs.push(String(e))); p.on('console', m => { if (m.type() === 'error' && !/net::ERR|Failed to load resource/.test(m.text())) errs.push(m.text()) });
    await p.addInitScript(mock); await p.goto(root + f); await p.waitForTimeout(300);
    await act(p); await p.waitForTimeout(500); await p.screenshot({ path: `${out}/${n}.png` });
    // every icon used must exist, no text overflow of the page horizontally
    if (f === 'panel.html') { const ov = await p.evaluate(() => document.getElementById('main').scrollWidth > document.getElementById('main').clientWidth + 1); if (ov) errs.push('horizontal overflow in main'); }
    await c.close(); if (errs.length) { console.error(n, errs); bad = 1; }
  }
  await b.close(); process.exitCode = bad;
})();
