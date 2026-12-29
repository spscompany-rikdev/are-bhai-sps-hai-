/* Unit tests for DOM/accessibility bounding-box first click & Vision fallback logic */
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const AI = require(path.join(__dirname, '..', 'ui', 'assets', 'ai.js'));

let passed = 0;
function check(name, fn) {
  fn();
  console.log('ok  ', name);
  passed++;
}

// 1. scaleVisionPoint: downscaled image -> CSS viewport
check('scaleVisionPoint scales downscaled 1024x576 image to 1920x1080 viewport', () => {
  const pt = AI.scaleVisionPoint(512, 288, 1024, 576, 1920, 1080);
  assert.deepStrictEqual(pt, { x: 960, y: 540 });
});

check('scaleVisionPoint scales HiDPI 2x screenshot to CSS viewport', () => {
  const pt = AI.scaleVisionPoint(400, 200, 2560, 1440, 1280, 720);
  assert.deepStrictEqual(pt, { x: 200, y: 100 });
});

check('scaleVisionPoint handles normalized 0..1 coordinates', () => {
  const pt = AI.scaleVisionPoint(0.5, 0.25, 1024, 576, 1280, 720);
  assert.deepStrictEqual(pt, { x: 640, y: 180 });
});

check('scaleVisionPoint clamps out-of-bounds coordinates safely inside viewport', () => {
  assert.deepStrictEqual(AI.scaleVisionPoint(-50, 5000, 1000, 1000, 1280, 720), { x: 1, y: 719 });
});

check('scaleVisionPoint returns null on invalid coordinates', () => {
  assert.strictEqual(AI.scaleVisionPoint(NaN, 10, 1000, 1000, 1000, 1000), null);
  assert.strictEqual(AI.scaleVisionPoint('abc', 10, 1000, 1000, 1000, 1000), null);
});

// 2. shouldUseVisionFallback: DOM-first gating for speed & 16GB RAM
const richDom = [
  'URL: https://example.com',
  'TITLE: Example',
  'VIEWPORT: 1280x720 DPR=1.00 ZOOM=1 SCROLL=0%',
  '#1 input[text] "Search" @(400,40 300x36)',
  '#2 button "Submit" @(580,40 80x36)',
  '#3 a "Home" @(100,40 60x28) -> /',
  '#4 button "Menu" @(1200,40 44x44)'
].join('\n');

check('DOM-first skips screenshot when rich DOM snapshot is available', () => {
  assert.strictEqual(AI.shouldUseVisionFallback('click Submit button', richDom, false, 0), false);
});

check('Vision fallback activates when previous DOM step failed or was occluded', () => {
  assert.strictEqual(AI.shouldUseVisionFallback('click Submit button', richDom, true, 1), true);
});

check('Vision fallback activates on sparse DOM / canvas-only pages', () => {
  const sparse = 'URL: https://game.example\nTITLE: Canvas\nVIEWPORT: 1280x720\n#1 button "Mute" @(20,20 24x24)';
  assert.strictEqual(AI.shouldUseVisionFallback('click start', sparse, false, 0), true);
});

check('Vision fallback activates when user explicitly asks for screenshot/visual/canvas/popup', () => {
  assert.strictEqual(AI.shouldUseVisionFallback('take a look at the screen visually', richDom, false, 0), true);
  assert.strictEqual(AI.shouldUseVisionFallback('click the red icon inside the canvas', richDom, false, 0), true);
  assert.strictEqual(AI.shouldUseVisionFallback('dismiss the popup', richDom, false, 0), true);
});

// 3. Static checks for key upgraded features inside ai.js
const aiSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai.js'), 'utf8');
check('page_snapshot includes VIEWPORT/DPR/ZOOM, a11y label, bbox and occlusion checks', () => {
  assert.ok(aiSrc.includes('VIEWPORT:'));
  assert.ok(aiSrc.includes('aria-labelledby'));
  assert.ok(aiSrc.includes('e.labels'));
  assert.ok(aiSrc.includes('[occluded]'));
  assert.ok(aiSrc.includes('elementFromPoint'));
});

check('ai_click uses instant scrollIntoView, bbox clamping and occlusion probing', () => {
  assert.ok(aiSrc.includes("behavior:'instant'"));
  assert.ok(aiSrc.includes('occluded by '));
  assert.ok(aiSrc.includes('probes'));
});

check('shrinkScreenshot degrades gracefully without DOM', async () => {
  const res = await AI.shrinkScreenshot('data:image/jpeg;base64,AAAA', 1024, 0.65);
  assert.strictEqual(res.dataUrl, 'data:image/jpeg;base64,AAAA');
});


check('no hardcoded SITE_SHORTCUTS or SPECIFIC_SHORTCUTS bypass remains in Session.prototype.send', () => {
  const sendIdx = aiSrc.indexOf('Session.prototype.send = async function');
  assert.ok(sendIdx > 0);
  const sendBody = aiSrc.slice(sendIdx);
  assert.ok(!sendBody.includes('SITE_SHORTCUTS'));
  assert.ok(!sendBody.includes('SPECIFIC_SHORTCUTS'));
});

