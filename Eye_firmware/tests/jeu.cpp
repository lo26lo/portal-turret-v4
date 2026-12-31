#include "../OeilTourelle/src/acteur.h"
#include <cassert>
#include <vector>
#include <cstdio>
#include <cstdlib>
int main(int argc,char **argv){
 using namespace regard;
 std::vector<uint16_t> a(W*W),b(V*V),c(W*W),fond(W*W),buf(W*W),repos(W*W);
 assert(oeil::fond(fond.data()));Calques cal{a.data(),b.data(),c.data()};assert(cal.charger());
 jeu::Acteur acteur;acteur.repos=repos.data();acteur.init(cal,fond.data());
 int t=0;std::vector<uint16_t> premier,dernier;
 for(int i=0;i<15;i++)for(unsigned j=0;j<jeu::durees[i]*30/1000;j++){
  acteur.dessiner(cal,buf.data(),fond.data(),40+i,j*1000/30);
  if(!t)premier=buf;
  if(j==0&&t)assert(dernier==buf);
  if(j+1==jeu::durees[i]*30/1000)dernier=buf;
  if(argc==1||atoi(argv[1])==t)assert(fwrite(buf.data(),2,buf.size(),stdout)==buf.size());
  t++;
 }
 assert(premier==dernier);assert(t==3720);
}
