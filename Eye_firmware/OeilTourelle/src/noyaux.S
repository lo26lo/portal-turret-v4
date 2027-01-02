// Les noyaux du moteur vectoriel en instructions vectorielles de l'ESP32-S3 (PIE).
// noyaux.h dit ce que fait chacun, en C++ : mêmes nombres, au bit près (commande
// `noyaux`). En mémoire interne (IRAM) : les deux cœurs y tournent sans se disputer
// le cache de la flash.
//
// Huit registres q0 à q7 de huit mots de 16 bits. Une lecture, un produit, un
// ee.vrelu ou un ee.ldxq ne sert que deux instructions plus loin (sinon le processeur
// attend) ; les boucles sont donc entrelacées, chaque pavé commençant pendant que le
// précédent finit. Les formes .ld.incp et .st.incp lisent ou écrivent seize octets en
// même temps qu'elles calculent ; une écriture y prend la valeur d'avant le calcul.
//
// Une colonne, ce sont quatre pavés à la suite, un par ligne : les noyaux qui suivent
// une géométrie la déroulent ligne par ligne. Au-delà de 255 octets une boucle n'est
// plus gratuite (loopgtz) ; bnez coûte trois cycles, pour quatre pavés.
#if defined(__XTENSA__)

.macro fonction nom, pile=32
 .global \nom
 .type \nom,@function
 .align 4
\nom:
 entry a1,\pile
.endm
// Le mot de 16 bits x dans les huit voies de q (par la pile, à la place `ou`).
.macro partout q, x, ou=0
 s16i \x,a1,\ou
 addi a15,a1,\ou
 ee.vldbc.16 \q,a15
.endm
// Quatre mots de 32 bits de la table t, aux places données par quatre voies de x. Elles
// sont signées, ce que le manuel ne dit pas : la table est donnée par sa fin.
.macro lire4 q, x, t, de
 ee.ldxq.32 \q,\x,\t,0,\de
 ee.ldxq.32 \q,\x,\t,1,(\de+1)
 ee.ldxq.32 \q,\x,\t,2,(\de+2)
 ee.ldxq.32 \q,\x,\t,3,(\de+3)
.endm
// Un champ (a4) : q0 les écarts de la première colonne, q3 leur pas, q4 fin ; a8 k, a9
// 15 ; a4 reste sur q0[0], le premier des nombres propres à chaque ligne.
.macro champ
 ee.vld.128.ip q0,a4,32
 ee.vldbc.16.ip q1,a4,2
 ee.vldbc.16.ip q3,a4,2
 ee.vldbc.16.ip q4,a4,2
 ee.vadds.s16 q0,q0,q1
 l16si a8,a4,0
 movi.n a9,15
 ssai 15
 addi a4,a4,-22
.endm
// Les places dans la table du premier pavé (q1), et le carré de ses écarts (q2).
.macro places
 ee.vldbc.16.ip q1,a4,2
 ee.vmul.s16 q2,q0,q0
 nop
 ee.vsubs.s16 q1,q1,q2
 ee.vrelu.s16 q1,a8,a9
 nop
 ee.vmax.s16 q1,q1,q4
.endm

.section .iram1.noyaux,"ax"

// ---------------------------------------------------------------- mélanges, n pavés à la suite
// void noyau_remplir(Pave *p, int n, const int16_t *c)
fonction noyau_remplir
 ee.vldbc.16.ip q0,a4,2
 ee.vldbc.16.ip q1,a4,2
 ee.vldbc.16.ip q2,a4,2
 loopgtz a3,1f
 ee.vst.128.ip q0,a2,16
 ee.vst.128.ip q1,a2,16
 ee.vst.128.ip q2,a2,16
1:
 retw.n

// void noyau_meler(Pave *p, int n, const int16_t *c, const int16_t *o, int saut, int sar)
fonction noyau_meler
 ee.vldbc.16.ip q5,a4,2
 ee.vldbc.16.ip q6,a4,2
 ee.vldbc.16.ip q7,a4,2
 ssr a7
 mov.n a8,a2
 ee.vld.128.xp q0,a5,a6
 ee.vld.128.ip q1,a2,16
 ee.vld.128.ip q2,a2,16
 ee.vsubs.s16 q3,q5,q1
 loopgtz a3,1f
 ee.vmul.s16 q3,q3,q0
 ee.vsubs.s16 q4,q6,q2
 ee.vadds.s16.ld.incp q3,a2,q1,q1,q3
 ee.vmul.s16.st.incp q1,a8,q4,q4,q0
 ee.vsubs.s16 q1,q7,q3
 ee.vadds.s16 q2,q2,q4
 ee.vmul.s16.st.incp q2,a8,q1,q1,q0
 ee.vld.128.xp q0,a5,a6
 ee.vadds.s16.ld.incp q1,a2,q3,q3,q1
 ee.vld.128.ip q2,a2,16
 ee.vsubs.s16.st.incp q3,a8,q3,q5,q1
