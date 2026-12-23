/* JRPG-style equip menu, drawn over the paused game. Equipped values as the game stores them:
   $711 sword = id+1, $713 armor = id-$15+1, $714 shield = id-$0D+1, $716 accessory = id-$1C. */
enum { MCAT=7, ITEMS=4, MAGIC=5, ORBS=6 };
enum { SAVE=MCAT, LOAD, OPTIONS, ENDGAME, MALL };          /* the last four are the icons along the bottom */                   /* entries below the equipment ones */
enum { DO_QUIT=1, DO_SAVE=10, DO_LOAD=20, DO_SIZE=30, DO_OPT=50 };       /* plus the slot (1-3) or sizes[] entry */
static int menu_sure;                                          /* slot waiting for a second press to be replaced */
static int menu_do; static const char*menu_note="";          /* work for the main loop, and its answer */
static int menu_on, mcat, mrow, msub;      /* msub: 0 choosing a category, 1 inside it */
/* blk = the game's inventory block: items at $6430+off, chosen slot remembered at $6428+blk.
   Value stored in addr = item id - base. Items and magic share $715, the Z (NES B) button. */
static const struct { const char*name; int addr, blk, off, len, base; } cats[MCAT]={
    {"SWORDS",0x711,0,0,4,-1}, {"ARMOR",0x713,1,4,4,0x14}, {"SHIELDS",0x714,2,8,4,0x0c},
    {"ACCESSORY",0x716,5,24,8,0x1c}, {"ITEMS",0x715,4,16,8,0x1c}, {"MAGIC",0x715,6,32,8,0x1c}, {"ORBS",0x718,3,12,4,0}};

static const char *item_name(int id){
    const char *p=(const char*)prg+0x28e81; while(id--) p+=strlen(p)+1; return p;
}
static int item_at(int c,int slot){ return wram[0x430+cats[c].off+slot]; }
/* rows of a list: -1 = none, then the filled inventory slots */
static int list(int c,int*v){
    int n=0; if(c) v[n++]=-1;           /* a sword cannot be removed, the rest can */
    for(int i=0;i<cats[c].len;i++) if(item_at(c,i)!=0xff) v[n++]=i;
    return n;
}
static int value_of(int c,int slot){
    if(slot<0) return 0;
    if(c==ORBS){ int k=item_at(c,slot)-5; return k/2+1+4*(k&1); }
    return item_at(c,slot)-cats[c].base;
}
static int row_equipped(int c,int*v,int n){
    int cur=ram[cats[c].addr], sel=wram[0x428+cats[c].blk];
    for(int i=0;i<n;i++) if(v[i]>=0 && v[i]==sel && value_of(c,v[i])==cur) return i;
    for(int i=0;i<n;i++) if(value_of(c,v[i])==cur) return i;
    return -1;
}
/* attack and defense exactly as the game's routine at $C008 computes them */
static void stats(int sw,int ar,int sh,int ac,int*atk,int*da,int*ds){
    int l=ram[0x421];
    *atk=(ac==0x0e?l*2:l)+prg[0x34bd2+sw]; *da=(ac==0x10?l*2:l)+prg[0x34bc0+ar]; *ds=(ac==0x14?l*2:l)+prg[0x34bc9+sh];
}
/* maximum charge level, as the game's routine at $D9D8: equipped bracelet 2, equipped ball 1,
   otherwise 1 if that element's bracelet is owned, else 0 */
