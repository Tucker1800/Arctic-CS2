const fs=require('node:fs'),path=require('node:path'),os=require('node:os'),cp=require('node:child_process');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'arctic-physics-test-'));
const converter=path.resolve(__dirname,'../tools/physics-gltf-to-obj.cjs');
const source=path.join(dir,'de_test.vpk'),input=path.join(dir,'world_physics.gltf'),out=path.join(dir,'de_test.obj');
fs.writeFileSync(source,'synthetic test source');
const bytes=Buffer.alloc(42);
[0,0,0,10,0,0,0,10,0].forEach((x,i)=>bytes.writeFloatLE(x,i*4));
[0,1,2].forEach((x,i)=>bytes.writeUInt16LE(x,36+i*2));
fs.writeFileSync(path.join(dir,'world.bin'),bytes);
const matrix=[0,0,0.0254,0,0.0254,0,0,0,0,0.0254,0,0,0,0,0,1];
const base={asset:{generator:'Source 2 Viewer 20.1.0.0',version:'2.0'},
    scenes:[{name:'world_physics.vmdl_c',nodes:[0]}],
    nodes:[{name:'physics_group',matrix,mesh:0,extras:{InteractAs:[],SurfaceProperty:'concrete'}}],
    meshes:[{primitives:[{attributes:{POSITION:0},indices:1}]}],buffers:[{uri:'world.bin',byteLength:42}],
    bufferViews:[{buffer:0,byteOffset:0,byteLength:36},{buffer:0,byteOffset:36,byteLength:6}],
    accessors:[{bufferView:0,componentType:5126,count:3,type:'VEC3'},
        {bufferView:1,componentType:5123,count:3,type:'SCALAR'}]};
let checks=0;
function run(change,expected,label) {
    const g=JSON.parse(JSON.stringify(base));change(g);fs.writeFileSync(input,JSON.stringify(g));
    const r=cp.spawnSync(process.execPath,[converter,input,source,'de_test',out],{encoding:'utf8'});
    ++checks;if((r.status===0)!==expected)throw Error(label+': '+r.stderr);
}
run(()=>{},true,'source aligned export');
const obj=fs.readFileSync(out,'utf8'),manifest=JSON.parse(fs.readFileSync(out+'.json','utf8'));
if(!obj.includes('v 10 0 0') || !obj.includes('f 1 2 3') || manifest.triangles!==1)throw Error('Source coordinates changed');
++checks;
run(g=>g.nodes[0].extras.InteractAs=['csgo_grenadeclip'],true,'grenade clip retained');
run(g=>g.nodes[0].extras.InteractAs=['passbullets'],true,'grenade solid passbullets retained');
run(g=>g.nodes[0].extras.InteractAs=['blocklight','blocksound','solid'],true,'solid world barriers retained');
run(g=>g.nodes[0].extras.InteractAs=['blocksound'],false,'sound-only geometry excluded');
run(g=>g.nodes[0].extras.InteractAs=['playerclip','npcclip'],false,'player clip excluded');
run(g=>g.nodes[0].extras.InteractAs=['trigger'],false,'trigger excluded');
run(g=>g.nodes[0].extras.InteractAs=['sky'],false,'sky excluded');
run(g=>g.nodes[0].matrix[12]=1,false,'unexpected placement rejected');
run(g=>g.asset.generator='Other exporter',false,'unverified exporter rejected');
run(g=>g.buffers[0].uri='../outside.bin',false,'buffer traversal rejected');
run(g=>g.accessors[0].count=3000001,false,'vertex count bounded');
run(g=>g.accessors[0].count=4,false,'accessor out of bounds rejected');
run(g=>g.meshes[0].primitives[0].mode=5,false,'triangle strips rejected');
run(g=>delete g.nodes[0].extras.InteractAs,false,'unknown collision classification rejected');
run(g=>g.scenes[0].nodes=[],false,'unbound scene rejected');
console.log('PASS '+checks+' converter checks');
