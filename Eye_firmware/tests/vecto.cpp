// Le moteur (vecto.h, pose.h) sur tout ce que l'œil montre : les 37 clips de la banque, les 15
// scènes, le suivi en mouvement, des poses au hasard, l'anneau de LED, et tout cela mélangé, en
// plein écran puis à d'autres tailles et à d'autres places (commande cadre).
// - n'importe quelle fenêtre donne les mêmes pixels que l'image entière ;
// - l'écran, mis à jour comme le fait rafraichirDisque (ecran.cpp), par les seules
//   colonnes que vue() dit changées, puis que les empreintes des pixels disent changées,
//   montre toujours l'image entière ;
// - de petits changements d'un bloc de pixels changent son empreinte ;
// - le classement des éclats tient dans la place que lui donne ecran.cpp ;
// - les animations reçues du client (perso.h), n'importe lesquelles, se dessinent de même, une
//   scène y est ce qu'elle est en direct, et un fichier abîmé est refusé ou sans danger.
// Et, avec un deuxième argument, l'image de chaque clip et de chaque scène à mi-durée (RGB565).
// Le troisième multiplie les fichiers abîmés (à compiler alors avec -fsanitize=address).
//   node outil/vecto.cjs /tmp/essai
//   g++ -std=c++17 -O2 -pthread tests/vecto.cpp -o vecto && ./vecto /tmp/essai/vecto.bin [planche.rgb565 [20]]
#include "oeil.h"
#include "fichier.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
enum {SCENE=40,SUIVI=55,HASARD,ANNEAU_LED,MELANGE,CADRES,EMPREINTES=CADRES+4,RECUES,SCENES_RECUES,ABIMEES,FIN=ABIMEES+8};  // après les clips 1 à 37, les travaux à faire
std::vector<uint8_t> octets;
Image planche[SUIVI];
std::atomic<int> suivant{1},images{0},fenetres{0},placesMax{0};
std::atomic<long long> envoyes{0},entiers{0};
std::atomic<int> refuses{0},acceptes{0};
int ardeur=1;
std::atomic<bool> juste{true};

