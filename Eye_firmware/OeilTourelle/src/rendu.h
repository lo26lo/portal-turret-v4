#pragma once
#include <stddef.h>
#include "bus.h"
namespace oeil {
constexpr int W=466;
constexpr size_t octets=W*W*sizeof(uint16_t);
// La LED de l'anneau (0 à 7) que montre une fente de l'iris (0 à 29, depuis le haut, dans le sens horaire).
inline unsigned secteur(unsigned fente){
 const unsigned i=(fente*8+15)/30;
 return (DEPART+8+(INVERSE?-int(i):int(i)))&7;
}
// Interpolation bilinéaire RGB565 avec les trois canaux espacés sur 32 bits.
inline __attribute__((always_inline)) uint16_t interp(uint32_t a,uint32_t b,unsigned w){
 constexpr uint32_t mask=0x07e0f81f;
 a=(a|(a<<16))&mask;b=(b|(b<<16))&mask;
 uint32_t v=(((32-w)*a+w*b)>>5)&mask;
 return uint16_t(v|(v>>16));
}
}
