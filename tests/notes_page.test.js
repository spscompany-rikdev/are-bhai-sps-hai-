// sps://notes: create, edit (auto-save), search, pin, delete with confirm, export/import, private-tab message, with a model of the notesGet / notesSave commands.  node tests/notes_page.test.js
const { chromium } = require('playwright'); const path = require('path'); const assert = require('assert'); const fs = require('fs'), os = require('os');
(async () => {
  const b = await chromium.launch(); const errs = [];
  const open = async (hash, priv) => {
    const p = await b.newPage({ viewport: { width: 1000, height: 700 } }); p.on('pageerror', e => errs.push(e.message)); p.on('console', m => { if (m.type() === 'error' && /icon:/.test(m.text())) errs.push(m.text()); });
    await p.addInitScript((priv) => { window.__saves = []; window.__db = JSON.parse(localStorage.getItem('db') || '[]');
      window.cefQuery = ({ request, onSuccess }) => { const m = JSON.parse(request); let r = {};
        if (priv) r = {}; else if (m.cmd === 'notesGet') r = { notes: window.__db }; else if (m.cmd === 'notesSave') { window.__db = m.notes; window.__saves.push(m.notes.length); r = { ok: true }; }
        setTimeout(() => onSuccess(JSON.stringify(r)), 1); }; }, priv);
    await p.goto('file://' + path.join(__dirname, '..', 'ui', 'pages', 'notes.html') + (hash || '')); await p.waitForTimeout(250); return p;
  };
  let p = await open('');
  assert.ok(/Write your first note/.test(await p.innerText('#main')));
  await p.click('#new2'); await p.waitForSelector('#body'); assert.strictEqual(await p.inputValue('#title'), 'New note');
  await p.fill('#title', 'Groceries'); await p.fill('#body', 'milk eggs bread'); await p.waitForFunction(() => window.__db.length === 1 && window.__db[0].content === 'milk eggs bread', null, { timeout: 3000 });
  assert.ok(/3 words/.test(await p.innerText('#info')));
  await p.click('#new'); await p.waitForFunction(() => window.__db.length === 2); await p.fill('#title', 'Ideas'); await p.fill('#body', 'build a browser');
  await p.fill('#q', 'milk'); assert.strictEqual(await p.locator('.n').count(), 1); assert.ok(/Groceries/.test(await p.innerText('.n'))); await p.fill('#q', 'zzz'); assert.ok(/No note matches/.test(await p.innerText('#list'))); await p.fill('#q', '');
  await p.click('.n:has-text("Groceries")'); await p.click('#pin'); await p.waitForFunction(() => window.__db.some(n => n.pinned));
  assert.ok(/Groceries/.test(await p.innerText('.n:first-child')), 'pinned note first');
  const dl = p.waitForEvent('download'); await p.click('#exp'); assert.strictEqual((await dl).suggestedFilename(), 'Groceries.txt');
  const dl2 = p.waitForEvent('download'); await p.click('#expall'); const d2 = await dl2; const td = fs.mkdtempSync(path.join(os.tmpdir(), 'sps-notes-')); const f = path.join(td, 'notes_out.json'); await d2.saveAs(f);
  const out = JSON.parse(fs.readFileSync(f, 'utf8')); assert.strictEqual(out.notes.length, 2);
  await p.click('#del'); await p.click('.modal [data-n]'); assert.strictEqual(await p.evaluate(() => window.__db.length), 2, 'cancel keeps it');
  await p.click('#del'); await p.click('.modal [data-y]'); await p.waitForFunction(() => window.__db.length === 1);
  fs.writeFileSync(f, JSON.stringify({ notes: [{ title: 'Imported', content: 'x' }, { bad: 1 }, { id: 'zz', title: 'Two', content: 'y' }] }));
  await p.setInputFiles('#file', f); await p.waitForFunction(() => window.__db.length === 3); assert.ok(/Imported 2 notes/.test(await p.innerText('#toast')));
  fs.writeFileSync(f, 'not json'); await p.setInputFiles('#file', f); await p.waitForFunction(() => /not a notes file/.test(document.getElementById('toast').textContent));
  await p.close();
  // quick view
  p = await open('#quick'); assert.ok(await p.evaluate(() => document.body.classList.contains('quick'))); await p.click('#new2'); await p.waitForSelector('#quicklist .b'); assert.strictEqual(await p.isVisible('#side'), false); await p.close();
  // private tab: empty answer
  p = await open('', true); assert.ok(/not kept in private/.test(await p.innerText('#main'))); assert.strictEqual(await p.isDisabled('#new'), true); await p.close();
  fs.rmSync(td, { recursive: true, force: true });
  assert.deepStrictEqual(errs, [], errs.join('\n')); await b.close(); console.log('notes_page: all checks passed');
})().catch(e => { console.error(e); process.exit(1); });
