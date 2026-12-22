/* Side-panel pages: downloads, passwords, privacy, reading list, more, settings. Uses globals from panel.html ($, send, esc, toast, icon, row, bindRows, show). */
function fmtBytes(n){if(!n||n<0)return"";var u=["B","KB","MB","GB"],i=0;while(n>=1024&&i<3){n/=1024;i++}return n.toFixed(i?1:0)+" "+u[i]}
function sw(k,on){return'<div class="row" data-k="'+k+'"><span class="t">'+LABELS[k]+'</span><div class="sw '+(on?'on':'')+'"></div></div>'}
function bindSw(root){(root||$("main")).querySelectorAll("[data-k]").forEach(function(r){r.onclick=function(){var k=r.dataset.k;SET[k]=!SET[k];r.querySelector(".sw").classList.toggle("on",!!SET[k]);send("setSetting",{key:k,value:SET[k]})}})}
/* In-panel dialogs: the browser never shows native alert/confirm/prompt for its own UI. */
function modal(inner,wire){return new Promise(function(res){var o=document.createElement("div");o.style.cssText="position:fixed;inset:0;background:rgba(0,0,0,.35);display:grid;place-items:center;z-index:50;padding:16px";o.innerHTML='<div class="card" style="width:100%;max-width:340px;box-shadow:var(--shadow);background:var(--bar)">'+inner+'</div>';document.body.appendChild(o);wire(o,function(v){o.remove();res(v)})})}
function uiConfirm(msg){return modal('<div style="margin-bottom:12px;white-space:pre-wrap">'+esc(msg)+'</div><div style="display:flex;gap:8px;justify-content:flex-end"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>OK</button></div>',function(o,done){o.querySelector("[data-n]").onclick=function(){done(false)};o.querySelector("[data-y]").onclick=function(){done(true)};o.querySelector("[data-y]").focus()})}
function uiPrompt(msg,def,secret){return modal('<div style="margin-bottom:8px;white-space:pre-wrap">'+esc(msg)+'</div><input type="'+(secret?"password":"text")+'" value="'+esc(def||"")+'"><div style="display:flex;gap:8px;justify-content:flex-end;margin-top:12px"><button class="ghost" data-n>Cancel</button><button class="primary" data-y>OK</button></div>',function(o,done){var i=o.querySelector("input");o.querySelector("[data-n]").onclick=function(){done(null)};o.querySelector("[data-y]").onclick=function(){done(i.value)};i.onkeydown=function(e){if(e.key==="Enter")done(i.value);if(e.key==="Escape")done(null)};i.focus()})}
function ask(msg,fn){uiConfirm(msg).then(function(y){if(y)fn()})}

/* ---------- downloads (real-time speed/ETA, filters, multiselect) ---------- */
var dlSig="",dlFilter="all",dlQuery="",dlCache=[],dlML=null;
function fmtEta(s){if(s==null||s<0)return"";if(s<60)return Math.ceil(s)+"s left";if(s<3600)return Math.floor(s/60)+"m "+Math.floor(s%60)+"s left";return Math.floor(s/3600)+"h "+Math.floor((s%3600)/60)+"m left"}
function dlLine(d){
  if(d.state==="progress"){
    var p=d.percent>=0?d.percent:(d.total>0?Math.round((d.bytes*100)/d.total):-1);
    var parts=[p>=0?p+"%":"Downloading"];
    if(d.total>0)parts.push(fmtBytes(d.bytes)+" / "+fmtBytes(d.total));
    else if(d.bytes>0)parts.push(fmtBytes(d.bytes));
    if(d.speedBps>0)parts.push(fmtBytes(d.speedBps)+"/s");
    var eta=fmtEta(d.etaSec);if(eta)parts.push(eta);
    if(d.autoOpen)parts.push("Opening when complete…");
    return parts.join(" \u00b7 ");
  }
  if(d.state==="paused")return(d.queued?"Queued":"Paused")+(d.total>0?" \u00b7 "+fmtBytes(d.bytes)+" / "+fmtBytes(d.total):(d.bytes>0?" \u00b7 "+fmtBytes(d.bytes):""))+(d.autoOpen?" \u00b7 Opening when complete…":"");
  if(d.state==="done")return"Done"+(d.total>0?" \u00b7 "+fmtBytes(d.total):(d.bytes>0?" \u00b7 "+fmtBytes(d.bytes):""));
  if(d.state==="failed")return"Failed"+(d.why?" \u00b7 "+d.why:"");
  return"Cancelled";
}
function dlStatsText(L){
  var act=0,spd=0,tot=0;
  L.forEach(function(d){if(d.state==="progress"){act++;spd+=(d.speedBps||0)}tot+=(d.bytes||d.total||0)});
  return L.length+" file"+(L.length===1?"":"s")+(act?" \u00b7 "+act+" active"+(spd>0?" ("+fmtBytes(spd)+"/s)":""):"")+(tot>0?" \u00b7 "+fmtBytes(tot)+" total":"");
}
function drawDownloads(L){
  L=L||[];dlCache=L;
  var q=dlQuery.toLowerCase();
  var vis=L.slice().reverse().filter(function(d){
    if(dlFilter==="progress"&&d.state!=="progress")return false;
    if(dlFilter==="done"&&d.state!=="done")return false;
    if(dlFilter==="paused"&&d.state!=="paused"&&d.state!=="failed"&&d.state!=="canceled")return false;
    if(q&&((d.name||"")+" "+(d.url||"")).toLowerCase().indexOf(q)<0)return false;
    return true;
  });
  var visSig=vis.map(function(d){return d.id+"|"+d.state+"|"+(d.scan||"")+"|"+(d.queued?1:0)+"|"+(d.autoOpen?1:0)}).join(",");
  var allSig=L.map(function(d){return d.id+"|"+d.state+"|"+(d.scan||"")+"|"+(d.queued?1:0)+"|"+(d.autoOpen?1:0)}).join(",");
  var sig=visSig+"||"+allSig+"||"+dlFilter+"||"+dlQuery;
  var stEl=$("main").querySelector("[data-dlstats]");
  if(stEl)stEl.textContent=dlStatsText(L);
  if(sig===dlSig&&$("dll")&&(vis.length===0||$("dll").querySelector("[data-pct]"))){
    vis.forEach(function(d){
      var p=d.percent>=0?d.percent:(d.total>0?Math.round((d.bytes*100)/d.total):0);
      var bar=$("dll").querySelector('[data-bar="'+d.id+'"]');if(bar)bar.style.width=Math.max(2,Math.min(100,p))+"%";
      var t=$("dll").querySelector('[data-pct="'+d.id+'"]');if(t&&(d.state==="progress"||d.state==="paused"))t.textContent=dlLine(d);
    });
    return;
  }
  dlSig=sig;
  var activeFocus=$("dlq")&&document.activeElement===$("dlq");
  var chip=function(id,lbl){return'<button class="'+(dlFilter===id?"primary":"ghost")+'" data-dlf="'+id+'" style="height:26px;padding:0 10px;font-size:12px">'+lbl+'</button>'};
  var head='<div class="card" style="padding:10px 12px;margin-bottom:8px">'+
    '<div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-bottom:8px">'+
    '<b style="flex:1">Downloads</b><span class="mut" data-dlstats style="font-size:12px">'+esc(dlStatsText(L))+'</span></div>'+
    '<div style="display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px">'+
    chip("all","All ("+L.length+")")+
    chip("progress","Active ("+L.filter(function(d){return d.state==="progress"}).length+")")+
    chip("done","Completed ("+L.filter(function(d){return d.state==="done"}).length+")")+
    chip("paused","Paused/Failed ("+L.filter(function(d){return d.state==="paused"||d.state==="failed"||d.state==="canceled"}).length+")")+
    '</div>'+
    '<div style="display:flex;gap:6px;align-items:center">'+
    '<input type="search" id="dlq" value="'+esc(dlQuery)+'" placeholder="Filter downloads by name or site…" style="flex:1;margin:0">'+
    '<button class="ghost" id="dlfld" title="Open Downloads folder">'+icon("folder",14)+'</button>'+
    (L.some(function(d){return d.state!=="progress"&&d.state!=="paused"})?'<button class="ghost" id="dlclr">Clear finished</button>':'')+
    '</div></div><div id="dll"></div>';
  $("main").innerHTML=head;
  var rowsHtml=vis.length?vis.map(function(d){
    var st=dlLine(d);
    var p=d.percent>=0?d.percent:(d.total>0?Math.round((d.bytes*100)/d.total):0);
    var btn=function(a,i,t){return'<button class="btn-i" data-dl="'+a+'" data-id="'+d.id+'" title="'+t+'">'+icon(i,16)+'</button>'};
    var acts=d.state==="progress"?btn("dlPause","pause","Pause")+btn("dlCancel","close","Cancel"):d.state==="paused"?btn("dlResume","play","Resume")+btn("dlCancel","close","Cancel"):d.state==="done"?btn("dlOpen","external","Open")+btn("dlShow","folder","Show in folder")+btn("dlDelete","trash","Delete file")+btn("dlRemove","close","Remove from list"):btn("dlRetry","reload","Retry")+btn("dlRemove","close","Remove from list");
    var host=(d.url.split("/")[2]||"");
    var scanTxt=({clean:' · <span style="color:var(--ok)">virus scan: clean</span>',scanning:' · scanning…',threat:' · <b style="color:var(--bad)">virus found</b>',failed:'',unavailable:' · no virus scanner on this system',warning:' · <b style="color:var(--warn,#b26a00)">scan: check this file</b>',checked:' · content scan: clean',trusted:' · trusted site, not scanned'}[d.scan]||"");
    return'<div class="row card" data-id="'+d.id+'" style="padding:10px 12px;margin-bottom:6px;align-items:flex-start">'+
      '<div style="flex:1;min-width:0">'+
      '<div style="display:flex;align-items:center;gap:8px"><span style="flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-weight:600">'+esc(d.name)+'</span>'+acts+'</div>'+
      (d.state==="progress"||d.state==="paused"?'<div style="height:5px;border-radius:3px;background:var(--line);margin:8px 0 4px;overflow:hidden"><div data-bar="'+d.id+'" style="height:100%;width:'+Math.max(2,Math.min(100,p))+'%;background:var(--acc);transition:width .18s"></div></div>':'')+
      '<div class="mut" style="font-size:12px;margin-top:2px"><span data-pct="'+d.id+'">'+esc(st)+'</span>'+(host?' · '+esc(host):'')+scanTxt+'</div>'+
      '</div></div>';
  }).join(""):'<div class="mut" style="padding:8px 2px">'+(L.length?"No downloads match this filter.":"No downloads yet. Files you download appear here. Programs (.exe, .msi…) get a warning first.")+'</div>';
  $("dll").innerHTML=rowsHtml;
  if(dlML)try{dlML.destroy()}catch(e){}
  dlML=SPSMulti.attach($("dll"),{
    onOpen:function(id){var d=dlCache.filter(function(x){return String(x.id)===String(id)})[0];if(!d)return;if(d.state==="done")send("dlOpen",{id:+id});else if(d.state==="progress"||d.state==="paused")send("dlAutoOpen",{id:+id}).then(function(r){toast(r&&r.autoOpen?"Will open when complete":"Auto-open cancelled");return send("dlList")}).then(function(L){dlSig="";if(cur==="downloads")drawDownloads(L||[])})},
    actions:[
      {id:"pause",label:"Pause",run:function(ids){Promise.all(ids.map(function(i){return send("dlPause",{id:+i}).catch(function(){})})).then(function(){send("dlList").then(drawDownloads)})}},
      {id:"resume",label:"Resume",run:function(ids){Promise.all(ids.map(function(i){return send("dlResume",{id:+i}).catch(function(){})})).then(function(){send("dlList").then(drawDownloads)})}},
      {id:"cancel",label:"Cancel",run:function(ids){Promise.all(ids.map(function(i){return send("dlCancel",{id:+i}).catch(function(){})})).then(function(){send("dlList").then(drawDownloads)})}},
      {id:"copy",label:"Copy URLs",run:function(ids){var m={};dlCache.forEach(function(d){m[String(d.id)]=d.url});navigator.clipboard.writeText(ids.map(function(i){return m[String(i)]||""}).filter(Boolean).join("\n")).then(function(){toast("Copied "+ids.length+" URL(s)")})}},
      {id:"remove",label:"Remove",run:function(ids){Promise.all(ids.map(function(i){return send("dlRemove",{id:+i}).catch(function(){})})).then(function(){toast("Removed "+ids.length);send("dlList").then(drawDownloads)})}},
      {id:"del",label:"Delete files",run:function(ids){ask("Delete "+ids.length+" selected file(s) from your computer?",function(){Promise.all(ids.map(function(i){return send("dlDelete",{id:+i}).catch(function(){})})).then(function(){toast("Deleted "+ids.length+" file(s)");send("dlList").then(drawDownloads)})})}}
    ]
  });
  $("main").querySelectorAll("[data-dlf]").forEach(function(b){b.onclick=function(){dlFilter=b.dataset.dlf;dlSig="";drawDownloads(dlCache)}});
  var qi=$("dlq");if(qi){qi.oninput=function(){dlQuery=this.value;dlSig="";drawDownloads(dlCache)};if(activeFocus){qi.focus();qi.setSelectionRange(qi.value.length,qi.value.length)}}
  var fl=$("dlfld");if(fl)fl.onclick=function(){send("dlOpenFolder")};
  $("dll").querySelectorAll("[data-dl]").forEach(function(b){b.onclick=function(e){e.stopPropagation();e.preventDefault();var a=b.dataset.dl,did=+b.dataset.id;var run=function(){send(a,{id:did}).then(function(){if(a==="dlRemove"||a==="dlDelete"||a==="dlPause"||a==="dlResume"||a==="dlCancel"||a==="dlRetry"){dlSig="";return send("dlList").then(function(L){if(cur==="downloads")drawDownloads(L||[])})}}).catch(function(err){toast((err&&err.message)||"Download action failed")})};if(a==="dlDelete")ask("Delete this file from your computer?",run);else run()}});
  var c=$("dlclr");if(c)c.onclick=function(){var chain=Promise.resolve();L.filter(function(d){return d.state!=="progress"&&d.state!=="paused"}).forEach(function(d){chain=chain.then(function(){return send("dlRemove",{id:d.id})})});chain.then(function(){send("dlList").then(drawDownloads)})};
}
var dlPollT=0;
function stopDlPoll(){if(dlPollT){clearInterval(dlPollT);dlPollT=0}}
function startDlPoll(){stopDlPoll();dlPollT=setInterval(function(){if(cur!=="downloads"){stopDlPoll();return}if(dlCache.some(function(d){return d.state==="progress"||d.state==="paused"}))send("dlList").then(function(L){if(cur==="downloads")drawDownloads(L||[])})},500)}
function vDownloads(){dlSig="";dlFilter="all";dlQuery="";send("dlList").then(function(L){drawDownloads(L||[]);startDlPoll()})}
sps.on("downloads",function(L){if(cur==="downloads")drawDownloads(L)});

