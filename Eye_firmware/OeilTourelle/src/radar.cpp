#include <Arduino.h>
#include "driver/uart.h"
#include "config.h"
#include "animation.h"
namespace regard {
static ld::Lecteur entree;
void ouvrirRadar(){
 uart_config_t c{};
 c.baud_rate=256000;c.data_bits=UART_DATA_8_BITS;c.parity=UART_PARITY_DISABLE;
 c.stop_bits=UART_STOP_BITS_1;c.flow_ctrl=UART_HW_FLOWCTRL_DISABLE;c.source_clk=UART_SCLK_DEFAULT;
 ESP_ERROR_CHECK(uart_param_config(UART_NUM_1,&c));
 // Réception seule. Aucune broche de sortie reliée au radar.
 ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1,UART_PIN_NO_CHANGE,DATA_GPIO,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE));
 ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1,2048,0,0,nullptr,0));
}
bool lireRadar(ld::Mesure &m){
 uint8_t b[300];
 const int n=uart_read_bytes(UART_NUM_1,b,sizeof(b),0);
 bool ok=false;
 for(int i=0;i<n;i++)if(entree.ajouter(b[i],m))ok=true;
 return ok;
}
}
