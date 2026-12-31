#include "../OeilTourelle/src/ima.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
using namespace bruit;
int main(int argc,char **argv){
 assert(argc==3);
 for(unsigned n=1;n<=54;n++){
  char nom[30];snprintf(nom,sizeof nom,"/%02u.WAV",n);
  std::ifstream f(std::string(argv[1])+nom,std::ios::binary);
  std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)),{});
  Piste p;assert(analyser(p,raw.data(),raw.size()));
  std::vector<int16_t> pcm;
  Lecteur v;v.ouvrir(&p);
  for(unsigned i=0;i<p.nombre;i++)pcm.push_back(v.lire());
  assert(!v.lire());
  for(unsigned i=0;i<p.nombre;i+=1577){v.ouvrir(&p,i);assert(v.lire()==pcm[i]);}
  std::ofstream out(std::string(argv[2])+nom+".pcm",std::ios::binary);
  out.write((const char*)pcm.data(),pcm.size()*2);assert(out.good());
  auto a=p.octets-raw.data();raw[a+2]=89;
  assert(!analyser(p,raw.data(),raw.size()));
  assert(!analyser(p,raw.data(),30));
 }
 std::cout<<"54 WAV. Décodage et repositionnement vérifiés."<<std::endl;
}