1:
 retw.n

// void noyau_ajouter(Pave *p, int n, const int16_t *c, const int16_t *o, int saut, int sar)
fonction noyau_ajouter
 ee.vldbc.16.ip q5,a4,2
 ee.vldbc.16.ip q6,a4,2
 ee.vldbc.16.ip q7,a4,2
 ssr a7
 mov.n a8,a2
 ee.vld.128.xp q0,a5,a6
 loopgtz a3,1f
 ee.vmul.s16.ld.incp q2,a2,q1,q5,q0
 ee.vmul.s16.ld.incp q4,a2,q3,q6,q0
 ee.vadds.s16.ld.incp q2,a2,q1,q1,q2
 ee.vmul.s16.st.incp q1,a8,q0,q7,q0
 ee.vadds.s16 q3,q3,q4
 ee.vadds.s16.st.incp q3,a8,q2,q0,q2
 ee.vld.128.xp q0,a5,a6
 ee.vst.128.ip q2,a8,16
1:
 retw.n

// void noyau_meler_source(Pave *p, int n, const Pave *s, const int16_t *o, int saut, int sar)
fonction noyau_meler_source
 ssr a7
 mov.n a8,a2
 ee.vld.128.xp q0,a5,a6
 ee.vld.128.ip q1,a2,16
 ee.vld.128.ip q2,a4,16
 ee.vld.128.ip q3,a2,16
 ee.vsubs.s16.ld.incp q4,a4,q2,q2,q1
 ee.vmul.s16 q2,q2,q0
 loopgtz a3,1f
 ee.vsubs.s16.ld.incp q5,a2,q4,q4,q3
 ee.vadds.s16.ld.incp q6,a4,q1,q1,q2
 ee.vmul.s16.st.incp q1,a8,q4,q4,q0
 ee.vsubs.s16.ld.incp q1,a2,q6,q6,q5
 ee.vadds.s16.ld.incp q2,a4,q3,q3,q4
 ee.vmul.s16.st.incp q3,a8,q6,q6,q0
 ee.vld.128.xp q0,a5,a6
 ee.vadds.s16.ld.incp q3,a2,q5,q5,q6
 ee.vsubs.s16.ld.incp q4,a4,q2,q2,q1
 ee.vmul.s16.st.incp q5,a8,q2,q2,q0
1:
 retw.n

// void noyau_ajouter_source(Pave *p, int n, const Pave *s, const int16_t *o, int saut, int sar)
fonction noyau_ajouter_source
 ssr a7
 mov.n a8,a2
 ee.vld.128.ip q1,a4,16
 loopgtz a3,1f
 ee.vld.128.xp q0,a5,a6
 ee.vld.128.ip q2,a4,16
 ee.vmul.s16.ld.incp q3,a2,q1,q1,q0
 ee.vmul.s16.ld.incp q4,a2,q2,q2,q0
 ee.vadds.s16.ld.incp q5,a4,q3,q3,q1
 ee.vadds.s16.ld.incp q6,a2,q4,q4,q2
 ee.vmul.s16.st.incp q3,a8,q5,q5,q0
 ee.vst.128.ip q4,a8,16
 ee.vadds.s16.ld.incp q1,a4,q6,q6,q5
 ee.vst.128.ip q6,a8,16
1:
 retw.n

// void noyau_poser(Pave *p, int n, const Pave *s, const int16_t *o)
fonction noyau_poser
 ssai 15
 mov.n a8,a2
 ee.vld.128.ip q1,a2,16
 loopgtz a3,1f
 ee.vld.128.ip q0,a5,16
 ee.vld.128.ip q2,a2,16
 ee.vmul.s16.ld.incp q3,a4,q1,q1,q0
 ee.vmul.s16.ld.incp q4,a4,q2,q2,q0
 ee.vadds.s16.ld.incp q5,a2,q3,q3,q1
 ee.vadds.s16.ld.incp q6,a4,q4,q4,q2
 ee.vmul.s16.st.incp q3,a8,q5,q5,q0
 ee.vst.128.ip q4,a8,16
 ee.vadds.s16.ld.incp q1,a2,q6,q6,q5
 ee.vst.128.ip q6,a8,16
1:
 retw.n

// void noyau_produit(int16_t *o, int n, const int16_t *a, int saut, int sar)
fonction noyau_produit
 ssr a6
 mov.n a8,a2
 ee.vld.128.ip q0,a2,16
 ee.vld.128.xp q1,a4,a5
 nop
 ee.vmul.s16.ld.incp q0,a2,q2,q0,q1
 loopgtz a3,1f
 ee.vld.128.xp q1,a4,a5
 ee.vst.128.ip q2,a8,16
 ee.vmul.s16.ld.incp q0,a2,q2,q0,q1
1:
 retw.n

