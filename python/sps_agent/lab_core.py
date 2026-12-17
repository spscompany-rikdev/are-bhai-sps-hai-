"""SPS Lab core (pure Python, no GUI). Same tools as the Python browser; used by the agent via /v1/lab/*.
Generated from sps_hub.py of the Python browser by tools/sync_lab.py - do not edit by hand."""
"""
SPS Lab (v41): Page X-Ray, Change Radar and 45+ small tools.  EVERYTHING here runs on your computer - no network request is made.
Open it: Menu -> SPS Lab, or Ctrl+Alt+L.
"""
import os, re, json, time, hashlib, base64, uuid, secrets, string, difflib, datetime, colorsys
from urllib.parse import urlparse, parse_qsl, urlencode, urlunparse, quote, unquote

# ───────────────────────── page tools (JavaScript, run inside the current page) ─────────────────────────
def _css(id_, css):
    """Toggle a <style> element in the page."""
    return ("(function(){var i='%s',e=document.getElementById(i);if(e){e.remove();return 'Off';}"
            "e=document.createElement('style');e.id=i;e.textContent=%s;(document.head||document.documentElement).appendChild(e);return 'On';})()"
            % (id_, json.dumps(css)))

_J_XRAY = r"""(function(){
 var h=location.hostname, root=h.split('.').slice(-2).join('.');
 var res=performance.getEntriesByType('resource'), hosts={}, types={};
 res.forEach(function(r){try{var u=new URL(r.name);var k=u.hostname;hosts[k]=(hosts[k]||0)+1;types[r.initiatorType]=(types[r.initiatorType]||0)+1;}catch(e){}});
 var third=Object.keys(hosts).filter(function(k){return k.split('.').slice(-2).join('.')!==root;});
 var known=/google-analytics|googletagmanager|doubleclick|googlesyndication|facebook\.net|facebook\.com|connect\.facebook|hotjar|segment\.|mixpanel|amplitude|criteo|taboola|outbrain|scorecardresearch|quantserve|adsystem|adnxs|clarity\.ms|tiktok|snap\.licdn|ads-twitter|bat\.bing|yandex\.ru\/metrika|fullstory|mouseflow|newrelic|optimizely|matomo|pinterest\.com\/ct/i;
 var trackers=third.filter(function(k){return known.test(k);});
 var ifr=[].slice.call(document.querySelectorAll('iframe')), hid=ifr.filter(function(f){var r=f.getBoundingClientRect();return r.width<3||r.height<3||getComputedStyle(f).display==='none';});
 var forms=[].slice.call(document.forms).filter(function(f){try{return f.action&&new URL(f.action,location.href).hostname!==h;}catch(e){return false;}}).map(function(f){return f.action;});
 var pix=[].slice.call(document.images).filter(function(i){return i.naturalWidth<=1&&i.naturalHeight<=1&&i.src;}).length;
 var ck=document.cookie?document.cookie.split(';').length:0, ls=0,ss=0; try{ls=localStorage.length;ss=sessionStorage.length;}catch(e){}
 var pw=document.querySelectorAll('input[type=password]').length;
 var fp=[];var inl=[].slice.call(document.scripts).filter(function(x){return !x.src;}).map(function(x){return x.textContent||'';}).join('\n').slice(0,600000);
 [['toDataURL','canvas fingerprinting'],['getImageData','canvas readback'],['AudioContext','audio fingerprinting'],['getBattery','battery status'],['navigator.plugins','plugin list'],['deviceMemory','device memory'],['hardwareConcurrency','CPU core count'],['WebGLRenderingContext','WebGL probing'],['getClientRects','font probing']].forEach(function(p){if(inl.indexOf(p[0])>=0)fp.push(p[1]);});
 return JSON.stringify({host:h,https:location.protocol==='https:',requests:res.length,types:types,third:third,trackers:trackers,hosts:hosts,iframes:ifr.length,hidden_iframes:hid.length,
   cross_forms:forms,pixels:pix,cookies_visible:ck,local_storage:ls,session_storage:ss,pw_fields:pw,fingerprint_hints:fp,scripts:document.scripts.length,
   ext_scripts:[].slice.call(document.scripts).filter(function(s){try{return s.src&&new URL(s.src).hostname!==h;}catch(e){return false;}}).length});
})()"""

_J_LINKS = r"""(function(){var s={},o=[],ext=0,int_=0;[].slice.call(document.querySelectorAll('a[href]')).forEach(function(a){var u=a.href;if(/^https?:/.test(u)&&!s[u]){s[u]=1;var e=a.hostname!==location.hostname;if(e)ext++;else int_++;o.push((e?'[ext] ':'[int] ')+(a.textContent||'').trim().replace(/\s+/g,' ').slice(0,70)+'\t'+u);}});return o.length+' links  ('+int_+' on this site, '+ext+' to other sites)\n\n'+o.join('\n');})()"""
_J_IMAGES = r"""(function(){var s={},o=[];[].slice.call(document.images).forEach(function(i){var u=i.currentSrc||i.src;if(u&&!s[u]){s[u]=1;o.push(i.naturalWidth+'x'+i.naturalHeight+'\t'+u);}});return o.length+' images\n\n'+o.join('\n');})()"""
_J_CONTACTS = r"""(function(){var t=document.body.innerText||'';var e=t.match(/[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}/g)||[];var p=t.match(/\+?\d[\d\s().-]{8,}\d/g)||[];var m=[].slice.call(document.querySelectorAll('a[href^="mailto:"],a[href^="tel:"]')).map(function(a){return a.getAttribute('href').replace(/^(mailto:|tel:)/,'');});
 function u(a){return a.filter(function(x,i){return a.indexOf(x)===i;});}return 'E-mails:\n'+u(e.concat(m.filter(function(x){return x.indexOf('@')>0;}))).join('\n')+'\n\nPhone numbers:\n'+u(p.map(function(x){return x.trim();})).join('\n');})()"""
_J_WORDS = r"""(function(){var t=(document.body.innerText||'').trim();var w=t?t.split(/\s+/).length:0;var s=(t.match(/[.!?]+(\s|$)/g)||[]).length;return 'Words: '+w+'\nCharacters: '+t.length+'\nSentences (approx.): '+s+'\nReading time: about '+Math.max(1,Math.round(w/230))+' min (230 wpm)\nSpeaking time: about '+Math.max(1,Math.round(w/150))+' min';})()"""
_J_OUTLINE = r"""(function(){var o=[];[].slice.call(document.querySelectorAll('h1,h2,h3,h4,h5,h6')).forEach(function(h){var n=+h.tagName[1];o.push('  '.repeat(n-1)+h.tagName+'  '+(h.textContent||'').trim().replace(/\s+/g,' ').slice(0,100));});return o.length?o.join('\n'):'No headings on this page.';})()"""
_J_TABLE = r"""(function(){var ts=[].slice.call(document.querySelectorAll('table'));if(!ts.length)return '';ts.sort(function(a,b){return b.rows.length-a.rows.length;});var t=ts[0];
 return [].slice.call(t.rows).map(function(r){return [].slice.call(r.cells).map(function(c){var x=(c.innerText||'').trim().replace(/\s+/g,' ').replace(/"/g,'""');return '"'+x+'"';}).join(',');}).join('\n');})()"""
_J_COLORS = r"""(function(){var c={};[].slice.call(document.querySelectorAll('body *')).slice(0,1500).forEach(function(e){var s=getComputedStyle(e);[s.color,s.backgroundColor,s.borderTopColor].forEach(function(v){var m=v.match(/rgba?\((\d+),\s*(\d+),\s*(\d+)(?:,\s*([\d.]+))?/);if(m&&(m[4]===undefined||+m[4]>0.05)){var h='#'+[1,2,3].map(function(i){return ('0'+(+m[i]).toString(16)).slice(-2);}).join('');c[h]=(c[h]||0)+1;}});});
 return Object.keys(c).sort(function(a,b){return c[b]-c[a];}).slice(0,16).map(function(k){return k+'   x'+c[k];}).join('\n');})()"""
_J_FONTS = r"""(function(){var f={};[].slice.call(document.querySelectorAll('body *')).slice(0,1500).forEach(function(e){var s=getComputedStyle(e);var k=s.fontFamily.split(',')[0].replace(/["']/g,'').trim()+'  '+s.fontSize+' / '+s.fontWeight;f[k]=(f[k]||0)+1;});return Object.keys(f).sort(function(a,b){return f[b]-f[a];}).slice(0,20).map(function(k){return k+'   x'+f[k];}).join('\n');})()"""
_J_META = r"""(function(){var o=['Title: '+document.title,'URL: '+location.href,'Language: '+(document.documentElement.lang||'-'),'Charset: '+document.characterSet];[].slice.call(document.querySelectorAll('meta[name],meta[property]')).forEach(function(m){o.push((m.getAttribute('name')||m.getAttribute('property'))+': '+(m.content||''));});var c=document.querySelector('link[rel=canonical]');if(c)o.push('Canonical: '+c.href);return o.join('\n');})()"""
_J_TEXT = r"""(function(){return (document.body.innerText||'').replace(/\n{3,}/g,'\n\n').trim();})()"""
_J_MD = r"""(function(){var o=['# '+document.title,'Source: '+location.href,''];[].slice.call(document.querySelectorAll('h1,h2,h3,h4,p,li,pre,blockquote')).forEach(function(e){var t=(e.innerText||'').trim().replace(/\s+/g,' ');if(!t)return;var n=e.tagName;
 if(/^H[1-4]$/.test(n))o.push('\n'+'#'.repeat(+n[1]+0)+' '+t+'\n');else if(n==='LI')o.push('- '+t);else if(n==='PRE')o.push('```\n'+e.innerText+'\n```');else if(n==='BLOCKQUOTE')o.push('> '+t);else o.push(t+'\n');});return o.join('\n');})()"""
_J_ALT = r"""(function(){var m=[].slice.call(document.images).filter(function(i){return !i.alt;});var o=[].slice.call(document.querySelectorAll('input:not([type=hidden]),select,textarea')).filter(function(x){return (!x.labels||!x.labels.length)&&!x.getAttribute('aria-label');});
 m.forEach(function(i){i.style.outline='3px solid #e11';});return 'Images without alt text: '+m.length+' (outlined in red)\nForm fields without a label: '+o.length;})()"""
