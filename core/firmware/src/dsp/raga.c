/* SPDX-License-Identifier: GPL-3.0-only */
/* Raga theory (raga.h). The lakshana tables are original project data written from standard theory: scales, the
 * melakarta parents, and each note's characteristic ornament as commonly taught. */
#include "raga.h"
#include "fastmath.h"

/* anchors (SPEC Decision 5): just intonation */
#define C_SA 0
#define C_R1 90                           /* 256/243 */
#define C_R2 204                          /* 9/8 */
#define C_G2 294                          /* 32/27 */
#define C_G3 386                          /* 5/4 */
#define C_M1 498                          /* 4/3 */
#define C_M2 590                          /* 45/32 */
#define C_PA 702                          /* 3/2 */
#define C_D1 792                          /* 128/81 (Todi, Shubhapantuvarali) */
#define C_D1H 814                         /* 8/5 (Hindolam) */
#define C_D2 884                          /* 5/3 */
#define C_N2 996                          /* 16/9 */
#define C_N3 1088                         /* 15/8 */

#define B(i) (1u << (i))
static const raga_t RAGAS[RAGA_N] = {
    {"HAMSADHWANI", "JANYA OF 29", 5,
     {S_SA, S_R2, S_G3, S_PA, S_N3}, {C_SA, C_R2, C_G3, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3), B(2) | B(4),
     {"P, N, S R G", "G R S N, P,", "R G P N S'", "S' N P G R S", "G P N P G R", "N, S R G R S"},
     "S R G P N S'", "S' N P G R S"},
    {"MOHANAM", "JANYA OF 28", 5,
     {S_SA, S_R2, S_G3, S_PA, S_D2}, {C_SA, C_R2, C_G3, C_PA, C_D2},
     {GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_KL}, B(0) | B(2) | B(3) | B(4), B(2) | B(4),   /* Ri, Ga, Dha oscillated [S6] */
     /* phrases from notated songs and the Sangita Sampradaya Pradarsini: docs/RAGA_PHRASES.md */
     {"S R G P D S'", "D, S R G", "G P D S' D P G R S", "P D S' R' S' D P", "G R S D, S", "R G P G R S"},
     "S R G P D S'", "S' D P G R S"},
    {"REVATI", "JANYA OF 2", 5,
     {S_SA, S_R1, S_M1, S_PA, S_N2}, {C_SA, C_R1, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_PLAIN, GK_NU, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3), B(1) | B(4),
     {"S R M P N S'", "N, S R M R S", "M P N S' N P M R S", "R M P M R S", "P N S' R' S'", "N P M R S"},
     "S R M P N S'", "S' N P M R S"},
    {"HINDOLAM", "JANYA OF 20", 5,
     {S_SA, S_G2, S_M1, S_D1, S_N2}, {C_SA, C_G2, C_M1, C_D1H, C_N2},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_KU, GK_KU}, B(0) | B(1) | B(2) | B(3), B(2) | B(3),
     {"S G M D N S'", "N, S G M G S", "M D N D M G S", "G M D M G S", "D N S' G' S' N D M", "D, N, S G S"},
     "S G M D N S'", "S' N D M G S"},
    {"KHARAHARAPRIYA", "MELA 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU, GK_KU}, B(0) | B(1) | B(3) | B(4), B(2) | B(6),
     {"S R G M P D N S'", "R G M R G R S", "P D N D P M G R", "G M P D N D P", "N, S R G R S", "M G R G R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"KALYANI", "MELA 65", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_KU, GK_MV}, B(0) | B(2) | B(4) | B(5) | B(6), B(2) | B(6),
     /* a flat Ri, strongly oscillating Ga and Ni [S6]; Ni between Dha and Sa [S3] */
     {"N, R G M P", "S R G M P", "G M D N S'", "P M G R S", "D N R' S' N D P", "M D N D P M G R"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"SHUBHAPANTUVARALI", "MELA 45", 7,
     {S_SA, S_R1, S_G2, S_M2, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G2, C_M2, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(4) | B(5), B(3) | B(5),
     {"S R G M P", "G M D N S'", "D P M G R S", "N, S G R S", "M G R S N, D,", "P D N S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"TODI", "MELA 8", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_KU, GK_MV, GK_PLAIN, GK_PLAIN, GK_KU, GK_MV}, B(0) | B(2) | B(3) | B(5), B(2) | B(5),
     /* Ga and Ni never at rest on their own pitch [S3] */
     {"G M D N S'", "S N, D, S R G", "D N S' R' S' N D", "G R S N, D,", "D M G R S", "N D M G R"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"SRI", "JANYA OF 22", 6,              /* Ga only in R G R, the descent's turn (Wikipedia: Shree; karnatik.com) */
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(4), B(1) | B(5),
     {"S R M P N S'", "S' N P M R G R S", "P M R G R S", "R M P N P M R", "N, S R G R S", "P N S' R' S' N P"},
     "S R M P N S'", "S' N P M R G R S"},
    {"BEGADA", "JANYA OF 29", 7,           /* (its kaisiki Ni, an anya swara: raga_anya) */
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_KU, GK_KL}, B(0) | B(2) | B(4), B(2) | B(5),
     /* shaking Ga, Ma, Dha [S8]; Ni's resting gamaka like Ma's [S7] */
     {"S G R G M", "P D P S'", "S' N D P", "G M P D P M G R S", "M G R S", "D, P, S G R G M P"},
     "S G R G M P D P S'", "S' N D P M G R S"},
    {"ANANDABHAIRAVI", "JANYA OF 20", 7,   /* (its anya swaras G3, D1, N3: raga_anya; Ni never a resting note) */
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_NU, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(5),
     /* long kampita on Ga, Ma, Ni [S6] */
     {"S G R G M", "P D P S'", "S' N D P M G R S", "G M P M G R S", "P M G R S", "G R S N, D, P, S"},
     "S G R G M P D P S'", "S' N D P M G R S"},
    {"SHANKARABHARANAM", "MELA 29", 7,     /* N3 always moving (MOVING); Ga steady with nokku [SSP p.804] */
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_KL, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_MV}, B(0) | B(2) | B(4) | B(6), B(2) | B(3) | B(4) | B(6),
     {"N, S R G", "M P D P", "S' N D P D N S'", "S G R S N,", "M P D N", "G' R' S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"MAYAMALAVAGOWLA", "MELA 15", 7,      /* Ma held plain; Ga shaken with Ma; Ri, Dha with Sa, Pa [W, MEAS] */
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_KL, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(2) | B(4), B(2) | B(5),
     {"S R G M P", "D P M G M G R S", "S' N D P M G R S", "D P M P M G M G R S", "M G R G R S", "G M P D N S'"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"ABHOGI", "JANYA OF 22", 5,           /* janta varisai prayogas [C3] */
     {S_SA, S_R2, S_G2, S_M1, S_D2}, {C_SA, C_R2, C_G2, C_M1, C_D2},
     {GK_PLAIN, GK_KL, GK_KU, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3) | B(4), B(2) | B(3) | B(4),
     {"G R S D, S R G M", "M G R S", "S R G M D S'", "S' D M G R S", "R G M D", "D M G R S"},
     "S R G M D S'", "S' D M G R S"},
    {"MADHYAMAVATI", "JANYA OF 22", 5,     /* Ri, Ni dirgha kampita [C2] */
     {S_SA, S_R2, S_M1, S_PA, S_N2}, {C_SA, C_R2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL}, B(0) | B(1) | B(2) | B(3) | B(4), B(1) | B(2) | B(4),
     {"R M P N P M R", "S N, P,", "N, S R M P", "M R P M N P S' N R' S'", "S' N P M R S", "P M R S"},
     "S R M P N S'", "S' N P M R S"},
    {"SHANMUKHAPRIYA", "MELA 56", 7,       /* visesha phrases SSP (Chamara), Keshavamurthy */
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_KU, GK_KL, GK_KU, GK_PLAIN, GK_KL, GK_KL}, B(0) | B(1) | B(4) | B(6), B(1) | B(3) | B(5),
     {"S G R G M P", "M P D N D S'", "D P D S'", "P M G R S", "M P G R S", "P D N S' R' G' R' S' D"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"KEERAVANI", "MELA 21", 7,            /* Dha, Ni as Mayamalavagowla's [R3] */
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(1) | B(3) | B(4) | B(6), B(3) | B(6),
     {"P D N S' R' G' R' S'", "N R' N D P M", "G M P D P M G R", "R G M G R S N,", "D, N, R G R N, D, P,", "S R G M P D N S'"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"CHARUKESI", "MELA 26", 7,            /* lower half as Shankarabharanam, upper as Todi [R2]: Ni moving */
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_KL, GK_NU, GK_KU, GK_PLAIN, GK_KU, GK_MV}, B(0) | B(2) | B(4) | B(5), B(2) | B(5) | B(6),
     {"P D M P M G", "R G M G R S D,", "P, D, N, D, N, S", "N, S R S", "S R G R S D,", "G M P D N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"SAVERI", "JANYA OF 15", 7,           /* ascent omits Ga, Ni ("arohe ga ni varjitah"); N3 moving */
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_KU, GK_NU, GK_KU, GK_PLAIN, GK_KU, GK_MV}, B(0) | B(3) | B(4) | B(5), B(1) | B(5),
     {"S R M P D S'", "R M P D S'", "G R M P", "S' N D P M G R S", "N D M G R S", "S R M P"},
     "S R M P D S'", "S' N D P M G R S"},
    {"AMRITAVARSHINI", "JANYA OF 66", 5,
     {S_SA, S_G3, S_M2, S_PA, S_N3}, {C_SA, C_G3, C_M2, C_PA, C_N3},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_PLAIN, GK_NU}, B(0) | B(1) | B(3), B(2) | B(4),
     {"S G M P N S'", "G M P M G", "P N S' N P", "M P N P M G", "N, S G M P", "S' N P M G S"},
     "S G M P N S'", "S' N P M G S"},
    {"SAHANA", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(1) | B(3) | B(4), B(2) | B(3),
     {"M P M D N S'", "P M G M R G R S", "G M P M", "S' N D P M G", "G M P M D N", "M G M R G R S"},
     "S R G M P M D N S'", "S' N D P M G M R G R S"},
    {"SIVARANJANI", "JANYA OF 22", 5,
     {S_SA, S_R2, S_G2, S_PA, S_D2}, {C_SA, C_R2, C_G2, C_PA, C_D2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL}, B(0) | B(2) | B(3), B(2) | B(4),
     {"S' D P G R S", "R G P D S'", "G P D P G", "D, S R G R S", "P D S' R' S' D", "P G R G R S"},
     "S R G P D S'", "S' D P G R S"},
    {"HAMSANANDI", "JANYA OF 53", 6,
     {S_SA, S_R1, S_G3, S_M2, S_D2, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3), B(2) | B(3),
     {"G M D N S'", "N D M G R S", "S R G M G R", "M D N S' N D", "G M D M G", "N, S R G R S"},
     "S R G M D N S'", "S' N D M G R S"},
    {"REETHIGOWLA", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3), B(2) | B(6),
     {"S G R G M", "M N S' N D M G", "G M P M G", "S' N D M G M P M", "R G M N S' N D", "D M G M P M G R S"},
     "S G R G M N N S'", "S' N D M G M P M G R S"},
    {"VALAJI", "JANYA OF 16", 5,
     {S_SA, S_G3, S_PA, S_D2, S_N2}, {C_SA, C_G3, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(1) | B(2), B(1) | B(4),
     {"G P D N S'", "N D P G S", "S G P G S", "D N S' G' S' N", "P D N D P", "N, S G P D"},
     "S G P D N S'", "S' N D P G S"},
    {"DHANYASI", "JANYA OF 8", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(6),
     {"G M P N S' N D", "S' N D P M G R", "M G R S", "N, S G M P N S'", "P M G M P N S'", "D P M G R S G"},
     "S G M P N S'", "S' N D P M G R S"},
    {"KHAMAS", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S M G M P D", "M G M P D N S'", "S' N D P M G R S", "D P M G M P", "M G R S M G", "N, S M G M P"},
     "S M G M P D N S'", "S' N D P M G R S"},
    {"VASANTHA", "JANYA OF 17", 6,
     {S_SA, S_R1, S_G3, S_M1, S_D2, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3), B(2) | B(4),
     {"S M G M", "D N S' N D M G", "M G M D N S' N", "S' N D M G R S", "D M G M D N S'", "G R S M G M D"},
     "S M G M D N S'", "S' N D M G R S"},
    {"MALAYAMARUTHAM", "JANYA OF 16", 6,
     {S_SA, S_R1, S_G3, S_PA, S_D2, S_N2}, {C_SA, C_R1, C_G3, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(1) | B(2) | B(3), B(1) | B(4),
     {"S R G P D", "G P D N S'", "N D P G R S", "D, N, S R G", "P G R G P", "D N S' N D"},
     "S R G P D N S'", "S' N D P G R S"},
    {"ABHERI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(6),
     {"S G M P N S'", "S' N D P M G R S", "N, S G M P N S'", "M P N S' N D P M", "P M G M P N S'", "N D P M G R S"},
     "S G M P N S'", "S' N D P M G R S"},
    {"NALINAKANTHI", "JANYA OF 27", 6,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_NU, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4), B(2) | B(1),
     {"S G R M P N S'", "R M P N S' N P", "P N S' N P M G R", "P M G R S G R", "S' N P M G R S", "G R M P M G R S"},
     "S G R M P N S'", "S' N P M G R S"},
    {"KALYANAVASANTHAM", "JANYA OF 21", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3), B(2) | B(6),
     {"S G M D N S'", "S' N D P M G R", "M D N S' N D P M", "P M G R S G M", "N, S G M D N S'", "D P M G R S G"},
     "S G M D N S'", "S' N D P M G R S"},
    {"RANJANI", "JANYA OF 59", 6,
     {S_SA, S_R2, S_G2, S_M2, S_D2, S_N3}, {C_SA, C_R2, C_G2, C_M2, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(4),
     {"S R G M D S'", "S' N D M G S R G S", "G S R G M D S'", "D M G S", "G M D S' N D M G", "R G M G S R G S"},
     "S R G M D S'", "S' N D M G S R G S"},
    {"KUNTALAVARALI", "JANYA OF 28", 5,
     {S_SA, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(1) | B(2), B(1) | B(3),
     {"S M P D N D S'", "S' N D P M S M P", "P D N D S'", "D P M S", "S' N D P D N D S'", "P M P D N D S'"},
     "S M P D N D S'", "S' N D P M S"},
    {"BOWLI", "JANYA OF 15", 6,
     {S_SA, S_R1, S_G3, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3), B(1) | B(2),
     {"S R G P D S'", "S' N D P G R S", "R G P G", "P D S' N D P G", "D P G R S R G", "G R G P D S' N"},
     "S R G P D S'", "S' N D P G R S"},
    {"KANADA", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S R P G M", "P G M D N S' N P", "S' N P M G", "G M R S R P G", "M D N S' N P M", "P M G M R S R"},
     "S R P G M D N S'", "S' N P M G M R S"},
    {"ANDOLIKA", "JANYA OF 22", 6,
     {S_SA, S_R2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(1) | B(2), B(1) | B(5),
     {"S R M P N S'", "S' N D M R S R", "R M P N S' N D M", "N D M R S R M P", "M R S R M P N", "N, S R M P N S'"},
     "S R M P N S'", "S' N D M R S"},
    {"MADHUVANTI", "JANYA OF 59", 7,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S G M P N S'", "S' N D P M G R", "P M G M P N S'", "M P N S' N D P M", "N, S G M P N S'", "D P M G R S G"},
     "S G M P N S'", "S' N D P M G R S"},
    {"BAGESHRI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(2) | B(3), B(3) | B(5),
     {"S G M D N S'", "S' N D M P G M", "G M R S G M D", "D M P G M R S", "N, S G M D N S'", "S' N D M R S"},
     "S G M D N S'", "S' N D M P G M R S"},
    {"ARABHI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(4), B(1) | B(5),
     {"S R M P D S'", "D P M G R S", "S R M P D P", "M G R S R M", "P D P M G R", "R S R M G R"},
     "S R M P D S'", "S' N D P M G R S"},
    {"ATANA", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KL}, B(0) | B(1) | B(4), B(1) | B(6),
     {"S R M P N S'", "S' N S' D P M", "R' S' N P", "M P D N P", "P M G M R S", "N, S R M P D"},
     "S R M P N S'", "S' N S' D P M R G R S"},
    {"BAHUDARI", "JANYA OF 28", 6,
     {S_SA, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3), B(1) | B(5),
     {"S G M P D N", "S' N P M G S", "M G M P D N", "P D N S' N P", "N P M G S G", "P D N P M P"},
     "S G M P D N S'", "S' N P M G S"},
    {"BHOOPALAM", "JANYA OF 8", 5,
     {S_SA, S_R1, S_G2, S_PA, S_D1}, {C_SA, C_R1, C_G2, C_PA, C_D1},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN}, B(0) | B(2) | B(3), B(1) | B(2),
     {"S R G P D S'", "G D P G R S", "R G P D P S'", "R P D S' D P", "G R G P D S'", "G R S R G P"},
     "S R G P D S'", "S' D P G R S"},
    {"BILAHARI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4) | B(5), B(2) | B(5),
     {"S R G P D S'", "S' N D P M G R S", "G P D P M G", "P D S' N D P", "D P M G R S", "G R G P D P"},
     "S R G P D S'", "S' N D P M G R S"},
    {"CHAKRAVAKAM", "MELA 16", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3) | B(4), B(1) | B(6),
     {"R N, S R G M", "R G M G R S", "P D N D P M", "G M D P M G", "N D P M G S", "R S R G M P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"CHANDRAKAUNS", "JANYA OF 21", 5,
     {S_SA, S_G2, S_M1, S_D1, S_N3}, {C_SA, C_G2, C_M1, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2), B(1) | B(4),
     {"S G M D N S'", "S' N D M G S", "G M D M G S", "M D N S' N D", "N S' D M S G", "G S G M D M"},
     "S G M D N S'", "S' N D M G S"},
    {"DARBAR", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(4), B(1) | B(2),
     {"S R M P D N", "P M R G R S", "S' N S' D P M", "R M P D N S'", "D P M R G R", "G R M R S R"},
     "S R M P D N S'", "S' N S' D P M R G G R S"},
    {"DARBARIKANADA", "JANYA OF 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(5),
     {"R G M P D", "S' D N P M P", "N P G M R S", "G M R S R G", "D N P M P G", "G M P M R S"},
     "S R G M P D N S'", "S' D N P M P G M R S"},
    {"DEVAMANOHARI", "JANYA OF 22", 6,
     {S_SA, S_R2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(2), B(1) | B(5),
     {"S R M P D N", "S' N D N P M", "D N P M R S", "R M P D N S'", "N P M R S R", "R M P M R S"},
     "S R M P D N S'", "S' N D N P M R S"},
    {"DHARMAVATI", "MELA 59", 7,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"R G M P D N", "G M D P M G", "N D P M P G", "G R S R G M", "G P M G M P", "M G R G P G"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"GAMBHEERANATTAI", "JANYA OF 36", 5,
     {S_SA, S_G3, S_M1, S_PA, S_N3}, {C_SA, C_G3, C_M1, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1), B(1) | B(4),
     {"S G M P N S'", "S' N P M G S", "G M P M G S", "P N S' N P G", "G S G M P S'", "N P M G S G"},
     "S G M P N S'", "S' N P M G S"},
    {"GOWLA", "JANYA OF 15", 6,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_N3},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_KU, GK_PLAIN, GK_NU}, B(0) | B(3) | B(4), B(1) | B(3),
     {"S R M P N S'", "P M G M R G", "S' N P M G M", "G M R G M R S", "R M P M G M", "M G M R M P"},
     "S R M P N S'", "S' N P M G M R G M R S"},
    {"GOURIMANOHARI", "MELA 23", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(6),
     {"S R G M P D", "G M D P M G", "N D P M G S", "R G R S N, S", "P D N S' N D", "G M G R G M"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"HAMSANADAM", "JANYA OF 60", 5,
     {S_SA, S_R2, S_M2, S_PA, S_N3}, {C_SA, C_R2, C_M2, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3), B(2) | B(4),
     {"S R M P N S'", "S' N P M R S", "R M P M R S", "M P N S' N M", "N P M R M P", "N, S R M P S'"},
     "S R M P N S'", "S' N P M R S"},
    {"HARIKAMBHOJI", "MELA 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(6),
     {"S R G M P D", "G R G M P G", "N D P M P G", "M G R S N, S", "P D N D P M", "R G M G R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"HEMAVATI", "MELA 58", 7,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(5),
     {"R G M P D N", "D P M G M P", "G R S N, S R", "G M D P M G", "P D N S' N D", "N D P G R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"JAGANMOHINI", "JANYA OF 15", 6,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_N3},
     {GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4), B(2) | B(1),
     {"S G M P N S'", "S' N P M G R", "M P N P M G", "N P M G R S", "S N, S G M P", "R S G M P N"},
     "S G M P N S'", "S' N P M G R S"},
    {"JANARANJANI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(4), B(5) | B(4),
     {"M P D P N S'", "S' D P M R S", "R G M P D P", "P D P M R G", "P D P M R S", "S R G M R S"},
     "S R G M P D P N S'", "S' D P M R S"},
    {"JAYANTHASRI", "JANYA OF 20", 6,
     {S_SA, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(1) | B(2), B(4) | B(2),
     {"S G M D N S'", "S' N D M P M", "D M P M G S", "G M D M P M", "M G M D N S'", "M D M P M G"},
     "S G M D N S'", "S' N D M P M G S"},
    {"KADANAKUTHUHALAM", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(4), B(5) | B(2),
     {"S R M D N G P", "D N G P S'", "S' N D P M G R S", "R M D N G P S'", "M D N G P S' N D", "D P M G R S"},
     "S R M D N G P S'", "S' N D P M G R S"},
    {"KAMALAMANOHARI", "JANYA OF 27", 6,
     {S_SA, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(1) | B(2) | B(3), B(1) | B(4),
     {"S G M P N S'", "S' N D P M G S", "P N S' N D P", "P M G S G M", "D P M G S G", "G M P M G S"},
     "S G M P N S'", "S' N D P M G S"},
    {"KAMBHOJI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(4) | B(5), B(2) | B(5),
     {"S R G M P D S'", "S' N D P M G R S", "R G M P D P", "D P M G R S", "P D S' N D P", "G R S R G M"},
     "S R G M P D S'", "S' N D P M G R S"},
    {"KANNADA", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S G M P M D N", "S' D P M G M", "M G M D P M", "M P M R S G", "D P M G M R", "G M D P M G M"},
     "S G M P M D N S'", "S' D P M G M R S"},
    {"KANNADAGOWLA", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3) | B(4), B(2) | B(6),
     {"S R G M P N S'", "S' N D P M G S", "G M P N S' N D", "P M G S R G", "S' N D P M P", "R G M P M G"},
     "S R G M P N S'", "S' N D P M G S"},
    {"KARNARANJANI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4), B(2) | B(4),
     {"R G M G P D S'", "S' N D P M G R S", "G M G P D P", "G M G R G P", "G P M G R G", "G P D P M G"},
     "S R G M G P D S'", "S' N D P M G R S"},
    {"KEDARAGOWLA", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3) | B(4), B(1) | B(6),
     {"S R M P N S'", "S' N D P M G R S", "M P N S' N D", "N D P M G R", "R M G R S R", "R M P M G R"},
     "S R M P N S'", "S' N D P M G R S"},
    {"KEDARAM", "JANYA OF 29", 6,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(3) | B(2),
     {"S M G M P N S'", "S' N P M G R S", "M G M P N S'", "N P M G R S", "G R S M P M", "G M P N P M"},
     "S M G M P N S'", "S' N P M G R S"},
    {"LALITHA", "JANYA OF 15", 6,
     {S_SA, S_R1, S_G3, S_M1, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3), B(2) | B(3),
     {"S R G M D N", "G M D M G S", "N D M G R S", "M D N S' N D", "R G M G R G", "G D G M R M"},
     "S R G M D N S'", "S' N D M G R S"},
    {"LATANGI", "MELA 63", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D1, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KL, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(3) | B(4), B(3) | B(5),
     {"S R G M P D", "D M P D N S'", "D N D P M P", "M G M D P M", "R G R S N, S", "M G R G M P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"MAAND", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4), B(2) | B(6),
     {"S G M D N S'", "S' N D P M G R S", "G M D N D P", "D P M G R S", "N, S G M D P", "N D P M G R"},
     "S G M D N S'", "S' N D P M G R S"},
    {"MALAHARI", "JANYA OF 15", 6,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3) | B(4), B(1) | B(5),
     {"S R M P D S'", "S' D P M G R S", "R M P D P M", "D P M G R S", "M P M G R S", "M G R S R M"},
     "S R M P D S'", "S' D P M G R S"},
    {"MANDARI", "JANYA OF 51", 6,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_KL, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4), B(2) | B(3),
     {"S R G M P N", "M P N S' N P", "G P M G R S", "G S G M P S'", "G M N M P S'", "M G P G R S"},
     "S R G M P N S'", "S' N P M G R S"},
    {"MANIRANGU", "JANYA OF 22", 6,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3) | B(4), B(1) | B(5),
     {"S R M P N S'", "S' N P M G R S", "R M P M G R", "N P M G R S", "M G R S R M", "R M P N S' N"},
     "S R M P N S'", "S' N P M G R S"},
    {"MOHANAKALYANI", "JANYA OF 65", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(4) | B(5), B(2) | B(3),
     {"S R G P D S'", "S' N D P M G R S", "G P D S' N D", "D P M G R S", "P D S' N D P", "G R S R G P"},
     "S R G P D S'", "S' N D P M G R S"},
    {"NAGASWARALI", "JANYA OF 28", 5,
     {S_SA, S_G3, S_M1, S_PA, S_D2}, {C_SA, C_G3, C_M1, C_PA, C_D2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1) | B(3), B(1) | B(4),
     {"S G M P D S'", "S' D P M G S", "G M P D P S'", "D P M G S G", "D M G P G S", "D P M P G S"},
     "S G M P D S'", "S' D P M G S"},
    {"NATABHAIRAVI", "MELA 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(5),
     {"S R G M P D", "M G R S N, S", "G P D N P M", "G R S R M P", "D M G R G S", "G R M D M P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"NATTAIKURINJI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3), B(3) | B(6),
     /* phrases from notated songs and the Sangita Sampradaya Pradarsini: docs/RAGA_PHRASES.md */
     {"S R G M G M", "N D N P D N S'", "N, S R G M G", "R G M N D N S'", "S' N D M G S", "G M P G R S"},
     "S R G M N D N P D N S'", "S' N D M G M P G R S"},
    {"NAVARASAKANADA", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_KU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3), B(2) | B(3),
     {"S G M P S'", "S' N D M G R S", "M G R S G M", "M P S' N D M", "N D M G R S", "S G M P S' N"},
     "S G M P S'", "S' N D M G R S"},
    {"PANTUVARALI", "MELA 51", 7,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(1) | B(3),
     {"S R G M P D", "R G M G R S", "N D P M P G", "M P G R G S", "M R M P G S", "R M G S R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"POORNACHANDRIKA", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(3) | B(4), B(1) | B(3),
     {"G M P D P S'", "S' N P M R G", "P M R G M R", "M P D P M R", "R G M P D P", "R S R G M P"},
     "S R G M P D P S'", "S' N P M R G M R S"},
    {"POORVIKALYANI", "JANYA OF 53", 7,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KL, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3) | B(4), B(3) | B(5),
     {"G M P D P S'", "S' N D P M G R S", "P D P M G R", "R S R G M P", "M P D P M G", "D P M G R G"},
     "S R G M P D P S'", "S' N D P M G R S"},
    {"RATHIPATHIPRIYA", "JANYA OF 22", 5,
     {S_SA, S_R2, S_G2, S_PA, S_N2}, {C_SA, C_R2, C_G2, C_PA, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3), B(2) | B(3),
     {"S R G P N S'", "S' N P G R S", "G R G P G S", "P R P G S G", "G S G R P S'", "P N P R S G"},
     "S R G P N S'", "S' N P G R S"},
    {"REVAGUPTI", "JANYA OF 15", 5,
     {S_SA, S_R1, S_G3, S_PA, S_D1}, {C_SA, C_R1, C_G3, C_PA, C_D1},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN}, B(0) | B(2) | B(3), B(1) | B(2),
     {"S R G P D S'", "S' D P G R S", "R G R P R S", "R G D G P S'", "R G D G R S", "R S R G D G"},
     "S R G P D S'", "S' D P G R S"},
    {"SAMA", "JANYA OF 28", 6,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3) | B(4), B(1) | B(3),
     {"S R M P D S'", "S' D P M G R S", "R M P D P M", "D P M G R S", "M P M G R S", "M G R S R M"},
     "S R M P D S'", "S' D P M G R S"},
    {"SARAMATI", "JANYA OF 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(3), B(2) | B(5),
     {"S R G M P D N", "S' N D M G S", "D M G S R G", "D N D M G M", "G M P D M G", "G M G S R G"},
     "S R G M P D N S'", "S' N D M G S"},
    {"SARASANGI", "MELA 27", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_KU, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(5),
     {"S R G M P D", "G M D P M G", "D N D P M G", "R G M P N S'", "P D N S' N D", "M G R S N, S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"SARASWATHI", "JANYA OF 64", 6,
     {S_SA, S_R2, S_M2, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_M2, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_NU}, B(0) | B(2) | B(3), B(2) | B(4),
     {"S R M P D S'", "S' N D P M R S", "M R M P D P", "N D P M R S", "R M P M R S", "M R S R M P M"},
     "S R M P D S'", "S' N D P M R S"},
    {"SIMHENDRAMADHYAMAM", "MELA 57", 7,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D1, S_N3}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S R G M P D", "G R G M G S", "G R G M P G", "M P M R S G", "G P G R M G", "G R S R M P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"SRIRANJANI", "JANYA OF 22", 6,
     {S_SA, S_R2, S_G2, S_M1, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3), B(2) | B(5),
     {"S R G M D N", "M D N S' N D", "N D M G R S", "G M G R S G", "N D N M G S", "G R M N M G"},
     "S R G M D N S'", "S' N D M G R S"},
    {"SUDDHADHANYASI", "JANYA OF 22", 5,
     {S_SA, S_G2, S_M1, S_PA, S_N2}, {C_SA, C_G2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2), B(1) | B(4),
     {"S G M P N S'", "S' N P M G S", "G M P M G S", "P N S' N P G", "N, S G M P S'", "N P M G S G"},
     "S G M P N S'", "S' N P M G S"},
    {"SUDDHASAVERI", "JANYA OF 29", 5,
     {S_SA, S_R2, S_M1, S_PA, S_D2}, {C_SA, C_R2, C_M1, C_PA, C_D2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1) | B(2) | B(3), B(1) | B(4),
     {"S R M P D S'", "S' D P M R S", "R M P M R S", "D P R P M S", "D M S M P R", "D P D M R S"},
     "S R M P D S'", "S' D P M R S"},
    {"SUMANESARANJANI", "JANYA OF 56", 5,
     {S_SA, S_G2, S_M2, S_PA, S_N2}, {C_SA, C_G2, C_M2, C_PA, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2) | B(3), B(1) | B(2),
     {"S G M P N S'", "S' N P M G S", "G M P M G S", "M P N P M S", "G P G S M S", "M P N P G S"},
     "S G M P N S'", "S' N P M G S"},
    {"SUNADAVINODINI", "JANYA OF 65", 5,
     {S_SA, S_G3, S_M2, S_D2, S_N3}, {C_SA, C_G3, C_M2, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2), B(1) | B(2),
     {"S G M D N S'", "S' N D M G S", "G M D M G S", "G D M G S G", "M D N S' N M", "M N M S G S"},
     "S G M D N S'", "S' N D M G S"},
    {"SURUTTI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(3) | B(4), B(1) | B(6),
     {"M P N D N S'", "S' N D P M G P", "G P M R S R", "R M P N D P", "N D N S' N D", "D P M G P M"},
     "S R M P N D N S'", "S' N D P M G P M R S"},
    {"SURYA", "JANYA OF 14", 5,
     {S_SA, S_G3, S_M1, S_D1, S_N2}, {C_SA, C_G3, C_M1, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2), B(1) | B(3),
     {"S G M D N S'", "S' N D M G S", "G M D M G S", "M D N S' N M", "G D M G S G", "N, S G M D S'"},
     "S G M D N S'", "S' N D M G S"},
    {"VACHASPATI", "MELA 64", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(3) | B(4), B(3) | B(6),
     {"S R G M P D", "M P N D P G", "N P G M G S", "N P M D M G", "N D N P M G", "N P N D M G"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"VARALI", "JANYA OF 39", 7,
     {S_SA, S_R1, S_R2, S_M2, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_R2, C_M2, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(2) | B(3) | B(4), B(2) | B(3),
     {"S G R G M P D", "S' N D P M G R S", "G R G M P M", "P D N S' N D", "R G M P M G", "M P M G R S"},
     "S G R G M P D N S'", "S' N D P M G R S"},
    {"VARAMU", "JANYA OF 22", 5,
     {S_SA, S_G2, S_M1, S_D2, S_N2}, {C_SA, C_G2, C_M1, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_PLAIN, GK_PLAIN, GK_NU}, B(0) | B(1) | B(2), B(1) | B(3),
     {"S G M D N S'", "S' N D M G S", "G M D M G S", "G D M G S G", "M D N S' N M", "N, S G M D S'"},
     "S G M D N S'", "S' N D M G S"},
    {"VASANTHI", "JANYA OF 27", 5,
     {S_SA, S_R2, S_G3, S_PA, S_D1}, {C_SA, C_R2, C_G3, C_PA, C_D1},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN}, B(0) | B(2) | B(3), B(2) | B(4),
     {"S R G P D S'", "S' D P G R S", "G P D S' D G", "R G P G R S", "D G R G P S'", "D P R G S G"},
     "S R G P D S'", "S' D P G R S"},
    {"VIJAYANAGARI", "JANYA OF 59", 6,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D2}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN}, B(0) | B(2) | B(3) | B(4), B(3) | B(2),
     {"S R G M P D S'", "S' D P M G R S", "G M P D P S'", "R G M G R S", "D P M G R S", "M G R S R G"},
     "S R G M P D S'", "S' D P M G R S"},
    /* Expansion 101 to 150. Stable ids are also used by the direction rules. */
    {"BHAIRAVI", "JANYA OF 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R G M P D N S'", "S' N D P M G R S", "G R S R G", "P M G R S", "G M P D N S'", "S' N D P M P"},
     "S R G M P d N S'", "S' N D P M G R S"},
    {"NATTAI", "JANYA OF 36", 7,
     {S_SA, S_G2, S_G3, S_M1, S_PA, S_N2, S_N3}, {C_SA, C_G2, C_G3, C_M1, C_PA, C_N2, C_N3},
     {GK_PLAIN, GK_KU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(3),
     {"S R G M P D N S'", "S' N P M R S", "R G M R S", "G M P M R S", "S R G M P", "S' N P M R"},
     "S R G M P D N S'", "S' N P M R S"},
    {"MUKHARI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     {"S R M P N D S'", "S' N D P M G R S", "R M P N D S'", "N D P M G R S", "R M P M P", "P N D P M"},
     "S R M P N D S'", "S' N D P M G R S"},
    {"DEVAGANDHARI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(2), B(2) | B(5),
     {"S R M P D S'", "S' N D N D P M G R S", "R M P D P", "M G R S R M", "S' N D N D P", "P M G R S"},
     "S R M P D S'", "S' N D N D P M G R S"},
    {"YADUKULAKAMBHOJI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(5),
     {"S R M P D S'", "S' N D P M G R S", "S R M P M G R", "R M P D S'", "S' N D P M P", "D P M G R S"},
     "S R M P D S'", "S' N D P M G R S"},
    {"HUSENI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     {"S R G M P N D N S'", "S' N D P M G R S", "G M P N D N S'", "N D P M G R", "G R S R G", "P N D N D P"},
     "S R G M P N D N S'", "S' N D P M G R S"},
    {"NAYAKI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1), B(1) | B(6),
     {"S R M P D N D P S'", "S' N D P M R G R S", "R M P D N D P", "M R G R S", "P D N D P S'", "P M R G R M"},
     "S R M P D N D P S'", "S' N D P M R G R S"},
    {"AHIRI", "AHIRI STUDY", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     {"S R S G M P D N S'", "S' N D P M G R S", "S R S G M", "P M G R S", "G M P M G", "R S G M"},
     "S R S G M P D N S'", "S' N D P M G R S"},
    {"PUNNAGAVARALI", "NISHADANTYA", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(2),
     {"N, S R G M P D N", "N D P M G R S N,", "S R G R S", "M G R S N,", "N, S R G M", "P D N D P M"},
     "N, S R G M P D N", "N D P M G R S N,"},
    {"KAPI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     {"S R M P N S'", "S' N D N P M G R S", "R M P N S'", "S' N D N P M G R", "P M G R S R M", "N D N P M"},
     "S R M P N S'", "S' N D N P M G R S"},
    {"SINDHUBHAIRAVI", "JANYA OF 10", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(1),
     {"S R G M G P D N S'", "S' N D P M G R S", "R G M G P", "P M G R S", "G M G P D", "P M G R G M"},
     "S R G M G P D N S'", "S' N D P M G R S"},
    {"YAMUNA KALYANI", "JANYA OF 65", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R G P M P D S'", "S R G P D S'", "S' N D P M G R S", "R G P M G R S", "G M G R S", "S R G R S N, D,"},
     "S R G P M P D S'", "S' N D P M G M G R S"},
    {"DWIJAVANTI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(1),
     /* phrases from notated songs and the Sangita Sampradaya Pradarsini: docs/RAGA_PHRASES.md */
     {"R G M P", "R G R S N, D,", "R M G R G R S", "D P M G M R", "N, D, P, R", "R G R S"},
     "S R G M P D S'", "S' N D P M G M R G R S"},
    {"BEHAG", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     /* the descent turns back on Ga, M G M G; phrases from "Oruthi Maganai" (Thiruppavai 25), shivkumar.org */
     {"G M P N D N S'", "S' N D P M G M G R S", "N, S G M P", "N D P M G M", "P M G M G", "M G R S"},
     "S G M P N D N S'", "S' N D P M G M G R S"},
    {"BRINDAVANA SARANGA", "JANYA OF 22", 6,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1), B(1) | B(5),
     {"S R M P N S'", "S' N P M R G R S", "R M P N S'", "S' N P M R G R", "M R G R M", "P M R G R"},
     "S R M P n S'", "S' N P M R G R S"},
    {"SARANGA", "JANYA OF 65", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R G M P D N S'", "S' N D P M R G M R S", "R G M P D N", "P M R G M R S", "G M R S R G", "S' N D P M R"},
     "S R G M P D N S'", "S' N D P M R G M R S"},
    {"SOWRASHTRAM", "JANYA OF 17", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(5),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"R S N, D, N, S", "M G R G M P M", "D P M G R S", "N D P M G R", "P M G R G M P", "S' N D N D P M G R S"},
     "S R G M P M D N S'", "S' N D N D P M G R S"},
    {"HAMIR KALYANI", "JANYA OF 65", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3), B(3) | B(4),
     /* phrases from notated songs and the Sangita Sampradaya Pradarsini: docs/RAGA_PHRASES.md */
     {"P M P D N", "D N S' N D P", "S' N D N D P", "D P M G P M", "P M D P", "S' N D P M M G P M R S"},
     "S P M P D N S'", "S' N D P M M G P M R S"},
    {"DESH", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1), B(1) | B(6),
     {"S R M P N S'", "S' N D P M G R S", "M P N S'", "P M G R S", "S R M P", "S' N D P"},
     "S R M P n S'", "S' N D P M G R S"},
    {"TILANG", "JANYA OF 28", 5,
     {S_SA, S_G3, S_M1, S_PA, S_N2}, {C_SA, C_G3, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1), B(1) | B(4),
     {"S G M P N S'", "S' N P M G S", "M P N S'", "N P M G S", "S G M P", "S' N P M"},
     "S G M P N S'", "S' N P M G S"},
    {"BINDUMALINI", "JANYA OF 16", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(1),
     {"S G R G M P N S'", "S' N S' D P G R S", "M P N S'", "D P G R S", "S G R G", "S' N S' D"},
     "S G R G M P N S'", "S' N S' D P G R S"},
    {"GARUDADHWANI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(2), B(2) | B(5),
     {"S R G M P D N S'", "S' D P G R S", "P D N S'", "D P G R S", "S R G M", "S' D P G"},
     "S R G M P D N S'", "S' D P G R S"},
    {"NARAYANI", "JANYA OF 28", 6,
     {S_SA, S_R2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(2),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M P D S'", "P D S' R'", "S N, D, S", "D P D S'", "N D P M", "S' N D P M R S"},
     "S R M P D S'", "S' N D P M R S"},
    {"MALAVI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R G M P M D N S'", "S' N D P M G M R S", "M D N S'", "M G M R S", "S R G M", "S' N D P"},
     "S R G M P M D N S'", "S' N D P M G M R S"},
    {"CHANDRAJYOTI", "JANYA OF 41", 6,
     {S_SA, S_R1, S_R2, S_M2, S_PA, S_D2}, {C_SA, C_R1, C_R2, C_M2, C_PA, C_D2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(1),
     {"S R G M P D S'", "S' D P M G R S", "M P D S'", "P M G R S", "S R G M", "S' D P M"},
     "S R G M P D S'", "S' D P M G R S"},
    {"KUMUDAKRIYA", "JANYA OF 51", 6,
     {S_SA, S_R1, S_G3, S_M2, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(4),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"R G M G M D", "G M D M G R", "N D M G M", "D M G M G R", "G R S N, D, S", "S' N D M G R S"},
     "S R G M D S'", "S' N D M G R S"},
    {"SALAGABHAIRAVI", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3), B(3) | B(2),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M P D S'", "S R S N, D, P,", "P D P M G R", "P M G R S R", "N D P D P M", "N D P M G R S"},
     "S R M P D S'", "S' N D P M G R S"},
    {"VASANTABHAIRAVI", "JANYA OF 14", 6,
     {S_SA, S_R1, S_G3, S_M1, S_D1, S_N2}, {C_SA, C_R1, C_G3, C_M1, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(2), B(2) | B(4),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"M G R S N, D, N, S", "M G R S R G M", "R S R G M D M G", "N D N D M G M", "N D N S' N D", "S' N D M G R S"},
     "S R G M D N S'", "S' N D M G R S"},
    {"SUDDHA SIMANTINI", "JANYA OF 8", 6,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D1}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D1},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL}, B(0) | B(2), B(2) | B(5),
     {"S R G M P D S'", "S' D P M G R S", "M P D S'", "P M G R S", "S R G M", "S' D P M"},
     "S R G M P D S'", "S' D P M G R S"},
    {"SUDDHA BANGALA", "JANYA OF 22", 6,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(2),
     {"S R M P D S'", "S' D P M R G R S", "M P D S'", "M R G R S", "S R M P", "S' D P M"},
     "S R M P D S'", "S' D P M R G R S"},
    {"POORNASHADJAM", "JANYA OF 20", 6,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R G M N S'", "S' N P M G R S", "G M N S'", "P M G R S", "S R G M", "S' N P M"},
     "S R G M N S'", "S' N P M G R S"},
    {"AMRITAVAHINI", "JANYA OF 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(5),
     {"S R M P D N S'", "S' N D M G R S", "P D N S'", "D M G R S", "S R M P", "S' N D M"},
     "S R M P D N S'", "S' N D M G R S"},
    {"BALAHAMSA", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(3),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S N, D, P, D, S R", "R M P D P M", "P D S' R' M' G'", "S' N D P M R M G S", "M P D P M R", "N D P D S'"},
     "S R M P D S'", "S' N D P M R M G S"},
    {"NAGAGANDHARI", "JANYA OF 20", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3), B(3) | B(2),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M G R S", "S N, D, P, D, N, S", "N S' R' S' N D P", "N S' N D P M", "N D P M G R S", "N S' R' M' G' R' S'"},
     "S R M G M P D N S'", "S' N D P M G R S"},
    {"GOWLIPANTU", "JANYA OF 15", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(5),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"P M G R M P N S'", "P N S' R' S'", "S' N D P M P", "G R S N, D, P,", "N D P M G R S", "P M G R S R"},
     "S R M P N S'", "S' N D P M D M G R S"},
    {"GUNDAKRIYA", "JANYA OF 15", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3), B(3) | B(4),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M P N S'", "S R M G R S", "P M G R S R M", "D P M P M G R S", "P N S' R' S' N P D", "G R S N, P, N, S R"},
     "S R M P N S'", "S' N P D P M G R S"},
    {"KOKILADHWANI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_PLAIN, GK_PLAIN, GK_KL, GK_KU}, B(0) | B(5), B(5) | B(6),
     {"S R G M D N D S'", "S' N D P M G R S", "D N D S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M D N D S'", "S' N D P M G R S"},
    {"KOKILAVARALI", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(2), B(2) | B(3),
     {"S R M P D S'", "S' N D M P M G R G S", "M P D S'", "M G R G S", "S R M P", "S' N D M"},
     "S R M P D S'", "S' N D M P M G R G S"},
    {"HAMSABHRAMARI", "JANYA OF 58", 7,
     {S_SA, S_R2, S_G2, S_M2, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M2, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3), B(3) | B(2),
     {"S R G M P D S'", "S' N D P M G R S", "M P D S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D S'", "S' N D P M G R S"},
    {"MEGHARANJANI", "JANYA OF 15", 5,
     {S_SA, S_R1, S_G3, S_M1, S_N3}, {C_SA, C_R1, C_G3, C_M1, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_KU}, B(0) | B(3), B(3) | B(4),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M G M N S'", "S R M G S R S", "N M G M N S' R'", "S' N M G M N S'", "M G M N S' R' S'", "S' N M G R S"},
     "S R G M N S'", "S' N M G R S"},
    {"RAMAPRIYA", "MELA 52", 7,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_D2, S_N2}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(3),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R G M P M P D", "P M G R S R S", "G R G R S N,", "G R G M P D", "S' N D P M G R S", "S R G M P D N S'"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"GAMANASHRAMA", "MELA 53", 7,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_D2, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(3), B(3) | B(6),
     {"S R G M P D N S'", "S' N D P M G R S", "P D N S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"VAKULABHARANAM", "MELA 14", 7,
     {S_SA, S_R1, S_G3, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G3, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(2), B(2) | B(5),
     {"S R G M P D N S'", "S' N D P M G R S", "P D N S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"NATAKAPRIYA", "MELA 10", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R G M P D N S'", "P M G R S N, D,", "R S R S N, D, N, S", "N D N S' N D N", "M P M G R S", "M G M G R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"KOKILAPRIYA", "MELA 11", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2), B(2) | B(6),
     {"S R G M P D N S'", "S' N D P M G R S", "P D N S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"RISHABHAPRIYA", "MELA 62", 7,
     {S_SA, S_R2, S_G3, S_M2, S_PA, S_D1, S_N2}, {C_SA, C_R2, C_G3, C_M2, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(3), B(3) | B(5),
     {"S R G M P D N S'", "S' N D P M G R S", "P D N S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"VAGADHISWARI", "MELA 34", 7,
     {S_SA, S_G2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_G2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(1), B(1) | B(2),
     {"S R G M P D N S'", "S' N D P M G R S", "P D N S'", "P M G R S", "S R G M", "S' N D P"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"RASIKAPRIYA", "MELA 72", 7,
     {S_SA, S_G2, S_G3, S_M2, S_PA, S_N2, S_N3}, {C_SA, C_G2, C_G3, C_M2, C_PA, C_N2, C_N3},
     {GK_PLAIN, GK_KU, GK_NU, GK_PLAIN, GK_PLAIN, GK_KL, GK_PLAIN}, B(0) | B(1), B(1) | B(5),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R S N, D, N, S", "N R' S' N D N", "N P N P M P", "S R G M P D N S'", "S' N D P M G R S", "P M G R S"},
     "S R G M P D N S'", "S' N D P M G R S"},
    {"VIJAYASHRI", "JANYA OF 47", 6,
     {S_SA, S_R1, S_G2, S_M2, S_PA, S_N2}, {C_SA, C_R1, C_G2, C_M2, C_PA, C_N2},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KU}, B(0) | B(3), B(3) | B(5),
     {"S R G M P N S'", "S' N P M G R S", "M P N S'", "P M G R S", "S R G M", "S' N P M"},
     "S R G M P N S'", "S' N P M G R S"},
    {"HAMSANARAYANI", "JANYA OF 51", 6,
     {S_SA, S_R1, S_G3, S_M2, S_PA, S_N3}, {C_SA, C_R1, C_G3, C_M2, C_PA, C_N3},
     {GK_PLAIN, GK_NU, GK_NU, GK_KL, GK_PLAIN, GK_KU}, B(0) | B(3), B(3) | B(5),
     {"S R G M P S'", "S' N P M G R S", "G M P S'", "P M G R S", "S R G M", "S' N P M"},
     "S R G M P S'", "S' N P M G R S"},
    /* 151: Asaveri, its scale checked against Raga Surabhi, karnATik and Wikipedia (docs/RAGAS.md). */
    {"ASAVERI", "JANYA OF 8", 7,
     {S_SA, S_R1, S_G2, S_M1, S_PA, S_D1, S_N2}, {C_SA, C_R1, C_G2, C_M1, C_PA, C_D1, C_N2},
     {GK_PLAIN, GK_NU, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(2) | B(4), B(2) | B(5),
     /* phrases from the Sangita Sampradaya Pradarsini and notated songs: docs/RAGA_PHRASES.md */
     {"S R M P D S'", "P D P M P", "M P D S' R'", "D P M P M G R S", "M P D P M G R", "R S R N, S P, D,"},
     "S R M P D S'", "S' N S' P D P M G R S"},
    /* 152: its sources in docs/RAGA_ADDITIONS.md */
    {"NARAYANAGOWLA", "JANYA OF 28", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_KL, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(4) | B(6), B(1) | B(6),
     {"M P N D N S' R'", "S' N D P M G R G R S", "N, S R M G R G R S", "M P D M P M G R", "R G R S N, D, P,", "S R M P N D N S'"},
     "S R M P N D N S'", "S' N D P M G R G R S"},
    /* 153, 154: the 1904 book's phrases, docs/RAGA_ADDITIONS.md; Neelambari's kaisiki Ni: raga_variant */
    {"NEELAMBARI", "JANYA OF 29", 7,
     {S_SA, S_R2, S_G3, S_M1, S_PA, S_D2, S_N3}, {C_SA, C_R2, C_G3, C_M1, C_PA, C_D2, C_N3},
     {GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN}, B(0) | B(3) | B(4), B(3),
     {"S' N P M G R G M", "S R G M G S", "P N D N P", "M P S' N P M G", "S N, S G M P", "P M G R G S"},
     "S R G M P D P N S'", "S' N P M G R G S"},
    {"RUDRAPRIYA", "JANYA OF 22", 7,
     {S_SA, S_R2, S_G2, S_M1, S_PA, S_D2, S_N2}, {C_SA, C_R2, C_G2, C_M1, C_PA, C_D2, C_N2},
     {GK_PLAIN, GK_PLAIN, GK_KU, GK_PLAIN, GK_PLAIN, GK_PLAIN, GK_KU}, B(0) | B(1) | B(2) | B(3) | B(6), B(1) | B(2) | B(3) | B(6),
     {"R G M P D N S'", "S' N P M G R S", "M P D N P M G R", "R S N, D, N, S", "P M G R G M P D", "G R S N, P,"},
     "S R G M P D N S'", "S' N P M G R S"},
};

static const char *const STHANA_NAME[12] = {"Sa", "Ri1", "Ri2", "Ga2", "Ga3", "Ma1", "Ma2", "Pa", "Dha1", "Dha2",
                                            "Ni2", "Ni3"};

const raga_t *raga_get(int r) { return &RAGAS[r < 0 ? 0 : r >= RAGA_N ? RAGA_N - 1 : r]; }

int raga_clampl(const raga_t *g, int L)
{
    return L < RAGA_LMIN(g) ? RAGA_LMIN(g) : L > RAGA_LMAX(g) ? RAGA_LMAX(g) : L;
}

int raga_octave(const raga_t *g, int L)
{
    L = raga_clampl(g, L) + 2 * g->n;     /* 0 .. 4n: non-negative, so division floors */
    return L / g->n - 2;
}

int raga_note(const raga_t *g, int L) { return raga_clampl(g, L) - raga_octave(g, L) * g->n; }

float raga_cents(const raga_t *g, int L)
{
    return (float)g->cents[raga_note(g, L)] + 1200.0f * (float)raga_octave(g, L);
}

int raga_snap(const raga_t *g, int semi)
{
    float want = 100.0f * (float)semi;
    int L, best = RAGA_LMIN(g);
    float bd = 1e9f;
    for (L = RAGA_LMIN(g); L <= RAGA_LMAX(g); L++) {   /* ascending: a tie keeps the lower */
        float d = fm_fabsf(raga_cents(g, L) - want);
        if (d < bd) {
            bd = d;
            best = L;
        }
    }
    return best;
}

int raga_is_nyasa(const raga_t *g, int L) { return (g->nyasa >> raga_note(g, L)) & 1u; }
int raga_is_jiva(const raga_t *g, int L) { return (g->jiva >> raga_note(g, L)) & 1u; }
/* Ragas from 151 name each note by its role, as their sources do: a Ga1 shares Ri2's pitch and a Ri3 shares Ga2's, and the
 * first letter of each name must stay one raga note's only one. */
static const char *const NEWNAME[RAGA_N - 150][RAGA_MAXN] = {
    {"Sa", "Ri1", "Ga2", "Ma1", "Pa", "Dha1", "Ni2"},
    {"Sa", "Ri2", "Ga3", "Ma1", "Pa", "Dha2", "Ni2"},
    {"Sa", "Ri2", "Ga3", "Ma1", "Pa", "Dha2", "Ni3"},
    {"Sa", "Ri2", "Ga2", "Ma1", "Pa", "Dha2", "Ni2"},
};

const char *raga_swara_name(const raga_t *g, int L) { /* Varali's shuddha Ga shares the second semitone slot with Ri2. */
    int i=raga_note(g,L);
    int id=(int)(g-RAGAS);
    if (id>=150) return NEWNAME[id-150][i];
    if ((id==RAGA_VARALI || id==124) && i==2) return "Ga1";
    if ((id==101 || id==146 || id==147) && i==1) return "Ri3";
    if ((id==101 || id==147) && i==5) return "Dha3";
    return STHANA_NAME[g->sthana[i]]; }

/* a prayoga's swara letters to ladder positions. Each letter names the raga's note of that letter (a letter the raga
 * lacks means no phrase: the data is checked by the tests); ' raises an octave, , lowers one. */
static int parse(const raga_t *g, const char *p, int8_t *out, int max)
{

    int n = 0;
    for (; p && *p && n < max; p++) {
        int k, note = -1, oct = 0;
        if (*p == ' ')
            continue;
        for (k = 0; k < g->n; k++)
            if ((raga_swara_name(g,k)[0]) == (*p & ~0x20))   /* (either case: raga_anya's lower-case swara) */
                note = k;
        if (note < 0)
            return 0;
        while (p[1] == '\'' || p[1] == ',')
            oct += *++p == '\'' ? 1 : -1;
        out[n++] = (int8_t)raga_clampl(g, oct * g->n + note);
    }
    return n;
}

int raga_prayoga(const raga_t *g, int i, int8_t *out, int max)
{
    return i < 0 || i >= RAGA_NPRAY ? 0 : parse(g, g->prayoga[i], out, max);
}

/* the anya swaras [docs/GAMAKA_RESEARCH.md "Anya swaras"]: a lower-case letter is the borrowed swara, at the place of the
 * raga's note of that letter. Anandabhairavi: Ga3 in "ma pa ma ga ga ma" (the ga held: a swara never moves to itself),
 * Dha1 in "ga ma pa da" (back to pa), Ni3 in "sa da ni sa" (mandra) [S6, S8]; Begada: kaisiki Ni2 in "P D N D P" [S7, S8] */
static const struct { const char *ph[RAGA_NANYA]; uint8_t sthana[RAGA_MAXN]; } ANYA[RAGA_N] = {
    [100].sthana[5]=S_D2, [102].sthana[5]=S_D2, [105].sthana[5]=S_D2,
    [103].sthana[6]=S_N2, [109].sthana[6]=S_N3, [110].sthana[1]=S_R1,
    [40].sthana[6]=S_N2, [111].sthana[3]=S_M1, [112].sthana[2]=S_G2, [114].sthana[5]=S_N3,
    [115].sthana[3]=S_M1, [116].sthana[6]=S_N2, [117].sthana[3]=S_M1,
    [118].sthana[6]=S_N3, [119].sthana[4]=S_N3, [152].sthana[6]=S_N2,
    [9] = {{"P D n D P"}, {0, 0, 0, 0, 0, 0, S_N2}},
    [10] = {{"M P M g M", "G M P d P", "S D, n, S"}, {0, 0, S_G3, 0, 0, S_D1, S_N3}},
};
static const int16_t STHANA_C[12] = {C_SA, C_R1, C_R2, C_G2, C_G3, C_M1, C_M2, C_PA, C_D1, C_D2, C_N2, C_N3};

static int rid(const raga_t *g) { return (int)(g - RAGAS); }

/* Directional variants in the teaching routes. A missing neighbour is
 * not a descending step. Paired Ma in Hamir Kalyani is M2 then M1. */
int raga_variant(const raga_t *g,int prev,int l,int next)
{
    int id=rid(g);
    if (((id<100 || id>119) && id!=40 && id!=152) || !ANYA[id].sthana[raga_note(g,l)]) return 0;
    int up=next!=RAGA_NONE?next>l:prev!=RAGA_NONE && prev<l;
    switch (id) {
    case 40:                               /* Atana, by the SSP: Ni3 going up to Sa or coming from it to Pa; Ni2 elsewhere and in mandra */
        if (prev==RAGA_NONE && next==RAGA_NONE) return 0;
        if (l<0) return 1;
        if (next==RAGA_NONE) return prev<l;
        return next<l && !(prev!=RAGA_NONE && prev>l && next==l-2);
    case 152: return (prev==l-2 && next==l-1) || (prev==l-1 && next==l-2);      /* Neelambari, by the SSP: P n D, D n P */
    case 100: case 102: case 105: return up;
    case 103: case 116: return prev==l-1 && next==l-1;
    case 109: case 114: case 118: case 119: return next==l+1 || (next==RAGA_NONE && prev<l && prev!=RAGA_NONE);
    case 110: return next==l-1;
    case 111: return prev==l-1 && next==l-1;
    case 112: return prev==l-1 && next==l-1;
    case 115: return prev==l-1 && next==l-2;
    case 117: return prev==l || next==l-2;
    default: return 0;
    }
}

int raga_anya(const raga_t *g, int i, int8_t *out, uint8_t *mark, int max)
{
    const char *p = i >= 0 && i < RAGA_NANYA ? ANYA[rid(g)].ph[i] : 0;
    int n = parse(g, p, out, max), j = 0, k;
    for (k = 0; j < n; k++)                   /* (each letter, in order, is one note; lower case: the anya swara) */
        if (p[k] != ' ' && p[k] != ',' && p[k] != '\'')
            mark[j++] = p[k] & 0x20 ? RAGA_AS : RAGA_AP;
    for (j = 0; j < n; j++)
        if (mark[j] == RAGA_AP && ((j > 0 && mark[j - 1] == RAGA_AS) || (j + 1 < n && mark[j + 1] == RAGA_AS)))
            mark[j] = RAGA_AN;
    return n;
}

float raga_anya_cents(const raga_t *g, int L)
{
    int s = ANYA[rid(g)].sthana[raga_note(g, L)];
    return s ? raga_cents(g, L) - (float)g->cents[raga_note(g, L)] + (float)STHANA_C[s] : raga_cents(g, L);
}

const char *raga_anya_name(const raga_t *g, int L)
{
    int s = ANYA[rid(g)].sthana[raga_note(g, L)];
    return s ? STHANA_NAME[s] : raga_swara_name(g, L);
}

int raga_phrase_variant(const raga_t *g,const int8_t *notes,int n,int i)
{
    return raga_variant(g,i?notes[i-1]:RAGA_NONE,notes[i],i+1<n?notes[i+1]:RAGA_NONE);
}

int raga_phrase_key(const raga_t *g,const int8_t *notes,int n,int i)
{
    int j=raga_note(g,notes[i]);
    return raga_phrase_variant(g,notes,n,i)?ANYA[rid(g)].sthana[j]:g->sthana[j];
}

const char *raga_phrase_name(const raga_t *g,const int8_t *notes,int n,int i)
{
    return raga_phrase_variant(g,notes,n,i)?raga_anya_name(g,notes[i]):raga_swara_name(g,notes[i]);
}

int raga_scale(const raga_t *g, int down, int8_t *out, int max) { return out ? parse(g, down ? g->ava : g->aro, out, max) : 0; }

/* ------------------------------------------------------------------ movement --- */
/* a third line a raga also moves by (v7): Saveri's panchama-varja descent, SSP's jiva sanchara (n d m g r s); "panchama-
 * varjya prayogas give much ranjakam" [C1]. Its moves are only a prayoga's (raga_prayoga_ok): no walk, join or restart
 * takes them (raga_ok, raga_moves, raga_reach), only the phrase that carries them, as a seasoning, never the main road */
static const char *const ALT[RAGA_N] = {
    [18] = "S' N D M G R S",
    [40] = "N P D N P M G M",             /* Atana */
    [76] = "S' N D M G S",                /* Nattaikurinji's avarohana in the SSP; these three: docs/RAGA_PHRASES.md */
    [112] = "N, D, P, R M",               /* Dwijavanti; R M is in the book's R M G R G R S */
    [117] = "P M D P",                    /* Hamir Kalyani */
    [150] = "R N, S",                     /* Asaveri */
    [151] = "P D M P",                    /* Narayanagowla */
    [152] = "N D N P S' G'",              /* Neelambari */
    [153] = "N D N",                      /* Rudrapriya */
};
#define NPOS (4 * RAGA_MAXN + 1)
/* Rows are initialized by build() on first use. */
static uint32_t succ[RAGA_N][NPOS] SCORE_POOL;       /* bit b of succ[r][a]: the move a -> b (positions from RAGA_LMIN) */
static uint8_t built[RAGA_N], vakra[RAGA_N];

static int ix(const raga_t *g) { return (int)(g - RAGAS); }

static void build(const raga_t *g)
{
    int r = ix(g), n = g->n, top = 4 * n, a, b, d, i, o;
    int8_t s[2][2 * RAGA_MAXN + 4] = {{0}};   /* (past a scale's count: Sa, in both) */
    int ns[2];
    for (d = 0; d < 2; d++) {             /* vakra: a scale that turns back on itself */
        ns[d] = raga_scale(g, d, s[d], (int)sizeof s[d]);
        for (i = 1; i < ns[d]; i++)
            if (d ? s[d][i] >= s[d][i - 1] : s[d][i] <= s[d][i - 1])
                vakra[r] = 1;
    }
    for (i = 0; i < n; i++) {             /* or its arohana and avarohana use different swaras (Saveri: no Ga, Ni going up) */
        int k, in[2] = {0, 0};
        for (d = 0; d < 2; d++)
            for (k = 0; k < ns[d]; k++)
                in[d] |= ((s[d][k] % n + n) % n) == i;
        if (in[0] != in[1])
            vakra[r] = 1;
    }
    for (a = 0; a <= top; a++) {
        succ[r][a] = 0;
        if (!vakra[r])                    /* a step or a skip */
            for (b = a - 2; b <= a + 2; b++)
                if (b != a && b >= 0 && b <= top)
                    succ[r][a] |= 1u << b;
    }
    if (vakra[r])                         /* each pair of neighbours in the arohana or avarohana, every octave */
        for (d = 0; d < 2; d++)
            for (i = 1; i < ns[d]; i++)
                for (o = -3; o <= 3; o++) {
                    a = s[d][i - 1] + o * n + 2 * n;
                    b = s[d][i] + o * n + 2 * n;
                    if (a >= 0 && a <= top && b >= 0 && b <= top && a != b)
                        succ[r][a] |= 1u << b;
                }
    built[r] = 1;
}

static uint32_t moves(const raga_t *g, int L)  /* (L on the ladder) */
{
    if (!built[ix(g)])
        build(g);
    return succ[ix(g)][L - RAGA_LMIN(g)];
}

static int on(const raga_t *g, int L) { return L >= RAGA_LMIN(g) && L <= RAGA_LMAX(g); }

int raga_vakra(const raga_t *g)
{
    if (!built[ix(g)])
        build(g);
    return vakra[ix(g)];
}

int raga_ok(const raga_t *g, int a, int b)
{
    return on(g, a) && on(g, b) && ((moves(g, a) >> (b - RAGA_LMIN(g))) & 1u);
}
int raga_prayoga_ok(const raga_t *g, int a, int b)
{
    int8_t s[RAGA_MAXPH];
    int i, n;
    if (ix(g)==117 && a==b && on(g,a) && raga_note(g,a)==3) return 1; /* M2 to M1 */
    if (raga_ok(g, a, b))
        return 1;
    if (!ALT[ix(g)] || !on(g, a) || !on(g, b))
        return 0;
    n = parse(g, ALT[ix(g)], s, (int)sizeof s);   /* a pair of neighbours in it, in any octave */
    for (i = 1; i < n; i++)
        if (b - a == s[i] - s[i - 1] && (a - s[i - 1]) % g->n == 0)
            return 1;
    return 0;
}

int raga_moves(const raga_t *g, int L, int8_t *out)
{
    uint32_t m;
    int b, n = 0;
    if (!on(g, L))
        return 0;
    m = moves(g, L);
    for (b = 0; b <= 4 * g->n; b++)
        if ((m >> b) & 1u)
            out[n++] = (int8_t)(b + RAGA_LMIN(g));
    return n;
}

static raga_reach_t memo[NPOS] SCORE_POOL;            /* the last raga's tables, each worked out once (the composer asks for the
                                           * same few hundreds of times in a phrase: in the audio block's time) */
static uint32_t memo_have;
static int memo_r = -1;

void raga_reach(const raga_t *g, int to, raga_reach_t *R)
{
    int k, a, at = to - RAGA_LMIN(g);
    if (on(g, to)) {
        if (memo_r != ix(g))
            memo_r = ix(g), memo_have = 0;
        if ((memo_have >> at) & 1u) {
            *R = memo[at];
            return;
        }
    }
    R->m[0] = on(g, to) ? 1u << (to - RAGA_LMIN(g)) : 0u;
    for (k = 1; k <= RAGA_RMAX; k++) {
        R->m[k] = 0;
        for (a = 0; a <= 4 * g->n; a++)
            if (moves(g, a + RAGA_LMIN(g)) & R->m[k - 1])
                R->m[k] |= 1u << a;
    }
    if (on(g, to))
        memo[at] = *R, memo_have |= 1u << at;
}

int raga_can(const raga_t *g, const raga_reach_t *R, int from, int k)
{
    if (k > RAGA_RMAX)                            /* (past the table: the sets repeat every 2 moves by then, the
                                                   * ladder's steps there and back; raga_test asserts it) */
        k = RAGA_RMAX - ((k - RAGA_RMAX) & 1);
    return k >= 0 && on(g, from) && ((R->m[k] >> (from - RAGA_LMIN(g))) & 1u);
}

/* ------------------------------------------------------------------ gamakas --- */
static void pt(gamaka_t *k, float t, float c)
{
    if (k->n < GK_MAXPT) {
        k->t[k->n] = t;
        k->c[k->n] = c;
        k->n++;
    }
}

float raga_gamaka_at(const gamaka_t *k, float t)
{
    int i;
    if (!k->n)
        return 0.0f;
    if (t <= k->t[0])
        return k->c[0];
    for (i = 1; i < k->n; i++)
        if (t < k->t[i]) {
            float span = k->t[i] - k->t[i - 1], u = span > 0.0f ? (t - k->t[i - 1]) / span : 1.0f;
            float w = 0.5f - 0.5f * fm_cosf(FM_PI * u);   /* a cosine join: no corners */
            return k->c[i - 1] + w * (k->c[i] - k->c[i - 1]);
        }
    return k->c[k->n - 1];
}

/* ---- v6: gamakas by context. The evidence for each rule: docs/GAMAKA_RESEARCH.md ([S1] .. [S8], M1 .. M10) ---- */
#define GK_LIM 0.5f                       /* ms a cent: a semitone moved in no less than 50 ms [S1 6.3.1, M5] */
#define GK_CP 80.0f                       /* ms: the shortest held pitch, and the shortest note given a gamaka [M1] */
#define GK_HMIN 75.0f                     /* ms: a swing's half at its quickest (~6.7 swings a second) */

/* the swaras always in motion, and the pitches they turn at (cents above Sa) [M2] */
static const struct { int8_t raga, note; int16_t lo, hi; } MOVING[] = {
    {7, 2, C_R2, C_M1},                   /* Todi Ga2: rests at Ri2's pitch, swings to Ma1 */
    {7, 6, C_D1, 1200},                   /* Todi Ni2: between Dha1 and Sa */
    {5, 6, C_D2, 1200},                   /* Kalyani Ni3: between Dha2 and Sa (as Shankarabharanam's) */
    {11, 6, C_D2, 1200},                  /* Shankarabharanam Ni3: between Dha2 and Sa [S3; measured held +45 c] */
    {18, 6, C_D1, 1200},                  /* Saveri Ni3: brief, falling to Dha1 [measured: held 4 %] */
    {17, 6, C_D1, 1200},                  /* Charukesi Ni2: as Todi's (its upper half Todi's [R2]) */
};
/* per raga (index as RAGAS): the shortest note a kampita swings on; notes sung plain going up; pratyahatam; notes whose
 * kampita is dirgha (v7): swung on without the rest between swings; the shortest note an orikkai ends (0: 450 ms);
 * the alapana's graha, a note index + 1 (0: none); janta pairs in the alapana's descents */
static const struct { uint16_t kmin; uint8_t plain_up, prat, dirgha; uint16_t ork; uint8_t graha, janta; } GX[RAGA_N] = {
    {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0},
    {300, 0, 1, 0, 0, 0, 0},                          /* Kharaharapriya: descending pairs stressed (pratyahatam) [S6] */
    {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0},
    {600, 0, 0, 0, 0, 0, 0},                          /* Sri: straight notes, sparse kampita [S6] */
    {300, 0, 0, 0, 0, 0, 0},
    {300, B(3), 0, 0, 0, 0, 0},                       /* Anandabhairavi: Ma sung plain going up (s g r g m p) [S6] */
    {300, 0, 0, 0, 300, 0, 0},            /* Shankarabharanam: orikkai through the descent, (S n d p m g r s) [SSP] */
    {300, 0, 0, B(2), 0, 0, 0},                    /* Mayamalavagowla: Ga shaken against Ma, Ma held (M,G M,G) [W; measured] */
    {300, 0, 0, 0, 0, 0, 1},              /* Abhogi: janta ("ga ri ri sa", "ma ga ga ri ri sa") [C3] */
    {300, 0, 0, B(1) | B(4), 0, 3, 0},    /* Madhyamavati: Ri and Ni kampita, "both rendered dirgham" [C2; measured];
                                           * madhyama graha (Venkatamakhin; SSP) */
    {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0}, {300, 0, 0, 0, 0, 0, 0},   /* Shanmukhapriya, Keeravani, Charukesi */
    {300, 0, 0, B(1) | B(3) | B(5), 0, 0, 0},      /* Saveri: deergha kampita on Ri, Ma, Dha [C1] */
    {450, 0, 0, 0, 0, 0, 0}, /* AMRITAVARSHINI */
    {300, 0, 0, B(2) | B(3), 0, 0, 0}, /* SAHANA */
    {300, 0, 0, 0, 0, 0, 0}, /* SIVARANJANI */
    {300, 0, 0, 0, 0, 0, 0}, /* HAMSANANDI */
    {300, 0, 0, B(2) | B(6), 0, 0, 0}, /* REETHIGOWLA */
    {450, 0, 0, 0, 0, 0, 0}, /* VALAJI */
    {300, 0, 0, B(2) | B(6), 0, 0, 0}, /* DHANYASI */
    {300, 0, 0, 0, 0, 0, 0}, /* KHAMAS */
    {300, 0, 0, 0, 0, 0, 0}, /* VASANTHA */
    {300, 0, 0, 0, 0, 0, 0}, /* MALAYAMARUTHAM */
    {300, 0, 0, 0, 0, 0, 0}, /* ABHERI */
    {450, 0, 0, 0, 0, 0, 0}, /* NALINAKANTHI */
    {300, 0, 0, 0, 0, 0, 0}, /* KALYANAVASANTHAM */
    {300, 0, 0, 0, 0, 0, 0}, /* RANJANI */
    {450, 0, 0, 0, 0, 0, 0}, /* KUNTALAVARALI */
    {450, 0, 0, 0, 0, 0, 0}, /* BOWLI */
    {300, 0, 0, B(2) | B(3), 0, 0, 0}, /* KANADA */
    {450, 0, 0, 0, 0, 0, 0}, /* ANDOLIKA */
    {300, 0, 0, 0, 0, 0, 0}, /* MADHUVANTI */
    {300, 0, 0, B(3) | B(5), 0, 0, 0}, /* BAGESHRI */
    {450, 0, 0, 0, 0, 0, 0}, /* ARABHI */
    {300, 0, 0, B(1) | B(6), 0, 0, 0}, /* ATANA */
    {300, 0, 0, 0, 0, 0, 0}, /* BAHUDARI */
    {450, 0, 0, 0, 0, 0, 0}, /* BHOOPALAM */
    {450, 0, 0, 0, 0, 0, 0}, /* BILAHARI */
    {300, 0, 0, 0, 0, 0, 0}, /* CHAKRAVAKAM */
    {450, 0, 0, 0, 0, 0, 0}, /* CHANDRAKAUNS */
    {300, 0, 0, B(1) | B(2), 0, 0, 0}, /* DARBAR */
    {300, 0, 0, B(2) | B(5), 0, 0, 0}, /* DARBARIKANADA */
    {300, 0, 0, 0, 0, 0, 0}, /* DEVAMANOHARI */
    {300, 0, 0, 0, 0, 0, 0}, /* DHARMAVATI */
    {450, 0, 0, 0, 0, 0, 0}, /* GAMBHEERANATTAI */
    {300, 0, 0, B(1) | B(3), 0, 0, 0}, /* GOWLA */
    {450, 0, 0, 0, 0, 0, 0}, /* GOURIMANOHARI */
    {450, 0, 0, 0, 0, 0, 0}, /* HAMSANADAM */
    {300, 0, 0, 0, 0, 0, 0}, /* HARIKAMBHOJI */
    {300, 0, 0, 0, 0, 0, 0}, /* HEMAVATI */
    {300, 0, 0, 0, 0, 0, 0}, /* JAGANMOHINI */
    {300, 0, 0, 0, 0, 0, 0}, /* JANARANJANI */
    {300, 0, 0, 0, 0, 0, 0}, /* JAYANTHASRI */
    {450, 0, 0, 0, 0, 0, 0}, /* KADANAKUTHUHALAM */
    {300, 0, 0, 0, 0, 0, 0}, /* KAMALAMANOHARI */
    {300, 0, 0, B(2) | B(5), 0, 0, 0}, /* KAMBHOJI */
    {300, 0, 0, 0, 0, 0, 0}, /* KANNADA */
    {300, 0, 0, 0, 0, 0, 0}, /* KANNADAGOWLA */
    {300, 0, 0, 0, 0, 0, 0}, /* KARNARANJANI */
    {300, 0, 0, 0, 0, 0, 0}, /* KEDARAGOWLA */
    {300, 0, 0, 0, 0, 0, 0}, /* KEDARAM */
    {300, 0, 0, B(2) | B(3), 0, 0, 0}, /* LALITHA */
    {300, 0, 0, 0, 0, 0, 0}, /* LATANGI */
    {450, 0, 0, 0, 0, 0, 0}, /* MAAND */
    {450, 0, 0, 0, 0, 0, 0}, /* MALAHARI */
    {300, 0, 0, 0, 0, 0, 0}, /* MANDARI */
    {300, 0, 0, 0, 0, 0, 0}, /* MANIRANGU */
    {300, 0, 0, 0, 0, 0, 0}, /* MOHANAKALYANI */
    {450, 0, 0, 0, 0, 0, 0}, /* NAGASWARALI */
    {300, 0, 0, 0, 0, 0, 0}, /* NATABHAIRAVI */
    {300, 0, 0, B(3) | B(6), 0, 0, 0}, /* NATTAIKURINJI */
    {300, 0, 0, 0, 0, 0, 0}, /* NAVARASAKANADA */
    {300, 0, 0, B(1) | B(3), 0, 0, 0}, /* PANTUVARALI */
    {300, 0, 0, 0, 0, 0, 0}, /* POORNACHANDRIKA */
    {300, 0, 0, B(3) | B(5), 0, 0, 0}, /* POORVIKALYANI */
    {450, 0, 0, 0, 0, 0, 0}, /* RATHIPATHIPRIYA */
    {450, 0, 0, 0, 0, 0, 0}, /* REVAGUPTI */
    {450, 0, 0, 0, 0, 0, 0}, /* SAMA */
    {300, 0, 0, 0, 0, 0, 0}, /* SARAMATI */
    {300, 0, 0, 0, 0, 0, 0}, /* SARASANGI */
    {300, 0, 0, 0, 0, 0, 0}, /* SARASWATHI */
    {300, 0, 0, B(2) | B(3), 0, 0, 0}, /* SIMHENDRAMADHYAMAM */
    {300, 0, 0, 0, 0, 0, 0}, /* SRIRANJANI */
    {450, 0, 0, 0, 0, 0, 0}, /* SUDDHADHANYASI */
    {450, 0, 0, 0, 0, 0, 0}, /* SUDDHASAVERI */
    {450, 0, 0, 0, 0, 0, 0}, /* SUMANESARANJANI */
    {450, 0, 0, 0, 0, 0, 0}, /* SUNADAVINODINI */
    {300, 0, 0, B(1) | B(6), 0, 0, 0}, /* SURUTTI */
    {450, 0, 0, 0, 0, 0, 0}, /* SURYA */
    {300, 0, 0, 0, 0, 0, 0}, /* VACHASPATI */
    {300, 0, 0, B(2) | B(3), 0, 0, 0}, /* VARALI */
    {450, 0, 0, 0, 0, 0, 0}, /* VARAMU */
    {450, 0, 0, 0, 0, 0, 0}, /* VASANTHI */
    {300, 0, 0, 0, 0, 0, 0}, /* VIJAYANAGARI */
    {300, 0, 0, 0, 0, 0, 0}, /* ASAVERI */
    {300, 0, 0, 0, 0, 0, 0}, /* NARAYANAGOWLA */
    {300, 0, 0, 0, 0, 0, 0}, /* NEELAMBARI */
    {300, 0, 0, 0, 0, 0, 0}, /* RUDRAPRIYA */
};

int raga_graha(const raga_t *g) { return (int)GX[g - RAGAS].graha - 1; }
int raga_janta(const raga_t *g) { return GX[g - RAGAS].janta; }

int raga_moving(const raga_t *g, int L, float *lo, float *hi)
{
    unsigned i;
    int note = raga_note(g, L);
    for (i = 0; i < sizeof MOVING / sizeof MOVING[0]; i++)
        if (raga_get(MOVING[i].raga) == g && MOVING[i].note == note) {
            float o = 1200.0f * (float)raga_octave(g, L);
            *lo = (float)MOVING[i].lo + o;
            *hi = (float)MOVING[i].hi + o;
            return 1;
        }
    return 0;
}

static void at(gamaka_t *k, float ms, float when, float c) { pt(k, fm_minf(1.0f, when / ms), c); }

/* The contour of note L, from prev to next, dur_ms long, at depth 0..100, the akshara beat_ms long (0: free time).
 *   below GK_CP or depth 0: plain.
 *   approach: jaru from a note 2+ steps away (etra/irakka, GK_LIM a cent, x 1.1, <= 40 % of the note); janta on a
 *     repeated swara (from the raga note below [S4, S5]); nokku from the note above (GK_NU); pratyahatam from below;
 *     else joined from where the previous note ended at the limit (<= 50 % of the note).
 *   body: kampita swings between the anchor and its neighbour (GK_KU above, GK_KL below), or between the focal
 *     pitches of a moving swara (GK_MV), each half on the beat's 1/8 grid and never faster than GK_LIM [S1 6.3.2];
 *     too short for a swing: one touch; a moving swara then moves once.
 *   the landing held >= GK_CP (a quarter of the note, 15 % from depth 67); orikkai: a flick to the note above as a
 *   note of 450 ms or more ends, before a lower note [S2].
 *   overshoot: a GK_KU swing's quick top rises 25 c a semitone beyond the first [S1 6.4].
 *   Sa and Pa: never oscillated, but a jaru or janta leads into them. */
static float grid(float h, float sub)       /* h up to the beat's 1/16 grid (sub = 1/8), or free time's 90 ms */
{
    if (sub > 0.0f)
        return 0.5f * sub * (float)(int)((h + 0.5f * sub - 0.001f) / (0.5f * sub));
    return fm_maxf(h, 90.0f);
}

void raga_gamaka_join(const raga_t *g, int prev, float from_c, int L, int next, int dur_ms, int depth, int beat_ms,
                      gamaka_t *k)
{
    float ms = (float)(dur_ms < 1 ? 1 : dur_ms), anchor, up, dn, lo = 0.0f, hi = 0.0f, start = 0.0f, land = 0.0f;
    float from = 0.0f, tin = 0.0f, tor = 0.0f, hold, cur, hmv = 0.0f, sub = beat_ms > 0 ? (float)beat_ms / 8.0f : 0.0f;
    int ork = 0;
    int note, kind, mv, P = prev == RAGA_NONE ? 0 : raga_clampl(g, prev);
    k->n = 0;
    L = raga_clampl(g, L);
    anchor = raga_cents(g, L);
    note = raga_note(g, L);
    kind = g->sthana[note] == S_SA || g->sthana[note] == S_PA ? GK_PLAIN : g->gamaka[note];
    if (depth > 100)
        depth = 100;
    if (depth <= 0 || ms < GK_CP) {
        pt(k, 0.0f, 0.0f);
        pt(k, 1.0f, 0.0f);
        return;
    }
    if (kind == GK_KL && next != RAGA_NONE && next > L && ((GX[g - RAGAS].plain_up >> note) & 1u))
        kind = GK_PLAIN;
    up = raga_cents(g, L + 1) - anchor;   /* (past the ladder's ends: Sa there, never ornamented, never asks) */
    if (raga_moving(g, L + 1, &lo, &hi) && g->gamaka[raga_note(g, L + 1)] == GK_MV && lo - anchor >= 50.0f)
        up = lo - anchor;                 /* (the note above always moving: reach to its lower turn, never its own pitch:
                                           * Todi Ri1 toward Ri2's pitch [M2]) */
    lo = hi = 0.0f;
    dn = raga_cents(g, L - 1) - anchor;
    hold = fm_maxf(GK_CP, (depth >= 67 ? 0.15f : 0.25f) * ms);
    /* where the previous note ended: as given, else its anchor (a moving swara: its turn toward this one) */
    if (prev != RAGA_NONE) {
        float plo, phi;
        from = raga_cents(g, P) - anchor;
        if (from_c > -1e8f)
            from = from_c - anchor;
        else if (g->gamaka[raga_note(g, P)] == GK_MV && raga_moving(g, P, &plo, &phi))
            from = (L > P ? phi : plo) - anchor;
    }
    /* a moving swara shakes between its turns, heard as their middle [S1 6.3.5]: at least one swing out and back
     * (and on to where it goes next), held GK_CP where it lands; too short for that, one glide from turn to turn
     * through its own pitch (mv 2); shorter still, it sits on its own pitch, as at speed [S1 6.3.3 rule 3] */
    mv = kind == GK_MV && raga_moving(g, L, &lo, &hi);
    if (mv) {
        float est;
        lo -= anchor, hi -= anchor;
        start = prev != RAGA_NONE && P > L ? hi : lo;
        land = next != RAGA_NONE && next > L ? hi : lo;
        ork = GX[g - RAGAS].ork && next != RAGA_NONE && next < L && ms >= (float)GX[g - RAGAS].ork && depth >= 34;
        if (ork)                          /* (v7: its orikkai, the swing ending on its upper turn, Sa [SSP (S n d)]) */
            land = hi;
        hmv = grid(fm_maxf(GK_HMIN, GK_LIM * (hi - lo)), sub);
        est = prev != RAGA_NONE ? GK_LIM * fm_fabsf(from - start) : 0.0f;
        hold = GK_CP;
        if (est > 0.5f * ms || ms - est - hold < hmv * (land != start ? 3.0f : 2.0f) || (depth < 34 && !raga_is_jiva(g, L))) {
            /* the glide: from the turn it comes from to the other, at the limit or slower; held GK_CP there if there is
             * time, else gliding to the note's end and as far as the time allows (passing its own pitch) */
            if (land == start && ork)
                start = lo;                               /* (the orikkai: a glide up into it) */
            else if (land == start)
                land = start == hi ? lo : hi;
            if (prev == L && dn < start)
                est = GK_LIM * (start - dn);              /* (a janta's approach) */
            else if (prev != RAGA_NONE && (prev - L >= 2 || L - prev >= 2))
                est *= 1.1f;                              /* (a jaru's) */
            if (est > 0.5f * ms)
                est = 0.0f;                               /* (no room for the approach: the chain below jumps) */
            if (depth >= 20 && (ms - est) / GK_LIM >= fm_fabsf(land - start))   /* (reaching its turn: a glide cut short
                                                                       * would leave a turn between swaras) */
                mv = 2;
            else
                mv = 0, kind = GK_PLAIN, start = land = 0.0f;
        }
    }
    /* the approach */
    if (prev != RAGA_NONE && (prev - L >= 2 || L - prev >= 2) && depth >= 20) {
        float tj = 1.1f * GK_LIM * fm_fabsf(from - start);
        if (tj <= 0.4f * ms && ms - tj >= GK_CP)   /* jaru (a leap larger takes longer [M5]: at most 40 % of the note) */
            at(k, ms, 0.0f, from), tin = tj;
    } else if (prev == L && depth >= 20 && ms >= 100.0f && dn < start && GK_LIM * (start - dn) <= 0.4f * ms &&
               ms - GK_LIM * (start - dn) >= GK_CP) {
        at(k, ms, 0.0f, dn);              /* janta: struck from the note below */
        tin = GK_LIM * (start - dn);
    } else if (!mv && kind != GK_PLAIN && depth >= 34 && dn < 0.0f && GX[g - RAGAS].prat && prev == L + 1 &&
               next == L - 1 && ms <= 600.0f && GK_LIM * -dn <= 0.4f * ms && ms - GK_LIM * -dn >= GK_CP) {
        at(k, ms, 0.0f, dn);              /* pratyahatam: a descending note struck from below */
        tin = -GK_LIM * dn;
    } else if (!mv && kind == GK_NU && depth >= 20 && ms >= 100.0f && GK_LIM * up <= 0.4f * ms) {
        /* (room: the nokku swaras, Kalyani's Ma2 and Anandabhairavi's Dha2, are 112 c under the next: >= 140 ms) */
        at(k, ms, 0.0f, up);              /* nokku: from above */
        tin = GK_LIM * up;
    } else if (prev != RAGA_NONE && depth >= 20 && fm_fabsf(from - start) > 0.5f &&
               GK_LIM * fm_fabsf(from - start) <= 0.5f * ms && ms - GK_LIM * fm_fabsf(from - start) >= GK_CP) {
        at(k, ms, 0.0f, from);            /* from the note before, at the limit (odukkal from below, from above a
                                           * nokku's fall): notes are joined, not jumped [M3, M4] */
        tin = GK_LIM * fm_fabsf(from - start);
    }
    if (k->n == 0)
        at(k, ms, 0.0f, start);
    else
        at(k, ms, tin, start);
    cur = tin;
    /* the end: orikkai, a flick of a tone or less to the note above, before a lower note */
    if (kind != GK_PLAIN && next != RAGA_NONE && next < L && ms >= (float)(GX[g - RAGAS].ork ? GX[g - RAGAS].ork : 450) &&
        depth >= 34) {
        /* (450 ms: on shorter notes the transient is the first dropped, as at speed [S1 6.3.3]) */
        float f = GK_LIM * (up - land);   /* (room enough: the approach takes <= half of 450 ms or more; a moving
                                           * swara's flick from its landing turn is > 110 ms, or none) */
        if (f <= 110.0f)
            tor = f;
    }
    /* the body */
    if (mv == 2) {                        /* one glide at the limit toward the other turn, as far as the note allows */
        at(k, ms, cur + GK_LIM * fm_fabsf(land - start), land);   /* (mv 2 only where the glide fits) */
    } else if (mv) {                      /* swing on between the turns, each half hmv, landing where it goes next */
        float other = start == hi ? lo : hi;
        int halves = (int)((ms - cur - tor - hold) / hmv), c;
        if ((halves & 1) != (land != start))
            halves--;
        if (halves > GK_MAXPT - 6)
            halves = GK_MAXPT - 6 - ((GK_MAXPT - 6 - (land != start)) & 1);
        for (c = 1; c <= halves; c++)
            at(k, ms, cur + hmv * (float)c, c & 1 ? other : start);
    } else if (kind == GK_KU || kind == GK_KL) {
        float other = kind == GK_KU ? up : dn, span = fm_fabsf(other), h, m, w, top = 0.0f, avail = ms - cur - tor - hold;
        int n, c, dg = (GX[g - RAGAS].dirgha >> note) & 1;   /* (dirgha: no rest between swings) */
        if (kind == GK_KU) {
            int semis = (int)(span / 100.0f + 0.5f), d = (semis < 3 ? semis : 3) - 1;
            top = d > 0 ? 25.0f * (float)d : 0.0f;     /* the quick top's overshoot [S1 6.4] */
        }
        h = grid(fm_maxf(GK_HMIN, GK_LIM * (span + top)), sub);
        m = fm_minf(h, fm_maxf(GK_LIM * (span + top), 0.8f * (sub > 0.0f ? sub : 100.0f)));
        if (ms >= (float)GX[g - RAGAS].kmin && (depth >= 34 || raga_is_jiva(g, L)) && avail >= 2.0f * h) {
            /* each swing: out to the neighbour and back (80 % of half a pulse [S1 6.3.3], or the limit), a transient
             * there [S2 Table 2], then held on its own to the next 2h */
            w = dg ? m : h;
            n = (int)(avail / (2.0f * w));
            if (n > (GK_MAXPT - 8) / (dg ? 2 : 3))
                n = (GK_MAXPT - 8) / (dg ? 2 : 3);
            for (c = 0; c < n; c++) {
                at(k, ms, cur + m, other + top);   /* (top: 0 for GK_KL) */
                at(k, ms, cur + 2.0f * m, 0.0f);
                if (!dg)
                    at(k, ms, cur + 2.0f * h, 0.0f);
                cur += 2.0f * w;
            }
        } else if (ms >= 120.0f && ms - cur - tor - 2.0f * GK_LIM * span >= GK_CP) {
            at(k, ms, cur + GK_LIM * span, other);        /* one touch */
            at(k, ms, cur + 2.0f * GK_LIM * span, 0.0f);
        }
    }
    if (tor > 0.0f) {
        at(k, ms, ms - tor, land);
        at(k, ms, ms, up);
    } else if (k->t[k->n - 1] < 1.0f)
        at(k, ms, ms, land);
}

void raga_gamaka(const raga_t *g, int prev, int L, int next, int dur_ms, int depth, int beat_ms, gamaka_t *k)
{
    raga_gamaka_join(g, prev, -1e9f, L, next, dur_ms, depth, beat_ms, k);
}