// ---------------------------------------------------------------- champs, n colonnes
// void noyau_radial(Pave *p, int n, const Champ *g, const uint32_t *rv, const uint32_t *b)
// Une ligne : q1 les places ; q5, q6 : rouge et vert ; q7, q5 : bleu et ce que porte sa
// moitié haute ; puis les places de la ligne suivante, ou du haut de la colonne suivante.
.macro rang_radial derniere, reste
 lire4 q5,q1,a5,0
 lire4 q6,q1,a5,4
 ee.ldxq.32 q7,q1,a6,0,0
 ee.vunzip.16 q5,q6
 .if \derniere
 ee.vadds.s16.st.incp q5,a2,q0,q0,q3
 addi a4,a4,-8
 ee.vmul.s16 q2,q0,q0
 .else
 ee.vst.128.ip q5,a2,16
 .endif
 ee.ldxq.32 q7,q1,a6,1,1
 ee.ldxq.32 q7,q1,a6,2,2
 ee.ldxq.32 q7,q1,a6,3,3
 lire4 q5,q1,a6,4
 ee.vldbc.16.ip q1,a4,2
 ee.vunzip.16 q7,q5
 ee.vsubs.s16.st.incp q7,a2,q1,q1,q2
 ee.vrelu.s16 q1,a8,a9
 ee.vst.128.ip q6,a2,16
 .if \reste
 ee.vmax.s16.st.incp q5,a7,q1,q1,q4
 .else
 ee.vmax.s16 q1,q1,q4
 .endif
.endm
fonction noyau_radial
 champ
 places
 beqz a3,2f
1:
 rang_radial 0,0
 rang_radial 0,0
 rang_radial 0,0
 rang_radial 1,0
 addi.n a3,a3,-1
 bnez a3,1b
2:
 retw.n

// void noyau_radial_reste(Pave *p, int n, const Champ *g, const uint32_t *rv, const uint32_t *b, int16_t *o)
fonction noyau_radial_reste
 champ
 places
 beqz a3,2f
1:
 rang_radial 0,1
 rang_radial 0,1
 rang_radial 0,1
 rang_radial 1,1
 addi.n a3,a3,-1
 bnez a3,1b
2:
 retw.n

// void noyau_radial_paires(Pave *p, int n, const Champ *g, const uint32_t *rv, const uint32_t *b)
// Deux lignes d'un coup : chaque canal écrit dans les deux pavés avant de céder son registre.
.macro paire_radial derniere
 lire4 q5,q1,a5,0
 lire4 q6,q1,a5,4
 ee.ldxq.32 q7,q1,a6,0,0
 ee.vunzip.16 q5,q6
 ee.ldxq.32 q7,q1,a6,1,1
 ee.vst.128.ip q5,a2,48
 ee.ldxq.32 q7,q1,a6,2,2
 ee.vst.128.ip q5,a2,-32
 ee.ldxq.32 q7,q1,a6,3,3
 .if \derniere
 ee.vadds.s16 q0,q0,q3
 addi a4,a4,-4
 ee.vmul.s16 q2,q0,q0
 .endif
 lire4 q5,q1,a6,4
 ee.vldbc.16.ip q1,a4,2
 ee.vunzip.16 q7,q5
 ee.vsubs.s16 q1,q1,q2
 ee.vst.128.ip q7,a2,48
 ee.vrelu.s16 q1,a8,a9
 ee.vst.128.ip q7,a2,-32
 ee.vst.128.ip q6,a2,48
 ee.vmax.s16.st.incp q6,a2,q1,q1,q4
.endm
fonction noyau_radial_paires
 champ
 places
 loopgtz a3,1f
 paire_radial 0
 paire_radial 1
1:
 retw.n

// void noyau_aplats(Pave *p, int n, const Champ *g, const uint32_t *rv, const uint32_t *b)
// Huit colonnes à la fois : leurs huit couleurs sur la pile, puis chacune étalée.
fonction noyau_aplats,80
 champ
 ee.vldbc.16.ip q2,a4,0
 movi.n a12,-30
1:
 ee.vmul.s16 q1,q0,q0
 ee.vadds.s16 q0,q0,q3
 ee.vsubs.s16 q1,q2,q1
 ee.vrelu.s16 q1,a8,a9
 mov.n a10,a1
 ee.vmax.s16 q1,q1,q4
 lire4 q5,q1,a5,0
 lire4 q6,q1,a5,4
 ee.ldxq.32 q7,q1,a6,0,0
 ee.vunzip.16 q5,q6
 ee.ldxq.32 q7,q1,a6,1,1
 ee.vst.128.ip q5,a10,32
 ee.ldxq.32 q7,q1,a6,2,2
 ee.vst.128.ip q6,a10,-16
 ee.ldxq.32 q7,q1,a6,3,3
 lire4 q5,q1,a6,4
 movi.n a11,8
 ee.vunzip.16 q7,q5
 ee.vst.128.ip q7,a10,-16
 min a11,a11,a3
 loopgtz a11,2f
 ee.vldbc.16.ip q5,a10,16
 ee.vldbc.16.ip q7,a10,16
 ee.vldbc.16.xp q6,a10,a12
 .rept 4
 ee.vst.128.ip q5,a2,16
 ee.vst.128.ip q7,a2,16
 ee.vst.128.ip q6,a2,16
 .endr
