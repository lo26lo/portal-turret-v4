#include "../OeilTourelle/src/acteur.h"
#include <cassert>
#include <vector>
#include <cstdio>
#include <cstdlib>
// D'une scène à la suivante, l'image se raccorde à un niveau de rouge ou de bleu
// près (deux de vert, qui en a le double) : la
// pupille se place au sous-pixel, et les clés de deux scènes peuvent différer
// d'un cheveu (41 vers 42, invisible).
bool raccord(const std::vector<uint16_t> &a,const std::vector<uint16_t> &b){
 for(size_t i=0;i<a.size();i++)
  if(abs((a[i]>>11)-(b[i]>>11))>1||abs(((a[i]>>5)&63)-((b[i]>>5)&63))>2||abs((a[i]&31)-(b[i]&31))>1)return false;
 return true;
}
int main(int argc,char **argv){
 using namespace regard;
 std::vector<uint16_t> a(W*W),b(V*V),c(W*W),fond(W*W),buf(W*W),repos(W*W);
 assert(oeil::fond(fond.data()));Calques cal{a.data(),b.data(),c.data()};assert(cal.charger());
 jeu::Acteur acteur;acteur.repos=repos.data();acteur.init(cal,fond.data());
 int t=0;std::vector<uint16_t> premier,dernier;
 for(int i=0;i<15;i++)for(unsigned j=0;j<jeu::durees[i]*30/1000;j++){
  acteur.dessiner(cal,buf.data(),fond.data(),40+i,j*1000/30);
  if(!t)premier=buf;
  if(j==0&&t)assert(raccord(dernier,buf));
  if(j+1==jeu::durees[i]*30/1000)dernier=buf;
  if(argc==1||atoi(argv[1])==t)assert(fwrite(buf.data(),2,buf.size(),stdout)==buf.size());
  t++;
 }
 assert(raccord(premier,dernier));assert(t==3720);
}
