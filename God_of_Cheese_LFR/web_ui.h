#pragma once
#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ro">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>God of Cheese LFR - Control Pro</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--accent:#f59e0b;--ok:#22c55e;--err:#ef4444;--info:#38bdf8;--txt:#f8fafc;--mut:#94a3b8;}
  *{box-sizing:border-box;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;}
  body{margin:0;padding:10px;background:var(--bg);color:var(--txt);font-size:14px;}
  .wrap{max-width:640px;margin:0 auto;display:flex;flex-direction:column;gap:10px;}
  .card{background:var(--card);border-radius:12px;padding:12px;box-shadow:0 4px 12px rgba(0,0,0,.35);}
  .hdr{display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap;}
  h1{margin:0;font-size:18px;color:var(--accent);}
  .badge{padding:4px 10px;border-radius:999px;font-weight:700;font-size:12px;background:#334155;}
  .b-run{background:#166534;color:#bbf7d0;} .b-stop{background:#7f1d1d;color:#fecaca;} .b-warn{background:#78350f;color:#fde68a;}
  .grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px;}
  .grid3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;}
  button{border:none;border-radius:10px;padding:12px 10px;font-weight:700;font-size:14px;cursor:pointer;color:#fff;transition:.12s transform;}
  button:active{transform:scale(.97);}
  .btn-start{background:var(--ok);color:#052e16;font-size:16px;}
  .btn-stop{background:var(--err);font-size:16px;}
  .btn-cal{background:var(--info);color:#082f49;}
  .btn-save{background:var(--accent);color:#451a03;}
  .btn-sec{background:#334155;color:var(--txt);}
  .btn-wifi{background:#6366f1;}
  .sensors{display:flex;align-items:flex-end;gap:3px;height:68px;background:#0b1220;padding:6px;border-radius:8px;margin-top:8px;}
  .sbar{flex:1;background:#334155;border-radius:3px 3px 0 0;min-height:4px;position:relative;}
  .sbar-fill{width:100%;background:var(--accent);border-radius:3px 3px 0 0;transition:height .08s;}
  .pos-track{height:10px;background:#0b1220;border-radius:999px;position:relative;margin-top:8px;overflow:hidden;}
  .pos-dot{width:14px;height:10px;background:var(--ok);border-radius:999px;position:absolute;top:0;left:50%;transform:translateX(-50%);}
  .row{display:flex;flex-direction:column;gap:4px;margin-bottom:8px;}
  .lbl{display:flex;justify-content:space-between;font-size:13px;color:var(--mut);}
  .lbl b{color:var(--txt);font-variant-numeric:tabular-nums;}
  input[type=range]{width:100%;accent-color:var(--accent);height:24px;}
  .num-row{display:grid;grid-template-columns:1fr auto;gap:8px;align-items:center;}
  input[type=number]{width:92px;background:#0b1220;border:1px solid #334155;border-radius:8px;color:var(--txt);padding:6px 8px;font-size:14px;text-align:right;}
  .sw-row{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid #283548;}
  .sw-row:last-child{border-bottom:none;}
  .toggle{position:relative;width:48px;height:26px;}
  .toggle input{opacity:0;width:0;height:0;}
  .slider{position:absolute;inset:0;background:#475569;border-radius:999px;cursor:pointer;transition:.2s;}
  .slider:before{content:"";position:absolute;height:20px;width:20px;left:3px;bottom:3px;background:#fff;border-radius:50%;transition:.2s;}
  input:checked+.slider{background:var(--ok);}
  input:checked+.slider:before{transform:translateX(22px);}
  .stat{background:#0b1220;padding:8px;border-radius:8px;text-align:center;}
  .stat .v{font-size:16px;font-weight:700;color:var(--txt);}
  .stat .k{font-size:11px;color:var(--mut);}
  .toast{position:fixed;bottom:14px;left:50%;transform:translateX(-50%);background:#0f172a;border:1px solid var(--accent);color:var(--txt);padding:8px 16px;border-radius:999px;font-weight:600;display:none;z-index:99;}
</style>
</head>
<body>
<div class="wrap">
  <div class="card">
    <div class="hdr">
      <h1>God of Cheese LFR</h1>
      <span id="stateBadge" class="badge">IDLE</span>
    </div>
    <div class="grid3" style="margin-top:10px;">
      <div class="stat"><div class="v" id="vbat">--.- V</div><div class="k" id="vbatNote">Baterie 2S</div></div>
      <div class="stat"><div class="v" id="loopHz">--- Hz</div><div class="k">Frecventa PID</div></div>
      <div class="stat"><div class="v" id="errVal">0.00</div><div class="k">Eroare Linie</div></div>
    </div>
    <div class="sensors" id="sBars"></div>
    <div class="pos-track"><div class="pos-dot" id="posDot"></div></div>
    <div class="grid2" style="margin-top:10px;">
      <button class="btn-start" onclick="cmd('start')">START</button>
      <button class="btn-stop" onclick="cmd('stop')">STOP / FRANA</button>
    </div>
    <div class="grid2" style="margin-top:8px;">
      <button class="btn-cal" onclick="cmd('cal_sweep')">Calibrare Auto (Sweep)</button>
      <button class="btn-sec" onclick="cmd('cal_manual')">Calibrare Manuala (4s)</button>
    </div>
  </div>

  <div class="card">
    <div class="hdr" style="margin-bottom:8px;"><b>Putere, Tensiune Motoare & Viteza</b></div>
    <div class="row">
      <div class="lbl"><span>Tensiune tinta motoare (Limitare V_mot)</span><b id="lblVmot">6.0 V</b></div>
      <input type="range" id="targetV" min="3.0" max="8.4" step="0.1" value="6.0" oninput="updLbl('lblVmot',this.value+' V')" onchange="pushCfg()">
    </div>
    <div class="row">
      <div class="lbl"><span>Viteza maxima (Linie dreapta)</span><b id="lblMaxSpd">75 %</b></div>
      <input type="range" id="maxSpd" min="15" max="100" step="1" value="75" oninput="updLbl('lblMaxSpd',this.value+' %')" onchange="pushCfg()">
    </div>
    <div class="row">
      <div class="lbl"><span>Viteza minima in curbe stranse / 90&deg;</span><b id="lblMinSpd">38 %</b></div>
      <input type="range" id="cornerSpd" min="10" max="85" step="1" value="38" oninput="updLbl('lblMinSpd',this.value+' %')" onchange="pushCfg()">
    </div>
    <div class="row">
      <div class="lbl"><span>Anticipare franare curba (Curvature Brake)</span><b id="lblCurv">0.85</b></div>
      <input type="range" id="curvGain" min="0.0" max="1.8" step="0.05" value="0.85" oninput="updLbl('lblCurv',this.value)" onchange="pushCfg()">
    </div>
  </div>

  <div class="card">
    <div class="hdr" style="margin-bottom:8px;">
      <b>Control PID Anticipativ</b>
      <span style="font-size:12px;color:var(--mut);" id="learnInfo">Auto-Learn: Oprit</span>
    </div>
    <div class="row">
      <div class="lbl"><span>Kp (Proportional)</span></div>
      <div class="num-row">
        <input type="range" id="kpR" min="0.1" max="3.0" step="0.02" value="1.05" oninput="syncN('kp',this.value)">
        <input type="number" id="kp" step="0.01" value="1.05" onchange="syncR('kp',this.value)">
      </div>
    </div>
    <div class="row">
      <div class="lbl"><span>Ki (Integral - anti-windup)</span></div>
      <div class="num-row">
        <input type="range" id="kiR" min="0.0" max="0.5" step="0.005" value="0.05" oninput="syncN('ki',this.value)">
        <input type="number" id="ki" step="0.005" value="0.05" onchange="syncR('ki',this.value)">
      </div>
    </div>
    <div class="row">
      <div class="lbl"><span>Kd (Derivativ filtrat - amortizare)</span></div>
      <div class="num-row">
        <input type="range" id="kdR" min="0.0" max="0.20" step="0.002" value="0.042" oninput="syncN('kd',this.value)">
        <input type="number" id="kd" step="0.002" value="0.042" onchange="syncR('kd',this.value)">
      </div>
    </div>
    <div class="row">
      <div class="lbl"><span>Kff (Anticipare neliniara / Feedforward)</span></div>
      <div class="num-row">
        <input type="range" id="kffR" min="0.0" max="1.0" step="0.02" value="0.30" oninput="syncN('kff',this.value)">
        <input type="number" id="kff" step="0.01" value="0.30" onchange="syncR('kff',this.value)">
      </div>
    </div>
    <div class="sw-row">
      <div><b>Mod Auto-Learn PID</b><div style="font-size:11px;color:var(--mut);">Ajusteaza Kp/Kd automat in mers (implicit OPRIT)</div></div>
      <label class="toggle"><input type="checkbox" id="autoLearn" onchange="pushCfg()"><span class="slider"></span></label>
    </div>
  </div>

  <div class="card">
    <div class="hdr" style="margin-bottom:8px;"><b>Siguranta, Recuperare Pista & Motoare</b></div>
    <div class="sw-row">
      <div><b>Linie Alba pe Fundal Negru</b><div style="font-size:11px;color:var(--mut);">OFF = Linie neagra pe pista alba (standard)</div></div>
      <label class="toggle"><input type="checkbox" id="whiteLine" onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="sw-row">
      <div><b>Intoarcere pe Pista (Backtrack)</b><div style="font-size:11px;color:var(--mut);">Daca pierde linia, cauta si da usor inapoi spre ultimul punct</div></div>
      <label class="toggle"><input type="checkbox" id="backtrackEn" checked onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="sw-row">
      <div><b>Oprire Automata "Pe Aratura"</b><div style="font-size:11px;color:var(--mut);">Opreste motoarele daca iese complet de pe pista sau e ridicat</div></div>
      <label class="toggle"><input type="checkbox" id="autoStopEn" checked onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="sw-row">
      <div><b>Inversare Motor A (Stanga)</b></div>
      <label class="toggle"><input type="checkbox" id="invA" onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="sw-row">
      <div><b>Inversare Motor B (Dreapta)</b></div>
      <label class="toggle"><input type="checkbox" id="invB" onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="sw-row">
      <div><b>Optimizare Consum IR (Pulsare LED)</b><div style="font-size:11px;color:var(--mut);">Aprinde LED-urile QTR doar in timpul citirii</div></div>
      <label class="toggle"><input type="checkbox" id="irPulse" checked onchange="pushCfg()"><span class="slider"></span></label>
    </div>
    <div class="row" style="margin-top:8px;">
      <div class="lbl"><span>Timeout oprire iesire pista</span><b id="lblLostMs">550 ms</b></div>
      <input type="range" id="lostMs" min="200" max="1500" step="50" value="550" oninput="updLbl('lblLostMs',this.value+' ms')" onchange="pushCfg()">
    </div>
    <div class="grid2" style="margin-top:10px;">
      <button class="btn-save" onclick="cmd('save')">Salveaza in Flash</button>
      <button class="btn-sec" onclick="cmd('defaults')">Reset Valori Optime</button>
    </div>
    <button class="btn-wifi" style="width:100%;margin-top:8px;" onclick="wifiOff()">Opreste Wi-Fi (Mod Cursa / Economie Baterie)</button>
    <div style="font-size:11px;color:var(--mut);text-align:center;margin-top:4px;">Pentru a reporni Wi-Fi-ul de pe robot, tineti apasat butonul BOOT 1.5 secunde.</div>
  </div>
</div>
<div class="toast" id="toast">Salvat!</div>

<script>
const barsEl = document.getElementById('sBars');
for(let i=0;i<16;i++){
  const d=document.createElement('div'); d.className='sbar';
  d.innerHTML='<div class="sbar-fill" id="sb'+i+'" style="height:5%"></div>';
  barsEl.appendChild(d);
}
function toast(m){const t=document.getElementById('toast');t.textContent=m;t.style.display='block';setTimeout(()=>t.style.display='none',1800);}
function updLbl(id,v){document.getElementById(id).textContent=v;}
function syncN(id,v){document.getElementById(id).value=v;pushCfg();}
function syncR(id,v){document.getElementById(id+'R').value=v;pushCfg();}

let busy=false;
async function pushCfg(){
  const p = new URLSearchParams({
    targetV: document.getElementById('targetV').value,
    maxSpd: document.getElementById('maxSpd').value,
    cornerSpd: document.getElementById('cornerSpd').value,
    curvGain: document.getElementById('curvGain').value,
    kp: document.getElementById('kp').value,
    ki: document.getElementById('ki').value,
    kd: document.getElementById('kd').value,
    kff: document.getElementById('kff').value,
    autoLearn: document.getElementById('autoLearn').checked ? 1 : 0,
    whiteLine: document.getElementById('whiteLine').checked ? 1 : 0,
    backtrackEn: document.getElementById('backtrackEn').checked ? 1 : 0,
    autoStopEn: document.getElementById('autoStopEn').checked ? 1 : 0,
    invA: document.getElementById('invA').checked ? 1 : 0,
    invB: document.getElementById('invB').checked ? 1 : 0,
    irPulse: document.getElementById('irPulse').checked ? 1 : 0,
    lostMs: document.getElementById('lostMs').value
  });
  await fetch('/api/config?'+p.toString());
}

async function cmd(c){
  const r = await fetch('/api/cmd?c='+c);
  const txt = await r.text();
  toast(txt);
  if(c==='defaults') loadCfg();
}

async function wifiOff(){
  if(!confirm('Opresti Wi-Fi? Tine apasat BOOT 1.5s pe ESP32 ca sa-l repornesti.')) return;
  await fetch('/api/cmd?c=wifi_off');
  toast('Wi-Fi se opreste...');
}

async function loadCfg(){
  const j = await (await fetch('/api/config')).json();
  const setV=(id,v)=>{document.getElementById(id).value=v;};
  setV('targetV',j.targetV); updLbl('lblVmot',j.targetV.toFixed(1)+' V');
  setV('maxSpd',j.maxSpd); updLbl('lblMaxSpd',j.maxSpd+' %');
  setV('cornerSpd',j.cornerSpd); updLbl('lblMinSpd',j.cornerSpd+' %');
  setV('curvGain',j.curvGain); updLbl('lblCurv',j.curvGain.toFixed(2));
  setV('kp',j.kp); setV('kpR',j.kp);
  setV('ki',j.ki); setV('kiR',j.ki);
  setV('kd',j.kd); setV('kdR',j.kd);
  setV('kff',j.kff); setV('kffR',j.kff);
  setV('lostMs',j.lostMs); updLbl('lblLostMs',j.lostMs+' ms');
  document.getElementById('autoLearn').checked = j.autoLearn;
  document.getElementById('whiteLine').checked = j.whiteLine;
  document.getElementById('backtrackEn').checked = j.backtrackEn;
  document.getElementById('autoStopEn').checked = j.autoStopEn;
  document.getElementById('invA').checked = j.invA;
  document.getElementById('invB').checked = j.invB;
  document.getElementById('irPulse').checked = j.irPulse;
}

async function poll(){
  if(busy) return; busy=true;
  try{
    const j = await (await fetch('/api/status')).json();
    const b = document.getElementById('stateBadge');
    b.textContent = j.state;
    b.className = 'badge ' + (j.running ? 'b-run' : (j.state.includes('STOP')||j.state.includes('LOW') ? 'b-stop' : 'b-warn'));
    document.getElementById('vbat').textContent = j.vbat.toFixed(2) + ' V';
    document.getElementById('vbatNote').textContent = j.batSenseOk ? 'Baterie 2S (ADC)' : 'Estimat 2S (R1/R2 lipsa)';
    document.getElementById('loopHz').textContent = j.hz + ' Hz';
    document.getElementById('errVal').textContent = j.err.toFixed(2);
    document.getElementById('posDot').style.left = ((j.err + 1) * 50) + '%';
    for(let i=0;i<16;i++){
      document.getElementById('sb'+i).style.height = Math.max(4, Math.min(100, j.s[i]/10)) + '%';
    }
    if(j.autoLearn){
      document.getElementById('learnInfo').textContent = 'Auto-Learn ACTIV | Cost: ' + j.learnCost.toFixed(4);
      if(document.activeElement.tagName !== 'INPUT'){
        document.getElementById('kp').value = j.kp.toFixed(3); document.getElementById('kpR').value = j.kp;
        document.getElementById('kd').value = j.kd.toFixed(4); document.getElementById('kdR').value = j.kd;
      }
    } else {
      document.getElementById('learnInfo').textContent = 'Auto-Learn: Oprit';
    }
  }catch(e){}
  busy=false;
}
loadCfg().then(()=>setInterval(poll, 140));
</script>
</body>
</html>
)rawliteral";