struct Banc {
 const vecto::Banque banque{octets.data()};
 Oeil oeil{octets.data()};
 vecto::Moteur &m=*oeil.moteur;
 Image entier,ecran=Image(COTE*COTE,0xdead),b=Image(COTE*COTE+32);
 regard::Vue montrees[14];
 uint32_t empreintes[14][2][COTE/8+1]={};
 std::mt19937 hasard;
 int travail=0,k=0;  // ce qui se vérifie, et le numéro de l'image
 float reel(float a,float b){return std::uniform_real_distribution<float>(a,b)(hasard);}
 bool rate(const char *quoi,int x,int y,int vu,int voulu){
  if(juste.exchange(false))fprintf(stderr,"travail %02d image %d : %s en (%d,%d), %04x au lieu de %04x\n",travail,k,quoi,x,y,vu,voulu);
  return false;
 }
 bool fenetre(int y,int n,int x0,int x1){
  const int large=x1-x0,total=n*large;
  for(int i=0;i<16;i++)b[i]=b[16+total+i]=0xbadb;
  oeil.lignes(b.data()+16,y,n,x0,x1);
  ++fenetres;
  for(int i=0;i<16;i++)if(b[i]!=0xbadb||b[16+total+i]!=0xbadb)return rate("debordement",x0,y,i,total);
  for(int i=0;i<total;i++){
   const int x=x0+i%large,l=y+i/large;
   if(b[16+i]!=entier[l*COTE+x])return rate("fenetre differente",x,l,b[16+i],entier[l*COTE+x]);
  }
  return true;
 }
 bool afficher(){
  for(int j=0;j<14;j++){
   const int y=20+j*32,n=std::min(32,446-y);
   int x0,x1;m.corde(y,n,x0,x1);
   const regard::Vue v=m.vue(y,n),a=montrees[j];
   const int haut=n/2&~3;  // chaque cœur la sienne
   entiers+=n*(x1-x0);
   if(v.marque&&v.marque==a.marque)continue;
   montrees[j]=v;
   if(v.marque&&a.marque&&v.decor==a.decor){x0=std::max(x0,std::min(v.g,a.g));x1=std::min(x1,std::max(v.d,a.d));}
   x0&=~7;x1=(x1+7)&~7;
   if(x0>=x1)continue;
   oeil.lignes(b.data(),y,n,x0,x1);
   int g=COTE,f=0;
   vecto::expedier(b.data(),haut,x0,x1,empreintes[j][0],!a.marque,g,f);
   vecto::expedier(b.data()+haut*(x1-x0),n-haut,x0,x1,empreintes[j][1],!a.marque,g,f);
   if(g>=f)continue;
   envoyes+=n*(f-g);
   for(int r=0;r<n;r++)std::copy_n(b.begin()+r*(x1-x0)+g-x0,std::min(f,COTE)-g,ecran.begin()+(y+r)*COTE+g);
  }
  for(int y=20;y<446;y++)for(int x=m.gauche[y];x<m.droite[y];x++){
   const int vu=noyaux::ordinaire::croiser(ecran[y*COTE+x]);
   if(vu!=entier[y*COTE+x])return rate("ecran faux",x,y,vu,entier[y*COTE+x]);
  }
  return true;
 }
 // L'image préparée : en entier, par des fenêtres au hasard, puis à l'écran.
 bool verifier(){
  for(int p=placesMax;m.rangement.places>p&&!placesMax.compare_exchange_weak(p,m.rangement.places););
  oeil.entiere(entier);++images;
  for(int i=0;i<3;i++){
   const int y=hasard()%COTE,h=1+hasard()%std::min(40,COTE-y),x=hasard()%COTE;
   if(!fenetre(y,h,x,x+1+hasard()%(COTE-x)))return false;
  }
  return afficher();
 }
 void clip(int n,int i){m.preparer(banque,n,i);}
 void auHasard(){  // plus large que le suivi n'en demande
  regard::Pose p{};
  p.angle=reel(-1,1);p.proche=reel(0,1);p.ferme=k%3?0:reel(0,1);
  p.e={reel(-.25f,.95f),reel(-.25f,.95f),reel(-.25f,.25f),k%4?0:reel(0,1),k%5?0:reel(0,1)};
  p.vertical=int(reel(-40,40));p.taille=k%2?0:int(reel(-58,8));
  oeil.suivi(p);
 }
 void couleurs(){
  Trame t{};
  for(auto &c:t.c)if(hasard()%4)c={uint8_t(hasard()),uint8_t(hasard()),uint8_t(hasard())};
  oeil.anneauLed(t);
 }
 // D'un mode à l'autre, sur le même écran.
 void nimporteQuoi(){
  const int q=hasard()%4;
  if(q==0)auHasard();
  else if(q==1)couleurs();
  else if(q==2){const int s=hasard()%15;oeil.scene(SCENE+s,hasard()%jeu::durees[s]);}
  else{const int n=1+hasard()%vecto::CLIPS;clip(n,hasard()%banque.images(n));}
 }
 // L'image réduite et décalée autant que cadrer (ecran.cpp) le permet. À une nouvelle place, tout repart en entier.
 void cadrer(){
  const float taille=reel(.6f,1),jeu=std::max(0.f,212.9f-213.5f*taille);
  oeil.cadrer(taille,reel(-jeu,jeu),reel(-jeu,jeu));
  for(auto &v:montrees)v.marque=0;
 }
 // Un bloc de 8 x 16 pixels, dont deux à quatre changent à la suite, l'un sous l'autre ou en
 // biais : d'un niveau ou deux, ou tout à fait. Rien ne doit s'annuler.
 bool empreintesJustes(){
  constexpr int GRAINS[6]={1,2,32,64,2048,4096};
  uint16_t avant[128],d[128];
  for(k=0;k<3000000;k++){
   const uint16_t fond=uint16_t(hasard());
   for(auto &p:avant)p=k%2?uint16_t(hasard()):fond;
   uint32_t vue=0;int g=COTE,f=0;
   std::copy_n(avant,128,d);vecto::expedier(d,16,0,8,&vue,true,g,f);
   std::copy_n(avant,128,d);
   const int combien=2+hasard()%3,x=hasard()%8,y=hasard()%(17-combien),biais=int(hasard()%3)-1;
   for(int i=0;i<combien;i++){
    uint16_t &p=d[8*(y+i)+((x+i*biais)&7)];
    const uint16_t a=p;p=k%3?uint16_t(p+(hasard()%2?1:-1)*GRAINS[hasard()%6]):uint16_t(hasard());
    if(p==a)p^=1;
   }
   g=COTE;f=0;vecto::expedier(d,16,0,8,&vue,false,g,f);
   if(g!=0||f!=8)return rate("changement cache par l'empreinte",x,y,combien,biais);
  }
  return true;
 }
 // Des animations reçues, au hasard : tout ce que le format permet.
 bool recues(){
  for(int n=0;n<60;n++){
   Fichier f(hasard);
   for(int i=0;i<12;i++)f.image(hasard()%4==0);
   const auto o=f.fichier();
   const vecto::Perso a{reinterpret_cast<const uint8_t*>(o.data()),uint16_t(n+1)};
   if(const char *faute=vecto::verifier(a.o,uint32_t(o.size()*4)))return rate(faute,n,0,0,0);
   for(int i=0;i<16;i++){k=100*n+i;oeil.perso(a,hasard()%12);if(!verifier())return false;}
  }
  return true;
 }
 // Une scène, en direct puis écrite dans un fichier : la même image, aux arrondis près.
 bool scenesRecues(){
  Image direct;
  for(int s=0;s<15;s++)for(k=0;k*1000u/60<jeu::durees[s];k+=24){  // à des instants qui tombent sur une image
   oeil.scene(SCENE+s,k*1000/60);oeil.entiere(direct);
   Fichier f(hasard);f.scene(m.pose,s,k);
   const auto o=f.fichier();
   const vecto::Perso a{reinterpret_cast<const uint8_t*>(o.data()),uint16_t(k+1)};
   if(const char *faute=vecto::verifier(a.o,uint32_t(o.size()*4)))return rate(faute,s,0,0,0);
   oeil.perso(a,0);oeil.entiere(entier);++images;
   int loin=0,pire=0;
   for(int i=0;i<COTE*COTE;i++){
    const int e=std::max({abs((entier[i]>>11)-(direct[i]>>11)),abs((entier[i]>>5&63)-(direct[i]>>5&63))/2,abs((entier[i]&31)-(direct[i]&31))});
    loin+=e>1;pire=std::max(pire,e);
   }
   if(pire>4||loin>COTE*COTE/200)return rate("scene differente dans un fichier",s,k,loin,pire);  // des bords, à 1/16 de pixel
  }
  return true;
 }
 // Des fichiers où quelques octets ont changé, leur CRC refait : refusés, ou dessinés sans rien écrire ni lire ailleurs.
 bool abimees(){
  for(int n=0;n<10*ardeur;n++){
   Fichier f(hasard);
   for(int i=0;i<3;i++)f.image(hasard()%4==0);
   const auto bon=f.fichier();
   for(k=0;k<40;k++){
    auto o=bon;
    auto *octet=reinterpret_cast<uint8_t*>(o.data());
    if(hasard()%8==0)o.resize(1+hasard()%o.size());
    for(int i=hasard()%8;i>=0;i--){const size_t j=hasard()%3?hasard()%(o.size()*4):hasard()%std::min<size_t>(o.size()*4,64);octet[j]=uint8_t(hasard()%2?octet[j]^(1<<hasard()%8):hasard());}
    if(hasard()%16)Fichier::signer(o);
    const vecto::Perso a{octet,uint16_t(k+1)};
    if(vecto::verifier(octet,uint32_t(o.size()*4))){++refuses;continue;}
    ++acceptes;
    oeil.perso(a,hasard()%a.images());
    const int y=hasard()%COTE,h=1+hasard()%(COTE-y),x=hasard()%COTE,l=1+hasard()%(COTE-x);
    oeil.lignes(b.data(),y,h,x,x+l);
   }
  }
  return true;
 }
 bool travailler(){
  if(travail<=vecto::CLIPS){
   const int n=banque.images(travail);
   for(k=0;k<n;k+=1+k%3){clip(travail,k);if(!verifier())return false;}
   clip(travail,n/2);oeil.entiere(planche[travail]);
  }else if(travail>=SCENE&&travail<SUIVI){
   const unsigned duree=jeu::durees[travail-SCENE];
   for(k=0;k*1000u/60<duree;k+=1+k%3){oeil.scene(travail,k*1000/60);if(!verifier())return false;}
   oeil.scene(travail,duree/2);oeil.entiere(planche[travail]);
  }else if(travail==SUIVI){  // en mouvement, à 60 images/s, tous les visages
   regard::Suivi demo;
   for(k=0;k<1200;k++){
    const uint32_t t=k*1000/60;
    ld::Mesure f{};
    if(k<1000)f.p[0]={int16_t(2500*sin(k*.017)),int16_t(900+1500*(.5+.5*sin(k*.006)))};
    demo.observer(f,t);
    if(k%170==60)demo.expression(k/170%6);
    if(k==700)demo.regler(80,0);
    if(k==760)demo.regler(0,90);
    if(k%230==100)demo.clin(t);
    oeil.suivi(demo.avancer(t));if(!verifier())return false;
   }
  }else if(travail==HASARD)for(k=0;k<1000;k++){auHasard();if(!verifier())return false;}
  else if(travail==ANNEAU_LED)for(k=0;k<100;k++){couleurs();if(!verifier())return false;}
  else if(travail==MELANGE)for(k=0;k<1200;k++){nimporteQuoi();if(!verifier())return false;}
  else if(travail>=CADRES&&travail<EMPREINTES)for(k=0;k<1000;k++){if(k%5==0)cadrer();nimporteQuoi();if(!verifier())return false;}
  else if(travail==EMPREINTES)return empreintesJustes();
  else if(travail==RECUES)return recues();
  else if(travail==SCENES_RECUES)return scenesRecues();
  else if(travail>=ABIMEES)return abimees();
  return true;
 }
 void tourner(){
  while((travail=suivant++)<FIN){hasard.seed(travail);if(!travailler())return;}
 }
};
int main(int argc,char **argv){
 FILE *f=argc>1?fopen(argv[1],"rb"):nullptr;
 if(!f){fprintf(stderr,"vecto.bin ?\n");return 1;}
 fseek(f,0,SEEK_END);octets.resize(ftell(f));rewind(f);
 const bool lu=fread(octets.data(),1,octets.size(),f)==octets.size();
 fclose(f);
 if(!lu)return 1;
 if(argc>3)ardeur=atoi(argv[3]);
 std::vector<std::thread> equipe;
 for(unsigned i=0;i<std::max(1u,std::thread::hardware_concurrency());i++)equipe.emplace_back([]{std::make_unique<Banc>()->tourner();});
 for(auto &t:equipe)t.join();
 if(!juste)return 1;
 printf("%d images, %d fenetres : toutes justes. Ecran toujours juste, %lld%% des pixels du disque envoyes. Eclats : %d places sur %d.\n",
        int(images),int(fenetres),100*envoyes/entiers,int(placesMax),PLACES);
 printf("Animations recues : %d fichiers abimes refuses, %d acceptes et dessines.\n",int(refuses),int(acceptes));
 if(placesMax>PLACES)return 1;
 if(argc>2&&(f=fopen(argv[2],"wb"))){for(auto &p:planche)if(!p.empty())fwrite(p.data(),2,p.size(),f);fclose(f);}
}