static int charge_level(void){
    int sw=ram[0x711], orb=ram[0x718];
    if(!sw) return 0;
    if(orb && ((orb-1)&3)==sw-1) return (orb-1)&0x0c ? 2 : 1;
    int it=wram[0x43b+sw];
    return it==0xff || (it&1) ? 0 : 1;
}
static void equip(int c,int slot){
    if(slot<0 && (c==ITEMS||c==MAGIC) && ram[0x715] && (ram[0x715]+0x1c>=0x41)!=(c==MAGIC)) return;
    ram[cats[c].addr]=value_of(c,slot);
    if(c==ITEMS||c==MAGIC) wram[0x428+cats[ITEMS].blk]=wram[0x428+cats[MAGIC].blk]=0xff;
    wram[0x428+cats[c].blk]=slot<0?0xff:slot;
    int a,da,ds; stats(ram[0x711],ram[0x713],ram[0x714],ram[0x716],&a,&da,&ds);
    ram[0x3e1]=a; ram[0x401]=da; ram[0x400]=ds;
    ram[0x3e2]=prg[0x34bd2+ram[0x711]]; ram[0x502]=prg[0x35c66+ram[0x711]];    /* sword element */
    ram[0x719]=charge_level();
}
static int in_play(void){ return ram[0x41]==8 && fb[194*256+100]==0xffffffff && bgsub[24*256+128]!=3; }
static void swap_sword(int dir){
    int v[10], n=list(0,v), cur;
    if(!in_play() || (pad&2) || !n) return;            /* not in menus or while charging */
    cur=row_equipped(0,v,n);
    equip(0,v[cur<0 ? 0 : (cur+dir+n)%n]);
}

