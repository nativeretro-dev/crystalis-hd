/* Lighting and combat effects, drawn on the playfield of the finished wide picture. */
static int light_mode, fx_on=1;          /* light: 0 auto (torch in black-backed areas), 1 torch, 2 off */
static struct { int x,y,n,age,kind; } num[16];                   /* floating damage numbers, world position */
static struct { float x,y,dx,dy; int age; uint32_t c; } spark[128];
static int sw_age=99, sw_dir=3, shake, last_hp=-1, last_b, fx_loc=-1; static unsigned fx_t;
static uint8_t cloud[512*512];
static const uint32_t elem[6]={0xffffffff,0xff90ff90,0xffff8040,0xff60c8ff,0xfffff060,0xffe0a0ff};

static struct { int slot, t; } react[8];                        /* hit reactions in progress */
static void fx_reset(void){ memset(react,0,sizeof react); nflash=0; memset(num,0,sizeof num); memset(spark,0,sizeof spark); hitn=0; sw_age=99; shake=0; last_hp=-1; }
static void add_num(int x,int y,int n,int kind){
    static int at; num[at&15].x=x; num[at&15].y=y; num[at&15].n=n; num[at&15].age=1; num[at&15].kind=kind; at++;
}
static void burst(int x,int y,uint32_t c,int count){
    static int at;
    for(int i=0;i<count;i++,at++){ float a=(rand()%628)/100.f, v=0.5f+(rand()%100)/60.f;
        spark[at&127].x=x; spark[at&127].y=y; spark[at&127].dx=cosf(a)*v; spark[at&127].dy=sinf(a)*v-0.4f; spark[at&127].age=1; spark[at&127].c=c; }
}
/* The hero's thrust: object 2 is the sword's hit area ($4C/$10), and sprite tiles $52-$59 are the blade.
   swing_arm() runs before a game frame to hide that blade, swing_track() after it to animate ours. */
static void swing_arm(void){
    blade_n=blade_x=blade_y=0;
    blade_off = fx_on && hd_on && ram[0x41]==8 && ram[0x302]==0x4c && ram[0x4a2]==0x10;
    if(blade_off){ swing_hx=(ram[0x90]<<8|ram[0x70])-shown_x(); swing_hy=ram[0xd0]*240+ram[0xb0]-shown_y(); }
}
static void swing_track(void){
    if(!blade_n){ swing_t=-1; return; }
    if(++swing_t==0){ int bx=blade_x/blade_n, by=blade_y/blade_n; swing_dir = bx<-10?2 : bx>10?3 : by<-20?0 : 1; }
}
/* before each game frame */
static void dress_arm(void){
    dress = hd_on && ram[0x711]<6 ? ram[0x711] : 0;
    dress_x=(ram[0x90]<<8|ram[0x70])-shown_x(); dress_y=ram[0xd0]*240+ram[0xb0]-shown_y();
}
/* before each game frame: tell the sprite renderer which enemies are reacting */
static void hit_arm(void){
    nflash=0;
    for(int i=0;i<8;i++) if(react[i].t){ int s=react[i].slot; react[i].t--;
        if(!fx_on || !hd_on) continue;
        flash_x[nflash]=(ram[0x90+s]<<8|ram[0x70+s])-shown_x(); flash_y[nflash]=ram[0xd0+s]*240+ram[0xb0+s]-shown_y(); flash_t[nflash]=react[i].t; nflash++; }
}
/* once per game frame */
static void fx_tick(void){
    fx_t++;
    if(ram[0x6c]!=fx_loc){ fx_reset(); fx_loc=ram[0x6c]; }
    int hx=ram[0x90]<<8|ram[0x70], hy=ram[0xd0]*240+ram[0xb0], sw=ram[0x711]<6?ram[0x711]:0;
    for(int i=0;i<hitn;i++){
        burst(hits[i].x,hits[i].y-8,elem[sw],hits[i].killed?22:10);
        if(boss_slot()==hits[i].slot) shake=10;
        { static int at; react[at&7].slot=hits[i].slot; react[at&7].t=16; at++; }
    }
    hitn=0;
    { static int last_xp=-1; int xp=ram[0x704]|ram[0x705]<<8;
      if(xp_pop>=0){ add_num(hx+36,hy+4,xp_pop,3); }
      else if(last_xp>=0 && xp>last_xp && ram[0x41]==8) add_num(hx+36,hy+4,xp-last_xp,3);     /* exp from somewhere else */
      xp_pop=-1; last_xp=xp; }
    int hp=ram[0x3c1];
    if(ram[0x41]==8 && last_hp>=0 && hp<last_hp){ add_num(hx,hy-28,last_hp-hp,2); burst(hx,hy-10,0xffff4040,8); }
    last_hp=ram[0x41]==8?hp:-1;
    /* sword trail: the swing starts when Z (NES B) goes down, in the last direction held */
    if(pad&16) sw_dir=0; else if(pad&32) sw_dir=1; else if(pad&64) sw_dir=2; else if(pad&128) sw_dir=3;
    if((pad&2) && !last_b && sw && ram[0x41]==8) sw_age=0;
    last_b=pad&2; sw_age++; if(shake) shake--;
    for(int i=0;i<16;i++) if(num[i].age && ++num[i].age>45) num[i].age=0;
    for(int i=0;i<128;i++) if(spark[i].age){ spark[i].x+=spark[i].dx; spark[i].y+=spark[i].dy; spark[i].dy+=0.08f; if(++spark[i].age>24) spark[i].age=0; }
}

