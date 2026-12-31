#pragma once
#include <math.h>
#include "ld2450.h"

namespace regard {
inline float limite(float a,float b,float c){return a<b?b:a>c?c:a;}
inline float courbe(float a){a=limite(a,0,1);return a*a*(3-2*a);}
struct Expression {
 float haut=0,bas=0,inclinaison=0,colere=0,joie=0;
};
struct Pose {
 float angle=0,proche=0,ferme=0;
 Expression e;
 int vertical=0,taille=0;
};
// Réponse amortie, avec conservation de la vitesse lors d'un changement
// de consigne. Les unités de dt sont les secondes, indépendantes du radar.
inline void approcher(float &x,float &v,float but,float dt,float omega,float vmax){
 if(dt<=0)return;
 // Sous-pas pour garder la variation régulière si le rendu est plus lent.
 const int n=dt>.022f?3:1;
 const float h=dt/n;
 const float facteur=expf(-omega*h);
 for(int i=0;i<n;i++){
  float ecart=x-but,m=v+omega*ecart;
  float cible=but+(ecart+m*h)*facteur;
  float vitesse=(v-omega*m*h)*facteur;
  x+=limite(cible-x,-vmax*h,vmax*h);
  v=limite(vitesse,-vmax,vmax);
 }
}
struct Suivi {
 ld::Point personne{};
 bool vue=false,miroir=false,essai=false,maintien=false,desactive=false;
 uint32_t derniere=0,debutTest=0,dernierCalcul=0,instantClin=0,prochainClin=4100;
 unsigned long recus=0;
 bool cligne=false;
 int humeur=0;
 Expression but{};
 Pose pose{},vitesse{};
 float phase=0;
 void observer(const ld::Mesure &m,uint32_t t){
  ++recus;
  const uint32_t age=t-derniere;
  bool garder=vue&&age<550;
  ld::Point meilleur{};
  // Continuité spatiale même si l'ordre des trois mesures change.
  int32_t rayon=540+int32_t(age<550?age:550)*3;
  int32_t score=garder?rayon*rayon:INT32_MAX;
  for(const auto &p:m.p)if(p.ok()){
   int32_t d=p.d2(garder?personne:ld::Point{});
   if(d<score){meilleur=p;score=d;}
  }
  if(meilleur.ok()){derniere=t;personne=meilleur;vue=true;}
 }
 void expression(int k){
  humeur=k;
  switch(k){
   case 1:but={.45f,.23f,-.21f,0,0};break; // méfiance
   case 2:but={.16f,.06f,0,1,0};break;     // colère
   case 3:but={.58f,.84f,0,0,1};break;     // rire
   case 4:but={.77f,.12f,.055f,0,0};break; // ennui
   case 5:but={-.21f,-.18f,0,0,0};break;   // surprise
   default:but={};break;
  }
 }
 void regler(int haut,int bas){humeur=6;but={haut*.01f,bas*.01f,0,0,0};}
 void clin(uint32_t t){if(cligne&&t-instantClin<280)return;cligne=true;instantClin=t;prochainClin=t+3650+(t%1617);}
 void test(uint32_t t){essai=true;debutTest=t;desactive=false;maintien=false;}
 void normal(){essai=maintien=desactive=false;expression(0);}
 bool actif(uint32_t t)const{return !desactive&&(essai||maintien||(vue&&t-derniere<2600));}
 Pose avancer(uint32_t t){
  uint32_t delta=t-dernierCalcul;dernierCalcul=t;
  // Après un blocage, ne jamais rattraper une longue pause d'un seul coup.
  const float dt=(delta>50?50:delta)*.001f;
  phase+=dt*17.f;
  if(phase>=6.2831853f)phase-=6.2831853f;
  const uint32_t age=t-derniere;
  if(vue&&age>5000)vue=false;
  bool trouve=essai||(vue&&age<550);
  float angle=0,pres=0;
  if(trouve){
   const float x=essai?2600*sinf((t-debutTest)*.00112f):personne.x;
   const float y=essai?1900:personne.y;
   angle=limite(atan2f(x,y)*.95492966f,-1,1)*(miroir?-1:1);
   pres=limite((3300-sqrtf(x*x+y*y))/2300,0,1);
  }
  // Zone morte d'environ un demi-pixel contre le bruit à l'arrêt.
  if(trouve&&fabsf(angle-pose.angle)<.007f&&fabsf(vitesse.angle)<.045f)angle=pose.angle;
  approcher(pose.angle,vitesse.angle,angle,dt,trouve?21.f:7.f,3.8f);
  approcher(pose.proche,vitesse.proche,pres,dt,14.f,2.8f);
  if(!cligne&&int32_t(t-prochainClin)>=0)clin(t);
  const uint32_t a=t-instantClin;
  pose.ferme=cligne?courbe(a/94.f)*(1-courbe((float(a)-126)/154)):0;
  if(a>=280)cligne=false;
  auto interp=[dt](float &x,float &dv,float y){approcher(x,dv,y,dt,15.f,4.4f);};
  auto &v=pose.e;auto &dv=vitesse.e;
  const float repos=(!trouve&&vue&&!maintien)?.43f:0;
  interp(v.haut,dv.haut,but.haut+repos);interp(v.bas,dv.bas,but.bas+repos*.6f);
  interp(v.inclinaison,dv.inclinaison,but.inclinaison);interp(v.colere,dv.colere,but.colere);interp(v.joie,dv.joie,but.joie);
  Pose resultat=pose;
  if(v.joie>.01f)resultat.e.bas+=.1f*v.joie*sinf(phase);
  return resultat;
 }
};
void ouvrirRadar();
bool lireRadar(ld::Mesure&);
void dessiner(const Pose &p);
}
