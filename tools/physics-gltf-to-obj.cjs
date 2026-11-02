// Intentionally restricted to Source 2 Viewer standalone world_physics exports.
// Those buffers retain Source coordinates; the node matrix converts to glTF.
// Reject other placement matrices instead of guessing axis/scale alignment.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const [input,sourceVpk,map,output]=process.argv.slice(2);
if(!input || !sourceVpk || !output || !/^[a-zA-Z0-9_-]{1,96}$/.test(map||''))
    throw Error('Usage: node physics-gltf-to-obj.cjs world_physics.gltf installed-map.vpk map output.obj');
const hash=p=>{
    const digest=crypto.createHash('sha256'),fd=fs.openSync(p,'r'),chunk=Buffer.alloc(1024*1024);
    try {let n;while((n=fs.readSync(fd,chunk,0,chunk.length,null))>0)digest.update(chunk.subarray(0,n));}
    finally {fs.closeSync(fd);}return digest.digest('hex');
};
const sourceBefore=fs.statSync(sourceVpk);
if(sourceBefore.mtimeMs>fs.statSync(input).mtimeMs)throw Error('Installed VPK is newer than physics export');
if(fs.statSync(input).size>16*1024*1024)throw Error('Oversized glTF JSON');
const gltf=JSON.parse(fs.readFileSync(input,'utf8'));
if(!/^Source 2 Viewer 20\.1\./.test(gltf.asset?.generator||'') || gltf.asset.version!=='2.0')
    throw Error('Exporter version not validated; inspect physics coordinate conversion before upgrading');
if(gltf.scenes?.length!==1 || gltf.scenes[0].name!=='world_physics.vmdl_c' ||
    gltf.scenes[0].nodes?.length!==gltf.nodes?.length ||
    new Set(gltf.scenes[0].nodes).size!==gltf.nodes.length ||
    gltf.scenes[0].nodes.some(i=>!Number.isInteger(i)||i<0||i>=gltf.nodes.length))
    throw Error('Expected standalone world_physics export');
