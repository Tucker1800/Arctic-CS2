#pragma once
namespace browser_radar {
inline constexpr const char* Page = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Arctic Radar</title>
<style>body{margin:0;background:#15171b;color:#e5e7eb;font:15px system-ui}main{max-width:900px;margin:24px auto;padding:16px}header{display:flex;justify-content:space-between;margin-bottom:14px}canvas{width:100%;aspect-ratio:1;background:#1c1f26;border:1px solid #4b5563;border-radius:12px}span{color:#9ca3af}</style></head>
<body><main><header><b>ARCTIC · Live Radar</b><span id="status">Connecting…</span></header>
<canvas id="radar" width="900" height="900"></canvas><p><span>Top-down player positions · Blue CT · Amber T · Outlined local player</span></p></main>
<script>
const c=document.getElementById('radar'),g=c.getContext('2d'),status=document.getElementById('status');
const key=new URLSearchParams(location.search).get('key');
async function update(){try{
 const r=await fetch('/radar/data?key='+encodeURIComponent(key),{cache:'no-store'});
 if(!r.ok)throw Error('Radar unavailable');
 const s=await r.json();g.clearRect(0,0,900,900);
 g.strokeStyle='#252932';for(let n=0;n<=900;n+=50){g.beginPath();g.moveTo(n,0);g.lineTo(n,900);g.moveTo(0,n);g.lineTo(900,n);g.stroke()}
 const p=s.players||[];status.textContent=s.status;
 if(p.length){const xs=p.map(v=>v.x),ys=p.map(v=>v.y),minX=Math.min(...xs),maxX=Math.max(...xs),minY=Math.min(...ys),maxY=Math.max(...ys);
 const scale=780/Math.max(1000,maxX-minX,maxY-minY),cx=(minX+maxX)/2,cy=(minY+maxY)/2;
 for(const v of p){const x=450+(v.x-cx)*scale,y=450-(v.y-cy)*scale;g.fillStyle=v.team===3?'#52acff':'#f3ba59';g.beginPath();g.arc(x,y,7,0,Math.PI*2);g.fill();if(v.local){g.strokeStyle='#fff';g.lineWidth=2;g.stroke()}g.font='13px system-ui';g.fillText(v.name+' · '+v.health+' HP',x+11,y-7)}}
}catch(e){status.textContent=e.message;g.clearRect(0,0,900,900)}finally{setTimeout(update,200)}}update();
</script></body></html>)HTML";
}
