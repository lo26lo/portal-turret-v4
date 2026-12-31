// Outil PC facultatif. Les ressources prêtes à compiler sont déjà dans src.
const path=require('path'),fs=require('fs'),sharp=require('sharp'),{spawnSync}=require('child_process');
const dir=path.resolve(process.argv[2]||'Clips');
const target=path.resolve(__dirname,'../OeilTourelle/src');
const cache=path.resolve(process.argv[3]||'cache');
fs.mkdirSync(cache,{recursive:true});
const files=fs.readdirSync(dir).filter(x=>/^\d\d-.*\.mp4$/.test(x)).sort();
const assert=require('assert');
assert.equal(files.length,37);
const W=192, step=W*W*3,budget=7240000;
const jobs=[];
function run(name,args){
 const proc=spawnSync(name,args,{maxBuffer:4e7});
 if(proc.status)throw Error(proc.stderr.toString());
 return proc.stdout
}
async function encode(file,i){
 let name=path.join(dir,file);
 let count=parseInt(run('ffprobe',['-v','error','-select_streams','v:0','-show_entries','stream=nb_frames','-of','csv=p=0',name]).toString(),10);
 let frames=Math.ceil(count/2);
 const pixels=run('ffmpeg',['-v','error','-threads','1','-i',name,'-vf','select=not(mod(n\\,2)),crop=432:432:17:17:exact=1,scale=192:192:flags=lanczos','-fps_mode','passthrough','-pix_fmt','rgb24','-f','rawvideo','pipe:1']);
 assert.equal(pixels.length,frames*step);
 const score=[],sizes=[];
 for(let n=0;n<frames;n++){
  let v=pixels.subarray(n*step,(n+1)*step);
  const jpg=await sharp(v,{raw:{width:W,height:W,channels:3}}).jpeg({quality:61,optimiseCoding:false,chromaSubsampling:'4:2:0',progressive:false}).toBuffer();
  fs.writeFileSync(path.join(cache,i+'_'+n+'.jpg'),jpg);sizes.push(jpg.length);
  let err=0;
  if(n){
   for(let k=0;k<step;k+=4){let q=Math.abs(v[k]-pixels[(n-1)*step+k]);if(q>8)err+=(q-8)}
  }
  score.push(err/(step/4))
 }
 const obj={file,count,sizes,score};
 fs.writeFileSync(path.join(cache,i+'.json'),JSON.stringify(obj));return obj;
}
function assemble(name,payload){
 const rows=['.section .rodata.'+name+',"a",@progbits','.balign 4','.global '+name,name+':'];
 for(let j=0;j<payload.length;j+=64)rows.push('.byte '+payload.subarray(j,j+64).join(','));
 rows.push('.balign 4','');
 // La banque des clips va dans banque_images.h, incluse par images.S (sauf la variante FILM_ESSAI).
 fs.writeFileSync(path.join(target,name==='images'?'banque_images.h':name+'.S'),rows.join('\n'));
}
(async()=>{
 for(let i=1;i<=37;i++){
  let f=path.join(cache,i+'.json');
  let info=fs.existsSync(f)?JSON.parse(fs.readFileSync(f,'utf8')):await encode(files[i-1],i);
  console.log(i,info.file,info.count);jobs.push(info)
 }
 const rd=(i,n)=>fs.readFileSync(path.join(cache,(i+1)+'_'+n+'.jpg'));
 const first=rd(0,0),len=first.indexOf(Buffer.from([0xff,0xda]))+14;
 assert(len>400&&len<700);
 const head=first.subarray(0,len);
 // On conserve toujours la première image, puis on subdivise les intervalles
 // les plus mobiles. La durée exacte reste indépendante du nombre d'images.
 let slots=jobs.map(j=>[0]),used=jobs.reduce((s,j)=>s+j.sizes[0]-len,0);
 while(used<budget){
  let best=-1,who,pos;
  jobs.forEach(({score,sizes},i)=>{
   if(i<2)return; let acc=0,begin=0;
   for(let end=1;end<=score.length;end++){
    if(end!==score.length&&!slots[i].includes(end))continue;
    if(end-begin>1){
     let energy=0;
     for(let k=begin+1;k<end;k++)energy+=Math.pow(score[k]+.035,.44);
     const w=energy*(end-begin)**.25/Math.pow(sizes[Math.floor((end+begin)/2)]-len,.32);
     if(w>best){best=w;who=i;let mid=0;
      for(let k=begin+1;k<end;k++){mid+=Math.pow(score[k]+.035,.44);if(mid>=energy/2){pos=k;break}}
     }
    }
    begin=end
   }
  });
  if(best<0)break;
  let sz=jobs[who].sizes[pos]-len;
  if(used+sz>budget)break;
  used+=sz;slots[who].push(pos)
 }
 const chunks=[head],index=[],clips=[];let size=len;
 jobs.forEach((job,i)=>{
  const a=slots[i].sort((a,b)=>a-b);
  clips.push('{'+[Math.round(job.count*1000/60),index.length,a.length,'"'+job.file.slice(3,-4)+'"'].join(',')+'}');
  a.forEach(n=>{
   const jpeg=rd(i,n);assert(jpeg.subarray(0,len).equals(head));
   const body=jpeg.subarray(len);index.push('{'+[size,body.length,Math.round(n*1000/30)].join(',')+'}');chunks.push(body);size+=body.length;
  })
 });
 let bank=Buffer.concat(chunks);
 console.log('Images',index.length,'total',bank.length,'entete',len,'par clip',slots.map(x=>x.length));
 fs.writeFileSync(path.join(cache,'images.bin'),bank);
 assemble('images',bank);
 fs.writeFileSync(path.join(target,'catalogue.h'),`#pragma once
#include <stdint.h>
extern "C" const uint8_t images[];
struct Plan {uint32_t offset; uint16_t taille, debut;};
struct Clip {uint16_t duree, premier, nombre; const char *nom;};
constexpr unsigned ENTETE=${len}, CAPACITE=${Math.max(...jobs.flatMap(j=>j.sizes))};
constexpr Clip catalogue[]={{0,0,0,"direct"},\n${clips.join(',\n')}};
constexpr Plan photos[]={\n${index.join(',\n')}};
`);
})().catch(e=>{console.error(e);process.exit(1)});