_J_STICKY = r"""(function(){var n=0;[].slice.call(document.querySelectorAll('body *')).forEach(function(e){var p=getComputedStyle(e).position;if(p==='fixed'||p==='sticky'){e.style.setProperty('display','none','important');n++;}});document.documentElement.style.setProperty('overflow','auto','important');document.body.style.setProperty('overflow','auto','important');return 'Hidden '+n+' fixed/sticky elements';})()"""
_J_UNLOCK = r"""(function(){['copy','cut','paste','contextmenu','selectstart','dragstart','mousedown'].forEach(function(t){document.addEventListener(t,function(e){e.stopImmediatePropagation();},true);});
 var s=document.createElement('style');s.textContent='*{-webkit-user-select:text!important;user-select:text!important}';document.head.appendChild(s);document.oncontextmenu=null;document.onselectstart=null;document.oncopy=null;return 'Copy / select / right-click unlocked';})()"""
_J_REVEAL = r"""(function(){var n=0;[].slice.call(document.querySelectorAll('input[type=password]')).forEach(function(i){i.type='text';n++;});return n+' password field(s) now visible';})()"""
_J_EDIT = r"""(function(){var on=document.designMode==='on';document.designMode=on?'off':'on';return on?'Edit mode Off':'Edit mode On: click and type anywhere (changes are NOT saved to the website)';})()"""
_J_STOPANIM = r"""(function(){var s=document.createElement('style');s.textContent='*,*::before,*::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}';document.head.appendChild(s);[].slice.call(document.querySelectorAll('video,audio')).forEach(function(v){try{v.pause();v.autoplay=false;}catch(e){}});return 'Animations and autoplay stopped';})()"""
_J_MUTE = r"""(function(){var n=0;[].slice.call(document.querySelectorAll('video,audio')).forEach(function(v){v.muted=true;v.pause();n++;});return 'Paused and muted '+n+' media element(s)';})()"""
_J_FOCUSP = r"""(function(){if(window.__spsFocus){document.removeEventListener('mouseover',window.__spsFocus);var s=document.getElementById('sps-focus-css');if(s)s.remove();[].slice.call(document.querySelectorAll('.sps-focus-on')).forEach(function(e){e.classList.remove('sps-focus-on');});window.__spsFocus=null;return 'Off';}
 var s=document.createElement('style');s.id='sps-focus-css';s.textContent='p,li,h1,h2,h3,h4,blockquote,pre{opacity:.25;transition:opacity .15s}.sps-focus-on{opacity:1!important}';document.head.appendChild(s);
 window.__spsFocus=function(e){var t=e.target.closest&&e.target.closest('p,li,h1,h2,h3,h4,blockquote,pre');[].slice.call(document.querySelectorAll('.sps-focus-on')).forEach(function(x){x.classList.remove('sps-focus-on');});if(t)t.classList.add('sps-focus-on');};document.addEventListener('mouseover',window.__spsFocus);return 'On: only the paragraph under the mouse is bright';})()"""
_J_RULER = r"""(function(){var r=document.getElementById('sps-ruler');if(r){r.remove();document.removeEventListener('mousemove',window.__spsRuler);return 'Off';}
 r=document.createElement('div');r.id='sps-ruler';r.style.cssText='position:fixed;left:0;right:0;height:34px;background:rgba(255,235,59,.28);border-top:2px solid rgba(0,0,0,.35);border-bottom:2px solid rgba(0,0,0,.35);pointer-events:none;z-index:2147483647;top:40%';document.body.appendChild(r);
 window.__spsRuler=function(e){r.style.top=(e.clientY-17)+'px';};document.addEventListener('mousemove',window.__spsRuler);return 'On: the yellow band follows the mouse';})()"""
_J_SCROLL = r"""(function(){if(window.__spsScroll){clearInterval(window.__spsScroll);window.__spsScroll=null;return 'Auto-scroll Off';}window.__spsScroll=setInterval(function(){window.scrollBy(0,1);},16);return 'Auto-scroll On (run again to stop)';})()"""
_J_TOP = r"""(function(){var h=document.body.scrollHeight;var y=window.scrollY+innerHeight;return 'Scrolled '+Math.round(Math.min(100,100*y/h))+'% of the page ('+Math.round(h/innerHeight)+' screens long)';})()"""

PAGE_TOOLS = [  # (category, name, hint, kind, payload)   kind: "js" -> toast, "report" -> window, "css" -> toggle
    ("Inspect", "Page X-Ray", "Who this page talks to: trackers, hidden frames, cross-site forms, privacy score", "xray", None),
    ("Inspect", "All links", "List every link on the page", "report", _J_LINKS),
    ("Inspect", "All images", "List every image address with its size", "report", _J_IMAGES),
    ("Inspect", "E-mails and phones", "Find e-mail addresses and phone numbers", "report", _J_CONTACTS),
    ("Inspect", "Word count", "Words, reading time", "report", _J_WORDS),
    ("Inspect", "Headings outline", "Table of contents from headings", "report", _J_OUTLINE),
    ("Inspect", "Page colors", "Most used colors", "report", _J_COLORS),
    ("Inspect", "Fonts used", "Font families and sizes", "report", _J_FONTS),
    ("Inspect", "Meta tags", "Title, description, social tags", "report", _J_META),
    ("Inspect", "Accessibility check", "Images without alt text, unlabeled fields", "js", _J_ALT),
    ("Inspect", "Scroll progress", "How far down you are", "js", _J_TOP),
    ("Copy", "Copy page text", "Clean text to clipboard", "copy", _J_TEXT),
    ("Copy", "Copy as Markdown", "Headings, lists, quotes", "copy", _J_MD),
    ("Copy", "Copy table as CSV", "Largest table on the page", "copy", _J_TABLE),
    ("Copy", "Unlock copy and right-click", "Allow select/copy on sites that block it", "js", _J_UNLOCK),
    ("Read", "Focus paragraph", "Dim everything except the paragraph under the mouse", "js", _J_FOCUSP),
    ("Read", "Reading ruler", "A yellow band that follows the mouse", "js", _J_RULER),
    ("Read", "Auto-scroll", "Slow hands-free scrolling", "js", _J_SCROLL),
    ("Read", "Dyslexia-friendly text", "Wide spacing, plain font", "css", ("sps-dys", "*{font-family:Verdana,Tahoma,Arial,sans-serif!important;letter-spacing:.06em!important;word-spacing:.16em!important;line-height:1.7!important}")),
    ("Read", "Bigger text", "Make text 125% bigger", "css", ("sps-big", "html{zoom:1.25}")),
    ("Read", "Narrow column", "Readable line width", "css", ("sps-col", "body{max-width:760px!important;margin:0 auto!important;padding:0 16px!important}")),
    ("Read", "Warm night filter", "Gentler colors at night", "css", ("sps-warm", "html{filter:sepia(.55) brightness(.9) contrast(.95)}")),
    ("Read", "Invert colors", "Quick dark mode for any page", "css", ("sps-inv", "html{filter:invert(1) hue-rotate(180deg)}img,video,canvas,svg{filter:invert(1) hue-rotate(180deg)}")),
    ("Read", "Grayscale", "Remove color distraction", "css", ("sps-gray", "html{filter:grayscale(1)}")),
    ("Clean", "Remove sticky banners", "Hide fixed headers, cookie bars, chat bubbles", "js", _J_STICKY),
    ("Clean", "Hide images", "Text only", "css", ("sps-noimg", "img,picture,video,svg,canvas,iframe{display:none!important}")),
    ("Clean", "Stop animations and autoplay", "Freeze motion, pause videos", "js", _J_STOPANIM),
    ("Clean", "Pause and mute all media", "Silence every video/audio", "js", _J_MUTE),
    ("Debug", "Outline all elements", "See the box of every element", "css", ("sps-outl", "*{outline:1px solid rgba(255,0,80,.55)!important}")),
    ("Debug", "Edit this page", "Type directly on the page (not saved)", "js", _J_EDIT),
    ("Debug", "Show passwords on page", "Turn password dots into text", "js", _J_REVEAL),
    ("Debug", "Highlight links", "Yellow background on every link", "css", ("sps-hl", "a[href]{background:#fff59d!important;color:#000!important;outline:1px solid #f9a825!important}")),
]


_J_COOKIES = r"""(function(){var o=[];var c=document.cookie?document.cookie.split(';'):[];o.push('Cookies readable by scripts: '+c.length);c.forEach(function(x){var n=x.split('=')[0].trim();o.push('  '+n+'  ('+x.length+' chars)');});
 o.push('(cookies marked HttpOnly are hidden from scripts on purpose, so the real number can be higher)');
 function dump(st,name){try{o.push('');o.push(name+': '+st.length+' entries');for(var i=0;i<st.length&&i<60;i++){var k=st.key(i);o.push('  '+k+'  ('+(st.getItem(k)||'').length+' chars)');}}catch(e){o.push(name+': blocked');}}
 dump(localStorage,'Local storage');dump(sessionStorage,'Session storage');return o.join('\n');})()"""
