/* SPDX-License-Identifier: GPL-3.0-only */
/* ABOUT, the last entry of the SEQ list: what this is, whom it thanks, the disclaimer, and the way to the source. The
 * pages are lines set by hand (tests/scenarios/s37_about.cms: every one fits the screen). */
#define ABOUT_URL "github.com/cindulasai/fm1-carnatic"
/* https://github.com/cindulasai/fm1-carnatic as a QR code, a row a word, the leftmost module the highest bit; a new
 * address needs a new code */
#define QR_N 29
static const uint32_t about_qr[QR_N]={
    0x1FC5577F,0x1054B041,0x1741275D,0x175DEA5D,0x1748935D,0x105BF141,
    0x1FD5557F,0x000E0000,0x1F7AEAAA,0x1FB51F71,0x05443110,0x0F91760A,
    0x09FDC80C,0x151047F1,0x14F3759C,0x008223F2,0x0146FAAC,0x169982F5,
    0x12CC3D74,0x143171C2,0x12F1CBF7,0x001C151F,0x1FDBA75C,0x10425313,
    0x175229F7,0x17559F0F,0x175CF7FE,0x105591AA,0x1FD94E74};

#define ABOUT_LINES 8
static const struct { const char *title,*line[ABOUT_LINES]; } about[]={
    {"FREE FOREVER",{0}},
    {"MY THANK YOU",{
        "Carnatic music has filled my life",
        "since childhood, in concerts",
        "and in film songs.",
        "It has given me so much.",
        "",
        "Now it is my time to give back.",
        "This is my small offering."}},
    {"FOR EVERYONE",{
        "For the young, about to learn.",
        "For elders, and all who love music.",
        "Press GLO for a whole concert.",
        "Touch a few keys and it answers.",
        "",
        "When a concert hall is far away,",
        "let this keep you company."}},
    {"MADE WITH CARE",{
        "Few synths play Carnatic music.",
        "So I gave this one all I had,",
        "with the help of coding agents,",
        "to come close to its sound and soul.",
        "",
        "Nothing in this world is perfect.",
        "A good ear is the judge."}},
    {"THE HOMEWORK",{
        "151 ragas, each with its own",
        "phrases, slides and shakes.",
        "41 varnams, read note by note",
        "from printed notation.",
        "Books and artists came first.",
        "Where no source was found,",
        "SCL says so: BY LIKENESS."}},
    {"A GENTLE NOTE",{
        "A hobby project, for joy and learning.",
        "It may have mistakes. It cannot",
        "replace a guru or a live concert.",
        "Not affiliated with M-VAVE, or with",
        "any artist or organisation.",
        "Shared as is, without warranty,",
        "under the GPL-3.0 license.",
        "Please use it at your own risk."}},
    {"WITH GRATITUDE",{
        "To Carnatic music itself,",
        "to its composers and gurus,",
        "to every artist who sings or plays,",
        "to every listener who keeps it alive,",
        "and to the open-source makers",
        "whose work this stands on.",
        "",
        "Sai Cindula"}},
    {"FORK IT. IMPROVE IT.",{0}},
};
#define ABOUT_PAGES ((int)(sizeof about/sizeof *about))

static void about_turn(int d)
{
    studio.row=(studio.row+ABOUT_PAGES+d%ABOUT_PAGES)%ABOUT_PAGES;
    ann_say(about[studio.row].title,0,ANN_NOW);
}

static void about_heart(int x,int y,int s,uint16_t c)     /* centred on x, its top at y, s pixels a cell */
{
    static const uint16_t rows[]={0x0E38,0x1F7C,0x3FFE,0x3FFE,0x3FFE,0x1FFC,0x0FF8,0x07F0,0x03E0,0x01C0,0x0080};
    for (int j=0;j<11;j++) for (int i=0;i<15;i++)
        if (rows[j]>>(14-i)&1) cv_rect(x+(2*i-15)*s/2,y+j*s,s,s,c);
}

static void about_draw(void)
{
    int p=studio.row, last=p==ABOUT_PAGES-1, t=(int)(ui.last_draw%3600000u);
    int beat=t%1400<160 || (t%1400>=300 && t%1400<430);    /* (a heart's two beats) */
    place(0,0,8,0,0);
    for (int half=0;half<2;half++) {                         /* (the screen in two halves; no text across them) */
        int o=-120*half;
        cv_begin(240,120,ink);
        if (!half) ui_text(120,7,&FONT_C,about[p].title,gold,1);
        if (!p) {
            if (!half) {
                ui_text(120,32,&FONT_B,"OPEN SOURCE     NO AFFILIATION",white,1);
                guide_line(52,ABOUT_URL,mint);
                about_heart(120,beat?77:79,beat?4:3,beat?coral:rose);
            } else {
                ui_text(120,6,&FONT_B,"With love, for the music community",gold,1);
                guide_line(36,"FM1 Carnatic",white);
                guide_line(55,"A concert in your hands",white);
                guide_line(74,"by Sai Cindula",white);
            }
        } else if (last) {
            cv_rect(120-2*(QR_N+8),32+o,4*(QR_N+8),4*(QR_N+8),RGB(255,255,255));   /* (its quiet border: 4 modules) */
            for (int j=0;j<QR_N;j++) for (int i=0;i<QR_N;i++)
                if (about_qr[j]>>(QR_N-1-i)&1) cv_rect(120-2*QR_N+4*i,48+4*j+o,4,4,RGB(0,0,0));
            if (half) {
                guide_line(63,ABOUT_URL,mint);
                ui_text(120,81,&FONT_XS,"SCAN, FORK, AND MAKE IT SING",white,1);
            }
        } else {
            if (!half) {
                cv_rect(60,33,120,1,bronze);
                flower(120,33,gold);
            }
            for (int i=0;i<ABOUT_LINES;i++)
                if (i/4==half && about[p].line[i])
                    guide_line(half?20*(i-4):40+20*i,about[p].line[i],p==ABOUT_PAGES-2 && i==ABOUT_LINES-1?gold:white);
        }
        if (half) {
            for (int i=0;i<ABOUT_PAGES;i++)
                cv_rect(120-6*ABOUT_PAGES+12*i+3,98,6,3,i==p?gold:plum);
            ui_text(120,102,&FONT_XS,"SELECT TURN PAGE     SEQ BACK",cream,1);
        }
        cv_blit(0,120*half);
    }
}
