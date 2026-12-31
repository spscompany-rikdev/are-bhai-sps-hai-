'use strict';
// Drives the REAL ui/chrome.html + ui/overlay.html (with the real ui/panel.html nested inside it,
// exactly like production) through every dropdown / 3-dot menu / overlay this app has, clicking every
// button and typing into every input, so a human never has to click through each one by hand.
//
// It mirrors the C++ state machine (Shell::ShowOverlay / HideOverlay / ShowInDropdown / OpenInternal /
// force_tab_) closely enough to drive the front-end the same way the native app does. Run directly with
// `node tests/e2e_dropdown_menu_audit.test.js` or via CI (picked up automatically by build.yml/ci.yml,
// which run every tests/*.test.js with Playwright).
const assert = require('assert');
const path = require('path');
const { chromium } = require('playwright');

const UI = path.join(__dirname, '..', 'ui');
const fileUrl = (rel) => 'file://' + path.join(UI, rel);
const MAX_CALLS_PER_ACTION = 40; // generous headroom; a real bug (see dropPage bug) blows past this in a few ms

let failures = [];
function report(where, msg) { failures.push(`${where}: ${msg}`); console.log(`  [FAIL] ${where}: ${msg}`); }

(async () => {
  const browser = await chromium.launch();
  const ctx = await browser.newContext();

  // ---------------- Fake "Shell" (native C++ side), mirroring shell.cc/shell_tools.cc ----------------
  const ROUTES = {
    support: 'support', settings: null /* handled specially */, themes: 'themes', about: 'about',
    terms: 'terms', privacy: 'privacy-policy', licenses: 'licenses', notes: 'notes',
  };
  const Shell = {
    overlay_open_: false, ov_kind_: '', force_tab_: false, ui_ready_: true, app_mode_: false,
    pages_in_dropdown: true, activeTabIsPriv: false, openedTabs: [], chromePage: null, overlayPage: null,
    async EmitToChrome(event, data) { if (this.chromePage) await this.chromePage.evaluate(([e, d]) => window.sps && window.sps.emit(e, d), [event, data]); },
    async EmitToOverlay(event, data) { if (this.overlayPage) await this.overlayPage.evaluate(([e, d]) => window.sps && window.sps.emit(e, d), [event, data]); },
    async ShowInDropdown(fileUrlStr, title, tabUrl) {
      if (this.force_tab_ || !this.ui_ready_ || this.app_mode_ || this.activeTabIsPriv || !this.pages_in_dropdown) return false;
      await this.EmitToChrome('dropPage', { url: fileUrlStr, title, tab: tabUrl });
      return true;
    },
    async OpenInternal(spsUrl) {
      const name = (spsUrl || '').replace(/^sps:\/\//, '').split(/[?#]/)[0];
      if (name === 'settings') {
        const target = fileUrl('settings.html');
        if (await this.ShowInDropdown(target, 'Settings', 'sps://settings')) return;
        this.openedTabs.push({ kind: 'settings-tab', url: target });
        return;
      }
      const file = ROUTES[name];
      if (!file) { this.openedTabs.push({ kind: 'unknown', url: spsUrl }); return; }
      const target = fileUrl('pages/' + file + '.html');
      if (await this.ShowInDropdown(target, name, 'sps://' + name)) return;
      this.openedTabs.push({ kind: 'page-tab', url: target });
    },
    async ShowOverlay(kind, html) { this.ov_kind_ = kind; this.overlay_open_ = true; await this.EmitToOverlay('overlayOpen', { kind, html, cls: 'xp' }); },
    async HideOverlay(notifyChrome) {
      if (!this.overlay_open_) return;
      this.overlay_open_ = false; const k = this.ov_kind_; this.ov_kind_ = '';
      await this.EmitToOverlay('overlayClear', {});
      if (notifyChrome) await this.EmitToChrome('overlayClosed', { kind: k });
    },
  };

  let callCounter = 0, callsThisAction = 0;
  function resetActionCounter() { callsThisAction = 0; }
  async function dispatch(cmd, m) {
    callCounter++; callsThisAction++;
    if (callsThisAction > MAX_CALLS_PER_ACTION) {
      throw new Error(`RUNAWAY LOOP DETECTED: cmd "${cmd}" fired more than ${MAX_CALLS_PER_ACTION} times for a single action (total calls so far: ${callCounter}). This is the exact failure mode of the dropPage/openInternal infinite-loop bug.`);
    }
    switch (cmd) {
      case 'openOverlay': await Shell.ShowOverlay(m.kind, m.html); return { ok: true };
      case 'closeOverlay': await Shell.HideOverlay(true); return { ok: true };
      case 'openInternal': await Shell.OpenInternal(m.url); return { ok: true };
      case 'openInTab': Shell.force_tab_ = true; await Shell.OpenInternal(m.url); Shell.force_tab_ = false; return { ok: true };
      case 'overlayAction': await Shell.EmitToChrome('overlayAction', m); return { ok: true };
      case 'uiReady': return { overlay: true };
      case 'getSettings': return { pages_in_dropdown: true, tab_sleep_minutes: 15 };
      case 'extList': return { list: [{ id: 'ext1', name: 'Test Extension', enabled: true, custom: false }] };
      case 'dlList': return [
        { id: 1, name: 'report.pdf', url: 'https://example.org/report.pdf', state: 'progress', percent: 42, bytes: 4200000, total: 10000000, speedBps: 0, etaSec: -1, why: '', scan: '', queued: false, autoOpen: false },
        { id: 2, name: 'setup.exe', url: 'https://example.org/setup.exe', state: 'done', percent: 100, bytes: 900000, total: 900000, speedBps: 0, etaSec: -1, why: '', scan: 'clean', queued: false, autoOpen: false },
      ];
      case 'profileList': return { profiles: ['Default', 'Work'], active: 'Default' };
      case 'appList': return { apps: [] };
      case 'siteInfo': return { host: 'example.org', secure: true, certError: false };
      case 'storeGet': return { value: m.key === 'address_profile' ? {} : (m.key === 'reading' || m.key === 'bookmarks' ? [] : null) };
      case 'internalsInfo': return {};
      case 'runJs': return { value: JSON.stringify({ err: 'Select some text on the page first.' }) };
      // The following always include these keys from the real C++ side (localai.cc / panel_features.js
      // consumers do .filter/.map/.length on them directly) - keep shapes realistic so the sweep only
      // flags genuine app bugs, not mock gaps.
      case 'aiModels': case 'aiStatus': return { binary: false, binaryPath: '', dirs: ['', ''], defaultDir: '', customDir: false, catalog: [], found: [], server: { running: false } };
      case 'cookieList': return { domains: [], total: 0 };
      case 'permList': return {};
      case 'stats': return { blockedSession: 0, blockedPage: 0, adDomains: 0, threatDomains: 0, siteBlockerOn: false };
      case 'updateInfo': return {};
      case 'trustInfo': return { check: { level: 'none', lines: [] }, audit: { score: 100, weak: [] } };
      case 'bmList': return [];
      case 'historyList': return [];
      case 'currentPage': return null;
      default: return { ok: true };
    }
  }

  function installBridge(page, label) {
    page.on('console', (msg) => { if (msg.type() === 'error') report(`console:${label}`, msg.text()); });
    page.on('pageerror', (e) => report(`pageerror:${label}`, e.stack || e.message));
    return page.exposeFunction(`__dispatch_${label}`, async (cmd, m) => dispatch(cmd, m));
  }

  const chromePage = await ctx.newPage();
  const overlayPage = await ctx.newPage();
  Shell.chromePage = chromePage; Shell.overlayPage = overlayPage;
  await installBridge(chromePage, 'chrome');
  await installBridge(overlayPage, 'overlay');

  for (const [page, label] of [[chromePage, 'chrome'], [overlayPage, 'overlay']]) {
    await page.addInitScript((label) => {
      window.__calls = [];
      window.cefQuery = function (o) {
        let m; try { m = JSON.parse(o.request); } catch (e) { m = {}; }
        window.__calls.push(m.cmd);
        window['__dispatch_' + label](m.cmd, m).then((r) => { try { o.onSuccess(JSON.stringify(r)); } catch (e) {} })
          .catch((err) => { try { o.onFailure(1, String(err && err.message || err)); } catch (e) {} });
        return 0;
      };
      window.open = function () { return { closed: true, focus() {}, close() {} }; };
    }, label);
  }

  await chromePage.setViewportSize({ width: 1360, height: 900 });
  await overlayPage.setViewportSize({ width: 440, height: 680 });
  await chromePage.goto(fileUrl('chrome.html'));
  await chromePage.waitForTimeout(200);
  await overlayPage.goto(fileUrl('overlay.html'));
  await overlayPage.waitForTimeout(200);
  await chromePage.evaluate(() => {
    window.sps.emit('state', {
      tabs: [{ id: 1, title: 'Example', active: true, url: 'https://example.org' }, { id: 2, title: 'Second', active: false, url: 'https://example.net' }],
      nav: { back: false, fwd: false }, address: 'https://example.org', groups: {},
    });
  });
  await chromePage.waitForTimeout(150);

  // ---------------- helpers ----------------
  async function currentDropKind() { return chromePage.evaluate(() => window.dropKind); }
  async function dcItemCount() { return overlayPage.evaluate(() => { const d = document.getElementById('dc'); return d ? d.querySelectorAll('[data-a]').length : 0; }); }
  async function clickDcItemByIndex(i) {
    const handle = await overlayPage.evaluateHandle((idx) => {
      const d = document.getElementById('dc'); const els = d ? d.querySelectorAll('[data-a]') : [];
      return els[idx] || null;
    }, i);
    const el = handle.asElement();
    if (!el) return null;
    const desc = await el.evaluate((e) => ({ tag: e.tagName, dataA: e.getAttribute('data-a'), text: (e.textContent || '').trim().slice(0, 40) }));
    try { await el.click({ timeout: 1500, force: true }); } catch (e) { return { desc, error: e.message }; }
    return { desc, error: null };
  }
  async function typeIntoEveryVisibleInput(sampleText) {
    const count = await overlayPage.evaluate(() => document.querySelectorAll('#dc input:not([type=checkbox]):not([type=range]), #dc textarea').length);
    for (let i = 0; i < count; i++) {
      const handle = await overlayPage.evaluateHandle((idx) => document.querySelectorAll('#dc input:not([type=checkbox]):not([type=range]), #dc textarea')[idx], i);
      const el = handle.asElement();
      if (!el) continue;
      try {
        await el.click({ timeout: 1000 }).catch(() => {});
        await el.fill(sampleText, { timeout: 1000 }).catch(async () => { await el.type(sampleText, { timeout: 1000 }).catch(() => {}); });
        const val = await el.evaluate((e) => e.value);
        if (val !== sampleText) report('typing', `input did not accept typed text (expected "${sampleText}", got "${val}")`);
      } catch (e) { report('typing', `could not type into an input: ${e.message}`); }
    }
    return count;
  }

  // Opens a dropdown kind, sweeps every [data-a] item (reopening between clicks since most close-on-click),
  // types into any visible inputs, and returns whether it actually opened.
  async function sweepDropdown(label, openFn) {
    console.log(`--- sweeping: ${label} ---`);
    resetActionCounter();
    try { await openFn(); } catch (e) { report(label, `opening threw: ${e.message}`); return; }
    await chromePage.waitForTimeout(120); await overlayPage.waitForTimeout(120);
    const kind = await currentDropKind();
    if (!Shell.overlay_open_) { report(label, `clicking/calling the opener did not open any overlay (dropKind="${kind}")`); return; }
    const n = await dcItemCount();
    console.log(`    opened kind="${Shell.ov_kind_}", ${n} [data-a] item(s) found`);
    for (let i = 0; i < n; i++) {
      const isOpen = await overlayPage.evaluate(() => { const d = document.getElementById('dc'); return d && d.innerHTML.trim().length > 0; });
      if (!isOpen) { try { await openFn(); } catch (e) {} await chromePage.waitForTimeout(100); await overlayPage.waitForTimeout(100); }
      resetActionCounter();
      let res;
      try { res = await clickDcItemByIndex(i); } catch (e) { report(label, `item #${i}: ${e.message}`); continue; }
      if (res && res.error) report(label, `item #${i} (${JSON.stringify(res.desc)}) click failed: ${res.error}`);
      await chromePage.waitForTimeout(80); await overlayPage.waitForTimeout(80);
    }
    // typing pass: reopen fresh, then type into every input
    try { await openFn(); } catch (e) {}
    await chromePage.waitForTimeout(100); await overlayPage.waitForTimeout(100);
    const typed = await typeIntoEveryVisibleInput('Test Input 123');
    if (typed > 0) console.log(`    typed into ${typed} input(s)`);
    // close it however we opened it, so the next sweep starts clean
    await chromePage.evaluate(() => { if (window.dropKind) { try { window.closeDrop(); } catch (e) {} } });
    await overlayPage.evaluate(() => { try { window.sps.send && window.sps.send('closeOverlay'); } catch (e) {} });
    await chromePage.waitForTimeout(100); await overlayPage.waitForTimeout(100);
  }

  // Verifies that clicking `selector` twice (open, then close) actually toggles the dropdown off.
  async function assertToggleCloses(label, selector) {
    resetActionCounter();
    await chromePage.evaluate((sel) => document.querySelector(sel).click(), selector).catch((e) => report(label, `first click failed: ${e.message}`));
    await chromePage.waitForTimeout(150); await overlayPage.waitForTimeout(150);
    if (!Shell.overlay_open_) { report(label, `first click did not open the dropdown`); return; }
    resetActionCounter();
    await chromePage.evaluate((sel) => document.querySelector(sel).click(), selector).catch((e) => report(label, `second click failed: ${e.message}`));
    await chromePage.waitForTimeout(150); await overlayPage.waitForTimeout(150);
    if (Shell.overlay_open_) { report(label, `clicking the SAME trigger a second time did not close the dropdown (dropKind stayed "${await currentDropKind()}") -- this is the "doesn't hide when I click the button again" bug class`); }
    else console.log(`    OK: ${label} toggles closed on second click`);
  }

  // ================= 1. Persistent toolbar buttons: must open on click #1 and CLOSE on click #2 =================
  const toggleButtons = [
    ['#p-menu (3-dot menu)', '#p-menu'],
    ['#p-dl (downloads)', '#p-dl'],
    ['#b-quick (quick panel)', '#b-quick'],
    ['#b-easy (easy access)', '#b-easy'],
    ['#b-fire (fire button)', '#b-fire'],
    ['#b-wpan (web panels)', '#b-wpan'],
    ['#sitebtn (site info)', '#sitebtn'],
    ['#lockpill (lockdown pill)', '#lockpill'],
    ['#tcount (tab count)', '#tcount'],
    ['#p-prof (profiles)', '#p-prof'],
  ];
  for (const [label, sel] of toggleButtons) {
    const exists = await chromePage.evaluate((s) => !!document.querySelector(s), sel);
    if (!exists) { report(label, 'trigger element not found in DOM'); continue; }
    await assertToggleCloses(label, sel);
  }

  // ================= 2. Sweep every dropdown's contents (click every item, type into every input) =================
  await sweepDropdown('menu (3-dot) [data-a items directly in #dc, not the nested panel.html iframe]', () => chromePage.evaluate(() => document.getElementById('p-menu').click()));
  await sweepDropdown('downloads', () => chromePage.evaluate(() => document.getElementById('p-dl').click()));
  await sweepDropdown('quick panel', () => chromePage.evaluate(() => document.getElementById('b-quick').click()));
  await sweepDropdown('easy access', () => chromePage.evaluate(() => document.getElementById('b-easy').click()));
  await sweepDropdown('fire button', () => chromePage.evaluate(() => document.getElementById('b-fire').click()));
  await sweepDropdown('web panels', () => chromePage.evaluate(() => document.getElementById('b-wpan').click()));
  await sweepDropdown('site info', () => chromePage.evaluate(() => document.getElementById('sitebtn').click()));
  await sweepDropdown('lockdown pill', () => chromePage.evaluate(() => document.getElementById('lockpill').click()));
  await sweepDropdown('tab count', () => chromePage.evaluate(() => document.getElementById('tcount').click()));
  await sweepDropdown('profiles', () => chromePage.evaluate(() => document.getElementById('p-prof').click()));
  await sweepDropdown('address autofill form', () => chromePage.evaluate(() => window.showAddr()));
  await sweepDropdown('AI hub', () => chromePage.evaluate(() => window.showAiHub()));
  await sweepDropdown('clipboard history', () => chromePage.evaluate(() => window.showClipHistory()));
  await sweepDropdown('install app', () => chromePage.evaluate(() => window.showInstallApp()));
  await sweepDropdown('paste and go', () => chromePage.evaluate(() => window.showPaste(false)));
  await sweepDropdown('name this window', () => chromePage.evaluate(() => window.showNameWindow()));
  await sweepDropdown('command palette', () => chromePage.evaluate(() => window.openPalette()));
  await sweepDropdown('highlight link', () => chromePage.evaluate(() => window.showHighlightLink()));

  // ext / extpop (needs EXT populated by loadExt(); may take a beat after page load)
  await chromePage.waitForTimeout(300);
  await sweepDropdown('extensions icon', () => chromePage.evaluate(() => document.getElementById('exts').click()));

  // tab context menu / bulk / group (right-click a tab)
  resetActionCounter();
  try {
    await chromePage.evaluate(() => {
      const t = document.querySelector('.tab'); if (!t) throw new Error('no .tab element rendered');
      t.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true }));
    });
    await chromePage.waitForTimeout(150); await overlayPage.waitForTimeout(150);
    const n = await dcItemCount();
    console.log(`--- sweeping: tab context menu --- opened kind="${Shell.ov_kind_}", ${n} item(s)`);
    if (!Shell.overlay_open_) report('tab context menu', 'right-clicking a tab did not open a menu');
    for (let i = 0; i < n; i++) { resetActionCounter(); const r = await clickDcItemByIndex(i); if (r && r.error) report('tab context menu', `item #${i}: ${r.error}`); await chromePage.waitForTimeout(60); }
    await chromePage.evaluate(() => { try { window.closeDrop(); } catch (e) {} });
  } catch (e) { report('tab context menu', e.message); }

  // ================= 3. dropPage regression: must ALWAYS call openInTab, never loop via openInternal =================
  console.log('--- regression check: dropPage must call openInTab, never re-enter openInternal ---');
  for (const name of ['support', 'settings', 'themes']) {
    resetActionCounter();
    const before = await chromePage.evaluate(() => window.__calls.length);
    await chromePage.evaluate((n) => window.sps.emit('dropPage', { url: 'file:///fake/' + n + '.html', title: n, tab: 'sps://' + n }), name);
    await chromePage.waitForTimeout(150);
    const calls = await chromePage.evaluate((b) => window.__calls.slice(b), before);
    if (calls.includes('openInternal')) report('dropPage regression', `dropPage("${name}") re-entered openInternal (this is the infinite-loop bug) - calls: ${JSON.stringify(calls)}`);
    if (!calls.includes('openInTab')) report('dropPage regression', `dropPage("${name}") never called openInTab - calls: ${JSON.stringify(calls)}`);
  }

  // ================= 4. panel.html (the 3-dot menu's real content): every tab, every row =================
  console.log('--- sweeping: panel.html (all tabs, all rows) ---');
  async function reopenMenuAndGetPanelFrame() {
    await chromePage.evaluate(() => { if (window.dropKind) { try { window.closeDrop(); } catch (e) {} } });
    await chromePage.waitForTimeout(80);
    await chromePage.evaluate(() => document.getElementById('p-menu').click());
    await chromePage.waitForTimeout(200); await overlayPage.waitForTimeout(200);
    const f = overlayPage.frames().find((fr) => fr.url().includes('panel.html'));
    if (f) { await f.waitForLoadState('load').catch(() => {}); await f.evaluate(() => window.sps && window.sps.emit('state', { tabs: [{ id: 1, title: 'Example', active: true, url: 'https://example.org' }] })).catch(() => {}); }
    return f;
  }
  let panelFrame = await reopenMenuAndGetPanelFrame();
  if (!panelFrame) {
    report('panel.html', 'the menu dropdown did not embed panel.html as expected');
  } else {
    const TABS = ['menu', 'trust', 'ai', 'lab', 'auto', 'history', 'bookmarks', 'settings', 'privacy', 'downloads', 'passwords', 'reading', 'more', 'power'];
    for (const tab of TABS) {
      if (panelFrame.isDetached()) { console.log(`    (menu overlay was closed by a previous item -- this is expected for "open a page" items -- reopening)`); panelFrame = await reopenMenuAndGetPanelFrame(); if (!panelFrame) { report('panel.html', `could not reopen the menu before tab "${tab}"`); break; } }
      resetActionCounter();
      try { await panelFrame.evaluate((t) => window.show(t), tab); } catch (e) { report(`panel.html tab "${tab}"`, `show() threw: ${e.message}`); continue; }
      // Poll instead of a fixed sleep: several views render via send(...).then(...), and a fixed delay
      // becomes unreliable once hundreds of mocked cefQuery round-trips have queued up earlier in the run.
      // Not every tab uses the generic [data-a] convention (that's shared with the toolbar overlay system) --
      // settings/privacy/downloads/etc. use ordinary id-bound buttons and data-prof/data-k/data-hf/data-dl
      // attributes instead, since they run in a single document with no cross-frame serialization need.
      const SEL = '[data-a], button[id], select[id], [data-prof], [data-k], [data-hf], [data-dl], [data-ck], [data-pm]';
      let n = 0;
      for (let waited = 0; waited < 2000; waited += 100) {
        n = await panelFrame.locator(SEL).count().catch(() => 0);
        if (n > 0) break;
        await panelFrame.waitForTimeout(100).catch(() => {});
        if (panelFrame.isDetached()) break;
      }
      console.log(`    tab "${tab}": ${n} interactive element(s)`);
      for (let i = 0; i < n; i++) {
        if (panelFrame.isDetached()) { panelFrame = await reopenMenuAndGetPanelFrame(); if (!panelFrame) break; try { await panelFrame.evaluate((t) => window.show(t), tab); } catch (e) {} await panelFrame.waitForTimeout(150); }
        try { await panelFrame.evaluate((t) => window.show(t), tab); } catch (e) {}
        await panelFrame.waitForTimeout(40);
        resetActionCounter();
        const rows = panelFrame.locator(SEL);
        const cnt = await rows.count().catch(() => 0);
        if (i >= cnt) break;
        try { await rows.nth(i).click({ timeout: 1200, force: true }); } catch (e) {
          if (!panelFrame.isDetached()) report(`panel.html tab "${tab}"`, `item #${i} click failed: ${e.message}`);
          // else: the click itself closed the menu (e.g. navigated to an internal page) -- expected, handled at top of next iteration
        }
        if (!panelFrame.isDetached()) await panelFrame.waitForTimeout(60).catch(() => {});
      }
      // type into any visible inputs for this tab too
      if (!panelFrame.isDetached()) {
        try { await panelFrame.evaluate((t) => window.show(t), tab); } catch (e) {}
        await panelFrame.waitForTimeout(100);
        const inputCount = await panelFrame.locator('input:not([type=checkbox]):not([type=radio]):not([type=file]):not([type=range]), textarea').count().catch(() => 0);
        for (let i = 0; i < inputCount; i++) {
          const el = panelFrame.locator('input:not([type=checkbox]):not([type=radio]):not([type=file]):not([type=range]), textarea').nth(i);
          try { await el.fill('Test 123', { timeout: 800 }); } catch (e) {}
        }
        if (inputCount) console.log(`      typed into ${inputCount} input(s) in tab "${tab}"`);
      }
    }
  }
  await chromePage.evaluate(() => { if (window.dropKind) { try { window.closeDrop(); } catch (e) {} } });

  console.log(`\nTotal cefQuery calls across the whole run: ${callCounter}`);
  console.log(failures.length ? `\n${failures.length} FAILURE(S):\n` + failures.map((f) => ' - ' + f).join('\n') : '\nAll checks passed.');

  await browser.close();
  if (failures.length) { process.exitCode = 1; }
})().catch((e) => { console.error('TEST SCRIPT ERROR:', e); process.exit(1); });