/* ---------- passwords ---------- */
function parseCsv(t){var rows=[],r=[],f="",q=false;for(var i=0;i<t.length;i++){var c=t[i];if(q){if(c==='"'){if(t[i+1]==='"'){f+='"';i++}else q=false}else f+=c}else if(c==='"')q=true;else if(c===","){r.push(f);f=""}else if(c==="\n"||c==="\r"){if(c==="\r"&&t[i+1]==="\n")i++;r.push(f);f="";if(r.length>1||r[0]!=="")rows.push(r);r=[]}else f+=c}if(f!==""||r.length){r.push(f);rows.push(r)}return rows}
var LEGACY='<div class="card" id="legacy"><b>Passwords from the earlier version</b><div class="mut" style="margin:6px 0">They are still protected by your old master password. Type it once to move them into this password manager.</div><input type="password" id="lm" class="pwi" placeholder="Old master password"><div style="margin-top:8px"><button class="primary" id="lgo">Move my passwords</button></div></div>';
var LOCKMSG={too_short:"The password must have at least 6 characters.",too_long:"The password is too long (256 characters at most).",needs_code:"The code is too old or was not checked. Start again.",locked:"Unlock the password manager first.",not_allowed:"This needs a code. Use Forgot password.",internal:"Something went wrong. Try again."};
function waitText(n){return"Too many wrong tries. Wait "+n+" second"+(n===1?"":"s")+"."}
function lockErr(r){if(!r)return"Something went wrong.";if(r.error==="wait"||r.result==="wait")return waitText(r.wait);if(r.error==="wrong"||r.result==="wrong")return"Wrong password."+(r.wait>0?" "+waitText(r.wait):"");return LOCKMSG[r.error]||"Something went wrong."}
/* One-time code: it arrives as a notification on this computer (never on this page). Resolves true once the right code was typed. */
function codeFlow(title,intro){return new Promise(function(done){
  $("main").innerHTML='<div class="card"><b>'+esc(title)+'</b><div class="mut" style="margin:6px 0">'+intro+'</div><div id="cstep"><button class="primary" id="csend">Send me a code</button></div><div class="mut" id="cmsg" style="margin-top:8px"></div><div style="margin-top:10px"><button class="ghost" id="ccancel">Cancel</button></div></div>';
  function msg(m,bad){var e=$("cmsg");e.textContent=m;e.style.color=bad?"var(--bad)":""}
  function showInput(){$("cstep").innerHTML='<input type="text" inputmode="numeric" maxlength="6" id="ccode" class="pwi" placeholder="6-digit code" autocomplete="one-time-code"><div style="margin-top:8px;display:flex;gap:6px"><button class="primary" id="cok">Check code</button><button class="ghost" id="cnew">Send a new code</button></div>';
    $("cok").onclick=check;$("cnew").onclick=sendCode;$("ccode").onkeydown=function(e){if(e.key==="Enter")check()};$("ccode").focus()}
  function sendCode(){send("vaultCodeSend").then(function(r){
    if(r&&r.ok){if(!$("ccode"))showInput();msg("A code was sent as a notification on this computer. If you do not see it, open your notification centre.")}
    else if(r&&r.error==="no_notifier")msg("Notifications are turned off on this computer, so no code can be sent. Turn on notifications for SPS Browser and try again.",true);
    else if(r&&r.wait)msg("Please wait "+r.wait+" seconds before asking for a new code.",true);
    else msg("Could not send a code.",true)})}
  function check(){send("vaultCodeCheck",{code:$("ccode").value}).then(function(r){
    if(r&&r.ok){done(true);return}
    var m={wrong:"That code is not right. Try again.",expired:"The code is too old or was not sent. Press Send a new code.",locked:"Too many wrong tries. Press Send a new code."}[r&&r.result]||"That code is not right.";
    msg(m,true);if(r&&(r.result==="locked"||r.result==="expired")&&$("ccode"))$("ccode").value=""})}
  $("csend").onclick=sendCode;$("ccancel").onclick=function(){done(false)}})}
/* Two prompts for a new password, then save it (the code was checked just before). */
function chooseNew(){return uiPrompt("New password (6 or more characters):","",true).then(function(n){if(n===null)return false;
  return uiPrompt("Type the new password again:","",true).then(function(n2){if(n2===null)return false;if(n!==n2){toast("The two passwords are not the same");return false}
    return send("vaultSetPassword",{password:n}).then(function(r){if(r&&r.ok){toast("Password saved");return true}toast(lockErr(r));return false})})})}
function forgotFlow(){codeFlow("Forgot your password?","We will show a 6-digit code as a notification on this computer. With it the password lock is switched off. <b>Your saved passwords are kept.</b>").then(function(ok){
  if(!ok){vPass();return}
  send("vaultRemoveLock",{password:""}).then(function(r){
    if(!(r&&r.ok)){toast(lockErr(r));vPass();return}
    toast("The password lock is off. Your saved passwords are kept.");
    uiConfirm("Do you want to choose a new password now?").then(function(y){if(!y){vPass();return}chooseNew().then(vPass)})})})}
function vLocked(v){
  $("main").innerHTML='<div class="card"><b>Unlock passwords</b><input type="password" id="m1" placeholder="Password" class="pwi" style="margin-top:8px"><div style="margin-top:10px;display:flex;gap:8px;align-items:center"><button class="primary" id="un">Unlock</button><a href="#" id="fg">Forgot password?</a></div><div class="mut" id="ue" style="margin-top:6px">'+(v.damaged?"The password lock file is damaged. Use Forgot password to switch it off; your saved passwords are kept.":v.wait>0?esc(waitText(v.wait)):"")+'</div></div>';
  var go=function(){send("vaultUnlock",{password:$("m1").value}).then(function(r){if(r&&r.ok){if(r.problem)toast("Unlocked, but the saved passwords cannot be read");vPass()}else{$("ue").textContent=lockErr(r);$("m1").value="";$("m1").focus()}})};
  $("un").onclick=go;$("m1").onkeydown=function(e){if(e.key==="Enter")go()};$("fg").onclick=function(e){e.preventDefault();forgotFlow()};$("m1").focus()}
function vProblem(){
  $("main").innerHTML='<div class="card"><b>The saved passwords cannot be opened</b><div class="mut" style="margin:6px 0">The key that protects them is missing, damaged, or was made for a different Windows user or computer. Nothing was deleted or replaced. Copy the whole profile folder back, or sign in to the Windows account that saved them.</div><button class="ghost" id="rt">Try again</button></div>';
  $("rt").onclick=function(){vPass()}}
function lockCard(v){
  var h='<h2>Password lock</h2><div class="card">';
  if(!v.set)h+='<div class="mut" style="margin-bottom:8px">No password is set. Your saved passwords are encrypted on this computer with a key that only your Windows account can open (on other systems: a key file only you can read). Add a password if other people use this computer.</div><button class="ghost" id="lset">Set a password</button> ';
  else h+='<div class="mut" style="margin-bottom:8px">A password protects your saved passwords. Changing it needs a code that appears as a notification on this computer.</div><button class="ghost" id="lchg">Change password</button> <button class="ghost" id="lrm">Remove the lock</button> ';
  h+='<button class="ghost" id="del" style="color:var(--bad)">Delete everything</button></div>';
  $("main").insertAdjacentHTML("beforeend",h);
  var viaCode=function(title){codeFlow(title,"We will show a 6-digit code as a notification on this computer. This makes sure it is really you.").then(function(ok){if(!ok){vPass();return}chooseNew().then(vPass)})};
  if($("lset"))$("lset").onclick=function(){viaCode("Set a password")};
  if($("lchg"))$("lchg").onclick=function(){viaCode("Change your password")};
  if($("lrm"))$("lrm").onclick=function(){uiPrompt("Type your current password to remove the lock:","",true).then(function(pw){if(pw===null)return;send("vaultRemoveLock",{password:pw}).then(function(r){if(r&&r.ok)toast("The password lock is off");else toast(lockErr(r));vPass()})})};
  $("del").onclick=function(){var go=function(pw){send("vaultDestroy",{password:pw||""}).then(function(r){if(r&&r.ok===false){toast(lockErr(r));return}toast("Deleted");vPass()}).catch(function(e){toast(e.message)})};
    if(v.set)uiPrompt("This deletes ALL saved passwords for good. Type your password to confirm:","",true).then(function(pw){if(pw!==null)go(pw)});
    else ask("This deletes ALL saved passwords for good. Continue?",function(){go("")})};
  if($("lgo"))$("lgo").onclick=function(){send("vaultUpgrade",{master:$("lm").value}).then(function(r){if(r&&r.ok){toast("Moved "+r.added+" password"+(r.added===1?"":"s"));vPass()}else toast("Wrong master password.")}).catch(function(e){toast(e.message)})}}
