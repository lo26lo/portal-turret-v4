#pragma once
struct Preferences{
 bool getBool(const char*,bool v){return v;}
 bool putBool(const char*,bool){return true;}
 bool begin(const char*,bool){return true;}
 unsigned getBytesLength(const char*){return 0;}
 unsigned putBytes(const char*,void*,unsigned n){return n;}
 unsigned getBytes(const char*,void*,unsigned){return 0;}
};
