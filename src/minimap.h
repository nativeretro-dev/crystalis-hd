/* Minimap drawn from the game's own map data.
   $6C = location; pointer table at PRG $14300 -> {layout, graphics, entrances, exits}.
   Screens are 16x15 metatiles at sc*256; a metatile is four 8x8 tiles; palette is 2 bits per metatile. */
static int map_on=1;
enum { OUTW=1600 };      /* width of the finished picture */
/* map box in the bottom row of the wide picture */
enum { MX=840, MY=756, MW=OUTW-840-4, MH=170, LIFT=16, BARW=796 };
static uint32_t wide[OUTW*960];
static int rd_prg(int off){ return prg[off]|prg[off+1]<<8; }
static int ptr14(int p){ return p>=0x8000&&p<0xc000 ? p-0x8000+0x14000 : -1; }

/* 11x11 pictures: a bed, a red potion, a shield, a house with a door */
static const char *icons[4][11]={
  {"...........","k..........","k..........","kww........","kwwbbbbbbbk","kwwbbbbbbbk","kkkkkkkkkkk","k.........k","k.........k","...........","..........."},
  {"....kkk....","....www....","....w.w....","....w.w....","...ww.ww...","..ww...ww..",".wwrrrrrww.",".wrrrrrrrw.",".wrrrrrrrw.","..wrrrrrw..","...wwwww..."},
  {"kkkkkkkkkkk","kyyyywyyyyk","kyyyywyyyyk","kyyyywyyyyk","kwwwwwwwwwk",".kyyywyyyk.",".kyyywyyyk.","..kyywyyk..","...kywyk...","....kyk....",".....k....."},
  {".....k.....","....krk....","...krrrk...","..krrrrrk..",".krrrrrrrk.","krrrrrrrrrk",".kwwwwwwwk.",".kwwkkkwwk.",".kwwkbkwwk.",".kwwkbkwwk.",".kkkkkkkkk."}};
static void icon(int cx,int cy,int k){
    static const uint32_t bg[4]={0xff2858c8,0xff184830,0xff303050,0xff405068};
    for(int j=-13;j<13;j++) for(int i=-13;i<13;i++)
        cv[(cy+j)*cvw+cx+i]= i<-12||i>11||j<-12||j>11 ? 0xff000000 : i<-11||i>10||j<-11||j>10 ? 0xffffffff : bg[k];
    for(int j=0;j<22;j++) for(int i=0;i<22;i++){ char p=icons[k][j/2][i/2]; if(p=='.') continue;
        cv[(cy-11+j)*cvw+cx-11+i]= p=='w'?0xfff0f0ff : p=='k'?0xff101018 : p=='r'?0xffe83838 : p=='b'?0xff70b8ff : 0xfff8c830; }
}

