#include <Arduino.h>
#include "driver/spi_master.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_heap_caps.h"
#include "jpeg_decoder.h"
#include "ecran.h"
#include "rendu.h"
#include "dessin.h"
#include "raccord.h"
#include "carte.h"

namespace {
using namespace oeil;
constexpr int LIGNES=32;
constexpr size_t BLOC=LIGNES*W*2;
esp_lcd_panel_io_handle_t lcd=nullptr;
SemaphoreHandle_t fin;
uint16_t *dma[2],*base,*cadre,*mini;
uint8_t *jpeg;
Agrandisseur moteur;
Raccord transition;
regard::Calques couchesMobiles;
int derniere=-1;
bool IRAM_ATTR transmis(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void*ctx){
 BaseType_t reveil=pdFALSE;
 xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(ctx),&reveil);
 return reveil==pdTRUE;
}
void param(unsigned cmd,const uint8_t *p,int n){
 ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(lcd,0x02000000u|(cmd<<8),p,n));
}
void reg(unsigned cmd,uint8_t v){param(cmd,&v,1);}
void zone(unsigned cmd,unsigned a,unsigned b){
 uint8_t fen[4]={uint8_t(a>>8),uint8_t(a),uint8_t(b>>8),uint8_t(b)};
 param(cmd,fen,4);
}
void rafraichir(){
 bool envoi=false;
 for(int y=0;y<W;y+=LIGNES){
  int lignes=(W-y)<LIGNES?W-y:LIGNES;
  auto *d=dma[(y/LIGNES)&1];const auto *s=cadre+y*W;
  if(transition.enCours()){
   const int k=y*W;
   for(int j=0;j<lignes*W;j++)d[j]=__builtin_bswap16(transition.pixel(k+j,s[j]));
  }else for(int j=0;j<lignes*W;j++)d[j]=__builtin_bswap16(s[j]);
  if(envoi&&xSemaphoreTake(fin,pdMS_TO_TICKS(400))!=pdTRUE)ESP_ERROR_CHECK(ESP_ERR_TIMEOUT);
  zone(0x2A,6,W+5);zone(0x2B,y,y+lignes-1);
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,0x32002C00u,d,lignes*W*2));
  envoi=true;
 }
 if(xSemaphoreTake(fin,pdMS_TO_TICKS(400))!=pdTRUE)ESP_ERROR_CHECK(ESP_ERR_TIMEOUT);
}
bool decoder(uint8_t *source,size_t taille,int n){
 esp_jpeg_image_cfg_t c{};esp_jpeg_image_output_t out{};
 c.indata=source;c.indata_size=taille;c.outbuf=(uint8_t*)mini;
 c.outbuf_size=N*N*2;c.out_format=JPEG_IMAGE_FORMAT_RGB565;c.out_scale=JPEG_IMAGE_SCALE_0;
 c.flags.swap_color_bytes=0;
 esp_err_t r=esp_jpeg_decode(&c,&out);
 if(r!=ESP_OK||out.width!=N||out.height!=N){
  Serial.printf("Erreur JPEG %d : %s %u x %u\n",n,esp_err_to_name(r),out.width,out.height);return false;
 }
 moteur.agrandir(mini,cadre);return true;
}
bool decoderImage(int n){
 const Plan &v=photos[n];
 if(v.taille+ENTETE>CAPACITE)return false;
 memcpy(jpeg+ENTETE,images+v.offset,v.taille);
 return decoder(jpeg,ENTETE+v.taille,n);
}
bool decoderCarte(int n){
 size_t taille=0;
 const uint8_t *p=carte::lire(n,taille);
 if(p&&decoder(const_cast<uint8_t*>(p),taille,n))return true;
 carte::fermer();return false;   // l'application quitte alors l'animation
}
constexpr int CLE_CARTE=100000;  // au-delà des images compilées
}
bool fonduEnCours(){return transition.enCours();}
void preparerImage(int cle,uint32_t t){transition.avancer(cle,t,cadre);}
void luminosite(uint8_t valeur){reg(0x51,valeur);}
void ecranInit(){
 if(!psramFound()){Serial.println("PSRAM introuvable : choisir OPI PSRAM.");ESP_ERROR_CHECK(ESP_ERR_NO_MEM);}
 for(auto &p:dma)p=(uint16_t*)heap_caps_malloc(BLOC,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
 transition.depart=(uint16_t*)ps_malloc(octets);
 if(!transition.depart)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 base=(uint16_t*)ps_malloc(octets);cadre=(uint16_t*)ps_malloc(octets);
 mini=(uint16_t*)ps_malloc(N*N*2);jpeg=(uint8_t*)heap_caps_malloc(CAPACITE+8,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 fin=xSemaphoreCreateBinary();
 if(!base||!cadre||!dma[0]||!dma[1]||!mini||!jpeg||!fin)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 memcpy(jpeg,images,ENTETE);
 couchesMobiles.iris=(uint16_t*)ps_malloc(octets);
 couchesMobiles.verre=(uint16_t*)ps_malloc(144*144*2);
 couchesMobiles.coque=(uint16_t*)ps_malloc(octets);
 if(!couchesMobiles.coque||!couchesMobiles.verre||!couchesMobiles.iris)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 if(!couchesMobiles.charger())ESP_ERROR_CHECK(ESP_ERR_INVALID_SIZE);
 if(!fond(base))ESP_ERROR_CHECK(ESP_ERR_INVALID_SIZE);
 // CO5300 Waveshare, 40 MHz QSPI, première colonne physique 6.
 spi_bus_config_t b{};b.sclk_io_num=11;b.data0_io_num=12;b.data1_io_num=13;
 b.data2_io_num=14;b.data3_io_num=15;
 b.data4_io_num=b.data5_io_num=b.data6_io_num=b.data7_io_num=-1;
 b.max_transfer_sz=BLOC;
 ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&b,SPI_DMA_CH_AUTO));
 esp_lcd_panel_io_spi_config_t io{};
 io.cs_gpio_num=10;io.dc_gpio_num=-1;io.spi_mode=0;io.pclk_hz=40000000;
 io.trans_queue_depth=4;io.on_color_trans_done=transmis;io.user_ctx=fin;
 io.lcd_cmd_bits=32;io.lcd_param_bits=8;io.flags.quad_mode=true;
 ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST,&io,&lcd));
 pinMode(8,OUTPUT);digitalWrite(8,LOW);delay(12);digitalWrite(8,HIGH);delay(155);
 reg(0x36,0);reg(0x3A,0x55);reg(0xfe,0);reg(0xc4,0x80);reg(0x3a,0x55);
 reg(0x35,0);reg(0x53,0x20);luminosite(LUMIERE_INIT);reg(0x63,255);
 zone(0x2a,6,471);zone(0x2b,0,465);
 param(0x11,nullptr,0);delay(120);param(0x29,nullptr,0);delay(10);reg(0x36,ORIENTATION);
 memset(cadre,0,octets);rafraichir();
}
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force){
 if(noir){if(derniere==-2&&!force)return;memset(cadre,0,octets);derniere=-2;}
 else if(id<=2){
  if(id==0&&!force&&derniere==-3){if(transition.enCours())rafraichir();return;}
  direct(cadre,base,f,id,age);derniere=id?-1:-3;
 }else if(id>=carte::PREMIER){
  const int n=carte::indice(age);
  if(derniere==CLE_CARTE+n&&!force){if(transition.enCours())rafraichir();return;}
  if(derniere<0)memcpy(cadre,base,octets);
  if(!decoderCarte(n)){direct(cadre,base,f,1,age);derniere=-1;}
  else derniere=CLE_CARTE+n;
 }else{
  int n=indice(id,age);if(derniere==n&&!force){if(transition.enCours())rafraichir();return;}
  if(derniere<0)memcpy(cadre,base,octets);
  if(!decoderImage(n)){direct(cadre,base,f,1,age);derniere=-1;}
  else derniere=n;
 }
 rafraichir();
}

void regard::dessiner(const Pose &p){
 derniere=-4;
 couchesMobiles.image(cadre,base,p);rafraichir();
}
