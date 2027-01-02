#include <Arduino.h>
#include "esp_partition.h"
#include "atelier.h"
#include "reserve.h"
#include "ecran.h"
namespace atelier {
namespace {
struct Partition {
 const esp_partition_t *p=nullptr;const uint8_t *o=nullptr;
 uint32_t taille()const{return p?p->size:0;}
 const uint8_t *lire()const{return o;}
 bool effacer(uint32_t d,uint32_t n){return esp_partition_erase_range(p,d,n)==ESP_OK;}
 bool ecrire(uint32_t d,const void *s,uint32_t n){return esp_partition_write(p,d,s,n)==ESP_OK;}
} flash;
uint16_t tour=0;
Reserve<Partition> reserve(flash,tour);

// Ce qui arrive s'écrit dans le tampon qui n'est pas à l'écran, pendant que l'œil continue.
constexpr size_t BLOC=2048,TAILLE_MAX=3<<20,PAS=1<<16;
struct Tampon {uint8_t *o=nullptr;size_t place=0;} tampons[2];
int prochain=0;
vecto::Perso essai;
struct {uint8_t *o=nullptr;size_t taille=0,lu=0,rendu=0;uint32_t dernier=0;bool direct=false;} arrivee;
bool venueEnDirect=false;
// De quoi tenir une animation le temps de la déplacer.
struct Copie {
 uint8_t *o=nullptr;
 uint8_t *operator()(uint32_t n){return o=static_cast<uint8_t*>(ps_malloc(n));}
 ~Copie(){free(o);}
};
void refuser(const char *raison){Serial.printf("ATELIER NON %s\n",raison);Serial.flush();}
// Avant de toucher à la flash : l'image à l'écran en vient peut-être.
bool ouverte(){
 if(!flash.p){refuser("pas de place reservee : flasher l'oeil en entier (table de partitions)");return false;}
 lacher(flash.o,flash.taille());
 return true;
}
}
void ouvrir(){
 flash.p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,esp_partition_subtype_t(0x40),"atelier");
 const void *o=nullptr;esp_partition_mmap_handle_t poignee;
 if(!flash.p||esp_partition_mmap(flash.p,0,flash.p->size,ESP_PARTITION_MMAP_DATA,&o,&poignee)!=ESP_OK){flash.p=nullptr;return;}
 flash.o=static_cast<const uint8_t*>(o);
 reserve.relire();
}
const vecto::Perso *trouver(int numero){
 if(numero==int(ESSAI))return essai?&essai:nullptr;
 return reserve.trouver(numero);
}
int suivante(int numero){
 int n=0;
 for(int i=0;i<reserve.nb;i++){const int k=reserve.e[i].a.numero();if(k>numero&&(!n||k<n))n=k;}
 return n;
}
void lister(){
 auto une=[](int numero,const vecto::Perso &a){
  Serial.printf("ATELIER %d %d %lu %s\n",numero,a.images(),(unsigned long)a.taille(),a.nom());
 };
 Serial.printf("ATELIER LISTE %d %lu %lu\n",reserve.nb,(unsigned long)reserve.libre(),(unsigned long)flash.taille());
 for(int n=0;(n=suivante(n));)une(n,*reserve.trouver(n));
 if(essai)une(ESSAI,essai);
 Serial.println("ATELIER FIN");Serial.flush();
}
void attendre(size_t taille,bool direct){
 if(taille<=vecto::Perso::ENTETE||taille>TAILLE_MAX||taille&3){refuser("taille");return;}
 Tampon &t=tampons[prochain];
 lacher(t.o,t.place);
 if(t.place<taille){
  free(t.o);t.place=(taille+PAS-1)&~(PAS-1);
  t.o=static_cast<uint8_t*>(ps_malloc(t.place));
  if(!t.o){t.place=0;refuser("pas assez de memoire");return;}
 }
 arrivee={t.o,taille,0,0,millis(),direct};
 Serial.println("ATELIER PRET");Serial.flush();
}
bool enReception(){return arrivee.o;}
bool enDirect(){return venueEnDirect;}
bool recevoir(){
 auto &a=arrivee;
 const int n=Serial.available();
 if(n<=0){
  if(millis()-a.dernier>3000){a.o=nullptr;refuser("interrompue");}
  return false;
 }
 a.dernier=millis();
 if(!a.lu&&(Serial.peek()=='\n'||Serial.peek()=='\r')){Serial.read();return false;}  // la fin de la ligne de commande
 a.lu+=Serial.read(a.o+a.lu,size_t(n)<a.taille-a.lu?size_t(n):a.taille-a.lu);
 while(a.rendu<a.lu&&(a.lu-a.rendu>=BLOC||a.lu==a.taille)){Serial.write('+');a.rendu+=BLOC;}
 if(a.lu<a.taille)return false;
 const uint8_t *o=a.o;a.o=nullptr;
 if(const char *faute=vecto::verifier(o,a.taille)){refuser(faute);return false;}
 essai={o,++tour};venueEnDirect=a.direct;prochain^=1;
 Serial.printf("ATELIER OK %d %s\n",essai.images(),essai.nom());Serial.flush();
 return true;
}
void garder(int numero){
 if(!essai){refuser("rien a garder : envoyer d'abord une animation");return;}
 if(!ouverte())return;
 Copie copie;
 const char *faute=reserve.garder(essai.o,numero,copie);
 if(faute)refuser(faute);
 else{Serial.printf("ATELIER GARDEE %d %lu\n",numero,(unsigned long)reserve.libre());Serial.flush();}
}
bool effacer(int numero){
 if(!ouverte())return false;
 if(!reserve.effacer(numero)){refuser("aucune de ce numero");return false;}
 Serial.printf("ATELIER EFFACEE %d %lu\n",numero,(unsigned long)reserve.libre());Serial.flush();
 return true;
}
}
