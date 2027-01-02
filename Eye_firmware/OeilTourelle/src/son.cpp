#include <Arduino.h>
#include "driver/i2s_std.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "config.h"
#include "son.h"
#include "ima.h"

namespace bruit {
namespace {
Piste pistes[MAX_PERSO+1];
unsigned total=0,octets=0,rejets=0;
const char *etatSon="aucun fichier";
i2s_chan_handle_t tx=nullptr;
QueueHandle_t boite=nullptr;
struct Ordre {unsigned n;uint32_t debut;int volume;};
Ordre demande{0,0,32};
constexpr int PA=46, ALIM=16;
bool codec(){
 // ES8311 esclave, MCLK = 256 x 24 kHz, I2S Philips 16 bits, sortie seule.
 i2c_master_bus_config_t bus{};
 bus.i2c_port=I2C_NUM_0;bus.sda_io_num=GPIO_NUM_47;bus.scl_io_num=GPIO_NUM_48;
 bus.clk_source=I2C_CLK_SRC_DEFAULT;bus.glitch_ignore_cnt=7;bus.flags.enable_internal_pullup=true;
 i2c_master_bus_handle_t b=nullptr;i2c_master_dev_handle_t dev=nullptr;
 if(i2c_new_master_bus(&bus,&b)!=ESP_OK)return false;
 i2c_device_config_t d{};
 d.dev_addr_length=I2C_ADDR_BIT_LEN_7;d.device_address=0x18;d.scl_speed_hz=100000;
 bool ok=i2c_master_bus_add_device(b,&d,&dev)==ESP_OK;
 const uint8_t init[][2]={
  {0x44,8},{0x44,8},{0x01,0x30},{2,0},{3,0x10},{4,0x10},{5,0},{0x0b,0},{0x0c,0},
  {0x10,0x1f},{0x11,0x7f},{0,0x80},{1,0x3f},{6,3},{7,0},{8,0xff},{9,0x0c},{10,0x4c},
  {0x13,0x10},{0x0e,2},{0x12,0},{0x14,0x1a},{0x0d,1},{0x37,8},{0x45,0},
  {0x32,0xbf},{0x31,0}};
 for(const auto &reg:init){
  if(!ok)break;
  ok=i2c_master_transmit(dev,reg,2,50)==ESP_OK;
  if(reg[0]==0)delay(5);
 }
 if(dev)i2c_master_bus_rm_device(dev);
 i2c_del_master_bus(b);return ok;
}
bool sortie(){
 i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
 ch.dma_desc_num=3;ch.dma_frame_num=120;ch.auto_clear=true;
 if(i2s_new_channel(&ch,&tx,nullptr)!=ESP_OK)return false;
 i2s_std_config_t c{};
 c.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(Hz);
 c.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
 c.gpio_cfg.mclk=GPIO_NUM_38;c.gpio_cfg.bclk=GPIO_NUM_39;c.gpio_cfg.ws=GPIO_NUM_41;
 c.gpio_cfg.dout=GPIO_NUM_42;c.gpio_cfg.din=I2S_GPIO_UNUSED;
 return i2s_channel_init_std_mode(tx,&c)==ESP_OK&&i2s_channel_enable(tx)==ESP_OK;
}
void lecteur(void*){
 Lecteur courant,ancien;
 Ordre prec{0,0,0},o{};
 int gain=0;int16_t stereo[240]{};
 for(;;){
  bool change=false;
  if(xQueueReceive(boite,&o,0)){
   change=prec.n!=o.n||prec.debut!=o.debut;
   if(change){
    ancien=courant;
    uint32_t age=millis()-o.debut;
    courant.ouvrir(o.n&&age<20000?&pistes[o.n]:nullptr,age*24);
   }
   prec=o;
  }
  int fin=prec.volume;
  for(int i=0;i<120;i++){
   int v=courant.lire();
   if(change)v=(v*i+ancien.lire()*(120-i))/120;
   int a=(gain*(120-i)+fin*i);
   stereo[2*i]=stereo[2*i+1]=int16_t(v*a/12000);
  }
  gain=fin;size_t ecrit=0;
  if(i2s_channel_write(tx,stereo,sizeof(stereo),&ecrit,100)!=ESP_OK||ecrit!=sizeof(stereo))vTaskDelay(1);
 }
}
}
void charger(){
 // La carte SD n'est consultée qu'au démarrage. Les blocs restent en PSRAM.
 for(unsigned n=1;n<=MAX_PERSO;n++){
  char chemin[40];snprintf(chemin,sizeof chemin,"/sd/OEIL/SONS/%02u.WAV",n);
  auto f=fopen(chemin,"rb");if(!f)continue;
  long l=fseek(f,0,SEEK_END)?-1:ftell(f);rewind(f);
  auto p=(l>44&&l<=240000&&octets+l<=3600000)?(uint8_t*)ps_malloc(l):nullptr;
  if(p&&fread(p,1,l,f)==size_t(l)&&analyser(pistes[n],p,l)){octets+=l;++total;}
  else{free(p);++rejets;}
  fclose(f);
 }
}
void demarrer(){
 if(!total)return;
 pinMode(PA,OUTPUT);digitalWrite(PA,LOW);
 pinMode(ALIM,OUTPUT);digitalWrite(ALIM,HIGH);delay(25);
 if(!sortie()){etatSon="echec I2S";return;}
 delay(15);
 if(!codec()){etatSon="echec ES8311";return;}
 boite=xQueueCreate(1,sizeof(Ordre));
 if(!boite||xTaskCreatePinnedToCore(lecteur,"Audio oeil",4096,nullptr,5,nullptr,0)!=pdPASS){
  if(boite)vQueueDelete(boite);
  boite=nullptr;etatSon="echec tache";return;
 }
 delay(55);digitalWrite(PA,HIGH);etatSon="pret";
}
void bilan(){Serial.printf("Audio %s | %u/54 pistes | %u octets | %u rejets | volume %d/100\n",etatSon,total,octets,rejets,demande.volume);}
void niveau(int pourcent){
 if(pourcent<0||pourcent>100)return;
 demande.volume=pourcent;if(boite)xQueueOverwrite(boite,&demande);
}
void jouer(unsigned n,uint32_t age){
 demande.n=n<=MAX_PERSO?n:0;demande.debut=millis()-age;
 if(boite)xQueueOverwrite(boite,&demande);
}
}