function vPass(){
  send("vaultStatus").then(function(v){
    if(!v)return;
    if(v.set&&!v.unlocked){vLocked(v);return}
    if(v.problem||!v.open){vProblem();return}
    send("vaultList").then(function(L){
      var h=(v.legacy?LEGACY:'')+'<div style="display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px"><button class="primary" id="add">Add</button><button class="ghost" id="imp">Import CSV</button><button class="ghost" id="brc">Password checkup</button><button class="ghost" id="xp">Export</button><button class="ghost" id="ib">Import backup</button>'+(v.set?'<button class="ghost" id="lock">Lock</button>':'')+'</div>'+
        '<input type="file" id="file" accept=".csv,text/csv" hidden><input type="file" id="bfile" accept=".spspw,text/plain" hidden><div id="form"></div><input type="search" id="pq" placeholder="Search '+L.length+' passwords…" style="margin-bottom:6px"><div id="plist"></div><div id="bout"></div>';
      $("main").innerHTML=h;lockCard(v);
      function draw(q){q=(q||"").toLowerCase();$("plist").innerHTML=L.filter(function(e){return!q||(e.host+e.user).toLowerCase().indexOf(q)>=0}).map(function(e){return'<div class="row" style="cursor:default">'+icon("key",16)+'<span class="t"><b>'+esc(e.host)+'</b><br><span class="mut">'+esc(e.user||"(no username)")+'</span></span><button class="btn-i" data-a="show" data-id="'+e.id+'" title="Show / hide">'+icon("eye",16)+'</button><button class="btn-i" data-a="copy" data-id="'+e.id+'" title="Copy password (cleared after 30 s)">'+icon("copy",16)+'</button><button class="btn-i" data-a="edit" data-id="'+e.id+'" title="Edit">'+icon("edit",16)+'</button><button class="btn-i" data-a="rm" data-id="'+e.id+'" title="Delete">'+icon("trash",16)+'</button></div>'}).join("")||'<div class="mut" style="padding:8px">'+(L.length?"No match.":"No passwords saved yet. When you sign in on a website, SPS Browser offers to save it.")+'</div>'}
      draw("");$("pq").oninput=function(){draw(this.value)};
      $("plist").onclick=function(ev){var b=ev.target.closest("[data-a]");if(!b)return;var id=+b.dataset.id;
        if(b.dataset.a==="edit"){PwTools.edit(L.filter(function(x){return x.id===id})[0],vPass);return}
        if(b.dataset.a==="rm"){ask("Delete this saved password?",function(){send("vaultDelete",{id:id}).then(vPass)});return}
        send("vaultReveal",{id:id}).then(function(r){
          if(b.dataset.a==="copy"){navigator.clipboard.writeText(r.pass).then(function(){toast("Copied. Clipboard is cleared in 30 s.");setTimeout(function(){navigator.clipboard.writeText("").catch(function(){})},30000)});return}
          var row=b.closest(".row"),sp=row.querySelector(".t");if(sp.dataset.sh){sp.innerHTML=sp.dataset.sh;delete sp.dataset.sh}else{sp.dataset.sh=sp.innerHTML;sp.innerHTML=sp.innerHTML+'<br><code>'+esc(r.pass)+'</code>'}})};
      if($("lock"))$("lock").onclick=function(){send("vaultLock").then(vPass)};
      $("add").onclick=function(){PwTools.edit(null,vPass)};
      $("imp").onclick=function(){send("pickTextFile",{kind:"csv"}).then(function(r){if(r&&r.ok)importCsvText(r.text);else if(r&&!r.cancelled)toast(r.message||"Could not read the file")})};
      $("xp").onclick=function(){PwTools.exportDialog(!!v.set)};
      $("ib").onclick=function(){send("pickTextFile",{kind:"backup"}).then(function(r){if(r&&r.ok)PwTools.importBackupText(r.text,vPass);else if(r&&!r.cancelled)toast(r.message||"Could not read the file")})};
      $("bfile").onchange=function(){var f=this.files[0];this.value="";if(f)PwTools.importBackup(f,vPass)};
      function importCsvText(txt){(function(){var rows=parseCsv(String(txt));if(!rows.length){toast("Empty file");return}var hd=rows[0].map(function(x){return x.trim().toLowerCase()});
        var ix=function(names){for(var i=0;i<names.length;i++){var k=hd.indexOf(names[i]);if(k>=0)return k}return -1},iu=ix(["url","login_uri","origin","website","web site","hostname"]),in_=ix(["username","login_username","user","login","email"]),ip=ix(["password","login_password","pass"]);
        if(ip<0||iu<0){toast("Could not find url/username/password columns");return}
        var items=rows.slice(1).map(function(r){return{host:r[iu]||"",user:in_>=0?r[in_]||"":"",pass:r[ip]||""}}).filter(function(x){return x.host&&x.pass});
        send("vaultImport",{items:items}).then(function(r){toast("Imported "+r.added+" passwords. Delete the CSV file now: it is not encrypted.");vPass()})})()}
      $("brc").onclick=function(){PwTools.checkup($("bout"),L,function(e){PwTools.edit(e,vPass)});$("bout").scrollIntoView()};
})})}
/* ---------- privacy ---------- */
function vPriv(){
  Promise.all([send("stats"),send("getSettings"),send("cookieList"),send("permList")]).then(function(r){
    var st=r[0]||{},S2=r[1]||{},ck=r[2]||{domains:[],total:0},pm=r[3]||{};SET=S2;
    var h='<h2>Ad, tracker and malware blocker</h2><div class="card"><div style="display:flex;gap:18px;flex-wrap:wrap"><div><b style="font-size:22px">'+(st.blockedSession||0)+'</b><div class="mut">blocked this session</div></div><div><b style="font-size:22px">'+(st.blockedPage||0)+'</b><div class="mut">on this page</div></div></div>'+
      '<div class="mut" style="margin-top:8px">Lists: '+(st.adDomains||0).toLocaleString()+' ad/tracker domains · '+(st.threatDomains||0).toLocaleString()+' malware domains. Updated every 3 days from public lists (StevenBlack hosts, abuse.ch URLhaus). Downloading a list reveals only that you use SPS Browser to those servers.</div>'+
      '<div style="margin-top:10px;display:flex;gap:6px;flex-wrap:wrap"><button class="ghost" id="lr">Update lists now</button><button class="ghost" id="site">'+(st.siteBlockerOn?'Turn off for this site':'Turn on for this site')+'</button></div></div>';
    ["adblock","threat_protection","youtube_shield","block_third_cookies","do_not_track","https_only","block_popups","secure_dns"].forEach(function(k){h+=sw(k,S2[k])});
    h+='<h2>Clear browsing data</h2><div class="card"><select id="rng"><option value="hour">Last hour</option><option value="day">Last 24 hours</option><option value="week">Last 7 days</option><option value="month">Last 30 days</option><option value="all" selected>Everything</option></select><div style="margin:8px 0"><label><input type="checkbox" id="c1" checked> History</label><br><label><input type="checkbox" id="c2" checked> Cookies and site data</label><br><label><input type="checkbox" id="c3" checked> Cached files</label><br><label><input type="checkbox" id="c4"> Download list</label><label><input type="checkbox" id="c5"> Saved form entries</label></div><button class="primary" id="clr">Clear data</button></div>';
    h+='<h2>Cookies · '+ck.total+'</h2><div class="card">'+(ck.domains.length?ck.domains.sort(function(a,b){return b.count-a.count}).slice(0,25).map(function(d){return'<div class="row" style="cursor:default"><span class="t">'+esc(d.domain)+'</span><small>'+d.count+'</small><button class="btn-i" data-ck="'+esc(d.domain)+'" title="Delete cookies of this site">'+icon("trash",15)+'</button></div>'}).join("")+'<button class="ghost" id="ckall" style="margin-top:8px">Delete all cookies</button>':'<span class="mut">No cookies stored.</span>')+'</div>';
    var origins=Object.keys(pm);h+='<h2>Site permissions</h2><div class="card">'+(origins.length?origins.map(function(o){return Object.keys(pm[o]).map(function(l){return'<div class="row" style="cursor:default"><span class="t">'+esc(o)+'<br><span class="mut">'+esc(l)+': '+(pm[o][l]?"allowed":"blocked")+'</span></span><button class="btn-i" data-pm="'+esc(o)+'" data-l="'+esc(l)+'" title="Reset (ask again)">'+icon("close",15)+'</button></div>'}).join("")}).join(""):'<span class="mut">No saved decisions. When a site asks for camera, microphone, location or notifications, you decide and it is remembered here.</span>')+'</div>';
    h+='<h2>Safety check</h2><div class="card"><button class="primary" id="sc">Run safety check</button><div id="scr"></div></div>';
    $("main").innerHTML=h;bindSw();
    $("lr").onclick=function(){send("listsRefresh");toast("Updating lists…");setTimeout(vPriv,6000)};
    $("site").onclick=function(){send("adblockSite").then(function(){toast("Page reloading");setTimeout(vPriv,800)})};
    $("clr").onclick=function(){ask("Clear the selected data"+($("rng").value==="all"?" for everything":"")+"?",function(){send("clearData",{range:$("rng").value,history:$("c1").checked,cookies:$("c2").checked,cache:$("c3").checked,downloads:$("c4").checked,forms:$("c5").checked}).then(function(){toast("Cleared");setTimeout(vPriv,400)})})};
    $("main").querySelectorAll("[data-ck]").forEach(function(b){b.onclick=function(){send("cookieDelete",{domain:b.dataset.ck}).then(function(){vPriv()})}});
    var ca=$("ckall");if(ca)ca.onclick=function(){ask("Delete all cookies? You will be signed out of websites.",function(){send("cookieClear").then(vPriv)})};
    $("main").querySelectorAll("[data-pm]").forEach(function(b){b.onclick=function(){send("permRevoke",{origin:b.dataset.pm,label:b.dataset.l}).then(vPriv)}});
    $("sc").onclick=function(){send("trustInfo").then(function(t){send("vaultStatus").then(function(v){
      var ok=function(c,txt){return'<div class="row" style="cursor:default">'+icon(c?"check":"warn",16)+'<span class="t">'+txt+'</span></div>'};
      $("scr").innerHTML=ok(S2.adblock&&S2.threat_protection,"Ad, tracker and malware blocking is "+(S2.adblock&&S2.threat_protection?"on":"not fully on"))+ok(S2.https_only,"Only encrypted (https) connections "+(S2.https_only?"are preferred":"are not enforced"))+ok(S2.block_third_cookies,"Third-party cookies are "+(S2.block_third_cookies?"blocked":"allowed"))+ok(S2.block_popups,"Pop-ups are "+(S2.block_popups?"blocked":"allowed"))+ok(S2.check_for_updates,"Update check is "+(S2.check_for_updates?"on":"off"))+ok(v&&v.set,"Password manager lock "+(v&&v.set?"is on":"is off (anyone using this computer can open your saved passwords)"))+'<div class="mut" style="margin-top:6px">Protection score: <b>'+t.audit.score+' / 100</b>. Use the Breach check in Passwords to find leaked passwords.</div>'})})}})}