const dir=path.dirname(path.resolve(input));
const buffers=gltf.buffers.map(b=>{
    if(!/^[a-zA-Z0-9_.-]+\.bin$/.test(b.uri))throw Error('Unsafe glTF buffer path');
    if(b.byteLength>1024*1024*1024)throw Error('Oversized physics buffer');
    const data=fs.readFileSync(path.join(dir,b.uri));
    if(data.length!==b.byteLength)throw Error('Buffer size mismatch');return data;
});
function accessor(index,type) {
    const a=gltf.accessors[index],v=gltf.bufferViews[a?.bufferView];
    if(!a || !v || a.sparse || a.normalized || a.type!==type)throw Error('Unsupported accessor');
    const n=type==='VEC3'?3:1;
    const bytes={5126:4,5125:4,5123:2}[a.componentType];
    if(!bytes || (type==='VEC3' && a.componentType!==5126) ||
        (type==='SCALAR' && a.componentType===5126) || !Number.isInteger(a.count) || a.count<1 || a.count>36000000)
        throw Error('Unsupported component/count');
    const data=buffers[v.buffer],start=(v.byteOffset||0)+(a.byteOffset||0),stride=v.byteStride||bytes*n;
    if(stride<bytes*n || start<0 || start+(a.count-1)*stride+bytes*n>(v.byteOffset||0)+v.byteLength ||
        start+(a.count-1)*stride+bytes*n>data.length)throw Error('Accessor bounds');
    return {count:a.count,get(i,j=0) {
        if(i<0 || i>=a.count)throw Error('Index bounds');
        const at=start+i*stride+j*bytes;
        return a.componentType===5126?data.readFloatLE(at):bytes===2?data.readUInt16LE(at):data.readUInt32LE(at);
    }};
}
const expected=[0,0,0.0254,0,0.0254,0,0,0,0,0.0254,0,0,0,0,0,1];
let vertices=0,triangles=0,skipped=[];const groups=[],unique=new Map();
fs.mkdirSync(path.dirname(path.resolve(output)),{recursive:true});
const temp=output+'.pending',fd=fs.openSync(temp,'w');
try {
    fs.writeSync(fd,'# Source 2 world physics, Source coordinates, filtered static grenade obstacles\n');
    for(const node of gltf.nodes) {
        if(node.children?.length || !node.matrix || node.matrix.length!==16 ||
            node.matrix.some((x,i)=>!Number.isFinite(x)||Math.abs(x-expected[i])>0.000001))
            throw Error('Unexpected placement: refusing unverified OBJ alignment');
        const tags=node.extras?.InteractAs;
        if(!Array.isArray(tags))throw Error('Missing collision tags');
        // Player/NPC clip and trigger volumes must not become grenade walls.
        const solid=tags.includes('solid') || tags.includes('csgo_grenadeclip');
        const excluded=tags.some(t=>['trigger','water','sky'].includes(t));
        const known=tags.every(t=>['passbullets','ladder'].includes(t));
        if(excluded || (!solid && !known)) {
            skipped.push({name:node.name,tags});continue;
        }
        const mesh=gltf.meshes[node.mesh];
        if(!mesh)throw Error('Missing physics mesh');
        groups.push({name:node.name,tags,surface:node.extras.SurfaceProperty});
        for(const primitive of mesh.primitives) {
            if((primitive.mode??4)!==4)throw Error('Expected triangle list');
            const pos=accessor(primitive.attributes.POSITION,'VEC3'),idx=accessor(primitive.indices,'SCALAR');
            if(idx.count%3)throw Error('Partial triangle');
            if(triangles+idx.count/3>12000000)throw Error('Mesh size limit');
            let lines=[];const remap=new Uint32Array(pos.count);
            for(let i=0;i<pos.count;i++) {
                const p=[pos.get(i,0),pos.get(i,1),pos.get(i,2)];
                if(p.some(v=>!Number.isFinite(v)||Math.abs(v)>200000))throw Error('Invalid Source coordinates');
                const key=p.join(' ');let vertex=unique.get(key);
                if(vertex===undefined) {
                    if(vertices>=6000000)throw Error('Unique vertex limit');
                    vertex=++vertices;unique.set(key,vertex);lines.push('v '+key+'\n');
                }
                remap[i]=vertex;
                if(lines.length===4096){fs.writeSync(fd,lines.join(''));lines=[];}
            }
            fs.writeSync(fd,lines.join(''));lines=[];
            for(let i=0;i<idx.count;i+=3) {
                const face=[idx.get(i),idx.get(i+1),idx.get(i+2)];
                if(face.some(v=>v>=pos.count))throw Error('Bad physics index');
                lines.push('f '+face.map(v=>remap[v]).join(' ')+'\n');
                if(lines.length===4096){fs.writeSync(fd,lines.join(''));lines=[];}
            }
            fs.writeSync(fd,lines.join(''));triangles+=idx.count/3;
        }
    }
} finally {fs.closeSync(fd);}
if(!triangles)throw Error('No accepted collision triangles');
const sourceHash=hash(sourceVpk),sourceAfter=fs.statSync(sourceVpk);
if(sourceAfter.size!==sourceBefore.size || sourceAfter.mtimeMs!==sourceBefore.mtimeMs)throw Error('Source VPK changed during conversion');
const manifest={version:1,map,geometry:'source2_physics',exporter:gltf.asset.generator,
    resource:`maps/${map}/world_physics.vmdl_c`,source_vpk_sha256:sourceHash,
    obj_sha256:hash(temp),world_from_obj:[1,0,0,0,0,1,0,0,0,0,1,0],vertices,triangles,
    groups,skipped,limitations:'Static world only; sky/player/NPC clips excluded; moving/breakable entities not updated; sphere hull and uniform bounce coefficients approximate'};
fs.renameSync(temp,output);
fs.writeFileSync(output+'.json.pending',JSON.stringify(manifest,null,2)+'\n');
fs.renameSync(output+'.json.pending',output+'.json');
console.log(JSON.stringify({map,vertices,triangles,groups:groups.length,skipped,output},null,2));