2:
 addi a3,a3,-8
 bgei a3,1,1b
 retw.n

// void noyau_lineaire(Pave *p, int n, const Champ *g, const uint32_t *rv, const uint32_t *b)
// q0 la place le long de l'axe ; q2 son pas par ligne, q3 de la quatrième à la colonne
// suivante ; -1 est sur la pile, lu quand q1 est libre.
.macro rang_lineaire pas
 lire4 q5,q1,a5,0
 lire4 q6,q1,a5,4
 ee.ldxq.32 q7,q1,a6,0,0
 ee.vunzip.16 q5,q6
 ee.vadds.s16.st.incp q5,a2,q0,q0,\pas
 ee.ldxq.32 q7,q1,a6,1,1
 ee.ldxq.32 q7,q1,a6,2,2
 ee.ldxq.32 q7,q1,a6,3,3
 lire4 q5,q1,a6,4
 ee.vldbc.16 q1,a1
 ee.vunzip.16 q7,q5
 ee.vmin.s16.st.incp q7,a2,q1,q1,q0
 ee.vrelu.s16 q1,a8,a9
 ee.vst.128.ip q6,a2,16
 ee.vmax.s16 q1,q1,q4
.endm
fonction noyau_lineaire,48
 ee.vld.128.ip q0,a4,16
 ee.vldbc.16.ip q2,a4,16
 ee.vldbc.16.ip q1,a4,2
 ee.vldbc.16.ip q3,a4,2
 ee.vldbc.16.ip q4,a4,2
 ee.vadds.s16 q0,q0,q1
 l16si a8,a4,0
 movi.n a9,15
 movi.n a10,-1
 s16i a10,a1,0
 ssai 15
 ee.vldbc.16 q1,a1
 nop
 ee.vmin.s16 q1,q1,q0
 ee.vrelu.s16 q1,a8,a9
 nop
 ee.vmax.s16 q1,q1,q4
 beqz a3,2f
1:
 rang_lineaire q2
 rang_lineaire q2
 rang_lineaire q2
 rang_lineaire q3
 addi.n a3,a3,-1
 bnez a3,1b
2:
 retw.n

// void noyau_opacites(int16_t *o, int n, const Champ *g, const uint32_t *t)
.macro rang_opacites derniere
 lire4 q5,q1,a5,0
 .if \derniere
 ee.vadds.s16 q0,q0,q3
 addi a4,a4,-8
 ee.vmul.s16 q2,q0,q0
 .endif
 lire4 q6,q1,a5,4
 ee.vldbc.16.ip q1,a4,2
 ee.vunzip.16 q5,q6
 ee.vsubs.s16.st.incp q5,a2,q1,q1,q2
 ee.vrelu.s16 q1,a8,a9
 nop
 ee.vmax.s16 q1,q1,q4
.endm
fonction noyau_opacites
 champ
 places
 loopgtz a3,1f
 rang_opacites 0
 rang_opacites 0
 rang_opacites 0
 rang_opacites 1
1:
 retw.n

// void noyau_lueur(int16_t *o, int n, const Champ *g, const uint32_t *t)
// La place est la plus proche du centre de la fine (q1) et de la large (q6).
// Une ligne, ou deux pareilles ; derniere : ce qu'il faut reculer pour revenir à la première.
.macro rang_lueur derniere, deux
 .if \derniere
 ee.vadds.s16 q0,q0,q3
 addi a12,a12,-\derniere
 .endif
 ee.ldxq.32 q6,q1,a5,0,0
 ee.ldxq.32 q6,q1,a5,1,1
 ee.vldbc.16.ip q2,a12,2
 ee.ldxq.32 q6,q1,a5,2,2
 ee.vadds.s16 q2,q2,q0
 ee.vmul.s16 q2,q2,q2
 ee.ldxq.32 q6,q1,a5,3,3
 lire4 q7,q1,a5,4
 .if \derniere
 addi a4,a4,-\derniere
 .endif
 ee.vldbc.16.ip q1,a4,2
 ee.vunzip.16 q6,q7
 ee.vsubs.s16 q1,q1,q2
 ee.vrelu.s16 q6,a11,a9
 ee.vrelu.s16 q1,a8,a9
 .if \deux
 ee.vst.128.ip q6,a2,16
 .endif
 ee.vst.128.ip q6,a2,16
 ee.orq q6,q1,q1
 ee.vrelu.s16 q6,a10,a9
 ee.vmax.s16 q1,q1,q4
 ee.vadds.s16 q6,q6,q5
 ee.vmax.s16 q1,q1,q6
