#pragma once
// L'anneau fixe autour du disque (bezel, Sources/vectoriel.js), calculé au démarrage à
// l'échelle et à la place voulues, avec les bords lissés et la trame du moteur des clips.
// Dedans, à plus de deux pixels du bord du disque, rien : le moteur dessine par-dessus.
// `repere` : une ligne claire sur son bord, pour voir où il s'arrête.
#include "vecto.h"
namespace vecto {
inline void anneau(uint16_t *image,float ech,float ox,float oy,bool repere=false,int y0=0,int y1=W){
 static constexpr float u[]={0,.035f,.16f,.48f,.84f,1};
 const Rvb metal[]={rvb(0x838e97),rvb(0x242b30),rvb(0x14181b),rvb(0x06070a),rvb(0x181c20),rvb(0x4b5156)};
 const Rvb dehors=rvb(0x050708),gorge=rvb(0x010305),filet=rvb(0x373b40),cran=rvb(0x06080b);
 const float ie=1/ech,bout=3*(TAU/360),cb=cosf(bout),sb=sinf(bout);
 for(int j=y0;j<y1;j++)for(int i=0;i<W;i++){
  const float x=(i+.5f-ox)*ie,y=(j+.5f-oy)*ie,d2=x*x+y*y;
  uint16_t &p=image[j*W+i];p=0;
  if(d2>234*234||d2<210*210)continue;
  const float d=sqrtf(d2);
  auto couvert=[&](float demi,float ecart){return sature((demi-ecart)*ech+.5f);};  // la part d'un pixel
  Rvb c=mix({0,0,0},dehors,couvert(233,d));
  c=mix(c,Moteur::degrade(((x+95)*197+(y+212)*427)/(197*197+427*427),u,metal,6),couvert(231,d));
  c=mix(c,gorge,couvert(3,fabsf(d-222)));
  c=mix(c,filet,couvert(.75f,fabsf(d-215)));
  for(int k=0;k<3;k++){  // trois crans, à 60, 180 et 300 degrés
   const float s=k==0?.8660254f:k==1?0:-.8660254f,co=k==1?-1:.5f,long_=x*co+y*s,loin=x*s-y*co;  // le long du cran, et vers lui
   if(loin<=0)continue;
   const float a=fabsf(long_),e=a*cb<=loin*sb?fabsf(d-226):sqrtf((a-226*sb)*(a-226*sb)+(loin-226*cb)*(loin-226*cb));
   c=mix(c,cran,couvert(1.8f,e));
  }
  if(repere)c=mix(c,rvb(0x30ffb0),couvert(1.5f,fabsf(d-231.5f)));
  const Couleur t=teinte(c);const int seuil=2*TRAME[(j&3)*4+(i&3)]+1;
  p=uint16_t(((t.c[0]+32*seuil)>>10)<<11|((t.c[2]+16*seuil)>>9)<<5|((t.c[1]+32*seuil)>>10));
 }
}
}
