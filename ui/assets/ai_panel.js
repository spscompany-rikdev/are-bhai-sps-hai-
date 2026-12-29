/* AI sidebar view: chat + chat history (pin / rename / delete), model download, AI settings, activity log, memory, permissions.  Logic lives in ai.js. */
(function (w) {
  var S = null, state = { mode: 'chat', info: null, busy: false, msgs: [], usePage: true, chatId: null, chats: [], view: 'chat', q: '', attached: [] };
  function fmtSize(n) { n = +n || 0; if (n < 1024) return n + ' B'; if (n < 1048576) return (n / 1024).toFixed(1) + ' KB'; return (n / 1048576).toFixed(2) + ' MB'; }
  function triggerBlobDownload(name, content) {
    try {
      var blob = new Blob([String(content || '')], { type: 'text/plain;charset=utf-8' });
      var url = URL.createObjectURL(blob), a = document.createElement('a');
      a.href = url; a.download = String(name || 'output.txt').replace(/[\\/:*?"<>|]/g, '_');
      document.body.appendChild(a); a.click();
      setTimeout(function () { document.body.removeChild(a); URL.revokeObjectURL(url); }, 250);
      if (S && S.toast) S.toast('Downloaded ' + a.download);
    } catch (e) { if (S && S.toast) S.toast('Could not download file'); }
  }
  function extractDownloadables(txt) {
    var out = [], re = /```([a-zA-Z0-9_.-]+)?(?:[ \t]+([A-Za-z0-9_./-]+\.[A-Za-z0-9]{1,10}))?\r?\n([\s\S]*?)```/g, m, idx = 1;
    var extMap = { js:'js', javascript:'js', ts:'ts', py:'py', python:'py', html:'html', css:'css', json:'json', md:'md', markdown:'md', csv:'csv', txt:'txt', xml:'xml', yaml:'yml', yml:'yml', cpp:'cpp', cc:'cc', c:'c', h:'h', rs:'rs', rust:'rs', sh:'sh', bash:'sh', sql:'sql', bat:'bat', ps1:'ps1' };
    while ((m = re.exec(String(txt || ''))) !== null && out.length < 4) {
      var lang = String(m[1] || '').toLowerCase(), fname = m[2] || '', body = m[3] || '';
      if (!fname && body.split(/\r?\n/).length < 6) continue;
      if (!fname) fname = 'ai_output_' + (idx++) + '.' + (extMap[lang] || 'txt');
      out.push({ name: fname.split('/').pop(), content: body, bytes: body.length });
    }
    return out;
  }
  var runGen = 0;
  function syncBusyUi() {
    var sb = $('aisend'), qi = $('aiq');
    if (sb) { sb.textContent = state.busy ? 'Stop' : 'Send'; sb.classList.toggle('busy', !!state.busy); sb.setAttribute('aria-label', state.busy ? 'Stop generating' : 'Send message'); }
    if (qi) { qi.readOnly = !!state.busy; qi.placeholder = state.busy ? 'AI is working… press Stop to cancel' : 'Message SPS AI…'; }
    ['ai-attach', 'ai-sum', 'ai-at', 'ai-hmw'].forEach(function (id) { var el = $(id); if (el) el.disabled = !!state.busy; });
  }
  function drawAttached() {
    var box = $('ai-att-list'); if (!box) return;
    if (!state.attached.length) { box.innerHTML = ''; box.style.display = 'none'; return; }
    box.style.display = 'flex';
    box.innerHTML = state.attached.map(function (f, i) {
      return '<span class="ai-att-chip">' + icon('file', 13) + '<b>' + esc(f.name) + '</b><small>' + esc(fmtSize(f.size)) + '</small><button type="button" data-arm="' + i + '" title="Remove">×</button></span>';
    }).join('');
    box.querySelectorAll('[data-arm]').forEach(function (b) { b.onclick = function () { state.attached.splice(+b.dataset.arm, 1); drawAttached(); }; });
  }
  function addFiles(fileList) {
    var files = Array.prototype.slice.call(fileList || []).slice(0, 5);
    var maxEach = 256 * 1024, maxTotal = 512 * 1024;
    var total = state.attached.reduce(function (s, x) { return s + (x.content ? x.content.length : 0); }, 0);
    files.forEach(function (f) {
      if (f.size > maxEach) { if (S && S.toast) S.toast(f.name + ' is too large (max 256 KB)'); return; }
      if (total + f.size > maxTotal) { if (S && S.toast) S.toast('Total attached files exceed 512 KB'); return; }
      var reader = new FileReader();
      reader.onload = function () {
        var content = String(reader.result || '');
        if (content.indexOf('\0') >= 0) { if (S && S.toast) S.toast(f.name + ' looks binary — attach text/code files'); return; }
        state.attached.push({ name: f.name, size: f.size, content: content });
        drawAttached();
      };
      reader.onerror = function () { if (S && S.toast) S.toast('Could not read ' + f.name); };
      reader.readAsText(f);
    });
  }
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
  function modelProfile(file) {
    var f = String(file || '').toLowerCase();
    if (!f) return { role: 'agent_special', small: false, label: 'Auto' };
    if (/deepseek|r1-distill/.test(f)) return { role: 'think', small: false, label: 'DeepSeek (Think)' };
    if (/phi/.test(f)) return { role: 'chat_only', small: true, label: 'Chat only' };
    if (/qwen.*2[._-]?5|2[._-]?5b|coder|gemma/.test(f)) return { role: 'agent_special', small: false, label: 'Agent & Special' };
    if (/tiny|0[._-]?5b|1[._-]?1b|1[._-]?5b|(?<![0-9.])(?:1|2)b(?![0-9.])|smol|qwen2[-_]?1/.test(f)) return { role: 'chat_only', small: true, label: 'Chat only (low-B)' };
    return { role: 'agent_special', small: false, label: 'Agent & Special' };
  }
  function activeModelFile() {
    var i = state.info;
    var sel = (state.userPicked && state.sel) ? state.sel : (isAuto() && state.sel ? state.sel : (($('aimodel') && $('aimodel').value) || state.sel || ''));
    if (sel && sel.indexOf('L:') === 0) return sel.slice(2);
    if (i && i.server && i.server.running && i.server.file) return i.server.file;
    return '';
  }

  var DEF = { auto: true, ctx: 4096, threads: 0, turns: 12, temp: -1, max: 0, autoTrim: true, custom: '', netAuto: false, saveChats: true }, opts = Object.assign({}, DEF), dlTimer = null, activity = [];
  /* the engine's own confirm()/prompt() boxes are not available here, so the panel draws its own */
  function dlg(msg, withInput, val) {
    return new Promise(function (ok) {
      var o = document.createElement('div'); o.style.cssText = 'position:fixed;inset:0;z-index:200;background:rgba(0,0,0,.45);display:grid;place-items:center;padding:16px';
      o.innerHTML = '<div style="background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:14px;padding:16px;max-width:340px;width:100%;box-shadow:0 18px 50px rgba(0,0,0,.4)"><div style="margin-bottom:10px">' + esc(msg) + '</div>' + (withInput ? '<input id="aidin" style="width:100%;margin-bottom:10px" maxlength="80" value="' + esc(val || '') + '">' : '') + '<div style="display:flex;gap:8px;justify-content:flex-end"><button class="ghost" id="aidno">Cancel</button><button class="primary" id="aidyes">OK</button></div></div>';
      document.body.appendChild(o);
      var done = function (v) { o.remove(); ok(v); };
      o.querySelector('#aidno').onclick = function () { done(withInput ? null : false); };
      o.querySelector('#aidyes').onclick = function () { done(withInput ? o.querySelector('#aidin').value : true); };
      var inp = o.querySelector('#aidin'); if (inp) { inp.focus(); inp.select(); inp.onkeydown = function (e) { if (e.key === 'Enter') o.querySelector('#aidyes').click(); else if (e.key === 'Escape') o.querySelector('#aidno').click(); }; }
    });
  }
  function fmtMB(b) { return b >= 1073741824 ? (b / 1073741824).toFixed(1) + ' GB' : Math.round(b / 1048576) + ' MB'; }
  function store(k, v) { try { return w.sps.send('storeSet', { key: k, value: v }); } catch (e) { return Promise.resolve(); } }
  function saveOpts() { SPSAI.setOptions(opts); store('ai_opts', opts); }
  function newId() { return 'c' + Date.now().toString(36) + Math.random().toString(36).slice(2, 6); }
  function titleOf(msgs) { for (var i = 0; i < msgs.length; i++) if (msgs[i].role === 'user') return String(msgs[i].text).replace(/\s+/g, ' ').slice(0, 48); return 'New chat'; }
  function cur() { for (var i = 0; i < state.chats.length; i++) if (state.chats[i].id === state.chatId) return state.chats[i]; return null; }
  function saveChat() {   /* the open chat is stored in the list of chats; an empty chat is not stored */
    if (!state.msgs.length) return;
    var c = cur();
    if (!c) { c = { id: state.chatId || (state.chatId = newId()), title: '', pinned: false, ts: 0, mode: state.mode, msgs: [] }; state.chats.unshift(c); }
    c.mode = state.mode; c.ts = Date.now(); c.msgs = state.msgs.slice(-60).map(function (m) { var savedSteps = (m.steps || []).map(function (st) { if (!st || !st.image) return st; var cp = Object.assign({}, st); delete cp.image; return cp; }); return { role: m.role, mode: m.mode, text: m.text, think: m.think, error: m.error, steps: savedSteps, taskPlan: m.taskPlan, files: m.files, images: m.images, attNames: m.attNames, askedHistory: m.askedHistory }; });
    if (!c.userTitle) c.title = titleOf(c.msgs);
    state.chats = state.chats.slice(0, 200);
    if (opts.saveChats !== false) store('ai_chats', state.chats);
    drawBar();
  }
  function logAct(t) { activity.push({ ts: Date.now(), t: String(t).slice(0, 300) }); if (activity.length > 300) activity.shift(); store('ai_activity', activity); }
  function newChat() {
    if (state.busy) return;
    state.msgs = []; state.chatId = null; S.session = null; state.view = 'chat'; applyView(); draw(); drawBar();
  }
  function openChat(id) {
    if (state.busy) return;
    var c = state.chats.filter(function (x) { return x.id === id; })[0]; if (!c) return;
    state.chatId = c.id; state.mode = SPSAI.MODES.indexOf(c.mode) >= 0 ? c.mode : 'chat'; state.msgs = c.msgs.map(function (x) { return Object.assign({}, x, { live: false, ask: null }); });
    S.session = null; state.view = 'chat'; applyView(); drawHead(); draw(); drawBar();
  }
  function lockText() { return state.mode === 'chat' ? ['💬 Chat only', 'The AI cannot touch your computer.'] : state.mode === 'think' ? ['💭 Thinking only', 'No tools are used.'] : ['🔐 Asks first', 'The AI works in a sandbox and asks before touching your real files.']; }
  function drawBar() {
    var t = $('aitt'); if (!t) return;
    var c = cur(); t.textContent = c ? c.title : 'New chat';
    var l = lockText(); $('ailock').textContent = l[0]; $('ailock').title = l[1];
  }
  function applyView() {
    var chat = state.view === 'chat'; $('aichatview').style.display = chat ? '' : 'none'; $('aipane').style.display = chat ? 'none' : '';
    $('aimenu').style.display = 'none';
    if (!chat) drawPane();
  }
  function ago(ts) { var d = (Date.now() - ts) / 1000; return d < 90 ? 'just now' : d < 5400 ? Math.round(d / 60) + ' min ago' : d < 129600 ? Math.round(d / 3600) + ' h ago' : Math.round(d / 86400) + ' days ago'; }
  function paneHead(title) { return '<div class="airow" style="align-items:center;margin-bottom:8px"><button class="ghost" id="aiback">← Back</button><b style="margin-left:6px">' + esc(title) + '</b></div>'; }
  function drawPane() {
    var p = $('aipane'), v = state.view, h;
    if (v === 'history') {
      var q = state.q.toLowerCase(), L = state.chats.filter(function (c) { return !q || c.title.toLowerCase().indexOf(q) >= 0 || c.msgs.some(function (m) { return String(m.text || '').toLowerCase().indexOf(q) >= 0; }); });
      L.sort(function (a, b) { return (b.pinned ? 1 : 0) - (a.pinned ? 1 : 0) || b.ts - a.ts; });
      h = paneHead('Chat history') + '<input id="aihq" placeholder="Search your chats" value="' + esc(state.q) + '" style="width:100%;margin-bottom:8px">' +
        (L.length ? L.map(function (c) { return '<div class="card aichat' + (c.id === state.chatId ? ' on' : '') + '" data-open="' + c.id + '" style="cursor:pointer;margin:6px 0"><div style="display:flex;gap:6px;align-items:center"><b style="flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">' + (c.pinned ? '📌 ' : '') + esc(c.title) + '</b></div><div class="mut" style="font-size:11px">' + ago(c.ts) + ' · ' + c.msgs.length + ' messages</div><div style="margin-top:4px;display:flex;gap:4px;flex-wrap:wrap"><button class="ghost" data-pin="' + c.id + '">' + (c.pinned ? 'Unpin' : 'Pin') + '</button><button class="ghost" data-ren="' + c.id + '">Rename</button><button class="ghost" data-exp="' + c.id + '">Export</button><button class="ghost" data-del="' + c.id + '">Delete</button></div></div>'; }).join('') : '<div class="mut">' + (state.chats.length ? 'No chat matches.' : 'No saved chats yet. Your chats appear here when you write one.') + '</div>') +
        (state.chats.length ? '<button class="ghost" id="aidelall" style="margin-top:8px">Delete all chats</button>' : '');
      p.innerHTML = h;
      var hq = $('aihq'); hq.oninput = function () { state.q = hq.value; var pos = hq.selectionStart; drawPane(); var n = $('aihq'); n.focus(); try { n.setSelectionRange(pos, pos); } catch (e) { } };
      p.querySelectorAll('[data-open]').forEach(function (e) { e.onclick = function () { openChat(e.dataset.open); }; });
      p.querySelectorAll('[data-pin]').forEach(function (b) { b.onclick = function (ev) { ev.stopPropagation(); var c = state.chats.filter(function (x) { return x.id === b.dataset.pin; })[0]; if (c) { c.pinned = !c.pinned; store('ai_chats', state.chats); drawPane(); } }; });
      p.querySelectorAll('[data-ren]').forEach(function (b) { b.onclick = function (ev) { ev.stopPropagation(); var c = state.chats.filter(function (x) { return x.id === b.dataset.ren; })[0]; if (!c) return; dlg('Name for this chat:', true, c.title).then(function (n) { if (n && n.trim()) { c.title = n.trim().slice(0, 80); c.userTitle = true; store('ai_chats', state.chats); drawPane(); drawBar(); } }); }; });
      p.querySelectorAll('[data-exp]').forEach(function (b) { b.onclick = function (ev) { ev.stopPropagation(); exportChat(b.dataset.exp); }; });
      p.querySelectorAll('[data-del]').forEach(function (b) { b.onclick = function (ev) { ev.stopPropagation(); dlg('Delete this chat?').then(function (yes) { if (!yes) return; state.chats = state.chats.filter(function (x) { return x.id !== b.dataset.del; }); if (state.chatId === b.dataset.del) { state.chatId = null; state.msgs = []; S.session = null; draw(); } store('ai_chats', state.chats); drawPane(); drawBar(); }); }; });
      var da = $('aidelall'); if (da) da.onclick = function () { dlg('Delete ALL saved chats? This cannot be undone.').then(function (yes) { if (!yes) return; state.chats = []; state.chatId = null; state.msgs = []; S.session = null; store('ai_chats', []); draw(); drawPane(); drawBar(); }); };
    } else if (v === 'models') {
      h = paneHead('Models (download)') + '<div id="aitools"></div><div class="airow" style="margin-top:8px"><button class="ghost" id="aiopenf">Open the models folder</button></div>';
      p.innerHTML = h; drawModels(); refreshInfo();
      $('aiopenf').onclick = function () { w.sps.send('aiOpenModelsFolder').then(function (r) { S.toast(r && r.path ? 'Opened ' + r.path : 'Could not open the folder'); }); };
    } else if (v === 'settings') {
      h = paneHead('AI settings') + settingsHtml(); p.innerHTML = h; bindSettings();
    } else if (v === 'activity') {
      var A = activity.slice().reverse();
      h = paneHead('Activity log') + '<div class="mut" style="margin-bottom:6px">Everything the AI did for you in this browser (newest first).</div>' + (A.length ? A.map(function (a) { return '<div class="card" style="margin:4px 0;font-size:12px"><span class="mut">' + new Date(a.ts).toLocaleString() + '</span><div>' + esc(a.t) + '</div></div>'; }).join('') : '<div class="mut">Nothing yet.</div>') + (A.length ? '<button class="ghost" id="aiactclr" style="margin-top:8px">Clear the log</button>' : '');
      p.innerHTML = h; var cl = $('aiactclr'); if (cl) cl.onclick = function () { activity = []; store('ai_activity', []); drawPane(); };
    } else if (v === 'memory') {
      p.innerHTML = paneHead('Memory') + '<div class="mut">Facts the AI remembers about you. Say “remember that …” in a chat to add one.</div><div id="aimemlist"></div>';
      var draww = function (r) {
        var F = (r && r.facts) || [];
        $('aimemlist').innerHTML = (F.length ? F.map(function (f, i) { return '<div class="card" style="margin:4px 0;display:flex;gap:6px;align-items:center"><span style="flex:1">' + esc(f) + '</span><button class="ghost" data-md="' + i + '">Forget</button></div>'; }).join('') : '<div class="mut" style="margin-top:8px">Nothing is remembered.</div>') + (F.length ? '<button class="ghost" id="aimemclr" style="margin-top:8px">Forget everything</button>' : '') + '<div style="margin-top:10px"><input id="aimemnew" placeholder="Add a fact to remember" style="width:70%"> <button class="primary" id="aimemadd">Add</button></div>';
        $('aimemlist').querySelectorAll('[data-md]').forEach(function (b) { b.onclick = function () { w.sps.send('aiMemory', { op: 'del', index: +b.dataset.md }).then(draww); }; });
        var c2 = $('aimemclr'); if (c2) c2.onclick = function () { w.sps.send('aiMemory', { op: 'clear' }).then(draww); };
        $('aimemadd').onclick = function () { var t = $('aimemnew').value.trim(); if (t) w.sps.send('aiMemory', { op: 'add', fact: t }).then(draww); };
      };
      w.sps.send('aiMemory', { op: 'get' }).then(draww);
    }
    var bk = $('aiback'); if (bk) bk.onclick = function () { state.view = 'chat'; applyView(); };
  }
  function exportChat(id) {
    var c = state.chats.filter(function (x) { return x.id === (id || state.chatId); })[0] || (state.msgs.length ? { title: titleOf(state.msgs), msgs: state.msgs } : null);
    if (!c) { S.toast('Nothing to export yet'); return; }
    var t = '# ' + c.title + '\n\n' + c.msgs.map(function (m) { return (m.role === 'user' ? '**You:** ' : '**SPS AI:** ') + (m.text || m.error || ''); }).join('\n\n') + '\n';
    var a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([t], { type: 'text/markdown' })); a.download = (c.title.replace(/[^\w\- ]+/g, '').trim().slice(0, 40) || 'chat') + '.md'; document.body.appendChild(a); a.click(); a.remove(); S.toast('Saved to Downloads');
  }
  function settingsHtml() {
    function row(label, id, hint, inner) { return '<div style="margin:8px 0"><label for="' + id + '"><b>' + label + '</b></label> ' + inner + '<div class="mut">' + hint + '</div></div>'; }
    var adv = opts.auto ? 'display:none' : '';
    var inf = state.info || {};
    var engCard = '<div class="card" style="margin-bottom:10px"><b>Local AI engine (llama.cpp)</b>' +
      '<div id="aiengstat" class="mut" style="margin:4px 0 8px">' +
      (inf.binary ? '<span style="color:#157f3b;font-weight:600">Installed and ready</span>' + (inf.server && inf.server.running ? ' · Running <b>' + esc(inf.server.file) + '</b>' : '') :
        (inf.install && inf.install.active ? 'Installing… ' + esc(inf.install.log || '') : 'Not installed yet. Required to run local .gguf models.')) +
      '</div><div style="display:flex;gap:6px;flex-wrap:wrap">' +
      (!inf.binary ? '<button class="primary" id="aio_inst">' + (inf.install && inf.install.active ? 'Installing…' : 'Install llama.cpp') + '</button>' : '') +
      (inf.server && inf.server.running ? '<button class="ghost" id="aio_stop">Stop running model</button>' : '') +
      '</div></div>';
    return engCard + '<div class="card">' +
      row('Set everything up automatically', 'aio_auto', 'The browser looks at your computer (memory and processor) and chooses the model, the context size and the threads by itself, so nothing has to be set. Recommended.', '<input type="checkbox" id="aio_auto"' + (opts.auto ? ' checked' : '') + '>') +
      '<div id="aiautobox" class="mut" style="margin:4px 0 10px">Checking this computer…</div>' +
      row('Search the web automatically', 'aio_net', 'Let the AI use the internet for a chat without asking each time it needs fresh information.', '<input type="checkbox" id="aio_net"' + (opts.netAuto ? ' checked' : '') + '>') +
      row('Save my chats on this PC', 'aio_save', 'So you can open old chats from the history. Turn off to keep nothing.', '<input type="checkbox" id="aio_save"' + (opts.saveChats !== false ? ' checked' : '') + '>') +
      '<div id="aiadv" style="' + adv + '">' + row('Context window', 'aio_ctx', 'How much text the model can remember at once (tokens). Bigger = remembers more but uses more RAM and is slower. Applies the next time the model loads.',
        '<select id="aio_ctx">' + [2048, 4096, 8192, 16384, 32768].map(function (v) { return '<option value="' + v + '"' + (opts.ctx === v ? ' selected' : '') + '>' + v + '</option>'; }).join('') + '</select>') +
      row('Messages remembered', 'aio_turns', 'How many earlier messages are sent with each question.', '<input type="number" id="aio_turns" min="1" max="40" value="' + opts.turns + '" style="width:70px">') +
      row('Automatic trimming', 'aio_trim', 'When a chat gets too long, drop the oldest messages instead of failing.', '<input type="checkbox" id="aio_trim"' + (opts.autoTrim ? ' checked' : '') + '>') +
      row('Creativity (temperature)', 'aio_temp', 'Low = precise, high = creative. Leave on automatic for the best value per mode.', '<input type="range" id="aio_temp" min="0" max="1.5" step="0.1" value="' + (opts.temp < 0 ? 0.7 : opts.temp) + '"> <span id="aio_tv">' + (opts.temp < 0 ? 'automatic' : opts.temp) + '</span> <button class="ghost" id="aio_ta">Auto</button>') +
      row('Longest answer (tokens)', 'aio_max', '0 = automatic per mode.', '<input type="number" id="aio_max" min="0" max="8192" step="128" value="' + opts.max + '" style="width:90px">') +
      row('CPU threads', 'aio_thr', '0 = let the engine decide.', '<input type="number" id="aio_thr" min="0" max="128" value="' + opts.threads + '" style="width:70px">') + '</div>' +
      row('Your own instructions for the AI', 'aio_cust', 'Optional. For example “Answer in Bengali.” or “Keep answers short.”', '<textarea id="aio_cust" maxlength="1000" style="width:100%;min-height:60px" placeholder="e.g. Answer in Bengali.">' + esc(opts.custom || '') + '</textarea>') +
      '<button class="ghost" id="aio_reset">Reset to defaults</button> <button class="ghost" id="aio_reload" title="Restart the local model with the new context size">Apply &amp; reload model</button></div>';
  }
  function bindSettings() {
    var ab = $('aio_auto'); if (ab) ab.onchange = function () { opts.auto = ab.checked; if (opts.auto) { state.userPicked = false; state.sel = ''; } saveOpts(); S.session = null; drawPane(); drawHead(); };
    showAutoBox();
    var bind = function (id, fn) { var e = $(id); if (e) e.onchange = function () { fn(e); saveOpts(); }; };
    bind('aio_ctx', function (e) { opts.ctx = +e.value; }); bind('aio_turns', function (e) { opts.turns = Math.max(1, Math.min(40, +e.value || 12)); });
    bind('aio_trim', function (e) { opts.autoTrim = e.checked; }); bind('aio_max', function (e) { opts.max = Math.max(0, Math.min(8192, +e.value || 0)); });
    bind('aio_thr', function (e) { opts.threads = Math.max(0, Math.min(128, +e.value || 0)); }); bind('aio_net', function (e) { opts.netAuto = e.checked; if (S.session) S.session.netOk = e.checked; });
    bind('aio_save', function (e) { opts.saveChats = e.checked; if (!e.checked) { state.chats = []; store('ai_chats', []); } }); bind('aio_cust', function (e) { opts.custom = e.value.slice(0, 1000); });
    $('aio_temp').oninput = function () { opts.temp = +this.value; $('aio_tv').textContent = this.value; }; $('aio_temp').onchange = saveOpts;
    $('aio_ta').onclick = function () { opts.temp = -1; saveOpts(); drawPane(); };
    $('aio_reset').onclick = function () { opts = Object.assign({}, DEF); saveOpts(); drawPane(); };
    $('aio_reload').onclick = function () { if (state.busy) return; w.sps.send('aiStop').then(function () { if (state.info) state.info.server = { running: false }; S.session = null; drawHead(); drawPane(); S.toast('Model will reload with the new settings on your next message'); }); };
    var ainst = $('aio_inst'); if (ainst) ainst.onclick = function () { startEngineInstall(); };
    var astop = $('aio_stop'); if (astop) astop.onclick = function () { w.sps.send('aiStop').then(function () { if (state.info) state.info.server = { running: false }; drawHead(); drawPane(); S.toast('Model stopped'); }); };
  }
  function revoke() { if (S.session) S.session.netOk = !!opts.netAuto; S.session = null; logAct('Permissions for this chat were revoked'); S.toast('Permissions for this chat were revoked'); }
  var termsAccepted = false;
  var termsChecked = false;
  var termsAt = '';
  function ensureOverlayStyles() {
    if ($('ai-extra-style')) return;
    var st = document.createElement('style');
    st.id = 'ai-extra-style';
    st.textContent =
      '.ai-ov-mask{position:fixed;inset:0;z-index:9999;background:rgba(20,18,14,.58);display:flex;align-items:center;justify-content:center;padding:12px;box-sizing:border-box;backdrop-filter:blur(3px)}' +
      '.ai-ov-card{width:100%;max-width:460px;max-height:92vh;overflow:auto;background:var(--card,#fff);color:var(--fg,#29261e);border:1px solid var(--line,#e6e2d6);border-radius:16px;box-shadow:0 20px 50px rgba(0,0,0,.32);padding:16px 18px;font-family:"Segoe UI",system-ui,sans-serif;line-height:1.45}' +
      '.ai-ov-card h3{margin:0 0 6px;font-size:16px;font-weight:700}' +
      '.ai-ov-card p,.ai-ov-card li{font-size:12.5px;color:var(--fg,#29261e);margin:6px 0}' +
      '.ai-ov-card ul{margin:4px 0 8px 18px;padding:0}' +
      '.ai-ov-mut{font-size:11.5px;color:var(--mut,#6f6b60)}' +
      '.ai-ov-sec{background:var(--hover,#f4f2ec);border:1px solid var(--line,#e6e2d6);border-radius:10px;padding:8px 10px;margin:7px 0}' +
      '.ai-ov-sec b{display:block;font-size:12.5px;margin-bottom:2px}' +
      '.ai-ov-terms{max-height:46vh;overflow:auto;background:var(--hover,#faf9f5);border:1px solid var(--line,#e6e2d6);border-radius:10px;padding:10px 12px;margin:10px 0;font-size:12px;line-height:1.5}' +
      '.ai-ov-btns{display:flex;gap:8px;justify-content:flex-end;margin-top:12px}' +
      '.ai-ov-btn{padding:8px 14px;border-radius:10px;border:1px solid var(--line,#d9d4c5);background:var(--card,#fff);color:var(--fg,#29261e);font:600 12.5px "Segoe UI",system-ui,sans-serif;cursor:pointer}' +
      '.ai-ov-btn.pri{background:var(--acc,#c96442);border-color:var(--acc,#c96442);color:#fff}' +
      '.ai-ov-btn:hover{filter:brightness(.96)}' +
      '.ai-ov-warn{background:#fff3e0;color:#8a4300;border:1px solid #f0c28b;border-radius:9px;padding:8px 10px;font-size:12px;margin-top:8px}';
    document.head.appendChild(st);
  }
  function showGuide16GB() {
    ensureOverlayStyles();
    var old = $('ai-guide-ov'); if (old) old.remove();
    var ov = document.createElement('div');
    ov.id = 'ai-guide-ov';
    ov.className = 'ai-ov-mask';
    ov.innerHTML =
      '<div class="ai-ov-card" role="dialog" aria-label="Best AI models for 16 GB RAM">' +
      '<h3>Best AI Models for 16 GB RAM</h3>' +
      '<p class="ai-ov-mut">Recommended local models for each mode from Chat to Do Live on a 16 GB RAM computer:</p>' +
      '<div class="ai-ov-sec"><b>Chat (Everyday Q&amp;A, writing, summaries)</b><p><b>Qwen3.5-9B (Q4_K_M)</b> for strongest answers, or <b>Gemma 4 E4B (Q4_K_M)</b> for faster replies with lighter memory use.</p></div>' +
      '<div class="ai-ov-sec"><b>Agent (File creation, scripts, download cards, tools)</b><p><b>Qwen2.5-Coder 7B Instruct (Q4_K_M)</b> is the most reliable choice for creating files and calling tools cleanly. <b>Qwen3.5-9B-Coder (Q4_K_M)</b> is a strong upgrade for larger code tasks.</p></div>' +
      '<div class="ai-ov-sec"><b>Think (Reasoning, math, step-by-step analysis)</b><p><b>Qwen3.5-9B (Q4_K_M)</b> gives balanced deep reasoning. <b>DeepSeek-R1-Distill-Qwen-1.5B (Q8_0)</b> is very fast for quick reasoning checks.</p></div>' +
      '<div class="ai-ov-sec"><b>Special (Multi-step planning &amp; complex coding)</b><p><b>Qwen2.5-Coder 7B Instruct (Q4_K_M)</b> for reliable speed, or <b>Gemma 4 12B (Q4_K_M)</b> when you close heavy background apps and want maximum quality.</p></div>' +
      '<div class="ai-ov-sec"><b>Do Live (Driving real websites &amp; visual clicking)</b><p><b>Qwen2.5-Coder 7B Instruct (Q4_K_M)</b> handles DOM clicks, typing, and web navigation best. For visual screenshots and canvas/popup targets, use <b>Qwen3-VL 4B (Q4_K_M)</b>, <b>SmolVLM2 2.2B</b>, or <b>UI-TARS 2B</b> (with matching mmproj file).</p></div>' +
      '<p class="ai-ov-mut">Tip: 4B to 9B quantized (Q4_K_M) models run smoothly on 16 GB RAM with plenty of headroom for browser tabs. Keep 12B models for focused tasks with fewer open apps.</p>' +
      '<div class="ai-ov-btns"><button type="button" class="ai-ov-btn pri" id="ai-guide-cls">Close</button></div>' +
      '</div>';
    document.body.appendChild(ov);
    ov.onclick = function (e) { if (e.target === ov) ov.remove(); };
    $('ai-guide-cls').onclick = function () { ov.remove(); };
  }
  function setPanelLocked(locked) {
    var inp = $('aiq'), send = $('aisend');
    if (inp) inp.disabled = !!locked;
    if (send) send.disabled = !!locked;
  }
  function showTermsGate(readOnly) {
    ensureOverlayStyles();
    var old = $('ai-terms-ov'); if (old) old.remove();
    var ov = document.createElement('div');
    ov.id = 'ai-terms-ov';
    ov.className = 'ai-ov-mask';
    var statusLine = readOnly && termsAccepted
      ? '<p class="ai-ov-mut">Status: Accepted permanently' + (termsAt && /^\d+$/.test(String(termsAt)) ? ' on ' + esc(new Date(Number(termsAt) * 1000).toLocaleString()) : '') + '. This acceptance remains stored until SPS Browser is uninstalled.</p>'
      : '<p class="ai-ov-mut">Please read and accept these terms once to unlock SPS AI. If you decline, SPS AI stays locked until you reopen the panel and accept.</p>';
    var btns = readOnly && termsAccepted
      ? '<div class="ai-ov-btns"><button type="button" class="ai-ov-btn pri" id="ai-terms-cls">Close</button></div>'
      : '<div class="ai-ov-btns"><button type="button" class="ai-ov-btn" id="ai-terms-no">Decline</button><button type="button" class="ai-ov-btn pri" id="ai-terms-yes">Accept &amp; Continue</button></div>';
    ov.innerHTML =
      '<div class="ai-ov-card" role="dialog" aria-modal="true" aria-label="SPS AI License Terms and Conditions">' +
      '<h3>SPS AI License Terms &amp; Conditions</h3>' +
      statusLine +
      '<div class="ai-ov-terms">' +
      '<p><b>1. Local AI Processing &amp; Models</b><br>SPS AI runs local models on your device. Third-party open-weight models you download are governed by their respective licenses (such as Apache 2.0, MIT, Gemma, or Qwen model licenses). You are responsible for reviewing and complying with the license of any model you use.</p>' +
      '<p><b>2. User Responsibility &amp; Accuracy</b><br>AI outputs can be incomplete, inaccurate, or unsuitable for critical tasks. Do not rely on SPS AI as professional legal, medical, financial, or safety advice. Always review generated code, commands, and web actions before relying on them.</p>' +
      '<p><b>3. File &amp; Browser Safety</b><br>SPS AI is restricted from deleting files on your computer and delivers generated files through download cards. When using Agent or Do Live modes on websites, you remain responsible for the actions performed in your browser session.</p>' +
      '<p><b>4. Acceptable Use</b><br>You agree not to use SPS AI for illegal activity, malware creation, unauthorized access, harassment, or harm to others or their systems.</p>' +
      '<p><b>5. Permanent One-Time Acceptance</b><br>Once you click Accept, your acceptance is permanently recorded in your SPS Browser profile and cannot be erased or revoked from the AI panel, chat history, or browsing data cleanup. It remains recorded until SPS Browser and its user data are completely uninstalled. You can re-read these terms anytime from the 3-dot menu.</p>' +
      '<p><b>6. Warranty Disclaimer</b><br>SPS AI is provided "as is" without warranties of any kind. To the maximum extent permitted by law, SPS Browser and its developers are not liable for any loss or damage resulting from the use of AI features or downloaded models.</p>' +
      '</div>' +
      '<div id="ai-terms-msg"></div>' +
      btns +
      '</div>';
    document.body.appendChild(ov);
    if (readOnly && termsAccepted) {
      ov.onclick = function (e) { if (e.target === ov) ov.remove(); };
      $('ai-terms-cls').onclick = function () { ov.remove(); };
      return;
    }
    setPanelLocked(true);
    $('ai-terms-yes').onclick = function () {
      var btn = $('ai-terms-yes'); btn.disabled = true; btn.textContent = 'Saving...';
      w.sps.send('aiTerms', { op: 'accept' }).then(function (r) {
        if (r && r.accepted) {
          termsAccepted = true; termsChecked = true; termsAt = r.at || '';
          setPanelLocked(false);
          ov.remove();
          S.toast('AI License Terms accepted');
        } else {
          btn.disabled = false; btn.textContent = 'Accept & Continue';
          var msg = $('ai-terms-msg');
          if (msg) msg.innerHTML = '<div class="ai-ov-warn">Could not save acceptance. Please try again.</div>';
        }
      }, function () {
        btn.disabled = false; btn.textContent = 'Accept & Continue';
        var msg = $('ai-terms-msg');
        if (msg) msg.innerHTML = '<div class="ai-ov-warn">Could not save acceptance. Please try again.</div>';
      });
    };
    $('ai-terms-no').onclick = function () {
      termsAccepted = false; termsChecked = true;
      setPanelLocked(true);
      var msg = $('ai-terms-msg');
      if (msg) msg.innerHTML = '<div class="ai-ov-warn">You declined the AI License Terms &amp; Conditions. SPS AI is locked and cannot be used until you accept. Close and reopen the AI panel anytime to review again.</div>';
    };
  }
  function checkTerms() {
    if (!w.sps || !w.sps.send) return;
    w.sps.send('aiTerms', { op: 'status' }).then(function (r) {
      termsChecked = true;
      termsAccepted = !!(r && r.accepted);
      termsAt = (r && r.at) || '';
      if (!termsAccepted) showTermsGate(false);
      else setPanelLocked(false);
    }, function () {
      termsChecked = true;
      if (!termsAccepted) showTermsGate(false);
    });
  }
  function showMenu() {
    var M = [['✚ New chat', newChat], ['☰ Chat history', function () { state.view = 'history'; applyView(); }], ['⤓ Export this chat', function () { exportChat(); }], null,
      ['⬇ Download a model', function () { state.view = 'models'; applyView(); }], ['📘 16 GB RAM AI Guide', showGuide16GB], ['⚙ AI settings', function () { state.view = 'settings'; applyView(); }], ['📜 Activity log', function () { state.view = 'activity'; applyView(); }], ['🧠 Memory', function () { state.view = 'memory'; applyView(); }], ['📄 License & Terms', function () { showTermsGate(true); }], ['🔒 Revoke permissions', revoke], null,
      ['📂 Models folder', function () { w.sps.send('aiOpenModelsFolder').then(function (r) { S.toast(r && r.path ? 'Opened ' + r.path : 'Could not open the folder'); }); }]];
    var m = $('aimenu'); if (m.style.display !== 'none') { m.style.display = 'none'; return; }
    m.innerHTML = M.map(function (x, i) { return x ? '<button class="aimi" data-i="' + i + '">' + esc(x[0]) + '</button>' : '<hr>'; }).join(''); m.style.display = '';
    m.querySelectorAll('[data-i]').forEach(function (b) { b.onclick = function () { m.style.display = 'none'; M[+b.dataset.i][1](); }; });
  }
  var drawT = 0;
  function draw() { if (drawT) return; drawT = setTimeout(function () { drawT = 0; drawNow(); }, 30); }   /* many small updates while the answer streams: drawn at most every 30 ms */
  function drawNow() {
    var c = $('aichat'); if (!c) return;
    if (!state.msgs.length) {
      c.innerHTML = '<div class="aigreet"><img class="aispark" src="assets/logo_64.png" alt="" width="44" height="44"><div class="aihi">How can I help you today?</div><div class="mut">Private local AI on this computer.</div>' +
        '<div class="aiqchips">' +
        ['Summarize this page', 'Key takeaways from this page', 'Search the web for latest news', 'Write a short note'].map(function (q) {
          return '<button type="button" class="aiqchip" data-q="' + esc(q) + '">' + esc(q) + '</button>';
        }).join('') + '</div></div>';
      c.querySelectorAll('[data-q]').forEach(function (b) { b.onclick = function () { if (!state.busy) ask(b.dataset.q); }; });
      return;
    }
    c.innerHTML = state.msgs.map(function (m, i) {
      if (m.role === 'user') return '<div class="msg u">' + esc(m.text) + '</div>';
      var h = '<div class="msg a">';
      var agIcon = function (kind) {
        if (kind === 'pc') return '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="3" width="20" height="14" rx="2"/><path d="M8 21h8M12 17v4"/></svg>';
        if (kind === 'wrench') return '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.77-3.77a6 6 0 0 1-7.94 7.94l-6.91 6.91a2.12 2.12 0 0 1-3-3l6.91-6.91a6 6 0 0 1 7.94-7.94l-3.76 3.76z"/></svg>';
        if (kind === 'ok') return '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="9"/><path d="M8.5 12.5l2.3 2.3 4.7-4.8"/></svg>';
        if (kind === 'bad') return '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="#c62828" stroke-width="1.9" stroke-linecap="round"><circle cx="12" cy="12" r="9"/><path d="M15 9l-6 6M9 9l6 6"/></svg>';
        return '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 3v12m0 0l-4-4m4 4l4-4M4 17v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2"/></svg>';
      };
      if (m.taskPlan && m.taskPlan.tasks && m.taskPlan.tasks.length) {
        var tpDone = m.taskPlan.tasks.filter(function (x) { return x.done; }).length;
        h += '<div class="ag-tasks"><div class="ag-tasks-hd"><span>' + agIcon(m.taskPlan.deleted ? 'ok' : 'wrench') + '</span><b>Task plan</b><span class="ag-tasks-cnt">' + tpDone + '/' + m.taskPlan.tasks.length + (m.taskPlan.deleted ? ' · temp file deleted' : ' · ' + esc(m.taskPlan.file || '_sps_tasks.tmp.md')) + '</span></div>';
        m.taskPlan.tasks.forEach(function (tk, ti) {
          var cls = tk.done ? 'done' : (tk.status === 'running' ? 'run' : '');
          h += '<div class="ag-task ' + cls + '"><span class="ag-chk">' + (tk.done ? '✓' : (tk.status === 'running' ? '•' : '')) + '</span><span>' + (ti + 1) + '. ' + esc(tk.text) + '</span></div>';
        });
        h += '</div>';
      }
      var showThink = m.think && (m.mode === 'think' || (!m.mode && state.mode === 'think'));
      var hasWork = (m.steps && m.steps.length) || showThink;
      if (hasWork) {
        var errN = (m.steps || []).filter(function (x) { return x.status === 'error' || x.status === 'denied' || x.status === 'blocked'; }).length;
        var elapsed = m.t0 ? (((m.t1 || Date.now()) - m.t0) / 1000).toFixed(1) + 's' : '';
        var hdText = m.live
          ? (m.phase ? esc(m.phase) : 'Working…')
          : (errN ? 'Finished with ' + errN + ' issue' + (errN === 1 ? '' : 's') : ((m.steps && m.steps.length) ? 'Completed ' + m.steps.length + ' step' + (m.steps.length === 1 ? '' : 's') + (elapsed ? ' · ' + elapsed : '') : 'Thought through the request'));
        h += '<details class="ag-run"' + (m.live ? ' open' : '') + '><summary class="ag-sum"><span>' + hdText + '</span><span class="ag-chev">▾</span></summary><div class="ag-body">';
        if (showThink) h += '<div class="aith ag-think">' + esc(m.think) + '</div>';
        (m.steps || []).forEach(function (s) {
          var st = s.status || 'running';
          var isPc = /search|fetch|page|url|tab|bookmark|find|scroll|click|fill/i.test(s.name || '');
          var ic = st === 'running' ? '<span class="ai-ic spin"></span>' : (st === 'error' || st === 'denied' || st === 'blocked') ? agIcon('bad') : agIcon(isPc ? 'pc' : 'wrench');
          var lbl = String(s.label || s.name || 'Step');
          var _stepImg = (s.image && /^data:image\//i.test(String(s.image))) ? '<img class="ag-step-img" src="' + esc(s.image) + '" alt="AI screen capture" style="max-width:100%;max-height:220px;border-radius:8px;margin:6px 0;border:1px solid #d9d5c9;display:block">' : '';
          h += '<details class="ag-step ' + esc(st) + '"' + (_stepImg ? ' open' : '') + '><summary>' + ic + '<span class="ag-st-txt">' + esc(lbl) + '</span>' + (s.args && s.args !== '{}' ? '<span class="ag-st-arg">' + esc(String(s.args).slice(0, 64)) + '</span>' : '') + '</summary>' + _stepImg + (s.text != null ? '<pre class="ai-tl-pre">' + esc(s.text) + '</pre>' : '') + '</details>';
        });
        if (!m.live && m.steps && m.steps.length) {
          h += '<div class="ag-done">' + agIcon(errN ? 'bad' : 'ok') + '<span>' + (errN ? 'Completed with issues' : 'Complete') + '</span></div>';
        }
        h += '</div></details>';
      } else if (m.phase && m.live) {
        h += '<div class="aiph">' + esc(m.phase) + ' …</div>';
      }
      (m.images || []).forEach(function (im) { h += '<div class="aifile" style="display:block"><img alt="' + esc(im.prompt) + '" referrerpolicy="no-referrer" src="' + esc(im.url) + '" style="max-width:100%;border-radius:12px"></div>'; });
      (m.attNames || []).forEach(function (nm) {
        h += '<span class="ai-att-chip" style="margin:0 4px 4px 0">' + icon('file', 12) + '<b>' + esc(nm) + '</b></span>';
      });
      (m.files || []).forEach(function (f, fi) {
        var ext = (String(f.path || '').split('.').pop() || 'FILE').toUpperCase().slice(0, 6);
        h += '<div class="aifile ag-fcard"><span class="ag-fic">' + icon('file', 16) + '</span><span class="ag-fmeta"><b class="ag-fname">' + esc(f.path) + '</b><small>' + esc(ext) + ' · ' + fmtSize(f.bytes) + '</small></span><button type="button" class="ag-fdl" data-save="' + esc(f.path) + '" data-mi="' + i + '" data-fi="' + fi + '" title="Download file">' + agIcon('dl') + '</button></div>';
      });
      if (!m.live && m.role === 'assistant' && m.text) {
        extractDownloadables(m.text).forEach(function (df, di) {
          var de = (df.name.split('.').pop() || 'TXT').toUpperCase().slice(0, 6);
          h += '<div class="aifile ag-fcard"><span class="ag-fic">' + icon('file', 16) + '</span><span class="ag-fmeta"><b class="ag-fname">' + esc(df.name) + '</b><small>' + esc(de) + ' · ' + fmtSize(df.bytes) + '</small></span><button type="button" class="ag-fdl" data-dlgen="' + i + ':' + di + '" title="Download file">' + agIcon('dl') + '</button></div>';
        });
      }
      (m.askedHistory || []).forEach(function (qa) {
        h += '<div class="ai-qdone"><b>' + esc(qa.question) + '</b><div>' + esc(qa.skipped ? 'Skipped' : qa.answer) + '</div></div>';
      });
      if (m.questionCard) {
        var qc = m.questionCard, qcOpts = qc.options || [];
        h += '<div class="ai-qcard" data-qmi="' + i + '"><div class="ai-qtitle">' + esc(qc.question) + '</div>'
          + (qc.multi ? '<div class="ai-qsub">Select one or more options</div>' : '')
          + '<div class="ai-qopts">' + qcOpts.map(function (op, oi) {
            return '<button type="button" class="ai-qopt" data-qoi="' + oi + '" aria-pressed="false">' + (qc.multi ? '<span class="ai-qbox"></span>' : '') + '<span>' + esc(op) + '</span></button>';
          }).join('') + '</div>'
          + (qc.allowOther !== false ? '<input type="text" class="ai-qother" placeholder="Other (type your own answer)…" maxlength="400">' : '')
          + '<div class="ai-qacts"><button type="button" class="ghost ai-qskip">Skip</button><button type="button" class="primary ai-qsubm" disabled>Submit</button></div></div>';
      }
      if (m.ask) h += '<div class="aiask"><b>' + esc(m.ask.tool) + '</b> — ' + esc(m.ask.why) + '<pre>' + esc(JSON.stringify(m.ask.args)) + '</pre><button class="primary" data-ans="1">Allow</button> <button class="ghost" data-ans="0">Deny</button></div>';
      if (m.error) h += '<div class="aierr">' + esc(m.error) + '</div>';
      if (m.text) {
        var txtBody = String(m.text || '');
        var ansMatch = !m.live && txtBody.length > 90 ? /(?:^|\n)(?:\*\*)?(?:Answer|Key answer|Main answer|Summary):?(?:\*\*)?\s*([^\n]+(?:\n(?![#\-*\d]).+){0,2})/i.exec(txtBody) : null;
        if (ansMatch && ansMatch[1] && ansMatch[1].trim().length > 6) {
          h += '<div class="ai-highlight"><b>Answer</b><div>' + md(ansMatch[1].trim()) + '</div></div>';
        }
        h += '<div class="aitxt">' + md(txtBody) + (m.live ? '<span class="aicursor"></span>' : '') + '</div>';
      } else if (m.live && !m.error) {
        h += '<div class="aidots sps-orb" aria-label="SPS AI thinking"><span class="orb-ring"></span><span class="orb-ring r2"></span><span class="orb-core"></span><span class="orb-lbl">SPS AI</span></div>';
      }
      if (!m.live && (m.text || m.error)) {
        h += '<div class="aiacts">' + (m.text ? '<button type="button" class="aiact" data-cp="' + i + '" title="Copy answer">Copy</button>' : '') +
          (i === state.msgs.length - 1 ? '<button type="button" class="aiact" data-retry="' + i + '" title="Try again">Retry</button>' : '') + '</div>';
      }
      h += '</div>';
      return h;
    }).join('');
    c.querySelectorAll('[data-save]').forEach(function (b) {
      b.onclick = function () {
        var mm = state.msgs[+b.dataset.mi], ff = (mm && mm.files && mm.files[+b.dataset.fi]) || null;
        var _expPath = b.dataset.save;
        w.sps.send('aiSandbox', { op: 'export', path: _expPath }).then(function (r) {
          if (r && !r.error && _expPath) { try { w.sps.send('aiSandbox', { op: 'delete', path: _expPath }); } catch (_eAe) {} }
          if (r && !r.error) { S.toast('Saved ' + b.dataset.save + ' to Downloads'); return; }
          if (ff && ff.content != null) { triggerBlobDownload(ff.path, ff.content); return; }
          S.toast((r && r.error) || 'Could not save file');
        }).catch(function () {
          if (ff && ff.content != null) { triggerBlobDownload(ff.path, ff.content); return; }
          S.toast('Could not save file');
        });
      };
    });
    c.querySelectorAll('[data-dlgen]').forEach(function (b) { b.onclick = function () { var ps = b.dataset.dlgen.split(':'), mm = state.msgs[+ps[0]], list = mm ? extractDownloadables(mm.text) : [], df = list[+ps[1]]; if (df) triggerBlobDownload(df.name, df.content); }; });
    syncBusyUi();
    c.querySelectorAll('[data-open]').forEach(function (a) { a.onclick = function (e) { e.preventDefault(); w.sps.send('openUrl', { url: a.dataset.open }); }; });
    c.querySelectorAll('[data-ans]').forEach(function (b) { b.onclick = function () { var f = state.askRes; state.askRes = null; var m = state.msgs[state.msgs.length - 1]; m.ask = null; draw(); if (f) f(b.dataset.ans === '1'); }; });
    c.querySelectorAll('.ai-qcard').forEach(function (card) {
      var mi = +card.dataset.qmi, mm = state.msgs[mi];
      if (!mm || !mm.questionCard) return;
      var qc = mm.questionCard, picked = {}, otherIn = card.querySelector('.ai-qother'), submitBtn = card.querySelector('.ai-qsubm'), skipBtn = card.querySelector('.ai-qskip');
      var syncSub = function () {
        var hasPick = Object.keys(picked).some(function (k) { return picked[k]; });
        var hasOther = otherIn && otherIn.value.trim().length > 0;
        if (submitBtn) submitBtn.disabled = !(hasPick || hasOther);
      };
      card.querySelectorAll('.ai-qopt').forEach(function (ob) {
        ob.onclick = function () {
          var oi = +ob.dataset.qoi;
          if (qc.multi) {
            picked[oi] = !picked[oi];
            ob.classList.toggle('on', !!picked[oi]);
            ob.setAttribute('aria-pressed', picked[oi] ? 'true' : 'false');
          } else {
            picked = {}; picked[oi] = true;
            card.querySelectorAll('.ai-qopt').forEach(function (x) { x.classList.remove('on'); x.setAttribute('aria-pressed', 'false'); });
            ob.classList.add('on'); ob.setAttribute('aria-pressed', 'true');
          }
          syncSub();
        };
      });
      if (otherIn) {
        otherIn.oninput = syncSub;
        otherIn.onkeydown = function (e) { if (e.key === 'Enter' && submitBtn && !submitBtn.disabled) submitBtn.click(); };
      }
      var finish = function (res) {
        var fn = state.askUserRes; state.askUserRes = null;
        mm.askedHistory = (mm.askedHistory || []).concat([{ question: qc.question, skipped: !!res.skipped, answer: res.skipped ? '' : res.choices.concat(res.other ? [res.other] : []).join(', ') }]);
        mm.questionCard = null;
        draw();
        if (fn) fn(res);
      };
      if (skipBtn) skipBtn.onclick = function () { finish({ skipped: true, choices: [], other: '' }); };
      if (submitBtn) submitBtn.onclick = function () {
        var ch = (qc.options || []).filter(function (_, idx) { return !!picked[idx]; });
        var ot = otherIn ? otherIn.value.trim() : '';
        finish({ skipped: false, choices: ch, other: ot });
      };
    });
    c.querySelectorAll('[data-cp]').forEach(function (b) { b.onclick = function () { var m = state.msgs[+b.dataset.cp]; if (m && m.text && navigator.clipboard) { navigator.clipboard.writeText(m.text); S.toast('Copied'); } }; });
    c.querySelectorAll('[data-retry]').forEach(function (b) { b.onclick = function () { if (state.busy) return; var idx = +b.dataset.retry, u = ''; for (var j = idx - 1; j >= 0; j--) if (state.msgs[j].role === 'user') { u = state.msgs[j].text; break; } if (!u) return; state.msgs.splice(idx - 1, 2); ask(u); }; });
    var mn = $('main'); if (mn) mn.scrollTop = mn.scrollHeight;
  }
  /* the switches under the chat box */
  function drawChips() {
    var b = $('aichips'); if (!b) return;
    var off = opts.off || [];
    var C = [['page', '📄', 'This page', 'Let the AI read the page you are looking at (stays on this computer)', state.usePage], ['web', '🌐', 'Web search', 'Let the AI search the web and read public pages', off.indexOf('web') < 0],
      ['memory', '🧠', 'Memory', 'Let the AI remember and recall facts about you', off.indexOf('memory') < 0], ['files', '🗂', 'Files', 'Let the AI use its private files folder (Agent mode)', off.indexOf('files') < 0],
      ['act', '🖱', 'Browser actions', 'Let the AI scroll, click, list tabs and open pages (it asks before it clicks or types)', off.indexOf('act') < 0],
      ['full', opts.fullAccess ? '⚡' : '🛡', opts.fullAccess ? 'Full access' : 'Manual allow', opts.fullAccess ? 'Full access ON: auto-allows safe browser/file actions without asking (shell, bad URLs, banking & secret fields stay blocked)' : 'Manual allow ON: asks Allow/Deny before clicks, typing, or writes (click to switch to Full access)', !!opts.fullAccess]];
    b.innerHTML = C.map(function (c) { return '<button type="button" class="aichip' + (c[4] ? ' on' : '') + '" data-c="' + c[0] + '" title="' + esc(c[3]) + '" aria-pressed="' + !!c[4] + '"><span>' + c[1] + '</span>' + c[2] + '</button>'; }).join('');
    b.querySelectorAll('[data-c]').forEach(function (x) { x.onclick = function () {
      var k = x.dataset.c;
      if (k === 'page') state.usePage = !state.usePage;
      else if (k === 'full') { opts.fullAccess = !opts.fullAccess; saveOpts(); logAct(opts.fullAccess ? 'Switched to Full access (auto-allow safe AI tools)' : 'Switched to Manual allow (ask before actions)'); }
      else { var o = (opts.off || []).slice(), i = o.indexOf(k); if (i >= 0) o.splice(i, 1); else o.push(k); opts.off = o; saveOpts(); S.session = null; }
      drawChips(); }; });
  }
  /* what the browser found out about this computer and chose for it */
  function showAutoBox() {
    var b = $('aiautobox'); if (!b) return;
    w.sps.send('aiAuto', { mode: state.mode }).then(function (p) {
      if (!p || p.error) { b.textContent = ''; return; }
      state.plan = p;
      var gb = function (mb) { return (mb / 1024).toFixed(mb >= 10240 ? 0 : 1) + ' GB'; };
      b.innerHTML = 'This computer: <b>' + gb(p.ramMb) + ' RAM</b> (' + gb(p.availMb) + ' free), <b>' + p.cores + ' processor threads</b>. ' +
        (opts.auto ? 'Chosen for it: <b>' + esc(p.model.replace(/\.gguf$/, '')) + '</b>, context <b>' + p.ctx + '</b>, <b>' + p.threads + '</b> threads' + (p.use && p.use !== p.model ? ' (using the installed <b>' + esc(p.use.replace(/\.gguf$/, '')) + '</b>)' : '') + '.' : 'Automatic setup is off: your own values below are used.') +
        (p.pressure ? ' <br>The memory guard stopped the AI once because the computer was short of memory, so a smaller setup is used.' : '') + (p.low ? ' <br>This computer is short on memory: only the smallest model fits.' : '');
    }).catch(function () { b.textContent = ''; });
  }
  /* automatic mode: choose the model and sizes for this computer, and fetch the model once if none is installed */
  function autoPrepare(m) {
    if (!opts.auto) return Promise.resolve();
    return w.sps.send('aiModels').then(function (i) { if (i) state.info = i; return installEngine(m); }).then(function () { return w.sps.send('aiAuto', { mode: state.mode }); }).then(function (p) {
      if (!p || p.error || !p.model || !state.info.binary) return;   /* no local engine: whatever server is chosen is used */
      state.plan = p;
      // Respect the model the user explicitly picked in the dropdown (or 'Use' button) as long as it is still installed (or External 'X').
      var curSel = String(state.sel || ($('aimodel') && $('aimodel').value) || '');
      var curInstalled = curSel === 'X' || (curSel.indexOf('L:') === 0 && (state.info.found || []).some(function (f) { return 'L:' + f.file === curSel; }));
      if (!opts.auto && state.userPicked && curInstalled) { state.sel = curSel; drawHead(); return; }
      if (p.use) { state.sel = 'L:' + p.use; drawHead(); return; }
      return dlg('SPS AI needs a model to run on this computer. The best one for it is "' + p.model.replace(/\.gguf$/, '') + '" (uses about ' + fmtMB(p.modelMb * 1048576) + ' of memory). Download it now? It is fetched once from Hugging Face.').then(function (yes) {
        if (!yes) throw new Error('No model yet. Say yes to the download when you are ready, or put a .gguf file in the models folder.');
        return w.sps.send('aiDownload', { file: p.model }).then(function (r) {
          if (r && r.error) throw new Error(r.error);
          return new Promise(function (ok, bad) {
            (function poll() {
              w.sps.send('aiModels').then(function (i) {
                state.info = i; var d = i.download || {};
                if (d.active) { m.phase = 'Downloading the model… ' + (d.total > 0 ? Math.round(d.got * 100 / d.total) + '%' : fmtMB(d.got)); draw(); setTimeout(poll, 1000); }
                else if (d.error) bad(new Error('Model download failed: ' + d.error));
                else { state.sel = 'L:' + p.model; drawHead(); logAct('Model downloaded: ' + p.model); ok(); }
              });
            })();
          });
        });
      });
    });
  }
  var acceptedLicenses = {};
  try { w.sps.send('storeGet', { key: 'ai_licenses' }).then(function (v) { if (v && typeof v === 'object') acceptedLicenses = v; }).catch(function () {}); } catch (eLic) {}
  function acceptLicense(id) {
    acceptedLicenses[id] = Date.now();
    store('ai_licenses', acceptedLicenses);
  }
  function isLicenseAccepted(id) { return !!acceptedLicenses[id]; }
  var instTimer = null;
  var oomTimer = null;
  function startOomWatch() {
    if (oomTimer) return;
    oomTimer = setInterval(function () {
      if (!state.info || !state.info.server || !state.info.server.running) { clearInterval(oomTimer); oomTimer = null; return; }
      w.sps.send('aiModels').then(function (i) {
        if (!i) return;
        state.info = i;
        if (i.oomStopped && i.oomMessage) {
          S.toast(i.oomMessage);
          logAct('OOM Watchdog: ' + i.oomMessage);
          clearInterval(oomTimer); oomTimer = null;
          drawHead(); if (state.view === 'models') drawPane();
        }
      }).catch(function () {});
    }, 2500);
  }
  function pollInst() {
    clearTimeout(instTimer);
    instTimer = setTimeout(function () {
      w.sps.send('aiModels').then(function (i) {
        if (!i) return;
        state.info = i;
        var inst = i.install || {};
        if (i.binary) {
          S.toast('llama.cpp installed and ready!');
          logAct('AI engine (llama.cpp) installed');
          drawHead(); if (state.view === 'models' || state.view === 'settings') drawPane();
          return;
        }
        if (inst.active) {
          drawHead(); if (state.view === 'models' || state.view === 'settings') drawPane();
          pollInst();
        } else {
          if (inst.error) S.toast('Install failed: ' + inst.error);
          drawHead(); if (state.view === 'models' || state.view === 'settings') drawPane();
        }
      }).catch(function () {});
    }, 1200);
  }
  function startEngineInstall(force) {
    var go = function () {
      return w.sps.send('aiInstallEngine', { force: !!force }).then(function (r) {
        if (r && r.error) { S.toast(r.error); throw new Error(r.error); }
        if (r && r.already) { refreshInfo(); return r; }
        S.toast(force ? 'Updating llama.cpp…' : 'Installing llama.cpp…');
        logAct(force ? 'Started updating llama.cpp' : 'Started installing llama.cpp');
        refreshInfo(pollInst);
        return r;
      });
    };
    if (!force) return go();
    return dlg('Update llama-server to the latest official llama.cpp release for your OS (Windows / Linux / macOS)? Any running local model will stop briefly during the update.').then(function (yes) {
      if (!yes) return { cancelled: true };
      return go();
    });
  }
  /* this copy has no AI engine: offer to fetch it (official llama.cpp build from GitHub), then go on */
  function installEngine(m) {
    if (state.info && state.info.binary) return Promise.resolve();
    var inst0 = (state.info && state.info.install) || {};
    var p = inst0.active ? Promise.resolve({ ok: true }) : dlg('The AI engine (llama.cpp / llama-server) is not installed yet. Download and install the official build now (about 30-60 MB)?').then(function (yes) {
      if (!yes) throw new Error('The AI engine is needed to run a model here. You can also choose "Other server" (Ollama / LM Studio).');
      return w.sps.send('aiInstallEngine').then(function (r) { if (r && r.error) throw new Error(r.error); return r; });
    });
    return p.then(function () {
      var t0 = Date.now();
      return new Promise(function (ok, bad) {
        (function poll() {
          w.sps.send('aiModels').then(function (i) {
            state.info = i || state.info;
            var inst = (i && i.install) || {};
            if (i && i.binary) {
              m.phase = 'llama.cpp installed!';
              logAct('AI engine (llama.cpp) installed');
              drawHead(); draw(); ok(); return;
            }
            if (!inst.active && (inst.error || Date.now() - t0 > 15000)) {
              w.sps.send('aiLog', { which: 'install' }).then(function (l) {
                bad(new Error('llama.cpp install failed: ' + (inst.error || (l && l.text) || 'check internet connection')));
              });
              return;
            }
            if (Date.now() - t0 > 600000) { bad(new Error('llama.cpp installation timed out.')); return; }
            m.phase = inst.log ? 'Installing llama.cpp: ' + inst.log : 'Installing llama.cpp…';
            draw(); setTimeout(poll, 1200);
          }).catch(function (e) { bad(e); });
        })();
      });
    });
  }
  function isAuto() { return !!opts.auto; }
  function eff() { return opts.auto && state.plan ? { ctx: state.plan.ctx, threads: state.plan.threads } : { ctx: opts.ctx, threads: opts.threads }; }
  function drawHead() {
    var i = state.info, mi = SPSAI.MODE_INFO;
    $('aimodes').innerHTML = SPSAI.MODES.map(function (m) { return '<button class="aimode' + (m === state.mode ? ' on' : '') + '" data-m="' + m + '" title="' + esc(mi[m].desc) + '">' + icon(mi[m].icon, 15) + mi[m].label + '</button>'; }).join('');
    $('aimodes').querySelectorAll('[data-m]').forEach(function (b) { b.onclick = function () { var prevMode = state.mode; state.mode = b.dataset.m; if (prevMode !== state.mode) { state.userPicked = false; } if (state.mode !== 'do_live') { if (prevMode === 'do_live' || isVl37(String(state.sel || '').replace(/^L:/, ''))) state.sel = ''; if (w.sps) { try { w.sps.send('aiAuto', { mode: state.mode }).then(function (p) { if (p && !p.error && p.model && !state.userPicked) { state.plan = p; state.sel = 'L:' + p.model; } drawHead(); }); } catch (eA) {} } } drawHead(); saveChat(); }; });
    $('aidesc').textContent = mi[state.mode].desc;
    var isDoLive = (state.mode === 'do_live');
    var isVl37 = function (file) { var s = String(file || ''); return /(qwen2\.5-vl|qwen3-?vl|qwen3\.5-(?:4|9)b(?!.*coder)|glm-4\.6v|gemma-4-e4b|smolvlm|agentic-gui|llava|minicpm-v|ui-tars|vision|\bvl\b)/i.test(s) && !/mmproj/i.test(s); };
    var isDoLiveModel = function (file) { var s = String(file || ''); return !/mmproj/i.test(s) && (isVl37(s) || /(qwen2\.5-coder|qwen3\.5.*coder)/i.test(s)); };
    var optsHtml = '', want = state.sel;
    if (i) {
      var list = isDoLive ? i.found.filter(function (f) { return isDoLiveModel(f.file); }) : i.found;
      var has = function (v) { return (!isDoLive && v === 'X') || list.some(function (f) { return 'L:' + f.file === v; }); };
      if (!want || !has(want)) {
        if (isDoLive) {
          var c7dl = list.filter(function (f) { return /coder.*7b/i.test(f.file); })[0];
          var v3 = list.filter(function (f) { return /3B/i.test(f.file); })[0];
          want = c7dl ? 'L:' + c7dl.file : (v3 ? 'L:' + v3.file : (list.length ? 'L:' + list[0].file : ''));
        } else {
          var _pm = state.plan && state.plan.model && has('L:' + state.plan.model) ? 'L:' + state.plan.model : '';
          var _c7 = list.filter(function (f) { return /coder.*7b/i.test(f.file); })[0];
          want = _pm || (_c7 ? 'L:' + _c7.file : (i.server.running && i.server.file && !isVl37(i.server.file) ? 'L:' + i.server.file : (list.length ? 'L:' + list[0].file : 'X')));
        }
      }
      state.sel = want;
      list.forEach(function (f) { var sm = SPSAI.spsMetaFor ? SPSAI.spsMetaFor(f.file) : null; var nm = sm ? (sm.spsName + ' · ' + sm.role) : (f.file + ' (' + f.roles.join('/') + ')'); optsHtml += '<option value="L:' + esc(f.file) + '"' + (want === 'L:' + f.file ? ' selected' : '') + '>' + esc(nm) + '</option>'; });
      if (isDoLive && SPSAI.SPS_CATALOG && SPSAI.SPS_CATALOG.length) {
        var missingVis = SPSAI.SPS_CATALOG.filter(function (c) {
          return c && c.file && !/mmproj/i.test(c.file) && isVl37(c.file) && !list.some(function (f) { return f.file === c.file; });
        });
        if (missingVis.length) {
          optsHtml += '<optgroup label="More Vision models (download in Models)">';
          missingVis.forEach(function (c) { optsHtml += '<option value="" disabled>' + esc(c.spsName + ' · not downloaded') + '</option>'; });
          optsHtml += '</optgroup>';
        }
      }
      if (!isDoLive) optsHtml += '<option value="X"' + (want === 'X' ? ' selected' : '') + '>Other server: ' + esc(i.url) + (i.model ? ' · ' + esc(i.model) : '') + '</option>';
      else if (!list.length) optsHtml += '<option value="">No Do Live model installed (download Qwen3-VL 2B, SmolVLM2 2.2B, UI-TARS, Qwen2.5-VL, or Coder 7B)</option>';
    }
    $('aimodel').innerHTML = optsHtml;
    $('aimodel').disabled = isAuto();
    $('aimodel').title = isAuto() ? 'Automatic setup is ON — turn it off in Settings to pick a model manually' : (isDoLive ? 'Select Qwen2.5-Coder 7B (web search, DOM & tool tasks) or a Vision model (screenshots) for Do Live' : 'Select any installed local model for this mode');
    $('aimodel').parentNode.style.display = '';
    var note = '';
    var inst = (i && i.install) || {};
    if (i && !i.binary) {
      if (inst.active) note = '<b>Installing llama.cpp…</b> <span class="mut">' + esc(inst.log || 'Preparing download…') + '</span>';
      else note = '<b>llama.cpp engine not installed.</b> ' + (inst.error ? '<span style="color:#d33">' + esc(inst.error) + '</span> ' : '') +
        '<div style="margin-top:6px"><button class="primary" id="aiinstbtn">Install llama.cpp now</button></div>';
    } else if (isAuto() && i && i.binary) {
      var selFile = state.sel && state.sel.indexOf('L:') === 0 ? state.sel.slice(2) : '';
      var runFile = (i.server && i.server.running && i.server.file) ? i.server.file : '';
      var switching = !!(selFile && runFile && selFile !== runFile);
      note = state.plan && (state.plan.model || runFile || selFile) ? (switching ? 'Selected · <b>Will switch to ' + esc(selFile.replace(/\.gguf$/, '')) + '</b> on next message' : 'Ready · ' + (runFile ? '<b>Running ' + esc(String(runFile).replace(/\.gguf$/, '')) + '</b>' : 'Auto: ' + esc(String(selFile || state.plan.model || '').replace(/\.gguf$/, '')))) + (state.plan.ctx ? ' · ' + state.plan.ctx + ' ctx' : '') : '';
    } else if (i && !i.found.length) {
      note = 'llama.cpp is ready. Press <b>Download</b> above to get a model, or put a .gguf file in <code>' + esc(i.dirs[1]) + '</code>.';
    } else if ((state.mode === 'agent' || state.mode === 'special') && modelProfile(activeModelFile()).role === 'chat_only') {
      note = '<b>' + esc(activeModelFile().replace(/\.gguf$/i, '')) + '</b> is a low-parameter model for <b>normal Chat only</b>. Switch to <b>Qwen2.5-Coder 7B</b> (default) or <b>Qwen2.5-VL 3B Vision</b> (Do Live) or <b>Qwen2.5-Coder / Gemma</b> for Agent, Special &amp; Do Live (Phi-3-mini is normal Chat only; DeepSeek stays Think).';
    }
    $('ainote').innerHTML = note;
    $('ainote').style.display = note ? '' : 'none';
    var ib = $('aiinstbtn'); if (ib) ib.onclick = function () { startEngineInstall(); };
  }

  function ensureAiProgCss() {
    if (document.getElementById('sps-ai-prog-css')) return;
    var st = document.createElement('style');
    st.id = 'sps-ai-prog-css';
    st.textContent =
      '@keyframes spsAiProgSlide{0%{transform:translateX(-100%)}100%{transform:translateX(350%)}}' +
      '.sps-aidl-track{height:6px;background:rgba(128,128,128,.22);border-radius:99px;margin-top:6px;overflow:hidden;position:relative}' +
      '.sps-aidl-fill{height:100%;background:var(--acc,#1a73e8);border-radius:99px;transition:width .25s ease}' +
      '.sps-aidl-fill.indet{width:35%!important;animation:spsAiProgSlide 1.2s ease-in-out infinite;transition:none}';
    (document.head || document.documentElement).appendChild(st);
  }
  function dlPctOf(d) {
    if (!d || !d.active) return 0;
    if (d.total > 0) return Math.max(0, Math.min(100, d.percent >= 0 ? d.percent : Math.round(d.got * 100 / d.total)));
    return d.got > 0 ? -1 : 0;
  }
  function dlTextOf(d, pct) {
    if (d.total > 0) return '<b>' + pct + '%</b> · ' + fmtMB(d.got) + ' / ' + fmtMB(d.total);
    if (d.got > 0) return 'Downloading… · ' + fmtMB(d.got);
    return '<b>0%</b> · Starting…';
  }
  function updateDlInPlace(d) {
    var c = $('aitools'); if (!c || !d || !d.file) return false;
    var txtEl = null, barEl = null;
    var texts = c.querySelectorAll('[data-aidlpct]');
    for (var ti = 0; ti < texts.length; ti++) { if (texts[ti].getAttribute('data-aidlpct') === d.file) { txtEl = texts[ti]; break; } }
    var bars = c.querySelectorAll('[data-aidlbar]');
    for (var bi = 0; bi < bars.length; bi++) { if (bars[bi].getAttribute('data-aidlbar') === d.file) { barEl = bars[bi]; break; } }
    if (!txtEl || !barEl) return false;
    var pct = dlPctOf(d);
    txtEl.innerHTML = dlTextOf(d, pct);
    if (pct >= 0) {
      barEl.classList.remove('indet');
      barEl.style.width = Math.max(2, pct) + '%';
    } else {
      barEl.classList.add('indet');
      barEl.style.width = '35%';
    }
    return true;
  }
  function dlListOf(info) {
    if (!info) return [];
    if (Array.isArray(info.downloads) && info.downloads.length) return info.downloads;
    return (info.download && info.download.file) ? [info.download] : [];
  }
  function dlMapOf(info) {
    var map = {};
    dlListOf(info).forEach(function (x) { if (x && x.file) map[x.file] = x; });
    return map;
  }
  function anyDlActive(info) {
    return dlListOf(info).some(function (x) { return x && x.active; });
  }
  var seenActiveDls = {};
  function refreshInfo(cb) {
    w.sps.send('aiModels').then(function (i) {
      if (i) {
        state.info = i;
        if (anyDlActive(i)) pollDl();
      }
      drawHead();
      if (state.view === 'models') drawModels();
      if (cb) cb();
    }).catch(function () { if (cb) cb(); });
  }
  function pollDl() {
    clearTimeout(dlTimer);
    dlTimer = setTimeout(function () {
      w.sps.send('aiModels').then(function (i) {
        if (!i) { pollDl(); return; }
        state.info = i;
        var list = dlListOf(i), activeCount = 0, needRedraw = false;
        list.forEach(function (d) {
          if (!d || !d.file) return;
          if (d.active) {
            activeCount++;
            seenActiveDls[d.file] = true;
            if (state.view === 'models' && !updateDlInPlace(d)) needRedraw = true;
          } else if (seenActiveDls[d.file]) {
            delete seenActiveDls[d.file];
            needRedraw = true;
            if (d.done) { S.toast('Model downloaded: ' + d.file); state.sel = 'L:' + d.file; logAct('Model downloaded: ' + d.file); }
            else if (d.error && d.error !== 'cancelled') S.toast(d.error);
          }
        });
        if (activeCount > 0) {
          if (needRedraw) { drawHead(); if (state.view === 'models') drawModels(); }
          pollDl();
        } else {
          drawHead();
          if (state.view === 'models') drawModels();
        }
      }).catch(function () {
        if (anyDlActive(state.info)) pollDl();
      });
    }, 350);
  }
  function drawModels() {
    ensureAiProgCss();
    var i = state.info, c = $('aitools'); if (!c) return;
    if (!i) { c.innerHTML = '<div class="mut">Loading…</div>'; return; }
    var dMap = dlMapOf(i), inst = i.install || {};
    var engBox = '<div class="card" style="margin-bottom:8px"><div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap"><b style="flex:1">1. AI Engine (llama.cpp)</b>' +
      (inst.active ? '<span class="mut" style="font-size:12px">' + (i.binary ? 'Updating…' : 'Installing…') + '</span>' :
        (i.binary ? '<span style="color:#157f3b;font-weight:600;font-size:12px">Installed ✓</span><button class="ghost" id="aiengupd" type="button">Update llama-server</button>' :
          '<button class="primary" id="aimodinst" type="button">Install llama.cpp</button>')) +
      '</div>' +
      (i.binary && i.binaryPath ? '<div class="mut" style="margin-top:4px;font-size:11px;word-break:break-all"><code>' + esc(i.binaryPath) + '</code></div>' : '') +
      (inst.active ? '<div class="mut" style="margin-top:4px;font-size:12px">' + esc(inst.log || 'Downloading…') + '</div>' : '') +
      (inst.error && !inst.active ? '<div style="color:#d33;margin-top:4px;font-size:12px">' + esc(inst.error) + '</div>' : '') + '</div>';
    var ramTxt = (i.ramTotalMb > 0) ? (' · <b>RAM:</b> ' + (i.ramAvailMb / 1024).toFixed(1) + ' GB free / ' + (i.ramTotalMb / 1024).toFixed(1) + ' GB total (auto-stops AI below ' + ((i.oomFloorMb || 768) / 1024).toFixed(1) + ' GB free)') : '';
    var oomBanner = (i.oomStopped && i.oomMessage) ? ('<div class="card" style="margin-bottom:8px;border-color:#d33;color:#d33;font-size:12px"><b>OOM Watchdog:</b> ' + esc(i.oomMessage) + '</div>') : '';
    var safetyBox = oomBanner + '<div class="card" style="margin-bottom:8px;background:var(--acc-soft,var(--card));border-color:var(--line);color:var(--fg);font-size:12px">' +
      '<b>Safe Do Live &amp; OOM Memory Guard</b> — Models run locally with human confirmation for destructive actions, instant <b>Stop / Esc</b> emergency halt, and an automatic watchdog that stops only the AI server before your PC runs out of RAM (keeping your browser tabs safe).' + ramTxt + '</div>';
    var installedByFile = {};
    (i.catalog || []).forEach(function (m) { installedByFile[String(m.file || '').toLowerCase()] = !!m.installed; });
    (i.found || []).forEach(function (m) { installedByFile[String(m.file || '').toLowerCase()] = true; });
    var cards = (SPSAI.SPS_CATALOG || []).map(function (m) {
      var instOk = !!installedByFile[String(m.file || '').toLowerCase()];
      var md = dMap[m.file] || null;
      var busy = !!(md && md.active);
      var pct = busy ? dlPctOf(md) : 0;
      var licOk = isLicenseAccepted(m.id);
      var btn = '';
      if (instOk) {
        btn = /mmproj/i.test(String(m.file || ''))
          ? '<span class="ai-badge ok">Installed (auto-loads with Vision)</span> <button class="ghost" data-rm="' + esc(m.file) + '" title="Delete vision projector">Remove</button>'
          : '<button class="ghost" data-use="' + esc(m.file) + '"' + (isAuto() ? ' disabled title="Turn off Set everything up automatically in Settings to pick manually"' : '') + '>Use</button> <button class="ghost" data-rm="' + esc(m.file) + '" title="Delete model file">Remove</button>';
      } else if (busy) {
        btn = '<button class="ghost" data-cancel="' + esc(m.file) + '">Cancel</button>';
      } else if (!m.external) {
        btn = '<button class="primary" data-dl="' + esc(m.file) + '" data-mid="' + esc(m.id) + '">' + (licOk ? 'Download' : 'Accept license and download') + '</button>';
      } else {
        btn = '<button class="primary" data-hfopen="' + esc(m.hfUrl) + '" data-mid="' + esc(m.id) + '">' + (licOk ? 'Download from Hugging Face' : 'Accept license and download') + '</button> ' +
              '<button class="ghost" data-hfcopy="' + esc(m.hfUrl) + '">Copy link</button>';
      }
      var cardErr = (!busy && !instOk && md && md.error && md.error !== 'cancelled') ? '<div style="color:#d33;font-size:11.5px;margin-top:4px">' + esc(md.error) + '</div>' : '';
      return '<div class="card" style="margin:8px 0;padding:10px 12px">' +
        '<div style="display:flex;align-items:center;gap:6px;flex-wrap:wrap"><b>' + esc(m.spsName) + '</b>' +
        '<span class="ai-badge ok">' + esc(m.role) + '</span>' +
        '<span class="mut" style="font-size:11px;margin-left:auto">~' + fmtMB(m.ram * 1048576) + ' RAM</span></div>' +
        '<div class="mut" style="font-size:12px;margin:4px 0">' + esc(m.base) + ' · ' + esc(m.desc) + '</div>' +
        '<label style="display:flex;align-items:center;gap:6px;font-size:11.5px;margin:6px 0;cursor:pointer">' +
        '<input type="checkbox" data-lic="' + esc(m.id) + '"' + (licOk ? ' checked' : '') + '>' +
        '<span>I accept the <a href="#" data-open="' + esc(m.licenseUrl) + '">' + esc(m.license) + '</a> license terms</span></label>' +
        '<div style="display:flex;align-items:center;gap:6px;flex-wrap:wrap;margin-top:4px">' + btn +
        (busy ? ' <span class="mut" data-aidlpct="' + esc(m.file) + '">' + dlTextOf(md, pct) + '</span>' : '') + '</div>' +
        (busy ? '<div class="sps-aidl-track"><div class="sps-aidl-fill' + (pct < 0 ? ' indet' : '') + '" data-aidlbar="' + esc(m.file) + '" style="width:' + (pct >= 0 ? Math.max(2, pct) : 35) + '%"></div></div>' : '') +
        cardErr +
        '</div>';
    }).join('');
    var activeDir = (i.dirs && i.dirs[1]) ? i.dirs[1] : '';
    var isCustomDir = !!i.customDir;
    var dirBox = '<div class="card" style="margin-bottom:8px;padding:10px 12px">' +
      '<div style="display:flex;align-items:center;gap:6px;flex-wrap:wrap">' +
      '<b>Models Folder</b>' +
      '<span class="ai-badge ' + (isCustomDir ? '' : 'ok') + '">' + (isCustomDir ? 'Custom' : 'Default') + '</span>' +
      '<div style="margin-left:auto;display:flex;gap:6px;flex-wrap:wrap">' +
      '<button class="ghost" id="aimodopen" type="button">Open folder</button>' +
      '<button class="ghost" id="aimodchg" type="button">Change folder</button>' +
      (isCustomDir ? '<button class="ghost" id="aimodrst" type="button">Reset default</button>' : '') +
      '</div></div>' +
      '<div class="mut" style="margin-top:5px;font-size:11.5px;word-break:break-all"><code>' + esc(activeDir) + '</code></div>' +
      '<div id="aimoddirform" style="display:none;margin-top:8px;gap:6px;flex-wrap:wrap;align-items:center">' +
      '<input id="aimoddirin" type="text" value="' + esc(activeDir) + '" placeholder="Full folder path (e.g. D:\\AI_Models)" style="flex:1;min-width:180px;padding:6px 8px;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:var(--fg);font-size:12px">' +
      '<button class="primary" id="aimoddirsave" type="button">Save</button>' +
      '<button class="ghost" id="aimoddirx" type="button">Cancel</button>' +
      '</div></div>';
    c.innerHTML = engBox + dirBox + safetyBox + '<div style="font-weight:600;font-size:12.5px;margin:8px 0 4px">2. SPS AI Models (Hugging Face)</div>' + cards +
      '<div class="mut" style="margin-top:6px;font-size:11.5px">Models are downloaded from official Hugging Face repos and saved in <code>' + esc(activeDir) + '</code>. You can download multiple models at the same time.</div>';
    var mi = $('aimodinst'); if (mi) mi.onclick = function () { startEngineInstall(false); };
    var mu = $('aiengupd'); if (mu) mu.onclick = function () { startEngineInstall(true); };
    var mo = $('aimodopen'); if (mo) mo.onclick = function () { w.sps.send('aiOpenModelsFolder'); };
    var mc = $('aimodchg'), mf = $('aimoddirform'), mIn = $('aimoddirin'), mSv = $('aimoddirsave'), mCn = $('aimoddirx'), mRs = $('aimodrst');
    if (mc && mf) mc.onclick = function () { mf.style.display = 'flex'; if (mIn) { mIn.focus(); mIn.select(); } };
    if (mCn && mf) mCn.onclick = function () { mf.style.display = 'none'; };
    if (mSv && mIn) mSv.onclick = function () {
      var np = String(mIn.value || '').trim();
      if (!np) { S.toast('Enter a folder path or click Reset default'); return; }
      w.sps.send('aiSetModelsDir', { path: np }).then(function (r) {
        if (r && r.error) { S.toast(r.error); return; }
        S.toast('Models folder updated');
        refreshInfo();
      });
    };
    if (mRs) mRs.onclick = function () {
      w.sps.send('aiSetModelsDir', { path: '' }).then(function (r) {
        if (r && r.error) { S.toast(r.error); return; }
        S.toast('Models folder reset to default');
        refreshInfo();
      });
    };
    c.querySelectorAll('[data-lic]').forEach(function (cb) {
      cb.onchange = function () {
        if (cb.checked) acceptLicense(cb.dataset.lic);
        else { delete acceptedLicenses[cb.dataset.lic]; store('ai_licenses', acceptedLicenses); }
        drawModels();
      };
    });
    c.querySelectorAll('[data-open]').forEach(function (a) { a.onclick = function (e) { e.preventDefault(); w.sps.send('openUrl', { url: a.dataset.open }); }; });
    c.querySelectorAll('[data-hfopen]').forEach(function (b) {
      b.onclick = function () {
        if (!isLicenseAccepted(b.dataset.mid)) {
          acceptLicense(b.dataset.mid);
          logAct('Accepted license for ' + b.dataset.mid);
          drawModels();
        }
        S.toast('License accepted — opening Hugging Face download page');
        w.sps.send('openUrl', { url: b.dataset.hfopen });
      };
    });
    c.querySelectorAll('[data-hfcopy]').forEach(function (b) {
      b.onclick = function () { if (navigator.clipboard) { navigator.clipboard.writeText(b.dataset.hfcopy); S.toast('Hugging Face link copied'); } };
    });
    c.querySelectorAll('[data-dl]').forEach(function (b) {
      b.onclick = function () {
        if (!isLicenseAccepted(b.dataset.mid)) {
          acceptLicense(b.dataset.mid);
          logAct('Accepted license for ' + b.dataset.mid);
        }
        var dlFile = b.dataset.dl;
        var upsertDl = function (entry) {
          if (!state.info) return;
          if (!Array.isArray(state.info.downloads)) state.info.downloads = dlListOf(state.info).slice();
          var found = false;
          for (var k = 0; k < state.info.downloads.length; k++) {
            if (state.info.downloads[k] && state.info.downloads[k].file === entry.file) { state.info.downloads[k] = entry; found = true; break; }
          }
          if (!found) state.info.downloads.push(entry);
          state.info.download = entry;
        };
        if (state.info) {
          seenActiveDls[dlFile] = true;
          upsertDl({ active: true, file: dlFile, got: 0, total: 0, percent: 0, done: false, error: '' });
          drawModels();
        }
        w.sps.send('aiDownload', { file: dlFile }).then(function (r) {
          if (r && r.error) {
            delete seenActiveDls[dlFile];
            upsertDl({ active: false, file: dlFile, got: 0, total: 0, percent: -1, done: false, error: r.error });
            drawModels();
            S.toast(r.error);
          } else {
            S.toast('Downloading ' + dlFile + '…');
            logAct('Started downloading ' + dlFile);
            pollDl();
          }
        });
      };
    });
    c.querySelectorAll('[data-cancel]').forEach(function (b) {
      b.onclick = function () {
        var cf = b.dataset.cancel || '';
        w.sps.send('aiDownloadCancel', cf && cf !== '1' ? { file: cf } : {}).then(function () { refreshInfo(); });
      };
    });
    c.querySelectorAll('[data-rm]').forEach(function (b) { b.onclick = function () { dlg('Delete this model file from your computer?').then(function (yes) { if (!yes) return; w.sps.send('aiDeleteModel', { file: b.dataset.rm }).then(function () { logAct('Deleted model ' + b.dataset.rm); refreshInfo(); }); }); }; });
    c.querySelectorAll('[data-use]').forEach(function (b) { b.onclick = function () { if (isAuto()) { S.toast('Turn off Automatic setup in Settings to pick a model manually'); return; } var v = 'L:' + b.dataset.use; state.sel = v; state.userPicked = true; if ($('aimodel')) $('aimodel').value = v; S.session = null; S.sessionModel = ''; state.view = 'chat'; applyView(); drawHead(); saveChat(); S.toast('Model selected: ' + b.dataset.use.replace(/\.gguf$/i, '')); }; });
  }
  function ensureServer() {
    var sel = (state.userPicked && state.sel) ? state.sel : (isAuto() && state.sel ? state.sel : $('aimodel').value);
    if (sel && sel.indexOf('L:') === 0) {
      var file = sel.slice(2);
      if (!state.info.binary) throw new Error('The AI engine (llama-server) is not installed in this copy of SPS Browser, so the downloaded model cannot run yet. Newer builds include it. Until then install it into ' + state.info.binaryPath + ', or choose "Other server" and run Ollama / LM Studio.');
      var startIt = function () {
        var e = eff();
        return w.sps.send('aiStart', { file: file, ctx: e.ctx, threads: e.threads }).then(function (r) {
          if (r.error) throw new Error(r.error);
          state.info.server = { running: true, port: r.port, key: r.key, file: file };
          var cfg = cfgFrom(state.info), t0 = Date.now();
          return (function poll() {
            return SPSAI.listModels(cfg).catch(function () {
              if (Date.now() - t0 > 180000) throw new Error('The model did not start in 3 minutes.');
              return new Promise(function (ok) { setTimeout(ok, 800); }).then(function () { return w.sps.send('aiModels'); }).then(function (i) {
                if (i && i.server && !i.server.running) {   /* the engine quit by itself: say why instead of waiting */
                  return w.sps.send('aiLog').then(function (l) { throw new Error('The AI engine stopped while loading the model. ' + ((l && l.text) ? 'Its last message:\n' + l.text.trim() : 'It wrote no message (a missing file next to llama-server is the usual reason).')); });
                }
                return poll();
              });
            });
          })();
        });
      };
      return w.sps.send('aiModels').then(function (i) {
        if (i) state.info = i;
        if (state.info.server.running && state.info.server.file === file) { return state.info.server.running && cfgFrom(state.info) && SPSAI.listModels(cfgFrom(state.info)).catch(function () { return startIt(); }); }
        S.toast('Loading model…'); return startIt();
      });
    }
    if (state.info.server.running) return w.sps.send('aiStop').then(function () { state.info.server.running = false; });
    return Promise.resolve();
  }

  function ask(text) {
    if (!termsAccepted) { showTermsGate(false); return; }
    var atts = state.attached.slice();
    if ((!text && !atts.length) || state.busy) return;
    if (!text) text = 'Please analyze the attached file(s) and summarize or help with them.';
    state.attached = []; drawAttached();
    var myGen = ++runGen;
    state.busy = true; syncBusyUi();
    var fullPrompt = text;
    if (atts.length) {
      fullPrompt += '\n\n' + atts.map(function (f) { return 'Attached file: ' + f.name + ' (' + fmtSize(f.size) + ')\n```\n' + f.content + '\n```'; }).join('\n\n');
    }
    state.msgs.push({ role: 'user', text: text, attNames: atts.map(function (f) { return f.name; }) });
    var m = { role: 'assistant', mode: state.mode, live: true, steps: [], files: [] }; state.msgs.push(m); draw();
    var host = {
      send: function (c, x) { return w.sps.send(c, x); },
      ask: function (info) {
        var _mustAsk = info.kind === 'os_write' || /^(set_setting|delete_file|write_file|copy_file|move_file|clipboard_get|clipboard_set|remove_bookmark|clear_downloads)$/.test(String(info.tool || ''));
        if (opts.fullAccess && !_mustAsk) {
          logAct('Auto-allowed (Full access) ' + info.tool + ': ' + (info.why || ''));
          return Promise.resolve(true);
        }
        m.ask = info; draw();
        return new Promise(function (ok) { state.askRes = function (v) { logAct((v ? 'Allowed ' : 'Denied ') + info.tool + ': ' + info.why); ok(v); }; });
      },
      askUser: function (info) {
        m.questionCard = info;
        drawNow();
        return new Promise(function (ok) {
          state.askUserRes = function (res) {
            logAct(res && !res.skipped ? ('Answered: ' + (res.choices || []).concat(res.other ? [res.other] : []).join(', ')) : 'Skipped AI question');
            ok(res);
          };
        });
      },
      event: function (e) {
        if (e.type === 'phase') m.phase = e.label;
        else if (e.type === 'handover') { m.steps.push({ name: 'handover', label: 'Auto-handover: ' + e.to, status: 'ok', args: (e.task || '').slice(0, 60) }); logAct('Handover -> ' + e.to); }
        else if (e.type === 'delta') { m.think = e.split.think; m.text = e.split.answer; }
        else if (e.type === 'taskPlan') {
          m.taskPlan = { file: e.file, tasks: e.tasks || [], deleted: false };
          logAct('Created temp task plan ' + e.file + ' (' + (e.tasks || []).length + ' tasks)');
        }
        else if (e.type === 'taskUpdate') {
          if (m.taskPlan) {
            m.taskPlan.tasks = (e.tasks || m.taskPlan.tasks).map(function (t, i) { return Object.assign({}, t, { status: i === e.index ? e.status : t.status }); });
          }
        }
        else if (e.type === 'taskDone') {
          if (m.taskPlan) { m.taskPlan.tasks = e.tasks || m.taskPlan.tasks; m.taskPlan.deleted = true; }
          logAct('All tasks complete; deleted temp file ' + e.file);
        }
        else if (e.type === 'timerSet') {
          S.toast('Timer set: ' + e.seconds + 's (' + (e.label || 'Timer') + ')');
          logAct('Timer set for ' + e.seconds + 's: ' + (e.label || 'Timer'));
        }
        else if (e.type === 'timerDone') {
          S.toast('Timer finished: ' + (e.label || 'Timer') + ' (' + e.seconds + 's)');
          try { if (typeof Notification !== 'undefined' && Notification.permission === 'granted') new Notification('SPS AI Timer', { body: (e.label || 'Timer') + ' finished!' }); } catch (ne) { }
          logAct('Timer finished: ' + (e.label || 'Timer'));
        }
        else if (e.type === 'tool') {
          var _lbls = { take_screenshot: 'Capturing screen', ai_vision_click: 'Clicking visually', search_web: 'Searching the web', web_search: 'Searching the web', fetch_url: 'Reading webpage', read_page: 'Reading current page', summarize_page: 'Summarizing active page', page_links: 'Inspecting page links', find_in_page: 'Finding text on page', open_url: 'Opening website', new_tab: 'Opening new tab', list_tabs: 'Inspecting open tabs', switch_tab: 'Switching tab', close_tab: 'Closing tab', reload_tab: 'Reloading tab', add_bookmark: 'Saving bookmark', remove_bookmark: 'Removing bookmark', save_note: 'Saving note', list_notes: 'Listing notes', clear_downloads: 'Clearing completed downloads', set_timer: 'Setting timer', cancel_timer: 'Cancelling timer', list_timers: 'Checking active timers', write_file: 'Writing file', read_file: 'Reading file', delete_file: 'Deleting file', list_dir: 'Listing sandbox files', find_files: 'Finding files', write_task_file: 'Writing temporary task file', read_task_file: 'Reading temporary task file', complete_task_item: 'Checking off task', delete_task_file: 'Deleting temporary task file', calc: 'Calculating', now: 'Checking current time', set_setting: 'Updating setting', get_setting: 'Checking setting', open_browser_page: 'Opening browser page', ask_user: 'Asking you a question' };
          var _lbl = _lbls[e.name] || ('Running ' + String(e.name || 'tool').replace(/_/g, ' '));
          m.text = ''; if (!m.t0) m.t0 = Date.now();
          m.steps.push({ name: e.name, label: _lbl, status: 'running', args: JSON.stringify(e.args || {}).slice(0, 120) });
          logAct(_lbl + ' ' + JSON.stringify(e.args || {}).slice(0, 120));
        }
        else if (e.type === 'toolResult') { var s = m.steps[m.steps.length - 1]; if (s) { s.status = e.status; s.text = e.text; if (e.image && /^data:image\//i.test(String(e.image))) s.image = String(e.image); } }
        else if (e.type === 'file') { var fObj = { path: e.path, bytes: e.bytes }; if (e.content != null) fObj.content = String(e.content); m.files.push(fObj); logAct('Created file ' + e.path); }
        else if (e.type === 'image') (m.images = m.images || []).push({ url: e.url, prompt: e.prompt });
        else if (e.type === 'answer') { m.think = e.think || m.think; m.text = e.text; }
        else if (e.type === 'error') m.error = e.text;
        draw();
      }
    };
    autoPrepare(m).then(function () { return ensureServer(); }).then(function () {
      var cfg = cfgFrom(state.info);
      var mFile = (state.info.server && state.info.server.file) || activeModelFile();
      var prof = modelProfile(mFile);
      var runMode = state.mode;
      if (prof.role === 'chat_only' && (runMode === 'agent' || runMode === 'special')) {
        runMode = 'chat';
        m.mode = 'chat';
        m.phase = 'Using Chat mode for low-B model';
        if (S && S.toast) S.toast('This model is for normal Chat only. Use Qwen2.5-Coder 7B (default) or Qwen2.5-VL 3B Vision (Do Live) or Qwen2.5-Coder / Gemma for Agent/Special/Do Live.');
      }
      if (!S.session || S.sessionModel !== mFile || !!S.session.small !== !!prof.small) {
        S.session = new SPSAI.Session(host, { cfg: cfg, small: prof.small });
        S.sessionModel = mFile;
      }
      S.session.host = host; S.session.cfg = cfg; S.session.small = prof.small;
      return (state.usePage ? w.sps.send('pageText').catch(function () { return null; }) : Promise.resolve(null)).then(function (p) {
        return w.sps.send('aiMemory', { op: 'get' }).then(function (mem) {
          return S.session.send(runMode, fullPrompt, { page: p && p.text || '', url: p && p.url || '', memory: mem && mem.facts || [] });
        });
      });
    }).catch(function (e) { m.error = /^Cannot reach the model server/.test(e.message) && state.info && state.info.found.length ? 'No model is running. Pick your downloaded model in the list above the chat (not "Other server") and ask again.' : (/^Cannot reach the model server/.test(e.message) ? 'No AI model is available yet. Press the Download button above to get one.' : e.message); }).then(function () { if (myGen !== runGen) return; m.live = false; m.t1 = Date.now(); state.busy = false; clearTimeout(drawT); drawT = 0; drawNow(); syncBusyUi(); saveChat(); });
    saveChat();
  }
  function mount(main, deps) {
    S = deps; S.session = null; state.view = 'chat';
    if (!$('aistyle')) { var st = document.createElement('style'); st.id = 'aistyle'; st.textContent = '.aibar{display:flex;align-items:center;gap:6px;margin-bottom:8px;position:relative;z-index:70}.aibar b{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--fg)}.aibar .badge{font-size:11px;padding:2px 8px;border-radius:10px;background:var(--hover);color:var(--fg);white-space:nowrap}.aibar button{min-width:32px;height:32px;color:var(--fg)!important;background:var(--hover)!important;border:1px solid var(--line)!important;border-radius:10px;cursor:pointer;font-size:16px}.aimenu{position:absolute;right:0;top:38px;z-index:60;min-width:230px;background:var(--card)!important;color:var(--fg)!important;opacity:1!important;border:1px solid var(--line);border-radius:12px;box-shadow:0 12px 34px rgba(0,0,0,.28);padding:6px}.aimenu hr{border:0;border-top:1px solid var(--line);margin:4px 0}.aimi{height:auto!important;min-height:34px;line-height:1.35!important;box-shadow:none!important;border:0!important;display:block;width:100%;text-align:left;border:0;background:transparent!important;color:var(--fg)!important;padding:9px 10px;border-radius:8px;cursor:pointer;font:inherit;font-size:13.5px;opacity:1!important}.aimi:hover{background:var(--hover)!important}.aichat.on{outline:2px solid var(--acc,#4a8cff)}    .aisug{display:block;width:100%;text-align:left;margin:6px 0}' + '.aiview,.aiview main.claude{--bg:#faf9f5;--bar:#faf9f5;--fg:#29261e;--mut:#6f6b60;--line:#e6e2d6;--hover:#f0eee6;--card:#ffffff;--surface:#ffffff;--acc:#c96442;--acc-soft:#f6e8e1;--acc-fg:#fff;--shadow:0 6px 24px rgba(60,50,30,.12);color-scheme:light}body.aiview{background:#faf9f5;color:#29261e}body.aiview header{background:#faf9f5;color:#29261e;border-color:#e6e2d6}body.aiview nav{background:#faf9f5;border-color:#e6e2d6}main.claude{background:#faf9f5;color:#29261e;font-family:"Segoe UI",system-ui,sans-serif}\nmain.claude .aimodes{grid-template-columns:repeat(5,1fr);gap:4px;background:#f0eee6;border-radius:12px;padding:3px}main.claude .aimode{height:30px;border:0;border-radius:9px;background:transparent;font-size:12px;color:#6f6b60;gap:4px}main.claude .aimode.on{background:#fff;color:#29261e;box-shadow:0 1px 3px rgba(60,50,30,.15)}\nmain.claude .msg{border:0;padding:0}main.claude .msg.u{background:#f0eee6;border-radius:16px;padding:9px 14px;margin:14px 0 8px 34px}main.claude .msg.a{background:transparent;margin:6px 0 14px;padding:2px 2px;font-family:Georgia,"Times New Roman",serif;font-size:15.5px;line-height:1.7;color:#29261e}\nmain.claude .aitxt{white-space:pre-wrap}main.claude .aic{background:#f0eee6;border:1px solid #e6e2d6}main.claude .aistep{border-left-color:#d9d4c5;background:#fff;border-radius:6px;font-family:"Segoe UI",system-ui,sans-serif}main.claude .aiph{color:#c96442;font-family:"Segoe UI",system-ui,sans-serif}main.claude .aith{font-family:"Segoe UI",system-ui,sans-serif}\n.aigreet{text-align:center;padding:34px 10px 26px}.aispark{width:44px;height:44px;object-fit:contain}.aihi{font:500 24px Georgia,"Times New Roman",serif;margin:6px 0 4px;color:#29261e}\n.aicomp{background:#fff;border:1px solid #e6e2d6;border-radius:20px;padding:10px 12px 8px;box-shadow:0 2px 12px rgba(60,50,30,.08);margin-top:8px}.aicomp:focus-within{border-color:#c96442;box-shadow:0 2px 14px rgba(201,100,66,.18)}\n.aicomp textarea{border:0!important;outline:0!important;background:transparent!important;box-shadow:none!important;resize:none;width:100%;min-height:52px;max-height:200px;font:inherit;font-size:14.5px;color:#29261e!important;padding:2px}.aitools{display:flex;align-items:flex-end;gap:8px}#aichips{flex:1;display:flex;flex-wrap:wrap;gap:5px}\n.aichip{height:26px;padding:0 9px;border-radius:13px;border:1px solid #e6e2d6;background:#fff;color:#6f6b60;font:600 11.5px "Segoe UI",system-ui,sans-serif;cursor:pointer;display:inline-flex;align-items:center;gap:4px;opacity:.75}.aichip:hover{background:#f0eee6}.aichip.on{background:#f6e8e1;color:#a94d2f;border-color:#e8c6b8;opacity:1}\nmain.claude #aisend{height:34px;min-width:68px;border-radius:17px;background:#c96442;color:#fff;border:0;font-weight:600;cursor:pointer;padding:0 16px}main.claude #aisend:hover{background:#b5573a}main.claude .aibar button,main.claude .airow button{background:#fff!important;border-color:#e6e2d6!important}main.claude select{background:#fff;color:#29261e;border:1px solid #e6e2d6;border-radius:10px}main.claude .card{background:#fff;border-color:#e6e2d6}' +
      '.aidots.sps-orb{position:relative;display:inline-flex;align-items:center;gap:10px;height:26px;padding:4px 2px;contain:layout style;will-change:transform,opacity}' +
      '.aidots.sps-orb .orb-ring{position:relative;width:20px;height:20px;border-radius:50%;border:2px solid transparent;border-top-color:var(--acc,#6366f1);border-right-color:#8b5cf6;animation:spsSpin 1.15s linear infinite;flex-shrink:0;box-sizing:border-box}' +
      '.aidots.sps-orb .orb-ring.r2{position:absolute;left:2px;top:50%;margin-top:-7px;width:14px;height:14px;border:1.8px solid transparent;border-bottom-color:#10b981;border-left-color:var(--acc,#6366f1);animation:spsSpinRev 0.9s linear infinite}' +
      '.aidots.sps-orb .orb-core{position:absolute;left:9px;top:50%;width:6px;height:6px;margin-top:-3px;background:var(--acc,#6366f1);border-radius:2px;transform:rotate(45deg);box-shadow:0 0 10px var(--acc,#6366f1);animation:spsCore 1.4s ease-in-out infinite}' +
      '.aidots.sps-orb .orb-lbl{font:600 11.5px/1 system-ui,sans-serif;letter-spacing:.03em;background:linear-gradient(90deg,var(--acc,#6366f1),#8b5cf6,#10b981,var(--acc,#6366f1));background-size:220% 100%;-webkit-background-clip:text;background-clip:text;color:transparent;animation:spsShim 2.2s linear infinite}' +
      '@keyframes spsSpin{to{transform:rotate(360deg)}}@keyframes spsSpinRev{to{transform:rotate(-360deg)}}@keyframes spsCore{0%,100%{transform:rotate(45deg) scale(.82);opacity:.72}50%{transform:rotate(45deg) scale(1.18);opacity:1}}@keyframes spsShim{0%{background-position:0% 50%}100%{background-position:220% 50%}}' +
      '.ai-tl{margin:8px 0 10px;padding:8px 10px;border:1px solid var(--line);border-radius:12px;background:var(--card,#fff);font:12.5px/1.45 "Segoe UI",system-ui,sans-serif}.ai-tl-item{margin:2px 0;padding:3px 2px;border-radius:6px}.ai-tl-item summary{display:flex;align-items:center;gap:7px;cursor:pointer;list-style:none}.ai-tl-item summary::-webkit-details-marker{display:none}.ai-tl-item summary:hover{background:var(--hover);border-radius:6px}.ai-tl-txt{font-weight:500;color:var(--fg);white-space:nowrap}.ai-tl-arg{color:var(--mut);overflow:hidden;text-overflow:ellipsis;white-space:nowrap;flex:1;font-size:11.5px}.ai-tl-pre{margin:4px 0 2px 22px;padding:6px 8px;border-radius:8px;background:var(--hover);color:var(--fg);font-size:11.5px;max-height:180px;overflow:auto;white-space:pre-wrap}.ai-ic{display:inline-flex;align-items:center;justify-content:center;width:15px;height:15px;flex:none;font-size:11px;font-weight:700}.ai-ic.ok{color:#157f3b}.ai-ic.bad{color:#c62828}.ai-ic.spin{border:2px solid var(--line);border-top-color:var(--acc,#c96442);border-radius:50%;width:13px;height:13px;animation:aisp .75s linear infinite}@keyframes aisp{to{transform:rotate(360deg)}}.ai-tl-foot{display:flex;align-items:center;gap:8px;margin-top:6px;padding-top:6px;border-top:1px solid var(--line);font-size:11.5px;color:var(--mut)}.ai-badge{display:inline-flex;align-items:center;padding:2px 8px;border-radius:999px;font-weight:600;font-size:11px}.ai-badge.ok{background:rgba(21,127,59,.12);color:#157f3b}.ai-badge.bad{background:rgba(198,40,40,.12);color:#c62828}' +
      '.aicursor{display:inline-block;width:6px;height:6px;border-radius:50%;background:var(--acc,#6366f1);margin-left:5px;vertical-align:middle;box-shadow:0 0 8px var(--acc,#6366f1);animation:aicur 0.95s ease-in-out infinite}@keyframes aicur{0%,100%{transform:scale(.75);opacity:.45}50%{transform:scale(1.25);opacity:1}}' +
      '.aiqchips{display:flex;flex-wrap:wrap;justify-content:center;gap:6px;margin-top:14px}.aiqchip{border:1px solid #e6e2d6;background:#fff;color:#29261e;border-radius:16px;padding:6px 12px;font:500 12px "Segoe UI",system-ui,sans-serif;cursor:pointer}.aiqchip:hover{background:#f0eee6;border-color:#c96442}' +
      '.aiacts{display:flex;gap:6px;margin-top:6px}.aiact{border:1px solid #e6e2d6;background:#fff;color:#6f6b60;border-radius:8px;padding:2px 8px;font:600 11px "Segoe UI",system-ui,sans-serif;cursor:pointer}.aiact:hover{background:#f0eee6;color:#29261e}' +
      '.ag-run{margin:6px 0 10px;font:12.5px/1.45 "Segoe UI",system-ui,sans-serif;color:#6f6b60}' +
      '.ag-sum{display:inline-flex;align-items:center;gap:6px;cursor:pointer;list-style:none;font-weight:500;color:#5c584e;padding:2px 0;user-select:none}' +
      '.ag-sum::-webkit-details-marker{display:none}.ag-sum:hover{color:#29261e}.ag-chev{font-size:11px;transition:transform .15s}.ag-run[open]>.ag-sum .ag-chev{transform:rotate(180deg)}' +
      '.ag-body{margin:6px 0 0 2px;display:flex;flex-direction:column;gap:5px}' +
      '.aith.ag-think{border-left:1.5px solid #d9d5c9;padding:2px 0 2px 12px;margin:2px 0 4px 6px;color:#78746a;font-size:12.5px;white-space:pre-wrap;line-height:1.5}' +
      '.ag-step summary{display:flex;align-items:center;gap:8px;cursor:pointer;list-style:none;color:#6f6b60;padding:2px 4px;border-radius:6px}' +
      '.ag-step summary::-webkit-details-marker{display:none}.ag-step summary:hover{background:#f0eee6;color:#29261e}' +
      '.ag-step summary svg{flex:none;opacity:.8}.ag-st-txt{white-space:nowrap;color:#555148;font-weight:500}.ag-st-arg{color:#949084;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;flex:1;font-size:11.5px}' +
      '.ag-done{display:flex;align-items:center;gap:8px;padding:3px 4px 0;color:#6f6b60;font-size:12.5px}.ag-done svg{color:#555148}' +
      '.ag-tasks{margin:6px 0 8px;padding:9px 12px;border:1px solid #e6e2d6;border-radius:12px;background:#fff;font:12px/1.45 "Segoe UI",system-ui,sans-serif}' +
      '.ag-tasks-hd{display:flex;align-items:center;gap:6px;margin-bottom:5px;color:#29261e}.ag-tasks-cnt{margin-left:auto;color:#78746a;font-size:11px}' +
      '.ag-task{display:flex;align-items:center;gap:7px;padding:2px 0;color:#4e4a41}.ag-task.done{color:#8a867b;text-decoration:line-through}.ag-task.run{color:#c96442;font-weight:600}' +
      '.ag-chk{width:14px;height:14px;border:1px solid #d0cbc0;border-radius:4px;display:inline-flex;align-items:center;justify-content:center;font-size:10px;flex:none}.ag-task.done .ag-chk{background:#157f3b;border-color:#157f3b;color:#fff}' +
      '.aifile.ag-fcard{display:flex;align-items:center;gap:10px;background:#f3f1ec;border:1px solid #e6e2d6;border-radius:14px;padding:9px 12px;margin:8px 0;max-width:300px;font-family:"Segoe UI",system-ui,sans-serif}' +
      '.ag-fic{width:30px;height:30px;border-radius:8px;background:#e7e4dc;display:inline-flex;align-items:center;justify-content:center;color:#555148;flex:none}' +
      '.ag-fmeta{flex:1;min-width:0;display:flex;flex-direction:column}.ag-fname{font-size:12.5px;color:#29261e;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.ag-fmeta small{font-size:10.5px;color:#78746a}' +
      '.ag-fdl{width:30px;height:30px;border-radius:50%;border:1px solid #d9d5c9;background:#fff;color:#29261e;display:inline-flex;align-items:center;justify-content:center;cursor:pointer;flex:none}.ag-fdl:hover{background:#e7e4dc}#ai-att-list{display:none;flex-wrap:wrap;gap:6px;margin-bottom:6px}.ai-att-chip{display:inline-flex;align-items:center;gap:5px;max-width:100%;padding:3px 8px;border-radius:10px;background:#f0eee6;border:1px solid #e6e2d6;font:500 11.5px "Segoe UI",system-ui,sans-serif;color:#29261e}.ai-att-chip b{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;max-width:150px}.ai-att-chip small{color:#6f6b60}.ai-att-chip button{border:0;background:transparent;color:#6f6b60;cursor:pointer;padding:0 2px;font-size:14px;line-height:1}.ai-att-chip button:hover{color:#c62828}#ai-attach{width:32px;height:32px;min-width:32px;border-radius:50%;border:1px solid #e6e2d6;background:#faf9f5;color:#29261e;display:inline-flex;align-items:center;justify-content:center;cursor:pointer;flex:none;font-size:18px;line-height:1;padding:0}#ai-attach:hover:not(:disabled){background:#f0eee6;border-color:#c96442}#ai-attach:disabled{opacity:.45;cursor:not-allowed}main.claude #aisend.busy{background:#29261e!important}main.claude #aisend.busy:hover{background:#444035!important}.ai-att-wrap{position:relative;display:inline-flex;flex:none}.ai-att-menu{position:absolute;left:0;bottom:38px;z-index:200;min-width:210px;padding:5px;border-radius:12px;background:#fff;border:1px solid #e6e2d6;box-shadow:0 12px 30px rgba(30,25,18,.18);display:grid;gap:2px}.ai-att-menu button,.ai-att-menu .ai-att-opt{position:relative;overflow:hidden;display:flex;align-items:center;gap:8px;width:100%;padding:8px 10px;border:0;border-radius:8px;background:transparent;color:#29261e;font:500 12.5px "Segoe UI",system-ui,sans-serif;text-align:left;cursor:pointer;box-sizing:border-box}.ai-att-menu button:hover,.ai-att-menu .ai-att-opt:hover{background:#f0eee6}.ai-att-opt input[type=file]{position:absolute;inset:0;width:100%;height:100%;opacity:0;cursor:pointer;z-index:2;font-size:0}.ai-qcard{margin:8px 0;padding:12px;border-radius:14px;border:1px solid #d9d4c5;background:#fff;box-shadow:0 3px 12px rgba(60,50,30,.07);font-family:"Segoe UI",system-ui,sans-serif}.ai-qtitle{font-size:13.5px;font-weight:600;color:#29261e;margin-bottom:6px;line-height:1.4}.ai-qsub{font-size:11.5px;color:#6f6b60;margin-bottom:6px}.ai-qopts{display:flex;flex-direction:column;gap:5px;margin-bottom:8px}.ai-qopt{display:flex;align-items:center;gap:8px;width:100%;text-align:left;padding:8px 10px;border-radius:10px;border:1px solid #e6e2d6;background:#faf9f5;color:#29261e;font:500 12.5px "Segoe UI",system-ui,sans-serif;cursor:pointer}.ai-qopt:hover{background:#f0eee6;border-color:#c96442}.ai-qopt.on{background:#f6e8e1;border-color:#c96442;color:#8e3f24}.ai-qbox{width:14px;height:14px;border-radius:4px;border:1.5px solid #b8b2a3;background:#fff;flex:none;display:inline-block}.ai-qopt.on .ai-qbox{background:#c96442;border-color:#c96442}.ai-qother{width:100%;box-sizing:border-box;padding:8px 10px;border-radius:10px;border:1px solid #e6e2d6;background:#faf9f5;color:#29261e;font:12.5px "Segoe UI",system-ui,sans-serif;margin-bottom:8px}.ai-qother:focus{outline:none;border-color:#c96442;background:#fff}.ai-qacts{display:flex;gap:8px;justify-content:flex-end}.ai-qdone{margin:6px 0;padding:8px 10px;border-radius:10px;background:#f3f1ec;border:1px solid #e6e2d6;font:12px "Segoe UI",system-ui,sans-serif;color:#555148}.ai-qdone b{display:block;color:#29261e;margin-bottom:2px}.ai-vbtn{width:32px;height:32px;min-width:32px;border-radius:50%;border:1px solid #e6e2d6;background:#faf9f5;color:#29261e;display:inline-flex;align-items:center;justify-content:center;cursor:pointer;flex:none;font-size:15px;line-height:1;padding:0;transition:all .2s ease}.ai-vbtn:hover:not(:disabled){background:#f0eee6;border-color:#c96442}.ai-vbtn.on{background:#ef4444!important;border-color:#dc2626!important;color:#fff!important;animation:aiVoicePulse 1.2s ease-in-out infinite}@keyframes aiVoicePulse{0%,100%{box-shadow:0 0 0 0 rgba(239,68,68,.45)}50%{box-shadow:0 0 0 6px rgba(239,68,68,0)}}'; document.head.appendChild(st); }
    main.classList.add('claude'); document.body.classList.add('aiview');
    main.innerHTML = '<div class="aibar"><button class="ghost" id="aih" title="Chat history">☰</button><b id="aitt">New chat</b><span class="badge" id="ailock"></span><button class="ghost" id="ainew2" title="New chat">+</button><button class="ghost" id="aimore" title="More">⋯</button><div class="aimenu" id="aimenu" style="display:none"></div></div>' +
      '<div id="aichatview"><div id="aimodes" class="aimodes"></div><div id="aidesc" class="mut aidesc"></div>' +
      '<div class="airow"><select id="aimodel" style="flex:1"></select><button class="ghost" id="aidl" title="Download a model">⬇ Download</button></div><div id="ainote" class="card mut" style="display:none"></div>' +
      '<div id="aichat"></div><div class="aicomp" id="aicomp"><div id="ai-att-list"></div><textarea id="aiq" placeholder="Message SPS AI…" rows="2"></textarea><div class="aitools"><span class="ai-att-wrap"><button type="button" id="ai-attach" title="Add file or context">+</button></span><div id="aichips"></div><button type="button" class="ai-vbtn" id="ai-mic" title="Talk to text (dictate into chat)">🎙</button><button type="button" class="ai-vbtn" id="ai-live" title="Live voice mode: speak commands and hear replies hands-free">🗣</button><button class="primary" id="aisend">Send</button></div></div></div><div id="aipane" style="display:none"></div>';
    $('ai-attach').onclick = function (ev) {
      ev.stopPropagation();
      if (state.busy) return;
      var wrap = $('ai-attach').parentElement;
      var existing = wrap.querySelector('.ai-att-menu');
      if (existing) { existing.remove(); return; }
      var menu = document.createElement('div');
      menu.className = 'ai-att-menu';
      menu.innerHTML = '<button type="button" data-am="upload">Upload file from computer</button>'
        + '<button type="button" data-am="page">Attach current page text</button>'
        + '<button type="button" data-am="clip">Paste from clipboard</button>';
      var closeOnce = function () { menu.remove(); document.removeEventListener('click', closeOnce); };
      var fi = menu.querySelector('#ai-file-in');
      if (fi) {
        fi.onclick = function (e) { e.stopPropagation(); this.value = ''; };
        fi.onchange = function () {
          if (this.files && this.files.length) addFiles(this.files);
          this.value = '';
          closeOnce();
        };
      }
      menu.onclick = function (e) {
        e.stopPropagation();
        var b = e.target.closest('button'); if (!b) return;
        closeOnce();
        var act = b.dataset.am;
        if (act === 'upload') {
          if (w.sps && w.sps.send) {
            w.sps.send('aiPickFiles').then(function (r) {
              if (!r || r.cancelled) return;
              if (!r.ok) { if (S && S.toast) S.toast((r && r.message) || 'Could not open file picker'); return; }
              var list = r.files || [], added = 0;
              var total = state.attached.reduce(function (acc, x) { return acc + (x.content ? x.content.length : 0); }, 0);
              list.forEach(function (f) {
                var content = String(f.content || '');
                if (total + content.length > 512 * 1024) { if (S && S.toast) S.toast('Total attached files exceed 512 KB'); return; }
                state.attached.push({ name: String(f.name || 'file.txt'), size: f.size || content.length, content: content });
                total += content.length; added++;
              });
              drawAttached();
              if (added && S && S.toast) S.toast('Attached ' + added + (added === 1 ? ' file' : ' files'));
              if (r.skipped && r.skipped.length && S && S.toast) S.toast('Skipped: ' + r.skipped.slice(0, 3).join(', '));
            }).catch(function () { if (S && S.toast) S.toast('Could not open file picker'); });
          } else {
            var tmpIn = document.createElement('input'); tmpIn.type = 'file'; tmpIn.multiple = true;
            tmpIn.onchange = function () { if (tmpIn.files && tmpIn.files.length) addFiles(tmpIn.files); };
            tmpIn.click();
          }
        } else if (act === 'page') {
          w.sps.send('pageText').then(function (r) {
            if (!r || !r.text) { if (S && S.toast) S.toast('No readable webpage open'); return; }
            var body = String(r.text).slice(0, 60000);
            state.attached.push({ name: 'current_page.txt', size: body.length, content: body });
            drawAttached();
            if (S && S.toast) S.toast('Attached current page text');
          }).catch(function () { if (S && S.toast) S.toast('Could not read current page'); });
        } else if (act === 'clip') {
          if (navigator.clipboard && navigator.clipboard.readText) {
            navigator.clipboard.readText().then(function (ct) {
              ct = String(ct || '').trim();
              if (!ct) { if (S && S.toast) S.toast('Clipboard is empty'); return; }
              state.attached.push({ name: 'clipboard.txt', size: ct.length, content: ct.slice(0, 60000) });
              drawAttached();
              if (S && S.toast) S.toast('Attached clipboard text');
            }).catch(function () { if (S && S.toast) S.toast('Clipboard read blocked — paste into chat box'); });
          } else {
            if (S && S.toast) S.toast('Clipboard read not available');
          }
        }
      };
      wrap.appendChild(menu);
      setTimeout(function () { document.addEventListener('click', closeOnce); }, 0);
    };
    var compEl = $('aicomp');
    if (compEl) { compEl.addEventListener('dragover', function (e) { e.preventDefault(); }); compEl.addEventListener('drop', function (e) { e.preventDefault(); if (!state.busy && e.dataTransfer && e.dataTransfer.files) addFiles(e.dataTransfer.files); }); }
    $('aisend').onclick = function () {
      if (state.busy) {
        runGen++;
        if (S.session) { try { S.session.stop(); } catch (e) {} }
        var lastM = state.msgs[state.msgs.length - 1];
        if (state.askUserRes) { var fnQ = state.askUserRes; state.askUserRes = null; fnQ({ skipped: true, choices: [], other: '' }); }
        if (state.askRes) { var fnA = state.askRes; state.askRes = null; fnA(false); }
        if (lastM && lastM.role === 'assistant' && lastM.live) {
          lastM.ask = null;
          lastM.questionCard = null;
          lastM.live = false;
          lastM.t1 = Date.now();
          if (!lastM.text) lastM.text = 'Stopped.';
        }
        state.busy = false;
        clearTimeout(drawT); drawT = 0;
        drawNow(); syncBusyUi(); saveChat();
        if (S && S.toast) S.toast('Stopped');
        return;
      }
      var q = $('aiq').value.trim(); $('aiq').value = ''; ask(q);
    };
    $('aiq').addEventListener('keydown', function (e) { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); if (!state.busy) $('aisend').click(); } });
    /* ---------- Voice Input (Talk-to-Text) & Live Voice Mode ---------- */
    (function () {
      var SR = w.SpeechRecognition || w.webkitSpeechRecognition;
      var micBtn = $('ai-mic'), liveBtn = $('ai-live');
      if (!micBtn || !liveBtn) return;
      var rec = null, listening = false, liveMode = false, liveTimer = null;
      function setBtns() {
        micBtn.classList.toggle('on', listening && !liveMode);
        liveBtn.classList.toggle('on', liveMode);
        micBtn.title = listening && !liveMode ? 'Listening… click to stop' : 'Talk to text (dictate into chat)';
        liveBtn.title = liveMode ? 'Live voice ON — click to stop' : 'Live voice mode: speak commands and hear replies hands-free';
      }
      function stopListen() {
        listening = false;
        if (liveTimer) { clearTimeout(liveTimer); liveTimer = null; }
        if (rec) { try { rec.abort(); } catch (e) { } rec = null; }
        setBtns();
      }
      function speakReply(txt) {
        if (!liveMode || !w.speechSynthesis) return;
        try {
          var clean = String(txt || '').replace(/```[\s\S]*?```/g, '').replace(/[*_#>`~]/g, '').replace(/\s+/g, ' ').trim().slice(0, 320);
          if (!clean) return;
          w.speechSynthesis.cancel();
          var utt = new SpeechSynthesisUtterance(clean);
          utt.rate = 1.05;
          utt.onend = function () { if (liveMode && !state.busy) liveTimer = setTimeout(function () { startListen(true); }, 350); };
          utt.onerror = function () { if (liveMode && !state.busy) liveTimer = setTimeout(function () { startListen(true); }, 500); };
          w.speechSynthesis.speak(utt);
        } catch (e) {
          if (liveMode && !state.busy) liveTimer = setTimeout(function () { startListen(true); }, 500);
        }
      }
      function waitAndSpeak() {
        if (!liveMode) return;
        var tries = 0;
        var iv = setInterval(function () {
          tries++;
          if (!liveMode) { clearInterval(iv); return; }
          if (!state.busy) {
            clearInterval(iv);
            var last = state.msgs[state.msgs.length - 1];
            if (last && last.role === 'assistant' && last.text) speakReply(last.text);
            else liveTimer = setTimeout(function () { startListen(true); }, 500);
          } else if (tries > 240) { clearInterval(iv); }
        }, 400);
      }
      function startListen(autoSend) {
        if (!SR) { toast('Voice recognition is not available in this browser build.'); liveMode = false; setBtns(); return; }
        if (state.busy) return;
        stopListen();
        try {
          rec = new SR();
          rec.lang = (navigator.language || 'en-US');
          rec.interimResults = true;
          rec.maxAlternatives = 1;
          var finalTxt = '';
          rec.onstart = function () { listening = true; setBtns(); };
          rec.onresult = function (ev) {
            var interim = '';
            for (var i = ev.resultIndex; i < ev.results.length; i++) {
              var tr = ev.results[i][0].transcript;
              if (ev.results[i].isFinal) finalTxt += tr + ' ';
              else interim += tr;
            }
            var qEl = $('aiq');
            if (qEl) qEl.value = (finalTxt + interim).trim();
          };
          rec.onerror = function (ev) {
            listening = false;
            setBtns();
            var er = ev && ev.error || '';
            if (er === 'not-allowed' || er === 'service-not-allowed') {
              liveMode = false; stopListen();
              toast('Mic blocked or browser speech service unavailable. Allow Microphone in Windows Privacy settings, or press Win+H to dictate right into the chat.');
            } else if (er === 'network') {
              liveMode = false; stopListen();
              toast('Built-in web speech needs Google speech servers (not included in this private CEF build). Press Win+H to dictate locally in Windows.');
            } else if (er === 'audio-capture') {
              liveMode = false; stopListen();
              toast('No working microphone detected.');
            } else if (liveMode && er !== 'aborted') liveTimer = setTimeout(function () { startListen(true); }, 900);
          };
          rec.onend = function () {
            listening = false;
            setBtns();
            var spoken = ($('aiq') && $('aiq').value || '').trim();
            if (autoSend && liveMode && spoken && !state.busy) {
              $('aisend').click();
              waitAndSpeak();
            } else if (liveMode && !state.busy) {
              liveTimer = setTimeout(function () { startListen(true); }, 600);
            }
          };
          rec.start();
        } catch (err) {
          listening = false; liveMode = false; setBtns();
          toast('Could not start microphone: ' + (err && err.message || err));
        }
      }
      micBtn.onclick = function () {
        if (listening) { stopListen(); return; }
        liveMode = false;
        startListen(false);
      };
      liveBtn.onclick = function () {
        if (liveMode) { liveMode = false; if (w.speechSynthesis) try { w.speechSynthesis.cancel(); } catch (e) { } stopListen(); toast('Live voice stopped'); return; }
        liveMode = true;
        setBtns();
        toast('Live voice ON — speak your command');
        startListen(true);
      };
      setBtns();
    })();

    drawAttached(); syncBusyUi();
    $('ainew2').onclick = newChat; $('aih').onclick = function () { state.view = state.view === 'history' ? 'chat' : 'history'; applyView(); }; $('aimore').onclick = function (e) { e.stopPropagation(); showMenu(); };
    $('aidl').onclick = function () { state.view = 'models'; applyView(); };
    document.addEventListener('click', function (e) { var m = $('aimenu'); if (m && !e.target.closest('#aimenu')) m.style.display = 'none'; });
    drawChips();
    $('aimodel').onchange = function () { state.sel = this.value; state.userPicked = !!this.value; S.session = null; S.sessionModel = ''; drawHead(); saveChat(); };
    w.sps.send('storeGet', { key: 'ai_opts' }).then(function (v) { if (v && v.value) { opts = Object.assign({}, DEF, v.value); } SPSAI.setOptions(opts); drawChips(); }).catch(function () { });
    w.sps.send('storeGet', { key: 'ai_activity' }).then(function (v) { if (v && v.value && v.value.length) activity = v.value; }).catch(function () { });
    w.sps.send('storeGet', { key: 'ai_chats' }).then(function (v) {
      if (v && v.value && v.value.length) { state.chats = v.value; return null; }
      return w.sps.send('storeGet', { key: 'ai_chat' }).then(function (o) { if (o && o.value && o.value.msgs && o.value.msgs.length) { state.chats = [{ id: newId(), title: titleOf(o.value.msgs), pinned: false, ts: Date.now(), mode: o.value.mode, msgs: o.value.msgs }]; } });   /* the single old chat becomes the first saved chat */
    }).then(function () { return w.sps.send('aiModels'); })
      .then(function (i) { state.info = i || { found: [], catalog: [], dirs: ['?', '?'], server: {}, url: '', binary: false }; drawHead(); draw(); drawBar(); if (i && i.download && i.download.active) pollDl(); if (i && i.install && i.install.active) pollInst(); });

    // V50 AI Upgrades: @tab multi-tab context picker, 1-click Summarize Page & Help Me Write
    var toolsBar = $('aichips');
    if (toolsBar && !toolsBar.querySelector('#aiv50')) {
      var bar = document.createElement('div');
      bar.id = 'aiv50';
      bar.style.cssText = 'display:flex;gap:5px;flex-wrap:wrap;margin-top:4px';
      bar.innerHTML =
        '<button type="button" class="aiact" id="ai-sum" title="Summarize current page">Summarize page</button>' +
        '<button type="button" class="aiact" id="ai-at" title="Attach open tabs (@tab)">@tab</button>' +
        '<button type="button" class="aiact" id="ai-hmw" title="Help me write / rewrite">Help me write</button>';
      toolsBar.appendChild(bar);
      $('ai-sum').onclick = function () {
        $('aiq').value = 'Summarize the active page into key bullet points and main takeaways.';
        $('aisend').click();
      };
      $('ai-at').onclick = function () {
        w.sps.send('taskList').then(function (tabs) {
          tabs = tabs || [];
          var pick = tabs.slice(0, 8).map(function (t) { return '- ' + (t.title || 'Tab') + ' (' + (t.url || '') + ')'; }).join('\n');
          if (!pick) pick = '(No open tabs found)';
          $('aiq').value = ($('aiq').value ? $('aiq').value + '\n' : '') + 'Context from open tabs:\n' + pick + '\n';
          $('aiq').focus();
        }).catch(function () { $('aiq').value += ' @tab '; $('aiq').focus(); });
      };
      $('ai-hmw').onclick = function () {
        var curTxt = $('aiq').value.trim();
        $('aiq').value = curTxt ? ('Rewrite this clearly, concisely, and professionally:\n\n' + curTxt) : 'Help me write a clear, concise message about: ';
        $('aiq').focus();
      };
    }

    drawHead(); draw(); drawBar(); syncBusyUi();
    checkTerms();
  }
  w.SPSAIPanel = { mount: mount, _state: state };
})(window);
