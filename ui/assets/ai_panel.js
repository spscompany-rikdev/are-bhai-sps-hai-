/* AI sidebar view: 4 modes, model picker, streaming, tool cards, permission prompts, file cards.  Logic lives in ai.js. */
(function (w) {
  var S = null, state = { mode: 'chat', info: null, busy: false, msgs: [], usePage: true };
  function esc(s) { return String(s == null ? '' : s).replace(/[&<>"]/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]; }); }
  function $(i) { return document.getElementById(i); }
  function md(t) {   /* tiny safe markdown: code blocks, inline code, bold, links (https only) */
    var h = esc(t).replace(/```(\w*)\n?([\s\S]*?)```/g, function (m, l, c) { return '<pre class="aic">' + c + '</pre>'; });
    h = h.replace(/`([^`\n]+)`/g, '<code>$1</code>').replace(/\*\*([^*\n]+)\*\*/g, '<b>$1</b>');
    h = h.replace(/(https:\/\/[^\s<)"]+)/g, '<a href="#" data-open="$1">$1</a>');
    return h;
  }
  function cfgFrom(info) {
    if (info.server && info.server.running) return { base: 'http://127.0.0.1:' + info.server.port + '/v1', key: info.server.key, model: 'local' };
    return { base: info.url, key: '', model: info.model };
  }
  function saveChat() { try { w.sps.send('storeSet', { key: 'ai_chat', value: { mode: state.mode, msgs: state.msgs.slice(-30) } }); } catch (e) { } }
  function draw() {
    var c = $('aichat'); if (!c) return;
    c.innerHTML = state.msgs.map(function (m, i) {
      if (m.role === 'user') return '<div class="msg u">' + esc(m.text) + '</div>';
      var h = '<div class="msg a">';
      if (m.phase) h += '<div class="aiph">' + esc(m.phase) + (m.live ? ' …' : '') + '</div>';
      if (m.think) h += '<details class="aith"' + (m.live && !m.text ? ' open' : '') + '><summary>Thinking</summary><div>' + esc(m.think) + '</div></details>';
      (m.steps || []).forEach(function (s) { h += '<div class="aistep ' + (s.status || '') + '">' + icon('tool', 14) + '<b>' + esc(s.name) + '</b> <span>' + esc(s.args || '') + '</span>' + (s.text != null ? '<pre>' + esc(s.text) + '</pre>' : '') + '</div>'; });
      (m.images || []).forEach(function (im) { h += '<div class="aifile" style="display:block"><img alt="' + esc(im.prompt) + '" referrerpolicy="no-referrer" src="' + esc(im.url) + '" style="max-width:100%;border-radius:12px"></div>'; });
      (m.files || []).forEach(function (f) { h += '<div class="aifile">' + icon('file', 16) + '<span>' + esc(f.path) + ' <small>' + f.bytes + ' bytes</small></span><button class="ghost" data-save="' + esc(f.path) + '">Save</button></div>'; });
      if (m.ask) h += '<div class="aiask"><b>' + esc(m.ask.tool) + '</b> — ' + esc(m.ask.why) + '<pre>' + esc(JSON.stringify(m.ask.args)) + '</pre><button class="primary" data-ans="1">Allow</button> <button class="ghost" data-ans="0">Deny</button></div>';
      if (m.error) h += '<div class="aierr">' + esc(m.error) + '</div>';
      h += (m.text ? '<div class="aitxt">' + md(m.text) + '</div>' : (m.live && !m.think ? '<span class="mut">…</span>' : '')) + '</div>';
      return h;
    }).join('');
    c.querySelectorAll('[data-save]').forEach(function (b) { b.onclick = function () { w.sps.send('aiSandbox', { op: 'export', path: b.dataset.save }).then(function (r) { S.toast(r && r.error ? r.error : 'Saved to Downloads'); }); }; });
    c.querySelectorAll('[data-open]').forEach(function (a) { a.onclick = function (e) { e.preventDefault(); w.sps.send('openUrl', { url: a.dataset.open }); }; });
    c.querySelectorAll('[data-ans]').forEach(function (b) { b.onclick = function () { var f = state.askRes; state.askRes = null; var m = state.msgs[state.msgs.length - 1]; m.ask = null; draw(); if (f) f(b.dataset.ans === '1'); }; });
    var mn = $('main'); if (mn) mn.scrollTop = mn.scrollHeight;
  }
  function drawHead() {
    var i = state.info, mi = SPSAI.MODE_INFO;
    $('aimodes').innerHTML = SPSAI.MODES.map(function (m) { return '<button class="aimode' + (m === state.mode ? ' on' : '') + '" data-m="' + m + '" title="' + esc(mi[m].desc) + '">' + icon(mi[m].icon, 15) + mi[m].label + '</button>'; }).join('');
    $('aimodes').querySelectorAll('[data-m]').forEach(function (b) { b.onclick = function () { state.mode = b.dataset.m; drawHead(); saveChat(); }; });
    $('aidesc').textContent = mi[state.mode].desc;
    var opts = '';
    if (i) {
      i.found.forEach(function (f) { opts += '<option value="L:' + esc(f.file) + '"' + (i.server.running && i.server.file === f.file ? ' selected' : '') + '>' + esc(f.file) + ' (' + f.roles.join('/') + ')</option>'; });
      opts += '<option value="X"' + (!i.server.running ? ' selected' : '') + '>Other server: ' + esc(i.url) + (i.model ? ' · ' + esc(i.model) : '') + '</option>';
    }
    $('aimodel').innerHTML = opts;
    var note = '';
    if (i && !i.found.length) note = 'No model yet. Open <b>Models (download)</b> below and press Download, or put a .gguf file in <code>' + esc(i.dirs[0]) + '</code> (e.g. ' + i.catalog.slice(0, 3).map(function (c) { return esc(c.label) + ' — ' + esc(c.desc); }).join('; ') + '), or run Ollama and set its address in Settings. ' + (i.binary ? '' : 'Also needs <code>llama-server</code> at <code>' + esc(i.binaryPath) + '</code>.');
    else if (i && !i.binary && !i.server.running) note = 'Local models need <code>llama-server</code> at <code>' + esc(i.binaryPath) + '</code>; otherwise use another server.';
    $('ainote').innerHTML = note;
    $('ainote').style.display = note ? '' : 'none';
  }
  var DEF = { ctx: 4096, threads: 0, turns: 12, temp: -1, max: 0, autoTrim: true }, opts = Object.assign({}, DEF), shown = { models: false, set: false }, dlTimer = null;
  function fmtMB(b) { return b >= 1073741824 ? (b / 1073741824).toFixed(1) + ' GB' : Math.round(b / 1048576) + ' MB'; }
  function saveOpts() { SPSAI.setOptions(opts); try { w.sps.send('storeSet', { key: 'ai_opts', value: opts }); } catch (e) { } }
  function refreshInfo(cb) { w.sps.send('aiModels').then(function (i) { if (i) { state.info = i; } drawHead(); drawTools(); if (cb) cb(); }); }
  function pollDl() {
    clearTimeout(dlTimer);
    dlTimer = setTimeout(function () { w.sps.send('aiModels').then(function (i) {
      if (!i) return; state.info = i; var d = i.download || {};
      if (d.active) { drawTools(); pollDl(); } else { if (d.done) S.toast('Model downloaded'); else if (d.error && d.error !== 'cancelled') S.toast(d.error); drawHead(); drawTools(); }
    }); }, 1000);
  }
  function drawTools() {
    var i = state.info, c = $('aitools'); if (!c) return;
    var h = '<div class="airow" style="gap:6px;margin:6px 0"><button class="ghost" id="aitgm">' + (shown.models ? '▾' : '▸') + ' Models (download)</button><button class="ghost" id="aitgs">' + (shown.set ? '▾' : '▸') + ' AI settings</button></div>';
    if (shown.models && i) {
      var d = i.download || {};
      h += '<div class="card">' + i.catalog.map(function (m) {
        var busy = d.active && d.file === m.file, pct = busy && d.total > 0 ? Math.min(100, Math.round(d.got * 100 / d.total)) : 0, btn;
        if (m.installed) btn = '<button class="ghost" data-use="' + esc(m.file) + '">Use</button> <button class="ghost" data-rm="' + esc(m.file) + '" title="Delete the downloaded file">Remove</button>';
        else if (busy) btn = '<button class="ghost" data-cancel="1">Cancel</button>';
        else btn = '<button class="primary" data-dl="' + esc(m.file) + '"' + (d.active ? ' disabled' : '') + '>Download</button>';
        return '<div style="margin:6px 0"><b>' + esc(m.label) + '</b> <span class="mut">· ' + esc(m.desc) + ' · needs about ' + fmtMB(m.ram * 1048576) + ' RAM</span><div style="margin-top:4px">' + btn +
          (busy ? ' <span class="mut">' + (d.total > 0 ? pct + '% · ' + fmtMB(d.got) + ' / ' + fmtMB(d.total) : fmtMB(d.got)) + '</span><div style="height:4px;background:rgba(128,128,128,.25);border-radius:2px;margin-top:4px"><div style="height:4px;width:' + pct + '%;background:var(--accent,#4a8cff);border-radius:2px"></div></div>' : '') + '</div></div>';
      }).join('') + '<div class="mut" style="margin-top:6px">Models come from the official Hugging Face addresses over https and are saved in <code>' + esc(i.dirs[1]) + '</code>. ' + (i.binary ? '' : 'The local engine <code>llama-server</code> is not installed yet at <code>' + esc(i.binaryPath) + '</code>.') + (d.error && !d.active && d.error !== 'cancelled' ? ' <span style="color:#d33">' + esc(d.error) + '</span>' : '') + '</div></div>';
    }
    if (shown.set) {
      function row(label, id, hint, inner) { return '<div style="margin:6px 0"><label for="' + id + '"><b>' + label + '</b></label> ' + inner + '<div class="mut">' + hint + '</div></div>'; }
      h += '<div class="card">' +
        row('Context window', 'aio_ctx', 'How much text the model can remember at once (tokens). Bigger = remembers more but uses more RAM and is slower. Applies the next time the model loads.',
          '<select id="aio_ctx">' + [2048, 4096, 8192, 16384, 32768].map(function (v) { return '<option value="' + v + '"' + (opts.ctx === v ? ' selected' : '') + '>' + v + '</option>'; }).join('') + '</select>') +
        row('Messages remembered', 'aio_turns', 'How many earlier messages are sent with each question.', '<input type="number" id="aio_turns" min="1" max="40" value="' + opts.turns + '" style="width:70px">') +
        row('Automatic trimming', 'aio_trim', 'When a chat gets too long, drop the oldest messages instead of failing.', '<input type="checkbox" id="aio_trim"' + (opts.autoTrim ? ' checked' : '') + '>') +
        row('Creativity (temperature)', 'aio_temp', 'Low = precise, high = creative. Leave on automatic for the best value per mode.', '<input type="range" id="aio_temp" min="0" max="1.5" step="0.1" value="' + (opts.temp < 0 ? 0.7 : opts.temp) + '"> <span id="aio_tv">' + (opts.temp < 0 ? 'automatic' : opts.temp) + '</span> <button class="ghost" id="aio_ta">Auto</button>') +
        row('Longest answer (tokens)', 'aio_max', '0 = automatic per mode.', '<input type="number" id="aio_max" min="0" max="8192" step="128" value="' + opts.max + '" style="width:90px">') +
        row('CPU threads', 'aio_thr', '0 = let the engine decide.', '<input type="number" id="aio_thr" min="0" max="128" value="' + opts.threads + '" style="width:70px">') +
        '<button class="ghost" id="aio_reset">Reset to defaults</button> <button class="ghost" id="aio_reload" title="Restart the local model with the new context size">Apply &amp; reload model</button></div>';
    }
    c.innerHTML = h;
    $('aitgm').onclick = function () { shown.models = !shown.models; drawTools(); if (shown.models) refreshInfo(); };
    $('aitgs').onclick = function () { shown.set = !shown.set; drawTools(); };
    c.querySelectorAll('[data-dl]').forEach(function (b) { b.onclick = function () { w.sps.send('aiDownload', { file: b.dataset.dl }).then(function (r) { if (r && r.error) S.toast(r.error); else { S.toast('Downloading…'); refreshInfo(pollDl); } }); }; });
    c.querySelectorAll('[data-cancel]').forEach(function (b) { b.onclick = function () { w.sps.send('aiDownloadCancel').then(function () { refreshInfo(); }); }; });
    c.querySelectorAll('[data-rm]').forEach(function (b) { b.onclick = function () { if (!w.confirm('Delete this model file from your computer?')) return; w.sps.send('aiDeleteModel', { file: b.dataset.rm }).then(function () { refreshInfo(); }); }; });
    c.querySelectorAll('[data-use]').forEach(function (b) { b.onclick = function () { $('aimodel').value = 'L:' + b.dataset.use; S.session = null; S.toast('Selected'); }; });
    if (shown.set) {
      var bind = function (id, fn) { var e = $(id); if (e) e.onchange = function () { fn(e); saveOpts(); }; };
      bind('aio_ctx', function (e) { opts.ctx = +e.value; }); bind('aio_turns', function (e) { opts.turns = Math.max(1, Math.min(40, +e.value || 12)); });
      bind('aio_trim', function (e) { opts.autoTrim = e.checked; }); bind('aio_max', function (e) { opts.max = Math.max(0, Math.min(8192, +e.value || 0)); });
      bind('aio_thr', function (e) { opts.threads = Math.max(0, Math.min(128, +e.value || 0)); });
      $('aio_temp').oninput = function () { opts.temp = +this.value; $('aio_tv').textContent = this.value; }; $('aio_temp').onchange = saveOpts;
      $('aio_ta').onclick = function () { opts.temp = -1; saveOpts(); drawTools(); };
      $('aio_reset').onclick = function () { opts = Object.assign({}, DEF); saveOpts(); drawTools(); };
      $('aio_reload').onclick = function () { if (state.busy) return; w.sps.send('aiStop').then(function () { if (state.info) state.info.server = { running: false }; S.session = null; drawHead(); S.toast('Model will reload with the new settings on your next message'); }); };
    }
  }
  function ensureServer() {
    var sel = $('aimodel').value;
    if (sel && sel.indexOf('L:') === 0) {
      var file = sel.slice(2);
      if (state.info.server.running && state.info.server.file === file) return Promise.resolve();
      S.toast('Loading model…');
      return w.sps.send('aiStart', { file: file, ctx: opts.ctx, threads: opts.threads }).then(function (r) {
        if (r.error) throw new Error(r.error);
        state.info.server = { running: true, port: r.port, key: r.key, file: file };
        var cfg = cfgFrom(state.info), t0 = Date.now();
        return (function poll() { return SPSAI.listModels(cfg).catch(function () { if (Date.now() - t0 > 180000) throw new Error('The model did not start in 3 minutes.'); return new Promise(function (ok) { setTimeout(ok, 800); }).then(poll); }); })();
      });
    }
    if (state.info.server.running) return w.sps.send('aiStop').then(function () { state.info.server.running = false; });
    return Promise.resolve();
  }
  function ask(text) {
    if (!text || state.busy) return;
    state.busy = true; $('aisend').textContent = 'Stop';
    state.msgs.push({ role: 'user', text: text });
    var m = { role: 'assistant', live: true, steps: [], files: [] }; state.msgs.push(m); draw();
    var host = {
      send: function (c, x) { return w.sps.send(c, x); },
      ask: function (info) { m.ask = info; draw(); return new Promise(function (ok) { state.askRes = ok; }); },
      event: function (e) {
        if (e.type === 'phase') m.phase = e.label;
        else if (e.type === 'delta') { m.think = e.split.think; m.text = e.split.answer; }
        else if (e.type === 'tool') { m.text = ''; m.steps.push({ name: e.name, args: JSON.stringify(e.args).slice(0, 120) }); }
        else if (e.type === 'toolResult') { var s = m.steps[m.steps.length - 1]; if (s) { s.status = e.status; s.text = e.text; } }
        else if (e.type === 'file') m.files.push({ path: e.path, bytes: e.bytes });
        else if (e.type === 'image') (m.images = m.images || []).push({ url: e.url, prompt: e.prompt });
        else if (e.type === 'answer') { m.think = e.think || m.think; m.text = e.text; }
        else if (e.type === 'error') m.error = e.text;
        draw();
      }
    };
    ensureServer().then(function () {
      var cfg = cfgFrom(state.info);
      S.session = S.session || new SPSAI.Session(host, { cfg: cfg, small: /tiny|1\.1b|1_5b|1\.5b/i.test((state.info.server && state.info.server.file) || '') });
      S.session.host = host; S.session.cfg = cfg;
      return (state.usePage ? w.sps.send('pageText').catch(function () { return null; }) : Promise.resolve(null)).then(function (p) {
        return w.sps.send('aiMemory', { op: 'get' }).then(function (mem) {
          return S.session.send(state.mode, text, { page: p && p.text || '', url: p && p.url || '', memory: mem && mem.facts || [] });
        });
      });
    }).catch(function (e) { m.error = e.message; }).then(function () { m.live = false; state.busy = false; S.session = S.session; $('aisend').textContent = 'Send'; draw(); saveChat(); });
  }
  function mount(main, deps) {
    S = deps; S.session = null;
    main.innerHTML = '<div id="aimodes" class="aimodes"></div><div id="aidesc" class="mut aidesc"></div>' +
      '<div class="airow"><select id="aimodel"></select><button class="ghost" id="ainew" title="New chat">New</button></div><div id="ainote" class="card mut" style="display:none"></div>' +
      '<div id="aichat"></div><label class="mut aipage"><input type="checkbox" id="aipg" checked> Let the AI read the current page (stays on this computer)</label>' +
      '<textarea id="aiq" placeholder="Message SPS AI…  (Enter to send)" style="min-height:64px"></textarea><div style="margin-top:6px;display:flex;gap:6px"><button class="primary" id="aisend">Send</button><button class="ghost" id="aimem" title="Forget everything the AI remembered">Clear memory</button></div>';
    $('aisend').onclick = function () { if (state.busy) { if (S.session) S.session.stop(); return; } var q = $('aiq').value.trim(); $('aiq').value = ''; ask(q); };
    $('aiq').addEventListener('keydown', function (e) { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); $('aisend').click(); } });
    $('ainew').onclick = function () { if (state.busy) return; state.msgs = []; S.session = null; draw(); saveChat(); };
    $('aimem').onclick = function () { w.sps.send('aiMemory', { op: 'clear' }).then(function () { S.toast('Memory cleared'); }); };
    $('aipg').onchange = function () { state.usePage = this.checked; };
    $('aimodel').onchange = function () { S.session = null; };
    w.sps.send('storeGet', { key: 'ai_opts' }).then(function (v) { if (v && v.value) { opts = Object.assign({}, DEF, v.value); } SPSAI.setOptions(opts); drawTools(); }).catch(function () { });
    w.sps.send('storeGet', { key: 'ai_chat' }).then(function (v) { if (v && v.value) { state.mode = SPSAI.MODES.indexOf(v.value.mode) >= 0 ? v.value.mode : 'chat'; if (!state.msgs.length) state.msgs = (v.value.msgs || []).map(function (x) { x.live = false; x.ask = null; return x; }); } return w.sps.send('aiModels'); })
      .then(function (i) { state.info = i || { found: [], catalog: [], dirs: ['?', '?'], server: {}, url: '', binary: false }; drawHead(); draw(); drawTools(); if (i && i.download && i.download.active) pollDl(); });
    drawHead(); draw(); drawTools();
  }
  w.SPSAIPanel = { mount: mount, _state: state };
})(window);
