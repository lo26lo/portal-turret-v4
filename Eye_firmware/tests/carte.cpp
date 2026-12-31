// Carte SD : fichiers réels dans un dossier, œil complet, radar simulé.
//   g++ -std=c++17 -O2 -I tests/substituts tests/carte.cpp OeilTourelle/src/carte.cpp -o carte && ./carte
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>
#include <unistd.h>
#include "../OeilTourelle/src/application.cpp"
#include "../OeilTourelle/src/film.h"
#include "../OeilTourelle/src/lecteur.h"

static std::string dossier;static bool presente=true;static int branchements=0;
namespace lecteur {const char *const RACINE="sdtest";
bool brancher(){++branchements;return presente;} void debrancher(){}}
static int vu=0;static bool lisible=true;static uint32_t ageVu=0;static int lues=0;
namespace regard {void dessiner(const Pose &){} void ouvrirRadar(){}
static int cible=0;static unsigned prochaine=0;
bool lireRadar(ld::Mesure &m){if(tick-prochaine>1u<<31||tick<prochaine)return false;prochaine=tick+100;m={};if(cible)m.p[0]={int16_t(cible),2000};return true;}}
bool fonduEnCours(){return false;} void preparerImage(int,uint32_t){} void ecranInit(){} void luminosite(uint8_t){}
void demarrerReception(){} bool lireTrame(Trame&){return false;} void compteurs(){}
// Même décision que ecran.cpp : lecture ratée ou image fausse = fichier refermé.
void publier(int id,uint32_t age,const Trame&,bool,bool){
 vu=id;ageVu=age;
 if(id>=carte::PREMIER){
  size_t n=0;const int i=carte::indice(age);const uint8_t *p=carte::lire(i,n);
  if(!p||!lisible){carte::fermer();return;}
  assert(p[0]==0xff&&p[1]==0xd8&&p[2]==uint8_t(i));++lues;
 }
}
static void ecrire(const std::string &nom,int images,uint32_t pas,int abime=0){
 film::Entete e{};memcpy(e.marque,"OEILSD1",8);e.images=images;e.duree=images*pas;e.cote=192;
 std::vector<film::Image> t(images);std::vector<uint8_t> f;
 uint32_t pos=(24+12*images+511)/512*512;
 for(int i=0;i<images;i++){t[i]={pos,uint32_t(600+i%7),i*pas};pos+=1024;}
 if(abime==1)e.marque[6]='9';
 if(abime==2)t[images-1].debut=0x7fffff00;
 if(abime==3)t[1].instant=0;
 if(abime==4)t[2].taille=film::TAILLE_MAX+1;
 if(abime==5)e.images=0xffffffff;
 if(abime==6)t[1].debut+=4;
 f.resize(pos);memcpy(f.data(),&e,24);memcpy(f.data()+24,t.data(),12*images);
 for(int i=0;i<images;i++)if(t[i].debut<pos){auto *p=&f[t[i].debut&~511u];p[0]=0xff;p[1]=0xd8;p[2]=uint8_t(i);}
 if(abime==7)f.resize(pos-900);                                  // copie interrompue
 if(abime==8)f.resize(10);
 FILE *x=fopen(("sdtest/"+nom).c_str(),"wb");fwrite(f.data(),1,f.size(),x);fclose(x);
}
static void commande(const char *s){char l[64];strcpy(l,s);traitement(l);}
static void laisser(unsigned ms){const unsigned d=tick;while(tick-d<ms)animer();}

