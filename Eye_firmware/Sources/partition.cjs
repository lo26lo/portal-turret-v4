// node partition.cjs : la chronologie des quinze scènes de jeu, notée IPS fois par seconde
// (une fois par image de l'écran) dans OeilTourelle/src/partitionJeu.h. Les temps
// intermédiaires sont interpolés sur la carte (pose.h).
const IPS=60;
const fs=require('fs'),vm=require('vm'),path=require('path');
const modules=['original','jeu'].map(x=>fs.readFileSync(path.join(__dirname,x+'.js'),'utf8')).join('\n')
const l=vm.runInNewContext(modules+';scenesJeu.map((s,i)=>({nom:s.nom,ms:s.t*1000,poses:Array.from({length:Math.round(s.t*'+IPS+')+1},(_,j)=>poseJeu(i,j/'+IPS+'))}))');
let poses=[],starts=[];
for(const ch of l){
 starts.push(poses.length);
 for(const f of ch.poses){
  const ligne=[f.x,f.y,f.a,f.b,f.m,f.t,f.arc,f.v,f.r,f.k,f.h,f.l,f.p,Math.sin(f.s*2*Math.PI),Math.cos(f.s*2*Math.PI),f.dx,f.dy];
  const entiers=ligne.map((x,j)=>Math.round(x*((j>=7&&j<=14)?1024:64)))
  if(entiers.some(x=>!Number.isInteger(x)||Math.abs(x)>32767))throw Error('Limites de course');
  poses.push('{'+entiers.join(',')+'}')
 }
}
const out='#pragma once\n#include <stdint.h>\nnamespace jeu {\nconstexpr unsigned IPS='+IPS+';  // poses par seconde\nconstexpr const char *noms[]={'+l.map(x=>JSON.stringify(x.nom))+'};\nconstexpr unsigned durees[]={'+l.map(x=>Math.round(x.ms))+'};\nconstexpr int debut[]={'+starts+'};\nconstexpr int16_t cles[][17]={\n'+poses.join(',\n')+'};\n}\n';
fs.writeFileSync(path.join(__dirname,'../OeilTourelle/src/partitionJeu.h'),out)