/* ---------- reading list ---------- */
function vReading(){
  store.get("reading",[]).then(function(L){
    var h='<div style="display:flex;gap:6px;margin-bottom:8px"><button class="primary" id="radd">Add this page</button>'+(L.length?'<button class="ghost" id="rclr">Clear</button>':'')+'</div>';
    h+=L.length?L.slice().reverse().map(function(x,i){return'<div class="row" data-id="'+esc(x.url)+'">'+icon("book",16)+'<span class="t">'+esc(x.title||x.url)+'</span><small>'+esc(x.url.split("/")[2]||"")+'</small></div>'}).join(""):'<div class="mut">Save pages to read later. They are kept only on this computer.</div>';
    $("main").innerHTML=h.replace('<div class="row"','<div id="rl"></div><div class="row"').replace(/(<div id="rl"><\/div>)(.*)$/,function(_,a,b){return'<div id="rl">'+b+'</div>'});
    SPSMulti.attach($("rl"),{onOpen:function(u){send("openUrl",{url:u})},actions:[
      {id:"del",label:"Delete",run:function(ids){var m={};ids.forEach(function(i){m[i]=1});store.set("reading",L.filter(function(x){return!m[x.url]})).then(vReading)}},
      {id:"open",label:"Open all",run:function(ids){ids.forEach(function(u){send("openUrl",{url:u,background:true})})}},
      {id:"copy",label:"Copy links",run:function(ids){navigator.clipboard.writeText(ids.join("\n")).then(function(){toast("Copied")})}}]});
    $("radd").onclick=function(){send("currentPage").then(function(p){if(!p||!/^https?:/.test(p.url)){toast("Open a web page first");return}if(L.some(function(x){return x.url===p.url})){toast("Already in the list");return}L.push({url:p.url,title:p.title});store.set("reading",L).then(function(){toast("Added");vReading()})})};
    var c=$("rclr");if(c)c.onclick=function(){store.set("reading",[]).then(vReading)}})}

/* ---------- more: page actions, notes, shortcuts ---------- */
var PAGE_JS={
  pip:"(function(){var v=[].slice.call(document.querySelectorAll('video')).sort(function(a,b){return b.clientWidth*b.clientHeight-a.clientWidth*a.clientHeight})[0];if(!v)return 'No video on this page.';if(document.pictureInPictureElement){document.exitPictureInPicture();return 'Picture-in-picture closed.'}v.requestPictureInPicture();return 'Picture-in-picture started.'})()",
  loop:"(function(){var v=document.querySelector('video');if(!v)return 'No video on this page.';v.loop=!v.loop;return v.loop?'Video loop on.':'Video loop off.'})()",
  speed:"(function(){var v=document.querySelector('video');if(!v)return 'No video on this page.';var s=[1,1.25,1.5,2,0.5,0.75],i=(s.indexOf(v.playbackRate)+1)%s.length;v.playbackRate=s[i];return 'Speed '+s[i]+'x'})()",
  reader:"(function(){var e=document.querySelector('article,main,[role=main]')||document.body;var h=e.innerText;if(h.length<200)return 'Not enough text for reader mode.';var d=document.createElement('div');d.style.cssText='position:fixed;inset:0;z-index:2147483647;background:#faf7f0;color:#222;overflow:auto;padding:6vh 0';d.innerHTML='<div style=\"max-width:680px;margin:auto;font:20px/1.7 Georgia,serif;padding:0 20px\"><button style=\"float:right\" onclick=\"this.closest(\\'div[style]\\').parentNode.remove()\">Close</button><h1>'+document.title.replace(/[&<>\"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]})+'</h1>'+h.split(/\\n+/).map(function(p){return '<p>'+p.replace(/[&<>\"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]})+'</p>'}).join('')+'</div>';d.firstChild&&document.body.appendChild(d);return 'Reader mode opened.'})()",
  unlockcopy:"(function(){var s=document.createElement('style');s.textContent='*{user-select:text!important;-webkit-user-select:text!important}';document.documentElement.appendChild(s);['copy','cut','paste','contextmenu','selectstart'].forEach(function(t){document.addEventListener(t,function(e){e.stopPropagation()},true)});return 'Copying unlocked on this page.'})()",
  nocolor:"(function(){var s=document.getElementById('__sps_gray');if(s){s.remove();return 'Colour restored.'}s=document.createElement('style');s.id='__sps_gray';s.textContent='html{filter:grayscale(1)!important}';document.documentElement.appendChild(s);return 'Greyscale on.'})()",
  top:"window.scrollTo({top:0,behavior:'smooth'});'Scrolled to top.'",
  bottom:"window.scrollTo({top:document.documentElement.scrollHeight,behavior:'smooth'});'Scrolled to bottom.'",
  wordcount:"(function(){var txt=(document.body&&document.body.innerText||'').trim();var w=txt?txt.split(/\\s+/).length:0;var mins=Math.max(1,Math.ceil(w/200));var lks=document.querySelectorAll('a[href]').length;return w.toLocaleString()+' words · ~'+mins+' min read · '+lks+' links'})()",
  links:"(function(){var old=document.getElementById('__sps_links_box');if(old){old.remove();return 'Link extractor closed.'}var set={},out=[];document.querySelectorAll('a[href]').forEach(function(a){var h=a.href||'';if(/^https?:/i.test(h)&&!set[h]){set[h]=1;out.push(h)}});var d=document.createElement('div');d.id='__sps_links_box';d.style.cssText='position:fixed;right:16px;bottom:16px;z-index:2147483647;width:360px;max-height:60vh;background:#111827;color:#f8fafc;border:1px solid #334155;border-radius:12px;padding:12px;font:12px/1.5 system-ui,sans-serif;box-shadow:0 12px 32px rgba(0,0,0,.4);display:flex;flex-direction:column;gap:8px';d.innerHTML='<div style=\"display:flex;justify-content:space-between;align-items:center\"><b>Extracted Links ('+out.length+')</b><button onclick=\"this.closest(\\'#__sps_links_box\\').remove()\" style=\"background:#334155;color:#fff;border:none;border-radius:6px;padding:2px 8px;cursor:pointer\">✕</button></div><textarea readonly style=\"width:100%;height:220px;background:#0f172a;color:#e2e8f0;border:1px solid #334155;border-radius:8px;padding:8px;font-size:11px\">'+out.slice(0,500).join('\\n').replace(/</g,'&lt;')+'</textarea>';document.body.appendChild(d);return 'Found '+out.length+' unique links.'})()",
  opendys:"(function(){var s=document.getElementById('__sps_dys');if(s){s.remove();return 'Reading font reset.'}s=document.createElement('style');s.id='__sps_dys';s.textContent='body,p,li,div,span,article{letter-spacing:0.04em!important;word-spacing:0.12em!important;line-height:1.7!important;font-family:Verdana,Arial,sans-serif!important}';document.documentElement.appendChild(s);return 'High-legibility reading font enabled.'})()",
  muteall:"(function(){var els=[].slice.call(document.querySelectorAll('video,audio'));if(!els.length)return 'No audio or video on this page.';var next=!els[0].muted;els.forEach(function(m){m.muted=next});return next?'Page audio muted.':'Page audio unmuted.'})()"
};
var KEYS=[["Ctrl+T","New tab"],["Ctrl+W","Close tab"],["Ctrl+Shift+T","Reopen closed tab"],["Ctrl+Shift+N","New private tab"],["Ctrl+Tab / Ctrl+Shift+Tab","Next / previous tab"],["Ctrl+1…9","Go to tab 1…9"],["Ctrl+L","Address bar"],["Ctrl+F","Find in page"],["Ctrl+D","Bookmark"],["Ctrl+H","History"],["Ctrl+J","Downloads"],["Ctrl+P","Print"],["Ctrl + / − / 0","Zoom in / out / reset"],["F11","Full screen"],["F12","Developer tools"],["Ctrl+Shift+P","Command palette"],["Ctrl+Shift+Del","Clear browsing data"],["Ctrl+Shift+T","Trust Center"]];
/* ---------- per-tab local screen recording ---------- */
var TAB_RECORDERS={};
function fmtRecTime(ms){var sec=Math.max(0,Math.floor(ms/1000)),m=Math.floor(sec/60),s=sec%60;return(m<10?'0':'')+m+':'+(s<10?'0':'')+s}
function safeRecSlug(t){return String(t||'tab').toLowerCase().replace(/[^a-z0-9]+/g,'-').replace(/^-+|-+$/g,'').slice(0,36)||'tab'}
function pickRecMime(){
  if(typeof MediaRecorder==='undefined')return'';
  var opts=['video/webm;codecs=vp9,opus','video/webm;codecs=vp8,opus','video/webm;codecs=vp9','video/webm;codecs=vp8','video/webm'];
  for(var i=0;i<opts.length;i++){try{if(MediaRecorder.isTypeSupported(opts[i]))return opts[i]}catch(e){}}
  return'';
}
function saveRecBlob(rec){
  try{
    var mime=rec.mimeType||'video/webm';
    var blob=new Blob(rec.chunks,{type:mime});
    if(!blob.size){toast('Recording was empty');return}
    var ts=new Date().toISOString().replace(/[:.]/g,'-').slice(0,19);
    var fname='sps-tab-'+safeRecSlug(rec.title)+'-'+ts+'.webm';
    var url=URL.createObjectURL(blob);
    var a=document.createElement('a');a.href=url;a.download=fname;a.style.display='none';
    document.body.appendChild(a);a.click();
    setTimeout(function(){try{a.remove();URL.revokeObjectURL(url)}catch(e){}},4000);
    toast('Saved recording: '+fname);
  }catch(err){toast('Could not save recording: '+(err&&err.message||err))}
}
function refreshRecUi(){
  var box=$('recbox');if(!box)return;
  var cur=(STATE.tabs||[]).filter(function(x){return x.active})[0];
  var curId=cur?String(cur.id):'';
  var active=curId&&TAB_RECORDERS[curId];
  var ids=Object.keys(TAB_RECORDERS);
  var h='';
  if(active){
    h+='<div class="tool" id="recToggle" style="border:1px solid #ef4444;background:rgba(239,68,68,.08)">'+icon('stop',16)+'<div><b>Stop recording this tab</b><span>Recording · '+fmtRecTime(Date.now()-active.startedAt)+' · Saves local .webm</span></div></div>';
  }else{
    h+='<div class="tool" id="recToggle">'+icon('video',16)+'<div><b>Record this tab</b><span>Saves a separate local .webm video for this tab</span></div></div>';
  }
  if(ids.length){
    h+='<div class="card" style="margin:6px 0;padding:8px">';
    h+='<div class="mut" style="margin-bottom:4px">Active tab recordings ('+ids.length+')</div>';
    ids.forEach(function(id){
      var r=TAB_RECORDERS[id];
      h+='<div style="display:flex;align-items:center;gap:6px;padding:3px 0"><span style="width:8px;height:8px;border-radius:50%;background:#ef4444;flex:none"></span><span style="flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">'+esc(r.title||'Tab '+id)+'</span><code>'+fmtRecTime(Date.now()-r.startedAt)+'</code><button class="ghost" data-recstop="'+esc(id)+'" style="padding:2px 8px">Stop</button></div>';
    });
    if(ids.length>1)h+='<button class="ghost" id="recStopAll" style="width:100%;margin-top:6px">Stop all recordings</button>';
    h+='</div>';
  }
  box.innerHTML=h;
  var tg=$('recToggle');
  if(tg)tg.onclick=function(){
    var t=(STATE.tabs||[]).filter(function(x){return x.active})[0];
    if(!t){toast('Open a tab first');return}
    var tid=String(t.id);
    if(TAB_RECORDERS[tid])stopTabRecording(tid);
    else startTabRecording(tid,t.title||'Tab '+tid);
  };
  box.querySelectorAll('[data-recstop]').forEach(function(btn){btn.onclick=function(){stopTabRecording(btn.dataset.recstop)}});
  var sa=$('recStopAll');if(sa)sa.onclick=function(){Object.keys(TAB_RECORDERS).forEach(stopTabRecording)};
}
function stopTabRecording(tid){
  var rec=TAB_RECORDERS[String(tid)];if(!rec)return;
  if(rec.timer){clearInterval(rec.timer);rec.timer=null}
  try{if(rec.recorder&&rec.recorder.state!=='inactive')rec.recorder.stop()}catch(e){}
  try{if(rec.stream)rec.stream.getTracks().forEach(function(tr){tr.stop()})}catch(e){}
}
function startTabRecording(tid,title){
  if(!navigator.mediaDevices||!navigator.mediaDevices.getDisplayMedia){toast('Screen recording is not supported here');return}
  if(TAB_RECORDERS[tid]){toast('This tab is already recording');return}
  navigator.mediaDevices.getDisplayMedia({video:{displaySurface:'browser'},audio:true}).catch(function(){
    return navigator.mediaDevices.getDisplayMedia({video:true,audio:false});
  }).then(function(stream){
    var mime=pickRecMime();
    var mr;
    try{mr=mime?new MediaRecorder(stream,{mimeType:mime}):new MediaRecorder(stream)}
    catch(e){mr=new MediaRecorder(stream)}
    var rec={id:tid,title:title,recorder:mr,stream:stream,chunks:[],startedAt:Date.now(),mimeType:mr.mimeType||mime||'video/webm',timer:null};
    TAB_RECORDERS[tid]=rec;
    mr.ondataavailable=function(ev){if(ev.data&&ev.data.size>0)rec.chunks.push(ev.data)};
    mr.onstop=function(){
      if(rec.timer){clearInterval(rec.timer);rec.timer=null}
      try{stream.getTracks().forEach(function(tr){tr.stop()})}catch(e){}
      delete TAB_RECORDERS[tid];
      saveRecBlob(rec);
      refreshRecUi();
    };
    stream.getVideoTracks().forEach(function(tr){
      tr.onended=function(){stopTabRecording(tid)};
    });
    rec.timer=setInterval(refreshRecUi,1000);
    mr.start(1000);
    toast('Recording started for '+title);
    refreshRecUi();
  }).catch(function(err){
    if(err&&err.name==='NotAllowedError')toast('Recording cancelled');
    else toast('Could not start recording: '+(err&&err.message||err));
  });
}