static void add_px(int x,int y,uint32_t c,int a,int bottom){       /* additive light */
    if(x<0||x>=OUTW||y<32||y>=bottom) return;
    uint32_t d=wide[y*OUTW+x]; int r=(d>>16&255)+((c>>16&255)*a>>8), g=(d>>8&255)+((c>>8&255)*a>>8), b=(d&255)+((c&255)*a>>8);
    wide[y*OUTW+x]=0xff000000|(r>255?255:r)<<16|(g>255?255:g)<<8|(b>255?255:b);
}
static void mix_px(int x,int y,uint32_t c,int a,int bottom){      /* paint over, keeping the colour true */
    if(x<0||x>=OUTW||y<32||y>=bottom) return;
    if(a>255) a=255;
    uint32_t d=wide[y*OUTW+x];
    int r=(d>>16&255)+(((int)(c>>16&255)-(int)(d>>16&255))*a>>8), g=(d>>8&255)+(((int)(c>>8&255)-(int)(d>>8&255))*a>>8), b=(d&255)+(((int)(c&255)-(int)(d&255))*a>>8);
    wide[y*OUTW+x]=0xff000000|r<<16|g<<8|b;
}
/* A rim around the hero (pale) and each enemy (red), drawn after the lighting, so they stand out on any
   ground or in the dark. */
