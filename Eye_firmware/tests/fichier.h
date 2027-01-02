#pragma once
// Des fichiers d'animation comme ceux du client (OeilTourelle/src/perso.h), pour les essais :
// des images au hasard, tout ce que le format permet, ou une scène de jeu.
#include "../OeilTourelle/src/perso.h"
#include "../OeilTourelle/src/pose.h"
#include <random>
#include <vector>
struct Fichier {
 static int petit(int a,int b){return a<b?a:b;}
 static int grand(int a,int b){return a>b?a:b;}
 std::mt19937 &hasard;
 std::vector<std::vector<uint8_t>> images;
 std::vector<uint16_t> rampes;
 std::vector<uint8_t> o;  // l'image en cours
 explicit Fichier(std::mt19937 &h):hasard(h){
  for(int n=hasard()%9*256;n--;)rampes.push_back(hasard()&0x7FFF);
 }
 void u8(int v){o.push_back(uint8_t(v));}
 void u16(int v){u8(v);u8(v>>8);}
 int des(int a,int b){return a+int(hasard()%unsigned(b-a+1));}
 // Un nombre en pixels, au 1/k ; de temps en temps, n'importe quoi.
 void place(int a,int b,int k){u16(hasard()%40?des((a+233)*k,(b+233)*k):int(hasard()));}
 void taille(int b,int k){u16(hasard()%40?des(0,b*k):int(hasard()));}
 void forme(bool fort){
  const int type=des(1,7),bits=(hasard()%4==0?16:0)|(hasard()%4==0?32:0),loin=fort?900:260;
  u8(type|bits);u8(hasard()%3?int(hasard()):255);
  const int rampe=int(rampes.size()/256);
  u16(type!=6?int(hasard()):rampe&&hasard()%4?des(0,rampe-1):0xFFFF);
  if(type==6)for(int i=0;i<4;i++)place(-loin,loin,16);
  if(type<4){place(-loin,loin,16);place(-loin,loin,16);}
  if(type==1){taille(150,16);taille(150,16);u16(hasard()%2?0:int(hasard()));return;}
  if(type==2){taille(150,16);return;}
  if(type==3){taille(200,16);taille(30,16);return;}
  const int n=hasard()%4?des(type==4?1:3,24):des(type==4?1:3,184);
  if(type==4){  // un trait : 30 pixels de large, 480 d'un point au suivant, pas plus
   int x=des(-loin,loin),y=des(-loin,loin);
   u16(des(0,30*16));u16(n);
   for(int i=0;i<n;i++){u16((x+233)*16+des(0,15));u16((y+233)*16+des(0,15));x=petit(1000,grand(-1000,x+des(-338,338)));y=petit(1000,grand(-1000,y+des(-338,338)));}
   return;
  }
  u16(n);
  for(int i=0;i<2*n;i++)place(-loin,loin,16);
 }
 void finir(){while(o.size()&3)u8(0);images.push_back(o);o.clear();}
 void image(bool fort){
  int d=hasard()&255;
  if(!(d&2))d&=~32;
  u16(d);
  if(d&1){
   place(-120,120,32);place(-120,120,32);u16(int(hasard()));taille(100,32);taille(220,32);
   for(int i=0;i<4;i++)u8(int(hasard()));
   u8(hasard()%2?255:int(hasard()));u8(0);
   for(int i=0;i<(d&4?30:1);i++){for(int j=0;j<5;j++)u8(int(hasard()));u8(hasard()%2?255:int(hasard()));}
  }
  place(-120,120,32);place(-120,120,32);u16(int(hasard()));u16(des(32,hasard()%4?70*32:200*32));
  for(int i=0;i<10;i++)u8(int(hasard()));
  if(d&32){  // des volets de scène
   u16(fort?int(hasard()):des(-9000,9000));
   for(int q=0;q<2;q++){u16(des(q?-20*16:-200*16,q?200*16:20*16));for(int i=0;i<3;i++)u16(des(-60*16,60*16));}
   u16(fort?int(hasard()):des(-3000,3000));
   place(-353,-113,16);taille(250,16);place(-353,-113,16);place(-353,-113,16);
   for(int i=0;i<10;i++)u8(int(hasard()));
   u8(hasard()%2?255:int(hasard()));u8(0);
  }else if(d&2){
   u16(fort?int(hasard()):des(-9000,9000));
   for(int q=0;q<2;q++){const int y=des(q?-20*16:-200*16,q?200*16:20*16);for(int i=0;i<4;i++)u16(y+des(-50*16,50*16));}
   for(int i=0;i<4;i++)u8(int(hasard()));
   u8(hasard()%2?255:int(hasard()));u8(0);
  }
  int n[4],tout=0;
  for(int &v:n){v=hasard()%3?des(0,5):0;if(fort&&hasard()%8==0)v=des(0,vecto::NB_FORMES-20-tout);tout+=v;u16(v);}
  for(int i=0;i<tout;i++)forme(fort);
  if(d&8){
   while(o.size()&3)u8(0);
   const int e=hasard()%4?des(0,80):des(0,vecto::ECLATS_MAX);
   u16(e);u16(0);
   for(int i=0;i<4*e;i++)u16(int(hasard()));
  }
  finir();
 }
 // L'image k de la scène s, d'après sa pose et les réglages dont elle vient (Sources/partition.cjs).
 void scene(const vecto::Pose &p,int s,int k){
  const auto &c=jeu::cles[jeu::debut[s]+k];
  auto q=[&](int j){return c[j]*((j>=7&&j<=14)?1.f/1024:1.f/64);};
  const unsigned d=vecto::lireU16(p.o),tete=2+16+6*(d&4?30:1)+18;
  auto i16=[&](float v){u16(int(lroundf(v)));};
  u16(d|128|(d&2?32:0));
  o.insert(o.end(),p.o+2,p.o+tete);
  if(d&2){
   const float a=q(2),b=q(3),milieu=q(4),arc=q(6),tension=q(7);
   const auto &v=p.volets;
   u16(0);
   for(float x:{milieu-a+tension*(54+107*.095f),0.f,arc+std::min(29.f,a*.22f),-107*tension})i16(x*16);
   for(float x:{milieu+b,0.f,arc-std::min(29.f,b*.22f),0.f})i16(x*16);
   i16(v.pente*8192);i16(v.lueurX*16);i16(v.lueurR*16);i16(v.raseX*16);i16(v.raseY*16);
   for(float x:{v.lueur,v.ombre,v.rase[0],v.rase[1]})u8(int(x*255+.5f));
   for(int x:{0xff,0x25,0x15,0xfb,0x3b,0x1a,255,0})u8(x);
  }
  o.insert(o.end(),p.o+tete,p.o+sizeof p.o);  // ses formes, et du reste qui ne gêne pas
  finir();
 }
 static void signer(std::vector<uint32_t> &m){
  if(m.size()<4)return;
  m[2]=uint32_t(m.size()*4);
  m[3]=vecto::crc32(reinterpret_cast<const uint8_t*>(m.data())+16,uint32_t(m.size()*4-16));
 }
 // Le fichier : des mots, pour qu'il soit aligné.
 std::vector<uint32_t> fichier()const{
  const uint32_t debut=uint32_t(vecto::Perso::ENTETE+rampes.size()*2+4*images.size());
  std::vector<uint8_t> f(vecto::Perso::ENTETE);
  memcpy(f.data(),"OEIL\1",5);
  f[16]=uint8_t(images.size());f[17]=uint8_t(images.size()>>8);f[18]=60;f[20]=uint8_t(rampes.size()/256);
  memcpy(f.data()+24,"Essai",6);
  f.insert(f.end(),reinterpret_cast<const uint8_t*>(rampes.data()),reinterpret_cast<const uint8_t*>(rampes.data()+rampes.size()));
  uint32_t place=debut;
  for(auto &i:images){for(int b=0;b<4;b++)f.push_back(uint8_t(place>>8*b));place+=uint32_t(i.size());}
  for(auto &i:images)f.insert(f.end(),i.begin(),i.end());
  std::vector<uint32_t> m(f.size()/4);memcpy(m.data(),f.data(),f.size());
  signer(m);
  return m;
 }
};
