#pragma once
#include "bus.h"
void ecranInit();
bool fonduEnCours();
void preparerImage(int cle,uint32_t t);
void luminosite(uint8_t valeur);
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force);
