// The door's own web page (opened on a phone at http://peeker.local/ or peeker-xl.local/). One static page,
// sent from flash as it is; a little script fills it from /info (and /acts) once a minute, so the door never
// builds the page in memory. Night-sky background, the brass porthole ring and the red door from the printed door.
// The setup page (Wi-Fi) shares the same look through PAGE_HEAD.
#pragma once

#define PAGE_CSS \
  ":root{--sky:#141c34;--deep:#0e1428;--brass:#e3b21c;--red:#b01712;--snow:#f1ede3;--dim:#97a0bb;--wood:#3d2b22}" \
  "*{box-sizing:border-box}html{background:var(--sky)}body{margin:0 auto;max-width:440px;padding:26px 20px 40px;color:var(--snow);" \
  "font:16px/1.5 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}" \
  "h1,h2,.say{font-family:'Iowan Old Style','Palatino Linotype',Palatino,Georgia,serif;font-weight:400}" \
  "h2{font-size:21px;margin:34px 0 12px;color:var(--brass)}p{margin:0 0 10px}a{color:var(--brass)}" \
  "button,.btn{font:inherit;border:0;border-radius:999px;padding:11px 16px;cursor:pointer;color:var(--snow);background:var(--wood);text-decoration:none;display:inline-block}" \
  "button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid var(--brass);outline-offset:2px}" \
  ".go{background:var(--red);width:100%;font-size:18px;padding:15px;box-shadow:0 4px 0 #6d0d0a}.go:active{transform:translateY(3px);box-shadow:0 1px 0 #6d0d0a}" \
  "input,select{font:inherit;width:100%;padding:11px 12px;margin:4px 0 14px;border-radius:10px;border:1px solid #33406a;background:var(--deep);color:var(--snow)}" \
  "label{color:var(--dim);font-size:14px}.dim{color:var(--dim);font-size:14px}" \
  ".dots{display:flex;flex-wrap:wrap;gap:12px;margin:8px 0 18px}.dots button{width:42px;height:42px;padding:0;border-radius:50%;" \
  "border:2px solid #0006;box-shadow:inset 0 -6px 0 #0003}.dots button[aria-pressed=true]{box-shadow:inset 0 -6px 0 #0003,0 0 0 3px var(--sky),0 0 0 6px var(--brass)}" \
  ".pick{color:var(--snow)}"

// the coloured dots for his clothes and his cat, shared by his page and the set-up page. dots(id, choices, chosen,
// onpick): choices are [name, "#rrggbb"] pairs from /look; the label just before the dots says which is chosen.
#define LOOK_JS \
  "function dots(id,L,cur,pick){const d=document.getElementById(id);d.innerHTML='';L.forEach(([n,c],i)=>{const b=document.createElement('button');" \
  "b.type='button';b.style.background=c;b.title=n;b.setAttribute('aria-label',n);b.setAttribute('aria-pressed',i==cur);" \
  "b.onclick=()=>{[...d.children].forEach((x,j)=>x.setAttribute('aria-pressed',j==i));const s=document.getElementById(id+'_n');if(s)s.textContent=n;pick(i,n)};d.append(b)});" \
  "const s=document.getElementById(id+'_n');if(s&&L[cur])s.textContent=L[cur][0]}" \
  "const clean=v=>v.replace(/[ØøÆæßŁłĐđ]/g,c=>({Ø:'O',ø:'o',Æ:'AE',æ:'ae',ß:'ss',Ł:'L',ł:'l',Đ:'D',đ:'d'})[c]).normalize('NFD').replace(/[\\u0300-\\u036f]/g,'').replace(/[^ -~]|[\"\\\\]/g,'').trim().slice(0,12);"   /* Zoë -> Zoe: the screen has plain letters */

static const char PAGE_HEAD[] PROGMEM = "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>Peeker</title><style>" PAGE_CSS "h1{font-size:30px;margin:0 0 18px}</style><h1>Peeker</h1>";

