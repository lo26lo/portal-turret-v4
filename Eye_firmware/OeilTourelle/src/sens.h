#pragma once
#include <stdint.h>
// Le sens de l'image sur l'écran, par quarts de tour dans le sens des aiguilles d'une montre.
// L'écran la tourne lui-même : son registre 36h dit comment il range dans sa mémoire les pixels
// qu'il reçoit. Bit 7 : ses lignes à l'envers ; bit 6 : ses colonnes à l'envers ; bit 5 : les deux
// échangées, d'où les quarts de tour (absent de la fiche V0.01 du CO5300, vérifié en relisant sa
// mémoire). Le moteur n'en sait rien, et l'image ne coûte rien de plus à dessiner ni à envoyer.
namespace sens {
constexpr int COTE=466,COLONNES=480;  // ce qu'il montre, et les colonnes de sa mémoire
struct Sens {uint8_t reg,x,y;};       // 36h ; l'adresse du premier pixel de l'image
// L'image occupe toujours ses colonnes 8 à 473, celles d'origine (36h à C0h, décalage de 6).
constexpr Sens SENS[4]={{0xC0,6,0},{0xA0,0,8},{0x00,8,0},{0x60,0,6}};
// Un quart de tour : nos lignes sont des colonnes de la dalle.
constexpr bool debout(int q){return SENS[q].reg&0x20;}
// La dalle relit sa ligne 0 d'abord : le bas de l'image, quand elle est droite.
constexpr bool basDAbord(int q){return !debout(q)&&(SENS[q].reg&0x80);}
// Debout, elle relit l'image de la droite vers la gauche, ou l'inverse.
constexpr bool droiteDAbord(int q){return debout(q)&&(SENS[q].reg&0x80);}
struct Point {int x,y;};
// Où la dalle montre le pixel (x, y) de l'image, dans sa mémoire.
constexpr Point place(int q,int x,int y){
 const Sens &s=SENS[q];
 const int a=s.x+x,b=s.y+y,colonne=debout(q)?b:a,ligne=debout(q)?a:b;
 return {s.reg&0x40?COLONNES-1-colonne:colonne,s.reg&0x80?COTE-1-ligne:ligne};
}
// La première des lignes de la dalle que couvrent les pixels [x0, x1) x [y0, y1) de l'image.
constexpr int premiere(int q,int x0,int x1,int y0,int y1){
 const int a=place(q,x0,y0).y,b=place(q,x1-1,y1-1).y;
 return a<b?a:b;
}
// Ce que l'écran reçoit avant des pixels : 36h, puis ses adresses, 2Ah de a0 à a1, 2Bh de b0 à b1.
struct Fenetre {uint8_t reg;int a0,a1,b0,b1;};
// Pour les pixels [x0, x1) x [y0, y1) de l'image.
constexpr Fenetre fenetre(int q,int x0,int x1,int y0,int y1){
 const Sens &s=SENS[q];
 return {s.reg,s.x+x0,s.x+x1-1,s.y+y0,s.y+y1-1};
}
// Par 2Bh, l'écran n'atteint que l'adresse 465, sa hauteur ; au-delà, il revient au début de la
// fenêtre. Un quart de tour plus loin, les dernières lignes de l'image, de portee(q) à la fin,
// n'y tiennent donc pas : elles s'écrivent par l'autre bout, ses colonnes comptées dans l'autre
// sens, la toute dernière d'abord.
constexpr int portee(int q){return debout(q)?COTE-SENS[q].y:COTE;}
constexpr Fenetre revers(int q){
 const Sens &s=SENS[q];
 const int fin=COLONNES-1-s.y;
 return {uint8_t(s.reg^0x40),s.x,s.x+COTE-1,fin-(COTE-1),fin-portee(q)};
}
// Le centre de l'image (x, y depuis celui de l'écran, dans le sens de l'image) quand elle tourne
// d'un quart de tour de plus sans quitter sa place sur la dalle.
inline void suivre(float &x,float &y){const float avant=x;x=y;y=-avant;}
}
