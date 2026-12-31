#include <stdio.h>
#include <cassert>
#include <vector>
#include <fstream>
#include "../OeilTourelle/src/dessin.h"
using namespace regard;
using namespace ld;
int main(){
 const uint8_t brut[30]={0xaa,0xff,3,0,0x0e,3,0xb1,0x86,0,0,0x40,1,0x00,0x84,0,0x88,0,0,0x40,1,0,0,0,0,0,0,0,0,0x55,0xcc};
 Lecteur rx;
 Mesure m{};
 for(int i=0;i<222;i++)rx.ajouter(i,m);
 for(int k=0;k<30;k++){
  for(int i=0;i<k;i++)rx.ajouter(brut[i],m);
  for(auto v:brut)rx.ajouter(v,m);
  assert(rx.recus==unsigned(k+1));
  assert(m.p[0].x==-782&&m.p[0].y==1713&&m.p[1].x==1024&&m.p[1].y==2048&&!m.p[2].ok());
 }
 for(int i=0;i<256;++i){
  uint8_t pkt[24];encoder(pkt,m,i);Mesure o{};
  assert(extraire(pkt,o)&&!memcmp(&m,&o,sizeof(m)));
  for(int j=0;j<24;j++){pkt[j]^=1;assert(!extraire(pkt,o));pkt[j]^=1;}
 }
 Suivi s;
 s.observer(m,100);assert(s.personne.x==-782);
 std::swap(m.p[0],m.p[1]);m.p[0]={50,330};
 s.observer(m,200);assert(s.personne.x==-782);
 m.p[1]={};s.observer(m,400);assert(s.personne.x==-782);
 s.observer(m,800);assert(s.personne.x==50);
 s.observer({},1300);assert(s.actif(1400));assert(!s.actif(3500));
 s.observer(m,UINT32_MAX-250);assert(s.actif(250));assert(!s.actif(2900));
 Suivi q;
 for(int k=0;k<=80;k++){
   int x=k<40?-2000+100*k:6000-100*k;
   m.p[0]={int16_t(x),2000};
   q.observer(m,k*100);
   auto a=q.avancer(k*100);if(k==40)assert(a.angle>.6);if(k==80)assert(a.angle<-.6);
 }
 q.clin(8010);assert(q.avancer(8120).ferme>.99f);assert(q.avancer(8320).ferme==0);
 q.miroir=true;assert(q.avancer(8400).angle<0); // inversion progressive
 for(int i=1;i<=16;++i){q.observer(m,8400+i*33);q.avancer(8400+i*33);}
 assert(q.pose.angle>.6f);
 printf("UART, WS2812, 6144 corruptions, 3 positions, demi-tour, miroir, perte, clignement OK\n");
 std::vector<uint16_t> a(W*W),b(V*V),c(W*W),fond(W*W),buf(W*W);
 assert(oeil::fond(fond.data()));
 Calques cal{a.data(),b.data(),c.data()};assert(cal.charger());
 std::ofstream sortie("poses.rgb",std::ios::binary);
 auto ecrire=[&](Pose p,std::ofstream &f){
  cal.image(buf.data(),fond.data(),p);
  f.write((const char*)buf.data(),buf.size()*2);
 };
 Suivi r;
 for(int i=0;i<10;++i){
  Pose p{};
  p.angle=i==0?-.85f:i==2?.85f:i==3?.4f:0;
  p.proche=i==1?1:0;
  if(i>=3&&i<=7){r.expression(i-2);p.e=r.but;}
  if(i==8)p.ferme=.92f;
  if(i==9){r.regler(80,0);p.e=r.but;}
  ecrire(p,sortie);
 }
 std::ofstream film("film.rgb",std::ios::binary);
 Suivi demo;
 for(int i=0;i<300;i++){
  if(i%3==0){
   Mesure f{};
   if(i<222)f.p[0]={int16_t(2500*sin(i*.034)),1900};
   demo.observer(f,i*1000/30);
  }
  if(i==45)demo.expression(1);
  if(i==106)demo.expression(5);
  if(i==150)demo.expression(3);
  if(i==200)demo.expression(0);
  if(i==82||i==209)demo.clin(i*1000/30);
  auto p=demo.avancer(i*1000/30);
  if(demo.actif(i*1000/30))ecrire(p,film);
  else {oeil::direct(buf.data(),fond.data(),Trame{},1,0);film.write((char*)buf.data(),buf.size()*2);}
 }
}
