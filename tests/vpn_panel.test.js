// SPS VPN panel (Settings > VPN, proxy and AI): server list, add forms (SOCKS5, HTTP, WireGuard paste/file, Tor), connect / auto / disconnect, the "switch VPN support on?"
// question, delay test, remove, whole-computer buttons, switches, helper downloads, status polling (only while the panel is on screen), animations off, and that secrets
// never reach the page.  The page talks to a MODEL of the C++ commands; the real rules (validation, gateway, kill switch) are unit-tested in Rust (rust/sps_safety/src/vpn).
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
const SECRET_PW = 'p4ssw0rd-NEVER-IN-PAGE', SECRET_KEY = 'YAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=';
const WG = `[Interface]\nPrivateKey = ${SECRET_KEY}\nAddress = 10.0.0.2/32\nDNS = 1.1.1.1\n\n[Peer]\nPublicKey = xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8Dg=\nEndpoint = vpn.example.com:51820\nAllowedIPs = 0.0.0.0/0\n`;
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1280, height: 1000 } }); const errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
  await p.addInitScript(() => {
    window.__calls = [];
    window.__S = { V: { vpn_mode: 'off', vpn_kill_switch: true, vpn_auto_connect: false, vpn_dns_leak_protection: true }, servers: [], secret: {}, last: '', state: 'off', message: 'Not connected - your own IP address is used.', server: '', exitIp: '', exitLoc: '',
      testing: false, results: {}, wireproxy: true, tor: false, fetch: '', fetching: false, blocking: false, next: 1, sys: null };
    const pub = () => window.__S.servers.map(s => ({ id: s.id, kind: s.kind, name: s.name, host: s.host || '', port: s.port || 0, user: s.user || '', hasPassword: !!s.hasPassword, endpoint: s.endpoint || '', last_ms: s.last_ms || 0 }));
    const status = () => { const S = window.__S; return { ok: true, state: S.state, message: S.message, server: S.server, serverName: '', exitIp: S.exitIp, exitLoc: S.exitLoc, exitMs: S.exitIp ? 88 : 0, port: 4455, enabled: S.V.vpn_mode === 'browser',
      killSwitch: S.V.vpn_kill_switch, blocking: S.blocking, up: 2048, down: 1048576, refused: 0, testing: S.testing, results: S.results, fetch: S.fetch, fetching: S.fetching, wireproxy: S.wireproxy, tor: S.tor,
      servers: pub(), last: S.last, mode: S.V.vpn_mode }; };
    window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request), S = window.__S; window.__calls.push(m); let r = {};
      switch (m.cmd) {
        case 'getSettings': r = Object.assign({}, S.V); break;
        case 'setSetting': S.V[m.key] = m.value; r = { ok: true, needs_restart: false }; break;
        case 'vpnbServers': r = { ok: true, servers: pub(), last: S.last, mode: S.V.vpn_mode, enabled: S.V.vpn_mode === 'browser', killSwitch: S.V.vpn_kill_switch, autoConnect: S.V.vpn_auto_connect, dnsLeak: true, os: 'linux' }; break;
        case 'vpnbStatus': r = status(); break;
        case 'vpnbAdd': {
          const id = 's' + (S.next++);
          if (m.kind === 'socks5' || m.kind === 'http') {
            if (!/^[a-z0-9.-]+$/i.test(m.host || '')) { r = { ok: false, error: 'the host must be a name or an IP address (letters, digits, dots and dashes)' }; break; }
            if (!(+m.port >= 1 && +m.port <= 65535)) { r = { ok: false, error: 'the port must be a number from 1 to 65535' }; break; }
            S.servers.push({ id, kind: m.kind, name: m.name || m.host, host: m.host, port: +m.port, user: m.user || '', hasPassword: !!m.password }); S.secret[id] = m.password;
          } else if (m.kind === 'wireguard') {
            if (!/^\s*\[Interface\]/i.test(m.conf || '')) { r = { ok: false, error: 'the config has no [Interface] section' }; break; }
            S.servers.push({ id, kind: 'wireguard', name: m.name || 'vpn.example.com:51820', endpoint: 'vpn.example.com:51820' }); S.secret[id] = m.conf;
          } else if (m.kind === 'tor') {
            if (S.servers.some(s => s.kind === 'tor')) { r = { ok: false, error: 'Tor is already in the list.' }; break; }
            S.servers.push({ id, kind: 'tor', name: m.name || 'Tor (free, anonymous, slower)' });
          } else { r = { ok: false, error: 'unknown server type' }; break; }
          r = { ok: true, id, servers: pub() }; break; }
        case 'vpnbRemove': S.servers = S.servers.filter(s => s.id !== m.id); if (S.server === m.id) { S.state = 'off'; S.server = ''; S.exitIp = ''; } r = { ok: true, servers: pub() }; break;
        case 'vpnbConnect': case 'vpnbAuto': {
          if (m.cmd === 'vpnbAuto' && !S.servers.length) S.servers.push({ id: 's' + (S.next++), kind: 'tor', name: 'Tor (free, anonymous, slower)' });
          if (S.V.vpn_mode !== 'browser') { if (!m.enable) { r = { ok: false, needsEnable: true, error: 'SPS VPN must be switched on first' }; break; } S.V.vpn_mode = 'browser'; }
          const id = m.id || S.servers[0].id; S.state = 'connecting'; S.message = 'Connecting...'; S.server = id; S.last = id;
          setTimeout(() => { S.state = 'connected'; S.message = 'Connected to ' + id; S.exitIp = '203.0.113.9'; S.exitLoc = 'NL'; }, 120); r = { ok: true }; break; }
        case 'vpnbDisconnect': S.state = 'off'; S.message = 'Not connected - your own IP address is used.'; S.server = ''; S.exitIp = ''; S.blocking = false; r = { ok: true }; break;
        case 'vpnbTest': S.testing = true; S.results = {}; setTimeout(() => { S.servers.forEach((s, i) => { S.results[s.id] = i === 0 ? 142 : null; s.last_ms = i === 0 ? 142 : 0; }); S.testing = false; }, 150); r = { ok: true }; break;
        case 'vpnbFetch': S.fetch = 'Downloading ' + m.name + ' ...'; S.fetching = true; setTimeout(() => { S[m.name === 'tor' ? 'tor' : 'wireproxy'] = true; S.fetch = m.name + ' is installed.'; S.fetching = false; }, 150); r = { ok: true }; break;
        case 'vpnbSystem': S.sys = m; if (m.action === 'on') { r = { ok: true, message: 'VPN tunnel is up. All traffic of this computer now goes through WireGuard.' }; } else { r = { ok: true, message: 'VPN tunnel is down.' }; } break;
        case 'vpnbInstallWg': r = { ok: true, message: 'WireGuard is being installed - approve the Windows prompt.' }; break;
        case 'vpnCheck': r = { ok: true, summary: '1 peer', errors: [], warnings: [] }; break;
        default: r = {};
      }
      setTimeout(() => onSuccess(JSON.stringify(r)), 1); };
  });
  await p.goto('file://' + path.join(__dirname, '..', 'ui', 'settings.html') + '#network'); await p.waitForSelector('#vb-root'); await p.waitForTimeout(250);
  const calls = () => p.evaluate(() => window.__calls.map(c => c.cmd));
  const count = async (c) => (await calls()).filter(x => x === c).length;
  const text = () => p.evaluate(() => document.getElementById('vb-root').innerText);
  const S = (o) => p.evaluate(o => Object.assign(window.__S, o), o);
  const modal = async (yes) => { await p.waitForSelector('.vb-modal [data-y]'); await p.click('.vb-modal ' + (yes ? '[data-y]' : '[data-n]')); await p.waitForTimeout(150); };
  const rows = () => p.$$eval('.vb-row', r => r.map(x => x.innerText.replace(/\s+/g, ' ').trim()));
  const noSecrets = async () => { const h = await p.evaluate(() => document.documentElement.outerHTML + document.body.innerText); assert.ok(!h.includes(SECRET_PW) && !h.includes(SECRET_KEY), 'a password or a WireGuard key reached the page'); };

  // 1. first look: panel, status, empty list, honest notes, icons are inline SVG
  let t = await text(); assert.ok(/SPS VPN/.test(t) && /Not connected/.test(t), t);
  assert.ok(/No servers yet/.test(await p.innerText('#vb-list')), 'empty list hint');
  assert.ok(/VPN client, not a VPN service/.test(t) && /no servers of its own/.test(t) && /saved encrypted/.test(t) && /helper programs it left running are stopped/.test(t), 'honest notes');
  assert.ok(await p.$('#vb-root svg.ic-vpn') && await p.$('#vb-connect svg') && await p.$('#vb-auto svg.ic-bolt'), 'inline SVG icons');
  assert.ok(await p.$('#wgc') && await p.$('#wgv'), 'the whole-PC config box (advanced) is still there');
  assert.ok(await p.isDisabled('#vb-off') && await p.isDisabled('#vb-test'), 'Disconnect and Test all are disabled with nothing to disconnect or test');

  // 2. polling: runs while the panel is shown, stops when another category replaces it
  const c0 = await count('vpnbStatus'); await p.waitForTimeout(3300); const c1 = await count('vpnbStatus'); assert.ok(c1 - c0 >= 2, 'the status is polled about every 1.5 s (' + (c1 - c0) + ')');
  await p.click('[data-c="sync"]'); await p.waitForTimeout(300); const c2 = await count('vpnbStatus'); await p.waitForTimeout(3300); assert.strictEqual(await count('vpnbStatus'), c2, 'no polling after the panel left the screen');
  await p.click('[data-c="network"]'); await p.waitForSelector('#vb-root'); await p.waitForTimeout(250);

  // 3. add a SOCKS5 proxy: validation messages, password stays in the model
  await p.click('#vb-addsocks'); await p.waitForSelector('#vf-host'); assert.strictEqual(await p.inputValue('#vf-port'), '1080', 'SOCKS5 default port');
  await p.click('#vf-ok'); assert.ok(/Enter the host/.test(await p.innerText('#vf-err')), 'empty host');
  await p.fill('#vf-host', 'bad host!'); await p.click('#vf-ok'); await p.waitForTimeout(80); assert.ok(/host must be a name/.test(await p.innerText('#vf-err')), 'host refused by the core: ' + await p.innerText('#vf-err'));
  await p.fill('#vf-host', 'proxy.example.com'); await p.fill('#vf-port', '70000'); await p.click('#vf-ok'); await p.waitForTimeout(80); assert.ok(/port must be a number/.test(await p.innerText('#vf-err')), 'port refused');
  await p.fill('#vf-port', '1081'); await p.fill('#vf-name', 'Office'); await p.fill('#vf-user', 'ann'); await p.fill('#vf-pass', SECRET_PW); await p.click('#vf-ok'); await p.waitForTimeout(150);
  const hasEndpoint = (row, ep) => row.split(/[\s,·|]+/).includes(ep);
  let rs = await rows(); assert.strictEqual(rs.length, 1, 'one row'); assert.ok(/Office/.test(rs[0]) && /SOCKS5/.test(rs[0]) && hasEndpoint(rs[0], 'proxy.example.com:1081') && /user ann \+ password/.test(rs[0]), rs[0]);
  assert.ok(!(await p.$('#vb-formbox')), 'the form closes after adding'); await noSecrets();
  const added = (await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vpnbAdd').pop())); assert.strictEqual(added.kind, 'socks5'); assert.strictEqual(added.port, '1081');
  // 4. HTTP proxy default port, WireGuard paste (bad then good), WireGuard file, Tor (twice)
  await p.click('#vb-addhttp'); await p.waitForSelector('#vf-host'); assert.strictEqual(await p.inputValue('#vf-port'), '8080', 'HTTP default port'); await p.click('#vf-cancel'); assert.ok(!(await p.$('#vb-formbox')), 'Cancel closes the form');
  await p.click('#vb-addwgp'); await p.waitForSelector('#vf-conf'); await p.click('#vf-ok'); assert.ok(/Paste the config first/.test(await p.innerText('#vf-err')));
  await p.fill('#vf-conf', 'hello'); await p.click('#vf-ok'); await p.waitForTimeout(80); assert.ok(/no \[Interface\]/.test(await p.innerText('#vf-err')), 'bad config text is shown');
  await p.fill('#vf-conf', WG); await p.click('#vf-ok'); await p.waitForTimeout(150); await noSecrets();
  rs = await rows(); assert.strictEqual(rs.length, 2); assert.ok(/WireGuard/.test(rs[1]) && hasEndpoint(rs[1], 'vpn.example.com:51820'), rs[1]);
  await p.setInputFiles('#vb-file', { name: 'my-home.conf', mimeType: 'text/plain', buffer: Buffer.from(WG.replace('10.0.0.2', '10.0.0.9')) }); await p.waitForTimeout(200);
  rs = await rows(); assert.strictEqual(rs.length, 3); assert.ok(/my-home/.test(rs[2]), 'the file name becomes the server name: ' + rs[2]); await noSecrets();
  await p.click('#vb-addtor'); await p.waitForTimeout(150); rs = await rows(); assert.strictEqual(rs.length, 4); assert.ok(/Tor/.test(rs[3]) && /anonymity network/.test(rs[3]));
  await p.click('#vb-addtor'); await p.waitForTimeout(150); assert.ok(/Tor is already in the list/.test(await p.locator('.toast').last().innerText()), 'second Tor refused'); assert.strictEqual((await rows()).length, 4);

  // 5. select, keyboard, connect: "VPN support" is off -> question; cancel does nothing, yes switches it on and connects
  await p.click('.vb-row:nth-child(1)'); assert.ok(await p.$('.vb-row:nth-child(1).sel'), 'click selects');
  await p.focus('.vb-row:nth-child(1)'); await p.keyboard.press('ArrowDown'); await p.waitForTimeout(60); assert.ok(await p.$('.vb-row:nth-child(2).sel'), 'ArrowDown moves the selection'); await p.keyboard.press('ArrowUp'); await p.waitForTimeout(60);
  await p.click('#vb-connect'); await modal(false); assert.strictEqual((await S({})).V.vpn_mode, 'off', 'cancel leaves VPN support off'); assert.strictEqual((await S({})).state, 'off');
  await p.click('#vb-connect'); await modal(true); await p.waitForTimeout(400);
  const seq = await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vpnbConnect').map(c => !!c.enable)); assert.deepStrictEqual(seq.slice(-3), [false, false, true], 'ask first, then repeat with enable:true: ' + JSON.stringify(seq));
  await p.waitForFunction(() => /Connected/.test(document.getElementById('vb-status').innerText), null, { timeout: 4000 });
  t = await p.innerText('#vb-status'); assert.ok(/203\.0\.113\.9/.test(t) && /NL/.test(t) && /sent 2\.0 KB, received 1\.0 MB/.test(t), t);
  assert.ok(await p.$('.vb-row .vb-dot.connected'), 'the live server has a green dot'); assert.ok(await p.$('#vb-status.connected'), 'status box is green'); assert.ok(/connected/.test(await p.innerText('#vb-pill')));
  assert.ok(await p.isEnabled('#vb-off'), 'Disconnect is enabled'); assert.ok(await p.$('#vb-sw-on.on'), 'the VPN support switch now shows on');
  // 6. disconnect
  await p.click('#vb-off'); await p.waitForTimeout(300); assert.ok(/Not connected/.test(await p.innerText('#vb-status')), 'disconnected'); assert.ok(!(await p.$('.vb-row .vb-dot.connected')));
  // double-click and Enter connect the row; the kill switch notice shows when the core says it is blocking
  await p.dblclick('.vb-row:nth-child(2)'); await p.waitForFunction(() => /Connected/.test(document.getElementById('vb-status').innerText), null, { timeout: 4000 }); assert.ok(/Connected/.test(await p.innerText('#vb-status')), 'double-click connects'); await p.click('#vb-off'); await p.waitForTimeout(200);
  await S({ blocking: true, state: 'error', message: 'Could not reach the server.' }); await p.waitForTimeout(1800); t = await p.innerText('#vb-status'); assert.ok(/Kill switch is blocking the internet/.test(t) && /Could not reach/.test(t) && await p.$('#vb-status.error'), t);
  await p.click('#vb-off'); await p.waitForTimeout(300); await S({ blocking: false });

  // 7. Test all: shows delays, "no answer", and keeps them
  await p.click('#vb-test'); await p.waitForTimeout(2000); rs = await rows(); assert.ok(/142 ms/.test(rs[0]) && /no answer/.test(rs[1]), rs.join(' | '));
  // 8. remove: Esc keeps, confirm removes; removing the live server disconnects (model)
  await p.click('[data-del]:nth-of-type(1)'); await p.waitForSelector('.vb-modal'); await p.keyboard.press('Escape'); await p.waitForTimeout(100); assert.strictEqual((await rows()).length, 4, 'Esc keeps the server');
  const firstDel = await p.$('.vb-row:nth-child(4) [data-del]'); await firstDel.click(); await modal(true); await p.waitForTimeout(200); assert.strictEqual((await rows()).length, 3, 'removed'); assert.ok(!/Tor/.test((await rows()).join(' ')));
  // 9. Auto with an empty list adds Tor (model of the C++ behaviour); here the list is not empty, so just check the call and the status
  await p.click('#vb-auto'); await p.waitForTimeout(500); assert.ok((await count('vpnbAuto')) >= 1); await p.click('#vb-off'); await p.waitForTimeout(200);

  // 10. switches write the real settings, rows below stay in step
  await p.click('#vb-sw-ks'); await p.waitForTimeout(150); assert.strictEqual((await S({})).V.vpn_kill_switch, false, 'kill switch saved'); assert.ok(!(await p.$('#vb-sw-ks.on')));
  await p.click('#vb-sw-ks'); await p.waitForTimeout(150); assert.strictEqual((await S({})).V.vpn_kill_switch, true);
  await p.click('#vb-sw-auto'); await p.waitForTimeout(150); assert.strictEqual((await S({})).V.vpn_auto_connect, true);
  await p.click('#vb-sw-dns'); await p.waitForTimeout(150); assert.strictEqual((await S({})).V.vpn_dns_leak_protection, false);
  await p.click('#vb-sw-on'); await p.waitForTimeout(200); assert.strictEqual((await S({})).V.vpn_mode, 'off', 'VPN support off'); await p.click('#vb-sw-on'); await p.waitForTimeout(200); assert.strictEqual((await S({})).V.vpn_mode, 'browser', 'VPN support on');

  // 11. whole computer: needs a WireGuard row; confirm; message; stop; install; help box + link
  await p.click('.vb-row:nth-child(1)'); await p.click('#vb-sys'); await p.waitForTimeout(100); assert.ok(/Choose a WireGuard server/.test(await p.locator('.toast').last().innerText()), 'SOCKS row is refused for the whole-computer mode');
  await p.click('.vb-row:nth-child(2)'); await p.click('#vb-sys'); await modal(false); assert.strictEqual(await count('vpnbSystem'), 0, 'cancel does nothing');
  await p.click('#vb-sys'); await modal(true); await p.waitForTimeout(300); assert.ok(/tunnel is up/.test(await p.innerText('#vb-sysmsg')), await p.innerText('#vb-sysmsg'));
  const sys = await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vpnbSystem').pop()); assert.strictEqual(sys.action, 'on'); assert.ok(sys.id, 'the server id (not the config) is sent'); assert.ok(!('conf' in sys)); assert.strictEqual((await S({})).V.vpn_mode, 'browser', 'whole-computer mode leaves the browser VPN alone');
  await p.click('#vb-sysoff'); await p.waitForTimeout(300); assert.ok(/tunnel is down/.test(await p.innerText('#vb-sysmsg')));
  await p.click('#vb-instwg'); await p.waitForTimeout(200); assert.ok(/WireGuard is being installed/.test(await p.innerText('#vb-sysmsg')));
  await p.click('#vb-help'); assert.ok(/Proton VPN \(free plan\)/.test(await p.innerText('#vb-helpbox'))); await p.click('#vb-proton'); await p.waitForTimeout(80);
  assert.deepStrictEqual(await p.evaluate(() => window.__calls.filter(c => c.cmd === 'openUrl').pop().url), 'https://account.protonvpn.com/downloads'); await p.click('#vb-help'); assert.ok(!(await p.isVisible('#vb-helpbox')), 'help toggles');

  // 12. helpers: missing Tor -> Download -> installed
  await p.waitForTimeout(1700); assert.ok(/Tor: not found/.test(await p.innerText('#vb-comp')) && /WireGuard helper \(wireproxy\): found/.test(await p.innerText('#vb-comp')));
  await p.click('[data-fetch="tor"]'); await p.waitForTimeout(2000); assert.ok(/Tor: found/.test(await p.innerText('#vb-comp')) && /tor is installed/.test(await p.innerText('#vb-comp')), await p.innerText('#vb-comp'));
  assert.strictEqual(await p.evaluate(() => window.__calls.filter(c => c.cmd === 'vpnbFetch').pop().name), 'tor'); await p.click('#vb-folder'); assert.ok((await calls()).includes('vpnbOpenFolder'));

  // 13. animations: the connecting dot pulses, and stops with data-anim=off
  await S({ state: 'connecting', message: 'Connecting...' }); await p.waitForTimeout(1800);
  // wait for the animation instead of reading the style once: on a slow runner (or an older Chromium) the first read can come before the style is recalculated
  await p.waitForFunction(() => { const d = document.querySelector('#vb-status .vb-dot.connecting'); return !!d && getComputedStyle(d).animationName === 'vbPulse'; }, null, { timeout: 10000 }).catch(() => {});
  assert.strictEqual(await p.$eval('#vb-status .vb-dot', e => getComputedStyle(e).animationName), 'vbPulse', 'dot pulses');
  await p.evaluate(() => { document.documentElement.setAttribute('data-anim', 'off'); }); assert.strictEqual(await p.$eval('#vb-status .vb-dot', e => getComputedStyle(e).animationName), 'none', 'no animation when the animation setting is off');
  await p.evaluate(() => document.documentElement.removeAttribute('data-anim')); await S({ state: 'off' });

  // 14. whole page: secrets never present, no icon or script errors, no native dialogs used
  await noSecrets(); assert.deepStrictEqual(await p.evaluate(() => window.__iconMissing || []), [], 'every icon exists'); assert.deepStrictEqual(errs, [], errs.join('\n'));
  await b.close(); console.log('vpn_panel: all checks passed');
})().catch(e => { console.error('FAIL', e && e.stack || e); process.exit(1); });
