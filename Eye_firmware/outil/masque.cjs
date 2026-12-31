// Reconstruit la lentille et le masque des 30 fentes à la résolution du panneau.
const fs=require('fs'),path=require('path'),{chromium}=require('playwright');
(async()=>{
const browser=await chromium.launch({executablePath:process.env.CHROME||'/usr/bin/chromium',args:['--no-sandbox','--disable-gpu']});
try {
const page=await browser.newPage();
const code=fs.readFileSync(path.join(__dirname,'dessin.js'),'utf8').replace("mix(base,'#fff1e5',.31)","base");
await page.addScriptTag({content:code});
const comp=await page.evaluate(()=>{
 function draw(color){
  const a=document.createElement('canvas'),b=document.createElement('canvas');
  a.width=a.height=932;b.width=b.height=466;
  const o=a.getContext('2d'),q=b.getContext('2d');
  o.setTransform(2,0,0,2,466,466);
  cfg.ring.fill(color);compose(new Plume(o),sleep());
  q.fillStyle='#000';q.fillRect(0,0,466,466);q.drawImage(a,0,0,466,466);
  return q.getImageData(0,0,466,466).data
 }
 const black=draw('#000000'),lit=draw('#ffffff');
 let bytes=[],run=0,last=-1,spots=[];
 function close(){if(run)bytes.push(run,last&255,last>>8)}
 for(let j=0;j<466*466;j++){
  let i=j*4,q=((black[i]>>3)<<11)|((black[i+1]>>2)<<5)|(black[i+2]>>3);
  if(q!==last||run===255){close();run=0;last=q}
  run++;
  let h=lit[i+1]-black[i+1];if(h<3)continue;
  const x=j%466-232.5,y=Math.floor(j/466)-232.5;
  const angle=(Math.atan2(x,-y)+tau)%tau;
  const sector=round(angle*30/tau)%30;
  spots.push(j&255,(j>>8)&255,(j>>16)|(sector<<2),h)
 }
 close();return [bytes,spots];
});
const initial=comp[1],runs=[];
for(let i=0;i<initial.length;){
 let j=initial[i]|(initial[i+1]<<8)|((initial[i+2]&3)<<16),f=initial[i+2]>>2;
 const index=runs.length; runs.push(initial[i],initial[i+1],initial[i+2],0);
 for(let k=0;k<255&&i<initial.length;k++){
  if((initial[i]|initial[i+1]<<8|(initial[i+2]&3)<<16)!==j+k||initial[i+2]>>2!==f)break;
  runs[index+3]++;runs.push(initial[i+3]);i+=4;
 }
}
let blob=Buffer.from([...comp[0],...runs]);
const out=path.join(__dirname,'../OeilTourelle/src');
const lines=['.section .rodata.masque,"a",@progbits','.balign 4','.global masque','masque:'];
for(let i=0;i<blob.length;i+=64)lines.push('.byte '+blob.subarray(i,i+64).join(','));
fs.writeFileSync(path.join(out,'masque.S'),lines.join('\n')+'\n');
fs.writeFileSync(path.join(out,'masque.h'),'#pragma once\n#include <stdint.h>\nextern "C" const uint8_t masque[];\nconstexpr unsigned FIN_BASE='+comp[0].length+', FIN_MASQUE='+blob.length+';\n');
console.log('Base',comp[0].length,'LED',comp[1].length,'Total',blob.length)
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exit(1)})