_J_FREQ = r"""(function(){var t=((document.body.innerText||'').toLowerCase().match(/[a-z\u0900-\u097f\u0980-\u09ff']{3,}/g)||[]);var stop={the:1,and:1,for:1,are:1,but:1,not:1,you:1,all:1,can:1,her:1,was:1,one:1,our:1,out:1,has:1,have:1,this:1,that:1,with:1,from:1,they:1,will:1,what:1,when:1,your:1,more:1,been:1,their:1,which:1,about:1,there:1,were:1,into:1,than:1,them:1,then:1,also:1,its:1,his:1,how:1,who:1};var f={};t.forEach(function(w){if(!stop[w])f[w]=(f[w]||0)+1;});return Object.keys(f).sort(function(a,b){return f[b]-f[a];}).slice(0,30).map(function(k){return f[k]+'\t'+k;}).join('\n')||'No words found.';})()"""
_J_READ = r"""(function(){var t=(document.body.innerText||'').trim();var w=t.split(/\s+/).filter(Boolean);var s=Math.max(1,(t.match(/[.!?]+(\s|$)/g)||[]).length);function syl(x){x=x.toLowerCase().replace(/[^a-z]/g,'');if(!x)return 0;var m=x.replace(/e$/,'').match(/[aeiouy]+/g);return Math.max(1,m?m.length:1);}
 var sy=0;w.forEach(function(x){sy+=syl(x);});var n=w.length;if(n<30)return 'Not enough text on this page for a score.';var fre=206.835-1.015*(n/s)-84.6*(sy/n);var g=0.39*(n/s)+11.8*(sy/n)-15.59;
 var lab=fre>=90?'very easy':fre>=70?'easy':fre>=60?'plain English':fre>=50?'fairly hard':fre>=30?'hard':'very hard';return 'Flesch reading ease: '+fre.toFixed(0)+'  ('+lab+')\nGrade level: about '+Math.max(0,g).toFixed(1)+'\nWords: '+n+'   Sentences: '+s+'   Avg words per sentence: '+(n/s).toFixed(1)+'\n(Scores are made for English text.)';})()"""
_J_WEIGHT = r"""(function(){var r=performance.getEntriesByType('resource'),t={},tot=0,big=[];r.forEach(function(e){var b=e.transferSize||e.encodedBodySize||0;var k=e.initiatorType||'other';t[k]=(t[k]||0)+b;tot+=b;big.push([b,e.name]);});big.sort(function(a,b){return b[0]-a[0];});
 function kb(x){return (x/1024).toFixed(0)+' KB';}var o=['Total transferred: '+kb(tot)+' in '+r.length+' requests',''];Object.keys(t).sort(function(a,b){return t[b]-t[a];}).forEach(function(k){o.push('  '+k+': '+kb(t[k]));});o.push('','Largest files:');big.slice(0,10).forEach(function(x){o.push('  '+kb(x[0])+'  '+x[1].slice(0,110));});return o.join('\n');})()"""
_J_TIMING = r"""(function(){var n=performance.getEntriesByType('navigation')[0];if(!n)return 'No timing data for this page.';function ms(x){return Math.round(x)+' ms';}var o=['DNS lookup: '+ms(n.domainLookupEnd-n.domainLookupStart),'Connect: '+ms(n.connectEnd-n.connectStart),'Wait for first byte: '+ms(n.responseStart-n.requestStart),'Download: '+ms(n.responseEnd-n.responseStart),'DOM ready: '+ms(n.domContentLoadedEventEnd),'Fully loaded: '+ms(n.loadEventEnd)];
 var p=performance.getEntriesByType('paint');p.forEach(function(e){o.push(e.name+': '+ms(e.startTime));});return o.join('\n');})()"""
_J_LD = r"""(function(){var o=[];[].slice.call(document.querySelectorAll('script[type="application/ld+json"]')).forEach(function(s,i){try{o.push('#'+(i+1)+'\n'+JSON.stringify(JSON.parse(s.textContent),null,2));}catch(e){o.push('#'+(i+1)+' (invalid JSON)');}});return o.length?o.join('\n\n'):'No structured data (JSON-LD) on this page.';})()"""
_J_QUOTE = r"""(function(){var s=String(window.getSelection()).trim();if(!s)return '';return '"'+s.replace(/\s+/g,' ')+'"\n- '+document.title+'\n'+location.href;})()"""
def _highlight_js(word):
    return ("(function(w){var id='sps-hlw';[].slice.call(document.querySelectorAll('mark.'+id)).forEach(function(m){var p=m.parentNode;p.replaceChild(document.createTextNode(m.textContent),m);p.normalize();});"
            "if(!w)return 'Cleared';var rx=new RegExp(w.replace(/[.*+?^${}()|[\\]\\\\]/g,'\\\\$&'),'gi');var n=0;var tw=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT,null);var list=[];while(tw.nextNode())list.push(tw.currentNode);"
            "list.forEach(function(t){if(!t.parentNode||/^(SCRIPT|STYLE|NOSCRIPT|TEXTAREA)$/.test(t.parentNode.nodeName))return;var v=t.nodeValue;if(!rx.test(v)){rx.lastIndex=0;return;}rx.lastIndex=0;var f=document.createDocumentFragment(),last=0,m;"
            "while((m=rx.exec(v))){f.appendChild(document.createTextNode(v.slice(last,m.index)));var k=document.createElement('mark');k.className=id;k.style.cssText='background:#ffeb3b;color:#000';k.textContent=m[0];f.appendChild(k);last=m.index+m[0].length;n++;if(m[0].length===0)rx.lastIndex++;}"
            "f.appendChild(document.createTextNode(v.slice(last)));t.parentNode.replaceChild(f,t);});var first=document.querySelector('mark.'+id);if(first)first.scrollIntoView({block:'center'});return n+' match(es) highlighted';})(%s)" % json.dumps(word))
def _cb(id_, m):
    svg = ("<svg xmlns='http://www.w3.org/2000/svg'><filter id='f'><feColorMatrix type='matrix' values='%s'/></filter></svg>" % m)
    return (id_, "html{filter:url(\"data:image/svg+xml;utf8,%s#f\")}" % quote(svg, safe="/:=' ;,.+-"))
_CB_PROT = "0.567 0.433 0 0 0  0.558 0.442 0 0 0  0 0.242 0.758 0 0  0 0 0 1 0"
_CB_DEUT = "0.625 0.375 0 0 0  0.7 0.3 0 0 0  0 0.3 0.7 0 0  0 0 0 1 0"
_CB_TRIT = "0.95 0.05 0 0 0  0 0.433 0.567 0 0  0 0.475 0.525 0 0  0 0 0 1 0"

PAGE_TOOLS += [
    ("Inspect", "Cookies and storage", "Cookie names, local/session storage entries", "report", _J_COOKIES),
    ("Inspect", "Word frequency", "Most used words on the page", "report", _J_FREQ),
    ("Inspect", "Readability score", "How easy is this page to read (Flesch)", "report", _J_READ),
    ("Inspect", "Page weight", "Download size by type, biggest files", "report", _J_WEIGHT),
    ("Inspect", "Load timing", "DNS, connect, first byte, load times", "report", _J_TIMING),
    ("Inspect", "Structured data (JSON-LD)", "Hidden data for search engines", "report", _J_LD),
    ("Copy", "Copy selection as quote", "Selected text + title + link", "copy", _J_QUOTE),
    ("Copy", "Save page text to a file", "Choose a .txt file to save the text", "save", _J_TEXT),
    ("Read", "Highlight a word", "Type a word; every match turns yellow", "prompt", _highlight_js),
    ("Read", "Dim the screen", "Lower the brightness of the page", "css", ("sps-dim", "html{filter:brightness(.6)}")),
    ("Read", "High contrast", "Black background, yellow text", "css", ("sps-hc", "*{background:#000!important;color:#ff0!important;border-color:#ff0!important}a{color:#0ff!important}")),
    ("Debug", "Show keyboard focus", "Red outline on the focused element", "css", ("sps-foc", "*:focus{outline:4px solid #f00!important;outline-offset:2px!important}")),
    ("Debug", "Color-blind view: red-blind", "Protanopia simulation", "css", _cb("sps-cb1", _CB_PROT)),
    ("Debug", "Color-blind view: green-blind", "Deuteranopia simulation", "css", _cb("sps-cb2", _CB_DEUT)),
    ("Debug", "Color-blind view: blue-blind", "Tritanopia simulation", "css", _cb("sps-cb3", _CB_TRIT)),
]


_J_AUDIT = """(function(){
  var dom=document.querySelectorAll('*').length;
  var imgs=[].slice.call(document.images);
  var noAlt=imgs.filter(function(i){return !i.alt;}).length;
  var noDim=imgs.filter(function(i){return !i.getAttribute('width')&&!i.getAttribute('height');}).length;
  var unlab=[].slice.call(document.querySelectorAll('input:not([type=hidden]),select,textarea')).filter(function(x){return (!x.labels||!x.labels.length)&&!x.getAttribute('aria-label');}).length;
  var https=location.protocol==='https:';
  var vp=!!document.querySelector('meta[name=viewport]');
  var desc=document.querySelector('meta[name=description]');
  var can=document.querySelector('link[rel=canonical]');
  var h1=document.querySelectorAll('h1').length;
  var lang=!!document.documentElement.lang;
  var scripts=document.scripts.length;
  var nav=performance.getEntriesByType('navigation')[0];
  var loadMs=nav?Math.round(nav.loadEventEnd||nav.domContentLoadedEventEnd||0):0;
  var perf=Math.max(20,100-(dom>1500?15:0)-(dom>3000?15:0)-(noDim>5?10:0)-(scripts>25?10:0)-(loadMs>2500?15:0));
  var a11y=Math.max(20,100-noAlt*6-unlab*8-(lang?0:12));
  var bp=Math.max(20,100-(https?0:25)-(vp?0:10)-(document.doctype?0:10));
  var seo=Math.max(20,100-(document.title?0:20)-(desc&&desc.content?0:20)-(can?0:10)-(h1===1?0:10));
  return ['=== LOCAL PAGE AUDIT (Lighthouse-style) ===',
    'Performance:    '+perf+'/100  (DOM nodes: '+dom+', Scripts: '+scripts+', Load: '+loadMs+' ms, Imgs w/o size: '+noDim+')',
    'Accessibility:  '+a11y+'/100  (Missing alt: '+noAlt+', Unlabeled inputs: '+unlab+', <html lang>: '+(lang?'yes':'NO')+')',
    'Best Practices: '+bp+'/100  (HTTPS: '+(https?'yes':'NO')+', Viewport: '+(vp?'yes':'NO')+', Doctype: '+(document.doctype?'yes':'NO')+')',
    'SEO:            '+seo+'/100  (Title: '+(document.title?'yes':'NO')+', Meta desc: '+(desc?'yes':'NO')+', Canonical: '+(can?'yes':'NO')+', H1 count: '+h1+')'].join('\\n');
})()"""