static const char PAGE_STATUS[] PROGMEM = R"HTML(<!doctype html><html lang=en><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Peeker</title><style>)HTML" PAGE_CSS R"HTML(
.port{width:230px;height:230px;margin:6px auto 22px;border-radius:50%;border:12px solid var(--brass);
 box-shadow:0 0 0 4px #8a6a10 inset,0 0 0 3px #6b520d,0 18px 40px #0008;background:radial-gradient(circle at 50% 38%,#2a3a6b,var(--deep) 70%);
 display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;padding:26px;position:relative;overflow:hidden}
.port .say{font-size:25px;line-height:1.2}.port .when{color:var(--dim);font-size:14px;margin-top:10px}
.port:after{content:"";position:absolute;inset:-30%;background:linear-gradient(120deg,transparent 42%,#ffffff14 47%,transparent 52%);pointer-events:none}
.night .port{background:radial-gradient(circle at 70% 30%,#e8e2c8 0 9%,transparent 10%),radial-gradient(circle at 50% 40%,#1b2547,var(--deep) 72%)}
.acts{display:flex;flex-wrap:wrap;gap:8px}.acts button{padding:9px 13px;font-size:15px}.acts button.now{background:var(--brass);color:var(--deep)}
.acts button.pack{border:1px solid var(--brass)}
.stats{display:grid;grid-template-columns:1fr 1fr;gap:18px 14px;margin-top:14px}.stats b{display:block;font-size:22px;font-weight:600}.stats span{color:var(--dim);font-size:13px}
canvas{width:100%;height:110px;display:block;border-bottom:1px solid #33406a}
.row{display:flex;gap:10px}.row>div{flex:1}.links{display:flex;gap:10px;flex-wrap:wrap}
#note{min-height:22px;color:var(--brass);font-size:14px;text-align:center;margin-top:8px}
.fr{display:flex;gap:12px;align-items:center;padding:10px 0;border-bottom:1px solid #26304f}.fr i{flex:0 0 26px;height:26px;border-radius:50%;border:2px solid #0006;box-shadow:inset 0 -4px 0 #0003}
.fr b{font-weight:600}.fr .dim{display:block}.fr.near i{box-shadow:inset 0 -4px 0 #0003,0 0 0 3px var(--sky),0 0 0 5px var(--brass)}.fr.gone{opacity:.5}
.sw{display:flex;align-items:center;justify-content:space-between;gap:12px;margin:4px 0 8px}.sw button[aria-pressed=true]{background:var(--brass);color:var(--deep)}
@media (prefers-reduced-motion:no-preference){.port .say{transition:opacity .4s}}
</style>
<body>
<div class=port aria-live=polite><div class=say id=say>Looking in…</div><div class=when id=when></div></div>
<button class=go id=peek>Call him to the door</button>
<div id=note></div>

<h2>Things he can do</h2>
<p class=dim>He starts the one you pick as soon as he has finished what he is doing.</p>
<div class=acts id=acts></div>

<h2>Make him yours</h2>
<label for=name>His name</label>
<div class=row><div><input id=name maxlength=12 autocomplete=off placeholder="Peeker"></div><div style="flex:0 0 auto"><button id=savename style="margin-top:4px">Save name</button></div></div>
<label>His clothes: <span class=pick id=outfits_n></span></label><div class=dots id=outfits></div>
<label>His cat: <span class=pick id=cats_n></span></label><div class=dots id=cats></div>
<p class=dim>He changes on the screen straight away. His name shows when the door starts.</p>

<h2>Friends nearby</h2>
<div class=sw><span>Let him meet elves from other Peekers</span><button id=fr_on aria-pressed=true>On</button></div>
<div class=sw><span>Let him visit friends, and have them over</span><button id=vi_on aria-pressed=true>On</button></div>
<div id=friends aria-live=polite></div>
<p class=dim id=fr_note>When this is on, his name, his colours and the size of his door go out by radio to Peekers nearby (a few rooms away, through walls) and to Peekers on your Wi-Fi. Pick an elf name, not a person's. With visits on, which elf is visiting which also goes out by radio.</p>

<h2>How he is running</h2>
<canvas id=fps width=800 height=220 aria-label="Frames per second, the last hour"></canvas>
<p class=dim id=fpsnote>Frames per second, one point a minute for the last hour. The page looks again every minute.</p>
<div class=stats>
 <div><b id=s_fps>…</b><span>frames per second</span></div>
 <div><b id=s_draw>…</b><span id=s_drawn>per frame</span></div>
 <div><b id=s_heap>…</b><span id=s_heapn>free memory</span></div>
 <div><b id=s_temp>…</b><span>chip temperature</span></div>
 <div><b id=s_rssi>…</b><span>Wi-Fi signal</span></div>
 <div><b id=s_up>…</b><span>running for</span></div>
 <div><b id=s_flash>…</b><span id=s_flashn>firmware</span></div>
 <div><b id=s_packs>…</b><span>packs loaded</span></div>
</div>

<h2>His day</h2>
<form id=day class=row><div><label for=bed>Bedtime</label><input id=bed name=bed type=time></div>
<div><label for=wake>Gets up at</label><input id=wake name=wake type=time></div></form>
<button id=saveday>Save his times</button>
<p class=dim>At bedtime he says good night at the door first.</p>

<h2>The door</h2>
<div class=links><button id=turn>Turn the picture</button><a class=btn href=setup>Change Wi-Fi</a><button id=again>Start set-up again</button></div>
<p class=dim id=about style="margin-top:14px"></p>
<script>)HTML" LOOK_JS R"HTML(
const $=id=>document.getElementById(id),SAY=["He's checking the calendar","He's having hot chocolate","He's watching TV","He's cooking","He's dancing by the tree",
"He's waving at you","He's looking out of the window","He's playing ball","He's pushing his toy car","He's bouncing on the sofa","He's running about",
"He's going to bed","He's hiding","He's counting to ten","He's reading by the fire","He's drawing a picture"];
let acts=[],hist=[],cur=-1,me='',VIS='idle',VON=1,OFFP=0;
const note=t=>{$('note').textContent=t;clearTimeout(note.t);note.t=setTimeout(()=>$('note').textContent='',4000)};
const hit=(u,t)=>fetch(u,{redirect:'manual'}).then(()=>{note(t);setTimeout(load,600)}).catch(()=>note("The door didn't answer. Is it on?"));
const dur=s=>s<3600?Math.round(s/60)+' min':s<86400?(s/3600).toFixed(1)+' h':(s/86400).toFixed(1)+' days';
const hm=m=>String(m/60|0).padStart(2,'0')+':'+String(m%60).padStart(2,'0');
function draw(){const c=$('fps'),g=c.getContext('2d'),W=c.width,H=c.height,top=60;g.clearRect(0,0,W,H);
 const PW=W-56;g.strokeStyle='#26304f';g.lineWidth=2;g.fillStyle='#97a0bb';g.font='22px system-ui';g.textAlign='right';
 [20,40,60].forEach(v=>{const y=H-v/top*H+(v==60?2:0);g.beginPath();g.moveTo(0,y);g.lineTo(PW,y);g.stroke();g.fillText(v,W-4,y+(v==60?20:8))});
 if(hist.length>=2){const pt=i=>[PW-(hist.length-1-i)*PW/59,H-Math.min(hist[i],top)/top*H];
  g.beginPath();hist.forEach((v,i)=>{const[x,y]=pt(i);i?g.lineTo(x,y):g.moveTo(x,y)});
  const gr=g.createLinearGradient(0,0,0,H);gr.addColorStop(0,'#e3b21c55');gr.addColorStop(1,'#e3b21c00');
  g.lineTo(PW,H);g.lineTo(pt(0)[0],H);g.closePath();g.fillStyle=gr;g.fill();
  g.beginPath();hist.forEach((v,i)=>{const[x,y]=pt(i);i?g.lineTo(x,y):g.moveTo(x,y)});g.strokeStyle='#e3b21c';g.lineWidth=4;g.lineJoin='round';g.stroke()}
 g.textAlign='left';
 if(hist.length<2){g.fillStyle='#97a0bb';g.font='26px system-ui';g.fillText('The graph fills in over the first hour after the door starts',16,H/2)}}
function load(){fetch('info').then(r=>r.json()).then(d=>{
 const asleep=d.asleep,door=d.view==1;document.body.classList.toggle('night',!!asleep);
 me=d.name||'';document.title=me?me+"'s door":'Peeker';
 VIS=d.visit||'idle';VON=d.visits;OFFP=d.fr_off_pending;const w=d.visit_with||'a friend',he=me||'He';
 $('vi_on').setAttribute('aria-pressed',!!VON);$('vi_on').textContent=VON?'On':'Off';
 const vs={leaving:he+' is off to see '+w,away:he+' is visiting '+w,coming_home:he+' is on his way home',expecting:he+' is expecting '+w,guest:w+' is visiting '+(me||'him'),seeing_off:w+' is going home'}[VIS];
 $('say').textContent=vs?vs:(door?"He's at the door":asleep?"He's asleep":d.act==255?"He's just getting up":d.act<SAY.length?SAY[d.act]:(acts[d.act]?"He's doing: "+acts[d.act]:"He's busy")).replace(/^He's/,me?me+"'s":"He's");
 $('peek').disabled=!!vs;clearTimeout(load.t);if(vs)load.t=setTimeout(load,5000);
 $('when').textContent=(d.days>=0?(d.days==0?"It's Christmas!":d.days+(d.days==1?' sleep':' sleeps')+' to Christmas'):'Waiting for the time')+(d.minute>=0?', '+hm(d.minute):'');
 hist=d.fps_hist||[];draw();
 $('s_fps').textContent=d.fps.toFixed(0);$('s_draw').textContent=(d.render_ms+d.push_ms).toFixed(0)+' ms';$('s_drawn').textContent='per frame: '+d.render_ms.toFixed(0)+' to draw, '+d.push_ms.toFixed(0)+' to send';
 $('s_heap').textContent=(d.heap/1024).toFixed(0)+' kB';$('s_heapn').textContent='free memory, lowest '+(d.min_heap/1024).toFixed(0)+' kB';$('s_temp').textContent=d.temp_c.toFixed(0)+' °C';
 $('s_rssi').textContent=d.rssi>-55?'Strong':d.rssi>-70?'Good':d.rssi>-80?'Weak':'Very weak';$('s_rssi').title=d.rssi+' dBm';
 $('s_up').textContent=dur(d.uptime_s);if(d.app_kb){$('s_flash').textContent=(d.app_kb/1024).toFixed(1)+' MB';$('s_flashn').textContent='firmware, room for '+(d.slot_kb/1024).toFixed(1)+' MB'}
 $('s_packs').textContent=(d.packs||'').split(', ').filter(Boolean).length;$('s_packs').title=d.packs+(d.left_out?' | left out: '+d.left_out:'');
 if(!$('bed').value&&d.bed){$('bed').value=d.bed;$('wake').value=d.wake}
 $('about').textContent='Version '+d.version+(d.chip?' on '+d.chip:'')+'. Started '+d.boots+(d.boots==1?' time':' times')+', last because of '+d.reset+'. Packs: '+(d.packs||'none')+(d.left_out?'. Left out: '+d.left_out:'')+'.';
 if(cur!=d.act){cur=d.act;[...$('acts').children].forEach((b,i)=>b.classList.toggle('now',i==d.act))}
}).catch(()=>{$('say').textContent="Can't reach the door";$('when').textContent='It may be off or out of Wi-Fi range'})}
fetch('acts').then(r=>r.json()).then(a=>{acts=a;a.forEach((n,i)=>{const b=document.createElement('button');b.textContent=n;if(i>=16)b.className='pack';
 b.onclick=()=>hit('do?act='+i,n+' is next');$('acts').append(b)});cur=-1;load()});
function look(L){me=L.name||'';OUT=L.outfits||OUT;if(document.activeElement!=$('name'))$('name').value=me;
 dots('outfits',L.outfits,L.outfit,(i,n)=>fetch('look?outfit='+i).then(()=>note(n+' clothes on')).catch(()=>note("The door didn't answer")));
 dots('cats',L.cats,L.cat,(i,n)=>fetch('look?cat='+i).then(()=>note('A '+n.toLowerCase()+' cat')).catch(()=>note("The door didn't answer")))}
fetch('look').then(r=>r.json()).then(look);
const WHERE={near:'Right next to him',far:'In radio range',lan:'On your Wi-Fi (he can\'t tell how far)',gone:'Left'};
function friends(){fetch('friends').then(r=>r.json()).then(F=>{const on=F.state!='off';$('fr_on').setAttribute('aria-pressed',on);$('fr_on').textContent=on?'On':'Off';
 const box=$('friends');box.textContent='';const el=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
 if(!on){box.append(el('p','dim','Switched off: he sends nothing and listens to nobody.'));return}
 if(OFFP)box.append(el('p','dim','Switching off as soon as the visit is over.'));
 if(F.state=='error')box.append(el('p','dim','The radio would not start. Switch it off and on again.'));
 const L=(F.friends||[]).filter(f=>f.state);if(!L.length)box.append(el('p','dim','No other Peekers heard yet.'));
 L.forEach(f=>{const r=el('div','fr '+f.state),d=el('i'),t=el('div');d.style.background=(OUT[f.outfit]||['','#888'])[1];
  t.append(el('b',null,f.name||'an elf'),document.createTextNode(f.size==240?' · XL door':f.size==160?' · small door':''));
  t.append(el('span','dim',WHERE[f.state]+(f.state=='lan'&&(f.why=='other_channel'||f.why=='other_ap')?', on another Wi-Fi point':'')));
  if(f.ip){const a=el('a',null,'his page');a.href='http://'+f.ip+'/';t.append(a)}r.append(d,t);
  if(f.state=='near'&&f.visits&&VON&&VIS=='idle'){const b=el('button',null,'Send him over');b.onclick=()=>fetch('visit?to='+f.id).then(()=>{note('He sets off when he has finished what he is doing');setTimeout(load,1500)}).catch(()=>note("The door didn't answer"));r.append(b)}
  box.append(r)});
 if(F.group&&F.group.n>=2){const n=L.filter(f=>f.state=='near').map(f=>f.name||'an elf');box.append(el('p','dim','Together: '+[me||'him'].concat(n).join(', ')+(F.group.lead_name!=null?' ('+(F.group.lead_name||me||'he')+' leads)':'')))}
 if(F.newer)box.append(el('p','dim','A door with newer firmware is nearby.'))}).catch(()=>{})}
let OUT=[];
$('fr_on').onclick=()=>{const on=$('fr_on').getAttribute('aria-pressed')!='true';fetch('friends?on='+(on?1:0)).then(()=>{note(on?'He can meet elves from other Peekers':'Friends switched off');friends()})};
$('vi_on').onclick=()=>{const on=$('vi_on').getAttribute('aria-pressed')!='true';fetch('visit?on='+(on?1:0)).then(()=>{note(on?'He can visit his friends':'Visits switched off');load();friends()})};
friends();setInterval(()=>{if(!document.hidden)friends()},4000);
$('savename').onclick=()=>{const v=clean($('name').value);$('name').value=v;
 fetch('look?name='+encodeURIComponent(v)).then(r=>r.json()).then(L=>{look(L);note(v?'His name is '+v:'No name: the door says Peeker');load()}).catch(()=>note("The door didn't answer"))};
$('name').onkeydown=e=>{if(e.key=='Enter')$('savename').click()};
$('peek').onclick=()=>hit('peek','He is coming to the door');
$('again').onclick=()=>{if(confirm('Forget this Wi-Fi and show the set-up code on the screen? You will set him up again from your phone.'))
 fetch('again',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'sure=yes'}).then(()=>note('He forgot the Wi-Fi: scan the code on his screen'))};$('turn').onclick=()=>hit('turn','Picture turned a quarter');
$('saveday').onclick=()=>hit('bedtime?bed='+$('bed').value+'&wake='+$('wake').value,'His times are saved');
load();setInterval(load,60000);                    // once a minute (the door draws while it answers)
document.addEventListener('visibilitychange',()=>{if(!document.hidden)load()});
</script>
)HTML";

// The set-up page, on the door's own hotspot (the phone opens it by itself after scanning the code on the screen).
// It lists the networks the door can hear, fills in the time zone from the phone's, and sends ssid, pass, tz to /save.
static const char PAGE_SETUP[] PROGMEM = R"HTML(<!doctype html><html lang=en><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Set up Peeker</title><style>)HTML" PAGE_CSS R"HTML(
h1{font-size:30px;margin:6px 0 6px}.lead{color:var(--dim);margin-bottom:22px}
.nets{display:flex;flex-direction:column;gap:6px;margin:8px 0 18px}
.net{display:flex;justify-content:space-between;align-items:center;width:100%;text-align:left;border-radius:12px;padding:13px 14px;background:var(--deep);border:1px solid #33406a}
.net.on{border-color:var(--brass);background:#1d2647}.net small{color:var(--dim)}
.bars{display:inline-flex;gap:2px;align-items:flex-end;height:14px}.bars i{width:4px;background:#46507a;display:block}.bars i.y{background:var(--brass)}
.show{display:flex;gap:8px;align-items:center;margin:-6px 0 16px;color:var(--dim);font-size:14px}.show input{width:auto;margin:0}
#other{display:none}
</style>
<h1>Hello!</h1>
<p class=lead>Let's get the elf onto your Wi-Fi. It only works with 2.4 GHz networks.</p>
<form method=post action=save id=f>
<label>Your Wi-Fi</label>
<div class=nets id=nets><p class=dim>Looking for networks…</p></div>
<div id=other><label for=ssid>Network name</label><input id=ssid name=ssid autocomplete=off autocapitalize=off></div>
<label for=pass>Password</label><input id=pass name=pass type=password autocomplete=off>
<label class=show><input type=checkbox id=sp> Show password</label>
<label for=tz>Time zone</label><select id=tz name=tz></select>
<h2>Make him yours</h2>
<p class=dim>All of this can be changed later on his page. Peekers nearby will see his name and colours (you can turn that off on his page), so pick an elf name, not a person's.</p>
<label for=nm>His name</label><input id=nm name=name maxlength=12 autocomplete=off placeholder="Peeker">
<label>His clothes: <span class=pick id=outfits_n></span></label><div class=dots id=outfits></div><input type=hidden name=outfit id=outfit value=0>
<label>His cat: <span class=pick id=cats_n></span></label><div class=dots id=cats></div><input type=hidden name=cat id=cat value=0>
<button class=go>Join this Wi-Fi</button>
</form>
<script>)HTML" LOOK_JS R"HTML(
const $=id=>document.getElementById(id);
const Z=[["UK and Ireland","GMT0BST,M3.5.0/1,M10.5.0","Europe/London Europe/Dublin"],["Portugal","WET0WEST,M3.5.0/1,M10.5.0","Europe/Lisbon Atlantic/Madeira"],
["Central Europe","CET-1CEST,M3.5.0,M10.5.0/3","Europe/Paris Europe/Berlin Europe/Madrid Europe/Rome Europe/Amsterdam Europe/Brussels Europe/Vienna Europe/Stockholm Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague Europe/Zurich Europe/Budapest Europe/Belgrade Europe/Luxembourg Europe/Ljubljana Europe/Zagreb Europe/Bratislava Europe/Malta Europe/Monaco"],
["Eastern Europe","EET-2EEST,M3.5.0/3,M10.5.0/4","Europe/Bucharest Europe/Athens Europe/Helsinki Europe/Sofia Europe/Kyiv Europe/Kiev Europe/Riga Europe/Vilnius Europe/Tallinn Europe/Chisinau Asia/Nicosia"],
["Turkey","<+03>-3","Europe/Istanbul"],["Moscow","MSK-3","Europe/Moscow"],["Gulf","<+04>-4","Asia/Dubai Asia/Muscat"],["India","IST-5:30","Asia/Kolkata Asia/Calcutta"],
["Singapore, Malaysia","<+08>-8","Asia/Singapore Asia/Kuala_Lumpur"],["China","CST-8","Asia/Shanghai Asia/Hong_Kong"],["Japan","JST-9","Asia/Tokyo"],
["Sydney, Melbourne","AEST-10AEDT,M10.1.0,M4.1.0/3","Australia/Sydney Australia/Melbourne Australia/Canberra Australia/Hobart"],["Brisbane","AEST-10","Australia/Brisbane"],
["New Zealand","NZST-12NZDT,M9.5.0,M4.1.0/3","Pacific/Auckland"],["US Eastern","EST5EDT,M3.2.0,M11.1.0","America/New_York America/Toronto America/Detroit"],
["US Central","CST6CDT,M3.2.0,M11.1.0","America/Chicago America/Winnipeg"],["US Mountain","MST7MDT,M3.2.0,M11.1.0","America/Denver America/Edmonton"],["Arizona","MST7","America/Phoenix"],
["US Pacific","PST8PDT,M3.2.0,M11.1.0","America/Los_Angeles America/Vancouver"],["Brazil (São Paulo)","<-03>3","America/Sao_Paulo"],["UTC","UTC0","UTC Etc/UTC"]];
const here=(Intl.DateTimeFormat().resolvedOptions().timeZone||'');let pick=Z.findIndex(z=>z[2].split(' ').includes(here));if(pick<0)pick=0;
Z.forEach((z,i)=>{const o=new Option(z[0],z[1]);if(i==pick)o.selected=true;$('tz').add(o)});
$('sp').onchange=()=>$('pass').type=$('sp').checked?'text':'password';
function choose(b,name){[...document.querySelectorAll('.net')].forEach(x=>x.classList.remove('on'));b.classList.add('on');
 $('other').style.display=name===null?'block':'none';$('ssid').value=name===null?'':name;if(name===null)$('ssid').focus();else $('pass').focus()}
fetch('nets').then(r=>r.json()).then(L=>{const n=$('nets');n.innerHTML='';
 if(!L.length)n.innerHTML='<p class=dim>No networks heard. Type the name below.</p>';
 L.forEach(w=>{const b=document.createElement('button');b.type='button';b.className='net';const s=w.r>-55?4:w.r>-67?3:w.r>-78?2:1;
  b.innerHTML='<span></span><small>'+(w.s?'🔒 ':'')+'<span class=bars>'+[1,2,3,4].map(i=>'<i class='+(i<=s?'y':'')+' style="height:'+(i*3+2)+'px"></i>').join('')+'</span></small>';
  b.firstChild.textContent=w.n;b.onclick=()=>choose(b,w.n);n.append(b)});
 const o=document.createElement('button');o.type='button';o.className='net';o.innerHTML='<span>Other network…</span>';o.onclick=()=>choose(o,null);n.append(o);
 if(!L.length)choose(o,null)}).catch(()=>{$('other').style.display='block'});
fetch('look').then(r=>r.json()).then(L=>{$('nm').value=L.name||'';$('outfit').value=L.outfit;$('cat').value=L.cat;
 dots('outfits',L.outfits,L.outfit,i=>$('outfit').value=i);dots('cats',L.cats,L.cat,i=>$('cat').value=i)}).catch(()=>{});
$('f').onsubmit=e=>{$('nm').value=clean($('nm').value);if(!$('ssid').value){e.preventDefault();$('nets').scrollIntoView();}};
</script>
)HTML";

// what the phone shows after "Join": the door restarts, so the phone's connection to it ends here
static const char PAGE_SAVED[] PROGMEM = "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>Peeker</title><style>" PAGE_CSS "h1{font-size:30px}</style><h1>Off he goes</h1>"
  "<p>The door is joining your Wi-Fi now. In a few seconds its screen says <b>All set!</b> and shows a code: scan it to open his page.</p>"
  "<p class=dim>If it can't join, it comes back with this hotspot and its code, so you can try again.</p>";