.endm
.macro debut_lueur
 champ
 l16si a11,a4,24
 addi a12,a4,8
 movi a10,-497
 partout q4,a10
 movi a10,-240
 partout q5,a10,2
 movi.n a10,1
 slli a10,a10,11
 ee.vldbc.16.ip q2,a12,2
 ee.vldbc.16.ip q1,a4,2
 ee.vadds.s16 q2,q2,q0
 ee.vmul.s16 q2,q2,q2
 nop
 ee.vsubs.s16 q1,q1,q2
 ee.vrelu.s16 q1,a8,a9
 nop
 ee.orq q6,q1,q1
 ee.vrelu.s16 q6,a10,a9
 ee.vmax.s16 q1,q1,q4
 ee.vadds.s16 q6,q6,q5
 ee.vmax.s16 q1,q1,q6
.endm
fonction noyau_lueur,48
 debut_lueur
 beqz a3,2f
1:
 rang_lueur 0,0
 rang_lueur 0,0
 rang_lueur 0,0
 rang_lueur 8,0
 addi.n a3,a3,-1
 bnez a3,1b
2:
 retw.n

// void noyau_lueur_paires(int16_t *o, int n, const Champ *g, const uint32_t *t)
fonction noyau_lueur_paires,48
 debut_lueur
 loopgtz a3,1f
 rang_lueur 0,1
 rang_lueur 4,1
1:
 retw.n

// void noyau_disque(int16_t *o, int n, const Champ *g)
// q1 le carré des écarts ; q4 k, q5 64, q6 128 ; q7 et q2, deux lignes de front.
.macro bords
 ee.vld.128.ip q0,a4,32
 ee.vldbc.16.ip q1,a4,2
 ee.vldbc.16.ip q3,a4,4
 ee.vadds.s16 q0,q0,q1
 ee.vldbc.16.ip q4,a4,0
 movi.n a10,64
 addi a4,a4,-22
 partout q5,a10
 movi.n a10,0
 ee.vmul.s16 q1,q0,q0
 ee.vadds.s16 q6,q5,q5
.endm
.macro paire_disque
 ee.vldbc.16.ip q7,a4,2
 ee.vldbc.16.ip q2,a4,2
 ee.vsubs.s16 q7,q7,q1
 ee.vsubs.s16 q2,q2,q1
 ee.vmul.s16 q7,q7,q4
 ee.vmul.s16 q2,q2,q4
 ee.vadds.s16 q7,q7,q5
 ee.vadds.s16 q2,q2,q5
 ee.vmin.s16 q7,q7,q6
 ee.vmin.s16 q2,q2,q6
 ee.vrelu.s16 q7,a10,a10
 ee.vrelu.s16 q2,a10,a10
 ee.vst.128.ip q7,a2,16
 ee.vst.128.ip q2,a2,16
.endm
fonction noyau_disque,48
 ssai 15
 bords
 loopgtz a3,1f
 paire_disque
 ee.vadds.s16 q0,q0,q3
 paire_disque
 addi a4,a4,-8
 ee.vmul.s16 q1,q0,q0
1:
 retw.n

// void noyau_evider(int16_t *o, int n, const Champ *g)
fonction noyau_evider,48
 ssai 15
 bords
 loopgtz a3,1f
 .rept 4
 ee.vldbc.16.ip q7,a4,2
 ee.vld.128.ip q2,a2,0
 ee.vsubs.s16 q7,q7,q1
 ee.vmul.s16 q7,q7,q4
 nop
 ee.vadds.s16 q7,q7,q5
 ee.vmin.s16 q7,q7,q6
 ee.vrelu.s16 q7,a10,a10
 nop
 ee.vsubs.s16 q2,q2,q7
 ee.vrelu.s16 q2,a10,a10
 nop
 ee.vst.128.ip q2,a2,16
 .endr
 ee.vadds.s16 q0,q0,q3
 addi a4,a4,-8
 ee.vmul.s16 q1,q0,q0
1:
 retw.n

// ---------------------------------------------------------------- droites, n colonnes
// void noyau_losange(int16_t *c, int16_t *p, int n, const int16_t *e0, const int16_t (*pas)[3], Losange *z)
// q0 à q4 : les distances aux deux courts bords, à la pointe, aux deux longs ; q5 la
// fente, q6 son contour, q7 la constante suivante, lue d'avance dans la place de travail.
.macro rang_losange
 ee.vmin.s16 q6,q4,q7
 ee.vadds.s16 q5,q5,q6
 ee.vsubs.s16.ld.incp q7,a5,q5,q5,q7
 ee.vmin.s16 q6,q0,q1
 ee.vadds.s16.ld.incp q7,a5,q0,q0,q7
 ee.vmin.s16 q5,q5,q6
 ee.vadds.s16.ld.incp q7,a5,q1,q1,q7
 ee.vrelu.s16 q5,a8,a8
 ee.vmin.s16 q6,q6,q2
 ee.vadds.s16.ld.incp q7,a5,q2,q2,q7
 ee.vmin.s16.st.incp q5,a3,q6,q6,q3
 ee.vadds.s16.ld.incp q7,a5,q3,q3,q7
 ee.vmin.s16.ld.incp q5,a5,q6,q6,q4
 ee.vadds.s16.ld.incp q7,a5,q4,q4,q7
 ee.vmin.s16 q6,q6,q5
 ee.vadds.s16.ld.incp q7,a5,q6,q6,q7
 ee.vrelu.s16 q6,a8,a8