_J_COVERAGE = """(function(){
  var sheets=[].slice.call(document.styleSheets), total=0, used=0, blocked=0, unusedList=[];
  sheets.forEach(function(s){
    try{
      var rules=s.cssRules||[];
      for(var i=0;i<rules.length;i++){
        var r=rules[i]; if(!r.selectorText)continue; total++;
        try{ if(document.querySelector(r.selectorText)) used++; else if(unusedList.length<25) unusedList.push(r.selectorText); }
        catch(e){ used++; }
      }
    }catch(e){ blocked++; }
  });
  var pct=total?Math.round(used*100/total):100;
  return 'CSS Rules Checked: '+total+'  |  Used on page: '+used+' ('+pct+'%)  |  Unused: '+(total-used)+(blocked?'  |  Cross-origin sheets skipped: '+blocked:'')+'\\n\\nSample unused selectors:\\n'+(unusedList.join('\\n')||'None');
})()"""

_J_VITALS = """(function(){
  var id='sps-vitals-hud', ex=document.getElementById(id);
  if(ex){if(window.__spsVitalsRaf)cancelAnimationFrame(window.__spsVitalsRaf);ex.remove();return 'Web Vitals HUD Off';}
  var d=document.createElement('div'); d.id=id;
  d.setAttribute('style','all:initial;position:fixed;top:12px;left:12px;z-index:2147483647;background:rgba(18,22,30,.92);color:#e8eefc;font:12px/1.5 ui-monospace,monospace;padding:10px 13px;border-radius:10px;box-shadow:0 6px 20px rgba(0,0,0,.35);pointer-events:none;min-width:190px');
  document.body.appendChild(d);
  var frames=0, last=performance.now(), fps=60;
  function tick(now){
    frames++;
    if(now-last>=500){
      fps=Math.round(frames*1000/(now-last)); frames=0; last=now;
      var dom=document.querySelectorAll('*').length;
      var mem=(performance.memory)?Math.round(performance.memory.usedJSHeapSize/1048576)+' MB':'n/a';
      var nav=performance.getEntriesByType('navigation')[0];
      var ttfb=nav?Math.round(nav.responseStart-nav.requestStart)+' ms':'n/a';
      d.innerHTML='<b>WEB VITALS HUD</b><br>FPS: '+fps+'<br>DOM Nodes: '+dom+'<br>JS Heap: '+mem+'<br>TTFB: '+ttfb;
    }
    if(document.getElementById(id)) window.__spsVitalsRaf=requestAnimationFrame(tick);
  }
  window.__spsVitalsRaf=requestAnimationFrame(tick);
  return 'Web Vitals HUD On (run again to close)';
})()"""

_J_ZAP = """(function(){
  if(window.__spsZapOn){document.removeEventListener('mousemove',window.__spsZapMv,true);document.removeEventListener('click',window.__spsZapClk,true);if(window.__spsZapEl)window.__spsZapEl.style.outline='';window.__spsZapOn=false;return 'Distraction Control Off';}
  window.__spsZapOn=true; var host=location.hostname.toLowerCase();
  function sel(el){
    if(el.id)return '#'+CSS.escape(el.id);
    var p=[]; while(el&&el.nodeType===1&&el!==document.body&&p.length<4){
      var s=el.tagName.toLowerCase();
      if(el.className&&typeof el.className==='string'){var c=el.className.trim().split(/\\s+/)[0];if(c&&!/^sps-/.test(c))s+='.'+CSS.escape(c);}
      p.unshift(s); el=el.parentElement;
    }
    return p.join('>');
  }
  window.__spsZapMv=function(e){if(window.__spsZapEl)window.__spsZapEl.style.outline='';window.__spsZapEl=e.target;if(e.target&&e.target!==document.body)e.target.style.outline='3px dashed #ff3b30';};
  window.__spsZapClk=function(e){
    e.preventDefault(); e.stopPropagation();
    var el=e.target; if(!el||el===document.body||el===document.documentElement)return;
    el.style.transition='transform .28s ease,opacity .28s ease,filter .28s ease';
    el.style.transform='scale(.88)'; el.style.opacity='0'; el.style.filter='blur(6px)';
    var s=sel(el);
    setTimeout(function(){el.style.setProperty('display','none','important');},280);
    try{var a=JSON.parse(localStorage.getItem('__sps_zap_'+host)||'[]');if(a.indexOf(s)<0){a.push(s);localStorage.setItem('__sps_zap_'+host,JSON.stringify(a));}}catch(x){}
  };
  document.addEventListener('mousemove',window.__spsZapMv,true);
  document.addEventListener('click',window.__spsZapClk,true);
  return 'Distraction Control On: click any overlay/banner to vanish it (run again to stop)';
})()"""

_J_BOOST = """(function(){
  var id='sps-boost-ui', ex=document.getElementById(id); if(ex){ex.remove();return 'Boost editor closed';}
  var host=location.hostname.toLowerCase();
  var d=document.createElement('div'); d.id=id;
  d.setAttribute('style','all:initial;position:fixed;bottom:16px;right:16px;z-index:2147483647;background:#1e222b;color:#fff;font:13px system-ui,sans-serif;padding:14px;border-radius:14px;box-shadow:0 10px 30px rgba(0,0,0,.4);width:250px');
  d.innerHTML='<div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:8px"><b>Page Boost ('+encodeURIComponent(host)+')</b><button id="sbx" style="all:unset;cursor:pointer;padding:2px 6px">✕</button></div>'+
    '<label style="display:block;margin:6px 0">Bg <input id="sbbg" type="color" value="#ffffff"> Text <input id="sbfg" type="color" value="#111111"></label>'+
    '<label style="display:block;margin:6px 0">Font <select id="sbft" style="background:#2b313d;color:#fff;border:0;padding:3px 6px;border-radius:6px"><option value="">Default</option><option value="system-ui,sans-serif">Sans</option><option value="Georgia,serif">Serif</option><option value="ui-monospace,monospace">Mono</option></select></label>'+
    '<label style="display:block;margin:6px 0">Zoom <input id="sbzm" type="range" min="80" max="150" value="100"></label>'+
    '<div style="display:flex;gap:6px;margin-top:8px"><button id="sbapply" style="all:unset;cursor:pointer;background:#3f6fd6;padding:6px 10px;border-radius:8px;font-weight:600">Save Boost</button><button id="sbclr" style="all:unset;cursor:pointer;background:#353b48;padding:6px 10px;border-radius:8px">Reset</button></div>';
  document.body.appendChild(d);
  function apply(save){
    var css='html{zoom:'+(d.querySelector('#sbzm').value/100)+'}body{background:'+d.querySelector('#sbbg').value+'!important;color:'+d.querySelector('#sbfg').value+'!important}';
    var ft=d.querySelector('#sbft').value; if(ft)css+='*{font-family:'+ft+'!important}';
    var st=document.getElementById('sps-boost-css')||document.createElement('style'); st.id='sps-boost-css'; st.textContent=css;
    (document.head||document.documentElement).appendChild(st);
    if(save)try{localStorage.setItem('__sps_boost_'+host,css);}catch(e){}
  }
  d.querySelector('#sbapply').onclick=function(){apply(true);};
  d.querySelector('#sbclr').onclick=function(){var st=document.getElementById('sps-boost-css');if(st)st.remove();try{localStorage.removeItem('__sps_boost_'+host);}catch(e){}};
  d.querySelector('#sbx').onclick=function(){d.remove();};
  return 'Page Boost editor opened';
})()"""

_J_READALOUD = """(function(){
  var id='sps-readaloud-bar', ex=document.getElementById(id); if(ex){if(window.speechSynthesis)speechSynthesis.cancel();ex.remove();return 'Read Aloud closed';}
  if(!window.speechSynthesis)return 'Speech synthesis not supported on this engine';
  var d=document.createElement('div'); d.id=id;
  d.setAttribute('style','all:initial;position:fixed;top:12px;right:12px;z-index:2147483647;background:#1e222b;color:#fff;font:13px system-ui,sans-serif;padding:10px 14px;border-radius:999px;box-shadow:0 8px 24px rgba(0,0,0,.35);display:flex;align-items:center;gap:8px');
  d.innerHTML='<b>Read Aloud</b><select id="srav" style="max-width:130px;background:#2b313d;color:#fff;border:0;border-radius:6px;padding:3px"></select><input id="srar" type="range" min="0.7" max="2.0" step="0.1" value="1.0" style="width:65px"><button id="srap" style="all:unset;cursor:pointer;background:#3f6fd6;padding:4px 10px;border-radius:999px;font-weight:600">Play</button><button id="srax" style="all:unset;cursor:pointer;padding:2px 6px">✕</button>';
  document.body.appendChild(d);
  function fill(){var vs=speechSynthesis.getVoices();var sel=d.querySelector('#srav');sel.innerHTML='';vs.slice(0,25).forEach(function(v,i){var o=document.createElement('option');o.value=i;o.textContent=v.name.slice(0,22);sel.appendChild(o);});}
  fill(); speechSynthesis.onvoiceschanged=fill;
  d.querySelector('#srap').onclick=function(){
    if(speechSynthesis.speaking&&!speechSynthesis.paused){speechSynthesis.pause();this.textContent='Resume';return;}
    if(speechSynthesis.paused){speechSynthesis.resume();this.textContent='Pause';return;}
    var txt=(String(window.getSelection()).trim()||document.body.innerText||'').slice(0,12000);
    var u=new SpeechSynthesisUtterance(txt); var vs=speechSynthesis.getVoices(); var idx=+d.querySelector('#srav').value||0; if(vs[idx])u.voice=vs[idx];
    u.rate=+d.querySelector('#srar').value||1; u.onend=function(){d.querySelector('#srap').textContent='Play';};
    speechSynthesis.speak(u); this.textContent='Pause';
  };
  d.querySelector('#srax').onclick=function(){speechSynthesis.cancel();d.remove();};
  return 'Read Aloud bar opened';
})()"""

