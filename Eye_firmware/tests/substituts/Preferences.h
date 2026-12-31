#pragma once
#include <stddef.h>
#include <stdint.h>
struct Preferences{
 bool getBool(const char*,bool v){return v;}
 bool putBool(const char*,bool){return true;}
 uint8_t getUChar(const char*,uint8_t v){return v;}
 size_t putUChar(const char*,uint8_t){return 1;}
 bool begin(const char*,bool){return true;}
 unsigned getBytesLength(const char*){return 0;}
 unsigned putBytes(const char*,void*,unsigned n){return n;}
 unsigned getBytes(const char*,void*,unsigned){return 0;}
};
