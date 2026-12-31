#include <Arduino.h>
#include <Preferences.h>
#include <ctype.h>
#include "application.h"
#include "reception.h"
#include "catalogue.h"
#include "ecran.h"
#include "animation.h"
#include "carte.h"

namespace {
Etat etat;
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
// début de la scène, même si une image prend plus de temps à décoder.
constexpr uint8_t eveil[]={2,3,4,11,12,13,0};
constexpr uint8_t alerte[]={2,3,4,5,6,7,8,13,0};
const uint8_t *scene(int n){return n==38?eveil:n==39?alerte:nullptr;}
const char *nom(int n){return n>=carte::PREMIER?carte::nom(n-carte::PREMIER):n==38?"eveil":n==39?"alerte":catalogue[n].nom;}
uint32_t duree(int n){
 if(n>=carte::PREMIER)return carte::duree(n-carte::PREMIER);
 const uint8_t *p=scene(n);
 if(!p)return catalogue[n].duree;
 uint32_t total=0;
 while(*p)total+=catalogue[*p++].duree;
 return total;
}
int clipActif(int n,uint32_t &age){
 const uint8_t *p=scene(n);
 if(!p)return n;
 while(p[1]&&age>=catalogue[*p].duree)age-=catalogue[*p++].duree;
 return *p;
}
unsigned rang=0;
int choixLocal=0;
// Animation jouée au hasard pendant la veille (commande hasard), 0 si aucune.
int fantaisie=0,precedente=0;
unsigned hasardSecondes=0;
uint32_t prochainHasard=0;
bool preparer(int n){return n<carte::PREMIER||carte::ouvrir(n-carte::PREMIER);}
void modeDemo(uint32_t instant){
 rang=0;etat.choisir(Source::Demo,programme[0],instant);
}
// La démo passe les animations de l'œil, puis celles de la carte SD.
void suiteDemo(uint32_t instant){
 for(;;){
  ++rang;
  if(rang<sizeof(programme)){etat.choisir(Source::Demo,programme[rang],instant);return;}
  const int i=int(rang-sizeof(programme));
  if(i>=carte::nombre()){++nbBoucles;modeDemo(instant);return;}
  if(carte::ouvrir(i)){etat.choisir(Source::Demo,carte::PREMIER+i,instant);return;}
 }
}
void quitter(uint32_t maintenant){
 suivi.desactive=false;
 if(etat.connu)etat.choisir(Source::Direct,0,maintenant);
 else etat.choisir(Source::Repete,1,maintenant);
}
void jouer(int n,bool boucle=false){
 if(!preparer(n)){Serial.println("Animation illisible sur la carte SD");return;}
 fantaisie=0;
 suivi.desactive=boucle;
 choixLocal=n;
 etat.choisir(boucle?Source::Repete:Source::Simple,n,millis());
 Serial.printf("%02d %s %s\n",n,nom(n),boucle?"boucle":"");
}
// Pendant la veille, une animation de temps en temps. Une personne détectée
// l'interrompt aussitôt.
void vivre(uint32_t t){
 if(fantaisie&&(etat.source!=Source::Simple||etat.courant!=fantaisie))fantaisie=0;
 if(fantaisie&&suivi.actif(t)){fantaisie=0;quitter(t);return;}
 const bool veille=!affichait&&!suivi.desactive&&!suivi.actif(t)&&etat.source==Source::Repete&&etat.courant==1;
 static uint32_t graine=2463534242u;
 if(!hasardSecondes||!veille){
  graine^=t;
  // Délai voulu, à 25 % près pour rester imprévisible.
  prochainHasard=t+hasardSecondes*(750+graine%501);
  return;
 }
 if(int32_t(t-prochainHasard)<0)return;
 graine^=graine<<13;graine^=graine>>17;graine^=graine<<5;
 // 03 à 37 dans l'œil (01 et 02 sont la veille et la rotation), puis la carte.
 const int choix=35+carte::nombre();
 int k=int(graine%unsigned(choix));
 int n=k<35?3+k:carte::PREMIER+k-35;
 if(n==precedente){k=(k+1)%choix;n=k<35?3+k:carte::PREMIER+k-35;}
 precedente=n;
 if(preparer(n)){etat.choisir(Source::Simple,n,t);fantaisie=n;}
 else prochainHasard=t+hasardSecondes*1000;
}
void afficher(const Trame& f){
 for(auto &p:f.c)Serial.printf(" %02X%02X%02X",p.r,p.g,p.b);
 Serial.println();
}
void aide(){
 Serial.println("OEIL 1.4 | liste | 22 ou jouer 22 | boucle 22 | demo | auto | off");
 Serial.println("etat | lum 1..255 | apprendre 08 | lier 08 FFFFFF | regles | oublier 08");
 Serial.println("test | suivi | paupieres 45 15 | humeur 0..5 | clin | miroir 0..1");
 Serial.println("entree radar ou entree anneau puis redemarrer");
 Serial.println("sd = liste de la carte | sd 3 | sd 3 boucle | hasard 5..999 s (0 = arret)");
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
 for(unsigned i=1;i<=MAX_ID;i++)
  Serial.printf("%02u %-11s %u ms\n",i,nom(i),unsigned(duree(i)));
}
void listeCarte(){
 if(!carte::chercher()){Serial.println("Aucune carte SD lisible (FAT32, 32 Go au plus)");return;}
 Serial.printf("Carte SD : %d animations\n",carte::nombre());
 for(int i=0;i<carte::nombre();i++)Serial.printf("SD %d %s %u ms\n",i+1,carte::nom(i),unsigned(carte::duree(i)));
}
void traitement(char* ligne){
 char *ptr=nullptr,*op=strtok_r(ligne," \t",&ptr);
 if(!op)return;
 char* valeur=strtok_r(nullptr," \t",&ptr);
 char* hex=strtok_r(nullptr," \t",&ptr);
 if(strtok_r(nullptr," \t",&ptr)){aide();return;}
 int n=nombre(valeur);
 const bool valide=n>=1&&n<=int(MAX_ID);
 if(nombre(op)>0&&nombre(op)<=int(MAX_ID)&&!valeur)jouer(nombre(op));
 else if(!strcmp(op,"liste"))liste();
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
 }else if(!strcmp(op,"sd")&&!valeur){
  // La liste referme l'animation en cours : revenir d'abord au mode normal.
  if(etat.courant>=carte::PREMIER)quitter(millis());
  listeCarte();
 }else if(!strcmp(op,"sd")&&n>=1&&n<=carte::nombre()&&(!hex||!strcmp(hex,"boucle"))){
  jouer(carte::PREMIER+n-1,hex!=nullptr);
 }else if(!strcmp(op,"sd")&&n>=1){
  Serial.println("Numero absent de la carte, envoyer sd pour la liste");
 }else if(!strcmp(op,"hasard")&&(n==0||n>=5)){
  hasardSecondes=n;prochainHasard=millis()+n*1000;
  Serial.printf("Hasard %d s %s\n",n,stockage&&mem.putUShort("hasard",n)?"memorise":"temporaire");
 }else if(!strcmp(op,"demo")){suivi.desactive=true;modeDemo(millis());}
 else if(!strcmp(op,"off")){suivi.desactive=true;etat.choisir(Source::Noir,0,millis());}
 else if(!strcmp(op,"auto")){suivi.normal();quitter(millis());}
 else if(!strcmp(op,"etat")){
  if(!uart)compteurs();
  Serial.printf("Suivi images/s=%u.%u intervalleMax=%u ms intervalles>50ms=%u\n",fpsDix/10,fpsDix%10,intervalleMax,retards);
  Serial.printf("Entree=%s miroir=%u tramesRadar=%lu invalides=%lu imagesSuivi=%lu\n",uart?"radar":"anneau",suivi.miroir,suivi.recus,invalides,imagesSuivi);
  Serial.printf("Suivi=%u test=%u X=%d Y=%d age=%lu ms humeur=%d\n",affichait,suivi.essai,suivi.personne.x,suivi.personne.y,(unsigned long)(millis()-suivi.derniere),suivi.humeur);
  Serial.printf("Animations SD=%d hasard=%u s\n",carte::nombre(),hasardSecondes);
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
 else if(valide&&!strcmp(op,"oublier")){
  Table tmp=etat.table; tmp.ligne[n-1]=Regle{};memoriser(tmp);
 }else if(valide&&(!strcmp(op,"apprendre")||!strcmp(op,"lier"))){
  Trame f=etat.dernier;
  if(!strcmp(op,"lier")){
   if(!hex||strlen(hex)!=6){aide();return;}
   for(int j=0;j<6;j++)if(!isxdigit((unsigned char)hex[j])){aide();return;}
   unsigned v=strtoul(hex,nullptr,16);
   for(auto &c:f.c)c={uint8_t(v>>16),uint8_t(v>>8),uint8_t(v)};
  }else if(!etat.connu){Serial.println("Pas de trame a apprendre");return;}
  Table tmp=etat.table;
  if(!tmp.associer(f,n)){Serial.println("Le noir est reserve a l'extinction");return;}
  Serial.printf("Motif pour %02d",n);afficher(f);
  memoriser(tmp);
 }else aide();
}
void usb(){
 static char l[64]{};static size_t i=0;static bool trop=false;
 for(int k=0;k<80&&Serial.available();k++){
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
  else{
   // 01 à 39, puis la carte SD, puis retour à 01.
   int n=choixLocal==int(MAX_ID)?carte::PREMIER:choixLocal+1;
   if(n>=carte::PREMIER+carte::nombre())n=1;
   jouer(n,true);
  }
 }
 avant=appui;
}
void avance(uint32_t t){
 if(etat.source==Source::Attente&&t-etat.debut>=1400)modeDemo(t);
 if(etat.courant==0)return;
 const uint32_t delai=duree(etat.courant);
 if(t-etat.debut<delai)return;
 if(etat.source==Source::Simple){quitter(t);return;}
 if(etat.source==Source::Demo){
  suiteDemo(etat.debut+delai);
 }else if(etat.source==Source::Repete){
  etat.debut+=delai;etat.sale=true;
 }
}
}
void initialiser(){
 Serial.begin(115200);
 pinMode(0,INPUT_PULLUP);
 stockage=mem.begin("oeiltourelle",false);
 if(stockage && mem.getBytesLength("regles")==sizeof(Table)){
  Table tmp{};
  if(mem.getBytes("regles",&tmp,sizeof tmp)==sizeof tmp)etat.table=tmp;
 }
 uart=stockage&&mem.getBool("uart",false);
 suivi.miroir=stockage&&mem.getBool("miroir",false);
 if(uart){regard::ouvrirRadar();etat.choisir(Source::Repete,1,millis());}
 else demarrerReception();
 ecranInit();
 if(carte::chercher())Serial.printf("Carte SD : %d animations\n",carte::nombre());
 hasardSecondes=stockage?mem.getUShort("hasard",0):0;
 etat.debut=millis();aide();
}
void animer(){
 Trame f;
 if(uart){ld::Mesure m{};if(regard::lireRadar(m))trameRadar(m,millis());}
 else for(int n=0;n<48&&lireTrame(f);n++)recevoirDonnees(f,millis());
 usb();bouton();
 const uint32_t t=millis();
 // Carte retirée ou fichier abîmé pendant la lecture.
 if(etat.courant>=carte::PREMIER&&!carte::ouverte()){
  Serial.println("Lecture de la carte SD interrompue");
  if(etat.source==Source::Demo)suiteDemo(t);else quitter(t);
 }
 avance(t);
 vivre(t);
 const bool regardActif=suivi.actif(t)&&etat.source!=Source::Simple&&etat.source!=Source::Noir;
 if(affichait!=regardActif){etat.sale=true;etat.modif=t;affichait=regardActif;}
 const bool stable=!regardActif&&(etat.source==Source::Direct || etat.source==Source::Noir);
 const uint8_t v=(stable&&REPOS_MS&&t-etat.modif>=REPOS_MS)?uint8_t((intensite+3)/4):intensite;
 if(v!=appliquee){luminosite(v);appliquee=v;}
 if(t-derniereImage>=33 && (!stable||etat.sale||fonduEnCours())){
  derniereImage=t;
  cadence(t,regardActif);
  const bool raccord=fonduEnCours();
  const bool noir=etat.source==Source::Noir||(!regardActif&&etat.source==Source::Direct&&NOIR_TOTAL&&etat.dernier.noire());
  // Les scènes 38/39 ont déjà leurs propres raccords internes.
  const int cle=noir?-2:regardActif?-4:etat.source==Source::Attente?1:etat.courant;
  preparerImage(cle,t);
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
 delay(1);
}
