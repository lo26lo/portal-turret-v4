// Les animations gardées dans la flash (reserve.h), sur une flash imitée : un secteur s'efface
// en entier, on n'écrit que sur de l'effacé, et le courant peut se couper à tout moment.
// Des milliers de « garder », « effacer », « tasser » au hasard, comparés à ce qui devrait y être.
//   g++ -std=c++17 -O2 tests/reserve.cpp -o reserve && ./reserve
#include "fichier.h"
#include "../OeilTourelle/src/reserve.h"
#include <cstdio>
#include <map>
#include <memory>
struct Coupure {};
struct Flash {
 static constexpr uint32_t TAILLE=48*4096;
 std::vector<uint32_t> mots=std::vector<uint32_t>(TAILLE/4,~0u);
 uint8_t *o=reinterpret_cast<uint8_t*>(mots.data());
 std::mt19937 &hasard;
 int avant=-1;       // opérations (un secteur effacé, une page écrite) avant la coupure ; -1 : jamais
 bool fautive=false; // écrit sur du non effacé, ou dehors
 long secteurs=0;
 explicit Flash(std::mt19937 &h):hasard(h){}
 uint32_t taille()const{return TAILLE;}
 const uint8_t *lire()const{return o;}
 bool reste(){return avant<0||avant-->0;}
 bool effacer(uint32_t d,uint32_t n){
  if(d%4096||n%4096||d+n>TAILLE){fautive=true;return false;}
  for(;n;d+=4096,n-=4096,++secteurs){
   if(!reste()){for(uint32_t i=0;i<4096;i++)if(hasard()%2)o[d+i]|=uint8_t(hasard());throw Coupure();}  // à moitié effacé
   memset(o+d,0xFF,4096);
  }
  return true;
 }
 bool ecrire(uint32_t d,const void *s,uint32_t n){
  const uint8_t *q=static_cast<const uint8_t*>(s);
  if(d+n>TAILLE){fautive=true;return false;}
  while(n){
   uint32_t k=256-d%256;if(k>n)k=n;
   const bool entier=reste();
   if(!entier)k=hasard()%(k+1);
   for(uint32_t i=0;i<k;i++){if(o[d+i]!=0xFF)fautive=true;o[d+i]&=q[i];}
   if(!entier)throw Coupure();
   d+=k;q+=k;n-=k;
  }
  return true;
 }
};
using Contenu=std::vector<uint8_t>;  // un fichier à partir de l'octet 8 : sans numéro ni rang
Contenu contenu(const uint8_t *o){return Contenu(o+8,o+vecto::lire32(o+8));}
int main(){
 std::mt19937 hasard(7);
 // De quoi remplir : des fichiers d'un à une vingtaine de secteurs.
 std::vector<std::vector<uint32_t>> fichiers;
 while(fichiers.size()<60){
  Fichier f(hasard);
  for(int i=hasard()%(fichiers.size()%3?4:16)+1;i--;)f.image(hasard()%3==0);
  auto o=f.fichier();
  if(o.size()*4<20*4096)fichiers.push_back(o);
 }
 int gardes=0,refus=0,coupures=0,tasses=0,perdus=0;
 for(int partie=0;partie<300;partie++){
  Flash flash(hasard);
  uint16_t tour=0;
  auto r=std::make_unique<Reserve<Flash>>(flash,tour);
  r->relire();
  std::map<int,Contenu> attendu;
  std::vector<uint32_t> copie;
  bool deplace=false;
  auto memoire=[&](uint32_t n){deplace=true;copie.resize(n/4+1);return reinterpret_cast<uint8_t*>(copie.data());};
  auto juste=[&](const char *quoi){
   bool bon=!flash.fautive&&int(attendu.size())==r->nb;
   for(auto &[n,c]:attendu){const auto *a=r->trouver(n);bon=bon&&a&&contenu(a->o)==c;}
   if(!bon)fprintf(stderr,"partie %d, %s : %d animations au lieu de %d%s\n",partie,quoi,r->nb,int(attendu.size()),flash.fautive?", flash mal employee":"");
   return bon;
  };
  for(int k=0;k<60;k++){
   const int numero=60+hasard()%9;
   const bool coupe=hasard()%3==0;
   flash.avant=coupe?int(hasard()%(hasard()%2?40:400)):-1;
   deplace=false;
   const auto avant=attendu;
   const auto &f=fichiers[hasard()%fichiers.size()];
   const uint8_t *o=reinterpret_cast<const uint8_t*>(f.data());
   const int quoi=hasard()%8;
   const uint32_t libre=r->libre();
   try{
    if(quoi==0){if(r->effacer(numero)!=bool(attendu.count(numero)))return 1;attendu.erase(numero);}
    else if(quoi==1){if(!r->tasser(memoire))return 1;++tasses;}
    else{
     const char *faute=r->garder(o,numero,memoire);
     if(!faute){attendu[numero]=contenu(o);++gardes;}
     else{
      ++refus;
      const auto *a=avant.count(numero)?&avant.at(numero):nullptr;
      const uint32_t rendu=a?Reserve<Flash>::secteurs(uint32_t(a->size()+8)):0;
      if(libre+rendu>=Reserve<Flash>::secteurs(uint32_t(f.size()*4))){fprintf(stderr,"refuse alors qu'il y a la place : %s\n",faute);return 1;}
     }
    }
    flash.avant=-1;
    if(!juste("apres une operation"))return 1;
   }catch(Coupure&){
    // On rallume : tout y est, sauf peut-être ce qu'on était en train de changer.
    ++coupures;flash.avant=-1;
    r=std::make_unique<Reserve<Flash>>(flash,tour);r->relire();
    std::map<int,Contenu> vu;
    for(int i=0;i<r->nb;i++)vu[r->e[i].a.numero()]=contenu(r->e[i].a.o);
    int manque=0;
    for(auto &[n,c]:avant)if(!vu.count(n)||vu[n]!=c){
     if(n==numero&&quoi>1&&vu.count(n)&&vu[n]==contenu(o))continue;  // la nouvelle est déjà là
     if(n==numero&&quoi!=1)continue;                                  // effacée, ou pas la place des deux
     ++manque;
    }
    if(manque>(deplace?1:0)){fprintf(stderr,"coupure : %d animations perdues\n",manque);return 1;}
    perdus+=manque;
    for(auto &[n,c]:vu)if(!(avant.count(n)&&avant.at(n)==c)&&!(n==numero&&c==contenu(o))){fprintf(stderr,"coupure : animation %d inventee\n",n);return 1;}
    attendu=vu;
    if(!juste("apres une coupure"))return 1;
   }
  }
 }
 printf("%d animations gardees, %d refusees faute de place, %d tassements, %d coupures : rien de perdu, sauf %d pendant un deplacement\n",gardes,refus,tasses,coupures,perdus);
}
