#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "config.h"

struct Couleur { uint8_t r,g,b; };
struct Trame {
  Couleur c[8];
  bool operator==(const Trame& b) const {return memcmp(c,b.c,sizeof(c))==0;}
  bool noire() const {for(const auto &p:c) if(p.r|p.g|p.b) return false;return true;}
};
static_assert(sizeof(Trame)==24,"8 LED RGB");

// 20 MHz, soit 50 ns/tick. On accepte une éventuelle plage basse initiale,
// le dernier bit terminé par une durée nulle et un symbole de fin du RMT.
template <class Symbole>
bool decoder(const Symbole *s,size_t n,Trame &out,bool grb=FIL_GRB) {
  if(n<192 || n>194)return false;
  unsigned count=0; int high=0;
  uint8_t octets[24]={};
  bool fin=false;
  for(size_t j=0;j<2*n;++j){
    const auto &a=s[j>>1];
    unsigned d=(j&1)?a.duration1:a.duration0;
    bool bit=(j&1)?a.level1:a.level0;
    if(!d){fin=true;continue;}
    if(fin)return false;
    if(bit){
      if(high||count>=192||d<4||d>21)return false;
      high=d;
      octets[count/8]=uint8_t((octets[count/8]<<1)|(d>=11?1:0)); ++count;
    } else {
      if(!high){if(count==0&&j==0)continue;return false;}
      if(count<192 && (d<4||d>24||high+d<19||high+d>33))return false;
      high=0;
    }
  }
  if(count!=192)return false;
  for(unsigned i=0;i<8;i++){
    const uint8_t *p=octets+3*i;
    out.c[i]={p[grb?1:0],p[grb?0:1],p[2]};
  }
  return true;
}
struct Regle{Trame motif; uint8_t action;};
struct Table {
  Regle ligne[MAX_ID]{};
  int trouver(const Trame &f) const {
    for(auto &r:ligne)if(r.action>0 && r.action<=MAX_PERSO && r.motif==f)return r.action;
    return 0;
  }
  // Une règle par motif et par numéro. Faux pour le noir, ou s'il n'y a plus de ligne.
  bool associer(const Trame &f,int id){
    if(id<1||id>int(MAX_PERSO)||f.noire())return false;
    for(auto &r:ligne)if(r.action==id||(r.action&&r.motif==f))r.action=0;
    for(auto &r:ligne)if(!r.action){r={f,uint8_t(id)};return true;}
    return false;
  }
  void oublier(int id){for(auto &r:ligne)if(r.action==id)r=Regle{};}
};
// Commandes facultatives. Les valeurs sont exprimées en RGB logique,
// la permutation GRB propre au WS2812 est déjà retirée par decoder().
inline Trame fabriquer(uint8_t id,uint8_t numero,bool boucle){
  const uint8_t k=uint8_t(boucle);
  return Trame{{{0x4f,0x45,0x49},{0x4c,0x01,0xa7},{id,numero,k},
    {uint8_t(~id),uint8_t(~numero),uint8_t(~k)},{0,0,0},{0,0,0},{0,0,0},{0x53,0x33,0x21}}};
}
inline bool speciale(const Trame& f){
  return f.c[2].r<=MAX_PERSO && f.c[2].b<=1 && f==fabriquer(f.c[2].r,f.c[2].g,f.c[2].b);
}
enum class Source:uint8_t {Attente,Direct,Simple,Repete,Demo,Noir};
struct Etat {
  Table table{};
  Trame dernier{},commande{};
  bool connu=false,cmdConnue=false;
  Source source=AUTO_DEMO?Source::Attente:Source::Direct;
  int courant=0;
  uint32_t debut=0,modif=0;
  bool sale=true;
  void choisir(Source s,int id,uint32_t now){
    source=s;courant=id;debut=modif=now;sale=true;
  }
  void recevoir(const Trame &f,uint32_t now){
    if(speciale(f)){
      if(cmdConnue&&commande==f)return;
      commande=f;cmdConnue=true;
      const auto p=f.c[2];
      choisir(p.r?(p.b?Source::Repete:Source::Simple):Source::Direct,p.r,now);
      return;
    }
    bool change=!connu||!(dernier==f);
    connu=true;dernier=f;cmdConnue=false;
    if(!change&&source!=Source::Attente)return;
    modif=now;
    if(f.noire()){choisir(Source::Direct,0,now);return;}
    int id=table.trouver(f);
    if(id){choisir(Source::Simple,id,now);return;}
    // Une transition ordinaire de la couronne ne coupe pas un clip court.
    if(source!=Source::Simple)choisir(Source::Direct,0,now);
  }
};
