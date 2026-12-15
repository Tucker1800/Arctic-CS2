#pragma once
namespace browser_radar {
// Self-contained browser UI. Radar overviews are fetched only when the map
// changes. Player snapshots poll at 20 Hz; animation interpolates between them.
// No external JavaScript libraries or untrusted third-party script execution.
inline constexpr const char* Page = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="referrer" content="no-referrer">
<meta name="color-scheme" content="dark">
<title>Arctic · Live Radar</title>
<style>
:root{color-scheme:dark;--accent:#ff0066;--text:#f3f3f5;--muted:#9d9da6;--border:rgba(255,255,255,.13);--cardline:rgba(255,255,255,.09);--ct:#7fc8ff;--t:#ffc75c}
*{box-sizing:border-box}
html{height:100%;background:#0a0a0b}
body{margin:0;height:100%;color:var(--text);font:13px/1.4 Inter,system-ui,-apple-system,"Segoe UI",sans-serif;overflow:auto;
 background:radial-gradient(900px 620px at 12% -12%,rgba(255,0,102,.12),transparent 62%),radial-gradient(900px 720px at 112% 112%,rgba(110,145,255,.08),transparent 60%),#0a0a0b}
body::before{content:"";position:fixed;inset:0;pointer-events:none;background-image:linear-gradient(rgba(255,255,255,.03) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.03) 1px,transparent 1px);background-size:40px 40px;mask-image:radial-gradient(80% 70% at 50% 40%,#000,transparent)}
.stage{height:100dvh;min-height:600px;overflow:hidden}
.app{height:100%;display:flex;gap:14px;padding:14px}
.rail{width:76px;flex:none;margin:auto 0;height:420px;border-radius:20px;background:rgba(20,20,22,.97);border:1px solid var(--border);padding:14px 8px;display:flex;flex-direction:column;gap:12px}
.rail button{width:60px;height:49px;border-radius:9px;border:1px solid transparent;background:transparent;color:var(--muted);display:grid;place-items:center;cursor:pointer;transition:.15s}
.rail button:hover{color:#ededf0;background:rgba(255,0,102,.12);border-color:rgba(255,0,102,.4)}
.rail button.on{color:#fff;background:rgba(255,0,102,.18);border-color:rgba(255,0,102,.75);box-shadow:0 0 14px rgba(255,0,102,.25)}
.rail button.bottom{margin-top:auto}
.rail svg{width:25px;height:25px;stroke:currentColor;fill:none;stroke-width:1.7;stroke-linecap:round;stroke-linejoin:round}
.frame{flex:1;min-width:0;height:100%;border-radius:24px;background:rgba(12,12,14,.96);border:1px solid var(--border);overflow:hidden;display:flex;flex-direction:column;box-shadow:0 24px 70px rgba(0,0,0,.7)}
header{height:76px;flex:none;display:flex;align-items:center;padding:0 28px;background:rgba(20,20,22,.97);border-bottom:1px solid rgba(255,0,102,.8);gap:13px}
.brand{font-weight:800;font-size:21px}
.vline{width:1px;height:24px;background:var(--accent)}
.tag{font-size:10.5px;letter-spacing:.14em;color:var(--accent);font-weight:700}
.live{margin-left:12px;display:flex;align-items:center;gap:7px;font-size:11px;letter-spacing:.1em;color:var(--muted);border:1px solid var(--border);border-radius:99px;padding:3px 10px}
.live i{width:6px;height:6px;border-radius:50%;background:#43d17c;box-shadow:0 0 8px #43d17c}
.live.paused i{background:var(--t);box-shadow:0 0 8px var(--t)}
.live.bad i{background:#ff5d5d;box-shadow:0 0 8px #ff5d5d}
.scope{font-size:10px;letter-spacing:.1em;color:var(--muted);border:1px dashed var(--border);border-radius:99px;padding:3px 9px}
.hstat{margin-left:auto;text-align:right;font-size:12px;color:var(--muted)}
.hstat b{display:block;font-size:12.5px;color:var(--text);font-weight:600}
.toolbar{height:64px;flex:none;display:flex;align-items:center;gap:10px;padding:0 28px;border-bottom:1px solid var(--border);background:rgba(16,16,18,.9);overflow:hidden;flex-wrap:nowrap}
.sel{position:relative;flex:none}
.selectbtn{height:34px;min-width:150px;max-width:210px;border-radius:8px;border:1px solid #3d3d43;background:#232326;color:var(--text);font:inherit;font-size:13px;padding:0 12px;cursor:pointer;display:flex;align-items:center;justify-content:space-between;gap:10px;text-align:left}
.selectbtn>span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.selectbtn:disabled{opacity:.45;cursor:not-allowed}
.selectbtn::after{content:"▾";color:var(--muted);font-size:10px;flex:none}
.opts{display:none;position:absolute;top:38px;left:0;min-width:100%;max-height:340px;overflow:auto;background:#131315;border:1px solid var(--border);border-radius:8px;padding:5px;z-index:30;box-shadow:0 16px 34px rgba(0,0,0,.7);scrollbar-width:thin;scrollbar-color:#3a3a42 transparent}
.sel.open .opts{display:block}
.opts button{display:block;width:100%;height:27px;border:0;background:transparent;color:var(--text);font:inherit;font-size:13px;text-align:left;padding:0 9px;border-radius:5px;cursor:pointer;white-space:nowrap}
.opts button:hover{background:rgba(255,0,102,.18)}
.opts button.on{color:var(--accent)}
.pill{height:32px;border-radius:99px;border:1px solid #3d3d43;background:#1d1d20;color:var(--muted);font:inherit;font-size:12.5px;padding:0 13px;display:flex;align-items:center;gap:7px;cursor:pointer;user-select:none;flex:none}
.pill i{width:7px;height:7px;border-radius:50%;background:#55555e}
.pill.ct i{background:var(--ct)}
.pill.t i{background:var(--t)}
.pill.on{color:#fff;border-color:rgba(255,0,102,.65);background:rgba(255,0,102,.13)}
.pill.on i{background:#fff}
.grow{flex:1;min-width:0}
.btn{height:34px;border-radius:8px;border:1px solid #3d3d43;background:#232326;color:var(--text);font:inherit;font-size:13px;padding:0 14px;cursor:pointer;display:flex;align-items:center;gap:7px;flex:none}
.btn:hover{border-color:#6d6d76}
.btn.accent{border-color:rgba(255,0,102,.7);background:rgba(255,0,102,.15)}
.btn:disabled{opacity:.42;cursor:not-allowed}
.btn svg{width:13px;height:13px;stroke:currentColor;fill:none;stroke-width:1.9}
.body{flex:1;min-height:0;display:flex;gap:16px;padding:16px 20px 0;justify-content:center}
.mapcard{position:relative;flex:0 1 auto;height:100%;aspect-ratio:1/1;max-width:100%;min-width:0;margin:0 auto;border-radius:14px;border:1px solid var(--border);background:#101012;overflow:hidden}
canvas{width:100%;height:100%;background:#171719;display:block;cursor:crosshair}
canvas.following{cursor:default}
.chip{position:absolute;background:rgba(12,12,14,.82);border:1px solid var(--border);border-radius:8px;font-size:12px;padding:6px 11px;display:flex;align-items:center;gap:8px;pointer-events:none}
.chip b{font-weight:650}
.chip.tl{left:14px;top:14px}
.chip.tl span{color:var(--muted)}
.zoom{right:14px;top:14px;padding:5px 8px;gap:9px;pointer-events:auto}
.zoom button{width:22px;height:22px;border-radius:6px;border:1px solid #3d3d43;background:#232326;color:var(--text);cursor:pointer;font-size:13px;line-height:1}
.zoom input{width:88px;accent-color:var(--accent)}
.zoom output{font-size:11.5px;color:var(--muted);width:32px;text-align:right}
.zoom .follow{font-size:10px;letter-spacing:.08em;color:var(--muted);border-left:1px solid var(--border);padding-left:8px}
.zoom .follow.on{color:var(--accent)}
.legend{left:14px;bottom:14px;gap:14px;font-size:11.5px;color:var(--muted);padding:7px 12px}
.legend span{display:flex;align-items:center;gap:6px}
.legend i{width:8px;height:8px;border-radius:50%}
.legend.hidden{display:none}
.notice{left:50%;transform:translateX(-50%);bottom:14px;font-size:11.5px;color:#c9c9d2;max-width:60%;text-align:center}
.notice:empty{display:none}
.panel{width:420px;flex:none;display:flex;flex-direction:column;gap:12px;overflow:hidden;padding-bottom:16px}
.pcard{background:rgba(24,24,26,.97);border:1px solid var(--border);border-radius:12px;padding:14px 16px;min-height:0}
.pcard.grow{flex:1;display:flex;flex-direction:column;overflow:hidden}
.phead{display:flex;align-items:baseline;justify-content:space-between;padding-bottom:11px;margin-bottom:10px;border-bottom:1px solid var(--cardline)}
.phead h3{margin:0;font-size:15px;font-weight:700}
.phead small{font-size:11px;color:var(--muted)}
.kv{display:flex;justify-content:space-between;gap:12px;font-size:12.5px;padding:5px 0;color:var(--muted)}
.kv b{color:var(--text);font-weight:600;text-align:right;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.row{display:flex;align-items:center;gap:10px;min-height:34px;font-size:13.5px}
.row .sp{flex:1}
.tg{width:36px;height:20px;border-radius:99px;background:#34343a;border:0;position:relative;cursor:pointer;flex:none;transition:.15s}
.tg::after{content:"";position:absolute;top:3px;left:3px;width:14px;height:14px;border-radius:50%;background:#8e8e97;transition:.15s}
.tg.on{background:rgba(255,0,102,.85)}
.tg.on::after{left:19px;background:#fff}
.plist{overflow:auto;flex:1;margin:0 -6px;padding:0 6px;scrollbar-width:thin;scrollbar-color:#3a3a42 transparent}
.plist::-webkit-scrollbar{width:8px}
.plist::-webkit-scrollbar-thumb{background:#3a3a42;border-radius:4px}
.plist::-webkit-scrollbar-track{background:transparent}
.prow{display:flex;align-items:center;gap:9px;height:33px;border-radius:7px;padding:0 7px;font-size:12.5px}
.prow:hover{background:rgba(255,0,102,.1)}
.prow .av{width:24px;height:24px;border-radius:5px;background:#232327;display:grid;place-items:center;font-size:11px;font-weight:700;color:#a5a5ad;flex:none}
.prow .who{flex:1;min-width:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.prow .who em{font-style:normal;color:var(--muted);font-size:10.5px;display:block}
.prow.you .who b{color:var(--accent)}
.prow .team{font-size:9.5px;font-weight:700;padding:1px 5px;border-radius:4px;flex:none}
.team.ct{color:#bfe4ff;background:rgba(127,200,255,.16)}
.team.t{color:#ffe2ac;background:rgba(255,199,92,.16)}
.team.x{color:#d5d5dd;background:rgba(255,255,255,.1)}
.prow .hp{font-size:10.5px;color:var(--muted);width:46px;text-align:right;flex:none}
.swatches{display:flex;gap:8px;margin:8px 0 4px}
.swatches i{width:22px;height:22px;border-radius:50%;cursor:pointer;border:1px solid rgba(255,255,255,.18)}
.rng{width:100%;appearance:none;height:4px;border-radius:99px;background:linear-gradient(to right,var(--accent) 0 var(--p,60%),#303036 var(--p,60%) 100%);cursor:pointer}
.rng::-webkit-slider-thumb{appearance:none;width:12px;height:12px;border-radius:50%;background:#fff}
footer{height:52px;flex:none;display:flex;align-items:center;padding:0 24px;font-size:11.5px;color:var(--muted);border-top:1px solid var(--border);margin-top:16px}
footer b{color:var(--text);font-weight:600}
footer .right{margin-left:auto}
html.compact .prow{height:26px;font-size:11.5px}
html.compact .prow .av{width:19px;height:19px;font-size:9.5px}
html.compact .prow .hp{display:none}
html.compact .row{min-height:28px;font-size:12.5px}
@media(max-width:1320px){.panel{width:360px}}
@media(max-width:1000px){.rail{display:none}}
@media(max-width:760px){.panel{display:none}.mapcard{aspect-ratio:auto;flex:1;height:100%}}
</style>
</head>
<body>
<div class="stage">
<div class="app">
  <nav class="rail" id="rail">
    <button data-tab="overview" title="Overview" aria-label="Overview"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="8.5"/><circle cx="12" cy="12" r="3.5"/><path d="M12 3.5v4M12 16.5v4M3.5 12h4M16.5 12h4"/></svg></button>
    <button data-tab="players" title="Players" aria-label="Players"><svg viewBox="0 0 24 24"><circle cx="9" cy="8" r="3.4"/><path d="M3 20c0-4 2.7-6.5 6-6.5s6 2.5 6 6.5"/><circle cx="17.5" cy="9" r="2.6"/><path d="M15.5 14.2c2.8-.4 5.5 1.6 5.5 5.3"/></svg></button>
    <button data-tab="layers" title="Layers" aria-label="Layers"><svg viewBox="0 0 24 24"><path d="M12 3l9 5-9 5-9-5z"/><path d="M3 13l9 5 9-5"/></svg></button>
    <button data-tab="settings" title="Appearance" aria-label="Appearance"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="3.2"/><path d="M12 2.5v3M12 18.5v3M2.5 12h3M18.5 12h3M5.2 5.2l2.1 2.1M16.7 16.7l2.1 2.1M18.8 5.2l-2.1 2.1M7.3 16.7l-2.1 2.1"/></svg></button>
    <button class="bottom" id="railpause" title="Pause" aria-label="Pause"><svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14"/></svg></button>
  </nav>
  <div class="frame">
    <header>
      <span class="brand">ARCTIC</span><span class="vline"></span><span class="tag">RADAR</span>
      <span class="live" id="live"><i></i><span id="livetext">LIVE</span></span>
      <span class="scope" title="Served on 127.0.0.1 — sharing is not implemented yet">LOCAL</span>
      <div class="hstat"><b id="pcount">0 players</b><span id="pstatus">Connecting…</span></div>
    </header>
    <div class="toolbar">
      <select id="map" hidden></select>
      <select id="floor" hidden><option value="auto">Auto</option><option value="upper">Upper</option><option value="lower">Lower</option></select>
      <div class="sel" id="mapsel"><button class="selectbtn" id="mapbtn" aria-haspopup="listbox"><span>Auto (game map)</span></button><div class="opts" id="mapopts"></div></div>
      <div class="sel" id="floorsel"><button class="selectbtn" id="floorbtn" aria-haspopup="listbox"><span>Auto</span></button><div class="opts" id="flooropts"></div></div>
      <button class="pill on" data-k="names" aria-pressed="true">Names</button>
      <button class="pill on" data-k="health" aria-pressed="true">Health</button>
      <button class="pill ct on" data-k="ct" aria-pressed="true"><i></i>CT</button>
      <button class="pill t on" data-k="t" aria-pressed="true"><i></i>T</button>
      <span class="grow"></span>
      <button class="btn" id="share" disabled title="Local only — sharing arrives later"><svg viewBox="0 0 24 24"><path d="M10 13a5 5 0 007 0l2-2a5 5 0 00-7-7l-1 1"/><path d="M14 11a5 5 0 00-7 0l-2 2a5 5 0 007 7l1-1"/></svg>Share</button>
      <button class="btn" id="pause"><svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14"/></svg><span>Pause</span></button>
      <button class="btn" id="retry"><svg viewBox="0 0 24 24"><path d="M20 12a8 8 0 11-3-6.2"/><path d="M20 4v5h-5"/></svg>Retry map</button>
    </div>
    <div class="body">
      <div class="mapcard">
        <canvas id="radar" width="900" height="900" aria-label="Top-down radar with team player positions"></canvas>
        <div class="chip tl"><b id="chipmap">—</b><span id="chipfloor">· Auto</span></div>
        <div class="chip zoom">
          <button id="zo" title="Zoom out">−</button>
          <input type="range" id="zoom" min="1" max="2" step=".1" value="1" aria-label="Zoom">
          <output id="zout">1.0×</output>
          <button id="zi" title="Zoom in">+</button>
          <span class="follow" id="follow">FOLLOW</span>
        </div>
        <div class="chip legend" id="legend"><span><i style="background:var(--ct)"></i>CT</span><span><i style="background:var(--t)"></i>T</span><span><i style="border:2px solid #fff"></i>You</span></div>
        <div class="chip notice" id="notice">Waiting for map data…</div>
      </div>
      <div class="panel" id="panel"></div>
    </div>
    <footer><b id="detail">Waiting for live player positions</b><span class="right" id="fdetail">last update --</span></footer>
  </div>
</div>
</div>
<script>
"use strict";
const $=id=>document.getElementById(id);
const canvas=$("radar"),ctx=canvas.getContext("2d",{alpha:false});
const key=new URLSearchParams(location.search).get("key");
const W=900;
const source="https://raw.githubusercontent.com/MurkyYT/cs2-map-icons/main/";
const mirror="https://cdn.jsdelivr.net/gh/MurkyYT/cs2-map-icons@main/";
// Player names and ids are untrusted text and reach innerHTML, so escape them.
const ESC={"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"};
const esc=v=>String(v===undefined||v===null?"":v).replace(/[&<>"']/g,c=>ESC[c]);
let activeSource=source;
let catalog=null,mapRequest="",mapMeta=null,mapImage=null,mapError="";
let latest={status:"Waiting for live player positions",players:[],map:""};
let paused=false,lastDataAt=0,liveFailure="";
const pollMs=33,tracks=new Map();
let lastSequence=null,lastSnapshotAt=0,hudAt=0;
let pollTimer=0,inFlight=false,activeRequest=null,animationFrame=0,lastDraw=0;
const layers={names:true,health:true,ct:true,t:true};
let zoom=1,panelTab="overview",showLegend=true,compact=false,rosterSig="";

/* Offline demo feed. Only used when the page is opened without ?key=, so the
   served page always prefers real data. */
const DUST2={pos_x:-2476,pos_y:3239,scale:4.4};
const routes={tLong:[[.40,.90],[.60,.80],[.70,.68],[.86,.50],[.82,.20]],tMid:[[.40,.90],[.47,.70],[.48,.45],[.50,.26]],tB:[[.40,.90],[.22,.72],[.13,.50],[.17,.18]],ctA:[[.62,.22],[.74,.20],[.82,.18],[.86,.42]],ctB:[[.62,.22],[.42,.21],[.26,.20],[.17,.17]],ctMid:[[.62,.22],[.52,.25],[.48,.42],[.47,.62]]};
const demoPlayers=[{id:1,name:"you",team:3,hp:100,local:1,route:routes.ctMid,s:.05,p:.1},{id:2,name:"frostbyte",team:3,hp:87,route:routes.ctA,s:.06,p:.55},{id:3,name:"Kessler",team:3,hp:100,route:routes.ctA,s:.045,p:1.2},{id:4,name:"nova_",team:3,hp:64,route:routes.ctB,s:.055,p:.3},{id:5,name:"Halden",team:3,hp:100,route:routes.ctB,s:.04,p:1.6},{id:6,name:"rustik",team:2,hp:42,route:routes.tLong,s:.045,p:.2},{id:7,name:"Vex",team:2,hp:100,route:routes.tLong,s:.05,p:.05},{id:8,name:"m0ss",team:2,hp:91,route:routes.tMid,s:.06,p:.4},{id:9,name:"Drazen",team:2,hp:23,route:routes.tB,s:.048,p:.15},{id:10,name:"quiet1",team:2,hp:100,route:routes.tB,s:.052,p:0}];
function along(r,d){let tot=0;const seg=[];for(let i=1;i<r.length;i++){const l=Math.hypot(r[i][0]-r[i-1][0],r[i][1]-r[i-1][1]);seg.push(l);tot+=l}let left=d*tot;for(let i=0;i<seg.length;i++){if(left<=seg[i]||i===seg.length-1){const f=seg[i]?Math.min(1,left/seg[i]):0;return[r[i][0]+(r[i+1][0]-r[i][0])*f,r[i][1]+(r[i+1][1]-r[i][1])*f]}left-=seg[i]}return r[r.length-1]}
let seq=0;
function mockSnapshot(){
 const t=performance.now()/1000,meta=mapMeta||DUST2;
 const nw=mapImage?mapImage.naturalWidth:1024,nh=mapImage?mapImage.naturalHeight:1024;
 return {status:"Demo data · 10 players",sequence:++seq,map:"de_dust2",players:demoPlayers.map(p=>{
  const c=(t*p.s+p.p)%2,d=c<1?c:2-c,q=along(p.route,d*d*(3-2*d));
  return {id:p.id,name:p.name,team:p.team,health:p.hp,local:!!p.local,
   x:meta.pos_x+q[0]*nw*meta.scale,y:meta.pos_y-q[1]*nh*meta.scale,z:0};
 })};
}

function playerKey(p){return p.id!==undefined?String(p.id):String(p.team)+":"+String(p.name);}
const LEAD_MS=40;
function positionAt(track,now){
 const dur=track.duration||1;
 let t=(now-track.started+LEAD_MS)/dur;
 if(t<0)t=0;
 if(t<=1)return {x:track.from.x+(track.to.x-track.from.x)*t,
                 y:track.from.y+(track.to.y-track.from.y)*t,
                 z:track.from.z+(track.to.z-track.from.z)*t};
 // Extrapolate along the last step, capped at one interval so a stop or a
 // turn can never overshoot by more than a single snapshot gap.
 const k=Math.min(t-1,1);
 return {x:track.to.x+(track.to.x-track.from.x)*k,
         y:track.to.y+(track.to.y-track.from.y)*k,
         z:track.to.z+(track.to.z-track.from.z)*k};
}
function acceptSnapshot(snapshot){
 if(Number.isFinite(snapshot.sequence)&&snapshot.sequence===lastSequence)return;
 const now=performance.now(),mapChanged=snapshot.map!==latest.map;
 const duration=Math.max(10,Math.min(45,lastSnapshotAt?now-lastSnapshotAt:pollMs));
 if(mapChanged)tracks.clear();
 const alive=new Set();
 snapshot.players=snapshot.players.filter(p=>p&&Number.isFinite(p.x)&&Number.isFinite(p.y)&&
   Number.isFinite(p.z)&&Number(p.health)>0).slice(0,64);
 for(const p of snapshot.players){
  const id=playerKey(p),previous=tracks.get(id),to={x:p.x,y:p.y,z:p.z};
  let from=previous?positionAt(previous,now):to;
  // Respawns and teleports should snap instead of sweeping across the map.
  if(Math.hypot(to.x-from.x,to.y-from.y)>512||Math.abs(to.z-from.z)>200)from=to;
  tracks.set(id,{from,to,started:now,duration});alive.add(id);
 }
 for(const id of tracks.keys())if(!alive.has(id))tracks.delete(id);
 latest=snapshot;lastSequence=snapshot.sequence;lastSnapshotAt=now;lastDataAt=Date.now();
}
function animate(now){
 animationFrame=0;
 if(paused||document.hidden)return;
 const frameMs=1000/60,elapsed=now-lastDraw;
 if(elapsed>=frameMs){draw(now);lastDraw=now-elapsed%frameMs;}
 animationFrame=requestAnimationFrame(animate);
}
function startAnimation(){if(!animationFrame&&!paused&&!document.hidden)animationFrame=requestAnimationFrame(animate);}
function refreshActivity(){
 clearTimeout(pollTimer);
 if(paused||document.hidden){
  if(activeRequest)activeRequest.abort();
  cancelAnimationFrame(animationFrame);animationFrame=0;
 }else{
  tracks.clear();lastSequence=null;lastSnapshotAt=0;
  startAnimation();pollTimer=setTimeout(update,0);
 }
 hudAt=0;draw();
}
const images=new Map();
const knownMaps=["de_dust2","de_mirage","de_inferno","de_nuke","de_anubis","de_ancient","de_overpass","de_vertigo","de_train","de_cache","cs_office","cs_italy"];
function validName(raw){
 if(typeof raw!=="string")return "";
 let s=raw.split("/").pop().trim().toLowerCase();
 if(s==="de_inferno_s2")s="de_inferno";
 return /^[a-z0-9_]{2,48}$/.test(s)?s:"";
}
function pretty(id){return id.replace(/^(de_|cs_|ar_)/,"").replace(/_/g," ").replace(/\b\w/g,c=>c.toUpperCase());}
 function setMapOptions(ids){
  const select=$("map"),previous=select.value;
  select.replaceChildren(new Option("Auto (game map)",""));
  for(const name of ids)select.add(new Option(pretty(name),name));
  select.value=previous;
  $("mapbtn").querySelector("span").textContent=select.selectedOptions[0].text;
  const opts=$("mapopts");
  opts.textContent="";
  Array.from(select.options).forEach(function(o){
   const b=document.createElement("button");
   b.textContent=o.text;
   b.dataset.map=o.value;
   if(o.value===select.value)b.classList.add("on");
   opts.appendChild(b);
  });
 }
setMapOptions(knownMaps);
function imageFor(url){
 if(images.has(url))return images.get(url);
 const promise=new Promise(resolve=>{
  const img=new Image();
  img.referrerPolicy="no-referrer";
  img.onload=()=>resolve(img);
  img.onerror=()=>resolve(null);
  img.src=url;
 });
 images.set(url,promise);
 return promise;
}
let catalogBusy=false;
async function loadCatalog(){if(catalogBusy)return;catalogBusy=true;
 let raw=null,base="";
 for(const root of [source,mirror]){
  try{
   const response=await fetch(root+"data/available.json",{cache:"force-cache",referrerPolicy:"no-referrer"});
   if(!response.ok)continue;
   const json=await response.json();
   if(json&&typeof json.maps==="object"){raw=json;base=root;break;}
  }catch(e){}
 }
 if(!raw){catalog=null;catalogBusy=false;mapError="Map library unavailable; check internet access";draw();return;}
 // Keep every path on whichever host actually answered.
 if(base!==source)
  for(const name of Object.keys(raw.maps)){
   const entry=raw.maps[name];
   if(Array.isArray(entry.radar_paths))
    entry.radar_paths=entry.radar_paths.map(p=>typeof p==="string"?p.replace(source,base):p);
  }
 activeSource=base;
 catalog=raw.maps;catalogBusy=false;
 const maps=Object.keys(catalog).filter(name=>Array.isArray(catalog[name].radar_paths)&&catalog[name].radar_info);
 setMapOptions(maps.sort());
 mapRequest="";
 requestMap();
}
function chosenMap(){return validName($("map").value||latest.map||"");}
function levelFor(info){
 const section=info&&info.radar_info&&info.radar_info.verticalsections;
 const local=(latest.players||[]).find(p=>p.local&&Number.isFinite(Number(p.z)));
 if(!local||!section||!section.lower)return "upper";
 const z=Number(local.z),low=section.lower;
 if(Number.isFinite(low.AltitudeMin)&&Number.isFinite(low.AltitudeMax)&&z>=low.AltitudeMin&&z<=low.AltitudeMax)return "lower";
 return "upper";
}
async function requestMap(){
 const map=chosenMap();
 const selection=$("floor").value;
 const info=catalog&&catalog[map];
 const hasLower=!!(info&&Array.isArray(info.radar_paths)&&info.radar_paths.some(s=>s.includes("_lower_")));
 $("floor").disabled=!hasLower;
 $("floorbtn").disabled=!hasLower;
 let floor=selection==="auto"?levelFor(info):selection;
 if(!hasLower)floor="upper";
 $("chipfloor").textContent="· "+(selection==="auto"?"Auto":floor[0].toUpperCase()+floor.slice(1));
 const id=map+"|"+floor;
 if(id===mapRequest)return;
 mapRequest=id;mapMeta=null;mapImage=null;mapError="";
 if(!map){mapError="Waiting for map name; choose a map above to override";draw();return;}
 if(!info||!info.radar_info||!Array.isArray(info.radar_paths)){
  mapError=catalog?"No overview for "+pretty(map):"Loading map library…";
  draw();return;
 }
 const paths=info.radar_paths.filter(x=>typeof x==="string"&&x.startsWith(activeSource));
 let url=null;
 if(floor==="lower"){
  url=paths.find(x=>x.includes("_lower_"));
 }else{
  url=paths.find(x=>!x.includes("_lower_")&&!x.includes("_v1_"));
  if(!url)url=paths.find(x=>!x.includes("_lower_"));
 }
 if(!url){mapError="No "+floor+" overview for "+pretty(map);draw();return;}
 const img=await imageFor(url);
 if(mapRequest!==id)return;
 if(!img){mapError="Unable to load overview for "+pretty(map);draw();return;}
 const transform=info.radar_info;
 if(!Number.isFinite(transform.pos_x)||!Number.isFinite(transform.pos_y)||
    !Number.isFinite(transform.scale)||transform.scale<=0){
  mapError="Map overview coordinates unavailable";draw();return;
 }
 mapMeta=transform;mapImage=img;draw();
}
function point(v,fit){
 if(mapMeta&&mapImage){
  // Source 2 overview offsets are world units per radar pixel.
  // Positions are converted to the loaded image's native dimensions.
  const sx=W/mapImage.naturalWidth,sy=W/mapImage.naturalHeight;
  return {x:(Number(v.x)-mapMeta.pos_x)/mapMeta.scale*sx,
          y:(mapMeta.pos_y-Number(v.y))/mapMeta.scale*sy};
 }
 return {x:W/2+(Number(v.x)-fit.x)*fit.s,y:W/2-(Number(v.y)-fit.y)*fit.s};
}
const clamp=(v,lo,hi)=>Math.min(Math.max(v,lo),hi);
function draw(now=performance.now()){
 if(!ctx)return;
 const people=(latest.players||[]).map(p=>{
  const track=tracks.get(playerKey(p));
  return track?{...p,...positionAt(track,now)}:p;
 });
 ctx.clearRect(0,0,W,W);
 ctx.fillStyle="#171719";ctx.fillRect(0,0,W,W);
 const xs=people.map(p=>Number(p.x)),ys=people.map(p=>Number(p.y));
 const minX=xs.length?Math.min(...xs):0,maxX=xs.length?Math.max(...xs):0;
 const minY=ys.length?Math.min(...ys):0,maxY=ys.length?Math.max(...ys):0;
 const fit={x:(minX+maxX)/2,y:(minY+maxY)/2,s:760/Math.max(1000,maxX-minX,maxY-minY)};
 // Zoomed views track the local player so the dot never leaves the frame.
 const local=people.find(p=>p.local);
 let fx=W/2,fy=W/2;
 if(local){
  const at=point(local,fit);
  if(Number.isFinite(at.x)&&Number.isFinite(at.y)){fx=at.x;fy=at.y;}
 }
 const half=W/(2*zoom);
 fx=clamp(fx,half,W-half);fy=clamp(fy,half,W-half);
 canvas.classList.toggle("following",zoom>1&&!!local);
 $("follow").classList.toggle("on",zoom>1&&!!local);
 ctx.save();
 ctx.translate(W/2,W/2);ctx.scale(zoom,zoom);ctx.translate(-fx,-fy);
 if(mapImage){ctx.drawImage(mapImage,0,0,W,W);}
 else{
  ctx.strokeStyle="#2c303a";ctx.lineWidth=1;
  for(let i=0;i<=W;i+=75){ctx.beginPath();ctx.moveTo(i,0);ctx.lineTo(i,W);ctx.moveTo(0,i);ctx.lineTo(W,i);ctx.stroke();}
 }
 let shown=0;
 for(const p of people){
  if((p.team===3&&!layers.ct)||(p.team===2&&!layers.t))continue;
  const pos=point(p,fit);
  if(!Number.isFinite(pos.x)||!Number.isFinite(pos.y)||pos.x<-80||pos.y<-80||pos.x>W+80||pos.y>W+80)continue;
  shown++;
  ctx.beginPath();ctx.fillStyle=p.team===3?"#7fc8ff":"#ffc75c";
  ctx.shadowColor="#000";ctx.shadowBlur=5;ctx.arc(pos.x,pos.y,8,0,Math.PI*2);ctx.fill();
  ctx.shadowBlur=0;
  if(p.local){ctx.lineWidth=2.5;ctx.strokeStyle="#fff";ctx.stroke();}
  if(layers.names){
   const name=String(p.name||"Player").slice(0,28);
   const label=name+(layers.health?" · "+Math.round(Number(p.health))+" HP":"");
   ctx.font="bold 13px Inter, system-ui";ctx.lineWidth=3;ctx.strokeStyle="#0b0b0d";
   const labW=ctx.measureText(label).width;
   const labX=Math.min(Math.max(pos.x-labW/2,4),Math.max(4,W-labW-4));
   const labY=pos.y-14;
   ctx.lineWidth=3;ctx.strokeStyle="#0b0b0d";
   ctx.strokeText(label,labX,labY);ctx.fillStyle="#f2f2f4";ctx.fillText(label,labX,labY);
  }
 }
 ctx.restore();
 // DOM labels update less often than the animated canvas.
 if(now>=hudAt){
  hudAt=now+80;
  const map=chosenMap();
  $("notice").textContent=mapError||(!mapImage?"No map background loaded — showing player grid":"");
  const lag=lastDataAt?((Date.now()-lastDataAt)/1000).toFixed(1)+"s":"--";
  $("detail").textContent=(map?pretty(map):"Unknown map")+" · "+shown+" players";
  $("fdetail").textContent="last update "+lag;
  $("chipmap").textContent=map?pretty(map):"—";
  $("pcount").textContent=shown+" players";
  const label=paused?"Paused":liveFailure||latest.status||"Connected";
  $("pstatus").textContent=label;
  $("livetext").textContent=paused?"PAUSED":liveFailure?"OFFLINE":"LIVE";
  $("live").className="live"+(paused?" paused":"")+(liveFailure?" bad":"");
  refreshPanel(shown);
 }
}
async function update(){
 if(inFlight||paused||document.hidden)return;
 inFlight=true;
 const started=performance.now(),controller=new AbortController();
 activeRequest=controller;
 const timeout=setTimeout(()=>controller.abort(),300);
 let interval=pollMs;
 try{
  const response=await fetch("/radar/data?key="+encodeURIComponent(key||""),{cache:"no-store",signal:controller.signal});
  if(!response.ok)throw Error("Radar unavailable");
  const snapshot=await response.json();
  if(!snapshot||!Array.isArray(snapshot.players))throw Error("Invalid radar data");
  if(!paused&&!document.hidden){liveFailure="";acceptSnapshot(snapshot);requestMap();}
 }catch(e){
  if(!paused&&!document.hidden){
   // No key means the file was opened directly, not served: fall back to the demo.
   if(!key){liveFailure="";acceptSnapshot(mockSnapshot());requestMap();}
   else liveFailure=e.name==="AbortError"?"Radar update timed out":String(e.message||e);
  }
  interval=key?120:pollMs;
 }finally{
  clearTimeout(timeout);activeRequest=null;inFlight=false;
  if(!paused&&!document.hidden)pollTimer=setTimeout(update,Math.max(10,interval-(performance.now()-started)));
 }
}

/* ---------- panel: built once per tab, then patched in place ---------- */
const LAYER_LABELS={names:"Player names",health:"Health values",ct:"Counter-Terrorists",t:"Terrorists"};
function roster(){
 const list=(latest.players||[]).filter(p=>p&&Number.isFinite(p.x));
 return list.sort((a,b)=>(a.team||9)-(b.team||9)||String(a.name).localeCompare(String(b.name)));
}
function layerRows(){
 return Object.keys(layers).map(k=>`<div class="row"><span>${LAYER_LABELS[k]}</span><span class="sp"></span><button class="tg${layers[k]?" on":""}" data-layer="${k}" aria-pressed="${layers[k]}"></button></div>`).join("");
}
function buildPanel(){
 rosterSig="";
 if(panelTab==="settings"){
  $("panel").innerHTML=`
   <div class="pcard"><div class="phead"><h3>Accent</h3><small>theme</small></div>
    <div class="swatches">${[["#ff0066",1],["#7fc8ff",0],["#a97bff",0],["#5cf2c0",0],["#ffc75c",0],["#ffffff",0]].map(([c,o])=>`<i data-accent="${c}" style="background:${c};${o?"box-shadow:0 0 0 2px #fff":""}"></i>`).join("")}</div>
   </div>
   <div class="pcard grow"><div class="phead"><h3>Surface</h3><small>appearance</small></div>
    <div class="row"><span>Legend</span><span class="sp"></span><button class="tg${showLegend?" on":""}" data-opt="legend"></button></div>
    <div class="row"><span>Compact rows</span><span class="sp"></span><button class="tg${compact?" on":""}" data-opt="compact"></button></div>
    <div class="kv" style="margin-top:auto;border-top:1px solid var(--cardline);padding-top:10px"><span>Build</span><b>radar · local</b></div>
   </div>`;
  return;
 }
 if(panelTab==="overview"){
  $("panel").innerHTML=`
   <div class="pcard"><div class="phead"><h3>Match</h3><small>live</small></div>
    <div class="kv"><span>Map</span><b id="ovMap">—</b></div>
    <div class="kv"><span>Level</span><b id="ovLevel">—</b></div>
    <div class="kv"><span>Counter-Terrorists</span><b id="ovCT" style="color:var(--ct)">0</b></div>
    <div class="kv"><span>Terrorists</span><b id="ovT" style="color:var(--t)">0</b></div>
    <div class="kv"><span>Rendered</span><b id="ovShown">0</b></div>
    <div class="kv"><span>Refresh</span><b>20 Hz</b></div>
   </div>
   <div class="pcard grow"><div class="phead"><h3>Layers</h3><small id="ovCount">4/4</small></div>
    <div id="ovLayers">${layerRows()}</div>
    <div class="kv" style="margin-top:auto;border-top:1px solid var(--cardline);padding-top:10px"><span>Interpolation</span><b>35–100 ms</b></div>
   </div>`;
  refreshPanel(0);
  return;
 }
 if(panelTab==="players"){
  $("panel").innerHTML=`
   <div class="pcard grow"><div class="phead"><h3>Players</h3><small id="plCount">0</small></div>
    <div class="plist" id="plist"></div>
   </div>`;
  refreshPanel(0);
  return;
 }
 $("panel").innerHTML=`
  <div class="pcard grow"><div class="phead"><h3>Layers</h3><small>overlay</small></div>
   ${layerRows()}
   <div class="row"><span>Legend</span><span class="sp"></span><button class="tg${showLegend?" on":""}" data-opt="legend"></button></div>
   <div class="row"><span>Compact rows</span><span class="sp"></span><button class="tg${compact?" on":""}" data-opt="compact"></button></div>
   <div class="phead" style="margin-top:16px"><h3>Zoom</h3><small id="pzoomval">${zoom.toFixed(1)}×</small></div>
   <input class="rng" type="range" min="1" max="2" step=".1" value="${zoom}" id="pzoom" style="--p:${(zoom-1)*100}%" aria-label="Zoom">
   <div class="kv" style="margin-top:8px"><span>Follow local player</span><b>${zoom>1?"on":"zoom in"}</b></div>
  </div>`;
}
function refreshPanel(shown){
 if(panelTab==="settings")return;
 const players=roster();
 if(panelTab==="players"){
  const sig=players.map(p=>`${p.id}:${p.name}:${p.team}:${p.health}`).join("|");
  const count=$("plCount");
  if(count)count.textContent=players.length;
  if(sig===rosterSig)return;
  rosterSig=sig;
  const list=$("plist");
  if(!list)return;
  const top=list.scrollTop;
  list.innerHTML=players.length?players.map(p=>{
    const team=p.team===3?"ct":p.team===2?"t":"x";
    const name=String(p.name||"Player").slice(0,40);
    return `<div class="prow${p.local?" you":""}"><span class="av">${esc(name.charAt(0).toUpperCase())}</span><span class="who"><b>${esc(name)}</b><em>${p.id!==undefined?"#"+esc(p.id):"no id"}</em></span><span class="team ${team}">${p.team===3?"CT":p.team===2?"T":"—"}</span><span class="hp">${Math.round(Number(p.health)||0)} HP</span></div>`;
  }).join(""):`<div class="kv"><span>No players on the server.</span></div>`;
  list.scrollTop=top;
  return;
 }
 if(panelTab!=="overview")return;
 const ct=players.filter(p=>p.team===3).length,t=players.filter(p=>p.team===2).length;
 const set=(id,value)=>{const el=$(id);if(el)el.textContent=value;};
 set("ovMap",chosenMap()?pretty(chosenMap()):"Unknown");
 set("ovLevel",$("chipfloor").textContent.replace("· ",""));
 set("ovCT",ct);set("ovT",t);set("ovShown",shown||0);
 set("ovCount",Object.values(layers).filter(Boolean).length+"/4");
}

/* ---------- controls ---------- */
$("flooropts").innerHTML=["auto","upper","lower"].map(f=>`<button data-floor="${f}">${f[0].toUpperCase()+f.slice(1)}</button>`).join("");
function setLayer(k,v){
 layers[k]=v;
 const pill=document.querySelector(`.pill[data-k="${k}"]`);
 pill.classList.toggle("on",v);
 pill.setAttribute("aria-pressed",String(v));
 const toggle=document.querySelector(`[data-layer="${k}"]`);
 if(toggle){toggle.classList.toggle("on",v);toggle.setAttribute("aria-pressed",String(v));}
 const count=$("ovCount");
 if(count)count.textContent=Object.values(layers).filter(Boolean).length+"/4";
 draw();
}
function closeMenus(){$("mapsel").classList.remove("open");$("floorsel").classList.remove("open");}
document.addEventListener("click",e=>{
 const pill=e.target.closest(".pill[data-k]");
 if(pill){setLayer(pill.dataset.k,!layers[pill.dataset.k]);return;}
 const layer=e.target.closest("[data-layer]");
 if(layer){setLayer(layer.dataset.layer,!layers[layer.dataset.layer]);return;}
 const opt=e.target.closest("[data-opt]");
 if(opt){
  if(opt.dataset.opt==="legend"){showLegend=!showLegend;$("legend").classList.toggle("hidden",!showLegend);}
  if(opt.dataset.opt==="compact"){compact=!compact;document.documentElement.classList.toggle("compact",compact);}
  opt.classList.toggle("on",opt.dataset.opt==="legend"?showLegend:compact);
  return;
 }
 const accent=e.target.closest("[data-accent]");
 if(accent){
  document.querySelectorAll("[data-accent]").forEach(x=>x.style.boxShadow="");
  accent.style.boxShadow="0 0 0 2px #fff";
  document.documentElement.style.setProperty("--accent",accent.dataset.accent);
  return;
 }
 const mapOpt=e.target.closest("[data-map]");
 if(mapOpt){
  $("map").value=mapOpt.dataset.map;
  $("mapbtn").querySelector("span").textContent=mapOpt.textContent;
  closeMenus();mapRequest="";requestMap();return;
 }
 const floorOpt=e.target.closest("[data-floor]");
 if(floorOpt){
  $("floor").value=floorOpt.dataset.floor;
  $("floorbtn").querySelector("span").textContent=floorOpt.textContent;
  closeMenus();mapRequest="";requestMap();return;
 }
 if(e.target.closest("#mapbtn")){$("floorsel").classList.remove("open");$("mapsel").classList.toggle("open");return;}
 if(e.target.closest("#floorbtn")&&!$("floorbtn").disabled){$("mapsel").classList.remove("open");$("floorsel").classList.toggle("open");return;}
 const tab=e.target.closest("[data-tab]");
 if(tab){
  panelTab=tab.dataset.tab;
  document.querySelectorAll("[data-tab]").forEach(b=>b.classList.toggle("on",b===tab));
  buildPanel();
  return;
 }
 if(!e.target.closest(".sel"))closeMenus();
});
document.addEventListener("keydown",e=>{
 if(e.key!=="Escape")return;
 closeMenus();
 if(panelTab==="settings"){
  panelTab="overview";
  document.querySelectorAll("[data-tab]").forEach(b=>b.classList.toggle("on",b.dataset.tab==="overview"));
  buildPanel();
 }
});
document.addEventListener("input",e=>{
 if(e.target.id==="pzoom"){
  setZoom(+e.target.value);
  e.target.style.setProperty("--p",(zoom-1)*100+"%");
  const v=$("pzoomval");if(v)v.textContent=zoom.toFixed(1)+"×";
 }
});
function setZoom(v){
 zoom=clamp(v,1,2);
 $("zoom").value=zoom;
 $("zout").textContent=zoom.toFixed(1)+"×";
 draw();
}
$("zoom").addEventListener("input",e=>setZoom(+e.target.value));
$("zi").addEventListener("click",()=>setZoom(zoom+.1));
$("zo").addEventListener("click",()=>setZoom(zoom-.1));
// Wheel over the map zooms, and the view follows the local dot while zoomed.
canvas.addEventListener("wheel",e=>{e.preventDefault();setZoom(zoom+(e.deltaY<0?.1:-.1));},{passive:false});
function setPaused(v){
 paused=v;
 $("pause").innerHTML=v?'<svg viewBox="0 0 24 24"><path d="M7 4l13 8-13 8z"/></svg><span>Resume</span>':'<svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14"/></svg><span>Pause</span>';
 $("pause").classList.toggle("accent",v);
 $("railpause").innerHTML=v?'<svg viewBox="0 0 24 24"><path d="M7 4l13 8-13 8z"/></svg>':'<svg viewBox="0 0 24 24"><path d="M8 5v14M16 5v14"/></svg>';
 refreshActivity();
}
$("pause").addEventListener("click",()=>setPaused(!paused));
$("railpause").addEventListener("click",()=>setPaused(!paused));
$("retry").addEventListener("click",()=>{images.clear();mapRequest="";mapError="";if(catalog)requestMap();else loadCatalog();});
// Sharing stays disabled until there is a public endpoint. When it lands this
// should copy a shareable link (and publish the token wherever that link lives).
const shareBtn=$("share");
shareBtn.addEventListener("click",()=>{});
document.addEventListener("visibilitychange",refreshActivity);
document.querySelector('[data-tab="overview"]').classList.add("on");
buildPanel();loadCatalog();startAnimation();update();
setInterval(()=>{if(!catalog)loadCatalog();},5000);
</script>
</body>
</html>)HTML";
}