.endm
fonction noyau_losange
 addmi a9,a7,256
 ee.vld.128.ip q7,a9,0
 mov.n a10,a7
 movi a11,128
 add.n a11,a7,a11
 ssai 3
 .irp q,q0,q1,q2,q3,q4
 ee.vldbc.16.ip \q,a6,2
 ee.vldbc.16.ip q5,a6,2
 ee.vmul.s16 \q,\q,q7
 ee.vst.128.ip q5,a10,16
 ee.vldbc.16.ip q6,a6,2
 ee.vldbc.16.ip q5,a5,2
 ee.vst.128.ip q6,a11,16
 ee.vadds.s16 \q,\q,q5
 .endr
 addi a9,a7,112
 ee.vld.128.ip q7,a9,0
 mov.n a5,a7
 movi.n a8,0
 ee.vmin.s16 q5,q3,q7
 beqz a4,2f
1:
 rang_losange
 addi a5,a5,-128
 ee.vmin.s16.st.incp q6,a2,q5,q3,q7
 rang_losange
 addi a5,a5,-128
 ee.vmin.s16.st.incp q6,a2,q5,q3,q7
 rang_losange
 nop
 ee.vmin.s16.st.incp q6,a2,q5,q3,q7
 rang_losange
 addmi a5,a5,-256
 ee.vmin.s16.st.incp q6,a2,q5,q3,q7
 addi.n a4,a4,-1
 bnez a4,1b
2:
 retw.n

// void noyau_segment(int16_t *o, int n, Segment *g)
// q0 t, q1 u ; q4 |t| ; q5 ce qui dépasse du bout ; q6 la distance, puis la part couverte.
.macro rang_segment
 ee.vmax.s16.ld.incp q3,a4,q4,q0,q0
 ee.vmax.s16.ld.incp q7,a4,q5,q1,q1
 ee.vrelu.s16 q4,a10,a8
 ee.vrelu.s16 q5,a10,a8
 ee.vadds.s16.ld.incp q3,a4,q0,q0,q3
 ee.vadds.s16.ld.incp q7,a4,q1,q1,q7
 ee.vsubs.s16.ld.incp q3,a4,q5,q3,q5
 ee.vmin.s16.ld.incp q7,a4,q5,q5,q7
 ee.vrelu.s16 q5,a11,a8
 ee.vld.128.ip q2,a2,0
 ee.vmax.s16 q6,q4,q5
 ee.vmin.s16 q4,q4,q5
 ee.vmul.s16.ld.incp q3,a4,q5,q6,q3
 ee.vmul.s16.ld.incp q7,a4,q4,q4,q7
.endm
.macro fin_segment
 ee.vadds.s16 q5,q5,q4
 ee.vmax.s16 q6,q6,q5
 ee.vsubs.s16 q6,q3,q6
 ee.vmin.s16 q6,q6,q7
 ee.vmax.s16 q6,q6,q2
 ee.vst.128.ip q6,a2,16
.endm
fonction noyau_segment
 addmi a5,a4,256
 ee.vld.128.ip q7,a5,16
 mov.n a6,a4
 ee.vldbc.16.ip q0,a5,2
 ee.vldbc.16.ip q2,a5,2
 ee.vldbc.16.ip q3,a5,2
 ee.vldbc.16.ip q4,a5,2
 ssai 0
 ee.vmul.s16 q2,q2,q7
 ee.vst.128.ip q3,a6,128
 ee.vst.128.ip q4,a6,-112
 ee.vadds.s16 q0,q0,q2
 ee.vldbc.16.ip q1,a5,2
 ee.vldbc.16.ip q2,a5,2
 ee.vldbc.16.ip q3,a5,2
 ee.vldbc.16.ip q4,a5,2
 ssai 3
 ee.vmul.s16 q2,q2,q7
 ee.vst.128.ip q3,a6,128
 ee.vst.128.ip q4,a6,-112
 ee.vadds.s16 q1,q1,q2
 ee.vldbc.16.ip q5,a5,2
 ee.vldbc.16.ip q6,a5,2
 movi.n a8,0
 ee.vst.128.ip q5,a6,128
 ee.vst.128.ip q5,a6,-64
 ee.vst.128.ip q6,a6,128
 ee.vst.128.ip q6,a6,0
 movi.n a10,-1
 movi.n a11,-8
 ssai 8
 beqz a3,2f