function vMore(){
  var pa=function(a,i,t,sub){return'<div class="tool" data-act="'+a+'">'+icon(i,16)+'<div><b>'+t+'</b><span>'+sub+'</span></div></div>'};
  $("main").innerHTML='<h2>This page</h2>'+pa("screenshot","camera","Screenshot","Saves a PNG of the visible page in Downloads/SPS Browser")+pa("screenshotFull","camera","Full page screenshot","Saves the entire scrolled page in Downloads/SPS Browser")+'<div id="recbox"></div>'+pa("savePage","file","Save page","Whole page in one .mhtml file")+pa("exportPdf","print","Save as PDF","Prints the page to a PDF file")+pa("viewSource","code","View source","Opens the page's HTML")+pa("translate","translate","Translate","Opens Google Translate. This sends the page address to Google.")+pa("tabDark","moon","Dark mode for this page","Inverts the colours of the page")+
   '<h2>Video and reading</h2>'+pa("pip","pip","Picture-in-picture","Floating video window")+pa("videoFullscreen","focus","Fullscreen video","Toggle fullscreen on active video")+pa("js:loop","refresh","Loop video","")+pa("js:speed","zap","Change video speed","1× → 1.25× → 1.5× → 2× …")+pa("js:reader","book","Reader mode","Clean, distraction-free text")+pa("js:unlockcopy","copy","Unlock copy and select","For pages that block copying")+pa("js:nocolor","eye","Greyscale","")+pa("js:top","up","Scroll to top","")+pa("js:bottom","down2","Scroll to bottom","")+pa("js:wordcount","file","Word count & read time","Estimate reading time and link count")+pa("js:links","external","Extract all links","Collect every URL on this page")+pa("js:opendys","text","High-legibility font","Wider spacing for easier reading")+pa("js:muteall","mute","Mute / unmute page","Toggle audio & video sound")+
   '<h2>Workspaces</h2><div id="ws"></div><h2>Notes</h2><textarea id="notes" placeholder="Quick notes (kept only on this computer)…"></textarea><div class="mut" id="nsave" style="margin-top:4px"></div>'+
   '<h2>Keyboard shortcuts</h2><div class="card">'+KEYS.map(function(k){return'<div style="display:flex;gap:10px;padding:3px 0"><code style="min-width:150px">'+esc(k[0])+'</code><span>'+esc(k[1])+'</span></div>'}).join("")+'</div>';
  refreshRecUi();drawWorkspaces();store.get("notes","").then(function(t){$("notes").value=t||""});var tm;$("notes").oninput=function(){clearTimeout(tm);var v=this.value;tm=setTimeout(function(){store.set("notes",v).then(function(){$("nsave").textContent="Saved"})},500)};
  $("main").querySelectorAll("[data-act]").forEach(function(e){e.onclick=function(){var a=e.dataset.act;
    if(a.indexOf("js:")===0){send("runJs",{code:PAGE_JS[a.slice(3)]}).then(function(r){toast((r&&(r.value||r.error))||"Done")});return}
    if(a==="screenshotFull"){send("screenshot",{full:true}).then(function(r){toast(r&&r.error?r.error:r&&r.path?"Saved: "+r.path:"Done")});return}
    if(a==="tabDark"){var t=(STATE.tabs||[]).filter(function(x){return x.active})[0];if(t)send("tabDark",{id:t.id});return}
    send(a).then(function(r){toast(r&&r.error?r.error:r&&r.path?"Saved: "+r.path:"Done")})}})}

