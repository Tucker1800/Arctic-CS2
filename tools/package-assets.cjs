// Build the companion package uploaded in Administration > Updates > Supporting files.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'..');
const output=path.resolve(process.argv[2]||path.join(root,'out','CS2.arctic-assets'));
const files=[];
function walk(relative) {
    for(const e of fs.readdirSync(path.join(root,relative),{withFileTypes:true}).sort((a,b)=>a.name.localeCompare(b.name))) {
        const name=relative+'/'+e.name;
        if(e.isSymbolicLink())throw Error('Asset links are not supported: '+name);
        if(e.isDirectory())walk(name);
        else if(e.isFile()&&/\.(png|image|json|md|tsv|ttf|txt)$/i.test(e.name)&&!e.name.startsWith('.')) {
            if(!/^[A-Za-z0-9_. /-]+$/.test(name)||name.length>220)throw Error('Unsupported asset path: '+name);
            const data=fs.readFileSync(path.join(root,name));
            if(data.length>32*1024*1024)throw Error('Asset is too large: '+name);
            files.push({path:name,data,sha256:crypto.createHash('sha256').update(data).digest('hex')});
        }
    }
}
for(const folder of ['assets','Fonts','catalogue'])walk(folder);
const index=Buffer.from(JSON.stringify(files.map(({path,data,sha256})=>({path,size:data.length,sha256}))));
const header=Buffer.alloc(12);header.write('ARCTIC1\n');header.writeUInt32LE(index.length,8);
const bytes=Buffer.concat([header,index,...files.map(f=>f.data)]);
if(bytes.length>128*1024*1024||index.length>2*1024*1024||files.length>10000)throw Error('Asset package exceeds supported limits.');
fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,bytes);
console.log(`${files.length} files, ${bytes.length} bytes: ${output}`);
