// Exemple autonome de banc pour un second ESP32-S3.
// Sur la tourelle existante, intégrer seulement le format des 8 pixels.
// Le radar a déjà un lecteur ? Réutiliser ses coordonnées ou ses octets.
#include "ld2450.h"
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

constexpr int ENTREE_RADAR=4; // exemple pour ce banc uniquement
ld::Lecteur analyse;
ld::Mesure positions;
void transmettre(const ld::Mesure &m){
 Pixel p[8]{};
 static_assert(sizeof(p)==24,"8 couleurs RGB");
 ld::encoder(reinterpret_cast<uint8_t*>(p),m,++sequence);
 envoyer(p);
}
void setup(){
 Serial.begin(115200);
 // Pour ce banc, ne connecter que le TX du radar à notre RX.
 Serial1.begin(256000,SERIAL_8N1,ENTREE_RADAR,-1);
 if(!rmtInit(BROCHE_SORTIE,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,20000000)){
  Serial.println("Erreur RMT");while(true)delay(1000);
 }
 rmtSetEOT(BROCHE_SORTIE,0);
}
void loop(){
 while(Serial1.available()){
  int b=Serial1.read();
  if(b>=0&&analyse.ajouter(b,positions))transmettre(positions);
 }
 delay(1);
}
