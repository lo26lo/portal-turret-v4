// Trois couches mobiles issues de la même géométrie que le simulateur.
const {chromium}=require('playwright'),fs=require('fs'),path=require('path');
(async()=>{
const browser=await chromium.launch({executablePath:process.env.CHROME||'/usr/bin/chromium',args:['--no-sandbox','--disable-gpu']});
try{
const page=await browser.newPage();
await page.addScriptTag({content:fs.readFileSync(path.join(__dirname,'dessin.js'),'utf8')});
const data=await page.evaluate(()=>{
 const a=document.createElement('canvas'),b=document.createElement('canvas');
 const image=(n,draw)=>{
  a.width=a.height=2*n;b.width=b.height=n;
  const c=a.getContext('2d'),dest=b.getContext('2d');
  c.setTransform(2,0,0,2,n,n);
  draw(new Plume(c));
  dest.drawImage(a,0,0,n,n);
  const p=dest.getImageData(0,0,n,n).data;
  let bytes=[],nb=0,prev=-1;
  const stop=()=>{if(nb)bytes.push(nb,prev&255,prev>>8)};
  for(let i=0;i<p.length;i+=4){
   const pix=(p[i]>>3)<<11|(p[i+1]>>2)<<5|p[i+2]>>3;
   if(prev!==pix||nb===255){stop();prev=pix;nb=0}nb++;
  }
  stop();return bytes
 }
 const iris=image(466,o=>{
  o.path('M-235 -235h470v470h-470Z','#101115');
  rayons(o,neutral());fog(o,154,0,0,cfg.led,.61);
  fog(o,73,0,0,cfg.led,.85)
 });
 const verre=image(144,o=>{
  o.path('M-72 -72h144v144h-144Z','#100e0e');
  lens(o,neutral())
 });
 const blancCoque=image(466,o=>{
  const col=cfg.lid;
  const shell=o.rad(-79,-155,375,[[0,mix(col,'#ffffff',.7)],[.25,mix(col,'#fffefb',.50)],[.53,mix(col,'#252629',.035)],[.83,mix(col,'#34383e',.17)],[.98,mix(col,'#2f3b49',.51)],[1,mix(col,'#2f3947',.67)]]);
  o.path('M-235 -235h470v470h-470Z',shell);
  const dark=mix(col,'#222e35',.47);
  for(let i=-1;i<2;i++)line(o,'M'+(i*10-4)+' -169 l7 -14',dark,3);
  line(o,'M-61 178H61',dark,1.45);line(o,'M-12 178H12','#303a3f',6)
 });
 return [iris,verre,blancCoque]
});
const sizes=data.map(a=>a.length),blob=Buffer.from(data.flat()),dest=path.join(__dirname,'../OeilTourelle/src');
console.log(sizes,blob.length);
const lines=['.section .rodata.couches,"a",@progbits','.balign 4','.global couches','couches:'];
for(let i=0;i<blob.length;i+=64)lines.push('.byte '+blob.subarray(i,i+64).join(','));
fs.writeFileSync(path.join(dest,'couches.S'),lines.join('\n')+'\n');
fs.writeFileSync(path.join(dest,'couches.h'),'#pragma once\n#include <stdint.h>\nextern "C" const uint8_t couches[];\nconstexpr unsigned TAILLES[]={'+sizes.join(',')+'};\n');
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exit(1)})
