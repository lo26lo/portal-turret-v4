#include <cassert>
#include <vector>
#include <random>
#include <fstream>
#include <iostream>
#include "../OeilTourelle/src/application.cpp"
#include "../OeilTourelle/src/rendu.h"
namespace regard {void dessiner(const Pose&){} void ouvrirRadar(){} bool lireRadar(ld::Mesure &){return false;}}
bool fonduEnCours(){return false;} void preparerImage(int,uint32_t){}
void chargerCarte(SequenceSD&){} void ecranInit(unsigned){} void luminosite(uint8_t){} void publier(int,uint32_t,const Trame&,bool,bool){}
void tempsRendu(uint32_t &d,uint32_t &e,uint32_t &i){d=e=i=0;} bool filmRecevoir(size_t){return false;} void filmJouer(uint32_t,bool){} void banc(){} void envoiContinu(bool){} void infoEcran(){}
void envoiSynchro(bool){} void compoBanc(){} void compoVoir(uint32_t,bool){} void compoEssai(){}
void demarrerReception(){} bool lireTrame(Trame&){return false;} void compteurs(){}

namespace bruit{
int appel=0,id=-1,vol=-1;
void demarrer(){}
void niveau(int v){vol=v;}
void jouer(unsigned n,uint32_t){id=n;appel++;}
void bilan(){}
}
struct Sym{unsigned duration0=0,level0=0,duration1=0,level1=0;};
std::vector<Sym> fil(const Trame& f,std::mt19937 &rand,bool grb,bool leader){
 std::vector<std::pair<int,int>> p;
 if(leader)p.emplace_back(0,137);
 for(auto &c:f.c){
  const auto a=grb?Couleur{c.g,c.r,c.b}:c;
  for(uint8_t v:{a.r,a.g,a.b})for(int m=128;m;m>>=1){
   int high=(m&v?16:7)+int(rand()%5)-2;
   p.emplace_back(1,high);
   p.emplace_back(0,25-high+int(rand()%3)-1);
  }
 }
 p.back().second=leader?0:240;
 std::vector<Sym> s((p.size()+1)/2);
 for(unsigned j=0;j<p.size();j++){
  auto &x=s[j/2];if(j&1){x.duration1=p[j].second;x.level1=p[j].first;}
  else{x.duration0=p[j].second;x.level0=p[j].first;}
 }
 return s;
}
void cmd(const char *a){char ligne[64];strcpy(ligne,a);traitement(ligne);}
int main(){
 std::mt19937 r(132);
 Trame f{},a{};
 for(int i=0;i<12000;i++){
  for(auto &c:f.c)c={uint8_t(r()),uint8_t(r()),uint8_t(r())};
  const bool grb=i%3!=0;
  auto s=fil(f,r,grb,i&1);
  assert(decoder(s.data(),s.size(),a,grb)&&f==a);
  assert(!decoder(s.data(),s.size()-2,a,grb));
  s[41].duration0=1;
  assert(!decoder(s.data(),s.size(),a,grb));
 }
 std::cout<<"12000 trames RGB/GRB avec gigue, 24000 erreurs rejetees\n";
 initialiser();avance(1500);assert(etat.source==Source::Demo);
 bool vus[160]={};
 for(int i=0;i<120000;i+=10){avance(1500+i);if(etat.courant)vus[etat.courant]=true;}
 for(int i=1;i<=37;i++)assert(vus[i]);
 tick=130000;
 etat.recevoir(f,tick);assert(etat.source==Source::Direct);
 cmd("apprendre 08");assert(etat.table.trouver(f)==8);
 etat.recevoir({},tick);etat.recevoir(f,tick);assert(etat.courant==8);
 avance(tick+1700);assert(etat.courant==0);
 etat.recevoir(f,tick+1900);assert(!etat.courant);
 cmd("oublier 08");assert(!etat.table.trouver(f));
 cmd("lier 07 ff0000");Trame rouge{};for(auto&c:rouge.c)c={255,0,0};
 etat.recevoir(rouge,tick);assert(etat.courant==7);
 etat.recevoir(f,tick);assert(etat.courant==7);etat.recevoir({},tick);assert(!etat.courant);
 for(unsigned i=1;i<=54;i++){
  auto spec=fabriquer(i,i+50,i%2);auto s=fil(spec,r,true,false);
  assert(decoder(s.data(),s.size(),a)&&speciale(a));etat.recevoir(a,tick);
  assert((unsigned)etat.courant==i);
  etat.recevoir(a,tick+55);assert(etat.debut==tick);
  assert(etat.source==(i%2?Source::Repete:Source::Simple));
  ++tick;
 }
 etat.recevoir(fabriquer(0,101,false),tick);assert(etat.source==Source::Direct);
 cmd("38");assert(etat.courant==38&&duree(38)==12600);
 uint32_t age=2399;assert(clipActif(38,age)==2&&age==2399);
 age=2400;assert(clipActif(38,age)==3&&age==0);
 age=4100;assert(clipActif(38,age)==4&&age==0);
 avance(tick+12599);assert(etat.courant==38);
 avance(tick+12600);assert(etat.source==Source::Direct);
 cmd("apprendre 39");assert(!etat.table.trouver(Trame{}));
 etat.recevoir(f,tick);cmd("apprendre 39");etat.recevoir(rouge,tick);etat.recevoir(f,tick);
 assert(etat.courant==39);age=duree(39)-2201;assert(clipActif(39,age)==8);
 cmd("boucle 39");avance(tick+duree(39)+5);assert(etat.courant==39&&etat.debut==tick+duree(39));
 cmd("boucle 33");avance(tick+2700);assert(etat.courant==33);
 cmd("off");assert(etat.source==Source::Noir);
 cmd("auto");assert(etat.source==Source::Direct);
 etat.choisir(Source::Simple,8,UINT32_MAX-900);avance(550);assert(etat.courant==8);
 avance(705);assert(etat.courant==0);
 std::cout<<"Demo, regles, doublons, commandes 0 a 54 et debordement de millis OK\n";
 cmd("test");animer();assert(affichait&&suivi.essai);
 cmd("paupieres 81 09");assert(suivi.but.haut>.80f&&suivi.but.bas<.1f);
 cmd("humeur 2");assert(suivi.but.colere==1);cmd("clin");assert(suivi.cligne);
 cmd("off");animer();assert(!affichait);
 cmd("auto");animer();assert(!suivi.essai&&!affichait);
 Trame xy{};ld::Mesure m{};m.p[0]={500,2000};
 ld::encoder((uint8_t*)&xy,m,45);recevoirDonnees(xy,tick);animer();
 assert(affichait&&suivi.personne.x==500);
 tick+=2700;animer();assert(!affichait);
 cmd("suivi");animer();assert(affichait);cmd("miroir 1");assert(suivi.miroir);
 cmd("trio");assert(longueur()==3);
 uint32_t debut=tick;
 for(int i=40;i<=42;i++){
  assert(etat.courant==i&&duree(i)>0);
  tick+=duree(i);
  avance(tick);
 }
 assert(etat.courant==40&&tick-debut==26000);
 cmd("suite");assert(longueur()==12);debut=tick;
 for(int i=43;i<=54;i++){assert(etat.courant==i);tick+=duree(i);avance(tick);}
 assert(etat.courant==43&&tick-debut==98000);
 cmd("film");assert(longueur()==15);debut=tick;
 for(int i=40;i<=54;i++){assert(etat.courant==i);tick+=duree(i);avance(tick);}
 assert(etat.courant==40&&tick-debut==124000);
 cmd("auto");
 auto lire=[&](const char *chaine){
  FILE *file=tmpfile();assert(file);
  fputs(chaine,file);rewind(file);bool ok=sd.lire(file);
  fclose(file);return ok;
 };
 assert(!lire("AUTO=1\n55\n"));assert(!lire("0\n"));assert(!lire("60 90\n"));
 assert(!lire("AUTO=1\n"));
 assert(lire("# programme\r\nAUTO=1\r\n040\r\n54\n001\n"));
 assert(sd.autoStart&&sd.taille==3);
 cmd("carte");assert(etat.courant==40);
 recevoirDonnees(rouge,tick);assert(etat.courant==40);
 tick+=8400;avance(tick);assert(etat.courant==54);
 tick+=duree(54);avance(tick);assert(etat.courant==1);
 cmd("auto");assert(!suivi.desactive);
 cmd("volume 15");assert(bruit::vol==15);
 cmd("volume 101");assert(bruit::vol==15);
 cmd("volume 0");assert(bruit::vol==0);
 cmd("suite");animer();assert(bruit::id==43);int compte=bruit::appel;
 animer();assert(compte==bruit::appel);
 tick=etat.debut+8000;animer();assert(bruit::id==44);
 cmd("off");animer();assert(bruit::id==0);
 cmd("test");animer();assert(bruit::id==1);compte=bruit::appel;
 for(int i=0;i<75;i++){tick+=50;animer();}assert(bruit::appel==compte);
 cmd("jouer 8");animer();assert(bruit::id==8);
 cmd("boucle 1");animer();assert(bruit::id==0);
 std::cout<<"15 scenes, duree et liste microSD OK\n";
 using namespace oeil;
 std::vector<uint16_t> base(W*W),dest(W*W),mini(N*N);
 assert(fond(base.data()));for(unsigned j=FIN_BASE;j<FIN_MASQUE;j+=4+masque[j+3]){
  assert((masque[j+2]>>2)<30);assert((masque[j]|(masque[j+1]<<8)|((masque[j+2]&3)<<16))<W*W);
 }
 Agrandisseur agr;
 for(auto &x:mini)x=0xf81f;
 agr.agrandir(mini.data(),dest.data());assert(dest[233*466+233]==0xf81f);
 Trame mixte{{{255,0,0},{255,100,0},{255,255,0},{0,255,0},{0,255,255},{0,64,255},{158,42,255},{255,24,130}}};
 std::ofstream raw("essai.rgb565",std::ios::binary);
 for(int k=0;k<4;k++){
  direct(dest.data(),base.data(),k==3?mixte:rouge,k<3?k:0,550);
  raw.write((char*)dest.data(),octets);
 }
 direct(dest.data(),base.data(),{},0,0);for(auto p:dest)assert(!p);
 std::ofstream jpg("photos.mjpg",std::ios::binary);
 unsigned nb=0;
 for(int i=3;i<=37;i++){
  const Clip &cl=catalogue[i];
  for(int j=0;j<cl.nombre;j++){
   const auto &v=photos[cl.premier+j];assert(v.taille+ENTETE<=CAPACITE);
   assert(indice(i,v.debut)==cl.premier+j);assert(v.debut<cl.duree);
   jpg.write((const char*)images,ENTETE);jpg.write((const char*)images+v.offset,v.taille);
   nb++;
  }
 }
 std::cout<<"Masque, agrandissement et index de "<<nb<<" images OK\n";
}