check('page_snapshot tags generic HTML/ARIA landmarks ([SIDEBAR], [MAIN], [HEADER], [NAV])', () => {
  assert.ok(aiSrc.includes("lm='SIDEBAR'"));
  assert.ok(aiSrc.includes("lm='HEADER'"));
  assert.ok(aiSrc.includes("lm='NAV'"));
  assert.ok(aiSrc.includes("lm='MAIN'"));
});

check('autonomous agentSys includes web_search and landmark counting guidance', () => {
  assert.ok(aiSrc.includes('- web_search(query):'));
  assert.ok(aiSrc.includes('region tags [SIDEBAR], [MAIN], [HEADER], and [NAV]'));
  assert.ok(aiSrc.includes('stepI < 20'));
});


check('pickHandover routes web search and DOM actions to Qwen2.5-Coder 7B, visual tasks to Vision 3B', () => {
  assert.strictEqual(AI.pickHandover('open YouTube and click the fourth video').id, 'qwen2.5-coder-7b');
  assert.strictEqual(AI.pickHandover('search the web for official docs and open it').id, 'qwen2.5-coder-7b');
  assert.strictEqual(AI.pickHandover('play the fifth video in the sidebar').id, 'qwen2.5-coder-7b');
  assert.strictEqual(AI.pickHandover('take a screenshot and look at the screen visually').id, 'qwen2.5-vl-3b');
  assert.strictEqual(AI.pickHandover('plan the strategy for this task').id, 'deepseek-r1-1.5b');
});


check('ai_panel.js Do Live dropdown includes Qwen2.5-Coder alongside 3B and 7B Vision models', () => {
  const panelSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai_panel.js'), 'utf8');
  assert.ok(panelSrc.includes('isDoLiveModel'));
  assert.ok(panelSrc.includes('qwen2\\.5-coder'));
  assert.ok(panelSrc.includes('isVl37(s)'));
  assert.ok(panelSrc.includes('i.found.filter(function (f) { return isDoLiveModel(f.file); })'));
});


check('ai_panel.js respects manual model switching (userPicked prevents autoPrepare overwrite)', () => {
  const panelSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai_panel.js'), 'utf8');
  assert.ok(panelSrc.includes('state.userPicked'));
  assert.ok(panelSrc.includes('if (!opts.auto && state.userPicked && curInstalled)'));
  assert.ok(panelSrc.includes("$('aimodel').disabled = isAuto();"));
  assert.ok(panelSrc.includes('Will switch to '));
  assert.ok(panelSrc.includes("S.sessionModel = ''"));
});


check('do_live Vision model always cross-checks DOM + 768px screenshot and emits image preview', () => {
  assert.ok(aiSrc.includes("var _isVis = (mode === 'do_live') && _hasVisModel;"));
  assert.ok(aiSrc.includes('shrinkScreenshot(_cap.dataUrl, 768, 0.55)'));
  assert.ok(aiSrc.includes('shrinkScreenshot(cap.dataUrl, 768, 0.55)'));
  assert.ok(aiSrc.includes('image: _shrunk.dataUrl'));
  assert.ok(aiSrc.includes('Dual DOM + Vision check:'));
  assert.ok(aiSrc.includes("_trEv.image = String(res.image)"));
});

check('ai_panel.js renders workflow screenshot preview safely and strips image on saveChat', () => {
  const panelSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai_panel.js'), 'utf8');
  assert.ok(panelSrc.includes('ag-step-img'));
  assert.ok(panelSrc.includes('if (e.image && /^data:image\\//i.test(String(e.image))) s.image = String(e.image);'));
  assert.ok(panelSrc.includes('delete cp.image;'));
  assert.ok(panelSrc.includes("take_screenshot: 'Capturing screen'"));
  assert.ok(panelSrc.includes("ai_vision_click: 'Clicking visually'"));
});


check('ai_click blocks risky/destructive actions and agentSys includes go_back recovery rule', () => {
  assert.ok(aiSrc.includes('blocked: risky action'));
  assert.ok(aiSrc.includes('delete account|close account|permanently delete'));
  assert.ok(aiSrc.includes('pay now|buy now|place order|confirm purchase'));
  assert.ok(aiSrc.includes('Recovery rule: Verify the page updated as expected after each click.'));
  assert.ok(aiSrc.includes('immediately call go_back()'));
});

check('localai.cc probes GPU across Windows, macOS (Apple Silicon Metal), and Linux (NVIDIA/sysfs/lspci)', () => {
  const locSrc = fs.readFileSync(path.join(__dirname, '..', 'cpp', 'localai.cc'), 'utf8');
  assert.ok(locSrc.includes('nvidia-smi --query-gpu=name,memory.total'));
  assert.ok(locSrc.includes('Win32_VideoController'));
  assert.ok(locSrc.includes('system_profiler SPDisplaysDataType'));
  assert.ok(locSrc.includes('mem_info_vram_total'));
  assert.ok(locSrc.includes('lspci'));
});


