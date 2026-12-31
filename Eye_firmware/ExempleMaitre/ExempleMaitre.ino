// Banc d'essai facultatif pour un DEUXIÈME ESP32 sous Arduino-ESP32 3.3.7.
// Ne pas installer à la place du programme de la tourelle.
// Dans un programme existant, garder le pilote de l'anneau et reprendre
// seulement les huit couleurs RGB définies dans action() puis faire show().
#include <Arduino.h>
#include "esp32-hal-rmt.h"
constexpr int BROCHE_SORTIE = 5; // exemple, à remplacer par l'ancienne sortie DIN
struct Pixel {uint8_t r,g,b;};
rmt_data_t symboles[192];
uint8_t sequence=0;

void envoyer(const Pixel p[8]){
 unsigned n=0;
 for(unsigned i=0;i<8;i++){
  uint8_t grb[3]={p[i].g,p[i].r,p[i].b};
  for(uint8_t b:grb)for(int m=128;m;m>>=1){
   auto &s=symboles[n++];s.level0=1;s.level1=0;
   s.duration0=(b&m)?16:8;s.duration1=25-s.duration0;
  }
 }
 rmtWrite(BROCHE_SORTIE,symboles,192,15);
 delayMicroseconds(350);
}
void action(uint8_t id,bool boucle=false){
 const uint8_t n=++sequence,k=uint8_t(boucle);
 Pixel p[8]={{0x4F,0x45,0x49},{0x4C,0x01,0xA7},{id,n,k},
  {uint8_t(~id),uint8_t(~n),uint8_t(~k)},{0,0,0},{0,0,0},{0,0,0},{0x53,0x33,0x21}};
 // Même numéro pour les trois copies, incrémenté à l'action suivante.
 for(int i=0;i<3;i++){envoyer(p);delay(10);}
}
void setup(){
 Serial.begin(115200);
 if(!rmtInit(BROCHE_SORTIE,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,20000000)){
  Serial.println("Erreur RMT");while(true)delay(1000);
 }
 rmtSetEOT(BROCHE_SORTIE,0);
 delay(2000);
}
void loop(){
 Pixel p[8]{};
 for(unsigned k=0;k<24;k++){
  for(auto &v:p)v={24,0,0};
  p[k%8]={0,150,255};envoyer(p);delay(100);
 }
 for(auto &v:p)v={255,32,22};
 envoyer(p);delay(450);
 action(22);delay(3300); // Coup de foudre puis retour aux 8 couleurs
 action(30);delay(3900); // La mouche
 action(8);delay(2000);  // Animation lumineuse de tir
 action(38);delay(13000); // Rotation, éclats, réveil, regard, clin et retour
}
