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
<title>Arctic · Live Radar</title>
<style>
:root{color-scheme:dark;--bg:#0f1014;--panel:#1b1c22;--line:#353640;--text:#f3f3f5;--muted:#a3a3af;--accent:#ff0066}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:14px/1.4 system-ui,-apple-system,Segoe UI,sans-serif}
main{width:min(100%,1030px);margin:0 auto;padding:18px}
header{display:flex;align-items:center;justify-content:space-between;gap:16px;padding:8px 0 15px;border-bottom:1px solid var(--line);margin-bottom:16px}
.brand{font-weight:750;letter-spacing:.12em;font-size:16px}.brand span{color:var(--accent)}.eyebrow{font-size:11px;letter-spacing:.14em;color:var(--muted);margin-top:4px}
#status{color:var(--muted);font-size:12px;text-align:right;max-width:54%}
.toolbar{display:flex;align-items:end;flex-wrap:wrap;gap:10px;margin-bottom:13px}
.control{display:flex;flex-direction:column;gap:4px;color:var(--muted);font-size:11px;min-width:110px}
select,button,input[type=range]{accent-color:var(--accent)}
select,button{background:#22232b;border:1px solid #3c3e48;border-radius:8px;color:var(--text);padding:8px 10px;font:inherit}
select{min-width:136px;max-width:190px}button{cursor:pointer}button:hover{border-color:#77717a}
button:disabled,select:disabled{opacity:.5;cursor:not-allowed}
.check{display:flex;align-items:center;gap:7px;min-height:35px;white-space:nowrap;font-size:12px;color:var(--muted)}
input[type=checkbox]{accent-color:var(--accent)}
.range{min-width:112px}input[type=range]{width:110px;margin:9px 0}
#zoomValue{font-size:11px;color:var(--muted)}
.radarbox{position:relative;overflow:hidden;border-radius:12px;border:1px solid var(--line);background:#171920}
canvas{width:100%;height:auto;aspect-ratio:1/1;display:block}
.note{position:absolute;left:12px;bottom:12px;max-width:calc(100% - 24px);background:rgba(14,15,19,.86);color:#d0d0d6;border:1px solid #41424e;border-radius:7px;padding:7px 10px;font-size:12px;pointer-events:none}
.note:empty{display:none}
footer{display:flex;justify-content:space-between;gap:12px;flex-wrap:wrap;padding-top:12px;color:var(--muted);font-size:12px}
.legend{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
.dot{display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:5px}
.ct{background:#52acff}.t{background:#f3ba59}.local{border:2px solid #fff}
@media(max-width:600px){main{padding:10px}.toolbar{gap:7px}header{align-items:flex-start}select{min-width:112px}}
</style>
</head>
<body>
<main>
<header>
 <div><div class="brand">ARCTIC <span>RADAR</span></div><div class="eyebrow">LOCAL LIVE OVERVIEW</div></div>
 <div id="status" role="status">Connecting…</div>
</header>
<div class="toolbar">
 <label class="control">Map<select id="map"><option value="">Auto (game map)</option></select></label>
 <label class="control">Level<select id="floor"><option value="auto">Auto</option><option value="upper">Upper</option><option value="lower">Lower</option></select></label>
 <label class="control range">Zoom <span id="zoomValue">1.0×</span><input type="range" id="zoom" min="1" max="2" step=".1" value="1"></label>
 <label class="check"><input id="names" type="checkbox" checked> Names</label>
 <label class="check"><input id="health" type="checkbox" checked> Health</label>
 <label class="check"><input id="ct" type="checkbox" checked> CT</label>
 <label class="check"><input id="t" type="checkbox" checked> T</label>
 <button type="button" id="pause">Pause</button>
 <button type="button" id="reload">Retry map</button>
</div>
<div class="radarbox">
 <canvas id="radar" width="900" height="900" aria-label="Top-down radar with team player positions"></canvas>
 <div class="note" id="notice">Waiting for map data…</div>
</div>
<footer>
 <div class="legend"><span><i class="dot ct"></i>Counter-Terrorists</span><span><i class="dot t"></i>Terrorists</span><span><i class="dot local"></i>Local player</span></div>
 <span id="detail">Waiting for live player positions</span>
</footer>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
const canvas=$("radar"),ctx=canvas.getContext("2d",{alpha:false});
const key=new URLSearchParams(location.search).get("key");
const W=900,source="https://raw.githubusercontent.com/MurkyYT/cs2-map-icons/main/";
let catalog=null,mapRequest="",mapMeta=null,mapImage=null,mapError="";
let latest={status:"Waiting for live player positions",players:[],map:""};
let paused=false,lastDataAt=0,liveFailure="";
const pollMs=50,tracks=new Map();
let lastSequence=null,lastSnapshotAt=0,hudAt=0;
let pollTimer=0,inFlight=false,activeRequest=null,animationFrame=0,lastDraw=0;
function playerKey(p){return p.id!==undefined?String(p.id):String(p.team)+":"+String(p.name);}
function positionAt(track,now){
 const t=Math.max(0,Math.min(1,(now-track.started)/track.duration));
 return {x:track.from.x+(track.to.x-track.from.x)*t,
         y:track.from.y+(track.to.y-track.from.y)*t,
         z:track.from.z+(track.to.z-track.from.z)*t};
}
function acceptSnapshot(snapshot){
 if(Number.isFinite(snapshot.sequence)&&snapshot.sequence===lastSequence)return;
 const now=performance.now(),mapChanged=snapshot.map!==latest.map;
 const duration=Math.max(35,Math.min(100,lastSnapshotAt?now-lastSnapshotAt:pollMs));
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
async function loadCatalog(){
 try{
  const response=await fetch(source+"data/available.json",{cache:"force-cache",referrerPolicy:"no-referrer"});
  if(!response.ok)throw Error("Map catalogue unavailable");
  const raw=await response.json();
  if(!raw||typeof raw.maps!=="object")throw Error("Invalid map catalogue");
  catalog=raw.maps;
  const maps=Object.keys(catalog).filter(name=>Array.isArray(catalog[name].radar_paths)&&catalog[name].radar_info);
  setMapOptions(maps.sort());
  mapRequest="";
  requestMap();
 }catch(e){catalog=null;mapError="Map library unavailable; check internet access";draw();}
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
 let floor=selection==="auto"?levelFor(info):selection;
 if(!hasLower)floor="upper";
 const id=map+"|"+floor;
 if(id===mapRequest)return;
 mapRequest=id;mapMeta=null;mapImage=null;mapError="";
 if(!map){mapError="Waiting for map name; choose a map above to override";draw();return;}
 if(!info||!info.radar_info||!Array.isArray(info.radar_paths)){
  mapError=catalog?"No overview for "+pretty(map):"Loading map library…";
  draw();return;
 }
 const paths=info.radar_paths.filter(x=>typeof x==="string"&&x.startsWith(source));
 const url=floor==="lower"?paths.find(x=>x.includes("_lower_")):
    paths.find(x=>!x.includes("_lower_")&&!x.includes("_v1_"))||paths.find(x=>!x.includes("_lower_"));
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
function draw(now=performance.now()){
 if(!ctx)return;
 const people=(latest.players||[]).map(p=>{
  const track=tracks.get(playerKey(p));
  return track?{...p,...positionAt(track,now)}:p;
 });
 ctx.clearRect(0,0,W,W);
 ctx.fillStyle="#1a1d24";ctx.fillRect(0,0,W,W);
 const zoom=Number($("zoom").value)||1;
 ctx.save();ctx.translate(W/2,W/2);ctx.scale(zoom,zoom);ctx.translate(-W/2,-W/2);
 if(mapImage){ctx.drawImage(mapImage,0,0,W,W);}
 else{
  ctx.strokeStyle="#2c303a";ctx.lineWidth=1;
  for(let i=0;i<=W;i+=75){ctx.beginPath();ctx.moveTo(i,0);ctx.lineTo(i,W);ctx.moveTo(0,i);ctx.lineTo(W,i);ctx.stroke();}
 }
 const xs=people.map(p=>Number(p.x)),ys=people.map(p=>Number(p.y));
 const minX=xs.length?Math.min(...xs):0,maxX=xs.length?Math.max(...xs):0;
 const minY=ys.length?Math.min(...ys):0,maxY=ys.length?Math.max(...ys):0;
 const fit={x:(minX+maxX)/2,y:(minY+maxY)/2,s:760/Math.max(1000,maxX-minX,maxY-minY)};
 let shown=0;
 for(const p of people){
  if((p.team===3&&!$("ct").checked)||(p.team===2&&!$("t").checked))continue;
  const pos=point(p,fit);
  if(!Number.isFinite(pos.x)||!Number.isFinite(pos.y)||pos.x<-50||pos.y<-50||pos.x>950||pos.y>950)continue;
  shown++;
  ctx.beginPath();ctx.fillStyle=p.team===3?"#52acff":"#f3ba59";
  ctx.shadowColor="#000";ctx.shadowBlur=5;ctx.arc(pos.x,pos.y,8,0,Math.PI*2);ctx.fill();
  ctx.shadowBlur=0;
  if(p.local){ctx.lineWidth=2.5;ctx.strokeStyle="#fff";ctx.stroke();}
  if($("names").checked){
   const name=String(p.name||"Player").slice(0,28);
   const label=name+($("health").checked?" · "+Math.round(Number(p.health))+" HP":"");
   ctx.font="bold 13px system-ui";ctx.lineWidth=3;ctx.strokeStyle="#111217";
   ctx.strokeText(label,pos.x+12,pos.y-8);ctx.fillStyle="#f5f5f6";ctx.fillText(label,pos.x+12,pos.y-8);
  }
 }
 ctx.restore();
 // DOM labels update less often than the animated canvas.
 if(now>=hudAt){
  hudAt=now+250;
  const map=chosenMap();
  $("notice").textContent=mapError||(!mapImage?"No map background loaded — showing player grid":"");
  const lag=lastDataAt?((Date.now()-lastDataAt)/1000).toFixed(1)+"s":"--";
  $("detail").textContent=(map?pretty(map):"Unknown map")+" · "+shown+" players · last update "+lag;
  $("status").textContent=paused?"Paused":liveFailure||latest.status||"Connected";
 }
}
async function update(){
 if(inFlight||paused||document.hidden)return;
 inFlight=true;
 const started=performance.now(),controller=new AbortController();
 activeRequest=controller;
 const timeout=setTimeout(()=>controller.abort(),800);
 let interval=pollMs;
 try{
  const response=await fetch("/radar/data?key="+encodeURIComponent(key||""),{cache:"no-store",signal:controller.signal});
  if(!response.ok)throw Error("Radar unavailable");
  const snapshot=await response.json();
  if(!snapshot||!Array.isArray(snapshot.players))throw Error("Invalid radar data");
  if(!paused&&!document.hidden){liveFailure="";acceptSnapshot(snapshot);requestMap();}
 }catch(e){
  if(!paused&&!document.hidden)liveFailure=e.name==="AbortError"?"Radar update timed out":String(e.message||e);
  interval=250;
 }finally{
  clearTimeout(timeout);activeRequest=null;inFlight=false;
  if(!paused&&!document.hidden)pollTimer=setTimeout(update,Math.max(10,interval-(performance.now()-started)));
 }
}
$("map").addEventListener("change",()=>{mapRequest="";requestMap();});
$("floor").addEventListener("change",()=>{mapRequest="";requestMap();});
$("zoom").addEventListener("input",()=>{$("zoomValue").textContent=Number($("zoom").value).toFixed(1)+"×";draw();});
for(const id of ["names","health","ct","t"])$(id).addEventListener("change",()=>draw());
$("pause").addEventListener("click",()=>{paused=!paused;$("pause").textContent=paused?"Resume":"Pause";refreshActivity();});
$("reload").addEventListener("click",()=>{images.clear();mapRequest="";mapError="";requestMap();});
document.addEventListener("visibilitychange",refreshActivity);
loadCatalog();startAnimation();update();
</script>
</body>
</html>)HTML";
}
