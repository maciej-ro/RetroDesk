// RetroDesk – the web panel page (served at "/"). Plain HTML + JavaScript, no external files,
// so it also works on a network without internet.
#pragma once

static const char WEBPANEL_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>RetroDesk – Wi-Fi Transfer</title>
<style>
:root{--face:#c6c6c6;--hi:#fff;--lo:#7b7b7b;--dk:#000;--sel:#10207a}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;background:#1f7a7a;font:15px/1.4 "Segoe UI",Tahoma,Verdana,sans-serif;color:#000;padding:24px 12px}
.win{max-width:860px;margin:0 auto;background:var(--face);border:2px solid;border-color:var(--hi) var(--dk) var(--dk) var(--hi);box-shadow:inset -1px -1px var(--lo),inset 1px 1px #e8e8e8}
.title{background:linear-gradient(90deg,#10207a,#2f6fdb);color:#fff;font-weight:700;padding:6px 10px;display:flex;justify-content:space-between;align-items:center}
.body{padding:12px}
button,.btn{font:inherit;background:var(--face);border:2px solid;border-color:var(--hi) var(--dk) var(--dk) var(--hi);box-shadow:inset -1px -1px var(--lo);padding:5px 12px;cursor:pointer;color:#000}
button:active,.btn:active{border-color:var(--dk) var(--hi) var(--hi) var(--dk);box-shadow:inset 1px 1px var(--lo)}
button:disabled{color:var(--lo);cursor:default}
button:focus-visible,input:focus-visible,a:focus-visible{outline:2px dotted #000;outline-offset:2px}
.tabs{display:flex;gap:4px;margin-bottom:-2px}
.tab[aria-selected=true]{background:#e0e0e0;font-weight:700}
.panel{border:2px solid;border-color:var(--hi) var(--dk) var(--dk) var(--hi);padding:12px;background:#e0e0e0}
.field{background:#fff;border:2px solid;border-color:var(--lo) var(--hi) var(--hi) var(--lo)}
.bar{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-bottom:10px}
.path{flex:1;min-width:180px;padding:5px 8px;font-family:Consolas,monospace;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
table{width:100%;border-collapse:collapse}
td{padding:6px 8px;border-bottom:1px solid #eee;vertical-align:middle}
tr:hover td{background:#eef2ff}
td.n{width:100%;word-break:break-all}
td.s{white-space:nowrap;color:#555;text-align:right;font-variant-numeric:tabular-nums}
td.a{white-space:nowrap}
td.a button{padding:2px 8px;font-size:13px}
a.dir{color:#10207a;font-weight:600;text-decoration:none}
a.dir:hover{text-decoration:underline}
.list{max-height:55vh;overflow:auto}
.drop{margin-top:10px;padding:18px;text-align:center;border:2px dashed var(--lo);color:#444}
.drop.over{background:#dfe8ff;border-color:var(--sel)}
.prog{height:16px;margin-top:6px}
.prog i{display:block;height:100%;width:0;background:var(--sel)}
.muted{color:#555;font-size:13px}
.err{color:#a00}
#gate{max-width:360px;margin:10vh auto}
#gate input{font:28px Consolas,monospace;letter-spacing:6px;width:100%;padding:6px;text-align:center}
.queue div{font-size:13px;margin-top:6px}
@media (max-width:560px){td.s{display:none}}
</style></head><body>
<div class="win" id="gate"><div class="title">RetroDesk</div><div class="body">
<p>Enter the code shown in <b>Wi-Fi Transfer</b> on the device.</p>
<form id="gf"><input id="gc" inputmode="numeric" maxlength="6" autocomplete="off" aria-label="Code"><p id="ge" class="err" role="alert"></p>
<button type="submit">Connect</button></form></div></div>

<div class="win" id="main" hidden><div class="title"><span>RetroDesk – Wi-Fi Transfer</span><span id="ver" class="muted" style="color:#dde"></span></div>
<div class="body">
<div class="tabs" role="tablist"><button class="tab" role="tab" id="t1" aria-selected="true">Files</button><button class="tab" role="tab" id="t2" aria-selected="false">Firmware update</button></div>
<div class="panel" id="p1">
 <div class="bar"><button id="up" title="Up one folder">Up</button><div class="path field" id="path"></div><button id="mk">New folder</button><label class="btn" for="fi">Upload files</label><input type="file" id="fi" multiple hidden></div>
 <div class="list field"><table><tbody id="rows"></tbody></table></div>
 <div class="drop" id="drop">Drop files here to copy them into this folder</div>
 <div class="queue" id="queue"></div>
 <p class="muted" id="free"></p>
</div>
<div class="panel" id="p2" hidden>
 <p>Installed: <b id="cur"></b> on <b id="board"></b></p>
 <p>Pick the firmware file for this board – <code id="fname">RetroDesk.bin</code> from the <code>release</code> folder of the project. The device checks the file, installs it and restarts; your settings and files stay.</p>
 <div class="bar"><input type="file" id="fw" accept=".bin"><button id="go" disabled>Install</button></div>
 <div class="prog field" hidden id="fwp"><i></i></div>
 <p id="fwm" role="status"></p>
 <p class="muted" id="nota"></p>
</div>
</div></div>
<script>
let code=sessionStorage.getItem('rdcode')||'',cwd='/',info={};
const $=id=>document.getElementById(id);
const esc=s=>s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const size=b=>b<1024?b+' B':b<1048576?(b/1024).toFixed(1)+' KB':b<1073741824?(b/1048576).toFixed(1)+' MB':(b/1073741824).toFixed(2)+' GB';
const q=(p,o={})=>{const u=new URLSearchParams(Object.assign({code},o));return p+'?'+u};
async function api(p,o,method='GET'){const r=await fetch(q(p,o),{method});if(r.status==403){logout();throw new Error('code');}
 const t=await r.text();if(!r.ok)throw new Error(t||r.statusText);try{return JSON.parse(t)}catch(e){return t}}
function logout(){sessionStorage.removeItem('rdcode');$('main').hidden=true;$('gate').hidden=false;$('ge').textContent='The code is wrong or has changed.';}
$('gf').onsubmit=async e=>{e.preventDefault();code=$('gc').value.trim();try{await start()}catch(x){}};
async function start(){info=await api('/api/info');sessionStorage.setItem('rdcode',code);$('gate').hidden=true;$('main').hidden=false;
 $('ver').textContent='RetroDesk '+info.version;$('cur').textContent='RetroDesk '+info.version;$('board').textContent=info.board;$('fname').textContent=info.firmware;
 $('nota').textContent=info.ota?'':'This device was installed without room for updates: install the new version once with the USB cable (web installer), after that updates work here.';
 $('go').disabled=true;load('/')}
async function load(p){const d=await api('/api/list',{path:p});cwd=d.path;$('path').textContent='SD card'+(cwd=='/'?'':cwd);$('up').disabled=cwd=='/';
 let h='';for(const e of d.entries){const full=(cwd=='/'?'':cwd)+'/'+e.n;const n=esc(e.n);
  h+='<tr><td class="n">'+(e.d?'<a href="#" class="dir" data-p="'+esc(full)+'">&#128193; '+n+'</a>':'<a href="'+esc(q('/api/dl',{path:full}))+'" download="'+n+'">'+n+'</a>')+'</td><td class="s">'+(e.d?'':size(e.s))+'</td>'+
  '<td class="a"><button data-r="'+esc(full)+'">Rename</button> <button data-x="'+esc(full)+'">Delete</button></td></tr>';}
 $('rows').innerHTML=h||'<tr><td class="muted">This folder is empty.</td></tr>';
 $('free').textContent=d.total?size(d.free)+' free of '+size(d.total):''}
$('rows').onclick=async e=>{const t=e.target;
 if(t.dataset.p){e.preventDefault();load(t.dataset.p)}
 else if(t.dataset.x){const n=t.dataset.x;if(confirm('Delete '+n+'?')){await api('/api/delete',{path:n},'POST');load(cwd)}}
 else if(t.dataset.r){const o=t.dataset.r,nn=prompt('New name',o.split('/').pop());if(nn&&!nn.includes('/')){await api('/api/rename',{path:o,to:nn},'POST');load(cwd)}}};
$('up').onclick=()=>load(cwd.replace(/\/[^/]*$/,'')||'/');
$('mk').onclick=async()=>{const n=prompt('Folder name');if(n&&!n.includes('/')){await api('/api/mkdir',{path:(cwd=='/'?'':cwd)+'/'+n},'POST');load(cwd)}};
function send(url,file,onp){return new Promise((ok,bad)=>{const x=new XMLHttpRequest(),f=new FormData();f.append('file',file,file.name);
 x.upload.onprogress=e=>e.lengthComputable&&onp(e.loaded/e.total);x.onload=()=>x.status==200?ok(x.responseText):bad(new Error(x.responseText||x.status));
 x.onerror=()=>bad(new Error('connection lost'));x.open('POST',url);x.send(f)})}
async function upload(files){for(const f of files){const row=document.createElement('div');row.innerHTML=esc(f.name)+' <span class="muted">'+size(f.size)+'</span><div class="prog field"><i></i></div>';
 $('queue').appendChild(row);const bar=row.querySelector('i');
 try{await send(q('/api/upload',{path:cwd}),f,p=>bar.style.width=(p*100)+'%');bar.style.width='100%';setTimeout(()=>row.remove(),1500)}
 catch(x){row.innerHTML='<span class="err">'+esc(f.name)+': '+esc(x.message)+'</span>'}}load(cwd)}
$('fi').onchange=e=>{upload([...e.target.files]);e.target.value=''};
const dz=$('drop');['dragenter','dragover'].forEach(k=>dz.addEventListener(k,e=>{e.preventDefault();dz.classList.add('over')}));
['dragleave','drop'].forEach(k=>dz.addEventListener(k,e=>{e.preventDefault();dz.classList.remove('over')}));
dz.addEventListener('drop',e=>upload([...e.dataTransfer.files]));
function tab(n){[1,2].forEach(i=>{$('t'+i).setAttribute('aria-selected',i==n);$('p'+i).hidden=i!=n})}
$('t1').onclick=()=>tab(1);$('t2').onclick=()=>tab(2);
$('fw').onchange=()=>{$('go').disabled=!$('fw').files.length||!info.ota};
$('go').onclick=async()=>{const f=$('fw').files[0];if(!f)return;$('go').disabled=true;$('fwp').hidden=false;const bar=$('fwp').querySelector('i');
 $('fwm').textContent='Sending '+f.name+'…';
 try{await send(q('/api/firmware'),f,p=>{bar.style.width=(p*100)+'%';if(p>=1)$('fwm').textContent='Checking and installing…'});
  $('fwm').textContent='Installed. The device restarts now. To connect again, open Wi-Fi Transfer on the device (it shows a new code).';}
 catch(x){$('fwm').innerHTML='<span class="err">Not installed: '+esc(x.message)+'</span>';$('go').disabled=false}};
if(code)start().catch(()=>{});
</script></body></html>)HTML";