check('SmolVLM2-2.2B-Instruct-Agentic-GUI (Q4_K_M, Q8_0, mmproj) is in SPS_CATALOG and auto-loaded in localai.cc', () => {
  const ids = AI.SPS_CATALOG.map(c => c.id);
  assert.ok(ids.includes('smolvlm2-2.2b-gui-q4'));
  assert.ok(ids.includes('smolvlm2-2.2b-gui-q8'));
  assert.ok(ids.includes('smolvlm2-2.2b-gui-mmproj'));
  assert.ok(aiSrc.includes('smolvlm|agentic-gui|llava'));
  const locSrc = fs.readFileSync(path.join(__dirname, '..', 'cpp', 'localai.cc'), 'utf8');
  assert.ok(locSrc.includes('SmolVLM2-2.2B-Instruct-Agentic-GUI-mmproj-f16.gguf'));
});

check('ai_panel.js shows all Vision models (UI-TARS, SmolVLM2, Qwen2.5-VL) in the Do Live dropdown', () => {
  const panelSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai_panel.js'), 'utf8');
  assert.ok(panelSrc.includes('smolvlm|agentic-gui'));
  assert.ok(panelSrc.includes('More Vision models (download in Models)'));
  assert.ok(panelSrc.includes('btn = /mmproj/i.test(String(m.file ||'));
});


check('every Vision model has a matching mmproj download card and localai.cc uses 16-channel fast download', () => {
  const ids = AI.SPS_CATALOG.map(c => c.id);
  assert.ok(ids.includes('qwen2.5-vl-3b-mmproj'));
  assert.ok(ids.includes('qwen2.5-vl-7b-mmproj'));
  assert.ok(ids.includes('smolvlm2-2.2b-gui-mmproj'));
  assert.ok(ids.includes('ui-tars-1.5-7b-mmproj'));
  assert.ok(ids.includes('ui-tars-2b-sft-mmproj'));
  const locSrc = fs.readFileSync(path.join(__dirname, '..', 'cpp', 'localai.cc'), 'utf8');
  assert.ok(locSrc.includes('constexpr int kModelChunks = 16;'));
  assert.ok(locSrc.includes('UI-TARS-1.5-7B.mmproj-Q8_0.gguf'));
  assert.ok(locSrc.includes('mmproj-UI-TARS-2B-SFT-f16.gguf'));
});


check('parseToolCalls parses multi-action batches (fenced blocks, JSON array, aliases) and caps at 4', () => {
  const multiFence = [
    '```tool',
    '{"name":"open_url","args":{"url":"https://youtube.com"}}',
    '```',
    '```tool',
    '{"name":"wait_seconds","args":{"seconds":2}}',
    '```',
    '```tool',
    '{"name":"click","args":{"target":"5"}}',
    '```'
  ].join('\n');
  const b1 = AI.parseToolCalls(multiFence);
  assert.strictEqual(b1.length, 3);
  assert.strictEqual(b1[0].name, 'open_url');
  assert.strictEqual(b1[1].name, 'wait_seconds');
  assert.strictEqual(b1[2].name, 'ai_click');

  const arrBatch = '```tool\n[{"name":"ai_type","args":{"target":"1","value":"cats"}},{"name":"press","args":{"key":"Enter"}},{"name":"wait_seconds","args":{"seconds":1}},{"name":"ai_click","args":{"target":"3"}},{"name":"scroll","args":{"direction":"down"}}]\n```';
  const b2 = AI.parseToolCalls(arrBatch);
  assert.strictEqual(b2.length, 4);
  assert.strictEqual(b2[1].name, 'ai_press_key');

  assert.ok(aiSrc.includes('Batching: You may chain up to 4 safe actions in one turn'));
  assert.ok(aiSrc.includes("if (res.status !== 'ok') break;"));
});


check('custom models folder (aiSetModelsDir) defaults to browser models folder and exposes Change/Reset buttons', () => {
  const locSrc = fs.readFileSync(path.join(__dirname, '..', 'cpp', 'localai.cc'), 'utf8');
  assert.ok(locSrc.includes('if (cmd == "aiSetModelsDir")'));
  assert.ok(locSrc.includes('default_mdir = data_dir_ + "/local_ai/models"'));
  assert.ok(locSrc.includes('models_dir'));
  const panelSrc = fs.readFileSync(path.join(__dirname, '..', 'ui', 'assets', 'ai_panel.js'), 'utf8');
  assert.ok(panelSrc.includes('Change folder'));
  assert.ok(panelSrc.includes('Reset default'));
  assert.ok(panelSrc.includes("w.sps.send('aiSetModelsDir'"));
});

console.log(`${passed} DOM/Vision checks passed`);
