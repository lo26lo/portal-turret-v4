#pragma once
#include "config.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
struct SequenceSD{
 uint8_t ordre[256]{};
 unsigned taille=0;
 bool autoStart=false;
 const char *message="non activee";
 bool lire(FILE *f){
  taille=0;autoStart=false;
  char l[96];
  while(fgets(l,sizeof l,f)){
   if(!strchr(l,'\n')&&!feof(f))return false;
   char *commentaire=strchr(l,'#');if(commentaire)*commentaire=0;
   char *s=strtok(l," \t\r\n");
   if(!s)continue;
   if(strtok(nullptr," \t\r\n"))return false;
   if(!strcmp(s,"AUTO=1")||!strcmp(s,"AUTO=0")){autoStart=s[5]=='1';continue;}
   if(taille==256||strlen(s)>3)return false;
   int n=0;
   for(;*s;s++){if(*s<'0'||*s>'9')return false;n=n*10+*s-'0';}
   if(n<1||n>int(MAX_PERSO))return false;  // de 55 à 99 : celles du client, si l'œil les a
   ordre[taille++]=n;
  }
  return taille&&!ferror(f);
 }
};
void chargerCarte(SequenceSD &pl);
