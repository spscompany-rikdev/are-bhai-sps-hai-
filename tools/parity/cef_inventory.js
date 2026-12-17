const { chromium } = require('playwright'); const path=require('path'); const fs=require('fs');
(async()=>{const b=await chromium.launch(); const out={};
 const mk=async(file)=>{const p=await b.newPage({viewport:{width:1400,height:900}});await p.addInitScript(()=>{window.cefQuery=o=>{setTimeout(()=>o.onSuccess('{}'),0);return 1}});await p.goto('file://'+path.resolve('ui/'+file));await p.waitForTimeout(400);return p};
 let p=await mk('chrome.html'); out.palette=await p.evaluate(()=>CMDS.map(c=>c[0]));
 p=await mk('panel.html'); out.panelRows=await p.evaluate(()=>{const t=document.body.innerHTML;return [...t.matchAll(/<b>([^<]{3,60})<\/b>|class="t">([^<]{3,60})</g)].map(m=>m[1]||m[2])});
 out.panelText=await p.evaluate(()=>document.body.innerText);
 const dir=fs.mkdtempSync(path.join(require('os').tmpdir(),'sps-cef-inv-'));fs.writeFileSync(path.join(dir,'cef_runtime.json'),JSON.stringify(out,null,1));console.log(out.palette.length);await b.close()})()