/* 5x7 font; cv/cvw = the canvas being drawn on (game picture or side panel) */
static uint32_t *cv=hd; static int cvw=W4;
static void mtext(int x,int y,const char*s,int z,uint32_t c){
    static const char set[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789':-/>+<.";
    static const char *g[]={"EHHVHHH","UHHUHHU","EHGGGHE","UHHHHHU","VGGUGGV","VGGUGGG","EHGNHHF","HHHVHHH","E44444E","1111HHE","HIKOKIH","GGGGGGV","HRLLHHH","HHPLJHH","EHHHHHE","UHHUGGG","EHHHLID","UHHUKIH","FGGE11U","V444444","HHHHHHE","HHHHHA4","HHHLLRH","HHA4AHH","HHA4444","V1248GV",
        "EHJLPHE","4C4444E","EH1248V","V2421HE","26AIV22","VGU11HE","68GUHHE","V124888","EHHEHHE","EHHF12C",
        "4480000","0CC0CC0","000V000","1122488","8421248","044V440","1248421","0000004"};
    for(;*s;s++,x+=6*z){
        int ch=*s>='a'&&*s<='z' ? *s-32 : *s; const char*p=strchr(set,ch); if(!p||!ch) continue;
        for(int row=0;row<7;row++){ int d=g[p-set][row], bits=d<='9'?d-'0':d-'A'+10;
            for(int col=0;col<5;col++) if(bits>>(4-col)&1)
                for(int j=0;j<z;j++) for(int i=0;i<z;i++){ int px=x+col*z+i, py=y+row*z+j;
                    cv[(py+z/2+1)*cvw+px+z/2+1]=0xff000018; cv[py*cvw+px]=c; } }
    }
}
static void box(int x,int y,int w,int h){
    for(int j=0;j<h;j++) for(int i=0;i<w;i++){
        int e=i<j?i:j; if(w-1-i<e) e=w-1-i; if(h-1-j<e) e=h-1-j;
        int b=200-j*90/h;
        cv[(y+j)*cvw+x+i]= e<2?0xff101020 : e<7?0xffd8d8ec : e<9?0xff101020 : 0xff000000|(b/6)<<16|(b/4)<<8|b;
    }
}
/* what the player last used: 0 keyboard, 1 Xbox or generic, 2 PlayStation, 3 Nintendo */
static int pad_style;
static void dot(int x,int y,uint32_t c){ if(x>=0&&x<cvw&&y>=0&&y<960) cv[y*cvw+x]=c; }
static void disc(int cx,int cy,int r,uint32_t c){ for(int y=-r;y<=r;y++) for(int x=-r;x<=r;x++) if(x*x+y*y<=r*r) dot(cx+x,cy+y,c); }
/* a round face button. east: the right-hand button, otherwise the bottom one */
static void button_icon(int cx,int cy,int east){
    disc(cx,cy,15,0xffd8d8e8); disc(cx,cy,13,0xff181820);
    if(pad_style==2){                                   /* PlayStation: circle or cross */
        if(east){ disc(cx,cy,8,0xffff6068); disc(cx,cy,5,0xff181820); }
        else for(int i=-7;i<=7;i++) for(int k=0;k<3;k++){ dot(cx+i+k-1,cy+i,0xff78a8ff); dot(cx+i+k-1,cy-i,0xff78a8ff); }
        return;
    }
    const char*t = pad_style==3 ? (east?"A":"B") : (east?"B":"A");
    uint32_t c = pad_style==3 ? 0xffffffff : east ? 0xffff5858 : 0xff60e070;
    mtext(cx-5,cy-7,t,2,c);
}
static void dpad_icon(int cx,int cy,int vertical){      /* the pair of directions in use is lit */
    uint32_t on=0xfff8d848, off=0xff808098;
    for(int y=-14;y<=14;y++) for(int x=-14;x<=14;x++){ int h=abs(y)<=4, v=abs(x)<=4; if(!h&&!v) continue;
        int lit = vertical ? v&&abs(y)>4 : h&&abs(x)>4; dot(cx+x,cy+y,lit?on:off); }
}
static void menu_help(void){
    uint32_t w=0xffffffff; const char*ok=!msub?"OPEN":mcat<MCAT?"EQUIP":"SELECT", *back=msub?"BACK":"CLOSE";
    if(!pad_style){ char h[80]; snprintf(h,sizeof h,"%s: PICK   X: %s   Z: %s",!msub&&mcat>=SAVE?"ARROWS":"UP/DOWN",ok,back); mtext(70,589,h,2,w); return; }
    int confirm_east = pad_style==3;                    /* A is on the right on Nintendo pads */
    dpad_icon(90,600,1);  mtext(116,593,"PICK",2,w);
    button_icon(520,600,confirm_east);  mtext(546,593,ok,2,w);
    button_icon(720,600,!confirm_east); mtext(746,593,back,2,w);
}
static int sys_rows(int c){ return c==OPTIONS?7:c==ENDGAME?2:SLOTS; }
static void cat_draw(void){
    box(40,56,270,364); mtext(70,74,"MENU",4,0xfff8d848);
    for(int c=0;c<MCAT;c++){ int y=122+c*30;
        mtext(92,y,cats[c].name,3,c==mcat?(msub?0xfff8d848:0xffffffff):0xff8890c0);
        if(c==mcat&&!msub) mtext(66,y,">",3,0xfff8d848); }
}
static void block(int x,int y,int w,int h,uint32_t c){ for(int j=0;j<h;j++) for(int i=0;i<w;i++) cv[(y+j)*cvw+x+i]=c; }
/* 64x64 pictures: a floppy disk, a folder giving up a page, a gear, and a door with the way out */
static void bar_icon(int k,int x,int y){
    uint32_t ink=0xff101020, white=0xfff0f0f8;
    if(k==0){ block(x+4,y+4,56,56,ink); block(x+8,y+8,48,48,0xff58a0ff); block(x+18,y+8,28,18,0xffc8c8d8); block(x+34,y+11,7,12,ink);
        block(x+14,y+34,36,22,white); for(int i=0;i<3;i++) block(x+19,y+39+i*6,26,2,0xff8890a8); }
    else if(k==1){ block(x+6,y+12,24,10,ink); block(x+4,y+18,56,42,ink); block(x+8,y+16,18,6,0xffc89828); block(x+8,y+22,48,34,0xffc89828);
        block(x+18,y+6,28,30,ink); block(x+21,y+9,22,27,white); for(int i=0;i<3;i++) block(x+25,y+14+i*6,14,2,0xff8890a8);
        block(x+4,y+32,56,28,ink); block(x+8,y+36,48,20,0xfff8d848); }
    else if(k==2){ for(int j=0;j<64;j++) for(int i=0;i<64;i++){
            float dx=i-31.5f, dy=j-31.5f, q=sqrtf(dx*dx+dy*dy), tooth=cosf(atan2f(dy,dx)*8);
            float rim=tooth>0.25f?30:22;
            if(q<=rim && q>=8) cv[(y+j)*cvw+x+i]= q>rim-3||q<11 ? ink : 0xffc8c8d8; } }
    else { block(x+6,y+2,36,62,ink); block(x+10,y+6,28,54,0xffb06830); block(x+30,y+32,5,6,0xfff8d848);
        block(x+26,y+22,24,20,ink); block(x+22,y+28,30,8,0xffff6060);
        for(int i=0;i<15;i++) block(x+48+i,y+17+i,1,30-2*i,0xffff6060); }
}
static void bar_draw(void){
    static const char*name[4]={"SAVE","LOAD","OPTIONS","EXIT"};
    box(40,642,944,98);
    for(int k=0;k<4;k++){ int x=78+k*232, on=mcat==SAVE+k;
        if(on){ block(x-20,654,220,74,0xfff8d848); block(x-17,657,214,68,0xff2838a0); }
        bar_icon(k,x-10,659); mtext(x+70,681,name[k],3,on?0xffffffff:0xff9098d0); }
}
/* "NO DAMAGE", "REGULAR", "1.5X"... for row 1 attack, 2 exp, 3 damage taken */
static void mod_label(int row,char*v,int n){
    int p=row==2?pct_atk[mod_atk]:row==3?pct_xp[mod_xp]:pct_dmg[mod_dmg];
    if(!p) snprintf(v,n,"%s",row==3?"NO EXP":"NO DAMAGE");
    else if(p==100) snprintf(v,n,"REGULAR");
    else if(p%100==0) snprintf(v,n,"%dX",p/100);
    else if(p%10==0) snprintf(v,n,"%d.%dX",p/100,p%100/10);
    else snprintf(v,n,"%d.%02dX",p/100,p%100);
}
static void sys_draw(void){
    static const char*quit[2]={"NO, KEEP PLAYING","YES, EXIT GAME"};
    static const char*head[4]={"SAVE","LOAD","OPTIONS","EXIT?"};
    cat_draw(); box(318,56,666,496); mtext(350,78,head[mcat-MCAT],4,0xffffffff);
    int slots=mcat==SAVE||mcat==LOAD;
    if(mcat==OPTIONS){ block(380,222,584,32,0xff2a3a90); block(380,222,6,32,0xfff8d848); mtext(398,226,"MODIFIERS",3,0xfff8d848); }      /* a heading over attack, exp, damage... */
    for(int i=0;i<sys_rows(mcat);i++){ int ind=mcat==OPTIONS&&i>=2?32:0, y=140+i*44+(mcat==OPTIONS&&i>=2?54:0);
        uint32_t c=!msub?0xff7078b0:i==mrow?0xffffffff:0xffa8b0e0;
        if(mcat==OPTIONS){
            static const char*lab[7]={"WINDOWED","RESOLUTION","ATTACK","EXP","DAMAGE TAKEN","ONE HIT DEATH","CHARGE DELAY"};
            char v[24]; if(i==1) snprintf(v,sizeof v,"%s",sizes[res].name); else if(i==5) snprintf(v,sizeof v,"%s",mod_ohd?"ON":"OFF"); else if(i==6) snprintf(v,sizeof v,"%d.%d S",mod_chg/10,mod_chg%10); else mod_label(i,v,sizeof v);
            mtext(392+ind,y,lab[i],3,c);
            int on=msub&&i==mrow, x=700;
            if(i==0){                           /* a check box: windowed at 1080p, or the whole screen */
                block(x,y+1,22,22,0xff101028); block(x+2,y+3,18,18,on?0xff5868c8:0xff3848a0);
                if(windowed){ for(int q=0;q<14;q++){ block(x+4+q,y+5+q,3,3,0xff70e870); block(x+4+q,y+17-q,3,3,0xff70e870); } }
                mtext(x+36,y,windowed?"ON":"OFF",3,c); continue; }
            if(i==6){                          /* a slider: 0 to 1 second */
                x=840; int tx=672, tw=150; block(tx,y+9,tw,6,0xff101028); block(tx+1,y+10,tw-2,4,0xff3848a0);
                block(tx+1,y+10,(tw-2)*mod_chg/10,4,mod_chg==3?0xffa8b0e0:0xff70e870);
                int hx=tx+(tw-12)*mod_chg/10; block(hx,y+1,12,22,0xff101028); block(hx+2,y+3,8,18,on?0xffffffff:0xffc8c8e0);
                mtext(x,y,v,3,c); continue; }
            mtext(x,y,v,3,i>1&&((i==2&&mod_atk!=1)||(i==3&&mod_xp!=1)||(i==4&&mod_dmg!=4)||(i==5&&mod_ohd))?0xff70e870:c);
            if(on){ mtext(x-30,y,"<",3,0xfff8d848); mtext(x+(int)strlen(v)*18+10,y,">",3,0xfff8d848); }
        }
        else if(slots) mtext(384,y+3,slot_text[i],2,c); else mtext(392,y,quit[i],3,c);
        if(msub&&i==mrow) mtext(356+ind,y,">",3,0xfff8d848); }
    box(40,428,270,124);
    if(slots){ mtext(64,452,menu_note,2,0xff70e870);
        if(menu_sure){ mtext(64,484,"AGAIN TO REPLACE",2,0xffff6060); } else mtext(64,516,"3 SAVE SLOTS",2,0xffffffff); }
    else if(mcat==OPTIONS){ mtext(64,448,"LEFT/RIGHT:",2,0xffffffff); mtext(64,472,"CHANGE",2,0xffffffff); mtext(64,504,"GREEN: NOT NORMAL",2,0xff70e870); }
    else { mtext(64,460,"SAVE FIRST TO",2,0xffffffff); mtext(64,490,"KEEP YOUR SPOT",2,0xffffffff); }
    box(40,564,944,72); menu_help(); bar_draw();
}
static void menu_draw(void){
    if(mcat>=MCAT){ sys_draw(); return; }
    int v[10], n=list(mcat,v), on=row_equipped(mcat,v,n); char t[48];
    if(mrow>=n) mrow=n?n-1:0;
    cat_draw();
    box(318,56,666,496); mtext(350,78,cats[mcat].name,4,0xffffffff);
    for(int i=0;i<n;i++){
        int y=140+i*44;
        mtext(392,y,v[i]<0?"- NONE -":item_name(item_at(mcat,v[i])),3,i==on?0xff70e870:!msub?0xff7078b0:i==mrow?0xffffffff:0xffa8b0e0);
        if(msub&&i==mrow) mtext(356,y,">",3,0xfff8d848);
    }
    if(!n) mtext(356,140,"NOTHING YET",3,0xff8890c0);
    /* stats now, and what the highlighted item would change them to */
    box(40,428,270,124);
    if(mcat==ORBS){
        static const char*el[5]={"NONE","WIND","FIRE","WATER","THUNDER"};
        int w=msub&&n&&v[mrow]>=0 ? (value_of(mcat,v[mrow])-1)%4+1 : 0, sw=ram[0x711];
        mtext(64,442,"SWORD",3,0xfff8d848); mtext(64,472,sw<5?el[sw]:"CRYSTALIS",3,0xffffffff);
        if(w){ snprintf(t,sizeof t,"FOR %s SWORD",el[w]); mtext(64,512,t,2,w==sw?0xff70e870:0xffff6060); }
    } else if(mcat>=ITEMS){
        mtext(64,442,"LIFE",3,0xfff8d848); snprintf(t,sizeof t,"%d/%d",ram[0x3c1],ram[0x3c0]); mtext(146,442,t,3,0xffffffff);
        mtext(64,478,"MP",3,0xfff8d848); snprintf(t,sizeof t,"%d/%d",ram[0x708],ram[0x709]); mtext(146,478,t,3,0xffffffff);
        mtext(64,508,"X: PUT ON Z",2,0xffffffff); mtext(64,526,"Z IN GAME: USE",2,0xffffffff);
    } else {
    int eq[4]={ram[0x711],ram[0x713],ram[0x714],ram[0x716]}, a,da,ds,a2,da2,ds2;
    stats(eq[0],eq[1],eq[2],eq[3],&a,&da,&ds); if(msub&&n) eq[mcat]=value_of(mcat,v[mrow]); stats(eq[0],eq[1],eq[2],eq[3],&a2,&da2,&ds2);
    const char*lab[3]={"ATTACK","ARMOR","SHIELD"}; int now[3]={a,da,ds}, then[3]={a2,da2,ds2};
    for(int i=0;i<3;i++){ int y=442+i*36;
        mtext(64,y,lab[i],3,0xfff8d848); snprintf(t,sizeof t,"%d",now[i]); mtext(182,y,t,3,0xffffffff);
        if(then[i]!=now[i]){ snprintf(t,sizeof t,">%d",then[i]); mtext(228,y,t,3,then[i]>now[i]?0xff70e870:0xffff6060); } }
    }
    box(40,564,944,72); menu_help(); bar_draw();
}
/* k: NES pad bits newly pressed. Bit 0 confirms, bit 1 goes back. */
static void menu_input(int k){
    int v[10], n=mcat<MCAT?list(mcat,v):0;
    if(k&(16|32|2|64)){ menu_note=""; menu_sure=0; }
    if(!msub){
        if(k&2){ menu_on=0; return; }
        if(k&16) mcat=(mcat+MALL-1)%MALL;
        if(k&32) mcat=(mcat+1)%MALL;
        if(mcat>=SAVE){                       /* along the icons, left and right move too */
            if(k&64) mcat=mcat==SAVE?ENDGAME:mcat-1;
            if(k&128) mcat=mcat==ENDGAME?SAVE:mcat+1;
            if(k&1){ msub=1; mrow=0; } else if(k&(16|32|64|128)) mrow=0;
            return; }
        if(mcat>=MCAT){ if(k&(1|128)){ msub=1; mrow=0; } else if(k&(16|32)) mrow=0; return; }
        if(k&(1|128)){ n=list(mcat,v); if(n){ int on=row_equipped(mcat,v,n); msub=1; mrow=on>=0&&on<n?on:0; } }
        else if(k&(16|32)) mrow=0;
        return;
    }
    if(mcat==OPTIONS && !(k&2)){            /* left and right change the value of the row */
        if(k&16) mrow=(mrow+6)%7;
        if(k&32) mrow=(mrow+1)%7;
        int d=(k&(1|128))?1:(k&64)?-1:0; if(!d) return;
        if(mrow==0) menu_do=DO_SIZE+9;                      /* the window box: on or off */
        else if(mrow==1){ int n=res; do n=(n+d+6)%6; while(!res_ok(n)); menu_do=DO_SIZE+n; }
        else if(mrow==5){ mod_ohd=!mod_ohd; menu_do=DO_OPT; }
        else if(mrow==6){ int n=mod_chg+d; mod_chg=n<0?0:n>10?10:n; menu_do=DO_OPT; }
        else { if(mrow==2) mod_atk=(mod_atk+d+6)%6; else if(mrow==3) mod_xp=(mod_xp+d+7)%7; else mod_dmg=(mod_dmg+d+7)%7; menu_do=DO_OPT; }
        return; }
    if(k&(2|64)){ msub=0; mrow=0; return; }
    if(mcat>=MCAT){
        n=sys_rows(mcat);
        if(k&16) mrow=(mrow+n-1)%n;
        if(k&32) mrow=(mrow+1)%n;
        if(!(k&1)) return;
        if(mcat==SAVE){
            if(slot_used(mrow+1) && menu_sure!=mrow+1){ menu_sure=mrow+1; menu_note=""; }
            else { menu_sure=0; menu_do=DO_SAVE+mrow+1; } }
        else if(mcat==LOAD){ if(slot_used(mrow+1)) menu_do=DO_LOAD+mrow+1; else menu_note="EMPTY SLOT"; }
        else if(mcat==OPTIONS) return;
        else if(mrow) menu_do=DO_QUIT;
        else { msub=0; mrow=0; }
        return;
    }
    if(mrow>=n) mrow=n?n-1:0;
    if((k&16)&&n) mrow=(mrow+n-1)%n;
    if((k&32)&&n) mrow=(mrow+1)%n;
    if((k&1)&&n) equip(mcat,v[mrow]);
}