/* ---------- settings (full) ---------- */
LABELS=Object.assign(LABELS,{scan_downloads:"Scan downloads with Windows Defender",adblock:"Block ads and trackers",threat_protection:"Block known malware and phishing domains",youtube_shield:"YouTube ad shield (skip and hide ads)",secure_dns:"Secure DNS (DNS over HTTPS)",autofill:"Fill saved passwords automatically",save_passwords:"Offer to save passwords",ask_download_location:"Ask where to save each download",restore_tabs:"Reopen last tabs on start",clear_on_exit:"Clear history and cookies when closing",load_images:"Load images",javascript:"Allow JavaScript on websites (turning off breaks many sites)",canvas_noise:"Canvas fingerprint noise",webgl_spoof:"WebGL GPU spoof",audio_protection:"Audio API fingerprint block",font_block:"Font enumeration block",strip_referrer:"Strip cross-origin Referer",spoof_timezone:"Spoof timezone as UTC",spoof_language:"Spoof language as en-US",block_battery:"Block Battery API",block_cryptomining:"Block crypto-mining scripts",smooth_scroll:"Smooth page scrolling",night_shift:"Night Shift (blue light filter)"});
function vSet(){
  Promise.all([send("getSettings"),send("profileList")]).then(function(r){SET=r[0]||{};var P=r[1]||{profiles:["Default"],active:"Default"},h='';
    var engines=[["Google","https://www.google.com/search?q="],["DuckDuckGo","https://duckduckgo.com/?q="],["Bing","https://www.bing.com/search?q="],["Brave Search","https://search.brave.com/search?q="],["Startpage","https://www.startpage.com/do/search?q="],["Ecosia","https://www.ecosia.org/search?q="]];
    h+='<h2>General</h2><div class="card"><div class="mut" style="margin-bottom:4px">Search engine</div><select id="se">'+engines.map(function(e){return'<option value="'+e[1]+'"'+(SET.search_engine===e[1]?' selected':'')+'>'+e[0]+'</option>'}).join("")+'</select><div class="mut" style="margin:8px 0 4px">Home page (empty = SPS new-tab page)</div><input type="text" id="hp" placeholder="https://…" value="'+esc(SET.homepage||"")+'"><div class="mut" style="margin:8px 0 4px">Put unused tabs to sleep after</div><select id="ts">'+[[0,"Never"],[10,"10 minutes"],[30,"30 minutes"],[60,"1 hour"],[240,"4 hours"]].map(function(o){return'<option value="'+o[0]+'"'+(+SET.tab_sleep_minutes===o[0]?' selected':'')+'>'+o[1]+'</option>'}).join("")+'</select><div style="margin-top:8px"><button class="primary" id="sg">Save</button></div></div>';
    ["restore_tabs","clear_on_exit","ask_download_location","scan_downloads"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Privacy and safety</h2>';["adblock","threat_protection","youtube_shield","https_only","block_popups","block_third_cookies","do_not_track","secure_dns","block_cryptomining","block_credential_harvesting","warn_executable_downloads","block_double_extension_downloads"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Anti-fingerprinting</h2>';["canvas_noise","webgl_spoof","audio_protection","font_block","strip_referrer","spoof_timezone","spoof_language","block_battery"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Reading & comfort</h2>';["smooth_scroll","night_shift"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Passwords</h2>';["save_passwords","autofill"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Content</h2>';["load_images","javascript"].forEach(function(k){h+=sw(k,SET[k])});
    h+='<h2>Network (proxy / VPN / Tor)</h2><div class="card"><select id="pm"><option value="system">Use the system settings</option><option value="direct">Direct connection</option><option value="manual">Proxy server</option><option value="tor">Tor (needs Tor running on 127.0.0.1:9050)</option></select><input type="text" id="ps" placeholder="socks5://host:1080  or  http://host:8080" style="margin-top:8px" value="'+esc(SET.proxy_server||"")+'"><div class="mut" style="margin-top:6px">With a proxy or Tor chosen, if it is unreachable the browser has <b>no</b> internet (it never silently falls back to a direct connection). This is a browser-only proxy, not a whole-computer VPN, and Tor Browser remains the safest way to use Tor.</div><div style="margin-top:8px"><button class="primary" id="sn">Apply</button></div></div>';
    h+='<h2>Profiles</h2><div class="card">'+P.profiles.map(function(n){return'<div class="row" data-prof="'+esc(n)+'"><span class="t">'+icon("user",15)+' '+esc(n)+'</span><small>'+(n===P.active?"in use":"Open new tab here")+'</small></div>'}).join("")+'<div style="display:flex;gap:6px;margin-top:8px"><input type="text" id="pn" placeholder="New profile name"><button class="ghost" id="pc">Create</button></div><div class="mut" style="margin-top:6px">Each profile keeps its own cookies, logins and cache. Private tabs keep nothing.</div></div>';
    h+='<h2>Python helper (automation and AI)</h2><div class="row" data-k="agent_enabled"><span class="t">Turn on the helper</span><div class="sw '+(SET.agent_enabled?'on':'')+'"></div></div><div class="mut" style="padding:0 8px">Off by default. Runs only on 127.0.0.1 with a secret key.</div>'+
    '<h2>AI service</h2><div class="card"><div class="mut" style="margin-bottom:4px">Address (OpenAI-compatible). Default is Ollama on this computer.</div><input type="text" id="aiurl" value="'+esc(SET.ai_url||"http://127.0.0.1:11434/v1")+'"><div class="mut" style="margin:8px 0 4px">Model</div><input type="text" id="aimodel" value="'+esc(SET.ai_model||"llama3.2")+'"><div class="mut" style="margin:8px 0 4px">API key: set it as the environment variable <code>SPS_AI_KEY</code> (never stored by the browser).</div><button class="primary" id="saveai" style="margin-top:8px">Save</button></div>'+
    '<h2>Data</h2><div class="card"><button class="ghost" id="hard">Apply banking-safe settings</button></div>';
    $("main").innerHTML='<button class="primary" id="fullset" style="width:100%;margin-bottom:8px">Open the full settings page</button>'+h;var fs=$("fullset");if(fs)fs.onclick=function(){send("openSettings",{})};bindSw();$("pm").value=SET.proxy_mode||"system";
    $("sg").onclick=function(){Promise.all([send("setSetting",{key:"search_engine",value:$("se").value}),send("setSetting",{key:"homepage",value:$("hp").value.trim()}),send("setSetting",{key:"tab_sleep_minutes",value:+$("ts").value})]).then(function(){toast("Saved")}).catch(function(e){toast(e.message)})};
    $("sn").onclick=function(){var m=$("pm").value,s=$("ps").value.trim();if(m==="manual"&&!/^(https?|socks[45]h?):\/\/[^\s]+$/.test(s)){toast("Enter a proxy address like socks5://host:1080");return}send("setSetting",{key:"proxy_server",value:s}).then(function(){return send("setSetting",{key:"proxy_mode",value:m})}).then(function(){toast("Applied")}).catch(function(e){toast(e.message)})};
    $("main").querySelectorAll("[data-prof]").forEach(function(e){e.onclick=function(){send("profileSwitch",{name:e.dataset.prof}).then(function(){toast("New tab opened in "+e.dataset.prof);vSet()})}});
    $("pc").onclick=function(){send("profileCreate",{name:$("pn").value.trim()}).then(function(){vSet()}).catch(function(e){toast(e.message)})};
    $("saveai").onclick=function(){send("setSetting",{key:"ai_url",value:$("aiurl").value});send("setSetting",{key:"ai_model",value:$("aimodel").value});AG=null;toast("Saved")};
    $("hard").onclick=function(){send("harden").then(function(){toast("Applied");vSet()})}})}

/* ---------- bookmarks (folders, import, export) ---------- */
function vBm(){
  store.get("bookmarks",[]).then(function(L){
    var folders={};L.forEach(function(b){var k=b.folder||"";(folders[k]=folders[k]||[]).push(b)});
    var h='<div style="display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px"><button class="ghost" id="bimp">Import</button><button class="ghost" id="bexp">Export</button>'+(L.length?'<button class="ghost" id="bclr">Remove all</button>':'')+'</div><input type="file" id="bfile" accept=".html,.htm,text/html" hidden><input type="search" id="bq" placeholder="Search '+L.length+' bookmarks…" style="margin-bottom:6px"><div id="bl"></div>';
    $("main").innerHTML=h;
    function draw(q){q=(q||"").toLowerCase();var o="",names=Object.keys(folders).sort(function(a,b){return a===""?1:b===""?-1:a.localeCompare(b)});
      names.forEach(function(n){var items=folders[n].filter(function(b){return!q||((b.title||"")+b.url).toLowerCase().indexOf(q)>=0});if(!items.length)return;
        o+='<h2>'+(n?icon("folder",13)+" "+esc(n):"Bookmarks")+'</h2>'+items.map(function(b){return'<div class="row" data-id="'+esc(b.url)+'">'+icon("bookmark",16)+'<span class="t">'+esc(b.title||b.url)+'</span><small>'+esc(b.url.split("/")[2]||"")+'</small><button class="btn-i" data-mv="'+esc(b.url)+'" title="Move to folder" style="width:28px;height:28px">'+icon("folder",14)+'</button><button class="btn-i" data-rm="'+esc(b.url)+'" title="Remove" style="width:28px;height:28px">'+icon("trash",14)+'</button></div>'}).join("")});
      $("bl").innerHTML=o||'<div class="mut">'+(L.length?"No match.":"No bookmarks yet. Press the star in the address bar, or import a file from another browser.")+'</div>';
      if(ML)ML.refresh();
      $("bl").querySelectorAll("[data-rm]").forEach(function(b){b.onclick=function(e){e.stopPropagation();store.set("bookmarks",L.filter(function(x){return x.url!==b.dataset.rm})).then(vBm)}});
      $("bl").querySelectorAll("[data-mv]").forEach(function(b){b.onclick=function(){uiPrompt("Folder name (empty = no folder):","").then(function(n){if(n===null)return;send("bmFolder",{url:b.dataset.mv,folder:n.trim()}).then(vBm)})}})}
    var ML=null;draw("");$("bq").oninput=function(){draw(this.value)};
    ML=SPSMulti.attach($("bl"),{onOpen:function(u){send("openUrl",{url:u})},actions:[
      {id:"del",label:"Delete",run:function(ids){var s={};ids.forEach(function(i){s[i]=1});store.set("bookmarks",L.filter(function(b){return!s[b.url]})).then(function(){toast("Deleted "+ids.length);vBm()})}},
      {id:"open",label:"Open all",run:function(ids){ids.forEach(function(u){send("openUrl",{url:u,background:true})})}},
      {id:"mv",label:"Move to folder",run:function(ids){uiPrompt("Folder name (empty = no folder):","").then(function(n){if(n===null)return;Promise.all(ids.map(function(u){return send("bmFolder",{url:u,folder:n.trim()})})).then(vBm)})}},
      {id:"copy",label:"Copy links",run:function(ids){navigator.clipboard.writeText(ids.join("\n")).then(function(){toast("Copied "+ids.length+" links")})}},
      {id:"md",label:"Copy Markdown",run:function(ids){var m={};L.forEach(function(b){m[b.url]=b.title||b.url});navigator.clipboard.writeText(ids.map(function(u){return"- ["+m[u]+"]("+u+")"}).join("\n")).then(function(){toast("Copied")})}},
      {id:"json",label:"Copy JSON",run:function(ids){var s={};ids.forEach(function(i){s[i]=1});navigator.clipboard.writeText(JSON.stringify(L.filter(function(b){return s[b.url]}),null,2)).then(function(){toast("Copied")})}}]});
    $("bimp").onclick=function(){$("bfile").click()};
    $("bfile").onchange=function(){var f=this.files[0];if(!f)return;var rd=new FileReader();rd.onload=function(){send("bmImport",{html:String(rd.result)}).then(function(r){toast("Imported "+r.added+" bookmarks");vBm()}).catch(function(e){toast(e.message)})};rd.readAsText(f)};
    $("bexp").onclick=function(){send("bmExport").then(function(r){toast("Saved: "+r.path)})};
    var c=$("bclr");if(c)c.onclick=function(){ask("Remove all bookmarks?",function(){store.set("bookmarks",[]).then(vBm)})}})}

/* ---------- history (time filters, domain stats, export, multiselect) ---------- */
function vHist(){
  store.get("history",[]).then(function(L){
    var hFilter="all";
    var now=new Date(),startToday=new Date(now.getFullYear(),now.getMonth(),now.getDate()).getTime()/1000;
    var startYest=startToday-86400,startWeek=startToday-6*86400;
    var domCounts={};L.forEach(function(x){var h=(x.url.split("/")[2]||"").replace(/^www\./,"");if(h)domCounts[h]=(domCounts[h]||0)+1});
    var topDoms=Object.keys(domCounts).sort(function(a,b){return domCounts[b]-domCounts[a]}).slice(0,3);
    var chip=function(id,lbl){return'<button class="'+(hFilter===id?"primary":"ghost")+'" data-hf="'+id+'" style="height:26px;padding:0 10px;font-size:12px">'+lbl+'</button>'};
    var statsHtml=L.length?('<div class="card" style="padding:10px 12px;margin-bottom:8px">'+
      '<div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-bottom:6px"><b>History</b><span class="mut" style="font-size:12px;margin-left:auto">'+L.length+' visits · '+Object.keys(domCounts).length+' sites</span></div>'+
      (topDoms.length?'<div style="display:flex;gap:6px;flex-wrap:wrap;align-items:center;margin-bottom:8px;font-size:12px"><span class="mut">Top:</span>'+topDoms.map(function(d){return'<button class="ghost" data-hdom="'+esc(d)+'" style="height:24px;padding:0 8px;font-size:11.5px">'+esc(d)+' ('+domCounts[d]+')</button>'}).join("")+'</div>':'')+
      '<div id="hchips" style="display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px">'+
      chip("all","All")+chip("today","Today")+chip("yesterday","Yesterday")+chip("week","Last 7 Days")+chip("sites","Top Sites")+
      '</div>'+
      '<div style="display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px"><button class="ghost" id="hexp">Export JSON</button><button class="ghost" id="hclr">Clear history</button><button class="ghost" id="hpriv">Clear data…</button></div>'+
      '<input type="search" id="hq" placeholder="Search '+L.length+' pages by title or domain…" style="margin-bottom:0"></div>'):'';
    $("main").innerHTML=statsHtml+'<div id="hl"></div>';
    function paintChips(){
      var hc=$("hchips");if(!hc)return;
      hc.querySelectorAll("[data-hf]").forEach(function(b){b.className=b.dataset.hf===hFilter?"primary":"ghost"});
    }
    function draw(q){
      q=(q||"").toLowerCase();
      var items=L.map(function(x,i){return[x,i]}).reverse().filter(function(p){
        var x=p[0],ts=x.ts||0;
        if(hFilter==="today"&&ts<startToday)return false;
        if(hFilter==="yesterday"&&(ts<startYest||ts>=startToday))return false;
        if(hFilter==="week"&&ts<startWeek)return false;
        if(q&&((x.title||"")+" "+(x.url||"")).toLowerCase().indexOf(q)<0)return false;
        return true;
      });
      if(hFilter==="sites"){
        var seen={};items=items.filter(function(p){var h=(p[0].url.split("/")[2]||"").replace(/^www\./,"");if(seen[h])return false;seen[h]=1;return true});
      }
      items=items.slice(0,250);
      var last="";
      $("hl").innerHTML=items.length?items.map(function(p){
        var x=p[0],d=x.ts?new Date(x.ts*1000).toLocaleDateString(undefined,{weekday:"long",day:"numeric",month:"short"}):"";
        var tm=x.ts?new Date(x.ts*1000).toLocaleTimeString(undefined,{hour:"2-digit",minute:"2-digit"}):"";
        var hd=(hFilter!=="sites"&&d&&d!==last)?(last=d,'<h2>'+esc(d)+'</h2>'):"";
        var dom=(x.url.split("/")[2]||"").replace(/^www\./,"");
        var cnt=hFilter==="sites"&&dom&&domCounts[dom]?" ("+domCounts[dom]+"x)":"";
        return hd+'<div class="row" data-id="'+p[1]+'">'+icon("history",16)+'<span class="t">'+esc(x.title||x.url)+'</span><small>'+esc((tm?tm+" · ":"")+dom+cnt)+'</small><button class="btn-i" data-rm="'+p[1]+'" title="Remove from history" style="width:28px;height:28px">'+icon("close",14)+'</button></div>';
      }).join(""):'<div class="mut">'+(L.length?"No match for this filter.":"Nothing yet. Pages you visit appear here (only on this computer; private tabs are never recorded).")+'</div>';
      $("hl").querySelectorAll("[data-rm]").forEach(function(b){b.onclick=function(e){e.stopPropagation();var i=+b.dataset.rm;L.splice(i,1);store.set("history",L).then(vHist)}});
      if(ML)ML.refresh();
    }
    var ML=null;draw("");
    ML=SPSMulti.attach($("hl"),{onOpen:function(i){send("openUrl",{url:L[+i].url})},actions:[
      {id:"del",label:"Delete",run:function(ids){var s={};ids.forEach(function(i){s[i]=1});store.set("history",L.filter(function(_,i){return!s[i]})).then(function(){toast("Deleted "+ids.length);vHist()})}},
      {id:"open",label:"Open all",run:function(ids){ids.forEach(function(i){send("openUrl",{url:L[+i].url,background:true})})}},
      {id:"copy",label:"Copy links",run:function(ids){navigator.clipboard.writeText(ids.map(function(i){return L[+i].url}).join("\n")).then(function(){toast("Copied "+ids.length+" links")})}},
      {id:"md",label:"Copy Markdown",run:function(ids){navigator.clipboard.writeText(ids.map(function(i){return"- ["+(L[+i].title||L[+i].url)+"]("+L[+i].url+")"}).join("\n")).then(function(){toast("Copied")})}},
      {id:"json",label:"Copy JSON",run:function(ids){navigator.clipboard.writeText(JSON.stringify(ids.map(function(i){return L[+i]}),null,2)).then(function(){toast("Copied JSON")})}},
      {id:"bm",label:"Bookmark",run:function(ids){store.get("bookmarks",[]).then(function(B){ids.forEach(function(i){var x=L[+i];if(!B.some(function(b){return b.url===x.url}))B.push({url:x.url,title:x.title||x.url})});return store.set("bookmarks",B)}).then(function(){toast("Bookmarked")})}},
      {id:"rl",label:"Reading list",run:function(ids){store.get("reading",[]).then(function(B){ids.forEach(function(i){var x=L[+i];if(!B.some(function(b){return b.url===x.url}))B.push({url:x.url,title:x.title||x.url,ts:Date.now()/1000})});return store.set("reading",B)}).then(function(){toast("Added to reading list")})}},
      {id:"site",label:"Delete site",run:function(ids){var h={};ids.forEach(function(i){h[(L[+i].url.split("/")[2]||"")]=1});store.set("history",L.filter(function(x){return!h[x.url.split("/")[2]||""]})).then(function(){toast("Removed all from selected sites");vHist()})}}]});
    $("main").querySelectorAll("[data-hf]").forEach(function(b){b.onclick=function(){hFilter=b.dataset.hf;paintChips();draw($("hq")?$("hq").value:"")}});
    $("main").querySelectorAll("[data-hdom]").forEach(function(b){b.onclick=function(){if($("hq")){$("hq").value=b.dataset.hdom;draw($("hq").value)}}});
    var q=$("hq");if(q)q.oninput=function(){draw(this.value)};
    var ex=$("hexp");if(ex)ex.onclick=function(){navigator.clipboard.writeText(JSON.stringify(L,null,2)).then(function(){toast("History JSON copied to clipboard")})};
    var c=$("hclr");if(c)c.onclick=function(){ask("Clear all history?",function(){store.set("history",[]).then(vHist)})};
    var p=$("hpriv");if(p)p.onclick=function(){show("privacy")};
  })}

/* ---------- workspaces (named sessions) ---------- */
function drawWorkspaces(){
  send("wsList").then(function(W){W=W||[];
    $("ws").innerHTML=(W.length?W.map(function(w){return'<div class="row" data-ws="'+esc(w.name)+'">'+icon("layers",16)+'<span class="t">'+esc(w.name)+'</span><small>'+w.count+' tabs</small><button class="btn-i" data-wd="'+esc(w.name)+'" title="Delete workspace" style="width:28px;height:28px">'+icon("trash",14)+'</button></div>'}).join(""):'<div class="mut">A workspace is a saved set of tabs (for example "Work" or "Study"). Save the tabs you have open now and reopen them any time.</div>')+'<div style="display:flex;gap:6px;margin-top:8px"><input type="text" id="wn" placeholder="Workspace name"><button class="ghost" id="wsv">Save open tabs</button></div>';
    $("ws").querySelectorAll("[data-ws]").forEach(function(r){r.onclick=function(e){if(e.target.closest("[data-wd]"))return;send("wsOpen",{name:r.dataset.ws}).then(function(x){toast("Opened "+x.opened+" tabs")})}});
    $("ws").querySelectorAll("[data-wd]").forEach(function(b){b.onclick=function(){ask("Delete workspace "+b.dataset.wd+"?",function(){send("wsDelete",{name:b.dataset.wd}).then(drawWorkspaces)})}});
    $("wsv").onclick=function(){send("wsSave",{name:$("wn").value}).then(function(r){toast("Saved "+r.saved+" tabs");drawWorkspaces()}).catch(function(e){toast(e.message)})}})}


/* ---------- V50 Power Suite (Collections, RSS, GX Control, Recorder, Userscripts, Command Chains, Markup/PDF Pad) ---------- */
function vPower(){
  var h = '<h2>Power Suite</h2>' +
    '<div style="display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:12px">' +
    '<button class="ghost" id="pw-col">Collections</button>' +
    '<button class="ghost" id="pw-rss">RSS Reader</button>' +
    '<button class="ghost" id="pw-gx">Resource Control</button>' +
    '<button class="ghost" id="pw-rec">Flow Recorder</button>' +
    '<button class="ghost" id="pw-usr">Userscripts</button>' +
    '<button class="ghost" id="pw-chn">Command Chains</button>' +
    '<button class="ghost" id="pw-pad">PDF / Sign Pad</button>' +
    '<button class="ghost" id="pw-imp">Import / Flags</button>' +
    '</div><div id="pw-body"></div>';
  $("main").innerHTML = h;

  function openCollections(){
    var cols = []; try { cols = JSON.parse(localStorage.getItem("sps_collections") || "[]"); } catch(e){}
    if (!cols.length) cols = [{ name: "Research", items: [] }];
    function draw(){
      $("pw-body").innerHTML = '<div class="card"><b>Collections & Pinboards</b><div class="mut" style="margin:4px 0 8px">Save links and notes into boards, exportable as Markdown.</div>' +
        '<div style="display:flex;gap:6px;margin-bottom:8px"><input id="col-n" placeholder="New board name"><button class="primary" id="col-add">Add</button></div>' +
        cols.map(function(c, i){
          return '<div class="card" style="padding:8px;margin-bottom:8px"><div style="display:flex;align-items:center;gap:6px"><b>' + esc(c.name) + ' (' + c.items.length + ')</b><span style="flex:1"></span>' +
            '<button class="ghost" data-csave="' + i + '">+ Save Current Page</button><button class="ghost" data-cexp="' + i + '">Export MD</button></div>' +
            c.items.map(function(it, j){ return '<div style="font-size:12px;margin-top:4px;display:flex;gap:6px"><a href="#" data-co="' + esc(it.url) + '" style="flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">' + esc(it.title || it.url) + '</a><button class="ghost" data-cdel="' + i + ':' + j + '">✕</button></div>'; }).join("") +
            '</div>';
        }).join("") + '</div>';
      $("col-add").onclick = function(){ var n = $("col-n").value.trim(); if (!n) return; cols.push({ name: n, items: [] }); localStorage.setItem("sps_collections", JSON.stringify(cols)); draw(); };
      $("pw-body").querySelectorAll("[data-csave]").forEach(function(b){ b.onclick = function(){ var i = +b.dataset.csave; cols[i].items.push({ title: STATE.title || STATE.url || "Saved page", url: STATE.url || "sps://newtab" }); localStorage.setItem("sps_collections", JSON.stringify(cols)); draw(); toast("Saved to " + cols[i].name); }; });
      $("pw-body").querySelectorAll("[data-cexp]").forEach(function(b){ b.onclick = function(){ var c = cols[+b.dataset.cexp]; var md = "# " + c.name + "\n\n" + c.items.map(function(it){ return "- [" + (it.title || it.url) + "](" + it.url + ")"; }).join("\n"); navigator.clipboard && navigator.clipboard.writeText(md); toast("Markdown copied!"); }; });
      $("pw-body").querySelectorAll("[data-co]").forEach(function(a){ a.onclick = function(e){ e.preventDefault(); send("openUrl", { url: a.dataset.co }); }; });
      $("pw-body").querySelectorAll("[data-cdel]").forEach(function(b){ b.onclick = function(){ var p = b.dataset.cdel.split(":"); cols[+p[0]].items.splice(+p[1], 1); localStorage.setItem("sps_collections", JSON.stringify(cols)); draw(); }; });
    }
    draw();
  }

  function openRss(){
    var feeds = []; try { feeds = JSON.parse(localStorage.getItem("sps_rss_feeds") || "[]"); } catch(e){}
    if (!feeds.length) feeds = [{ title: "Hacker News", url: "https://hnrss.org/frontpage" }];
    function draw(){
      $("pw-body").innerHTML = '<div class="card"><b>RSS / Atom Feed Reader</b><div style="display:flex;gap:6px;margin:8px 0"><input id="rss-u" placeholder="https://example.com/feed.xml"><button class="primary" id="rss-add">Subscribe</button></div>' +
        feeds.map(function(f, i){ return '<div class="row" data-rf="' + i + '"><span class="t">' + esc(f.title || f.url) + '</span><button class="ghost" data-rrm="' + i + '">✕</button></div>'; }).join("") +
        '<div id="rss-out" style="margin-top:8px"></div></div>';
      $("rss-add").onclick = function(){ var u = $("rss-u").value.trim(); if (!/^https?:\/\//i.test(u)) return toast("Enter a valid http(s) feed URL"); feeds.push({ title: u.split("/")[2] || u, url: u }); localStorage.setItem("sps_rss_feeds", JSON.stringify(feeds)); draw(); };
      $("pw-body").querySelectorAll("[data-rrm]").forEach(function(b){ b.onclick = function(e){ e.stopPropagation(); feeds.splice(+b.dataset.rrm, 1); localStorage.setItem("sps_rss_feeds", JSON.stringify(feeds)); draw(); }; });
      $("pw-body").querySelectorAll("[data-rf]").forEach(function(r){ r.onclick = function(){
        var f = feeds[+r.dataset.rf]; $("rss-out").innerHTML = '<div class="mut">Fetching ' + esc(f.url) + '…</div>';
        fetch(f.url).then(function(res){ return res.text(); }).then(function(xml){
          var doc = new DOMParser().parseFromString(xml, "text/xml");
          var items = [].slice.call(doc.querySelectorAll("item,entry")).slice(0, 15);
          $("rss-out").innerHTML = items.length ? items.map(function(it){
            var t = (it.querySelector("title") || {}).textContent || "Untitled";
            var lk = (it.querySelector("link") && (it.querySelector("link").getAttribute("href") || it.querySelector("link").textContent)) || "";
            return '<div style="padding:6px 0;border-bottom:1px solid var(--line)"><a href="#" data-rlk="' + esc(lk.trim()) + '" style="font-weight:600;font-size:13px">' + esc(t) + '</a></div>';
          }).join("") : '<div class="mut">No items parsed (CORS or empty feed).</div>';
          $("rss-out").querySelectorAll("[data-rlk]").forEach(function(a){ a.onclick = function(e){ e.preventDefault(); if (a.dataset.rlk && /^https?:\/\//i.test(a.dataset.rlk)) send("openUrl", { url: a.dataset.rlk }); }; });
        }).catch(function(){ $("rss-out").innerHTML = '<div class="mut">Could not fetch feed directly (CORS blocked on this URL).</div>'; });
      }; });
    }
    draw();
  }

  function openGx(){
    var cpu = SET.cpu_limiter_pct || 0, ram = SET.ram_limiter_mb || 0, net = SET.net_limiter_kbps || 0;
    $("pw-body").innerHTML = '<div class="card"><b>GX Resource Control & Cleaner</b>' +
      '<div style="margin:8px 0">CPU Limiter: <b id="gxc-v">' + (cpu ? cpu + '%' : 'Unlimited') + '</b><input id="gxc" type="range" min="0" max="100" step="5" value="' + cpu + '" style="width:100%"></div>' +
      '<div style="margin:8px 0">RAM Soft Limit: <b id="gxr-v">' + (ram ? ram + ' MB' : 'Unlimited') + '</b><input id="gxr" type="range" min="0" max="16384" step="512" value="' + ram + '" style="width:100%"></div>' +
      '<div style="margin:8px 0">Network Throttle: <b id="gxn-v">' + (net ? net + ' KB/s' : 'Unlimited') + '</b><input id="gxn" type="range" min="0" max="20000" step="250" value="' + net + '" style="width:100%"></div>' +
      '<div style="display:flex;gap:8px;margin-top:10px"><button class="primary" id="gx-clean">One-Click Browser Cleaner</button><button class="ghost" id="gx-tasks">Hot Tab Killer</button></div></div>';
    $("gxc").oninput = function(){ SET.cpu_limiter_pct = +this.value; $("gxc-v").textContent = this.value > 0 ? this.value + '%' : 'Unlimited'; send("setSetting", { key: "cpu_limiter_pct", value: +this.value }); };
    $("gxr").oninput = function(){ SET.ram_limiter_mb = +this.value; $("gxr-v").textContent = this.value > 0 ? this.value + ' MB' : 'Unlimited'; send("setSetting", { key: "ram_limiter_mb", value: +this.value }); };
    $("gxn").oninput = function(){ SET.net_limiter_kbps = +this.value; $("gxn-v").textContent = this.value > 0 ? this.value + ' KB/s' : 'Unlimited'; send("setSetting", { key: "net_limiter_kbps", value: +this.value }); };
    $("gx-clean").onclick = function(){ ask("Clean browser cache and temporary data?", function(){ send("clearData", { scope: "cache" }); toast("Browser cache cleaned!"); }); };
    $("gx-tasks").onclick = function(){ send("openInternal", { url: "sps://tasks" }); };
  }

  function openRecorder(){
    var steps = []; try { steps = JSON.parse(localStorage.getItem("sps_rec_steps") || "[]"); } catch(e){}
    function draw(){
      $("pw-body").innerHTML = '<div class="card"><b>DevTools Flow Recorder</b><div class="mut" style="margin:4px 0 8px">Build & export Playwright test flows from browser steps.</div>' +
        '<div style="display:flex;gap:6px;margin-bottom:8px"><select id="rec-op"><option value="goto">goto</option><option value="click">click</option><option value="fill">fill</option></select><input id="rec-arg" placeholder="URL or CSS selector"><button class="primary" id="rec-add">+ Step</button></div>' +
        steps.map(function(s, i){ return '<div style="font-size:12px;padding:4px 0;border-bottom:1px solid var(--line);display:flex;gap:6px"><code style="flex:1">await page.' + esc(s.op) + '(' + JSON.stringify(s.arg) + ');</code><button class="ghost" data-rdel="' + i + '">✕</button></div>'; }).join("") +
        '<div style="display:flex;gap:6px;margin-top:8px"><button class="ghost" id="rec-exp">Copy Playwright Script</button><button class="ghost" id="rec-clr">Clear</button></div></div>';
      $("rec-add").onclick = function(){ var arg = $("rec-arg").value.trim() || STATE.url || "https://example.com"; steps.push({ op: $("rec-op").value, arg: arg }); localStorage.setItem("sps_rec_steps", JSON.stringify(steps)); draw(); };
      $("pw-body").querySelectorAll("[data-rdel]").forEach(function(b){ b.onclick = function(){ steps.splice(+b.dataset.rdel, 1); localStorage.setItem("sps_rec_steps", JSON.stringify(steps)); draw(); }; });
      $("rec-exp").onclick = function(){
        var code = "const { chromium } = require('playwright');\n(async () => {\n  const browser = await chromium.launch();\n  const page = await browser.newPage();\n" +
          steps.map(function(s){ return "  await page." + s.op + "(" + JSON.stringify(s.arg) + ");"; }).join("\n") + "\n  await browser.close();\n})();";
        navigator.clipboard && navigator.clipboard.writeText(code); toast("Playwright script copied!");
      };
      $("rec-clr").onclick = function(){ steps = []; localStorage.setItem("sps_rec_steps", "[]"); draw(); };
    }
    draw();
  }

  function openUserscripts(){
    var scripts = []; try { scripts = JSON.parse(localStorage.getItem("sps_userscripts") || "[]"); } catch(e){}
    function draw(){
      $("pw-body").innerHTML = '<div class="card"><b>Userscripts Manager (.user.js)</b>' +
        '<input id="us-name" placeholder="Script name" style="margin:6px 0"><input id="us-match" placeholder="Match host (e.g. * or example.com)" style="margin-bottom:6px">' +
        '<textarea id="us-code" rows="3" placeholder="console.log(\'Hello from userscript\');"></textarea>' +
        '<button class="primary" id="us-save" style="margin-top:6px">Save Userscript</button><div style="margin-top:10px">' +
        scripts.map(function(s, i){ return '<div class="row"><span class="t"><b>' + esc(s.name) + '</b> <small>(' + esc(s.match) + ')</small></span><button class="ghost" data-utog="' + i + '">' + (s.on ? 'On' : 'Off') + '</button><button class="ghost" data-udel="' + i + '">✕</button></div>'; }).join("") +
        '</div></div>';
      $("us-save").onclick = function(){ var n = $("us-name").value.trim(), c = $("us-code").value.trim(); if (!n || !c) return toast("Enter name and JS code"); scripts.push({ name: n, match: $("us-match").value.trim() || "*", code: c, on: true }); localStorage.setItem("sps_userscripts", JSON.stringify(scripts)); draw(); toast("Userscript saved"); };
      $("pw-body").querySelectorAll("[data-utog]").forEach(function(b){ b.onclick = function(){ var i = +b.dataset.utog; scripts[i].on = !scripts[i].on; localStorage.setItem("sps_userscripts", JSON.stringify(scripts)); draw(); }; });
      $("pw-body").querySelectorAll("[data-udel]").forEach(function(b){ b.onclick = function(){ scripts.splice(+b.dataset.udel, 1); localStorage.setItem("sps_userscripts", JSON.stringify(scripts)); draw(); }; });
    }
    draw();
  }

  function openChains(){
    var chains = []; try { chains = JSON.parse(localStorage.getItem("sps_cmd_chains") || "[]"); } catch(e){}
    if (!chains.length) chains = [{ name: "Focus Research", actions: ["newTab", "openInternal:sps://notes"] }];
    function draw(){
      $("pw-body").innerHTML = '<div class="card"><b>Command Chains (Macros)</b>' +
        '<div style="display:flex;gap:6px;margin:8px 0"><input id="ch-n" placeholder="Macro name"><button class="primary" id="ch-add">+ Add New Tab + Notes</button></div>' +
        chains.map(function(c, i){ return '<div class="row"><span class="t">' + esc(c.name) + '</span><button class="primary" data-chrun="' + i + '">Run</button><button class="ghost" data-chdel="' + i + '">✕</button></div>'; }).join("") + '</div>';
      $("ch-add").onclick = function(){ var n = $("ch-n").value.trim() || "Quick Macro"; chains.push({ name: n, actions: ["newTab", "openInternal:sps://tools"] }); localStorage.setItem("sps_cmd_chains", JSON.stringify(chains)); draw(); };
      $("pw-body").querySelectorAll("[data-chrun]").forEach(function(b){ b.onclick = function(){ var c = chains[+b.dataset.chrun]; c.actions.forEach(function(a){ if (a === "newTab") send("newTab"); else if (a.indexOf("openInternal:") === 0) send("openInternal", { url: a.slice(13) }); }); toast("Ran chain: " + c.name); }; });
      $("pw-body").querySelectorAll("[data-chdel]").forEach(function(b){ b.onclick = function(){ chains.splice(+b.dataset.chdel, 1); localStorage.setItem("sps_cmd_chains", JSON.stringify(chains)); draw(); }; });
    }
    draw();
  }

  function openPad(){
    $("pw-body").innerHTML = '<div class="card"><b>PDF Signature & Markup Pad</b><div class="mut" style="margin:4px 0 8px">Draw your signature or annotation, then copy/save as PNG.</div>' +
      '<canvas id="sig-cv" width="300" height="140" style="border:1px solid var(--line);border-radius:8px;background:#fff;cursor:crosshair;width:100%"></canvas>' +
      '<div style="display:flex;gap:6px;margin-top:8px"><button class="primary" id="sig-save">Download PNG</button><button class="ghost" id="sig-clr">Clear</button><button class="ghost" id="sig-prt">Print Page</button></div></div>';
    var cv = $("sig-cv"), ctx = cv.getContext("2d"), drawing = false;
    ctx.strokeStyle = "#111"; ctx.lineWidth = 2.5; ctx.lineCap = "round";
    cv.onmousedown = function(e){ drawing = true; ctx.beginPath(); ctx.moveTo(e.offsetX * (cv.width / cv.clientWidth), e.offsetY * (cv.height / cv.clientHeight)); };
    cv.onmousemove = function(e){ if (!drawing) return; ctx.lineTo(e.offsetX * (cv.width / cv.clientWidth), e.offsetY * (cv.height / cv.clientHeight)); ctx.stroke(); };
    window.addEventListener("mouseup", function(){ drawing = false; });
    $("sig-clr").onclick = function(){ ctx.clearRect(0, 0, cv.width, cv.height); };
    $("sig-save").onclick = function(){ var a = document.createElement("a"); a.href = cv.toDataURL("image/png"); a.download="signature.png"; a.click(); };
    $("sig-prt").onclick = function(){ send("print"); };
  }

  function openImp(){
    $("pw-body").innerHTML = '<div class="card"><b>Diagnostics, Flags & Importer</b><div style="display:flex;flex-direction:column;gap:6px;margin-top:8px">' +
      '<button class="ghost" id="im-fl">Open Browser Flags (sps://flags)</button>' +
      '<button class="ghost" id="im-pl">Open Enterprise Policy (sps://policy)</button>' +
      '<button class="ghost" id="im-tk">Open Task Manager (Shift+Esc)</button>' +
      '<button class="ghost" id="im-br">Open Browser Data Importer</button>' +
      '</div></div>';
    $("im-fl").onclick = function(){ send("openInternal", { url: "sps://flags" }); };
    $("im-pl").onclick = function(){ send("openInternal", { url: "sps://policy" }); };
    $("im-tk").onclick = function(){ send("openInternal", { url: "sps://tasks" }); };
    $("im-br").onclick = function(){ send("openInternal", { url: "sps://tools" }); };
  }

  $("pw-col").onclick = openCollections;
  $("pw-rss").onclick = openRss;
  $("pw-gx").onclick = openGx;
  $("pw-rec").onclick = openRecorder;
  $("pw-usr").onclick = openUserscripts;
  $("pw-chn").onclick = openChains;
  $("pw-pad").onclick = openPad;
  $("pw-imp").onclick = openImp;
  openCollections();
}
