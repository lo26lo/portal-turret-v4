#undef NDEBUG
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include "oeil.h"
#include "../OeilTourelle/src/raccord.h"
using namespace regard;
using namespace ld;
int main(){
 const unsigned N=COTE*COTE;
 Image buf(N),dep(N),mix(N);
 int lues=0;  // les lignes que le fondu a fait redessiner
 auto bande=[&](int y,int n){assert(y==lues%COTE);lues+=n;return buf.data()+y*COTE;};
 oeil::Raccord r;r.depart=dep.data();
 assert(!r.avancer(1,UINT32_MAX-270,bande)&&!r.enCours()&&!lues);  // la première image, sans fondu
 for(auto &v:buf)v=0xFA09;
 assert(r.avancer(-4,UINT32_MAX-125,bande)&&r.poids==0&&lues==COTE);
 assert(!r.avancer(-4,UINT32_MAX-15,bande)&&r.poids==16&&lues==COTE);
 for(auto &v:buf)v=0x3155;
 const auto visible=r.pixel(0,buf[0]);
 assert(r.avancer(22,2,bande)&&lues==2*COTE);
 assert(r.poids==0&&r.pixel(0,0xdead)==visible&&r.pixel(N-1,0xdead)==visible);
 assert(!r.avancer(22,222,bande)&&!r.enCours());
 assert(r.avancer(3,224,bande)&&!r.avancer(oeil::Raccord::ETEINT,242,bande));
 assert(!r.enCours());
 r=oeil::Raccord{};r.depart=dep.data();
 Suivi s;Mesure m;
 for(int i=0;i<140;i++){
  unsigned t=33*i;
  if(i%3==0){m.p[0]={int16_t(1600*sin(.02*i)),1800};s.observer(m,t);}
  if(i%7==1)s.expression((i/7)%6);
  const auto p=s.pose;
  auto q=s.avancer(t);
  assert(std::abs(q.angle-p.angle)<=.126f);
  assert(std::abs(q.e.haut-p.e.haut)<=.146f);
 }
 s.clin(4650);s.avancer(4750);s.clin(4750);
 assert(s.avancer(4760).ferme>.99f);
 s=Suivi{};
 Oeil oeil;
 std::ofstream film("sequence.rgb",std::ios::binary);
 double maxPas=0;float angle=0;
 for(int i=0;i<360;i++){
  uint32_t t=i*1000/30;
  if(i%3==0){
   m={};
   if(i>=18&&i<252){
    const float u=(i-18)/30.f;
    int x=roundf(-2200*cosf(u*1.35f));
    int y=1850+int(450*sinf(.85f*u));
    if(i<99||i>105)m.p[0]={int16_t(x),int16_t(y)};
   }
   s.observer(m,t);
  }
  if(i==48)s.expression(1);
  if(i==84)s.expression(2);
  if(i==109)s.expression(3);
  if(i==114)s.expression(5);
  if(i==141)s.expression(4);
  if(i==176)s.expression(3);
  if(i==206)s.expression(0);
  if(i==225)s.clin(t);
  bool actif=s.actif(t);
  r.avancer(actif?-4:1,t,bande);
  if(actif){
   const auto p=s.avancer(t);
   maxPas=std::max(maxPas,77.0*fabs(p.angle-angle));angle=p.angle;
   oeil.suivi(p);
  }else oeil.anneauLed(Trame{});
  oeil.entiere(buf);
  for(unsigned j=0;j<N;j++)mix[j]=r.pixel(j,buf[j]);
  film.write((const char*)mix.data(),N*2);
 }
 std::cout<<"Raccord et interruption, reprise, clignement et commandes rapprochées OK. Pas maximal simulé "<<maxPas<<" pixels.\n";
}
