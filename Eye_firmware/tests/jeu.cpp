// Les quinze scènes de jeu dessinées par le moteur, à 60 images par seconde. Sans argument, leurs
// images (RGB565, 466 x 466) sur la sortie standard ; avec un numéro, celle-là seulement.
//   g++ -std=c++17 -O2 tests/jeu.cpp -o jeu
//   ./jeu | ffmpeg -f rawvideo -s 466x466 -pix_fmt rgb565le -framerate 60 -i - -pix_fmt yuv420p rendu.mp4
#include "oeil.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
// D'une scène à la suivante, l'image se raccorde à un niveau de rouge ou de bleu près (deux de
// vert, qui en a le double) : les poses de deux scènes peuvent différer d'un cheveu, invisible.
bool raccord(const Image &a,const Image &b){
 for(size_t i=0;i<a.size();i++)
  if(abs((a[i]>>11)-(b[i]>>11))>1||abs(((a[i]>>5)&63)-((b[i]>>5)&63))>2||abs((a[i]&31)-(b[i]&31))>1)return false;
 return true;
}
int main(int argc,char **argv){
 Oeil oeil;
 Image image,premiere,derniere;
 int t=0;
 for(int i=0;i<15;i++){
  const unsigned nombre=jeu::durees[i]*60/1000;
  assert(jeu::debut[i+1<15?i+1:i]-jeu::debut[i]==(i+1<15?int(nombre)+1:0));  // une pose par image, et la dernière
  for(unsigned j=0;j<nombre;j++,t++){
   const bool voulue=argc==1||atoi(argv[1])==t;
   if(!voulue&&j&&j+1<nombre)continue;
   assert(oeil.scene(40+i,j*1000/60));oeil.entiere(image);
   if(!t)premiere=image;
   if(!j&&t)assert(raccord(derniere,image));
   if(j+1==nombre)derniere=image;
   if(voulue)assert(fwrite(image.data(),2,image.size(),stdout)==image.size());
  }
 }
 assert(raccord(premiere,derniere));assert(t==7440);
 assert(!oeil.scene(39,0)&&!oeil.scene(55,0));
}
