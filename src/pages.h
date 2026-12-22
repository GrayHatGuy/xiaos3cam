#pragma once

#define PAGE_HEAD(title) \
  "<!DOCTYPE html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>" title "</title><style>" \
  ":root{color-scheme:light dark;--bg:#f5f6f7;--card:#fff;--line:#c9ced4;--dim:#5b6570;--act:#0b6bcb}" \
  "@media(prefers-color-scheme:dark){:root{--bg:#14171a;--card:#1e2327;--line:#3c444c;--dim:#a0abb6;--act:#5aa9ff}}" \
  "*{box-sizing:border-box}body{margin:0 auto;padding:16px;max-width:680px;font:16px/1.45 system-ui,sans-serif;background:var(--bg)}" \
  "h1{font-size:22px;margin:0}h2{font-size:16px;margin:0 0 4px}header{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:12px}" \
  "a{color:var(--act)}section{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:14px;margin-bottom:12px}" \
  "label{display:block;margin-top:10px}label.c{display:flex;gap:8px;align-items:center}.d{color:var(--dim);font-size:14px;margin:4px 0 0}" \
  "input:not([type=checkbox]),select{width:100%;padding:9px;font:inherit;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:inherit;margin-top:3px}" \
  "button{font:inherit;padding:9px 16px;border:1px solid var(--act);border-radius:6px;background:none;color:var(--act);cursor:pointer}" \
  "button.p{background:var(--act);color:var(--bg)}.r{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}" \
  "img{display:block;width:100%;background:#000;border-radius:6px;min-height:160px}" \
  "table{width:100%;border-collapse:collapse;font-size:14px}td{padding:4px 0;border-top:1px solid var(--line)}td+td{text-align:right}</style>"

static const char INDEX_HTML[] = PAGE_HEAD("xiaos3cam") R"HTML(
<header><h1>xiaos3cam</h1><a href="/config">Settings</a></header>
<section><img id=v alt="Camera picture">
<div class=r><button id=b class=p>Stop</button><button id=s>Save snapshot</button></div>
<p class=d id=m></p></section>
<section><h2>Status</h2><table id=t></table></section>
<script>
const $=i=>document.getElementById(i),v=$('v');let on=false;
function play(x){on=x;v.src=x?'/stream?'+Date.now():'/capture?'+Date.now();$('b').textContent=x?'Stop':'Start live view'}
$('b').onclick=()=>play(!on);
$('s').onclick=()=>{const a=document.createElement('a');a.href='/capture';a.download='capture.jpg';a.click()};
v.onerror=()=>{$('m').textContent='No picture from the camera. Up to 3 devices can watch at once.'};
v.onload=()=>{$('m').textContent=''};
// Stop streaming in a hidden tab so the camera can power down.
let was=false;document.onvisibilitychange=()=>{if(document.hidden){was=on;on=false;v.removeAttribute('src')}else play(was)};
async function st(){if(document.hidden)return;try{const j=await(await fetch('/status')).json(),h=Math.floor(j.uptime_s/3600),q=Math.floor(j.uptime_s/60)%60;
const r=[['Address',j.ip||'not connected'],['Wi-Fi',j.ssid+' ('+j.rssi+' dBm)'],['Camera',j.camera+(j.camera_on?', on':', off')],['Picture',j.resolution+', '+(j.frame_bytes/1024).toFixed(1)+' KB'+(j.dongle_ok?'':', too large for BambuHelper')],
['Live view',j.stream_fps+' fps, '+j.streams+' watching'],['Power mode',j.power_mode+', '+j.cpu_mhz+' MHz'],['Up',h+' h '+q+' min, last reset: '+j.reset]];
if(j.battery_v)r.push(['Battery',j.battery_v.toFixed(2)+' V']);
$('t').replaceChildren(...r.map(x=>{const e=document.createElement('tr');x.forEach(y=>e.insertCell().textContent=y);return e}))}catch(e){}}
play(true);st();setInterval(st,5000);
</script></html>)HTML";

