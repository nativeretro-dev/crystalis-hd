/* Scanline PPU for MMC3 */
static u8 chr[131072], vram[2048], pal[32], oam[256], oamaddr, rdbuf, fx, wtog, mirror_h, pad, padshift, strobe;
static int swing_t=-1, swing_dir, swing_hx, swing_hy, blade_off;   /* set by fx.h */
/* enemies reacting to a hit: screen position and frames left, filled in by hit_arm() in fx.h */
static int nflash, flash_x[8], flash_y[8], flash_t[8];
static int flash_of(const u8*o){            /* 0 none, else frames left; palette 0 is the hero's */
    if(!(o[2]&3)) return 0;
    for(int i=0;i<nflash;i++){ int dx=o[3]+4-flash_x[i], dy=o[0]+1-flash_y[i];
        if(dx>=-12 && dx<=12 && dy>=-34 && dy<=4) return flash_t[i]; }
    return 0;
}
/* the hero's clothes and sword take the equipped sword's colour; dress_arm() in fx.h fills these in */
static int dress, dress_x, dress_y;                 /* sword number 1-5 (0 none) and the hero's screen position */
enum { RIMX=72, RIMW=256+2*RIMX };                        /* RIMX = the wide view's extra pixels each side */
static u8 mark[240*RIMW];                             /* for the rim light: 1 the hero, 2 an enemy */
static int nmob, mob_x[19], mob_y[19];              /* enemies' screen positions, filled in by mob_arm() */
static int hero_sprite(const u8*o){
    int dx=o[3]+4-dress_x, dy=o[0]+1-dress_y;
    return !(o[2]&3) && !(o[1]>=0x50 && o[1]<=0x5a) && dx>=-11 && dx<=11 && dy>=-24 && dy<=2;
}
static const u8 dress_cloth[6]={0x14,0x1a,0x16,0x12,0x28,0x20}, dress_blade[6]={0x36,0x2a,0x26,0x22,0x38,0x30};
/* 0 leave alone, 1 clothes, 2 sword, for one line of one sprite */
static int mob_sprite(const u8*o){
    if(!(o[2]&3)) return 0;
    for(int i=0;i<nmob;i++){ int dx=o[3]+4-mob_x[i], dy=o[0]+1-mob_y[i]; if(dx>=-12 && dx<=12 && dy>=-34 && dy<=4) return 1; }
    return 0;
}
static int dress_of(const u8*o,int row){
    if(!dress || (o[2]&3)) return 0;                 /* the hero draws with sprite palette 0 */
    int dx=o[3]+4-dress_x, dy=o[0]+1-dress_y;
    if(o[1]>=0x50 && o[1]<=0x5a) return dx>-44&&dx<44&&dy>-52&&dy<28 ? 2 : 0;
    if(dx<-11 || dx>11 || dy<-17 || dy>2) return 0;  /* head sprites are left alone: hair stays */
    return dy<-9 && row<2 ? 0 : 1;
}
/* Slim the game's sword into a rapier: where the blade's face is two pixels across, make it one.
   v is the colour index at tile pixel (x,y); tiles $54-$55 lie flat, so they are thinned top to bottom. */
