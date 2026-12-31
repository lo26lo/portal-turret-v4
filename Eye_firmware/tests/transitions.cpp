#include <cassert>
#include <cmath>
#include <vector>
#include <fstream>
#include <iostream>
#include "../OeilTourelle/src/dessin.h"
#include "../OeilTourelle/src/raccord.h"
using namespace regard;
using namespace ld;
int main(){
 const unsigned N=W*W;
 std::vector<uint16_t> a(N),b(V*V),c(N),fond(N),buf(N),dep(N),mix(N);
 assert(oeil::fond(fond.data()));
 Calques cal{a.data(),b.data(),c.data()};assert(cal.charger());
 oeil::Raccord r;r.depart=dep.data();
 r.avancer(1,UINT32_MAX-270,buf.data());
 assert(!r.enCours());
 for(auto &v:buf)v=0xFA09;
 r.avancer(-4,UINT32_MAX-125,buf.data());assert(r.poids==0);
 r.avancer(-4,UINT32_MAX-15,buf.data());assert(r.poids==16);
 for(auto &v:buf)v=0x3155;
 auto visible=r.pixel(0,buf[0]);
 r.avancer(22,2,buf.data());
 assert(r.poids==0&&r.pixel(0,0xdead)==visible);
 r.avancer(22,222,buf.data());assert(!r.enCours());
 r.avancer(3,224,buf.data());r.avancer(oeil::Raccord::ETEINT,242,buf.data());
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
  r.avancer(actif?-4:1,t,buf.data());
  if(actif){
   const auto p=s.avancer(t);
   maxPas=std::max(maxPas,77.0*fabs(p.angle-angle));angle=p.angle;
   cal.image(buf.data(),fond.data(),p);
  }else oeil::direct(buf.data(),fond.data(),Trame{},1,t);
  for(unsigned j=0;j<N;j++)mix[j]=r.pixel(j,buf[j]);
  film.write((const char*)mix.data(),N*2);
 }
 std::cout<<"Raccord et interruption, reprise, clignement et commandes rapprochées OK. Pas maximal simulé "<<maxPas<<" pixels.\n";
}
