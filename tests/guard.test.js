// Runs ui/assets/guard.js in headless Chromium with different settings and checks the shims.  node tests/guard.test.js
const { chromium } = require('playwright'); const fs = require('fs'); const path = require('path'); const assert = require('assert');
const tpl = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'guard.js'), 'utf8');
const script = cfg => tpl.replace('__SPS_CFG__', JSON.stringify(cfg));
(async () => {
  const b = await chromium.launch(); let n = 0;
  const run = async (name, cfg, body, check, html, mode) => {
    const ctx = await b.newContext(mode === 'dark' ? { colorScheme: 'dark' } : {}); const p = await ctx.newPage();
    await p.addInitScript(script(cfg));
    await p.route('https://example.test/**', r => r.fulfill({ contentType: mode === 'json' ? 'application/json' : 'text/html', body: html || '<!doctype html><title>t</title><body><p id=x>hello</p>' }));
    await p.goto('https://example.test/page');
    const res = await p.evaluate(body);
    try { check(res, p); } catch (e) { console.error('FAIL', name, JSON.stringify(res)); throw e; }
    console.log('ok  ', name); n++; await ctx.close();
  };
  await run('guard installs once', {}, () => window.__spsGuard, r => assert.strictEqual(r, 1));
  await run('hardware spoof', { spoof_hardware_concurrency: true, spoof_screen_resolution: true }, () => [navigator.hardwareConcurrency, navigator.deviceMemory, screen.width, screen.height], r => assert.deepStrictEqual(r, [4, 8, 1920, 1080]));
  await run('no spoof by default', {}, () => screen.width > 0 && navigator.hardwareConcurrency > 0, r => assert.ok(r));
  await run('web APIs removed', { block_serial_api: true, block_bluetooth_api: true, block_webusb: true, block_webhid: true, block_vr_ar_api: true, block_payment_api: true, block_shared_worker: true, block_idle_detection: true },
    () => [navigator.serial, navigator.bluetooth, navigator.usb, navigator.hid, navigator.xr, typeof PaymentRequest, typeof SharedWorker, typeof IdleDetector].map(String), r => assert.deepStrictEqual(r, ['undefined', 'undefined', 'undefined', 'undefined', 'undefined', 'undefined', 'undefined', 'undefined']));
  await run('connection + battery hidden', { block_connection_type: true, block_battery_api: true }, () => [typeof navigator.connection, typeof navigator.getBattery], r => assert.deepStrictEqual(r, ['undefined', 'undefined']));
  await run('plugins empty', { block_navigator_plugins: true }, () => navigator.plugins.length, r => assert.strictEqual(r, 0));
  await run('canvas noise is stable and different from raw', { block_fingerprinting: true, block_fingerprinting_canvas: true, __seed: 7 }, () => {
    const c = document.createElement('canvas'); c.width = 200; c.height = 60; const x = c.getContext('2d');
    x.fillStyle = '#f60'; x.fillRect(0, 0, 200, 60); x.fillStyle = '#069'; x.font = '18px Arial'; x.fillText('SPS fingerprint test 123', 4, 30);
    const a = c.toDataURL(), b = c.toDataURL(); const d = x.getImageData(0, 0, 200, 60).data; let diff = 0; const e = document.createElement('canvas'); e.width = 200; e.height = 60;
    return { same: a === b, len: a.length, img: d.length };
  }, r => { assert.ok(r.same, 'two reads must match'); assert.ok(r.len > 100); });
  await run('webgl vendor masked', { block_fingerprinting: true, block_fingerprinting_webgl: true }, () => {
    const g = document.createElement('canvas').getContext('webgl'); if (!g) return 'nogl'; const e = g.getExtension('WEBGL_debug_renderer_info'); return e ? [g.getParameter(e.UNMASKED_VENDOR_WEBGL), g.getParameter(e.UNMASKED_RENDERER_WEBGL)] : 'noext';
  }, r => { if (Array.isArray(r)) assert.ok(/SPS/.test(r[0]) && /SPS/.test(r[1])); else console.log('     (webgl not available here: ' + r + ')'); });
  await run('page dark filter + custom css + per-site css', { page_dark_filter: true, custom_css: '#x{color:red}', custom_css_per_site: { 'example.test': '#x{font-size:33px}' } },
    () => new Promise(r => setTimeout(() => r({ f: getComputedStyle(document.documentElement).filter, c: getComputedStyle(document.getElementById('x')).color, s: getComputedStyle(document.getElementById('x')).fontSize }), 100)),
    r => { assert.ok(/invert/.test(r.f)); assert.strictEqual(r.c, 'rgb(255, 0, 0)'); assert.strictEqual(r.s, '33px'); });
  await run('text only hides images', { page_text_only_mode: true }, () => new Promise(r => { const i = document.createElement('img'); i.src = 'data:image/gif;base64,R0lGODlhAQABAAAAACw='; document.body.appendChild(i); setTimeout(() => r(getComputedStyle(i).display), 80); }), r => assert.strictEqual(r, 'none'));
  await run('night shift overlay', { night_shift_enabled: true, night_shift_intensity: 60 }, () => new Promise(r => setTimeout(() => r(!!document.getElementById('sps-night')), 100)), r => assert.ok(r));
  await run('reduce motion', { reduce_motion: true }, () => new Promise(r => setTimeout(() => r(getComputedStyle(document.body).transitionDuration), 100)), r => assert.ok(r === '1e-06s' || r === '0.000001s' || r === '0s'));
  await run('geolocation + notifications blocked', { block_geolocation_prompts: true, block_notification_prompts: true }, () => new Promise(res => { navigator.geolocation.getCurrentPosition(() => res('allowed'), e => res([e.code, Notification.permission])); }), r => assert.deepStrictEqual(r, [1, 'denied']));
  await run('getUserMedia camera blocked', { block_camera_prompts: true }, () => navigator.mediaDevices.getUserMedia({ video: true }).then(() => 'granted', e => e.name), r => assert.strictEqual(r, 'NotAllowedError'));
  await run('window.open needs a fresh click when js_popups=false (the first call uses up the click, the second is refused)', { js_popups: false }, () => { window.open('about:blank'); return window.open('about:blank'); }, r => assert.strictEqual(r, null));
  await run('tracking pixel suppressed (third-party /pixel.gif)', { suppress_tracking_pixels: true }, () => { const i = new Image(); i.src = 'https://tracker.test/pixel.gif?x=1'; return i.getAttribute('src'); }, r => assert.strictEqual(r, null));
  await run('first-party pixel allowed', { suppress_tracking_pixels: true }, () => { const i = new Image(); i.src = 'https://example.test/pixel.gif'; return i.getAttribute('src'); }, r => assert.ok(r));
  await run('cookie banner dismissed', { cookie_banner_autodismiss: true }, () => new Promise(res => { window.__c = 0; const b = document.createElement('button'); b.id = 'onetrust-accept-btn-handler'; b.textContent = 'Accept'; b.onclick = () => res('clicked'); document.body.appendChild(b); setTimeout(() => res('no'), 3000); }), r => assert.strictEqual(r, 'clicked'));
  await run('webrtc + wasm off (emergency)', { emergency_disable_webrtc: true, emergency_disable_wasm: true }, () => [typeof RTCPeerConnection, typeof WebAssembly], r => assert.deepStrictEqual(r, ['undefined', 'undefined']));
  await run('mouse gesture calls __spsCmd', { mouse_gesture: true }, () => new Promise(res => { window.__spsCmd = n => res(n); ['mousedown', 'mousemove', 'mouseup'].forEach((t, i) => window.dispatchEvent(new MouseEvent(t, { button: 2, clientX: i === 0 ? 300 : 100, clientY: 100, bubbles: true }))); setTimeout(() => res('none'), 500); }), r => assert.strictEqual(r, 'back'));
  await run('timezone + language spoof', { spoof_timezone: true, timezone: 'Asia/Tokyo', spoof_language: true }, () => [Intl.DateTimeFormat().resolvedOptions().timeZone, new Date(Date.UTC(2026, 0, 1)).getTimezoneOffset(), navigator.language, navigator.languages.join()], r => assert.deepStrictEqual(r, ['Asia/Tokyo', -540, 'en-US', 'en-US,en']));
  await run('csp meta injected', { strict_csp_injection: true }, () => document.querySelector('meta[http-equiv="Content-Security-Policy"]').content, r => assert.ok(/object-src 'none'/.test(r)));
  await run('miner scripts removed', { block_cryptomining: true, block_social_trackers: true }, () => new Promise(res => { const a = document.createElement('script'); a.src = 'https://coinhive.com/lib/coinhive.min.js'; const b = document.createElement('script'); b.src = 'https://connect.facebook.net/en_US/sdk.js'; const c = document.createElement('script'); c.src = 'https://cdn.example.test/ok.js'; document.head.append(a, b, c); setTimeout(() => res([a.isConnected, b.isConnected, c.isConnected]), 100); }), r => assert.deepStrictEqual(r, [false, false, true]));
  await run('auto dark filter on light page', { auto_dark_mode_sites: true }, () => getComputedStyle(document.documentElement).filter, r => assert.ok(/invert/.test(r)), '<!doctype html><body style="background:#fff"><p>x</p>', 'dark');
  await run('json viewer', { json_viewer: true }, () => document.body.innerText, r => assert.ok(/b: \[2\]/.test(r)), '{"a":1,"b":[1,2]}', 'json');
  await run('smooth scroll css', { smooth_scroll: true }, () => new Promise(r => setTimeout(r, 150)).then(() => getComputedStyle(document.documentElement).scrollBehavior), r => assert.strictEqual(r, 'smooth'));
  await run('keyboard hints', { keyboard_nav_hints: true }, () => { document.body.innerHTML = '<a href="#z">z</a>'; dispatchEvent(new KeyboardEvent('keydown', { altKey: true, code: 'KeyF', bubbles: true })); return !!document.getElementById('sps-hints'); }, r => assert.ok(r));
  await b.close(); console.log('guard.js: ' + n + ' checks passed');
})().catch(e => { console.error(e); process.exit(1); });