static u8 *chrp(u16 a);
static int tile_px(int tile,int x,int y){
    if(x<0||x>7||y<0||y>7) return 0;
    int a=((ppuctrl&8)<<9)+tile*16+y; return ((*chrp(a)>>(7-x))&1)|(((*chrp(a+8)>>(7-x))&1)<<1);
}
static int rapier(int tile,int x,int y,int v){
    int flat = tile==0x54||tile==0x55, dx=!flat, dy=flat;
    if(v==3 && tile_px(tile,x+dx,y+dy)==1 && tile_px(tile,x+2*dx,y+2*dy)==1) return 0;
    if(v==1 && tile_px(tile,x+dx,y+dy)==1 && tile_px(tile,x-dx,y-dy)==3) return 3;
    return v;
}
static int blade_n, blade_x, blade_y;            /* blade sprites met while drawing this frame */
static int blade_hidden(const u8*o){
    if(!blade_off || o[1]<0x52 || o[1]>0x59) return 0;
    int dx=o[3]+4-swing_hx, dy=o[0]+1-swing_hy;
    if(dx<=-44 || dx>=44 || dy<=-52 || dy>=28) return 0;
    blade_n++; blade_x+=dx; blade_y+=dy; return 1;
}
static u16 v, t; static uint32_t fb[240*256];
static u8 *chrp(u16 a){                                   /* PPU $0000-$1FFF */
    int s=a>>10, b; if(bsel&0x80) s^=4;
    b = s<2 ? (bank[0]&~1)+s : s<4 ? (bank[1]&~1)+s-2 : bank[s-2];
    return &chr[(b&127)*1024+(a&0x3ff)];
}
static u8 *ntp(u16 a){ return &vram[(mirror_h ? (a>>11)&1 : (a>>10)&1)*1024+(a&0x3ff)]; }
static u8 *palp(u16 a){ int i=a&31; if((i&0x13)==0x10) i&=0x0f; return &pal[i]; }
static void pputick(void){ v=(v+((ppuctrl&4)?32:1))&0x7fff; }
static u8 ppudata_rd(void){
    u16 a=v&0x3fff; u8 r=rdbuf;
    if(a<0x2000) rdbuf=*chrp(a); else rdbuf=*ntp(a);
    if(a>=0x3f00) r=*palp(a);
    pputick(); return r;
}
static void ppu_wr(int reg,u8 d){
    switch(reg){
    case 0: ppuctrl=d; t=(t&~0x0c00)|((d&3)<<10); break;
    case 1: ppumask=d; break;
    case 3: oamaddr=d; break;
    case 4: oam[oamaddr++]=d; break;
    case 5: if(!wtog){ t=(t&~0x1f)|(d>>3); fx=d&7; } else t=(t&~0x73e0)|((d&7)<<12)|((d&0xf8)<<2); wtog^=1; break;
    case 6: if(!wtog) t=(t&0xff)|((d&0x3f)<<8); else { t=(t&0x7f00)|d; v=t; } wtog^=1; break;
    case 7: { u16 a=v&0x3fff; if(a>=0x3f00) *palp(a)=d&63; else if(a>=0x2000) *ntp(a)=d; pputick(); } break;   /* CHR is ROM */
    }
}
static const uint32_t rgb[64]={
0x626262,0x001fb2,0x2404c8,0x5200b2,0x730076,0x800024,0x730b00,0x522800,0x244400,0x005700,0x005c00,0x005324,0x003c76,0,0,0,
0xababab,0x0d57ff,0x4b30ff,0x8a13ff,0xbc08d6,0xd21269,0xc72e00,0x9d5400,0x607b00,0x209800,0x00a300,0x009942,0x007db4,0,0,0,
0xffffff,0x53aeff,0x9085ff,0xd365ff,0xff57ff,0xff5dcf,0xff7757,0xfa9e00,0xbdc700,0x7ae700,0x43f611,0x26ef7e,0x2cd5f6,0x4e4e4e,0,0,
0xffffff,0xb6e1ff,0xced1ff,0xe9c3ff,0xffbcff,0xffbdf4,0xffc6c3,0xffd59a,0xe9e681,0xcef481,0xb6fb9a,0xa9fac3,0xa9f0f4,0xb8b8b8,0,0};
static u8 isspr[240*256], nesc[240*256], bgsub[240*256]; static int wx[240], wy[240];
static void render(int line){
    u8 bg[256]={0}; uint32_t *out=fb+line*256;
    if(ppumask&0x18){
        v=(v&~0x041f)|(t&0x041f);
        u16 p=v; int x=-fx, fy=(v>>12)&7;
        wx[line]=((v>>10)&1)*256+(v&31)*8+fx; wy[line]=((v>>11)&1)*240+((v>>5)&31)*8+fy;
        for(int i=0;i<33;i++,x+=8){
            u8 tile=*ntp(0x2000|(p&0x0fff));
            u8 at=*ntp(0x23c0|(p&0x0c00)|((p>>4)&0x38)|((p>>2)&7));
            int ps=(at>>(((p>>4)&4)|(p&2)))&3;
            u16 a=((ppuctrl&0x10)<<8)+tile*16+fy; u8 lo=*chrp(a), hi=*chrp(a+8);
            for(int k=0;k<8;k++){ int px=x+k, c=((lo>>(7-k))&1)|(((hi>>(7-k))&1)<<1);
                if(px>=0&&px<256&&c&&(ppumask&8)&&(px>=8||(ppumask&2))) bg[px]=ps*4+c; }
            if((p&31)==31) p=(p&~31)^0x400; else p++;
        }
        if((v&0x7000)!=0x7000) v+=0x1000;
        else { int y=(v>>5)&31; v&=~0x7000; if(y==29){ y=0; v^=0x800; } else y=(y+1)&31; v=(v&~0x03e0)|(y<<5); }
    }
    u8 spr[256]={0}, behind[256]={0}, white[256]={0}, tint[256]={0}; int count=0, h=(ppuctrl&0x20)?16:8;
    u8 mine[256]={0};
    for(int i=0;i<64&&(ppumask&0x10);i++){
        u8 *o=oam+i*4; int row=line-o[0]-1; if(row<0||row>=h) continue;
        if(blade_hidden(o)) continue;          /* the rigid thrust blade: fx.h draws a swing instead */
        (void)count;
        if(o[2]&0x80) row=h-1-row;
        u16 a; if(h==16) a=((o[1]&1)<<12)+(o[1]&0xfe)*16+(row&7)+(row>=8?16:0);
               else a=((ppuctrl&8)<<9)+o[1]*16+row;
        u8 lo=*chrp(a), hi=*chrp(a+8);
        int wear=dress_of(o,row), me=hero_sprite(o) ? 1 : mob_sprite(o) ? 2 : 0;
        int hurt=flash_of(o), shake = hurt ? ((hurt>>1)&1 ? 1 : -1)*(1+(hurt>8)) : 0;
        for(int k=0;k<8;k++){ int b=(o[2]&0x40)?k:7-k, px=o[3]+k+shake, c=((lo>>b)&1)|(((hi>>b)&1)<<1);
            if(wear==2 && c){ int tx=(o[2]&0x40)?7-k:k; c=rapier(o[1],tx,row&7,c); }
            if(!c||px<0||px>255||(px<8&&!(ppumask&4))) continue;
            if(i==0&&bg[px]&&px<255) vbl|=0x40;
            if(!spr[px]){ spr[px]=16+(o[2]&3)*4+c; behind[px]=me?0:o[2]&0x20; mine[px]=me; white[px]=hurt && (hurt&2); tint[px]=wear; } }
    }
    for(int x=0;x<256;x++){ int c=bg[x]; if(spr[x]&&!(c&&behind[x])) c=spr[x]; int col=pal[c]&63; if(white[x]&&c>=16&&col!=0x0f) col=0x30;
        if(c>=16 && tint[x]==1 && (c&3)==2) col=dress_cloth[dress];
        if(c>=16 && tint[x]==2 && col!=0x0f) col=(c&3)==2 ? dress_cloth[dress] : dress_blade[dress];
        out[x]=0xff000000|rgb[col]; mark[line*RIMW+RIMX+x]=spr[x] ? mine[x] : 0; isspr[line*256+x]=c>=16; nesc[line*256+x]=col; bgsub[line*256+x]=bg[x]>>2; }
}
