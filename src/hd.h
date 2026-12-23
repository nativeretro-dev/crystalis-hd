/* 4x art pass: Scale2x twice, per-material drawn textures, bevels, wall shadows, sprite shadows. */
#include <math.h>
#define W4 1024
#define H4 960
static uint32_t hd[W4*H4]; static int hd_on=1, shadows_on=1;
enum { GRASS, SAND, ROCK, PLASTER, WOOD, WATER, STONE, CRYSTAL, NMAT };
static int8_t tex[NMAT][256*256];
static unsigned noise(int x,int y){ unsigned n=x*374761393u+y*668265263u; n=(n^(n>>13))*1274126177u; return n^(n>>16); }
static float vnoise(int x,int y,int cell){           /* smooth, tiles every 256 */
    int m=256/cell, gx=x/cell, gy=y/cell; float fx=(x%cell)/(float)cell, fy=(y%cell)/(float)cell;
    fx=fx*fx*(3-2*fx); fy=fy*fy*(3-2*fy);
#define G(a,b) ((noise((a)%m,(b)%m)&255)/255.f-.5f)
    return (G(gx,gy)*(1-fx)+G(gx+1,gy)*fx)*(1-fy)+(G(gx,gy+1)*(1-fx)+G(gx+1,gy+1)*fx)*fy;
#undef G
}
static int cells(int x,int y,int c){                /* rounded stones: lit from top left, dark mortar */
    float best=1e9f, second=1e9f, bx=0, by=0; int m=256/c;
    for(int j=-1;j<=1;j++) for(int i=-1;i<=1;i++){
        int gx=x/c+i, gy=y/c+j; unsigned h=noise((gx+m)%m+91,(gy+m)%m+17);
        float px=gx*c+2+h%(c-3), py=gy*c+2+(h>>8)%(c-3), d=hypotf(x-px,y-py);
        if(d<best){ second=best; best=d; bx=(x-px)/c; by=(y-py)/c; } else if(d<second) second=d; }
    return second-best<1.6f ? -34 : (int)(-(bx+by)*34);
}
static void set(int m,int x,int y,int v){ tex[m][(y&255)*256+(x&255)]=v<-100?-100:v>100?100:v; }
static void make_textures(void){
    for(int y=0;y<256;y++) for(int x=0;x<256;x++){
        float a=vnoise(x,y,32), b=vnoise(x,y,8), f=(int)(noise(x,y)&15)-7;
        set(GRASS,x,y,(int)(a*30+b*22+f)-6);
        set(SAND,x,y,(int)(a*24+b*16+f*1.4f));
        set(ROCK,x,y,(int)(cells(x,y,16)*.8f+a*26+f));
        set(PLASTER,x,y,(int)(a*16+b*8+f*.5f));
        set(WOOD,x,y,(int)(vnoise(x*4&255,y,32)*46+vnoise(x*8&255,y,8)*16+((x&15)<2?-28:(x&15)==2?14:0)));
        set(WATER,x,y,(int)(a*20+(fabsf(vnoise(x,y*2&255,16))<.04f?34:0)));
        set(STONE,x,y,(int)(cells(x,y,16)+b*14+f));
        set(CRYSTAL,x,y,(int)(cells(x,y,32)*1.2f+a*20));
    }
    for(int i=0;i<2600;i++){                         /* grass blades: dark root, bright tip */
        unsigned h=noise(i,77); int x=h&255, y=(h>>8)&255, len=4+((h>>16)&3), lean=(int)((h>>20)%3)-1;
        for(int k=0;k<len;k++){ int px=x+(lean*k)/3; set(GRASS,px,y-k,-22+k*66/len); set(GRASS,px+1,y-k,-30); } }
    for(int i=0;i<420;i++){                          /* pebbles on sand */
        unsigned h=noise(i,31); int x=h&255, y=(h>>8)&255, r=1+((h>>16)&1);
        for(int j=-r;j<=r+1;j++) for(int k=-r;k<=r+1;k++){ int d=j*j+k*k;
            if(d<=r*r+1) set(SAND,x+k,y+j,-(j+k)*16); else if(j>0&&k>0&&d<=(r+1)*(r+1)+2) set(SAND,x+k,y+j,-30); } }
}
static int material(int idx){
    int hue=idx&15, lvl=idx>>4;
    if(hue>=13) return -1;
    if(idx==0x20||idx==0x30) return PLASTER;
    if(hue==1||hue==2||hue==12) return WATER;
    if(hue>=9&&hue<=11) return GRASS;
    if(hue==8) return lvl>=2?SAND:ROCK;
    if(hue==7) return lvl==3?SAND:ROCK;
    if(hue==6) return WOOD;
    if(hue==0) return STONE;
    return CRYSTAL;
}
static uint32_t shade(uint32_t c,int k){            /* k<0 cools into shadow, k>0 warms into light */
    int r=(c>>16)&255, g=(c>>8)&255, b=c&255;
    r+=k>0?k:k*5/4; g+=k>0?k*7/8:k; b+=k>0?k/2:k*5/8;
    r=r<0?0:r>255?255:r; g=g<0?0:g>255?255:g; b=b<0?0:b>255?255:b;
    return 0xff000000|r<<16|g<<8|b;
}
static void scale2x(const uint32_t*in,int w,int h,uint32_t*out){
    for(int y=0;y<h;y++) for(int x=0;x<w;x++){
        uint32_t e=in[y*w+x], b=in[(y?y-1:0)*w+x], n=in[(y<h-1?y+1:y)*w+x], d=in[y*w+(x?x-1:0)], f=in[y*w+(x<w-1?x+1:x)];
        uint32_t *o=out+y*2*w*2+x*2; o[0]=o[1]=o[w*2]=o[w*2+1]=e;
        if(b!=n&&d!=f){ if(d==b)o[0]=d; if(b==f)o[1]=f; if(d==n)o[w*2]=d; if(n==f)o[w*2+1]=f; }
    }
}
static const u8 town_pal[16]={25,39,22,15,25,32,40,15,25,58,27,15,25,48,17,15};
static uint32_t retone(uint32_t c,int town){
    if(town) switch(c&0xffffff){
        case 0x209800: return 0xff3c8434; case 0xbdc700: return 0xffc4ae7c; case 0x607b00: return 0xff706046;
        case 0xc72e00: return 0xffac3e28; case 0x730b00: return 0xff5c2018; case 0xfa9e00: return 0xffe29c46;
        case 0x9d5400: return 0xff8a562a; case 0xffffff: return 0xfff0e8d6; case 0x009942: return 0xff267656; case 0x26ef7e: return 0xff78d08e; }
    int r=(c>>16)&255, g=(c>>8)&255, b=c&255, l=(r*3+g*6+b)/10;        /* take the glare off */
    return 0xff000000|(r+(l-r)/6)<<16|(g+(l-g)/6)<<8|(b+(l-b)/6);
}
static int at(int x,int y){ x=x<0?0:x>255?255:x; y=y<0?0:y>239?239:y; return y*256+x; }
/* ---- status bar extras: coloured life and force, XP meter, equipped sword ---- */
static void rect4(int x,int y,int w,int h,uint32_t c){        /* NES pixel units, lit from the top */
    for(int j=0;j<h*4;j++) for(int i=0;i<w*4;i++) hd[(y*4+j)*W4+x*4+i]=shade(c,24-j*48/(h*4)); }