static int scene(void);
static void draw_map(void){
    int loc=ram[0x6c];
    if(!map_on || loc>=0xc0 || !scene()) return;       /* not inside buildings or menus */
    int o=ptr14(rd_prg(0x14300+loc*2)); if(o<0) return;
    int lay=ptr14(rd_prg(o)), gfx=ptr14(rd_prg(o+2)), ex=ptr14(rd_prg(o+6));
    if(lay<0||gfx<0||ex<0) return;
    int wd=prg[lay+1]+1, ht=prg[lay+2]+1; if(wd>8||ht>16) return;
    int ts=prg[gfx+3]&0x3f, pat[2]={prg[gfx+5],prg[gfx+6]};
    int mw=wd*256, mh=ht*240;
    float s=0.5f; if(mw*s<MW-16) s=(MW-16.f)/mw; if(mh*s<MH-16) s=(MH-16.f)/mh;   /* always fill the box; scrolls with the player */
    int vw=mw*s<MW-16?(int)(mw*s):MW-16, vh=mh*s<MH-16?(int)(mh*s):MH-16;
    int hx=ram[0x90]*256+ram[0x70], hy=ram[0xd0]*240+ram[0xb0];
    int left=(int)(hx*s)-vw/2, top=(int)(hy*s)-vh/2;
    if(left>(int)(mw*s)-vw) left=(int)(mw*s)-vw; if(left<0) left=0;
    if(top>(int)(mh*s)-vh) top=(int)(mh*s)-vh; if(top<0) top=0;
    int x0=MX+(MW-vw)/2, y0=MY+(MH-vh)/2;

    #pragma omp parallel for schedule(static) num_threads(8)
    for(int j=-2;j<vh+2;j++) for(int i=-2;i<vw+2;i++){
        uint32_t *d=&cv[(y0+j)*cvw+x0+i];
        if(i<0||j<0||i>=vw||j>=vh){ *d=0xff101020; continue; }
        int r=0,g=0,b=0;
        for(int q=0;q<4;q++){                             /* four samples per minimap pixel */
            int x=(int)((left+i+0.25f+0.5f*(q&1))/s), y=(int)((top+j+0.25f+0.5f*(q>>1))/s);
            if(x>=mw) x=mw-1; if(y>=mh) y=mh-1;
            int sc=prg[lay+5+(y/240)*wd+x/256];
            int m=prg[sc*256+(y%240/16)*16+x%256/16];
            int a=(prg[0x13000+(ts>>2)*0x40+(m>>2)]>>((m&3)*2))&3;
            int t=prg[0x10000+ts*0x100+((y&8)>>2|(x&8)>>3)*0x100+m];
            const uint8_t *c=chr+((pat[t>>7]*0x400+(t&0x7f)*16)&(sizeof chr-1));
            int v=(c[y&7]>>(7-(x&7))&1)|(c[(y&7)+8]>>(7-(x&7))&1)<<1;
            uint32_t col=rgb[pal[v?a*4+v:0]&63];
            r+=col>>16&255; g+=col>>8&255; b+=col&255;
        }
        *d=0xff000000|(r/4)<<16|(g/4)<<8|b/4;
    }
    /* one icon per building; screens 0,1,2 are the inn, item shop and armor shop rooms */
    int seen[32], n=0;
    for(int k=0;k<40 && prg[ex+k*4]!=0xff;k++){
        int mx=prg[ex+k*4], my=prg[ex+k*4+1], dest=prg[ex+k*4+2];
        if(dest<0xc0) continue;
        int dup=0; for(int i=0;i<n;i++) if(seen[i]==dest) dup=1;
        if(dup||n>=32) continue; seen[n++]=dest;
        int io=ptr14(rd_prg(0x14300+dest*2)); if(io<0) continue;
        int il=ptr14(rd_prg(io)); if(il<0) continue;
        int room=prg[il+5], kind=room<3 ? room : 3;
        int px=(int)((mx*16+8)*s)-left, py=(int)(((my>>4)*240+(my&15)*16)*s)-top-6;
        if(px<0||py<0||px>=vw||py>=vh) continue;
        icon(x0+(px<13?13:px>vw-13?vw-13:px),y0+(py<13?13:py>vh-13?vh-13:py),kind);
    }
    /* you are here: a steady marker */
    int px=(int)(hx*s)-left, py=(int)((hy+8)*s)-top;
    if(px>=0&&py>=0&&px<vw&&py<vh) for(int j=-6;j<=6;j++) for(int i=-6;i<=6;i++){
        int e=abs(i)+abs(j); if(e<=7) cv[(y0+py+j)*cvw+x0+px+i]= e>5 ? 0xff101020 : 0xffff40c0; }
}
/* Bottom row: status bar moved to the left, map box to its right. Works on the finished wide picture. */
static void minimap(void){
    if(!map_on || !((fb[194*256+100]&0xffffff) && bgsub[200*256+100]==3)) return;       /* (the bar is a step darker while the game fades) */   /* no status bar: leave as is */
    static uint32_t bar[982*132];
    for(int y=0;y<124;y++) memcpy(bar+y*982,hd+(772+y)*W4+36,982*4);
    memmove(wide+32*OUTW,wide+(32+LIFT)*OUTW,(size_t)(768-32-LIFT)*OUTW*4);      /* reclaim the blank strip at the top */
    for(int y=768-LIFT;y<928;y++) for(int x=0;x<OUTW;x++) wide[y*OUTW+x]=0xff000000;
    /* a box as tall as the map's, with the bar's three lines copied in and spaced out. Only what is not
       window fill or frame is copied, so nothing gets scaled. */
    cv=wide; cvw=OUTW; box(4,MY,832,MH);
    for(int y=794;y<888;y++) for(int x=56;x<832;x++){
        uint32_t c=bar[(y-772)*982+x-36]; int r=c>>16&255, g=c>>8&255, b=c&255;
        if(r<70 && g<100 && b>90 && b-r>60) continue;                       /* window fill */
        if(y>=884 && !(r>150 && g>100 && b<150)) continue;                  /* the old bottom border */
        int line = y<824 ? 0 : y<(x<200?859:856) ? 1 : 2;                  /* LIFE, FORCE, bottom */
        wide[(y-18+line*18)*OUTW+x-24]=c;
    }
    cv=wide; cvw=OUTW; box(MX,MY,MW,MH); draw_map(); cv=hd; cvw=W4;
}
