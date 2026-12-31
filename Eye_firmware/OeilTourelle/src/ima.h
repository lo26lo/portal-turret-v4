#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// WAVE IMA ADPCM mono. Seek indépendant par bloc de 505 échantillons.
namespace bruit {
constexpr unsigned Hz=24000, Bloc=256, Pas=505;
inline uint16_t u16(const uint8_t *p){return p[0]+256u*p[1];}
inline uint32_t u32(const uint8_t *p){return u16(p)|(uint32_t(u16(p+2))<<16);}
struct Piste {const uint8_t *octets=nullptr; uint32_t nombre=0;};
inline bool analyser(Piste& dest,const uint8_t *p,size_t n){
 dest={};
 if(!p||n<44||n>240000||memcmp(p,"RIFF",4)||memcmp(p+8,"WAVE",4)||u32(p+4)!=n-8)return false;
 uint32_t samples=0;bool format=false;
 for(size_t i=12;i+8<=n;){
  auto h=p+i;auto q=h+8;uint32_t len=u32(h+4);
  if(len>n-i-8)return false;
  if(!memcmp(h,"fmt ",4)){
   if(len<20||u16(q)!=17||u16(q+2)!=1||u32(q+4)!=Hz||u16(q+12)!=Bloc||
     u16(q+14)!=4||u16(q+16)<2||u16(q+18)!=Pas)return false;
   format=true;
  }else if(!memcmp(h,"fact",4)&&len>=4)samples=u32(q);
  else if(!memcmp(h,"data",4)){
   if(!format||!len||len%Bloc)return false;
   for(unsigned j=0;j<len;j+=Bloc)if(q[j+2]>88)return false;
   const unsigned nb=len/Bloc*Pas;
   if(samples>nb)return false;
   dest={q,samples?samples:nb};return true;
  }
  i+=8+len+(len&1);
 }
 return false;
}
class Lecteur {
 const Piste *p=nullptr;
 uint32_t pos=0;
 int valeur=0,indice=0;
public:
 void ouvrir(const Piste *f,uint32_t depart=0){
  p=f;pos=0;if(!p||depart>=p->nombre){p=nullptr;return;}
  pos=depart/Pas*Pas;while(pos<depart)lire();
 }
 int lire(){
  if(!p||pos>=p->nombre)return 0;
  static const int pas[89]={
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,
    118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,
    963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
    5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,
    24623,27086,29794,32767};
  static const int8_t avance[]={-1,-1,-1,-1,2,4,6,8};
  auto b=p->octets+(pos/Pas)*Bloc;unsigned k=pos++%Pas;
  if(!k){indice=b[2];return valeur=int16_t(u16(b));}
  --k;int code=(b[4+k/2]>>((k&1)*4))&15;
  int diff=pas[indice]*(2*(code&7)+1)/8;
  valeur+=code&8?-diff:diff;
  valeur=valeur>32767?32767:valeur< -32768?-32768:valeur;
  indice+=avance[code&7];indice=indice>88?88:indice<0?0:indice;
  return valeur;
 }
};
}
