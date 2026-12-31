#pragma once
#include <stdint.h>
#include <string.h>
namespace ld {
struct Point {
 int16_t x=0,y=0;
 bool ok()const{return x>=-7000&&x<=7000&&y>0&&y<=7000;}
 int32_t d2(Point b)const{int32_t dx=x-b.x,dy=y-b.y;return dx*dx+dy*dy;}
};
struct Mesure {Point p[3]{};};
inline int16_t coord(const uint8_t *p){
 int v=((p[1]&127)<<8)|p[0];return (p[1]&128)?v:-v;
}
struct Lecteur {
 uint8_t buf[30]{},n=0;
 unsigned long erreurs=0,recus=0;
 bool ajouter(uint8_t b,Mesure &m){
  const uint8_t debut[]={0xaa,0xff,3,0};
  buf[n++]=b;
  while(n&&memcmp(buf,debut,n<4?n:4)){--n;memmove(buf,buf+1,n);}
  if(n<30)return false;
  if(buf[28]!=0x55||buf[29]!=0xcc){
   --n;memmove(buf,buf+1,n);++erreurs;return false;
  }
  n=0;++recus;
  for(int i=0;i<3;i++){
   const uint8_t *v=buf+4+i*8;
   Point q{coord(v),coord(v+2)};
   m.p[i]=q.ok()?q:Point{};
  }
  return true;
 }
};
// 24 octets dans l'ordre des couleurs RGB logiques, avant permutation GRB.
inline bool signature(const uint8_t *a){return !memcmp(a,"OEIL\x02\xa7",6);}
inline uint16_t controle(const uint8_t *a){
 unsigned s=0,c=0;for(int i=0;i<19;i++){s=(s+a[i])%255;c=(c+s)%255;}
 return (c<<8)|s;
}
inline void encoder(uint8_t *a,const Mesure &m,uint8_t seq){
 memcpy(a,"OEIL\x02\xa7",6);
 for(int i=0;i<3;++i){
  auto v=m.p[i].ok()?m.p[i]:Point{};
  uint8_t *z=a+6+i*4;
  z[0]=uint16_t(v.x)&255;z[1]=uint16_t(v.x)>>8;z[2]=v.y&255;z[3]=v.y>>8;
 }
 a[18]=seq;
 uint16_t s=controle(a);a[19]=s&255;a[20]=s>>8;memcpy(a+21,"S3!",3);
}
inline bool extraire(const uint8_t *a,Mesure &m){
 if(!signature(a)||memcmp(a+21,"S3!",3)||controle(a)!=(a[19]|(a[20]<<8)))return false;
 for(int i=0;i<3;i++){
  const uint8_t *z=a+6+i*4;
  Point q{int16_t(z[0]|(z[1]<<8)),int16_t(z[2]|(z[3]<<8))};
  m.p[i]=q.ok()?q:Point{};
 }
 return true;
}
}