_J_RESPONSIVE = """(function(){
  var id='sps-resp-ov', ex=document.getElementById(id); if(ex){ex.remove();return 'Responsive Tester closed';}
  var ov=document.createElement('div'); ov.id=id;
  ov.setAttribute('style','all:initial;position:fixed;inset:0;z-index:2147483647;background:#111318;color:#fff;font:13px system-ui,sans-serif;display:flex;flex-direction:column;padding:12px;gap:10px;overflow:auto');
  ov.innerHTML='<div style="display:flex;justify-content:space-between;align-items:center"><b>Multi-Viewport Responsive Tester — '+location.href.slice(0,70).replace(/[<>&\"']/g,'')+'</b><button id="srx" style="all:unset;cursor:pointer;background:#e11;padding:6px 12px;border-radius:8px;font-weight:600">Close</button></div>'+
    '<div style="display:flex;gap:14px;align-items:flex-start;overflow:auto;flex:1">'+
    '<div><div style="margin-bottom:4px;opacity:.8">Mobile (375×667)</div><iframe src="'+location.href.replace(/[<>&\"']/g,'')+'" style="width:375px;height:667px;border:2px solid #333;border-radius:12px;background:#fff"></iframe></div>'+
    '<div><div style="margin-bottom:4px;opacity:.8">Tablet (768×800)</div><iframe src="'+location.href.replace(/[<>&\"']/g,'')+'" style="width:768px;height:800px;border:2px solid #333;border-radius:12px;background:#fff"></iframe></div>'+
    '<div><div style="margin-bottom:4px;opacity:.8">Desktop (1280×800)</div><iframe src="'+location.href.replace(/[<>&\"']/g,'')+'" style="width:1280px;height:800px;border:2px solid #333;border-radius:12px;background:#fff"></iframe></div>'+
    '</div>';
  document.body.appendChild(ov);
  ov.querySelector('#srx').onclick=function(){ov.remove();};
  return 'Multi-Viewport Responsive Tester opened';
})()"""

_J_VIEWSOURCE = """(function(){
  var id='sps-src-ov', ex=document.getElementById(id); if(ex){ex.remove();return 'View Source closed';}
  var html='<!DOCTYPE html>\\n'+document.documentElement.outerHTML;
  var ov=document.createElement('div'); ov.id=id;
  ov.setAttribute('style','all:initial;position:fixed;inset:20px;z-index:2147483647;background:#161922;color:#dce4f5;font:12px/1.55 ui-monospace,monospace;border-radius:12px;box-shadow:0 12px 40px rgba(0,0,0,.5);display:flex;flex-direction:column;overflow:hidden;border:1px solid #2e3546');
  var hd=document.createElement('div'); hd.setAttribute('style','display:flex;justify-content:space-between;align-items:center;padding:10px 14px;background:#1f2430;border-bottom:1px solid #2e3546;font-family:system-ui,sans-serif');
  hd.innerHTML='<b>Page Source ('+html.length+' chars)</b><div style="display:flex;gap:8px"><button id="sscp" style="all:unset;cursor:pointer;background:#3f6fd6;color:#fff;padding:5px 10px;border-radius:6px">Copy HTML</button><button id="ssx" style="all:unset;cursor:pointer;background:#353b48;color:#fff;padding:5px 10px;border-radius:6px">Close</button></div>';
  var pre=document.createElement('pre'); pre.setAttribute('style','margin:0;padding:14px;overflow:auto;flex:1;white-space:pre-wrap;word-break:break-word');
  pre.textContent=html.split('\\n').map(function(l,i){return String(i+1).padStart(4,' ')+' | '+l;}).join('\\n');
  ov.appendChild(hd); ov.appendChild(pre); document.body.appendChild(ov);
  hd.querySelector('#sscp').onclick=function(){navigator.clipboard&&navigator.clipboard.writeText(html);};
  hd.querySelector('#ssx').onclick=function(){ov.remove();};
  return 'View Source opened';
})()"""

PAGE_TOOLS += [
    ("Inspect", "Local Page Audit (Lighthouse)", "Performance, Accessibility, Best Practices & SEO score", "report", _J_AUDIT),
    ("Debug", "CSS Coverage", "Used vs unused CSS rules on this page", "report", _J_COVERAGE),
    ("Debug", "Web Vitals & FPS HUD", "Live FPS, DOM nodes, JS heap and TTFB overlay", "js", _J_VITALS),
    ("Clean", "Distraction Control (Zap)", "Click any popup or overlay to vanish & remember it", "js", _J_ZAP),
    ("Read", "Page Boost (Visual Editor)", "Customize colors, font and zoom per website", "js", _J_BOOST),
    ("Read", "Neural Read Aloud Bar", "Floating voice reader with speed and voice picker", "js", _J_READALOUD),
    ("Debug", "Responsive Viewport Tester", "Side-by-side Mobile, Tablet and Desktop preview", "js", _J_RESPONSIVE),
    ("Debug", "Pretty-Print View Source", "Line-numbered HTML source viewer with copy", "js", _J_VIEWSOURCE),
]

# ───────────────────────── text tools (Python, no page needed) ─────────────────────────
def _pw(a, b):
    t = (a or "20").lower(); m = re.search(r"\d+", t)
    n = max(8, min(128, int(m.group(0)))) if m else 20
    sym = "nosym" not in t; amb = "noamb" in t
    al = string.ascii_letters + string.digits + ("!@#$%^&*()-_=+[]{}:,.?" if sym else "")
    if amb: al = "".join(c for c in al if c not in "O0oIl1|")
    while True:
        p = "".join(secrets.choice(al) for _ in range(n))
        if any(c.islower() for c in p) and any(c.isupper() for c in p) and any(c.isdigit() for c in p) and (not sym or any(not c.isalnum() for c in p)):
            break
    bits = n * __import__("math").log2(len(al))
    return "%s\n\nLength %d, about %d bits of strength.\nOptions: add  nosym  (letters+digits only)  and/or  noamb  (no look-alike characters like O0 Il1).\n(made with your computer's secure random generator; never sent anywhere)" % (p, n, bits)

_WORDS = ("amber anchor apple arrow aspen atlas bamboo beacon birch breeze cactus candle canyon cedar cherry cliff cloud clover comet coral crane crystal daisy delta desert dolphin dragon eagle ember falcon fern fjord forest fox galaxy garden glacier granite harbor hazel heron island jade jasmine jungle kernel kettle lagoon lantern lemon lily lotus maple meadow mint mist moon moss nectar nova oak ocean olive onyx orchid otter panda pearl pebble pine planet plum pond prairie quartz quill raven reef ridge river robin sage sand shadow silver sky spark spruce storm summit sun swan thunder tiger topaz tulip valley velvet violet willow wind winter wolf yarrow zephyr").split()
def _phrase(a, b):
    try: n = max(3, min(12, int((a or "5").strip() or 5)))
    except ValueError: n = 5
    return "-".join(secrets.choice(_WORDS) for _ in range(n)) + "\n\n%d words from a list of %d: about %d bits. Easy to type, hard to guess." % (n, len(_WORDS), int(n * __import__("math").log2(len(_WORDS))))

def _hash(a, b):
    d = (a or "").encode("utf-8")
    return "\n".join("%-7s %s" % (n.upper(), hashlib.new(n, d).hexdigest()) for n in ("md5", "sha1", "sha256", "sha512"))
def _b64e(a, b): return base64.b64encode((a or "").encode("utf-8")).decode()
def _b64d(a, b):
    try: return base64.b64decode((a or "").strip() + "=" * (-len((a or "").strip()) % 4)).decode("utf-8", "replace")
    except Exception as e: return "Not valid Base64: %s" % e
def _urle(a, b): return quote(a or "", safe="")
def _urld(a, b): return unquote(a or "")
def _urlp(a, b):
    u = urlparse((a or "").strip())
    o = ["Scheme:   %s" % u.scheme, "Host:     %s" % u.hostname, "Port:     %s" % (u.port or "-"), "Path:     %s" % u.path, "Fragment: %s" % u.fragment, "", "Query parameters:"]
    o += ["  %s = %s" % kv for kv in parse_qsl(u.query, keep_blank_values=True)] or ["  (none)"]
    return "\n".join(o)
_TRACK = re.compile(r"^(utm_.*|fbclid|gclid|dclid|msclkid|mc_eid|mc_cid|igshid|yclid|_hsenc|_hsmi|ref_|ref|referrer|spm|si|feature|pk_.*|vero_.*|oly_.*|s_cid|wt\..*|cmpid|campaign|trk|trkid|ck_subscriber_id)$", re.I)
def _clean(a, b):
    out = []
    for line in (a or "").splitlines():
        line = line.strip()
        if not line: continue
        try:
            u = urlparse(line); q = [(k, v) for k, v in parse_qsl(u.query, keep_blank_values=True) if not _TRACK.match(k)]
            out.append(urlunparse(u._replace(query=urlencode(q))))
        except Exception: out.append(line)
    return "\n".join(out)
def _json(a, b):
    try: d = json.loads(a)
    except json.JSONDecodeError as e: return "Not valid JSON: %s\nAt line %d, column %d" % (e.msg, e.lineno, e.colno)
    except Exception as e: return "Not valid JSON: %s" % e
    def count(x): return 1 + (sum(count(v) for v in x.values()) if isinstance(x, dict) else sum(count(v) for v in x) if isinstance(x, list) else 0)
    kind = type(d).__name__
    return "Valid JSON (%s, %d values)\n\nPretty:\n%s\n\nSorted keys:\n%s\n\nMinified:\n%s" % (kind, count(d), json.dumps(d, indent=2, ensure_ascii=False), json.dumps(d, indent=2, ensure_ascii=False, sort_keys=True), json.dumps(d, separators=(",", ":"), ensure_ascii=False))
def _ts(a, b):
    s = (a or "").strip()
    try:
        if not s or s.lower() == "now": t = time.time()
        else:
            t = float(s)
            if t > 1e12: t /= 1000.0
        dt = datetime.datetime.fromtimestamp(t); u = datetime.datetime.utcfromtimestamp(t)
        return "Local: %s\nUTC:   %s\nUnix:  %d" % (dt.isoformat(" ", "seconds"), u.isoformat(" ", "seconds"), int(t))
    except ValueError:
        try:
            dt = datetime.datetime.fromisoformat(s); return "Unix: %d" % int(dt.timestamp())
        except Exception: return "Type a Unix time (e.g. 1700000000), a date like 2026-11-12 10:30, or 'now'."
