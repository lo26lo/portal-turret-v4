#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "carte.h"
#include "film.h"
#include "lecteur.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace carte {
namespace {
struct Fiche{char nom[32];uint32_t duree;};
Fiche *fiches=nullptr;
int total=0;
int fichier=-1;
film::Entete entete;
film::Image *table=nullptr;
uint8_t *tampon=nullptr;
// Mémoire interne, accessible au contrôleur SD : lecture directe des secteurs.
uint8_t *reserver(size_t n){
#ifdef ESP_PLATFORM
 return static_cast<uint8_t*>(heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
#else
 return static_cast<uint8_t*>(malloc(n));
#endif
}
bool lireTout(int f,void *dest,size_t n){
 auto *p=static_cast<uint8_t*>(dest);
 while(n){const ssize_t k=read(f,p,n);if(k<=0)return false;p+=k;n-=size_t(k);}
 return true;
}
void chemin(char *c,size_t n,const char *nom){snprintf(c,n,"%s/%s.oeil",lecteur::RACINE,nom);}
int ouvrirFichier(const char *nom){char c[64];chemin(c,sizeof c,nom);return open(c,O_RDONLY);}
int comparer(const void *a,const void *b){return strcasecmp(static_cast<const Fiche*>(a)->nom,static_cast<const Fiche*>(b)->nom);}
bool charger(int i){
 fichier=ouvrirFichier(fiches[i].nom);
 if(fichier<0)return false;
 struct stat s;
 bool ok=fstat(fichier,&s)==0&&lireTout(fichier,&entete,sizeof entete)&&film::enteteOk(entete);
 if(ok){
  const size_t n=entete.images*sizeof(film::Image);
  table=static_cast<film::Image*>(malloc(n));
  ok=table&&lireTout(fichier,table,n)&&film::tableOk(entete,table,uint32_t(s.st_size));
 }
 if(!tampon)tampon=reserver(film::TAILLE_MAX);
 if(!ok||!tampon){fermer();return false;}
 return true;
}
}
int nombre(){return total;}
const char *nom(int i){return i>=0&&i<total?fiches[i].nom:"?";}
uint32_t duree(int i){return i>=0&&i<total?fiches[i].duree:0;}
int trouver(const char *n){for(int i=0;i<total;i++)if(!strcasecmp(fiches[i].nom,n))return i;return -1;}
void fermer(){
 if(fichier>=0)close(fichier);
 fichier=-1;free(table);table=nullptr;
}
bool ouverte(){return fichier>=0;}
bool chercher(){
 fermer();total=0;
 if(!lecteur::brancher())return false;
 if(!fiches)fiches=static_cast<Fiche*>(malloc(MAXIMUM*sizeof(Fiche)));
 DIR *d=fiches?opendir(lecteur::RACINE):nullptr;
 if(!d)return false;
 while(const dirent *e=readdir(d)){
  const size_t n=strlen(e->d_name);
  // Les « ._nom.oeil » sont des fichiers cachés que macOS ajoute.
  if(total>=MAXIMUM||n<6||n-5>=sizeof(Fiche::nom)||e->d_name[0]=='.'||strcasecmp(e->d_name+n-5,".oeil"))continue;
  Fiche &f=fiches[total];
  memcpy(f.nom,e->d_name,n-5);f.nom[n-5]=0;
  film::Entete h;
  const int x=ouvrirFichier(f.nom);
  if(x<0)continue;
  if(lireTout(x,&h,sizeof h)&&film::enteteOk(h)){f.duree=h.duree;++total;}
  close(x);
 }
 closedir(d);
 qsort(fiches,size_t(total),sizeof(Fiche),comparer);
 return true;
}
bool ouvrir(int i){
 fermer();
 if(i<0||i>=total)return false;
 if(charger(i))return true;
 // Carte retirée puis remise, ou faux contact : un nouvel essai, un seul.
 char voulu[sizeof(Fiche::nom)];strcpy(voulu,fiches[i].nom);
 if(!chercher())return false;
 i=trouver(voulu);
 return i>=0&&charger(i);
}
int indice(uint32_t age){return ouverte()?film::indice(table,int(entete.images),age):0;}
const uint8_t *lire(int n,size_t &taille){
 if(!ouverte()||n<0||n>=int(entete.images))return nullptr;
 const film::Image &x=table[n];
 if(lseek(fichier,off_t(x.debut),SEEK_SET)!=off_t(x.debut)||!lireTout(fichier,tampon,x.taille)){fermer();return nullptr;}
 taille=x.taille;
 return tampon;
}
}
