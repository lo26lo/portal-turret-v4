#include <Arduino.h>
#include <Preferences.h>
#include <ctype.h>
#include "application.h"
#include "reception.h"
#include "catalogue.h"
#include "ecran.h"
#include "animation.h"
#include "partitionJeu.h"
#include "sequence.h"
#include "son.h"
#include "atelier.h"
#include "sens.h"

namespace {
Etat etat;
Table copie{};
SequenceSD sd{};
int serie=0;

regard::Suivi suivi;
bool uart=false,affichait=false;
unsigned long invalides=0,imagesSuivi=0;
bool radarPresent=false;
void activerSuivi(){
 suivi.desactive=false;suivi.maintien=true;
 etat.choisir(Source::Direct,0,millis());
}
void trameRadar(const ld::Mesure &m,uint32_t t){
 if(!radarPresent){
  radarPresent=true;
  if((etat.source==Source::Attente||etat.source==Source::Demo)&&!suivi.desactive)
   etat.choisir(Source::Repete,1,t);
 }
 suivi.observer(m,t);
}
void recevoirDonnees(const Trame &f,uint32_t t){
 const auto *a=reinterpret_cast<const uint8_t*>(&f);
 if(ld::signature(a)){
  ld::Mesure m{};
  if(ld::extraire(a,m))trameRadar(m,t);else ++invalides;
  return;
 }
 if(etat.source==Source::Demo&&serie!=0&&!speciale(f)){etat.dernier=f;etat.connu=true;return;}
 if(speciale(f)){
  if(etat.cmdConnue&&etat.commande==f)return;

 }
 etat.recevoir(f,t);
 if(speciale(f))suivi.desactive=f.c[2].r&&f.c[2].b;
}
Preferences mem;
bool stockage=false;
uint8_t intensite=LUMIERE_INIT,appliquee=LUMIERE_INIT;
uint32_t derniereImage=0;
unsigned fpsDix=0,intervalleMax=0,retards=0;
void cadence(uint32_t t,bool actif){
 static uint32_t base=0,dernier=0;
 static bool suiviPrecedent=false;
 static unsigned intervalles=0,pire=0;
 if(!actif||!suiviPrecedent){
  base=dernier=t;intervalles=pire=0;suiviPrecedent=actif;
  if(actif)fpsDix=intervalleMax=0;
  return;
 }
 uint32_t dt=t-dernier;dernier=t;
 if(dt>pire)pire=dt;
 if(dt>50)++retards;
 ++intervalles;
 if(t-base>=1000){
  fpsDix=(intervalles*10000u+(t-base)/2)/(t-base);
  intervalleMax=pire;base=t;pire=intervalles=0;
 }
}
uint32_t nbBoucles=0;
const uint8_t programme[]={
 1,2,3,4,11,5,6,7,8,9,10,12,13,14,15,2,3,4,
 30,28,31,23,22,24,33,34,35,32,26,36,37,27,25,29,
 13,16,18,17,19,20,21
};
// Ces deux scènes se commandent comme un clip. Le temps est relatif au
// début de la scène, même si une image prend plus de temps à dessiner.
constexpr uint8_t eveil[]={2,3,4,11,12,13,0};
constexpr uint8_t alerte[]={2,3,4,5,6,7,8,13,0};
// Une animation du client (atelier.h) passe avant celle de l'œil qui a le même numéro.
bool existe(int n){return (n>=1&&n<=int(MAX_ID))||atelier::trouver(n);}
const uint8_t *scene(int n){return atelier::trouver(n)?nullptr:n==38?eveil:n==39?alerte:nullptr;}
const char *nom(int n){
 if(const auto *a=atelier::trouver(n))return a->nom();
 return !existe(n)?"?":n>=40?jeu::noms[n-40]:n==38?"eveil":n==39?"alerte":catalogue[n].nom;
}
uint32_t duree(int n){  // 0 : ce numéro n'existe pas
 if(const auto *a=atelier::trouver(n))return a->duree();
 if(!existe(n))return 0;
 if(n>=40)return jeu::durees[n-40];
 const uint8_t *p=scene(n);
 if(!p)return catalogue[n].duree;
 uint32_t total=0;
 while(*p)total+=duree(*p++);
 return total;
}
int clipActif(int n,uint32_t &age){
 const uint8_t *p=scene(n);
 if(!p)return n;
 for(uint32_t d;p[1]&&age>=(d=duree(*p));p++)age-=d;
 return *p;
}
// Les animations du client qui ont leur propre numéro : la k-ième, ou 0 ; combien.
int nouvelle(unsigned k){int n=MAX_ID;while((n=atelier::suivante(n))&&k)--k;return n;}
unsigned nouvelles(){unsigned k=0;while(nouvelle(k))++k;return k;}
unsigned rang=0;
int choixLocal=0;
int suivant(){
 if(serie==0&&rang>=sizeof(programme))if(const int n=nouvelle(rang-sizeof(programme)))return n;
 return serie==3?43+rang:serie==4||serie==1?40+rang:serie==2?sd.ordre[rang]:programme[rang%sizeof(programme)];
}
unsigned longueur(){return serie==3?12:serie==4?15:serie==1?3:serie==2?sd.taille:sizeof(programme)+nouvelles();}
void modeDemo(uint32_t instant,int choix=0){
 serie=choix;
 rang=0;etat.cmdConnue=false;etat.choisir(Source::Demo,suivant(),instant);
}
void quitter(uint32_t maintenant){

 suivi.desactive=false;
 if(etat.connu)etat.choisir(Source::Direct,0,maintenant);
 else etat.choisir(Source::Repete,1,maintenant);
}
void jouer(int n,bool boucle=false){
 etat.cmdConnue=false;suivi.desactive=boucle;
 choixLocal=n;
 etat.choisir(boucle?Source::Repete:Source::Simple,n,millis());
 Serial.printf("%02d %s %s\n",n,nom(n),boucle?"boucle":"");
}
void afficher(const Trame& f){
 for(auto &p:f.c)Serial.printf(" %02X%02X%02X",p.r,p.g,p.b);
 Serial.println();
}
void aide(){
 Serial.println("OEIL 1.6 | liste | 22 ou jouer 22 | boucle 22 | demo | auto | off");
 Serial.println("40..54 | trio | suite | film | sd 1 ou sd 0 puis redemarrer | carte");
 Serial.println("volume 0..100 | son | sd 1 puis redemarrer");
 Serial.println("atelier | atelier garder 60 | atelier effacer 60 (les animations du client)");
 Serial.println("etat | lum 1..255 | apprendre 08 | lier 08 FFFFFF | regles | oublier 08");
 Serial.println("test | suivi | paupieres 45 15 | humeur 0..5 | clin | miroir 0..1");
 Serial.println("cadre 95.5 -3 2 (taille en %, centre en pixels : l'image dans son trou)");
 Serial.println("tourner 0, 90, 180 ou 270 (l'image, dans le sens des aiguilles d'une montre)");
 Serial.println("entree radar ou entree anneau puis redemarrer");
 Serial.println("Fin de ligne LF ou CR. BOOT bref en marche = clip suivant.");
}
void memoriser(Table &suite){
 if(!stockage||mem.putBytes("regles",&suite,sizeof suite)!=sizeof suite){
  Serial.println("Echec sauvegarde NVS");return;
 }
 etat.table=suite;Serial.println("Sauvegarde OK");
}
int nombre(const char* s){
 if(!s||!*s||strlen(s)>3)return -1;
 for(auto x=s;*x;++x)if(*x<'0'||*x>'9')return -1;
 return atoi(s);
}
void liste(){
 for(int i=1;i;i=i<int(MAX_ID)?i+1:atelier::suivante(i))
  Serial.printf("%02d %-11s %u ms\n",i,nom(i),unsigned(duree(i)));
}
// L'animation à l'essai vient d'arriver : en boucle, ou sur place si on la règle en direct.
void essayer(){
 if(atelier::enDirect()&&etat.source==Source::Repete&&etat.courant==int(ESSAI))etat.sale=true;
 else jouer(ESSAI,true);
}
void commanderAtelier(const char *quoi,const char *valeur){
 const unsigned long n=valeur?strtoul(valeur,nullptr,10):0;
 const bool numero=n>=1&&n<=MAX_PERSO;
 if(!quoi)atelier::lister();
 else if(!strcmp(quoi,"recevoir")||!strcmp(quoi,"direct"))atelier::attendre(n,*quoi=='d');
 else if(!strcmp(quoi,"garder")&&numero){atelier::garder(n);etat.sale=true;}
 else if(!strcmp(quoi,"effacer")&&numero){
  atelier::effacer(n);etat.sale=true;
  if(etat.courant&&!existe(etat.courant))quitter(millis());
 }else aide();
}
// cadre 95.5 -3 2 : la taille de l'image (en % de l'écran) et son centre (en pixels), pour le
// trou où l'écran est monté (ecran.h). L'image suit aussitôt, une ligne claire sur son bord.
// Trois secondes après le dernier changement, la ligne s'en va et le réglage est mémorisé.
Cadre cadre;
bool cadreRegle=false;
uint32_t cadreDepuis=0;
void commanderCadre(char *reste){
 float v[3]={100,0,0};int n=0;
 for(char *fin;n<3&&*reste;n++,reste=fin){v[n]=strtof(reste,&fin);if(fin==reste)break;}
 if(reste[strspn(reste," \t")]){aide();return;}
 if(n){cadre=cadrer({v[0]/100,v[1],v[2]},true);cadreRegle=true;cadreDepuis=millis();etat.sale=true;}
 Serial.printf("CADRE %.1f %.1f %.1f\n",cadre.taille*100,cadre.x,cadre.y);
}
void finirCadre(uint32_t t){
 if(!cadreRegle||t-cadreDepuis<3000)return;
 cadreRegle=false;cadre=cadrer(cadre,false);etat.sale=true;
 Serial.println(stockage&&mem.putBytes("cadre",&cadre,sizeof cadre)==sizeof cadre?"CADRE MEMORISE":"Echec sauvegarde cadre");
}
// tourner 90 : l'image tournée par l'écran lui-même (ecran.h), aussitôt et à chaque démarrage.
// Elle reste au même endroit du trou : le centre de cadre, compté dans le sens de l'image, suit.
int quarts=0;
void commanderTourner(const char *valeur){
 if(valeur){
  const int n=nombre(valeur);
  if(n<0||n>270||n%90){aide();return;}
  for(;quarts!=n/90;quarts=(quarts+1)&3)sens::suivre(cadre.x,cadre.y);
  tourner(quarts);cadre=cadrer(cadre,cadreRegle);etat.sale=true;
 }
 Serial.printf("TOURNE %d\n",quarts*90);
 if(!valeur)return;
 Serial.printf("CADRE %.1f %.1f %.1f\n",cadre.taille*100,cadre.x,cadre.y);
 if(!stockage||!mem.putUChar("quarts",quarts)||mem.putBytes("cadre",&cadre,sizeof cadre)!=sizeof cadre)
  Serial.println("Echec sauvegarde tourner");
}
void traitement(char* ligne){
 char *ptr=nullptr,*op=strtok_r(ligne," \t",&ptr);
 if(!op)return;
 if(!strcmp(op,"cadre")){commanderCadre(ptr?ptr:op+strlen(op));return;}
 char* valeur=strtok_r(nullptr," \t",&ptr);
 char* hex=strtok_r(nullptr," \t",&ptr);
 if(strtok_r(nullptr," \t",&ptr)){aide();return;}
 int n=nombre(valeur);
 const bool valide=existe(n);
#ifdef VECTO_PROFIL
 const bool dessinable=valide&&!scene(n);  // une animation à elle seule
#endif
 if(existe(nombre(op))&&!valeur)jouer(nombre(op));
 else if(!strcmp(op,"atelier"))commanderAtelier(valeur,hex);
 else if(!strcmp(op,"tourner")&&!hex)commanderTourner(valeur);
 else if(!strcmp(op,"volume")&&n>=0&&n<=100&&!hex){
  bruit::niveau(n);bruit::bilan();
 }else if(!strcmp(op,"son"))bruit::bilan();
 else if(!strcmp(op,"liste"))liste();
 else if(!strcmp(op,"banc"))banc();
 else if(!strcmp(op,"noyaux"))essaiNoyaux();
#ifdef VECTO_PROFIL
 else if(!strcmp(op,"profil")&&dessinable&&hex){profil(n,atoi(hex));etat.sale=true;}
 else if(!strcmp(op,"temoin")&&(n==0||n==1)){temoinEcran(n);etat.sale=true;}
 else if(!strcmp(op,"photo"))photo();
 else if((!strcmp(op,"image")||!strcmp(op,"brut"))&&dessinable&&hex){image(n,atoi(hex),*op=='b');etat.sale=true;}
#endif
 else if(!strcmp(op,"film")&&valeur&&!strcmp(valeur,"charge")&&hex)filmRecevoir(strtoul(hex,nullptr,10));
 else if(!strcmp(op,"film")&&valeur&&(!strcmp(valeur,"joue")||!strcmp(valeur,"libre"))){
  const int s=hex?nombre(hex):5;
  filmJouer(uint32_t(s>0&&s<=120?s:5)*1000,!strcmp(valeur,"libre"));
  etat.sale=true;  // l'animation habituelle reprend avec une image entière
 }
 else if(!strcmp(op,"synchro")&&(n==0||n==1)){
  envoiSynchro(n);Serial.println(n?"Chaque image derriere le balayage de la dalle":"Sans synchro (jusqu'au redemarrage)");
 }
 else if(!strcmp(op,"continu")&&(n==0||n==1)){
  envoiContinu(n);Serial.println(n?"Envoi continu":"Envoi par bandes (secours, jusqu'au redemarrage)");
 }else if(!strcmp(op,"horloge")&&(n==40||n==80)){
  // Le bus de l'écran passe par la matrice GPIO : 40 MHz garantis, 80 à essayer.
  if(stockage&&mem.putUChar("horloge",n)){Serial.printf("Horloge ecran %d MHz memorisee, redemarrage\n",n);Serial.flush();delay(100);ESP.restart();}
  else Serial.println("Echec sauvegarde horloge");
 }
 else if(!strcmp(op,"suite")||!strcmp(op,"film")){
  suivi.desactive=true;modeDemo(millis(),!strcmp(op,"suite")?3:4);
 }else if(!strcmp(op,"trio")){
  suivi.desactive=true;modeDemo(millis(),1);
 }else if(!strcmp(op,"sd")&&(n==0||n==1)){
  Serial.println(stockage&&mem.putBool("microsd",n)?"Option SD memorisee. Redemarrer.":"Echec sauvegarde");
 }else if(!strcmp(op,"carte")){
  if(sd.taille){suivi.desactive=true;modeDemo(millis(),2);}
  else Serial.printf("SD %s. Verifier sd 1 et redemarrer.\n",sd.message);
 }
 else if(!strcmp(op,"test")){
  activerSuivi();suivi.test(millis());Serial.println("Essai gauche-droite");
 }else if(!strcmp(op,"suivi")){
  suivi.normal();activerSuivi();Serial.println("Suivi continu");
 }else if(!strcmp(op,"paupieres")&&n>=0&&n<=100&&nombre(hex)>=0&&nombre(hex)<=100){
  activerSuivi();suivi.regler(n,nombre(hex));
 }else if(!strcmp(op,"humeur")&&n>=0&&n<=5){
  activerSuivi();suivi.expression(n);
 }else if(!strcmp(op,"clin")){
  activerSuivi();suivi.clin(millis());
 }else if(!strcmp(op,"miroir")&&(n==0||n==1)){
  suivi.miroir=n;
  Serial.println(stockage&&mem.putBool("miroir",n)?"Miroir memorise":"Miroir temporaire");
 }else if(!strcmp(op,"entree")&&valeur&&(!strcmp(valeur,"radar")||!strcmp(valeur,"anneau"))){
  if(stockage&&mem.putBool("uart",!strcmp(valeur,"radar")))
   Serial.printf("Entree %s memorisee. Redemarrer pour appliquer.\n",valeur);
  else Serial.println("Echec sauvegarde entree");
 }else if(!strcmp(op,"demo")){suivi.desactive=true;modeDemo(millis());}
 else if(!strcmp(op,"off")){suivi.desactive=true;etat.choisir(Source::Noir,0,millis());}
 else if(!strcmp(op,"auto")){suivi.normal();quitter(millis());}
 else if(!strcmp(op,"etat")){
  if(!uart)compteurs();
  bruit::bilan();
  Serial.printf("SD %s, %u entrees.\n",sd.message,sd.taille);
  Serial.printf("Suivi images/s=%u.%u intervalleMax=%u ms intervalles>50ms=%u\n",fpsDix/10,fpsDix%10,intervalleMax,retards);
 {uint32_t dessin,envoi,images;tempsRendu(dessin,envoi,images);
  Serial.printf("Rendu %lu images : preparation %lu us, dessin et envoi %lu us par image\n",(unsigned long)images,(unsigned long)dessin,(unsigned long)envoi);}
  infoEcran();
  Serial.printf("Entree=%s miroir=%u tramesRadar=%lu invalides=%lu imagesSuivi=%lu\n",uart?"radar":"anneau",suivi.miroir,suivi.recus,invalides,imagesSuivi);
  Serial.printf("Suivi=%u test=%u X=%d Y=%d age=%lu ms humeur=%d\n",affichait,suivi.essai,suivi.personne.x,suivi.personne.y,(unsigned long)(millis()-suivi.derniere),suivi.humeur);
  Serial.printf("Mode=%d clip=%d lum=%u PSRAM=%u tours=%lu\n",int(etat.source),etat.courant,appliquee,ESP.getPsramSize(),(unsigned long)nbBoucles);
  if(etat.connu){Serial.print("RGB");afficher(etat.dernier);}
  else Serial.println("Aucune trame de couleurs recue");
 }else if(!strcmp(op,"lum")&&n>0&&n<=255){
  intensite=n;etat.modif=millis();Serial.printf("Luminosite %u\n",intensite);
 }else if(!strcmp(op,"regles")){
  unsigned num=0;
  for(const Regle &r:etat.table.ligne)if(r.action){Serial.printf("%02u",r.action);afficher(r.motif);++num;}
  Serial.printf("%u associations\n",num);
 }else if(valide&&!strcmp(op,"jouer"))jouer(n);
 else if(valide&&!strcmp(op,"boucle"))jouer(n,true);
 else if(n>=1&&n<=int(MAX_PERSO)&&!strcmp(op,"oublier")){
  Table &tmp=copie;tmp=etat.table;tmp.oublier(n);memoriser(tmp);
 }else if(valide&&(!strcmp(op,"apprendre")||!strcmp(op,"lier"))){
  Trame f=etat.dernier;
  if(!strcmp(op,"lier")){
   if(!hex||strlen(hex)!=6){aide();return;}
   for(int j=0;j<6;j++)if(!isxdigit((unsigned char)hex[j])){aide();return;}
   unsigned v=strtoul(hex,nullptr,16);
   for(auto &c:f.c)c={uint8_t(v>>16),uint8_t(v>>8),uint8_t(v)};
  }else if(!etat.connu){Serial.println("Pas de trame a apprendre");return;}
  Table &tmp=copie;tmp=etat.table;
  if(!tmp.associer(f,n)){Serial.println(f.noire()?"Le noir est reserve a l'extinction":"Plus de place dans les regles");return;}
  Serial.printf("Motif pour %02d",n);afficher(f);
  memoriser(tmp);
 }else aide();
}
void usb(){
 static char l[64]{};static size_t i=0;static bool trop=false;
 if(atelier::enReception()){if(atelier::recevoir())essayer();return;}
 for(int k=0;k<80&&Serial.available()&&!atelier::enReception();k++){
  int c=Serial.read();if(c<0)break;
  if(c=='\n'||c=='\r'){
   if(i&&!trop){l[i]=0;traitement(l);}
   if(trop)Serial.println("Commande trop longue");
   i=0;trop=false;
  }else if(i<sizeof(l)-1)l[i++]=tolower((unsigned char)c);
  else trop=true;
 }
}
void bouton(){
 static bool avant=false;static uint32_t depuis=0;
 bool appui=digitalRead(0)==LOW;uint32_t t=millis();
 if(appui&&!avant)depuis=t;
 if(!appui&&avant&&t-depuis>=35){
  if(t-depuis>1050)quitter(t);
  else{const int n=choixLocal<int(MAX_ID)?choixLocal+1:atelier::suivante(choixLocal);jouer(n?n:1,true);}
 }
 avant=appui;
}
void avance(uint32_t t){
 if(etat.source==Source::Attente&&t-etat.debut>=1400)modeDemo(t);
 if(etat.courant==0)return;
 const uint32_t delai=duree(etat.courant);
 if(t-etat.debut<delai)return;
 if(etat.source==Source::Simple||(!delai&&etat.source!=Source::Demo)){quitter(t);return;}
 if(etat.source==Source::Demo){
  rang=(rang+1)%longueur();
  if(!rang)++nbBoucles;
  etat.choisir(Source::Demo,suivant(),etat.debut+delai);
 }else if(etat.source==Source::Repete){
  etat.debut+=(t-etat.debut)/delai*delai;etat.sale=true;
 }
}
}
void initialiser(){
 // Ce qui déborde de ce tampon est perdu : les deux blocs de 2 Ko en route d'une animation
 // du client (atelier.h) y tiennent entiers, ou un bloc de 4 Ko d'un film d'essai.
#ifdef FILM_ESSAI
 Serial.setRxBufferSize(8192);
#else
 Serial.setRxBufferSize(4096+64);
#endif
 Serial.begin(115200);
 pinMode(0,INPUT_PULLUP);
 stockage=mem.begin("oeiltourelle",false);
 if(stockage){
  size_t n=mem.getBytesLength("regles");
  if((n==sizeof(Table)||n==39*sizeof(Regle)||n==42*sizeof(Regle))&&mem.getBytes("regles",&copie,n)==n)etat.table=copie;
  if(mem.getBool("microsd",false))chargerCarte(sd);
 }
 uart=stockage&&mem.getBool("uart",false);
 suivi.miroir=stockage&&mem.getBool("miroir",false);
 if(uart){regard::ouvrirRadar();etat.choisir(Source::Repete,1,millis());}
 else demarrerReception();
 if(stockage&&mem.getBytesLength("cadre")==sizeof cadre)mem.getBytes("cadre",&cadre,sizeof cadre);
 cadre=cadrer(cadre,false);
 quarts=stockage?mem.getUChar("quarts",0)&3:0;tourner(quarts);
 ecranInit(stockage?mem.getUChar("horloge",40):40);
 atelier::ouvrir();
 bruit::demarrer();bruit::bilan();
 etat.debut=millis();
 if(sd.taille&&sd.autoStart){suivi.desactive=true;modeDemo(millis(),2);}
 aide();
}
void animer(){
 Trame f;
 if(uart){ld::Mesure m{};if(regard::lireRadar(m))trameRadar(m,millis());}
 else for(int n=0;n<48&&lireTrame(f);n++)recevoirDonnees(f,millis());
 usb();bouton();
 const uint32_t t=millis();
 avance(t);
 finirCadre(t);
 const bool regardActif=suivi.actif(t)&&etat.source!=Source::Simple&&etat.source!=Source::Noir;
 if(affichait!=regardActif){etat.sale=true;etat.modif=t;affichait=regardActif;}
 // Une lecture par scène, même si la boucle graphique redessine 60 fois par seconde.
 // Pendant le suivi, un seul son à l’acquisition. Le reste du temps, le radar reste discret.
 static int sonPrecedent=-1;
 static uint32_t origineSon=0,dernierContact=0;
 static bool dejaVu=false;
 const int piste=regardActif?-1:etat.courant;
 if(piste!=sonPrecedent||(piste>0&&origineSon!=etat.debut)){
  if(regardActif){
   if(!dejaVu||t-dernierContact>=6500){bruit::jouer(1,0);dernierContact=t;dejaVu=true;}
   else bruit::jouer(0,0);
  }else if(piste==1&&etat.source==Source::Repete)bruit::jouer(0,0);
  else bruit::jouer(piste,t-etat.debut);
  sonPrecedent=piste;origineSon=etat.debut;
 }
 const bool stable=!regardActif&&(etat.source==Source::Direct || etat.source==Source::Noir);
 const uint8_t v=(stable&&REPOS_MS&&t-etat.modif>=REPOS_MS)?uint8_t((intensite+3)/4):intensite;
 if(v!=appliquee){luminosite(v);appliquee=v;}
 const bool image=t-derniereImage>=IMAGE_MS && (!stable||etat.sale||fonduEnCours());
 if(image){
  derniereImage=t;
  cadence(t,regardActif);
  const bool raccord=fonduEnCours();
  const bool noir=etat.source==Source::Noir||(!regardActif&&etat.source==Source::Direct&&NOIR_TOTAL&&etat.dernier.noire());
  // Les scènes 38/39 ont déjà leurs propres raccords internes.
  const int cle=noir?-2:regardActif?-4:etat.source==Source::Attente?1:etat.courant;
  if(!preparerImage(cle,t))return;
  if(regardActif){
   regard::dessiner(suivi.avancer(t));++imagesSuivi;
  }else{
   const int id=etat.source==Source::Attente?1:etat.courant;
   uint32_t age=t-etat.debut;
   const int numero=clipActif(id,age);
   publier(numero,age,etat.dernier,etat.source==Source::Noir,etat.sale||(raccord&&!fonduEnCours()));
  }
  etat.sale=false;
 }
 if(!image)delay(1);  // après une image, la suivante attend déjà
}
