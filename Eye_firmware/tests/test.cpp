// Les trames de l'anneau, les commandes, les séquences et la liste microSD, sur la vraie application.
#undef NDEBUG
#include <cassert>
#include <vector>
#include <random>
#include <iostream>
#include <map>
#include <array>
#include "../OeilTourelle/src/application.cpp"
namespace regard {void dessiner(const Pose&){} void ouvrirRadar(){} bool lireRadar(ld::Mesure &){return false;}}
bool fonduEnCours(){return false;} bool preparerImage(int,uint32_t){return true;}
void chargerCarte(SequenceSD&){} void ecranInit(unsigned){} Cadre cadrer(Cadre c,bool){return c;} int quartsEcran=0;void tourner(int q){quartsEcran=q;} void luminosite(uint8_t){} void publier(int,uint32_t,const Trame&,bool,bool){}
void tempsRendu(uint32_t &d,uint32_t &e,uint32_t &i){d=e=i=0;} bool filmRecevoir(size_t){return false;} void filmJouer(uint32_t,bool){} void banc(){} void envoiContinu(bool){} void infoEcran(){}
void envoiSynchro(bool){} void essaiNoyaux(){}
void demarrerReception(){} bool lireTrame(Trame&){return false;} void compteurs(){}

// Les animations du client, sans la flash ni l'USB : l'en-tête de chacune.
namespace atelier {
std::map<int,std::array<uint8_t,48>> entetes;
std::map<int,vecto::Perso> gardees;
bool direct=false;
void poser(int n,int images){
 auto &o=entetes[n];o={};o[6]=uint8_t(n);o[16]=uint8_t(images);o[17]=uint8_t(images>>8);strcpy(reinterpret_cast<char*>(&o[24]),"Mienne");
 gardees[n]={o.data(),1};
}
const vecto::Perso *trouver(int n){const auto i=gardees.find(n);return i==gardees.end()?nullptr:&i->second;}
int suivante(int n){const auto i=gardees.upper_bound(n);return i==gardees.end()||i->first>int(MAX_PERSO)?0:i->first;}
void ouvrir(){} void lister(){} void attendre(size_t,bool){} bool enReception(){return false;} bool recevoir(){return false;} bool enDirect(){return direct;}
void garder(int n){poser(n,90);} bool effacer(int n){return gardees.erase(n);}
}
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
 assert(!lire("AUTO=1\n100\n"));assert(!lire("0\n"));assert(!lire("60 90\n"));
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
 // Les animations du client.
 cmd("auto");const int avant=etat.courant;
 cmd("60");assert(etat.courant==avant&&!duree(60));cmd("boucle 60");assert(etat.courant==avant);
 etat.recevoir(fabriquer(61,1,true),tick);avance(tick+20);assert(etat.courant!=61);  // commandée, mais pas là
 cmd("atelier garder 60");cmd("atelier garder 22");cmd("atelier garder 2");
 cmd("60");assert(etat.courant==60&&duree(60)==1500&&!strcmp(nom(60),"Mienne"));
 assert(duree(22)==1500&&duree(23)==catalogue[23].duree&&duree(38)==12600-catalogue[2].duree+1500);
 age=1500;assert(clipActif(38,age)==3&&age==0);
 cmd("boucle 60");tick+=100000;avance(tick);assert(etat.courant==60&&tick-etat.debut<1500);  // rattrape d'un coup
 cmd("lier 60 00ff00");Trame vert{};for(auto&c:vert.c)c={0,255,0};
 assert(etat.table.trouver(vert)==60);cmd("lier 61 00ff00");assert(etat.table.trouver(vert)==60);
 etat.recevoir(fabriquer(60,9,false),tick);assert(etat.courant==60&&etat.source==Source::Simple);
 cmd("demo");assert(longueur()==sizeof programme+1);
 bool vue=false;for(int i=0;i<200000;i+=10){avance(tick+=10);vue|=etat.courant==60;}
 assert(vue);
 cmd("boucle 60");cmd("atelier effacer 60");assert(etat.courant!=60&&!existe(60)&&longueur()==sizeof programme);
 cmd("oublier 60");assert(!etat.table.trouver(vert));
 cmd("atelier effacer 2");cmd("atelier effacer 22");assert(duree(38)==12600&&duree(22)==catalogue[22].duree);
 atelier::poser(ESSAI,1);atelier::direct=false;essayer();
 assert(etat.courant==int(ESSAI)&&etat.source==Source::Repete&&duree(ESSAI)==16);
 tick+=5;const uint32_t depuis=etat.debut;
 atelier::direct=true;etat.sale=false;essayer();assert(etat.debut==depuis&&etat.sale);  // réglée en direct : sur place
 atelier::direct=false;essayer();assert(etat.debut==tick);
 atelier::gardees.clear();cmd("auto");
 // Une règle par numéro, 54 en tout.
 Table regles{};
 for(int i=1;i<=54;i++){Trame t{};t.c[0]={uint8_t(i),1,1};assert(regles.associer(t,i));}
 {Trame t{};t.c[0]={200,1,1};assert(!regles.associer(t,60));assert(regles.associer(t,7)&&regles.trouver(t)==7);t.c[0]={7,1,1};assert(!regles.trouver(t));}
 std::cout<<"Animations du client : a la place d'une autre, a leur numero, en demo, effacees OK\n";
 // L'écran tourne l'image ; son centre, compté dans le sens de l'image, reste où il est dans le trou.
 auto place=[](int q,float x,float y){return quartsEcran==q&&quarts==q&&cadre.x==x&&cadre.y==y&&cadre.taille==.94f;};
 cmd("cadre 94 3 -2");assert(place(0,3,-2));
 cmd("tourner 90");assert(place(1,-2,-3));
 cmd("tourner 270");assert(place(3,2,3));
 for(const char *refus:{"tourner","tourner 45","tourner 360","tourner -90","tourner x","tourner 0 1"}){cmd(refus);assert(place(3,2,3));}
 cmd("tourner 180");assert(place(2,-3,2));
 cmd("tourner 0");assert(place(0,3,-2));cmd("cadre 100 0 0");
 std::cout<<"Taille, place et sens de l'image OK\n";
 assert(sizeof catalogue/sizeof *catalogue==38);
 for(int i=1;i<=37;i++)assert(catalogue[i].duree>=700&&strlen(catalogue[i].nom)<12);
 std::cout<<"Catalogue de 37 clips OK\n";
}