1:
 rang_segment
 addi a4,a4,-128
 fin_segment
 rang_segment
 addi a4,a4,-128
 fin_segment
 rang_segment
 nop
 fin_segment
 rang_segment
 addmi a4,a4,-256
 fin_segment
 addi.n a3,a3,-1
 bnez a3,1b
2:
 retw.n

// ---------------------------------------------------------------- volets
// void noyau_distance(int16_t *v, int n, const int16_t *bord, const int16_t *cosinus, int y32)
fonction noyau_distance,48
 partout q4,a6
 addi a6,a6,32
 partout q5,a6,2
 addi a6,a6,32
 partout q6,a6,4
 addi a6,a6,32
 partout q7,a6,6
 ssai 8
 loopgtz a3,1f
 ee.vld.128.ip q0,a4,16
 ee.vld.128.ip q1,a5,16
 ee.vsubs.s16 q2,q4,q0
 ee.vsubs.s16 q3,q5,q0
 ee.vmul.s16 q2,q2,q1
 ee.vmul.s16 q3,q3,q1
 ee.vsubs.s16.st.incp q2,a2,q2,q6,q0
 ee.vsubs.s16.st.incp q3,a2,q3,q7,q0
 ee.vmul.s16 q2,q2,q1
 ee.vmul.s16 q3,q3,q1
 ee.vst.128.ip q2,a2,16
 ee.vst.128.ip q3,a2,16
1:
 retw.n

// void noyau_seuil(int16_t *o, int n, const int16_t *v, int base, int force)
fonction noyau_seuil,48
 partout q7,a5
 partout q5,a6,2
 movi.n a8,32
 partout q6,a8,4
 movi.n a9,-1
 movi.n a10,0
 ssai 0
 ee.vld.128.ip q0,a4,16
 nop
 ee.vrelu.s16 q0,a9,a10
 nop
 ee.vsubs.s16.ld.incp q0,a4,q1,q7,q0
 ee.vmin.s16 q1,q1,q6
 ee.vrelu.s16 q1,a10,a10
 loopgtz a3,1f
 ee.vrelu.s16 q0,a9,a10
 ee.vmul.s16 q2,q1,q5
 ee.vsubs.s16.ld.incp q0,a4,q1,q7,q0
 ee.vmin.s16.st.incp q2,a2,q1,q1,q6
 ee.vrelu.s16 q1,a10,a10
1:
 retw.n

// void noyau_masque(int16_t *o, int n, const int16_t *a, const int16_t *b)
fonction noyau_masque,48
 movi.n a8,16
 partout q7,a8
 movi.n a8,32
 partout q6,a8,2
 movi a8,1023
 partout q5,a8,4
 movi.n a10,0
 ssai 0
 ee.vld.128.ip q0,a4,16
 ee.vld.128.ip q1,a5,16
 nop
 ee.vmin.s16 q2,q0,q1
 ee.vsubs.s16 q2,q7,q2
 ee.vmin.s16.ld.incp q1,a5,q2,q2,q6
 ee.vrelu.s16 q2,a10,a10
 ee.vld.128.ip q0,a4,16
 ee.vmul.s16 q3,q2,q5
 loopgtz a3,1f
 ee.vmin.s16 q2,q0,q1
 ee.vsubs.s16.st.incp q3,a2,q2,q7,q2
 ee.vmin.s16.ld.incp q1,a5,q2,q2,q6
 ee.vrelu.s16 q2,a10,a10
 ee.vld.128.ip q0,a4,16
 ee.vmul.s16 q3,q2,q5
1:
 retw.n

// void noyau_produit_colonnes(int16_t *o, int n, const int16_t *a, int sar)
fonction noyau_produit_colonnes
 ssr a5
 mov.n a8,a2
 loopgtz a3,1f
 ee.vld.128.ip q7,a4,16
 ee.vld.128.ip q0,a2,16
 ee.vld.128.ip q1,a2,16
 ee.vmul.s16.ld.incp q2,a2,q0,q0,q7
 ee.vmul.s16.ld.incp q3,a2,q1,q1,q7
 ee.vmul.s16.st.incp q0,a8,q2,q2,q7
 ee.vmul.s16.st.incp q1,a8,q3,q3,q7
 ee.vst.128.ip q2,a8,16
 ee.vst.128.ip q3,a8,16
1:
 retw.n

// void noyau_unies(int16_t *o, int n, const int16_t *v)
fonction noyau_unies
 ee.vldbc.16.ip q0,a4,2
 ee.vldbc.16.ip q1,a4,2
 ee.vldbc.16.ip q2,a4,2
 ee.vldbc.16.ip q3,a4,2
 loopgtz a3,1f
 ee.vst.128.ip q0,a2,16
 ee.vst.128.ip q1,a2,16
 ee.vst.128.ip q2,a2,16
 ee.vst.128.ip q3,a2,16