def _case(a, b):
    t = a or ""
    return "UPPER:    %s\nlower:    %s\nTitle:    %s\nSentence: %s\nsnake:    %s\nkebab:    %s\ncamel:    %s" % (
        t.upper(), t.lower(), t.title(), t.capitalize(), re.sub(r"\W+", "_", t.strip().lower()), re.sub(r"\W+", "-", t.strip().lower()),
        (lambda w: (w[0].lower() + "".join(x.title() for x in w[1:])) if w else "")(re.findall(r"[A-Za-z0-9]+", t)))
def _lines(a, b):
    ls = (a or "").splitlines(); seen = []; [seen.append(x) for x in ls if x not in seen]
    return "Sorted:\n%s\n\nUnique (original order):\n%s\n\nLines: %d, unique: %d" % ("\n".join(sorted(ls, key=str.lower)), "\n".join(seen), len(ls), len(seen))
def _uuid(a, b):
    try: n = max(1, min(50, int((a or "5").strip() or 5)))
    except ValueError: n = 5
    return "\n".join(str(uuid.uuid4()) for _ in range(n))
def _color(a, b):
    s = (a or "").strip().lstrip("#")
    try:
        if re.fullmatch(r"[0-9a-fA-F]{6}", s): r, g, bl = int(s[:2], 16), int(s[2:4], 16), int(s[4:], 16)
        elif re.fullmatch(r"[0-9a-fA-F]{3}", s): r, g, bl = (int(c * 2, 16) for c in s)
        else:
            r, g, bl = [int(x) for x in re.findall(r"\d+", s)[:3]]
        h, l, sa = colorsys.rgb_to_hls(r / 255, g / 255, bl / 255)
        lum = (0.2126 * r + 0.7152 * g + 0.0722 * bl) / 255
        return "HEX  #%02x%02x%02x\nRGB  %d, %d, %d\nHSL  %d, %d%%, %d%%\nText on it should be: %s" % (r, g, bl, r, g, bl, h * 360, sa * 100, l * 100, "black" if lum > .55 else "white")
    except Exception: return "Type a color like #1a73e8 or 26,115,232"
def _regex(a, b):
    try: rx = re.compile(a or "")
    except re.error as e: return "Pattern error: %s" % e
    ms = list(rx.finditer(b or ""))
    return "%d match(es)\n\n" % len(ms) + "\n".join("%d: %r%s" % (i + 1, m.group(0), ("  groups=%r" % (m.groups(),)) if m.groups() else "") for i, m in enumerate(ms[:200]))
def _diff(a, b):
    d = list(difflib.unified_diff((a or "").splitlines(), (b or "").splitlines(), "A", "B", lineterm="", n=1))
    return "\n".join(d) if d else "The two texts are identical."
def _stats(a, b):
    t = a or ""; w = t.split()
    return "Characters: %d\nWithout spaces: %d\nWords: %d\nLines: %d\nUnique words: %d" % (len(t), len(re.sub(r"\s", "", t)), len(w), len(t.splitlines()), len({x.lower() for x in w}))
def _pct(a, b):
    try:
        nums = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", a or "")]
        x, y = nums[0], nums[1]
        return "%g is %.2f%% of %g\n%g + %.0f%% = %g\n%g - %.0f%% = %g" % (x, (x / y * 100) if y else float("nan"), y, y, x, y * (1 + x / 100), y, x, y * (1 - x / 100))
    except Exception: return "Type two numbers, e.g.  15 200"
def _units(a, b):
    m = re.match(r"\s*(-?\d+(?:\.\d+)?)\s*([a-zA-Z°/]+)", a or "")
    if not m: return "Type a value with a unit, e.g.  5 km   or   72 f   or  10 kg"
    v = float(m.group(1)); u = m.group(2).lower().replace("°", "")
    L = {"km": 1000, "m": 1, "cm": .01, "mm": .001, "mi": 1609.344, "ft": .3048, "in": .0254, "yd": .9144}
    W = {"kg": 1, "g": .001, "lb": .45359237, "oz": .028349523}
    if u in L: return "\n".join("%g %s = %g %s" % (v, u, v * L[u] / L[k], k) for k in L if k != u)
    if u in W: return "\n".join("%g %s = %g %s" % (v, u, v * W[u] / W[k], k) for k in W if k != u)
    if u in ("c", "f", "k"):
        c = v if u == "c" else (v - 32) * 5 / 9 if u == "f" else v - 273.15
        return "%.2f C\n%.2f F\n%.2f K" % (c, c * 9 / 5 + 32, c + 273.15)
    return "Unknown unit. Try km, m, cm, mi, ft, in, kg, lb, oz, c, f, k."

# (name, hint, label1, label2 or None, function, default input)
TEXT_TOOLS = [
    ("Password generator", "Strong random password (options: nosym, noamb)", "Length (8-128) + options", None, _pw, "20"),
    ("Passphrase generator", "Random words, easy to type", "Number of words (3-12)", None, _phrase, "5"),
    ("Hash calculator", "MD5 / SHA-1 / SHA-256 / SHA-512 of text", "Text", None, _hash, ""),
    ("Base64 encode", "Text to Base64", "Text", None, _b64e, ""),
    ("Base64 decode", "Base64 to text", "Base64", None, _b64d, ""),
    ("URL encode", "Make text safe for a web address", "Text", None, _urle, ""),
    ("URL decode", "%20 back to text", "Encoded text", None, _urld, ""),
    ("URL inspector", "Split a link into its parts", "Link", None, _urlp, ""),
    ("Clean tracking links", "Remove utm_, fbclid, gclid ... (one link per line)", "Links", None, _clean, ""),
    ("JSON formatter", "Check and pretty-print JSON", "JSON", None, _json, ""),
    ("Time converter", "Unix time <-> date", "Unix time or date (or: now)", None, _ts, "now"),
    ("Text case", "UPPER, lower, Title, snake, kebab, camel", "Text", None, _case, ""),
    ("Sort and de-duplicate lines", "Clean a list", "Lines", None, _lines, ""),
    ("UUID generator", "Random unique IDs", "How many (1-50)", None, _uuid, "5"),
    ("Color converter", "HEX <-> RGB <-> HSL", "Color", None, _color, "#1a73e8"),
    ("Regex tester", "Try a regular expression", "Pattern", "Text to search", _regex, ""),
    ("Text compare", "What differs between two texts", "Text A", "Text B", _diff, ""),
    ("Text statistics", "Characters, words, lines", "Text", None, _stats, ""),
    ("Percent calculator", "Two numbers: x and y", "x y", None, _pct, "15 200"),
    ("Unit converter", "Length, weight, temperature", "Value + unit", None, _units, "5 km"),
]


def _morse(a, b):
    M = {"a":".-","b":"-...","c":"-.-.","d":"-..","e":".","f":"..-.","g":"--.","h":"....","i":"..","j":".---","k":"-.-","l":".-..","m":"--","n":"-.","o":"---","p":".--.","q":"--.-","r":".-.","s":"...","t":"-","u":"..-","v":"...-","w":".--","x":"-..-","y":"-.--","z":"--..","0":"-----","1":".----","2":"..---","3":"...--","4":"....-","5":".....","6":"-....","7":"--...","8":"---..","9":"----."}
    t = (a or "").strip()
    if t and set(t) <= set(".- /"):
        R = {v: k for k, v in M.items()}
        return "".join(" " if w == "/" else R.get(w, "?") for w in t.split(" ") if w != "")
    return " ".join(M.get(c, "?") if c != " " else "/" for c in t.lower())
def _rot(a, b):
    t = a or ""
    out = ["ROT13: " + t.translate(str.maketrans(string.ascii_lowercase + string.ascii_uppercase, string.ascii_lowercase[13:] + string.ascii_lowercase[:13] + string.ascii_uppercase[13:] + string.ascii_uppercase[:13]))]
    for k in (1, 3, 5, 7):
        out.append("Caesar +%d: %s" % (k, "".join(chr((ord(c) - 97 + k) % 26 + 97) if c.islower() else chr((ord(c) - 65 + k) % 26 + 65) if c.isupper() else c for c in t)))
    return "\n".join(out)
def _base(a, b):
    s = (a or "").strip().lower().replace("_", "").replace(" ", "")
    try:
        n = int(s, 16) if s.startswith("0x") else int(s, 2) if s.startswith("0b") else int(s, 8) if s.startswith("0o") else int(s)
    except ValueError:
        return "Type a number: 255, 0xff, 0b1010 or 0o17"
    return "Decimal: %d\nHex:     0x%x\nBinary:  0b%s\nOctal:   0o%o" % (n, n, bin(n)[2:] if n >= 0 else "-" + bin(n)[3:], n)
def _roman(a, b):
    s = (a or "").strip().upper(); V = [(1000,"M"),(900,"CM"),(500,"D"),(400,"CD"),(100,"C"),(90,"XC"),(50,"L"),(40,"XL"),(10,"X"),(9,"IX"),(5,"V"),(4,"IV"),(1,"I")]
    if s.isdigit():
        n = int(s)
        if not 0 < n < 4000: return "Use a number from 1 to 3999."
        r = ""
        for v, k in V:
            while n >= v: r += k; n -= v
        return r
    if s and set(s) <= set("IVXLCDM"):
        D = dict(I=1, V=5, X=10, L=50, C=100, D=500, M=1000); t = 0
        for i, c in enumerate(s): t += -D[c] if i + 1 < len(s) and D[c] < D[s[i + 1]] else D[c]
        return str(t)
    return "Type a number (1-3999) or a Roman numeral."
def _slug(a, b):
    import unicodedata
    t = unicodedata.normalize("NFKD", a or "").encode("ascii", "ignore").decode().lower()
    return re.sub(r"[^a-z0-9]+", "-", t).strip("-")
