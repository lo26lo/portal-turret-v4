#include <Arduino.h>
#include "sequence.h"
#include "son.h"
#include "esp_vfs_fat.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "driver/gpio.h"
#include "sdmmc_cmd.h"
// SPI3 n'est utilisé que pour lire le fichier au démarrage. SPI2 pilote l'écran.
void chargerCarte(SequenceSD &pl){
 spi_bus_config_t bus{};
 bus.mosi_io_num=43;bus.miso_io_num=0;bus.sclk_io_num=44;
 bus.quadwp_io_num=bus.quadhd_io_num=-1;
 bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
 bus.max_transfer_sz=4096;
 if(spi_bus_initialize(SPI3_HOST,&bus,SPI_DMA_CH_AUTO)!=ESP_OK){pl.message="SPI indisponible";return;}
 sdmmc_host_t h=SDSPI_HOST_DEFAULT();
 h.slot=SPI3_HOST;h.max_freq_khz=4000;
 sdspi_device_config_t dev=SDSPI_DEVICE_CONFIG_DEFAULT();
 dev.gpio_cs=GPIO_NUM_2;dev.host_id=SPI3_HOST;
 esp_vfs_fat_mount_config_t conf{};conf.format_if_mount_failed=false;conf.max_files=2;
 sdmmc_card_t *carte=nullptr;
 auto res=esp_vfs_fat_sdspi_mount("/sd",&h,&dev,&conf,&carte);
 if(res==ESP_OK){
  FILE *f=fopen("/sd/OEIL/LECTURE.TXT","r");
  if(f){
   if(pl.lire(f))pl.message="prête";
   else {pl.message="liste invalide";pl.taille=0;pl.autoStart=false;}
   fclose(f);
  }else pl.message="OEIL/LECTURE.TXT absent";
  bruit::charger();
  esp_vfs_fat_sdcard_unmount("/sd",carte);
 }else pl.message="carte ou FAT illisible";
 spi_bus_free(SPI3_HOST);
 gpio_set_direction(GPIO_NUM_2,GPIO_MODE_INPUT);
 gpio_set_pull_mode(GPIO_NUM_2,GPIO_PULLUP_ONLY);
 pinMode(0,INPUT_PULLUP);
}
