// Le sens de l'image sur l'écran (sens.h) : chaque quart de tour remplit tout ce qu'il montre, et rien
// d'autre ; il tourne bien dans le sens des aiguilles d'une montre ; l'image entière arrive à sa place
// dans un écran imité, avec la limite mesurée sur le vrai ; elle reste où elle est dans le trou ; et un
// quart de tour plus loin, envoyée en deux moitiés, la relecture de la dalle ne la croise pas (ecran.cpp).
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../OeilTourelle/src/sens.h"
using namespace sens;
// Le CO5300, tel que mesuré : 2Ah avance d'abord, puis 2Bh, qui ne dépasse jamais 465 et revient au
// début de la fenêtre ; 36h échange les deux (bit 5), puis retourne ses colonnes (6) et ses lignes (7).
struct Ecran {
 std::vector<int> memoire=std::vector<int>(COLONNES*COTE,-1);
 void recevoir(const Fenetre &f,int y0,int y1,int pas){  // les lignes y0, y0+pas... de l'image, sauf y1
  assert(f.a0%2==0&&f.a1%2&&f.b0%2==0&&f.b1%2);  // comme le veut sa fiche
  int a=f.a0,b=f.b0;
  for(int y=y0;y!=y1;y+=pas)for(int x=0;x<COTE;x++){
   int colonne=f.reg&0x20?b:a,ligne=f.reg&0x20?a:b;
   if(f.reg&0x40)colonne=COLONNES-1-colonne;
   if(f.reg&0x80)ligne=COTE-1-ligne;
   memoire[ligne*COLONNES+colonne]=y*COTE+x;
   if(++a>f.a1){a=f.a0;if(++b>f.b1||b>=COTE)b=f.b0;}
  }
 }
 int justes(int q)const{
  int n=0;
  for(int y=0;y<COTE;y++)for(int x=0;x<COTE;x++){const Point p=place(q,x,y);n+=memoire[p.y*COLONNES+p.x]==y*COTE+x;}
  return n;
 }
 int ecrits()const{int n=0;for(int v:memoire)n+=v>=0;return n;}
};
int main(){
 for(int q=0;q<4;q++){
  // L'image entière, comme ecran.cpp l'envoie : ce qui tient, puis le reste par l'autre bout.
  Ecran e;
  const int reste=COTE-portee(q);
  e.recevoir(fenetre(q,0,COTE,0,portee(q)),0,portee(q),1);
  if(reste)e.recevoir(revers(q),COTE-1,portee(q)-1,-1);
  assert(e.justes(q)==COTE*COTE&&e.ecrits()==COTE*COTE&&reste==(debout(q)?SENS[q].y:0));
  // D'un seul tenant, le reste recouvrirait le bord d'en face.
  Ecran naif;
  naif.recevoir(fenetre(q,0,COTE,0,COTE),0,COTE,1);
  assert(naif.justes(q)==COTE*(COTE-2*reste));
  std::vector<int> vus(COLONNES*COTE);
  for(int y=0;y<COTE;y++)for(int x=0;x<COTE;x++){
   const Point p=place(q,x,y);
   assert(p.x>=8&&p.x<=473&&p.y>=0&&p.y<COTE&&!vus[p.y*COLONNES+p.x]++);
   // Un quart de tour de plus : le pixel va là où était celui de la même place, vu de côté.
   const Point t=place((q+1)&3,x,y),d=place(q,COTE-1-y,x);
   assert(t.x==d.x&&t.y==d.y);
  }
  // L'écran n'accepte que des fenêtres qui commencent par une adresse paire et finissent par une impaire.
  assert(SENS[q].x%2==0&&SENS[q].y%2==0);
  for(int k=0;k<20000;k++){
   const int x0=k*37%460,x1=x0+1+k*11%(COTE-x0),y0=k*53%460,y1=y0+1+k*7%(COTE-y0);
   int haut=COTE;
   for(int c=0;c<4;c++){const int l=place(q,c&1?x1-1:x0,c&2?y1-1:y0).y;if(l<haut)haut=l;}
   assert(premiere(q,x0,x1,y0,y1)==haut);
  }
  // Le centre de l'image, qui suit : au même endroit de la dalle après un quart de tour de plus.
  float x=12,y=-5;
  const Point a=place(q,233+int(x),233+int(y)),o=place(q,233,233);
  suivre(x,y);
  const Point b=place((q+1)&3,233+int(x),233+int(y)),p=place((q+1)&3,233,233);
  assert(a.x-o.x==b.x-p.x&&a.y-o.y==b.y-p.y);
 }
 assert(!debout(0)&&debout(1)&&!debout(2)&&debout(3)&&basDAbord(0)&&!basDAbord(2));
 // Debout, comme rafraichirDisque l'envoie : en deux moitiés, et chaque bande seulement une fois que la
 // dalle a relu toutes ses lignes. Ce qu'il reste (ms) quand elle y revient, pour un rond de rayon R qui a
 // changé et un envoi `lenteur` fois plus long que les pixels seuls.
 const double P=16.95,ligne=16.6/COTE;
 auto marge=[&](int q,int R,double lenteur,bool bonOrdre){
  double t=0,reste=P;
  for(int moitie=0;moitie<2;moitie++)for(int y=20;y<446;y+=32){
   const int n=std::min(32,446-y),loin=std::max({0,y-233,233-(y+n)});
   if(loin>=R)continue;
   const int r=int(std::sqrt(R*R-loin*loin));
   int x0=(233-r)&~7,x1=(233+r+7)&~7;
   if((droiteDAbord(q)==bonOrdre)==(moitie==0))x0=232;else x1=232;
   const int p=premiere(q,x0,x1,y,y+n),l=x1-x0;
   t=std::max(t,(p+l)*ligne)+(n*l*.0001+.08)*lenteur;  // 10 pixels par µs, et sa fenêtre
   reste=std::min(reste,P+p*ligne-t);
  }
  return reste;
 };
 for(const int q:{1,3}){
  assert(droiteDAbord(q)==(place(q,COTE-1,0).y<place(q,0,0).y));
  // Le suivi et les scènes : les deux tiers du disque, 1,12 mesuré sur la carte. Neuf dixièmes : tout juste.
  assert(marge(q,168,1.12,true)>2&&marge(q,200,1,true)>0&&marge(q,213,1,true)<0);
  assert(marge(q,168,1.12,false)<0);  // l'autre moitié d'abord : raté
 }
 printf("Sens : 4 x 217156 pixels a leur place ; debout, en deux moities, il reste %.1f ms en suivi\n",marge(1,168,1.12,true));
}
