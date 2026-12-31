#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "config.h"
#include "lecteur.h"

namespace lecteur {
const char *const RACINE="/sd";
static sdmmc_card_t *sd=nullptr;
void debrancher(){
 if(sd)esp_vfs_fat_sdcard_unmount(RACINE,sd);
 sd=nullptr;
}
bool brancher(){
 debrancher();
 sdmmc_host_t h=SDMMC_HOST_DEFAULT();
 h.flags=SDMMC_HOST_FLAG_1BIT|SDMMC_HOST_FLAG_DEINIT_ARG;
 sdmmc_slot_config_t s=SDMMC_SLOT_CONFIG_DEFAULT();
 s.clk=static_cast<gpio_num_t>(SD_CLK);s.cmd=static_cast<gpio_num_t>(SD_CMD);s.d0=static_cast<gpio_num_t>(SD_D0);
 s.d1=s.d2=s.d3=s.d4=s.d5=s.d6=s.d7=GPIO_NUM_NC;
 s.width=1;s.flags|=SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
 esp_vfs_fat_mount_config_t m{};
 m.format_if_mount_failed=false;m.max_files=3;   // jamais de formatage
 // Sans lecteur, l'absence de réponse est normale : pas de messages d'erreur.
 const esp_log_level_t avant=esp_log_level_get("*");
 esp_log_level_set("*",ESP_LOG_NONE);
 esp_err_t r=ESP_FAIL;
 // Vitesse normale, puis réduite si les fils perturbent le signal.
 const int vitesses[]={SDMMC_FREQ_DEFAULT,5000};
 for(int khz:vitesses){
  h.max_freq_khz=khz;
  r=esp_vfs_fat_sdmmc_mount(RACINE,&h,&s,&m,&sd);
  if(r==ESP_OK||r==ESP_ERR_TIMEOUT)break;        // délai dépassé : pas de carte
 }
 esp_log_level_set("*",avant);
 if(r!=ESP_OK)sd=nullptr;
 return sd!=nullptr;
}
}