static const char CONFIG_HTML[] = PAGE_HEAD("xiaos3cam settings") R"HTML(
<header><h1>Settings</h1><a href="/">Camera</a></header>
<form id=f>
<section><h2>Wi-Fi</h2>
<label>Networks found<select id=n><option value="">Scanning...</option></select></label>
<label>Network name<input name=ssid maxlength=32 required autocapitalize=off autocorrect=off></label>
<label>Password<input name=pass type=password maxlength=64 autocomplete=off></label>
<p class=d id=ph>Leave empty for an open network. 2.4 GHz networks only.</p>
<div class=r><button type=button id=sc>Scan again</button></div></section>
<section><h2>Address</h2>
<p class=d>BambuHelper needs an address that never changes. Set one here outside your router's DHCP range, or leave this empty and reserve one in the router.</p>
<label>Fixed IP address<input name=ip maxlength=15 inputmode=decimal placeholder="Empty = automatic (DHCP)"></label>
<label>Gateway<input name=gateway maxlength=15 inputmode=decimal></label>
<label>Subnet mask<input name=mask maxlength=15 inputmode=decimal></label></section>
<section><h2>Camera</h2>
<label>Resolution at startup<select name=res></select></label>
<p class=d>BambuHelper works best with 320x240. It refuses pictures over 40 KB.</p>
<label>JPEG quality number, 10 (best) to 40 (smallest)<input name=quality type=number min=10 max=40 required></label>
<label>Live view frame rate limit<input name=fps type=number min=1 max=25 required></label>
<label class=c><input type=checkbox name=vflip>Flip vertically</label>
<label class=c><input type=checkbox name=hmirror>Mirror horizontally</label></section>
<section><h2>Power</h2>
<label>Mode<select name=power><option value=0>Normal</option><option value=1>Battery saver</option></select></label>
<p class=d>Battery saver slows the processor, shortens Wi-Fi range and limits live view to 5 fps.</p>
<div id=bt><label class=c><input type=checkbox name=battery>Measure battery on D0</label>
<p class=d>Only with the voltage divider fitted (see README). Sleeps below 3.3 V.</p></div></section>
<button class=p>Save</button><p id=m role=status></p></form>
<script>
const $=i=>document.getElementById(i),f=$('f'),e=f.elements;let c={};
async function scan(){$('n').replaceChildren(new Option('Scanning...',''));for(let i=0;i<15;i++){let j;try{j=await(await fetch('/api/scan')).json()}catch(x){}
if(j&&!j.scanning){const b={};j.networks.forEach(w=>{if(w.ssid&&(!b[w.ssid]||b[w.ssid].rssi<w.rssi))b[w.ssid]=w});
const l=Object.values(b).sort((x,y)=>y.rssi-x.rssi);
$('n').replaceChildren(new Option(l.length?'Choose a network':'None found, type the name below',''),...l.map(w=>new Option(w.ssid+' ('+w.rssi+' dBm'+(w.open?', open':'')+')',w.ssid)));return}
await new Promise(r=>setTimeout(r,1000))}$('n').replaceChildren(new Option('Scan failed, type the name below',''))}
$('n').onchange=()=>{if($('n').value){e.ssid.value=$('n').value;e.pass.focus()}};
$('sc').onclick=scan;
(async()=>{c=await(await fetch('/api/config')).json();c.resolutions.forEach((r,i)=>e.res.add(new Option(r,i)));
for(const k of['ssid','ip','res','quality','fps','power'])e[k].value=c[k];
e.gateway.value=c.gateway||c.cur_gateway;e.mask.value=c.mask||'255.255.255.0';
if(c.cur_ip&&!c.ip)e.ip.placeholder='Empty = automatic (now '+c.cur_ip+')';
for(const k of['vflip','hmirror','battery'])e[k].checked=c[k];
if(!c.battery_ok)$('bt').hidden=true;
if(c.has_pass)$('ph').textContent='Leave empty to keep the saved password. 2.4 GHz networks only.';scan()})();
f.onsubmit=async x=>{x.preventDefault();const p=new URLSearchParams();
for(const k of['ssid','pass','res','quality','fps','power'])p.set(k,e[k].value);
for(const k of['ip','gateway','mask'])p.set(k,e[k].value.trim());
for(const k of['vflip','hmirror','battery'])p.set(k,e[k].checked?1:0);
$('m').textContent='Saving...';try{const r=await fetch('/api/config',{method:'POST',headers:{'X-Config':'1'},body:p});
if(!r.ok){$('m').textContent=await r.text();return}
const j=await r.json(),a=e.ip.value.trim()||'xiaos3cam.local';
$('m').textContent=j.restart?'Saved. The camera is restarting. Rejoin your own Wi-Fi, then open http://'+a+'/ . If it cannot connect, the setup network comes back after about 30 seconds.':'Saved.'}
catch(y){$('m').textContent='No reply from the camera. Reload and check the settings.'}};
</script></html>)HTML";
