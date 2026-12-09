#pragma once

const char RADAR_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>RADAR 360 제어판</title>
<style>
:root{--g:#2f6;--gd:#1a5c33;--bg:#07100b;--card:#0d1a12;--line:#1d3a27;--txt:#d8f5e0;--dim:#7fa48a;--warn:#ff6b6b;--y:#ffd84a}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--txt)}
header{display:flex;align-items:center;gap:10px;padding:14px 16px;border-bottom:1px solid var(--line);position:sticky;top:0;background:var(--bg);z-index:2}
header h1{font-size:18px;margin:0;color:var(--g);letter-spacing:1px}#dot{width:10px;height:10px;border-radius:50%;background:#555}
#dot.ok{background:var(--g);box-shadow:0 0 8px var(--g)}#dot.bad{background:var(--warn)}#hdr{color:var(--dim);font-size:13px;margin-left:auto;text-align:right}
main{max-width:980px;margin:auto;padding:12px;display:grid;gap:12px;grid-template-columns:1fr}
@media(min-width:820px){main{grid-template-columns:1fr 1fr}.wide{grid-column:1/-1}}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px}
.card h2{font-size:14px;margin:0 0 10px;color:var(--g);font-weight:600;letter-spacing:.5px}
canvas{width:100%;max-width:380px;aspect-ratio:1;display:block;margin:auto}
.row{display:flex;align-items:center;gap:10px;margin:10px 0}.row label{flex:0 0 120px;font-size:14px;color:var(--dim)}
.row input[type=range]{flex:1;accent-color:var(--g)}.val{min-width:70px;text-align:right;font-variant-numeric:tabular-nums}
input[type=text],input[type=number],select{background:#08130c;border:1px solid var(--line);color:var(--txt);border-radius:8px;padding:9px;font-size:15px;width:100%}
.presets{display:flex;flex-wrap:wrap;gap:6px}.presets button{flex:1 1 auto}
button{background:#12301d;color:var(--txt);border:1px solid var(--gd);border-radius:8px;padding:9px 12px;font-size:14px;cursor:pointer}
button:hover{background:#18402a}button.on{background:var(--g);color:#032;border-color:var(--g);font-weight:700}
button.danger{border-color:#713;background:#2a0f14}.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.seg{display:flex;gap:6px;flex:1}.seg button{flex:1}
table{width:100%;border-collapse:collapse;font-size:13px;font-variant-numeric:tabular-nums}
th,td{padding:6px 4px;border-bottom:1px solid var(--line);text-align:right}th:first-child,td:first-child{text-align:left}
th{color:var(--dim);font-weight:500}.stat{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.stat div{background:#08130c;border-radius:8px;padding:8px}.stat b{display:block;font-size:18px;color:var(--g)}.stat span{font-size:12px;color:var(--dim)}
.hint{font-size:12px;color:var(--dim);margin:4px 0 0}#toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:var(--g);color:#032;padding:8px 14px;border-radius:20px;font-weight:600;opacity:0;transition:.3s}
.legend{display:flex;gap:12px;flex-wrap:wrap;font-size:12px;color:var(--dim);margin-top:6px;justify-content:center}.legend i{display:inline-block;width:10px;height:10px;border-radius:2px;margin-right:4px;vertical-align:-1px}
</style></head><body>
<header><div id="dot"></div><h1>RADAR 360</h1><div id="hdr">연결 중...</div></header>
<main>
 <section class="card"><h2>레이더 화면</h2><canvas id="cv" width="380" height="380"></canvas>
  <div class="legend"><span><i style="background:#00e6ff"></i>30,000ft+</span><span><i style="background:#3cff3c"></i>10,000ft+</span><span><i style="background:#ffdc00"></i>저고도</span><span><i style="background:#ff4646"></i>고도 정보 없음</span></div></section>
 <section class="card"><h2>상태</h2>
  <div class="stat"><div><b id="sCount">-</b><span>항공기</span></div><div><b id="sAge">-</b><span>마지막 갱신</span></div><div><b id="sSrv">-</b><span>데이터 서버</span></div>
  <div><b id="sRssi">-</b><span>와이파이 신호</span></div><div><b id="sHeap">-</b><span>남은 메모리</span></div><div><b id="sUp">-</b><span>켜진 시간</span></div></div>
  <p class="hint" id="sMsg"></p>
  <div class="grid2" style="margin-top:10px"><button onclick="act('refresh')">지금 갱신</button><button onclick="act('defaults')">설정 초기화</button></div>
 </section>

 <section class="card"><h2>위치</h2>
  <div class="presets" id="presets"></div>
  <div class="row" style="margin-top:14px"><label>표시 이름</label><input type="text" id="name" maxlength="15"></div>
  <div class="grid2"><div><label class="hint">위도 (lat)</label><input type="number" step="0.0001" id="lat"></div>
  <div><label class="hint">경도 (lon)</label><input type="number" step="0.0001" id="lon"></div></div>
  <button style="width:100%;margin-top:10px" onclick="setLoc()">이 위치로 이동</button>
  <p class="hint">지도 앱에서 원하는 곳을 길게 눌러 위도/경도를 복사해 넣으면 돼요. (예: 학교 35.1796, 129.0756)</p>
 </section>

 <section class="card"><h2>탐색</h2>
  <div class="row"><label>반경</label><input type="range" id="range" min="10" max="250" step="5"><span class="val" id="rangeV"></span></div>
  <div class="row"><label>갱신 주기</label><input type="range" id="refresh" min="5" max="120" step="5"><span class="val" id="refreshV"></span></div>
  <div class="row"><label>최대 항공기 수</label><input type="range" id="maxPlanes" min="1" max="30" step="1"><span class="val" id="maxPlanesV"></span></div>
  <div class="row"><label>최저 고도</label><input type="range" id="altMin" min="-1" max="40000" step="1000"><span class="val" id="altMinV"></span></div>
  <div class="row"><label>최고 고도</label><input type="range" id="altMax" min="1000" max="60000" step="1000"><span class="val" id="altMaxV"></span></div>
  <p class="hint">항공기가 많으면 가까운 순서로 최대 수만큼 표시해요.</p>
 </section>

 <section class="card"><h2>화면 표시</h2>
  <div class="row"><label>스윕 한 바퀴</label><input type="range" id="sweep" min="1" max="15" step="0.5"><span class="val" id="sweepV"></span></div>
  <div class="row"><label>스윕 잔상</label><input type="range" id="trail" min="0" max="180" step="10"><span class="val" id="trailV"></span></div>
  <div class="row"><label>편명/고도 라벨</label><div class="seg" id="labels"><button data-v="0">끔</button><button data-v="1">스윕 직후</button><button data-v="2">항상</button></div></div>
  <div class="row"><label>진행 방향 선</label><div class="seg" id="heading"><button data-v="1">켬</button><button data-v="0">끔</button></div></div>
  <div class="row"><label>거리 숫자</label><div class="seg" id="rings"><button data-v="1">켬</button><button data-v="0">끔</button></div></div>
 </section>

 <section class="card wide"><h2>항공기 목록</h2>
  <table><thead><tr><th>편명</th><th>거리 km</th><th>방위</th><th>고도 ft</th><th>속도 kt</th><th>진행 방향</th></tr></thead><tbody id="tb"></tbody></table>
 </section>

 <section class="card wide"><h2>와이파이</h2>
  <p class="hint" id="wifi"></p>
  <button class="danger" onclick="if(confirm('저장된 와이파이를 지우고 재시작할까요? 보드가 설정 모드(ESP32-Setup-XXXX)로 바뀝니다.'))act('wifireset')">와이파이 초기화</button>
 </section>
</main>
<div id="toast"></div>
<script>
const $=id=>document.getElementById(id);let S=null,filled=false,editing={};
const fmt={range:v=>v+' km',refresh:v=>v+' 초',maxPlanes:v=>v+' 대',altMin:v=>v<0?'전부':(+v).toLocaleString()+' ft',altMax:v=>(+v).toLocaleString()+' ft',sweep:v=>v+' 초',trail:v=>v+'°'};
function toast(t){const e=$('toast');e.textContent=t;e.style.opacity=1;clearTimeout(e._t);e._t=setTimeout(()=>e.style.opacity=0,1200)}
async function post(url,data){const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)});return r.json()}
async function set(data){try{S=await post('/api/set',data);render();toast('적용됨')}catch(e){toast('전송 실패')}}
async function act(a){try{const r=await post('/api/action',{a});if(r.restart){toast('재시작합니다');return}S=r;filled=false;render();toast(a=='refresh'?'갱신 요청':'초기화됨')}catch(e){}}
function setLoc(){set({name:$('name').value,lat:$('lat').value,lon:$('lon').value})}
for(const k in fmt){const el=$(k);el.oninput=()=>{$(k+'V').textContent=fmt[k](el.value);editing[k]=1};el.onchange=()=>{editing[k]=0;set({[k]:el.value})}}
for(const k of['labels','heading','rings'])$(k).onclick=e=>{if(e.target.dataset.v!==undefined)set({[k]:e.target.dataset.v})};
function seg(k,v){for(const b of $(k).children)b.classList.toggle('on',b.dataset.v==String(v))}
function render(){if(!S)return;const c=S.cfg,s=S.status;
 $('dot').className=s.ok?'ok':'bad';$('hdr').innerHTML=c.name+' · '+c.range+'km<br>'+s.ssid+' · '+s.ip;
 if(!$('presets').children.length)S.presets.forEach((p,i)=>{const b=document.createElement('button');b.textContent=p.name;b.title=p.code;b.onclick=()=>set({preset:i});$('presets').appendChild(b)});
 [...$('presets').children].forEach((b,i)=>b.classList.toggle('on',i==c.preset));
 for(const k in fmt){if(!editing[k]){$(k).value=c[k];$(k+'V').textContent=fmt[k](c[k])}}
 seg('labels',c.labels);seg('heading',c.heading?1:0);seg('rings',c.rings?1:0);
 if(!filled||document.activeElement.tagName!='INPUT'){if(!filled||!['name','lat','lon'].includes(document.activeElement.id)){$('name').value=c.name;$('lat').value=(+c.lat).toFixed(4);$('lon').value=(+c.lon).toFixed(4)}}filled=true;
 $('sCount').textContent=s.ok?S.planes.length:'-';$('sAge').textContent=s.busy?'받는 중':(s.age<0?'-':s.age+'초 전');
 $('sSrv').textContent=s.server;$('sRssi').textContent=s.rssi+' dBm';$('sHeap').textContent=Math.round(s.heap/1024)+' KB';
 const u=s.uptime;$('sUp').textContent=u<3600?Math.floor(u/60)+'분':Math.floor(u/3600)+'시간 '+Math.floor(u%3600/60)+'분';
 $('sMsg').textContent=s.ok?'':'상태: '+s.msg;$('wifi').textContent='연결된 와이파이: '+s.ssid+' (IP '+s.ip+', 신호 '+s.rssi+' dBm)';
 const pl=[...S.planes].sort((a,b)=>a.d-b.d);
 $('tb').innerHTML=pl.map(p=>'<tr><td>'+(p.f||'UNK')+'</td><td>'+p.d+'</td><td>'+p.b+'°</td><td>'+(p.a<0?'-':p.a==0?'지상':p.a.toLocaleString())+'</td><td>'+p.s+'</td><td>'+(p.t<0?'-':p.t+'°')+'</td></tr>').join('')||'<tr><td colspan=6 style="text-align:center;color:#7fa48a">표시할 항공기 없음</td></tr>';
}
function altCol(a){return a>=30000?'#00e6ff':a>=10000?'#3cff3c':a>=0?'#ffdc00':'#ff4646'}
let sweep=0,last=performance.now();
function draw(t){const cv=$('cv'),x=cv.getContext('2d'),W=cv.width,C=W/2,R=C-6;const dt=(t-last)/1000;last=t;
 if(S)sweep=(sweep+360/S.cfg.sweep*dt)%360;x.fillStyle='#000';x.fillRect(0,0,W,W);
 const tr=S?S.cfg.trail:50;for(let i=tr;i>=0;i-=2){const a=(sweep-i-90)*Math.PI/180,g=20+(tr?(tr-i)*140/tr:140);x.strokeStyle='rgb(0,'+g+','+g/4+')';x.beginPath();x.moveTo(C,C);x.lineTo(C+Math.cos(a)*R,C+Math.sin(a)*R);x.stroke()}
 x.strokeStyle='#1a6e32';for(let i=1;i<=3;i++){x.beginPath();x.arc(C,C,R*i/4,0,7);x.stroke()}
 x.strokeStyle='#2f6';x.lineWidth=2;x.beginPath();x.arc(C,C,R,0,7);x.stroke();x.lineWidth=1;
 x.strokeStyle='#0d3a1c';x.beginPath();x.moveTo(C-R,C);x.lineTo(C+R,C);x.moveTo(C,C-R);x.lineTo(C,C+R);x.stroke();
 const sa=(sweep-90)*Math.PI/180;x.strokeStyle='#3f8';x.beginPath();x.moveTo(C,C);x.lineTo(C+Math.cos(sa)*R,C+Math.sin(sa)*R);x.stroke();
 x.fillStyle='#2f6';x.font='12px system-ui';x.textAlign='center';x.fillText('N',C,22);
 if(S){x.textAlign='left';x.fillStyle='#4c8';for(let i=1;i<=3;i++)x.fillText(Math.round(S.cfg.range*i/4),C+4,C-R*i/4+12);
  for(const p of S.planes){const r=p.d/S.cfg.range*(R-4);if(r>R)continue;const a=(p.b-90)*Math.PI/180,px=C+Math.cos(a)*r,py=C+Math.sin(a)*r,col=altCol(p.a);
   x.fillStyle=col;x.strokeStyle=col;x.beginPath();x.arc(px,py,4,0,7);x.fill();
   if(p.t>=0){const h=(p.t-90)*Math.PI/180;x.beginPath();x.moveTo(px,py);x.lineTo(px+Math.cos(h)*14,py+Math.sin(h)*14);x.stroke()}
   x.fillStyle='#fff';x.font='11px system-ui';x.fillText(p.f||'UNK',px+7,py-3);if(p.a>=0){x.fillStyle='#ffd84a';x.fillText(p.a>=1000?'FL'+Math.floor(p.a/100):p.a,px+7,py+9)}}}
 x.fillStyle='#2f6';x.beginPath();x.arc(C,C,2.5,0,7);x.fill();requestAnimationFrame(draw)}
requestAnimationFrame(draw);
async function poll(){try{S=await (await fetch('/api/state')).json();render()}catch(e){$('dot').className='bad';$('hdr').textContent='보드와 연결 끊김'}setTimeout(poll,2000)}
poll();
</script></body></html>)HTML";
