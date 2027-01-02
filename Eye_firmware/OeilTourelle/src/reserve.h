#pragma once
// Les animations que l'œil garde : des fichiers (perso.h) dans une partition de la flash,
// chacun au début d'un secteur de 4 Ko. Pas de table à tenir à jour : on parcourt la partition
// au démarrage, et un fichier compte s'il est entier et juste.
//
// Couper l'alimentation n'abîme que ce qui s'écrivait : les quatre premiers octets d'un fichier
// (« OEIL ») s'écrivent en dernier, et celui qu'il remplace ne s'efface qu'après. S'il reste les
// deux, le rang dit lequel est le nouveau. Seule exception : tasser(), quand la place manque,
// peut perdre celui qu'il était en train de déplacer.
//
// Flash : taille(), lire() (la partition, comme de la mémoire), effacer(debut, n) et
// ecrire(debut, octets, n), faux en cas d'échec. tests/reserve.cpp en imite une, pannes comprises.
#include "perso.h"
template<class Flash> struct Reserve {
 static constexpr uint32_t SECTEUR=4096;
 static constexpr int PLACES=64;
 struct Entree {uint32_t debut;vecto::Perso a;};
 Flash &flash;
 uint16_t &tour;  // vecto::Perso::tour : un nouveau pour chaque fichier relu
 Entree e[PLACES];int nb=0;  // dans l'ordre où ils sont rangés
 Reserve(Flash &f,uint16_t &t):flash(f),tour(t){}

 static uint32_t secteurs(uint32_t n){return (n+SECTEUR-1)&~(SECTEUR-1);}
 uint32_t libre()const{uint32_t n=flash.taille();for(int i=0;i<nb;i++)n-=secteurs(e[i].a.taille());return n;}
 const vecto::Perso *trouver(int numero)const{
  for(int i=0;i<nb;i++)if(e[i].a.numero()==numero)return &e[i].a;
  return nullptr;
 }
 void relire(){
  nb=0;
  for(uint32_t d=0;d+SECTEUR<=flash.taille();){
   const uint8_t *o=flash.lire()+d;
   const uint32_t n=memcmp(o,"OEIL",4)?0:vecto::lire32(o+8);
   if(!n||n>flash.taille()-d||vecto::verifier(o,n)){d+=SECTEUR;continue;}
   int j=0;while(j<nb&&e[j].a.numero()!=o[6])++j;
   if(j<nb&&int8_t(o[7]-e[j].a.o[7])<=0)flash.effacer(d,SECTEUR);  // un ancien, resté là
   else{
    if(j<nb){flash.effacer(e[j].debut,SECTEUR);for(--nb;j<nb;j++)e[j]=e[j+1];}
    if(nb==PLACES)return;
    e[nb++]={d,{o,++tour}};
   }
   d+=secteurs(n);
  }
 }
 // Le début du plus petit trou où tiennent n octets, ou -1.
 int32_t trou(uint32_t n)const{
  uint32_t avant=0,mieux=~0u;int32_t ou=-1;
  for(int i=0;i<=nb;i++){
   const uint32_t large=(i<nb?e[i].debut:flash.taille())-avant;
   if(large>=n&&large<mieux){mieux=large;ou=int32_t(avant);}
   if(i<nb)avant=e[i].debut+secteurs(e[i].a.taille());
  }
  return ou;
 }
 bool ecrire(uint32_t ou,const uint8_t *tete,const uint8_t *o,uint32_t n){
  constexpr uint32_t T=vecto::Perso::ENTETE;
  return flash.effacer(ou,secteurs(n))&&flash.ecrire(ou+4,tete+4,T-4)&&flash.ecrire(ou+T,o+T,n-T)&&flash.ecrire(ou,tete,4);
 }
 bool effacer(int numero){
  const vecto::Perso *a=trouver(numero);
  if(!a||!flash.effacer(uint32_t(a->o-flash.lire()),SECTEUR))return false;
  relire();
  return true;
 }
 // Tous au début, les trous à la fin. memoire(n) : de quoi en tenir un, le temps de le déplacer.
 template<class Memoire> bool tasser(Memoire &&memoire){
  uint32_t plus=0,ou=0;
  for(int i=0;i<nb;i++)plus=e[i].a.taille()>plus?e[i].a.taille():plus;
  uint8_t *copie=plus?memoire(plus):nullptr;
  bool bon=copie||!plus;
  for(int i=0;i<nb&&bon;i++){
   const uint32_t n=e[i].a.taille(),place=secteurs(n),d=e[i].debut;
   if(d!=ou){
    memcpy(copie,e[i].a.o,n);
    bon=ecrire(ou,copie,copie,n)&&(ou+place>d||flash.effacer(d,SECTEUR));
   }
   ou+=place;
  }
  relire();
  return bon;
 }
 // Garde le fichier o (juste) sous ce numéro, à la place de celui qui l'avait : ce qui ne va
 // pas, ou nullptr.
 template<class Memoire> const char *garder(const uint8_t *o,int numero,Memoire &&memoire){
  const uint32_t n=vecto::lire32(o+8),place=secteurs(n);
  const vecto::Perso *ancien=trouver(numero);
  uint8_t tete[vecto::Perso::ENTETE];memcpy(tete,o,sizeof tete);
  tete[6]=uint8_t(numero);tete[7]=uint8_t(ancien?ancien->o[7]+1:0);
  if(libre()+(ancien?secteurs(ancien->taille()):0)<place)return "plus assez de place";
  if(nb==PLACES&&!ancien)return "trop d'animations";
  if(libre()<place&&!effacer(numero))return "la flash ne repond pas";  // pas la place des deux
  if(trou(place)<0)tasser(memoire);
  const int32_t ou=trou(place);
  if(ou<0)return "plus assez de place d'un seul tenant";
  if(!ecrire(uint32_t(ou),tete,o,n))return "la flash ne repond pas";
  relire();  // c'est elle qui efface l'ancien
  const vecto::Perso *a=trouver(numero);
  return a&&a->o[7]==tete[7]&&a->taille()==n?nullptr:"mal ecrite";
 }
};