1:
 retw.n

// ---------------------------------------------------------------- RGB565, une ligne de n colonnes
// void noyau_emballer(uint16_t *d, const Pave *p, int n, const int16_t *t)
// Tout est en complément (noyaux.h) : chaque canal décalé à sa place, le reste mis à
// un ; un « et » réunit le rouge et le bleu, le « ou exclusif » avec le vert remet
// les trois à l'endroit. a13 : de la fin d'un pavé à celui de la colonne suivante.
.macro canaux
 ee.vsubs.s16.ld.incp q1,a3,q0,q4,q0
 ee.vrelu.s16 q0,a8,a9
 ee.vsubs.s16.ld.incp q2,a3,q1,q4,q1
 ee.vrelu.s16 q1,a10,a11
 ee.orq q0,q0,q7
 add.n a3,a3,a13
 ee.andq q1,q1,q0
 ee.vsubs.s16.ld.incp q0,a3,q2,q5,q2
 ee.vrelu.s16 q2,a10,a12
.endm
fonction noyau_emballer,48
 ee.vld.128.ip q4,a5,16
 ee.vld.128.ip q5,a5,16
 movi.n a8,31
 partout q6,a8
 movi a8,2047
 partout q7,a8,2
 movi.n a8,2
 movi.n a9,0
 movi.n a10,1
 movi.n a11,10
 movi.n a12,4
 movi a13,144
 ee.vld.128.ip q0,a3,16
 nop
 canaux
 nop
 ee.orq q2,q2,q6
 ee.xorq q3,q2,q1
 loopgtz a4,1f
 canaux
 ee.vst.128.ip q3,a2,16
 ee.orq q2,q2,q6
 ee.xorq q3,q2,q1
1:
 retw.n

// void noyau_deballer(Pave *p, const uint16_t *s, int n)
fonction noyau_deballer,48
 movi.n a8,31
 partout q6,a8
 slli a8,a8,10
 partout q7,a8,2
 movi a8,0x7e0
 partout q5,a8,4
 movi.n a8,32
 partout q3,a8,6
 slli a8,a8,6
 partout q4,a8,8
 movi.n a8,1
 partout q2,a8,10
 ssai 1
 loopgtz a4,1f
 ee.vld.128.ip q0,a3,16
 nop
 ee.vmul.s16 q1,q0,q2
 nop
 ee.andq q1,q1,q7
 ee.vst.128.ip q1,a2,16
 ee.andq q1,q0,q6
 ee.vmul.s16 q1,q1,q4
 ee.andq q0,q0,q5
 ee.vmul.s16.st.incp q1,a2,q0,q0,q3
 nop
 ee.vst.128.ip q0,a2,160
1:
 retw.n

// ---------------------------------------------------------------- l'envoi à l'écran, une ligne de n colonnes
// void noyau_expedier(uint16_t *p, int n, int16_t *e)
// Deux colonnes à la fois : les octets des pixels triés en pairs et impairs, puis mêlés dans
// l'autre sens ; ceux de l'empreinte tournés d'un cran.
fonction noyau_expedier,48
 movi a8,0x6d3
 slli a8,a8,4
 addi.n a8,a8,11
 partout q7,a8
 movi.n a8,1
 wur.sar_byte a8
 ssai 0
 mov.n a5,a2
 mov.n a6,a4
 srli a9,a3,1
 loopgtz a9,1f
 ee.vld.128.ip q2,a4,16
 ee.vld.128.ip q3,a4,16
 ee.vld.128.ip q0,a2,16
 ee.vmul.s16 q2,q2,q7
 ee.vmul.s16 q3,q3,q7
 ee.vld.128.ip q1,a2,16
 ee.src.q q2,q2,q2
 ee.src.q q3,q3,q3
 ee.xorq q2,q2,q0
 ee.xorq q3,q3,q1
 ee.vunzip.8 q0,q1
 ee.vzip.8 q1,q0
 ee.vst.128.ip q1,a5,16
 ee.vst.128.ip q0,a5,16
 ee.vst.128.ip q2,a6,16
 ee.vst.128.ip q3,a6,16
1:
 bbci a3,0,2f
 ee.vld.128.ip q2,a4,16
 ee.vld.128.ip q0,a2,16
 ee.vmul.s16 q2,q2,q7
 nop
 ee.src.q q2,q2,q2
 nop
 ee.xorq q2,q2,q0
 ee.vunzip.8 q0,q1
 ee.vzip.8 q1,q0
 ee.vst.128.ip q1,a5,16
 ee.vst.128.ip q2,a6,16
2:
 retw.n

// void noyau_reculer(uint16_t *d, const uint16_t *s, int n)
fonction noyau_reculer
 loopgtz a4,1f
 ee.vld.128.ip q0,a3,16
 ee.vst.128.ip q0,a2,16
1:
 retw.n
#endif
