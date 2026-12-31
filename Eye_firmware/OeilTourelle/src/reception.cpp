#include <Arduino.h>
#include "driver/rmt_rx.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "reception.h"

namespace {
QueueHandle_t boite=nullptr;
DMA_ATTR static rmt_symbol_word_t buffers[2][256];
volatile uint32_t ok=0,rejets=0,pertes=0,reprises=0;
volatile int etatRx=0;
bool IRAM_ATTR fini(rmt_channel_handle_t, const rmt_rx_done_event_data_t* event,void* arg) {
  BaseType_t plusHaut=pdFALSE;
  xTaskNotifyFromISR(static_cast<TaskHandle_t>(arg),event->num_symbols+1,eSetValueWithOverwrite,&plusHaut);
  return plusHaut==pdTRUE;
}
void ecouter(void*) {
  rmt_channel_handle_t canal=nullptr;
  rmt_rx_channel_config_t c{};
  c.gpio_num=static_cast<gpio_num_t>(DATA_GPIO);
  c.clk_src=RMT_CLK_SRC_DEFAULT;c.resolution_hz=20000000;
  c.mem_block_symbols=256;c.flags.with_dma=true;
  esp_err_t err=rmt_new_rx_channel(&c,&canal);
  if(err!=ESP_OK){
    // Le S3 possède aussi des blocs RMT classiques en mode ping-pong.
    c.mem_block_symbols=144;c.flags.with_dma=false;
    err=rmt_new_rx_channel(&c,&canal);
  }
  rmt_rx_event_callbacks_t cb{};cb.on_recv_done=fini;
  if(err==ESP_OK)err=gpio_set_pull_mode(c.gpio_num,GPIO_PULLDOWN_ONLY);
  if(err==ESP_OK)err=rmt_rx_register_event_callbacks(canal,&cb,xTaskGetCurrentTaskHandle());
  if(err==ESP_OK)err=rmt_enable(canal);
  if(err!=ESP_OK){etatRx=-int(err);vTaskDelete(nullptr);return;}
  etatRx=c.flags.with_dma?1:2;
  rmt_receive_config_t rx{};
  rx.signal_range_min_ns=100;rx.signal_range_max_ns=12000;
  unsigned i=0;
  auto armer=[&](){
    while(rmt_receive(canal,buffers[i],sizeof(buffers[i]),&rx)!=ESP_OK){
      ++reprises;vTaskDelay(pdMS_TO_TICKS(5));
    }
  };
  armer();
  Trame precedent{};bool recu=false;
  for(;;){
    uint32_t valeur=0;
    if(!xTaskNotifyWait(0,UINT32_MAX,&valeur,portMAX_DELAY)||!valeur)continue;
    unsigned lu=i; i^=1; armer();
    Trame f{};
    if(!decoder(buffers[lu],valeur-1,f)){++rejets;continue;}
    ++ok;
    if(recu&&precedent==f)continue;
    if(xQueueSend(boite,&f,0)!=pdPASS){
      Trame ancien{};
      xQueueReceive(boite,&ancien,0);++pertes;
      if(xQueueSend(boite,&f,0)!=pdPASS)continue;
    }
    precedent=f;recu=true;
  }
}
}
void demarrerReception(){
  boite=xQueueCreate(48,sizeof(Trame));
  if(!boite||xTaskCreatePinnedToCore(ecouter,"WS2812 RX",4608,nullptr,17,nullptr,0)!=pdPASS)etatRx=-1000;
}
bool lireTrame(Trame &f){return boite&&xQueueReceive(boite,&f,0)==pdPASS;}
void compteurs(){
 Serial.printf("GPIO%d RX=%d (1 DMA, 2 RMT) OK=%lu rejets=%lu pertes=%lu reprises=%lu\n",DATA_GPIO,int(etatRx),
  (unsigned long)ok,(unsigned long)rejets,(unsigned long)pertes,(unsigned long)reprises);
}
