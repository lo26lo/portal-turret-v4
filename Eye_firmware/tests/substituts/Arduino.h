#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <cstring>
struct {void begin(int){} void setRxBufferSize(size_t){} int available(){return 0;} int read(){return -1;} void print(const char*){} void println(const char* =""){} void flush(){} template<typename... Args> void printf(const char*,Args...){} } Serial;
struct {uint32_t getPsramSize(){return 8<<20;} void restart(){}} ESP;
static unsigned tick=0;
uint32_t millis(){return tick;}
void delay(unsigned t){tick+=t;}
enum{LOW,INPUT_PULLUP};
void pinMode(int,int){}
int digitalRead(int){return 1;}