static void text4(int x,int y,const char*s,uint32_t c){       /* 3x5 font, rows top to bottom, 3 bits each */
    static const char *ch="ADEFHIMNOPRSTUWXG0123456789LV/CY";
    static const unsigned short g[]={025755,065556,074747,074744,055755,072227,057755,065555,025552,065644,065655,034216,072222,055557,055775,055255,034553,075557,026227,071747,071717,055711,074717,074757,071111,075757,075717,044447,055552,011244,074447,055222};
    for(;*s;s++,x+=4){ const char*p=strchr(ch,*s); if(!p||!*s) continue; unsigned v=g[p-ch];
        for(int j=0;j<5;j++) for(int i=0;i<3;i++) if(v>>(14-j*3-i)&1){ rect4(x+i,y+j,1,1,c); } }
}
static void wipe(int x,int y,int w,int h){                   /* repaint the window fill */
    for(int j=y*4;j<(y+h)*4;j++) for(int i=x*4;i<(x+w)*4;i++){ int t=(j-192*4)*80/(40*4); t=t<0?0:t>80?80:t;
        hd[j*W4+i]=shade(0xff1c3cc0,30-t+(int)(noise(i>>2,j>>2)&3)); } }
static void meter(int lx,int x,const char*label,int v,int max,int w,uint32_t c){
    text4(lx,215,label,0xfff8d848); rect4(x,215,w+2,5,0xff080830);
    if(max){ int f=v>=max?w:v*w/max; if(f>0) rect4(x+1,216,f,3,c); }
}
/* small font at 6 screen pixels per dot, right-aligned to screen column rx; returns the left edge */
static int big4(int rx,int ty,const char*str,uint32_t c){
    static const char *ch="0123456789";
    static const unsigned short g[]={075557,026227,071747,071717,055711,074717,074757,071111,075757,075717};
    int x=rx-((int)strlen(str)*24-6); int left=x;
    for(;*str;str++,x+=24){ unsigned v=g[strchr(ch,*str)-ch];
        for(int pass=0;pass<2;pass++) for(int j=0;j<30;j++) for(int i=0;i<18;i++) if(v>>(14-(j/6)*3-i/6)&1){
            int px=x+i+(pass?0:4), py=ty+j+(pass?0:4);
            hd[py*W4+px]= pass ? shade(c,28-j*2) : 0xff080828; } }
    return left;
}
/* charge meter: one segment per piece of the game's own meter, in the sword's colour */
static void chargebar(uint32_t c,int sword){
    static unsigned t; t++;
    /* the game's own counter $6C0, full at 8, 16 or 24 depending on the charge level $719. Its on-screen
       meter blanks and blinks once full, so it is not copied. */
    static const int need[3]={8,16,24};
    int full=need[ram[0x719]<3?ram[0x719]:0], have=sword?ram[0x6c0]:0, on=have>=full?8:have*8/full;
    int lit[8], all=on==8;
    for(int k=0;k<8;k++) lit[k]=k<on;
    rect4(52,207,64,6,0xff080830);
    for(int k=0,x=53;k<8;k++){ int w=k<7?6:12;
        uint32_t col=lit[k]?c:sword?0xff202858:0xff404050;
        rect4(x,208,w,4,col);
        if(lit[k]&&all&&(t&32)) rect4(x,209,w,1,0xffffffff);      /* gentle pulse when full */
        x+=w+1; }
}
static void hud(void){
    uint32_t bar_c=fb[194*256+100];                                          /* white, or a step darker while the game fades */
    if(!(bar_c&0xffffff) || bgsub[200*256+100]!=3) return;                  /* bar not on screen */
    int hp=ram[0x3c1], max=ram[0x3c0], sword=ram[0x711];
    int xp=ram[0x704]|ram[0x705]<<8, next=ram[0x706]|ram[0x707]<<8;
    uint32_t life= hp*2>max?0xff38d048 : hp*4>max?0xfff0c828 : 0xfff04030;
    for(int y=199*4;y<205*4;y++) for(int x=47*4;x<178*4;x++){             /* the game's own life ticks, recoloured */
        if(fb[(y/4)*256+x/4]==bar_c) hd[y*W4+x]=shade(life,30-((y-199*4)*3)); }
    for(int y=197*4;y<207*4;y++) memmove(hd+y*W4+52*4,hd+y*W4+46*4,132*4*4);
    wipe(46,197,6,10);
    /* clear the game's EX line, level, money and MP */
    wipe(18,214,226,9); wipe(180,197,64,18); wipe(47,206,133,8);
    static const char *name[6]={"NO SWORD","WIND","FIRE","WATER","THUNDER","CRYSTALIS"};
    static const uint32_t col[6]={0xff8888a8,0xff70e870,0xffff6030,0xff40b8ff,0xffffe040,0xffe0a0ff};
    if(sword<6){ rect4(121,208,4,4,col[sword]); text4(128,208,name[sword],col[sword]); }
    int mp=ram[0x708], mpmax=ram[0x709], gold=ram[0x702]|ram[0x703]<<8;
    char t[12];
    chargebar(sword<6?col[sword]:col[0], sword>0 && sword<6);
    meter(43,52,"",xp,next,44,0xfff8c030); text4(16,215,"NEXT",0xfff8d848); text4(33,215,"LV",0xfff8d848);
    { char c[16]; snprintf(c,sizeof c,"%d/%d",xp,next); int tx=54;                                /* counter inside the XP bar */
      rect4(52,214,48,7,0xff080830); if(next){ int f=xp>=next?46:xp*46/next; if(f>0) rect4(53,215,f,5,0xffc08810); }
      text4(tx+1,216,c,0xff000010); text4(tx,215,c,0xffffffff); }
    meter(104,114,"MP",mp,mpmax,32,0xff40a8ff);
    snprintf(t,sizeof t,"%d",mp); text4(151,215,t,0xffe8f4ff);
    /* right column: level and money, both ending where the MP readout ends */
    snprintf(t,sizeof t,"%d",gold); int gx=big4(206*4,214*4,t,0xfff8d848)/4;
    snprintf(t,sizeof t,"%d",ram[0x421]); int lx=big4(206*4,206*4,t,0xffffffff)/4;
    text4(lx-10,207,"LV",0xfff8d848);
    static const u8 coin[7]={0x1c,0x3e,0x6b,0x6b,0x6b,0x3e,0x1c};
    for(int r=0;r<7;r++) for(int c=0;c<7;c++) if(coin[r]>>(6-c)&1) rect4(gx-10+c,214+r,1,1,(c==3&&r>1&&r<5)?0xffa87018:0xfff8d040);
}
static int ux0=0, ux1=W4, side_pass;   /* wide view: draw only some columns, without the status bar */
static void upscale(void){
    static int ready; static unsigned tick; if(!ready){ make_textures(); ready=1; } tick++;
    int town=!memcmp(pal,town_pal,16), known=0;
    int exact = pal[13]==0x30 && pal[14]==0x11;       /* gameplay screens all share the window colours */
    /* the game fades the picture by stepping every colour down $10 at a time, so the window colours pass through these
       pairs; outside the title and intro (mode 0) and the death scene (mode 3, handled below) it is still the field */
    int fading = !exact && ram[0x41]!=0 && ram[0x41]!=3 && (pal[13]==0x20||pal[13]==0x10||pal[13]==0x0f||pal[13]==0x00) && (pal[14]==0x01||pal[14]==0x0f||pal[14]==0x11);
    known = exact || fading;
    static uint32_t big[W4*H4];
    int lo=ux0/4-16, hi=ux1/4+16; if(lo<0) lo=0; if(hi>256) hi=256;      /* only prepare the columns that will be drawn */
    int dialog=bgsub[24*256+128]==3;                       /* a text box is open at the top */
    if(dialog){                                             /* the first map line under the box wobbles: repeat the next */
        /* bottom edge of the box: white border row, then its black outline; the two rows after that wobble */
        for(int y=40;y<120;y++) if(fb[y*256+128]==0xffffffff && !(fb[(y+1)*256+128]&0xffffff) && fb[(y+2)*256+128]!=0xffffffff){
            for(int r=y+2;r<=y+3;r++){ memcpy(fb+r*256,fb+(y+4)*256,1024); memcpy(nesc+r*256,nesc+(y+4)*256,256);
                                       memcpy(isspr+r*256,isspr+(y+4)*256,256); memcpy(bgsub+r*256,bgsub+(y+4)*256,256); }
            break; }
    }
    if(dialog){                                             /* shop window: centre the icons and lift the contents */
        int black=0; for(int y=36;y<55;y++) for(int x=60;x<210;x++) black+=!(fb[y*256+x]&0xffffff) && bgsub[y*256+x]==3;
        if(black>150){
#define CP(dst,src,len) { memmove(fb+(dst),fb+(src),(len)*4); memmove(nesc+(dst),nesc+(src),len); memmove(isspr+(dst),isspr+(src),len); memmove(bgsub+(dst),bgsub+(src),len); }
            for(int y=34;y<=56;y++){ CP(y*256+57,y*256+65,150); for(int x=207;x<215;x++) CP(y*256+x,y*256+230,1); }
            for(int y=22;y<=78;y++) CP(y*256+16,(y+3)*256+16,224);
            for(int y=79;y<=81;y++) CP(y*256+16,19*256+16,224);
#undef CP
        }
    }
    if(dialog){                                             /* inn: centre the two lines, give YES/NO room */
        int wide=0, title=0, right=0;
        for(int y=42;y<49;y++) for(int x=232;x<248;x++) wide+=fb[y*256+x]==0xffffffff;
        for(int y=26;y<32;y++) for(int x=20;x<60;x++) title+=fb[y*256+x]==0xffffffff;
        for(int y=26;y<32;y++) for(int x=72;x<230;x++) right+=fb[y*256+x]==0xffffffff;
        if(wide>3 && title>8 && !right){
#define CP(dst,src,len) { memmove(fb+(dst),fb+(src),(len)*4); memmove(nesc+(dst),nesc+(src),len); memmove(isspr+(dst),isspr+(src),len); memmove(bgsub+(dst),bgsub+(src),len); }
#define BLANK(y,x,n) for(int k=0;k<(n);k++) CP((y)*256+(x)+k,19*256+128,1)
            for(int y=40;y<=50;y++){ CP(y*256+24,y*256+40,208); BLANK(y,232,16); }
            for(int y=56;y<=64;y++){ CP(y*256+24,(y+8)*256+42,200); }
            for(int y=65;y<=72;y++) BLANK(y,16,224);
            for(int y=69;y<=77;y++) CP(y*256+184,(y+4)*256+188,56);
            for(int y=78;y<=81;y++) BLANK(y,16,224);
#undef BLANK
#undef CP
        }
    }
    /* outdoors: blend the dotted two-tone patterns into solid ground so drawn detail can replace them */
    if(known && !town){
        static uint32_t src[240*256]; memcpy(src,fb,sizeof fb);
        #pragma omp parallel for schedule(static) num_threads(8)
        for(int y=2;y<238;y++) for(int x=lo<2?2:lo;x<(hi>254?254:hi);x++){ int i=y*256+x;
            #define GROUNDISH(k) ((src[k]&0xffffff) && !isspr[k] && bgsub[k]!=3)
            if(!GROUNDISH(i)) continue;
            int diff=0; for(int j=-1;j<=1;j++) for(int m=-1;m<=1;m++){ int k=i+j*256+m; if(GROUNDISH(k) && src[k]!=src[i]) diff++; }
            if(diff<1) continue;
            int r=0,g=0,b=0,n=0; for(int j=-2;j<=2;j++) for(int m=-2;m<=2;m++){ int k=i+j*256+m; if(GROUNDISH(k)){ r+=(src[k]>>16)&255; g+=(src[k]>>8)&255; b+=src[k]&255; n++; } }
            fb[i]=0xff000000|(r/n)<<16|(g/n)<<8|(b/n);
        }
    }
    #pragma omp parallel for schedule(static) num_threads(8)
    for(int y=0;y<H4;y++) for(int x=lo*4;x<hi*4;x++) big[y*W4+x]=fb[(y>>2)*256+(x>>2)];
    /* height map: ground is low; walls, roofs, trunks and rock stand up. Majority vote removes specks. */
    static u8 raw[240*256], high[240*256];
    if(shadows_on && town) for(int i=0;i<240*256;i++){ int c=nesc[i], h=c&15;
        raw[i]=(fb[i]&0xffffff) && !isspr[i] && bgsub[i]!=3 && !(h==1||h==2||h==12||h==8||c==0x19||c==0x1a||c==0x29||c==0x2a||c==0x37); }
    int anyhigh=shadows_on && town;                        /* nothing stands up outdoors: skip the shadow searches */
    if(!(shadows_on && town)) memset(high,0,sizeof high);
    else
    #pragma omp parallel for schedule(static) num_threads(8)
    for(int y=0;y<240;y++) for(int x=lo;x<hi;x++){ int n=0;
        for(int j=-2;j<=2;j++) for(int k=-2;k<=2;k++) n+=raw[at(x+k,y+j)];
        high[y*256+x]=shadows_on && town && n>=12; }   /* heights only where they were checked */
    static u8 near_high[240*256], col_high[240*256];
    if(anyhigh){        /* is anything raised up and to the left, close enough to cast a shadow here? (a bigger window than the search) */
        for(int y=0;y<240;y++) for(int x=lo;x<hi;x++){ int h=0; for(int j=0;j<=11 && y-j>=0;j++) if(high[(y-j)*256+x]){ h=1; break; } col_high[y*256+x]=h; }
        for(int y=0;y<240;y++) for(int x=lo;x<hi;x++){ int h=0; for(int k=0;k<=9 && x-k>=0;k++) if(col_high[y*256+x-k]){ h=1; break; } near_high[y*256+x]=h; }
    }
    #pragma omp parallel for schedule(dynamic,16) num_threads(8)
    for(int y=0;y<H4;y++){ int ny=y>>2;
      for(int x=ux0;x<ux1;x++){ int nx=x>>2, i=ny*256+nx;
        uint32_t c=big[y*W4+x];
        int ui=bgsub[i]==3 && !isspr[i];
        if((dialog && (ny<13 || ny>=228)) || (known && ny<12)){ hd[y*W4+x]=0xff000000; continue; }   /* junk around the boxes */
        if(ui && known){                                       /* windows: shaded fill, bevelled silver, shadowed text */
            uint32_t u=fb[i]; int q=x&3, p=y&3;
            if(nesc[i]==0x30){                                  /* letters and border */
                int k=8-((y>>1)&7)*4;
                if(p==0 && fb[at(nx,ny-1)]!=u) k=20; if(p==3 && fb[at(nx,ny+1)]!=u) k-=60; if(q==3 && fb[at(nx+1,ny)]!=u) k-=35;
                u=shade(0xffdcdce8,k);
            } else if(nesc[i]==0x11){                           /* fill */
                int top=ny<192?8:192, span=ny<192?184:40, t=(y-top*4)*80/(span*4); t=t<0?0:t>80?80:t;   /* one gradient per window, however tall */
                int k=30-t+(int)(noise(x>>2,y>>2)&3);
                if(fb[at(nx-1,ny-1)]==0xffffffff || (q<2 && fb[at(nx-1,ny)]==0xffffffff)) k-=70;
                u=shade(0xff1c3cc0,k);
            }
            hd[y*W4+x]=u; continue;
        }
        int dead=!known && ram[0x41]==3;                       /* the death scene and GAME OVER: the hero and the letters get the new look */
        if(dead && !isspr[i] && nesc[i]==0x30){
            int q=x&3, p=y&3, k=8-((y>>1)&7)*4;
            if(p==3 && fb[at(nx,ny+1)]!=fb[i]) k-=60; if(q==3 && fb[at(nx+1,ny)]!=fb[i]) k-=35;
            hd[y*W4+x]=shade(0xffdcdce8,k); continue; }
        if(ui || (!known && !(dead && isspr[i]))){ hd[y*W4+x]=fb[i]; continue; }        /* cutscene text stays as is */
        if(nx<8||nx>=248){ hd[y*W4+x]=0xff000000; continue; }  /* off-screen scroll columns */
        if(isspr[i]){
            if(!(c&0xffffff)){ hd[y*W4+x]=c; continue; }
            int k=0, q=x&3, p=y&3;
#define OPEN(dx,dy) (!isspr[at(nx+(dx),ny+(dy))] || !(fb[at(nx+(dx),ny+(dy))]&0xffffff))
#define OTHER(dx,dy) (fb[at(nx+(dx),ny+(dy))]!=fb[i])
            /* rim light from the upper left, core shadow lower right, soft steps between colour areas */
            if((p<2&&OPEN(0,-1))||(q<2&&OPEN(-1,0))) k+=46; else if(OPEN(0,-2)||OPEN(-2,0)) k+=18;
            if((p>1&&OPEN(0,1))||(q>1&&OPEN(1,0))) k-=44; else if(OPEN(0,2)||OPEN(2,0)) k-=20;
            if((p==0&&OTHER(0,-1))||(q==0&&OTHER(-1,0))) k+=16;
            if((p==3&&OTHER(0,1))||(q==3&&OTHER(1,0))) k-=18;
            k+=(int)(noise((x>>1)+i%7,y>>1)&7)-3;
#undef OPEN
#undef OTHER
            hd[y*W4+x]=shade(c,k); continue;
        }
        if(!(c&0xffffff)){ hd[y*W4+x]=c; continue; }   /* black, sprites, menus */
        int k=0, wxx=(wx[ny]+nx)*4+(x&3), wyy=wy[ny]*4+(y&3), m=material(nesc[i]);
        if(m>=0){
            int tx=wxx, ty=wyy; if(m==WATER){ tx+=(tick>>2)+(int)(sinf((wyy+tick)*.05f)*3); ty+=tick>>4; }
            k=tex[m][(ty&255)*256+(tx&255)]*(m==GRASS?3:2)/(town?6:2);   /* bolder detail outdoors */
        }
        /* bevel: light on upper-left colour edges, shade on lower-right */
        if(y>=1 && big[(y-1)*W4+x]!=c) k+=10;
        if(y<H4-1 && big[(y+1)*W4+x]!=c) k-=10;
        if(!high[i]){                                   /* ground: long shadow from anything standing up-left */
            if(anyhigh && near_high[i]) for(int d=1;d<=40;d++){ int sx=(x-d*3/4)>>2, sy=(y-d)>>2; if(sx<0||sy<0) break;
                if(high[sy*256+sx]){ k-=(52-d)*3/4; break; } }
        } else {                                        /* raised: lit top lip, face darkening toward its base */
            for(int d=1;d<=8;d++) if(y>=d && !high[((y-d)>>2)*256+nx]){ k+=36-d*4; break; }
            for(int d=1;d<=28;d++) if(y+d<H4 && !high[((y+d)>>2)*256+nx]){ k-=44-d*3/2; break; }
        }
        /* soft shadow falling from black wall edges and from characters */
        for(int d=1;d<=3;d++){ int sx=nx-d, sy=ny-d;
            if(sx>=0&&sy>=0 && !(fb[sy*256+sx]&0xffffff)){ k-=(4-d)*9; break; } }
        if(nx>=2&&ny>=2 && isspr[(ny-2)*256+nx-2]) k-=34;
        hd[y*W4+x]=shade(retone(c,town),k);
      }
    }
    if(known && !side_pass) hud();
}
/* full machine state, so a scene can be reloaded exactly */
#define STATE(F) F(ram) F(wram) F(A) F(X) F(Y) F(S) F(P) F(PC) F(bsel) F(bank) F(irq_latch) F(irq_count) F(irq_reload) F(irq_on) F(irq_pend) \
    F(ppuctrl) F(ppumask) F(vbl) F(vram) F(pal) F(oam) F(oamaddr) F(rdbuf) F(fx) F(wtog) F(mirror_h) F(v) F(t)
static void state_io(const char*path,int save){
    FILE*f=fopen(path,save?"wb":"rb"); if(!f){ perror(path); return; }
#define IO(x) if(save) fwrite(&x,sizeof x,1,f); else if(fread(&x,sizeof x,1,f)!=1){ fprintf(stderr,"bad state\n"); exit(1); }
    STATE(IO)
    fclose(f);
}