def _wfreq(a, b):
    ws = re.findall(r"[^\W\d_]{2,}", (a or "").lower()); c = {}
    for w in ws: c[w] = c.get(w, 0) + 1
    return "\n".join("%4d  %s" % (n, w) for w, n in sorted(c.items(), key=lambda kv: (-kv[1], kv[0]))[:40]) or "No words."
def _tidy(a, b):
    t = re.sub(r"[ \t]+", " ", a or ""); t = re.sub(r" ?\n ?", "\n", t); t = re.sub(r"\n{3,}", "\n\n", t)
    return t.strip()
def _datediff(a, b):
    try:
        d1 = datetime.date.fromisoformat((a or "").strip()); d2 = datetime.date.fromisoformat((b or "").strip()) if (b or "").strip() else datetime.date.today()
    except ValueError: return "Type dates as YYYY-MM-DD (second one empty = today)."
    d = (d2 - d1).days; y = abs(d) // 365
    return "%d days  (%d weeks and %d days, about %d years %d months)\nWeekday of first date: %s" % (d, d // 7, d % 7, y, (abs(d) % 365) // 30, d1.strftime("%A"))
def _age(a, b):
    try: d = datetime.date.fromisoformat((a or "").strip())
    except ValueError: return "Type your birth date as YYYY-MM-DD."
    t = datetime.date.today(); y = t.year - d.year - ((t.month, t.day) < (d.month, d.day))
    nxt = datetime.date(t.year, d.month, min(d.day, 28)) if (d.month, d.day) >= (t.month, t.day) else datetime.date(t.year + 1, d.month, min(d.day, 28))
    return "Age: %d years\nDays lived: %d\nNext birthday in %d days (%s)" % (y, (t - d).days, (nxt - t).days, nxt.strftime("%A"))
def _tip(a, b):
    try: n = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", a or "")]; bill, pct = n[0], n[1]; people = int(n[2]) if len(n) > 2 else 1
    except Exception: return "Type: bill percent [people]   e.g.  1200 10 4"
    tip = bill * pct / 100; tot = bill + tip
    return "Tip: %.2f\nTotal: %.2f\nPer person (%d): %.2f" % (tip, tot, people, tot / max(1, people))
def _gst(a, b):
    try: n = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", a or "")]; amt = n[0]; rate = n[1] if len(n) > 1 else 18
    except Exception: return "Type: amount [rate]   e.g.  1000 18"
    g = amt * rate / 100
    inc = amt - amt / (1 + rate / 100)
    return "If %.2f is WITHOUT GST at %g%%:\n  GST %.2f  (CGST %.2f + SGST %.2f)  Total %.2f\n\nIf %.2f already INCLUDES GST:\n  GST part %.2f  Price without GST %.2f" % (amt, rate, g, g / 2, g / 2, amt + g, amt, inc, amt - inc)
def _emi(a, b):
    try: n = [float(x) for x in re.findall(r"\d+(?:\.\d+)?", a or "")]; P, r, y = n[0], n[1], n[2]
    except Exception: return "Type: loan_amount yearly_interest_percent years   e.g.  500000 9.5 5"
    m = int(round(y * 12)); i = r / 1200
    emi = P / m if i == 0 else P * i * (1 + i) ** m / ((1 + i) ** m - 1)
    return "Monthly payment (EMI): %.2f\nTotal paid: %.2f\nTotal interest: %.2f\nMonths: %d" % (emi, emi * m, emi * m - P, m)
def _entity(a, b):
    import html as _h
    t = a or ""; return "Encoded:\n%s\n\nDecoded:\n%s" % (_h.escape(t), _h.unescape(t))
def _csvjson(a, b):
    import csv, io
    try:
        rows = list(csv.DictReader(io.StringIO((a or "").strip()))); return json.dumps(rows, indent=2, ensure_ascii=False) if rows else "Paste CSV with a header row."
    except Exception as e: return "Not valid CSV: %s" % e
def _jsoncsv(a, b):
    import csv, io
    try:
        d = json.loads(a or "[]")
        if isinstance(d, dict): d = [d]
        keys = []
        for r in d:
            for k in r:
                if k not in keys: keys.append(k)
        o = io.StringIO(); w = csv.DictWriter(o, fieldnames=keys); w.writeheader(); [w.writerow({k: (json.dumps(v) if isinstance(v, (dict, list)) else v) for k, v in r.items()}) for r in d]; return o.getvalue()
    except Exception as e: return "Needs a JSON list of objects: %s" % e
def _jwt(a, b):
    try:
        parts = (a or "").strip().split(".")
        dec = lambda x: json.loads(base64.urlsafe_b64decode(x + "=" * (-len(x) % 4)).decode("utf-8", "replace"))
        h, p = dec(parts[0]), dec(parts[1]); o = ["Header:\n" + json.dumps(h, indent=2), "", "Payload:\n" + json.dumps(p, indent=2)]
        for k in ("exp", "iat", "nbf"):
            if isinstance(p.get(k), (int, float)): o.append("%s = %s" % (k, datetime.datetime.fromtimestamp(p[k]).isoformat(" ", "seconds")))
        o.append("\n(The signature is NOT checked - this only reads the contents. Never paste a live token into a site you do not trust; here it stays on your computer.)"); return "\n".join(o)
    except Exception as e: return "Not a JWT: %s" % e
def _pwcheck(a, b):
    p = a or ""
    if not p: return "Type a password to test (it never leaves your computer)."
    pool = (26 if re.search("[a-z]", p) else 0) + (26 if re.search("[A-Z]", p) else 0) + (10 if re.search(r"\d", p) else 0) + (33 if re.search(r"[^\w]", p) else 0) + (1 if "_" in p else 0)
    bits = len(p) * __import__("math").log2(max(2, pool))
    bad = []
    if len(p) < 12: bad.append("shorter than 12 characters")
    if re.search(r"(.)\1{2,}", p): bad.append("repeated characters")
    if re.search(r"(012|123|234|345|456|567|678|789|abc|qwe|asd|zxc)", p.lower()): bad.append("keyboard/number sequence")
    if p.lower() in ("password", "123456", "qwerty", "admin", "letmein", "welcome", "iloveyou", "12345678", "abc123"): bad.append("one of the most common passwords")
    if p.isalpha() or p.isdigit(): bad.append("only one kind of character")
    lab = "very weak" if bits < 28 else "weak" if bits < 40 else "okay" if bits < 60 else "strong" if bits < 80 else "very strong"
    return "Strength: %s (about %d bits)\n%s\n\nA rough guess. For leaked-password checks use Password Checkup (it sends only 5 characters of a hash)." % (lab, bits, ("Problems: " + "; ".join(bad)) if bad else "No obvious patterns found.")
_LOREM = "lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore magna aliqua ut enim ad minim veniam quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur".split()
def _lorem(a, b):
    try: n = max(1, min(20, int((a or "3").strip() or 3)))
    except ValueError: n = 3
    ps = []
    for _ in range(n):
        ss = []
        for _ in range(secrets.choice((3, 4, 5))):
            w = [secrets.choice(_LOREM) for _ in range(secrets.choice(range(8, 16)))]; ss.append(" ".join(w).capitalize() + ".")
        ps.append(" ".join(ss))
    return "\n\n".join(ps)
def _rev(a, b):
    t = a or ""; return "Reversed text:\n%s\n\nReversed word order:\n%s\n\nReversed lines:\n%s" % (t[::-1], " ".join(t.split()[::-1]), "\n".join(t.splitlines()[::-1]))
def _bintext(a, b):
    t = a or ""
    if t.strip() and set(t.strip()) <= set("01 \n"):
        try: return bytes(int(x, 2) for x in t.split()).decode("utf-8", "replace")
        except Exception: pass
    return "Binary: " + " ".join(format(x, "08b") for x in t.encode("utf-8")) + "\nHex:    " + t.encode("utf-8").hex(" ")
def _random(a, b):
    s = (a or "").strip().lower()
    if s.startswith("coin"): return "Heads" if secrets.randbelow(2) else "Tails"
    m = re.match(r"d(\d+)(?:\s*x\s*(\d+))?$", s)
    if m:
        n = int(m.group(2) or 1); d = max(2, int(m.group(1))); r = [secrets.randbelow(d) + 1 for _ in range(min(n, 50))]; return "%s = %d" % (r, sum(r))
    nums = re.findall(r"\d+", s)
    if len(nums) == 2:
        lo, hi = sorted(int(x) for x in nums); return str(lo + secrets.randbelow(hi - lo + 1))
    return "Type:  1 100   (a number between)   or  d6   or  d20 x 3   or  coin"
def _pick(a, b):
    ls = [l.strip() for l in (a or "").splitlines() if l.strip()]
    return ("Chosen: " + secrets.choice(ls) + "\n\n(from %d option%s)" % (len(ls), "" if len(ls) == 1 else "s")) if ls else "Type one option per line."

TEXT_TOOLS += [
    ("Password strength test", "How strong is a password (stays on your computer)", "Password", None, _pwcheck, ""),
    ("JWT decoder", "Read the contents of a login token", "JWT", None, _jwt, ""),
    ("CSV to JSON", "Spreadsheet text to JSON", "CSV (first line = names)", None, _csvjson, ""),
    ("JSON to CSV", "JSON list to CSV", "JSON list", None, _jsoncsv, ""),
    ("HTML entities", "&amp; <-> &", "Text", None, _entity, ""),
    ("Number bases", "Decimal, hex, binary, octal", "Number", None, _base, "255"),
    ("Roman numerals", "Number <-> Roman", "Number or numeral", None, _roman, "2026"),
    ("Binary and hex text", "Text <-> binary / hex", "Text or binary", None, _bintext, ""),
    ("Morse code", "Text <-> Morse", "Text or Morse (. - /)", None, _morse, ""),
    ("ROT13 and Caesar", "Simple letter shifting", "Text", None, _rot, ""),
    ("Slug maker", "Title to url-friendly-slug", "Title", None, _slug, ""),
    ("Word frequency (text)", "Most used words in your text", "Text", None, _wfreq, ""),
    ("Tidy text", "Remove extra spaces and blank lines", "Text", None, _tidy, ""),
    ("Reverse text", "Reverse letters, words or lines", "Text", None, _rev, ""),
    ("Lorem ipsum", "Placeholder paragraphs", "Paragraphs (1-20)", None, _lorem, "3"),
    ("Date difference", "Days between two dates", "From (YYYY-MM-DD)", "To (empty = today)", _datediff, ""),
    ("Age calculator", "Age and next birthday", "Birth date (YYYY-MM-DD)", None, _age, ""),
    ("Tip and bill split", "Tip and share per person", "bill percent [people]", None, _tip, "1200 10 4"),
    ("GST calculator", "Add or remove GST", "amount [rate]", None, _gst, "1000 18"),
    ("Loan EMI calculator", "Monthly payment of a loan", "amount yearly% years", None, _emi, "500000 9.5 5"),
    ("Dice, coin, random number", "d6, d20 x 3, coin, 1 100", "What to roll", None, _random, "d6"),
    ("Decision picker", "Pick one option at random", "One option per line", None, _pick, ""),
]


def _math_solve(a, b):
    s = (a or "").strip()
    if not s:
        return "Enter an expression (e.g. (12*8)+sqrt(144)) or quadratic a,b,c (e.g. quad 1 -5 6)"
    import math as _m
    if s.lower().startswith("quad "):
        nums = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", s)]
        if len(nums) < 3:
            return "Usage: quad a b c (for ax^2 + bx + c = 0)"
        qa, qb, qc = nums[0], nums[1], nums[2]
        if qa == 0:
            return f"x = {-qc / qb:.6g}" if qb else "Not an equation"
        disc = qb * qb - 4 * qa * qc
        if disc > 0:
            r1 = (-qb + _m.sqrt(disc)) / (2 * qa)
            r2 = (-qb - _m.sqrt(disc)) / (2 * qa)
            return f"Discriminant = {disc:g}\nx1 = {r1:.6g}\nx2 = {r2:.6g}"
        if disc == 0:
            return f"Discriminant = 0\nx = {-qb / (2 * qa):.6g}"
        re_p = -qb / (2 * qa); im_p = _m.sqrt(-disc) / (2 * qa)
        return f"Complex roots:\nx1 = {re_p:.6g} + {im_p:.6g}i\nx2 = {re_p:.6g} - {im_p:.6g}i"
    import ast as _ast, operator as _op
    funcs = {"sqrt": _m.sqrt, "sin": _m.sin, "cos": _m.cos, "tan": _m.tan, "log": _m.log10, "ln": _m.log, "abs": abs, "pow": pow, "round": round}
    consts = {"pi": _m.pi, "e": _m.e}
    def _safe_pow(a, b):
        if abs(b) > 1000: raise ValueError("exponent too large")
        return _op.pow(a, b)
    bops = {_ast.Add: _op.add, _ast.Sub: _op.sub, _ast.Mult: _op.mul, _ast.Div: _op.truediv, _ast.FloorDiv: _op.floordiv, _ast.Mod: _op.mod, _ast.Pow: _safe_pow}
    uops = {_ast.UAdd: _op.pos, _ast.USub: _op.neg}
    def _eval_node(node):
        if isinstance(node, _ast.Expression): return _eval_node(node.body)
        if isinstance(node, _ast.Constant) and isinstance(node.value, (int, float)): return node.value
        if isinstance(node, _ast.Name) and node.id in consts: return consts[node.id]
        if isinstance(node, _ast.BinOp) and type(node.op) in bops: return bops[type(node.op)](_eval_node(node.left), _eval_node(node.right))
        if isinstance(node, _ast.UnaryOp) and type(node.op) in uops: return uops[type(node.op)](_eval_node(node.operand))
        if isinstance(node, _ast.Call) and isinstance(node.func, _ast.Name) and node.func.id in funcs and not node.keywords:
            return funcs[node.func.id](*[_eval_node(a) for a in node.args])
        raise ValueError("Unsupported expression")
    expr = s.replace("^", "**")
    try:
        val = _eval_node(_ast.parse(expr, mode="eval"))
        return f"{s} = {val}"
    except Exception as ex:
        return f"Error: {ex}"

def _data_uri(a, b):
    import base64 as _b64
    s = (a or "")
    mime = (b or "text/plain").strip() or "text/plain"
    enc = _b64.b64encode(s.encode("utf-8")).decode("ascii")
    return f"data:{mime};charset=utf-8;base64,{enc}"

TEXT_TOOLS += [
    ("Math solver", "Arithmetic, trig, or quadratic (quad 1 -5 6)", "Expression", None, _math_solve, "quad 1 -5 6"),
    ("Data URI maker", "Convert text/SVG/HTML into a data: URI", "Content", "MIME type (default text/plain)", _data_uri, "<h1>Hello</h1>"),
]

# ───────────────────────── Change Radar: what changed since you last looked at this page ─────────────────────────
def _radar_path():
    try:
        import SPS_BROWSER as _m  # noqa
        base = _m.BASE_DATA_DIR
    except Exception:
        base = os.path.join(os.path.expanduser("~"), ".sps_browser")
    os.makedirs(base, exist_ok=True)
    return os.path.join(base, "change_radar.json")

def _radar_key(url):
    u = urlparse(url); return (u.netloc + u.path).lower().rstrip("/")

def radar_load(path=None):
    try:
        with open(path or _radar_path(), "r", encoding="utf-8") as f: return json.load(f)
    except Exception: return {}

def radar_save(db, path=None):
    items = sorted(db.items(), key=lambda kv: kv[1].get("ts", 0), reverse=True)[:150]
    with open(path or _radar_path(), "w", encoding="utf-8") as f: json.dump(dict(items), f)

def _norm(l):
    return re.sub(r"\d+", "#", l)

def radar_compare(old_text, new_text):
    """New and removed lines. A line that only changed in its digits (a counter, a clock, '5 comments' -> '6 comments') is NOT counted as a change here."""
    a = [l.strip() for l in old_text.splitlines() if l.strip()]; b = [l.strip() for l in new_text.splitlines() if l.strip()]
    sa, sb = set(a), set(b)
    add = [l for l in b if l not in sa]; rem = [l for l in a if l not in sb]
    na = {}
    for l in rem: na[_norm(l)] = na.get(_norm(l), 0) + 1
    real_add = []; numeric = 0
    for l in add:
        k = _norm(l)
        if na.get(k, 0) > 0 and k != l: na[k] -= 1; numeric += 1
        else: real_add.append(l)
    left = {}
    for l in rem: left[_norm(l)] = left.get(_norm(l), 0) + 1
    real_rem = []; used = {}
    for l in rem:
        k = _norm(l)
        matched = sum(1 for x in add if _norm(x) == k)
        if matched and used.get(k, 0) < matched and k != l: used[k] = used.get(k, 0) + 1
        else: real_rem.append(l)
    return real_add, real_rem, numeric

def radar_report(old, new_text):
    add, rem, numeric = radar_compare(old["text"], new_text)
    when = datetime.datetime.fromtimestamp(old["ts"]).strftime("%Y-%m-%d %H:%M")
    extra = "\n(%d line(s) changed only in numbers, e.g. counters or times - not listed.)" % numeric if numeric else ""
    if not add and not rem:
        return "No real change since you remembered this page on %s.%s" % (when, extra)
    o = ["Changes since %s:  +%d new line(s), -%d removed line(s)\n" % (when, len(add), len(rem))]
    o += ["NEW:"] + ["  + " + l[:200] for l in add[:60]] + (["  ... %d more" % (len(add) - 60)] if len(add) > 60 else [])
    o += ["", "REMOVED:"] + ["  - " + l[:200] for l in rem[:60]] + (["  ... %d more" % (len(rem) - 60)] if len(rem) > 60 else [])
    return "\n".join(o) + extra

# ───────────────────────── X-Ray report ─────────────────────────
def xray_report(d):
    score = 100; notes = []
    if not d.get("https"): score -= 30; notes.append("Page is not encrypted (http).")
    t = len(d.get("trackers", [])); score -= min(40, t * 8)
    th = len(d.get("third", [])); score -= min(20, th)
    if d.get("hidden_iframes"): score -= 8; notes.append("%d hidden frame(s): invisible boxes that load other sites." % d["hidden_iframes"])
    if d.get("cross_forms"): score -= 10; notes.append("%d form(s) send what you type to ANOTHER site." % len(d["cross_forms"]))
    if d.get("fingerprint_hints"): score -= min(10, 3 * len(d["fingerprint_hints"])); notes.append("Inline scripts mention: %s (possible fingerprinting)." % ", ".join(d["fingerprint_hints"]))
    if d.get("pixels"): score -= min(10, d["pixels"] * 2); notes.append("%d 1x1 tracking pixel(s)." % d["pixels"])
    score = max(0, score)
    label = "Clean" if score >= 85 else "Okay" if score >= 65 else "Busy" if score >= 40 else "Heavy tracking"
    hosts = d.get("hosts", {}); top = sorted(((k, v) for k, v in hosts.items() if k in d.get("third", [])), key=lambda kv: -kv[1])[:15]
    o = ["Page X-Ray for %s" % d.get("host"), "Privacy score: %d / 100  (%s)" % (score, label), "",
         "Requests made by this page: %d   Scripts: %d (%d from other sites)" % (d.get("requests", 0), d.get("scripts", 0), d.get("ext_scripts", 0)),
         "Other sites it talks to: %d    Known trackers among them: %d" % (th, t),
         "Frames: %d (hidden: %d)   Cookies readable by scripts: %d   Local storage entries: %d" % (d.get("iframes", 0), d.get("hidden_iframes", 0), d.get("cookies_visible", 0), d.get("local_storage", 0)),
         "Password fields on page: %d" % d.get("pw_fields", 0), ""]
    if notes: o += ["Warnings:"] + ["  ! " + n for n in notes] + [""]
    if d.get("trackers"): o += ["Known trackers:"] + ["  x " + k for k in d["trackers"]] + [""]
    if top: o += ["Other sites (requests):"] + ["  %-40s %d" % kv for kv in top]
    o += ["", "Note: this counts what the page loaded so far, as seen from inside the page. It runs on your computer; nothing is sent anywhere."]
    return "\n".join(o)

# ───────────────────────── windows ─────────────────────────