int main(){
 // Dernière image commencée, bornes comprises.
 film::Image t[4]={{0,0,0},{0,0,40},{0,0,100},{0,0,101}};
 for(uint32_t a=0;a<200;a++){int v=0;for(int i=0;i<4;i++)if(t[i].instant<=a)v=i;assert(film::indice(t,4,a)==v);}
 assert(system("rm -rf sdtest && mkdir sdtest")==0);
 uart=true;etat.choisir(Source::Repete,1,tick);
 presente=false;commande("sd");assert(!carte::nombre());          // pas de lecteur : rien ne change
 commande("sd 1");laisser(100);assert(vu==1);
 commande("demo");laisser(1000);for(unsigned i=0;i<sizeof(programme);i++){assert(etat.courant<=37);laisser(duree(etat.courant));}
 assert(nbBoucles==1);commande("auto");
 presente=true;
 ecrire("zebre.oeil",20,50);ecrire("Abeille.oeil",10,100);ecrire("moyen.oeil",300,33);
 ecrire("._zebre.oeil",3,100);ecrire(std::string(40,'x')+".oeil",3,100);ecrire(".oeil",3,100);ecrire("notes.txt",3,100);
 commande("sd");assert(carte::nombre()==3);                       // tri, casse, fichiers cachés
 assert(std::string(carte::nom(0))=="Abeille"&&std::string(carte::nom(2))=="zebre"&&carte::duree(2)==1000);
 commande("sd 3");laisser(500);assert(vu==102&&etat.source==Source::Simple&&lues>=9);
 laisser(700);assert(vu==1&&etat.source==Source::Repete);         // une fois, puis veille
 commande("sd 1 boucle");laisser(3500);assert(vu==100&&suivi.desactive);
 commande("sd 4");assert(etat.courant==100);commande("sd 1 trois");assert(etat.courant==100);
 commande("auto");laisser(100);assert(vu==1);
 for(int k=1;k<=8;k++){                                           // fichiers abîmés : refusés, l'œil continue
  ecrire("abime.oeil",30,40,k);commande("sd");const int i=carte::trouver("abime");
  if(k==1||k==5||k==8){assert(i<0);continue;}
  assert(i>=0);assert(!carte::ouvrir(i));jouer(carte::PREMIER+i);laisser(200);assert(vu==1);
 }
 unlink("sdtest/abime.oeil");commande("sd");
 commande("sd 2");laisser(300);lisible=false;laisser(100);lisible=true; // image illisible en cours
 assert(vu==1&&etat.source==Source::Repete&&!carte::ouverte());
 // Bouton BOOT : 39 puis la carte puis 01. Démo : la carte passe à la suite.
 commande("demo");std::set<int> vus;for(int i=0;i<200000&&nbBoucles<2;i++){animer();vus.insert(etat.courant);}
 assert(nbBoucles==2&&vus.count(100)&&vus.count(101)&&vus.count(102)&&vus.count(37));
 commande("auto");laisser(200);
 // hasard : arrêté par défaut.
 laisser(200000);assert(etat.courant==1);
 commande("hasard 3");assert(!hasardSecondes);commande("hasard 10");assert(hasardSecondes==10);
 vus.clear();int departs=0;bool avant=false;unsigned debut=tick;
 while(tick-debut<3600000){animer();if(fantaisie&&!avant){++departs;vus.insert(fantaisie);}avant=fantaisie!=0;}
 assert(departs>200&&departs<420&&vus.size()>30&&*vus.begin()>=3&&*vus.rbegin()<=102&&!vus.count(38)&&!vus.count(39));
 assert(vus.count(100)||vus.count(101)||vus.count(102));
 // Animation qui vient de commencer et loin de sa fin.
 while(!fantaisie||tick-etat.debut>100||duree(fantaisie)<1500)animer();
 laisser(300);regard::cible=700;laisser(200);assert(affichait&&!fantaisie); // quelqu'un arrive : priorité au regard
 laisser(30000);assert(affichait&&!fantaisie);                    // jamais pendant le suivi
 regard::cible=0;laisser(2700);assert(!affichait&&!fantaisie);laisser(5000);assert(!fantaisie);
 commande("boucle 1");for(int i=0;i<600;i++){laisser(100);assert(vu==1&&!fantaisie);}    // veille demandée exprès : on n'y touche pas
 commande("off");laisser(60000);assert(etat.source==Source::Noir);
 commande("boucle 22");laisser(60000);assert(vu==22);
 commande("auto");while(!fantaisie)animer();commande("jouer 5");laisser(100);assert(!fantaisie&&vu==5);
 commande("hasard 0");laisser(100000);assert(etat.courant==1);
 // Carte retirée pendant la démo et le hasard : l'œil continue sans elle.
 assert(system("rm -rf sdtest")==0);presente=false;carte::fermer();
 branchements=0;commande("sd 1");assert(!carte::nombre()&&branchements==1);laisser(100);assert(vu==1);
 commande("hasard 5");laisser(120000);commande("hasard 0");commande("auto");laisser(4000);assert(vu==1);
 puts("carte SD : ok");
}
