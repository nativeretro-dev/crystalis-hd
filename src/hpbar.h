/* Enemy health bars. Only real hits count: damage_seen() in core.c records them as the game applies them.
   An enemy that dies keeps an emptied bar for half a second, so one-hit kills still show. */
static int foe_loc=-1, tall[32];      /* sprite height above each object, measured while clear of the hero */
static void hp_reset(void){ memset(foe,0,sizeof foe); memset(tall,0,sizeof tall); memset(immune,0,sizeof immune); talk_age=99; }
/* boss rooms are listed by the game at PRG $1F95D; the boss is the first thing spawned there (slot 13) */
static int boss_slot(void){
    for(int i=0;i<14;i++) if(ram[0x6c]!=0xff && prg[0x1f95d+i]==ram[0x6c]) return 13;
    return -1;
}
/* The nearest person in reach, or -1. The game treats an object as one when its action ($4A0) is $30. */
static int person_near(void){
    int best=-1, bd=1<<30;
    if(ram[0x41]!=8 || ram[0x620]) return -1;
    for(int i=2;i<32;i++){
        if((ram[0x4a0+i]&0x7f)!=0x30 || (ram[0x380+i]&0x80) || (ram[0x6e0+i]&4)) continue;
        int dx=(ram[0x90+i]<<8|ram[0x70+i])-(ram[0x90]<<8|ram[0x70]), dy=(ram[0xd0+i]*240+ram[0xb0+i])-(ram[0xd0]*240+ram[0xb0]);
        if(abs(dx)<=24 && abs(dy)<=28 && dx*dx+dy*dy<bd){ bd=dx*dx+dy*dy; best=i; }
    }
    return best;
}
/* before each game frame: on a new press beside someone, do what PRG $35508 does to start talking */
static void talk_arm(void){
    static int was; int press=(pad&1)&&!was; was=pad&1;
    talk_who=person_near(); talk_age=talk_who<0?99:0;
    if(!press || talk_who<0) return;
    int i=talk_who;
    ram[0x603]=0x10; ram[0x623]=i; ram[0x643]=i; ram[0x41]=0x11;
    if(!ram[0x5a0+i] && (ram[0x6e0+i]&2)) ram[0x300+i]=(ram[0x300+i]&0xfc)|((ram[0x301]+2)&3);   /* turn to face the hero */
}
/* once per game frame */
static void hp_track(void){
    if(ram[0x6c]!=foe_loc){ hp_reset(); foe_loc=ram[0x6c]; }
    int hx=ram[0x90]<<8|ram[0x70], hy=ram[0xd0]*240+ram[0xb0], vx=shown_x(), vy=shown_y();
    for(int i=0;i<32;i++) if(immune[i]) immune[i]--;
    for(int i=13;i<32;i++){
        int ox_=ram[0x90+i]<<8|ram[0x70+i], oy_=ram[0xd0+i]*240+ram[0xb0+i];
        if((ram[0x420+i]&31) && (abs(ox_-hx)>28 || abs(oy_-hy)>48)){
            int sx=ox_-vx, sy=oy_-vy, top=999;
            for(int s=0;s<64;s++){ int ox=oam[s*4+3]+4, oy=oam[s*4]+1; if(oam[s*4]<0xef && abs(ox-sx)<=12 && oy>=sy-34 && oy<sy && oy<top) top=oy; }
            if(top<999) tall[i]=sy-top;
        }
        if(!foe[i].max) continue;
        foe[i].age++;
        if(foe[i].dead){ memset(&foe[i],0,sizeof foe[i]); continue; }   /* stays where it fell */
        int x=ram[0x90+i]<<8|ram[0x70+i], y=ram[0xd0+i]*240+ram[0xb0+i];
        /* gone, or the slot now holds something else */
        if(ram[0x3c0+i]!=foe[i].now || (foe[i].age>1 && (abs(x-foe[i].x)>40||abs(y-foe[i].y)>40))){ memset(&foe[i],0,sizeof foe[i]); continue; }
        foe[i].x=x; foe[i].y=y;
    }
}

static void rectw(int x,int y,int w,int h,uint32_t c){
    for(int j=y;j<y+h;j++) for(int i=x;i<x+w;i++) if(i>=0&&i<OUTW&&j>=32&&j<748) wide[j*OUTW+i]=c;
}
/* draw on the finished picture */
static void hp_draw(void){
    int status = fb[194*256+100]==0xffffffff && bgsub[200*256+100]==3;
    if(!hd_on || !status || !in_play() || bgsub[24*256+128]==3) return;
    int lift=map_on?LIFT:0, vx=shown_x(), vy=shown_y(), boss=boss_slot();
    for(int i=13;i<32;i++){
        if(i==boss || !foe[i].max) continue;
        int sx=foe[i].x-vx, sy=foe[i].y-vy;
        if(sx<(wide_on?-EXT:8) || sx>(wide_on?256+EXT:248) || sy<8 || sy>192) continue;
        int top=sy-(tall[i] ? tall[i] : 11);
        int cx=(sx+EXT)*4, y=top*4-lift-12, f=foe[i].dead?0:(foe[i].now+1)*56/(foe[i].max+1);
        rectw(cx-30,y,60,10,0xff000000); rectw(cx-28,y+2,56,6,0xff781828);
        rectw(cx-28,y+2,f,6,0xffe83830); rectw(cx-28,y+2,f,2,0xffff8070);
    }
    if(talk_age==0 && talk_who>=0 && talk_who<32){          /* button prompt over the person in reach */
        int i=talk_who, cx=((ram[0x90+i]<<8|ram[0x70+i])-vx+EXT)*4, cy=(ram[0xd0+i]*240+ram[0xb0+i]-vy-(tall[i]&&tall[i]<=22?tall[i]:20))*4-lift-22;
        if(cx>20&&cx<OUTW-20&&cy>50&&cy<730){ cv=wide; cvw=OUTW;
            if(pad_style) button_icon(cx,cy,1);
            else { disc(cx,cy,15,0xffd8d8e8); disc(cx,cy,13,0xff181820); mtext(cx-5,cy-7,"X",2,0xffffffff); }
            cv=hd; cvw=W4; }
    }
    if(boss>=0 && foe[boss].max && !foe[boss].dead){
        int f=(foe[boss].now+1)*600/(foe[boss].max+1);
        cv=wide; cvw=OUTW; box(OUTW/2-328,44,656,66); mtext(OUTW/2-30,56,"BOSS",3,0xfff8d848); cv=hd; cvw=W4;
        rectw(OUTW/2-302,84,604,16,0xff000000); rectw(OUTW/2-300,86,600,12,0xff781828);
        rectw(OUTW/2-300,86,f,12,0xffe83830); rectw(OUTW/2-300,86,f,4,0xffff8070);
    }
}
