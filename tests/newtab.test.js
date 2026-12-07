// New-tab page: search box with suggestions, tiles, news, weather, private tab.  node tests/newtab.test.js  (needs Playwright)
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert');
(async () => {
  const b = await chromium.launch(); const errs = []; const sent = [];
  const base = { s: { new_tab_page: 'speed_dial', new_tab_show_search: true, new_tab_show_shortcuts: true, new_tab_show_stats: true, newtab_show_greeting: true, newtab_show_news: true, newtab_show_weather_widget: true, newtab_weather_city: 'Paris', newtab_classic_white: true },
    ui: { anim: true }, priv: false, blocked: 7, engine: 'DuckDuckGo', kw: [{ k: 'wiki', n: 'Wikipedia' }],
    tiles: [{ url: 'https://github.com/', title: 'GitHub', pin: true }, { url: 'https://example.org/', title: '', pin: false }],
    hist: [{ url: 'https://cats.example/', title: 'Cats of the world' }], bm: [{ url: 'https://dogs.example/', title: 'Dogs' }] };
  const run = async (data) => {
    const p = await b.newPage(); p.on('pageerror', e => errs.push(e.message)); await p.addInitScript(([d, log]) => {
      window.__log = log; window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); log.push(m); const R = { newtabData: d, uiSettings: d.ui || {},
        newsFeed: { ok: true, items: [{ t: 'Headline one', u: 'https://news.example/1', s: 'Example News', d: Date.now() - 3600000 }, { t: 'Headline two', u: 'https://news.example/2', s: 'Other', d: 0 }] },
        weather: { ok: true, temp: 21.4, text: 'Clear', city: 'Paris', code: 0, hi: 24, lo: 16, feels: 20, humidity: 55, wind: 12 }, suggest: { s: ['cats and dogs'] }, navigate: {}, newtabOpen: { ok: true } };
        onSuccess(JSON.stringify(R[m.cmd] === undefined ? {} : R[m.cmd])); }; }, [data, sent]);
    await p.goto('file://' + path.join(__dirname, '..', 'ui', 'newtab.html')); await p.waitForSelector('html[data-ready="1"]'); await p.waitForTimeout(500); return p;
  };
  let p = await run(base);
  assert.ok((await p.innerText('#tiles')).includes('GitHub'), 'pinned tile'); assert.ok((await p.innerText('#tiles')).includes('Add shortcut'));
  assert.ok((await p.innerText('#news')).includes('Headline one'), 'news'); assert.ok((await p.innerText('#wx')).includes('21'), 'weather');
  assert.ok((await p.innerText('#prot')).includes('7'), 'protection summary');
  for (const gone of ['Bookmarks', 'To-do', 'Workspaces', 'SPS Lab']) assert.ok(!(await p.innerText('body')).includes(gone), gone + ' must be gone');
  await p.click('#q'); await p.keyboard.type('cats'); await p.waitForSelector('#sug.on'); const sug = await p.innerText('#sug'); assert.ok(sug.includes('Cats of the world') && sug.includes('cats and dogs'), 'history + web suggestions');
  await p.fill('#q', '2+2'); await p.waitForTimeout(250); assert.ok((await p.innerText('#sug')).includes('4'), 'calculator');
  await p.fill('#q', 'wiki tiger'); await p.waitForTimeout(250); assert.ok((await p.innerText('#sug')).includes('Wikipedia'), 'keyword');
  await p.click('.wxc'); await p.waitForTimeout(200); assert.ok((await p.evaluate(() => window.__log)).some(m => m.cmd === 'newtabOpen' && /google\.com\/search\?q=weather/.test(m.url)), 'weather opens a tab');
  await p.click('.nc'); await p.waitForTimeout(200); assert.ok((await p.evaluate(() => window.__log)).some(m => m.cmd === 'newtabOpen' && m.url === 'https://news.example/1'), 'headline opens a tab');
  await p.close();
  p = await run(Object.assign({}, base, { priv: true, tiles: [], hist: [], bm: [], kw: [] }));
  assert.strictEqual(await p.isVisible('#news'), false); assert.strictEqual(await p.isVisible('#tiles'), false); assert.ok((await p.innerText('#pv')).includes('Private'));
  assert.ok(!(await p.evaluate(() => window.__log)).some(m => m.cmd === 'newsFeed' || m.cmd === 'weather'), 'no news or weather request from a private tab');
  await p.close();
  assert.deepStrictEqual(errs, []); console.log('new tab ok'); await b.close();
})().catch(e => { console.error(e); process.exit(1); });