static void rim_draw(void){
    int status = fb[194*256+100]==0xffffffff && bgsub[200*256+100]==3;
    if(!hd_on || !status || !in_play() || bgsub[24*256+128]==3) return;
    int lift=map_on?LIFT:0;
    static const int nx[4]={-1,1,0,0}, ny[4]={0,0,-1,1};
    static const uint32_t col[3]={0,0xfff4f4ff,0xffff3830};
    for(int y=1;y<191;y++) for(int x=1;x<RIMW-1;x++){
        if(mark[y*RIMW+x]) continue;
        for(int d=0;d<4;d++){
            int k=mark[(y+ny[d])*RIMW+x+nx[d]]; if(!k) continue;
            int x0=x*4+(nx[d]>0), y0=y*4-lift+(ny[d]>0), w=nx[d]?3:4, h=ny[d]?3:4;   /* the 3 pixels beside them */
            for(int j=y0;j<y0+h;j++) for(int i=x0;i<x0+w;i++) if(j>=32&&j<768-lift) wide[j*OUTW+i]=col[k];
        }
    }
}
/* before each game frame: where the enemies are (objects with a level that are not people) */
static void mob_arm(void){
    int vx=shown_x(), vy=shown_y(); nmob=0;
    for(int i=13;i<32;i++){
        if(!(ram[0x420+i]&31) || (ram[0x4a0+i]&0x7f)==0x30) continue;
        mob_x[nmob]=(ram[0x90+i]<<8|ram[0x70+i])-vx; mob_y[nmob]=ram[0xd0+i]*240+ram[0xb0+i]-vy; nmob++;
    }
}
static void fx_draw(void){
    int status = fb[194*256+100]==0xffffffff && bgsub[200*256+100]==3;
    if(!hd_on || !status || !in_play() || bgsub[24*256+128]==3) return;
    int lift=map_on?LIFT:0, bottom=768-lift, vx=shown_x(), vy=shown_y();
    int hx=((ram[0x90]<<8|ram[0x70])-vx+EXT)*4, hy=(ram[0xd0]*240+ram[0xb0]-vy-10)*4-lift;
    int sw=ram[0x711]<6?ram[0x711]:0, inside=ram[0x6c]>=0xc0;
    int torch = light_mode==1 || (light_mode==0 && (pal[0]&63)==0x0f && !inside);
    int sun = light_mode!=2 && !torch && !inside;
    static int ready; if(!ready){ ready=1;                        /* smooth, tiling cloud shapes */
        for(int y=0;y<512;y++) for(int x=0;x<512;x++){ float k=6.2831853f/512;
            float v=sinf(x*k*2+sinf(y*k*3)*2)+sinf(y*k*3+sinf(x*k*2)*2)+0.5f*sinf((x+y)*k*5);
            v=(v-0.7f)*0.9f; cloud[y*512+x]=v<0?0:v>1?255:(int)(v*255); } }
    if(torch || sun){
        int flick=(int)(sinf(fx_t*0.21f)*6+sinf(fx_t*0.53f)*4);
        #pragma omp parallel for schedule(static) num_threads(8)
        for(int y=32;y<bottom;y++){ uint32_t*row=wide+y*OUTW;
            for(int x=0;x<OUTW;x++){
                uint32_t d=row[x]; int r=d>>16&255, g=d>>8&255, b=d&255;
                if(torch){
                    int dx=x-hx, dy=y-hy; float q=sqrtf((float)dx*dx+(float)dy*dy);
                    float f=(440+flick*3-q)/300; f=f<0?0:f>1?1:f;                 /* 1 near the hero, 0 far */
                    int lr=40+(int)(f*232), lg=40+(int)(f*214), lb=70+(int)(f*160);
                    r=r*lr>>8; g=g*lg>>8; b=b*lb>>8;
                } else {
                    int u=(x/4+vx+(int)(fx_t/3))&511, v=(y/4+vy+(int)(fx_t/7))&511;
                    int s=256-(cloud[v*512+u]*62>>8);
                    int warm=(OUTW-x+960-y)>>7;                                   /* sun from the upper left */
                    r=(r*s>>8)+(r*warm>>8); g=(g*s>>8)+(g*warm>>9); b=b*(s+(cloud[v*512+u]>>5))>>8;
                }
                row[x]=0xff000000|(r>255?255:r)<<16|(g>255?255:g)<<8|(b>255?255:b);
            }
        }
    }
    /* glow around the hero while the sword charges */
    if(light_mode!=2 && sw && ram[0x6c0]){ int c=ram[0x6c0]>24?24:ram[0x6c0], rad=40+c*3, a=50+c*5+(fx_t&8?20:0);
        for(int j=-rad;j<=rad;j++) for(int i=-rad;i<=rad;i++){ int q=i*i+j*j; if(q<rad*rad) add_px(hx+i,hy+j,elem[sw],a*(rad*rad-q)/(rad*rad),bottom); } }
    if(!fx_on) return;
    if(swing_t>=0 && sw){                       /* a rapier swept through an arc, in the held sword's two colours */
        static const float face[4]={-1.5708f,1.5708f,3.14159f,0};
        float base=face[swing_dir], t=swing_t/6.f; if(t>1) t=1;
        float e=1-(1-t)*(1-t)*(1-t);                              /* fast start, soft landing */
        float turn=swing_dir==2?-1:1, ang=base+turn*(-1.45f+e*1.9f), from=base-turn*1.45f;
        int px=((ram[0x90]<<8|ram[0x70])-vx+EXT)*4, py=(ram[0xd0]*240+ram[0xb0]-vy-9)*4-lift;
        uint32_t blade=0xff000000|rgb[dress_blade[sw]], hilt=0xff000000|rgb[dress_cloth[sw]];
        /* a thin streak where the tip has just been */
        for(int k=1;k<=40;k++){ float a=ang-(ang-from)*k/40.f; int al=(41-k)*(swing_t<8?5:2);
            for(int rr=82;rr<=100;rr+=3){ int x=px+(int)(cosf(a)*rr), y=py+(int)(sinf(a)*rr);
                for(int m=0;m<16;m++) mix_px(x+(m&3),y+(m>>2),rr>92?blade:hilt,al*(rr-78)/26,bottom); } }
        /* the sword, in 4x4 blocks to match the pixel art */
        float c=cosf(ang), sn=sinf(ang);
        for(int y=(py-116)&~3;y<py+116;y+=4) for(int x=(px-116)&~3;x<px+116;x+=4){
            float dx=x+2-px, dy=y+2-py, al=dx*c+dy*sn, ac=fabsf(dy*c-dx*sn);
            uint32_t col=0;
            if(al>=36&&al<42&&ac<9) col=hilt;                             /* small guard */
            else if(al>=22&&al<36&&ac<2.9f) col=hilt;                     /* grip */
            else if(al>=42&&al<106&&ac<2.9f) col=al>98?0xffffffff:blade;  /* blade, bright point */
            else if((al>=20&&al<108&&ac<6)||(al>=34&&al<44&&ac<12)) col=0xff181028;   /* outline */
            if(col) for(int m=0;m<16;m++){ int X_=x+(m&3), Y_=y+(m>>2); if(X_>=0&&X_<OUTW&&Y_>=32&&Y_<bottom) wide[Y_*OUTW+X_]=col; }
        }
    }
    for(int k=0;k<8;k++) if(react[k].t>6){            /* impact ring spreading from the enemy */
        int s=react[k].slot, age=16-react[k].t, rad=14+age*5, a=255-age*24;
        int cx=((ram[0x90+s]<<8|ram[0x70+s])-vx+EXT)*4, cy=(ram[0xd0+s]*240+ram[0xb0+s]-vy-8)*4-lift;
        for(int y=-rad-6;y<=rad+6;y+=4) for(int x=-rad-6;x<=rad+6;x+=4){ int d=(int)sqrtf((float)(x*x+y*y))-rad;
            if(d>=-4&&d<4) for(int m=0;m<16;m++) add_px(cx+x+(m&3),cy+y+(m>>2),0xffffffff,a,bottom); }
    }
    for(int i=0;i<128;i++) if(spark[i].age){
        int x=((int)spark[i].x-vx+EXT)*4, y=((int)spark[i].y-vy)*4-lift, sz=spark[i].age<12?8:5;                  /* solid, so they show on bright ground */
        for(int j=-2;j<sz+2;j++) for(int k=-2;k<sz+2;k++){ int X=x+k, Y_=y+j; if(X<0||X>=OUTW||Y_<32||Y_>=bottom) continue;
            wide[Y_*OUTW+X]= j<0||k<0||j>=sz||k>=sz ? 0xff201020 : j>1&&k>1&&j<sz-2&&k<sz-2 ? 0xffffffff : spark[i].c; }
    }
    cv=wide; cvw=OUTW;
    for(int i=0;i<16;i++) if(num[i].age){
        char t[16]; if(num[i].kind==3) snprintf(t,sizeof t,"+%d XP",num[i].n); else snprintf(t,sizeof t,"%d",num[i].n);
        int w=(int)strlen(t)*24, x=(num[i].x-vx+EXT)*4-w/2, y=(num[i].y-vy)*4-lift-28-(num[i].age<20?num[i].age:20);
        if(num[i].kind==3){ w=(int)strlen(t)*18; x=(num[i].x-vx+EXT)*4; y+=4;
            if(x>4&&x<(OUTW-10)-w&&y>34&&y<bottom-30){
                for(int oy=-2;oy<=2;oy+=2) for(int ox=-2;ox<=2;ox+=2) if(ox||oy) mtext(x+ox,y+oy,t,3,0xff0a2a0a);
                mtext(x,y,t,3,0xff8dff5a); } continue; }
        if(x>4&&x<(OUTW-10)-w&&y>34&&y<bottom-30) mtext(x,y,t,4,num[i].kind==2?0xffff5050:num[i].kind==1?0xffffd040:num[i].kind==3?0xff70e870:0xffffffff);
    }
    cv=hd; cvw=W4;
    if(shake){ int o=((shake&2)?1:-1)*shake;
        for(int y=32;y<bottom;y++) memmove(wide+y*OUTW+(o>0?o:0), wide+y*OUTW+(o<0?-o:0), (OUTW-abs(o))*4); }
}
