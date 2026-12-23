/* 6502 interpreter + MMC3 + minimal NES timing.  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "plat.h"
typedef uint8_t u8; typedef uint16_t u16;
static u8 prg[262144], ram[2048], wram[8192], hit[262144];
static u8 A,X,Y,S=0xFD,P=0x24; static u16 PC;
static u8 bsel, bank[8], irq_latch, irq_count, irq_reload, irq_on, irq_pend, ppuctrl, ppumask, vbl;

#include <SDL3/SDL.h>
#include "ppu.h"
#include "apu.h"
static int dma;
static int prgoff(u16 a){                     /* CPU address -> PRG offset */
    int w=(a-0x8000)>>13, swap=bsel&0x40, b;
    if(w==0) b=swap?30:bank[6]; else if(w==1) b=bank[7];
    else if(w==2) b=swap?bank[6]:30; else b=31;
    return (b&31)*8192+(a&0x1fff);
}
static u8 rd(u16 a){
    if(a<0x2000) return ram[a&0x7ff];
    if(a>=0x8000) return prg[prgoff(a)];
    if(a>=0x6000) return wram[a&0x1fff];
    if(a<0x4000){
        if((a&7)==2){ u8 r=vbl; vbl&=~0x80; wtog=0; return r; }
        if((a&7)==4) return oam[oamaddr];
        if((a&7)==7) return ppudata_rd();
        return 0; }
    if(a==0x4016){ if(strobe) return 0x40|(pad&1); u8 r=padshift&1; padshift=padshift>>1|0x80; return 0x40|r; }
    if(a==0x4015) return apu_status();
    return 0;
}
static void wr(u16 a,u8 v){
    if(a<0x2000){ ram[a&0x7ff]=v; return; }
    if(a>=0x6000 && a<0x8000){ wram[a&0x1fff]=v; return; }
    if(a<0x4000){ ppu_wr(a&7,v); return; }
    if(a==0x4014){ dma=1; for(int i=0;i<256;i++) oam[(u8)(oamaddr+i)]=rd(v<<8|i); return; }
    if(a==0x4017){ fc_mode=v>>7; fc_inhibit=v&0x40; if(fc_inhibit) frame_irq=0; fc=0; if(fc_mode){ quarter(); half(); } return; }
    if(a>=0x4000&&a<=0x4015){ apu_wr(a,v); return; }
    if(a==0x4016){ strobe=v&1; if(strobe) padshift=pad; return; }
    if(a<0x8000) return;
    switch(a&0xe001){
    case 0x8000: bsel=v; break;       case 0x8001: bank[bsel&7]=v; break;
    case 0xa000: mirror_h=v&1; break;
    case 0xc000: irq_latch=v; break;  case 0xc001: irq_reload=1; break;
    case 0xe000: irq_on=0; irq_pend=0; break; case 0xe001: irq_on=1; break;
    }
}
static u16 rd16(u16 a){ return rd(a)|rd(a+1)<<8; }
static void push(u8 v){ ram[0x100+S--]=v; }
static u8 pop(void){ return ram[0x100+(u8)++S]; }
static void nz(u8 v){ P=(P&~0x82)|(v&0x80)|(v?0:2); }
static void irq(u16 vec,int brk){ push(PC>>8); push(PC); push((P&~0x10)|0x20|(brk?0x10:0)); P|=4; PC=rd16(vec); }
static void adc(u8 m){ int r=A+m+(P&1); P=(P&~0x41)|(r>255)|((~(A^m)&(A^r)&0x80)>>1); A=r; nz(A); }
static void cmp(u8 r,u8 m){ P=(P&~1)|(r>=m); nz(r-m); }
static u8 shift(int op,u8 v){
    int c=P&1; P&=~1;
    switch(op){ case 0: P|=v>>7; v<<=1; break;          /* ASL */
                case 1: P|=v>>7; v=v<<1|c; break;       /* ROL */
                case 2: P|=v&1; v>>=1; break;           /* LSR */
                default: P|=v&1; v=v>>1|c<<7; }         /* ROR */
    nz(v); return v;
}
static const u8 cyc[256]={
7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5, 2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7};

/* filled in when the game's damage routine writes an object's new health (PRG $35141: STA $03C0,Y) */
static struct { int now, max, dead, age, x, y, tall; } foe[32];
static struct { int x,y,dmg,killed,slot,xp; } hits[16]; static int hitn;
enum { IFRAMES=45 };                 /* 3/4 second */
static int immune[32];              /* frames during which that enemy cannot hurt the hero */
static int talk_who=-1, talk_age=99;           /* person in reach (age 0 while there is one) */
static int fx_on, hd_on;
static void damage_seen(void){
    int i=Y; if(i<13||i>31) return;
    if(hitn<16){ hits[hitn].x=ram[0x90+i]<<8|ram[0x70+i]; hits[hitn].y=ram[0xd0+i]*240+ram[0xb0+i]; hits[hitn].dmg=ram[0x10]; hits[hitn].killed=!(P&1); hits[hitn].slot=i; hits[hitn].xp=-1; hitn++; }
    int old=(A+ram[0x10])&255;                     /* $10 still holds the damage just taken off */
    if(old>foe[i].max) foe[i].max=old;
    immune[i]=IFRAMES;
    foe[i].now=A; foe[i].dead=!(P&1); foe[i].age=0;
    foe[i].x=ram[0x90+i]<<8|ram[0x70+i]; foe[i].y=ram[0xd0+i]*240+ram[0xb0+i];           /* carry clear: it went below zero */
}
/* Gameplay modifiers, set in the Options menu: indexes into these percent tables (100 = unchanged) */
static const int pct_atk[6]={0,100,150,200,300,500}, pct_xp[7]={0,100,150,200,300,500,1000}, pct_dmg[7]={0,25,50,75,100,150,200};
static int xp_pop=-1, xp_px, xp_py;                          /* exp just awarded and where the enemy was */
static int mod_chg=3;                                         /* sword charge delay in tenths of a second, 0-10 */
static int mod_ohd;                                           /* any damage the hero takes kills (Options: one hit death) */
static int mod_atk=1, mod_xp=1, mod_dmg=4;                 /* indexes into those: the normal value is 100 */
static int scale(int v,int pct){ if(v<=0||pct<=0) return pct<=0?0:v; int r=v*pct/100; return r<1?1:r>255?255:r; }
static int lvl_old[6], lvl_flag, lvl_on;                  /* stats just before a level-up, for the level-up screen */
static void stats(int sw,int ar,int sh,int ac,int*atk,int*da,int*ds);
static int wide_on; static int cam_x(void), cam_y(void);                 /* defined with the wide view */
static int step(void){
    if(PC>=0x8000 && !ghost){ int o=prgoff(PC);
        if(o==0x3513b && mod_atk!=1) ram[0x10]=scale(ram[0x10],pct_atk[mod_atk]);        /* LDA $03C0,Y: damage the hero deals */
        else if(o==0x3524e && !(A&0x80)){                 /* after LDA $0520,Y in the routine the kill calls: A is the exp this enemy is worth */
            if(mod_xp!=1){ A=scale(A,pct_xp[mod_xp]); if(A>127) A=127; }      /* stays under $80, which the game reads as "none" */
            xp_pop=A; xp_px=ram[0x90+Y]<<8|ram[0x70+Y]; xp_py=ram[0xd0+Y]*240+ram[0xb0+Y]; }
        else if(o==0x3540a && X==1){                       /* LDA $03C0,X: damage the hero takes */
            if(mod_ohd && ram[0x10]) ram[0x10]=255;        /* more than any life bar holds */
            else if(mod_dmg!=4) ram[0x10]=scale(ram[0x10],pct_dmg[mod_dmg]); }
    }
    if(PC>=0x8000 && !ghost && prgoff(PC)==0x35179 && !(ram[0x421]&0xf0)){
        /* LDA #0 / STA $0704 / STA $0705: the game throws away the exp left over after a level. Keep it instead:
           what is over the line carries into the next level. (At the top level the exp is still cleared.) */
        int xp=ram[0x704]|ram[0x705]<<8, next=ram[0x706]|ram[0x707]<<8; xp-=next; if(xp<0) xp=0;
        ram[0x704]=xp&255; ram[0x705]=xp>>8; PC+=8; }
    /* $370C1 is BPL after LDA $0380,X in the routine that counts a flying shot down: bit 7 there means the shot is off the
       game's 256-pixel screen, and it is removed. The picture is wider now, so keep it until it leaves that. */
    if(PC>=0x8000 && wide_on && hd_on && prgoff(PC)==0x370c1 && (P&0x80) && X>=2 && X<13){
        int sx=(ram[0x90+X]<<8|ram[0x70+X])-cam_x(), sy=ram[0xd0+X]*240+ram[0xb0+X]-cam_y();
        if(sx>=-72-8 && sx<256+72+8 && sy>=-8 && sy<224) P&=~0x80; }
    if(PC>=0x8000 && !ghost && prgoff(PC)==0x35188){      /* INC $0421: the hero is gaining a level */
        if(!lvl_flag){ lvl_old[0]=ram[0x421]; lvl_old[1]=ram[0x3c0]; lvl_old[2]=ram[0x709];
            stats(ram[0x711],ram[0x713],ram[0x714],ram[0x716],&lvl_old[3],&lvl_old[4],&lvl_old[5]); }     /* the first level of a chain: the screen shows where it started */
        lvl_flag=1;
    }
    if(PC>=0x8000 && !ghost && prgoff(PC)==0x35141) damage_seen();
    /* The game's own "Excellent! Your level is increased." box: the level-up screen replaces it. $351F4 is
       LDA #$21 / JSR $C125 (show message); go to the RTS at $351F9 and keep the game in play mode. */
    if(PC>=0x8000 && !ghost && prgoff(PC)==0x351f4){
        ram[0x41]=8;
        int xp=ram[0x704]|ram[0x705]<<8, next=ram[0x706]|ram[0x707]<<8;
        if(xp>=next && !(ram[0x421]&0xf0)) PC=0x916a - 0x8000 + 0x8000;       /* enough left over for another level: check again from the top ($3516A) */
        else PC+=5; }
    /* QoL: a wait before the charge starts to build (Options: charge delay). $35E13 is INC $06C0, reached every
       4th frame while the button is held; it is skipped, with its sound, until the delay has passed since the
       button went down. The fill speed is unchanged. $08 is the game's frame counter and counts down. */
    if(PC>=0x8000 && !ghost && !ram[0x6c0] && prgoff(PC)==0x35e13){
        static u8 seen, began;
        if((u8)(seen-ram[8])>4) began=ram[8];             /* the button was let go in between */
        seen=ram[8];
        if((u8)(began-ram[8]) < mod_chg*6) PC+=0x35e2b-0x35e13;
    }
    /* PRG $35508: the hero is touching person X and a conversation would start. $35534 is a plain return. */
    /* PRG $35658: the game is testing whether object $1B touches object Y. When $1B is the hero's sword (slot 2)
       and Y an enemy, use an area matching the drawn swing instead of the small patch at the thrust's tip.
       $3563E tries the next object, $3568D reports a hit. Off with the other effects (E). */
    if(PC>=0x8000 && ram[0x1b]==2 && fx_on && hd_on && ram[0x302]==0x4c && ram[0x4a2]==0x10 && prgoff(PC)==0x35658){
        int i=Y;
        if(i>=13 && i<32 && (ram[0x420+i]&31)){
            int dx=(ram[0x90+i]<<8|ram[0x70+i])-(ram[0x90]<<8|ram[0x70]);
            int dy=(ram[0xd0+i]*240+ram[0xb0+i])-(ram[0xd0]*240+ram[0xb0])+4;
            int d=ram[0x301]&3;                          /* 0 up, 1 right, 2 down, 3 left */
            int ahead = d==0?-dy : d==1?dx : d==2?dy : -dx, side = d&1?dy:dx;
            if((ahead>=0 && ahead<=28 && abs(side)<=20) || (abs(dx)<=10 && abs(dy)<=10)) PC+=0x35; else PC-=0x1a;
        }
    }
    /* PRG $354D0: touching a person is about to start a conversation. Skip it ($35534 is a plain return);
       talk_arm() starts it on a button press. People flagged 4 in $6E0 stop you as the game had them. */
    if(PC>=0x8000 && !ghost && !(ram[0x6e0+X]&4) && prgoff(PC)==0x354d0) PC+=0x64;
    /* PRG $353AC: an attacker (Y) is about to damage the hero (X=1). $353AB is a plain return. */
    if(PC>=0x8000 && X==1 && Y<32 && immune[Y] && prgoff(PC)==0x353ac) PC--;
    if(PC>=0x8000) hit[prgoff(PC)]=1;
    u16 at=PC; u8 op=rd(PC++); u16 ea=0;
    switch(op){                                   /* implied, stack, flow */
    case 0x00: PC++; irq(0xfffe,1); return 7;
    case 0x20: ea=rd16(PC); PC++; push(PC>>8); push(PC); PC=ea; return 6;
    case 0x40: P=(pop()&~0x10)|0x20; PC=pop(); PC|=pop()<<8; return 6;
    case 0x60: PC=pop(); PC|=pop()<<8; PC++; return 6;
    case 0x4c: PC=rd16(PC); return 3;
    case 0x6c: ea=rd16(PC); PC=rd(ea)|rd((ea&0xff00)|((ea+1)&0xff))<<8; return 5;
    case 0x08: push(P|0x30); return 3;  case 0x28: P=(pop()&~0x10)|0x20; return 4;
    case 0x48: push(A); return 3;       case 0x68: A=pop(); nz(A); return 4;
    case 0x18: P&=~1; return 2;  case 0x38: P|=1; return 2;  case 0x58: P&=~4; return 2;  case 0x78: P|=4; return 2;
    case 0xb8: P&=~0x40; return 2; case 0xd8: P&=~8; return 2; case 0xf8: P|=8; return 2;
    case 0x88: nz(--Y); return 2; case 0xc8: nz(++Y); return 2; case 0xca: nz(--X); return 2; case 0xe8: nz(++X); return 2;
    case 0x8a: nz(A=X); return 2; case 0x98: nz(A=Y); return 2; case 0xa8: nz(Y=A); return 2; case 0xaa: nz(X=A); return 2;
    case 0x9a: S=X; return 2;     case 0xba: nz(X=S); return 2; case 0xea: return 2;
    }
    if((op&0x1f)==0x10){                          /* branches */
        static const u8 f[4]={0x80,0x40,1,2}; int8_t d=rd(PC++);
        if(!!(P&f[op>>6])==((op>>5)&1)){ PC+=d; return 3; } return 2;
    }
    int cc=op&3, bbb=(op>>2)&7, aaa=op>>5;
    int yidx=(cc==2&&(aaa==4||aaa==5));           /* STX/LDX index with Y */
    switch(bbb){
    case 0: if(cc==1){ u8 z=rd(PC++)+X; ea=ram[z]|ram[(u8)(z+1)]<<8; } else ea=PC++; break;
    case 1: ea=rd(PC++); break;
    case 2: if(cc==2){ A=shift(aaa,A); return 2; } ea=PC++; break;
    case 3: ea=rd16(PC); PC+=2; break;
    case 4: { u8 z=rd(PC++); ea=(ram[z]|ram[(u8)(z+1)]<<8)+Y; } break;
    case 5: ea=(u8)(rd(PC++)+(yidx?Y:X)); break;
    case 6: ea=rd16(PC)+Y; PC+=2; break;
    default: ea=rd16(PC)+(yidx?Y:X); PC+=2; break;
    }
    if(cc==1) switch(aaa){
        case 0: nz(A|=rd(ea)); break; case 1: nz(A&=rd(ea)); break; case 2: nz(A^=rd(ea)); break;
        case 3: adc(rd(ea)); break;   case 4: wr(ea,A); break;      case 5: nz(A=rd(ea)); break;
        case 6: cmp(A,rd(ea)); break; default: adc(~rd(ea)); }
    else if(cc==2) switch(aaa){
        case 4: wr(ea,X); break; case 5: nz(X=rd(ea)); break;
        case 6: { u8 v=rd(ea)-1; wr(ea,v); nz(v); } break; case 7: { u8 v=rd(ea)+1; wr(ea,v); nz(v); } break;
        default: wr(ea,shift(aaa,rd(ea))); }
    else if(cc==0) switch(aaa){
        case 1: { u8 m=rd(ea); P=(P&~0xc2)|(m&0xc0)|((A&m)?0:2); } break;
        case 4: wr(ea,Y); break; case 5: nz(Y=rd(ea)); break;
        case 6: cmp(Y,rd(ea)); break; case 7: cmp(X,rd(ea)); break;
        default: goto bad; }
    else goto bad;
    return cyc[op];
bad: fprintf(stderr,"unimplemented opcode %02X at %04X (PRG %05X)\n",op,at,prgoff(at)); exit(1);
}

#define EXTRA_LINES 200     /* extra CPU time before vblank: removes the NES slowdown */
static int dots;
static void run(int d){
    for(dots+=d; dots>0; ){
        if((irq_pend||frame_irq||dmc_irq)&&!(P&4)){ irq(0xfffe,0); apu_tick(7); dots-=21; }
        int n=step(); apu_tick(n); dots-=n*3;
        if(dma){ apu_tick(513); dots-=513*3; dma=0; }
    }
}
static void frame(void){
    if(!ghost) snd_n=0;
    for(int line=0;line<262;line++){
        if(line==240) for(int c=EXTRA_LINES*114;c>0;) c-=step();
        if(line==241){ vbl|=0x80; if(ppuctrl&0x80){ irq(0xfffa,0); apu_tick(7); dots-=21; } }
        if(line==261){ vbl=0; if(ppumask&0x18) v=t; }
        if(line<240) render(line);
        run(260);
        if((line<240||line==261) && (ppumask&0x18)){       /* MMC3 counter clocks late in the line */
            if(!irq_count||irq_reload){ irq_count=irq_latch; irq_reload=0; } else irq_count--;
            if(!irq_count&&irq_on) irq_pend=1; }
        run(81);
    }
}
#include "hd.h"
/* F9 replay: last 5 seconds, both the game's own picture and what was shown (half size) */
#define RN 300
/* output size: picture height in real screen pixels (width follows the 8:7 picture). 0 = the whole screen at its own resolution */
static int res, windowed;
static int view_w(void);
static const struct { const char*name; int h; } sizes[6]={{"AUTO",0},{"720p",720},{"900p",900},{"1080p",1080},{"1440p",1440},{"4K",2160}};
static float scr_h;                         /* the display's height in real pixels, filled in by apply_size */
/* only the window sizes that fit this display are offered (AUTO always is) */
static int res_ok(int i){ return i==0 || !scr_h || sizes[i].h<=scr_h*0.9f; }
static void apply_size(SDL_Window*w){
    const SDL_DisplayMode*m=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(w));
    float den=SDL_GetWindowPixelDensity(w); if(den<=0) den=1;
    float screen=m ? m->h*(m->pixel_density>0?m->pixel_density:1) : 0; if(screen) scr_h=screen;
    if(!windowed){ SDL_SetWindowFullscreen(w,true); return; }              /* fullscreen: fill the display at its own resolution */
    int h=sizes[res].h ? sizes[res].h : (int)(screen*0.75f);               /* AUTO: three quarters of the screen's height */
    if(!screen && !h) h=720;
    if(screen && h>screen*0.9f) h=(int)(screen*0.9f);              /* a window that big would not fit: as large as fits, still a window */
    { SDL_SetWindowFullscreen(w,false); SDL_SyncWindow(w); SDL_RestoreWindow(w); SDL_SetWindowSize(w,(int)(h*view_w()/896.f/den+0.5f),(int)(h/den+0.5f)); }
}
static void save_size(void){ FILE*f=fopen("crystalis.cfg","w"); if(f){ fprintf(f,"%d %d 2\n",res,windowed); fclose(f); }
    if((f=fopen("crystalis.opts","w"))){ fprintf(f,"%d %d %d %d %d\n",pct_atk[mod_atk],pct_xp[mod_xp],pct_dmg[mod_dmg],mod_chg,mod_ohd); fclose(f); } }
static void load_size(void){ FILE*f=fopen("crystalis.cfg","r"); if(f){ int r=0,wd=0,v=0, n=fscanf(f,"%d %d %d",&r,&wd,&v);
        if(n>=3){ res=r<0?0:r>5?5:r; windowed=wd!=0; }                  /* current file: size number, windowed, version */
        else if(n==2){ windowed=wd!=0; res=3+(r<0?0:r>2?2:r); }         /* the previous file: 1080p, 1440p, 4K */
        else if(n==1){ windowed=r>0; res=r>0?(r>3?5:r+2):0; }           /* the first file: 0 = whole screen, 1-3 = 1080p, 1440p, 4K */
        fclose(f); }
    if((f=fopen("crystalis.opts","r"))){ int a,x,d,c=-1;                 /* percentages, so the lists can change */
        int oh=0; if(fscanf(f,"%d %d %d %d %d",&a,&x,&d,&c,&oh)>=3){ mod_ohd=oh==1; if(c>=0&&c<=10) mod_chg=c; for(int i=0;i<6;i++) if(pct_atk[i]==a) mod_atk=i; for(int i=0;i<7;i++){ if(pct_xp[i]==x) mod_xp=i; if(pct_dmg[i]==d) mod_dmg=i; } }
        fclose(f); } }
static void title(SDL_Window*w){
    char s[96]; snprintf(s,sizeof s,"Crystalis - %s art (F1) | %s sound (F2) | %s (F4)",hd_on?"NEW":"ORIGINAL",snd16?"16-BIT":"ORIGINAL",windowed?sizes[res].name:"fullscreen");
    SDL_SetWindowTitle(w,s);
}
/* battery RAM -> disk, like the cartridge: written to a temp file first so a crash cannot truncate the save */
static void save_wram(void){
    static u8 last[8192]; static int have;
    if(have && !memcmp(last,wram,sizeof wram)) return;
    FILE*f=fopen("crystalis.sav.tmp","wb"); if(!f){ perror("save"); return; }
    int ok=fwrite(wram,1,sizeof wram,f)==sizeof wram; ok&=!fclose(f);
    if(ok && !plat_replace("crystalis.sav.tmp","crystalis.sav")){ memcpy(last,wram,sizeof wram); have=1; } else perror("save");
}
#include "slots.h"
/* Save and load a slot. Loading also rewinds the game's own save, so that is backed up first. */
static int slot_save(int n){
    int ok=0; state_io("save.tmp",1);
    if(plat_replace("save.tmp",slot_path(n))) perror("save slot"); else { ok=1; cur_slot=n; printf("saved slot %d\n",n); }
    slots_scan(); fflush(stdout); return ok;
}
static int slot_load(int n){
    if(!n || !slot_used(n)){ printf("no save in that slot yet\n"); fflush(stdout); return 0; }
    { struct stat want, have; state_io("size.tmp",1); int ok=!stat("size.tmp",&want) && !stat(slot_path(n),&have) && want.st_size==have.st_size; remove("size.tmp");
      if(!ok){ printf("slot %d cannot be loaded (damaged or from another version)\n",n); fflush(stdout); return 0; } }
    lvl_on=lvl_flag=0;
    save_wram();
    FILE*in=fopen("crystalis.sav","rb"), *out=fopen("crystalis.sav.bak","wb");
    if(in&&out){ static u8 b[8192]; size_t got=fread(b,1,sizeof b,in); fwrite(b,1,got,out); }
    if(in) fclose(in); if(out) fclose(out);
    state_io(slot_path(n),0); irq_pend=0; cur_slot=n; printf("loaded slot %d\n",n); fflush(stdout); return 1;
}
#include "menu.h"
#include "minimap.h"
#include "wide.h"
#include "hpbar.h"
#include "fx.h"
#include "shop.h"
#include "title.h"
#include "levelup.h"
static uint32_t (*r_game)[240*256], (*r_shown)[480*512]; static int r_pos, r_len;    /* allocated on first use: only with the debugging keys on */
static int devkeys;
static void replay_add(void){
    if(!devkeys) return;
    if(!r_game){ r_game=calloc(RN,sizeof *r_game); r_shown=calloc(RN,sizeof *r_shown); if(!r_game||!r_shown){ free(r_game); free(r_shown); r_game=NULL; r_shown=NULL; devkeys=0; return; } }
    memcpy(r_game[r_pos],fb,sizeof fb);
    #pragma omp parallel for schedule(static) num_threads(8)
    for(int y=0;y<480;y++) for(int x=0;x<512;x++) r_shown[r_pos][y*512+x]=wide[y*2*OUTW+EXT*4+x*2];   /* the middle of the finished picture, effects included */
    r_pos=(r_pos+1)%RN; if(r_len<RN) r_len++;
}
static void replay_save(void){
    if(!r_game) return;
    char nm[32]; int n=0; FILE*f;
    do{ snprintf(nm,sizeof nm,"replay%d.raw",++n); f=fopen(nm,"rb"); if(f) fclose(f); }while(f);
    if(!(f=fopen(nm,"wb"))){ perror(nm); return; }
    for(int i=0;i<r_len;i++){ int k=(r_pos-r_len+i+RN)%RN; fwrite(r_game[k],1,sizeof r_game[k],f); fwrite(r_shown[k],1,sizeof r_shown[k],f); }
    fclose(f); printf("saved %s (%d frames)\n",nm,r_len);
}
static int view_w(void){ return OUTW; }
static int style_of(SDL_Gamepad*g){
    switch(SDL_GetGamepadType(g)){
        case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return 2;
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        case SDL_GAMEPAD_TYPE_GAMECUBE: return 3;
        default: return 1;
    }
}


/* ---- file checksums, to tell the exact ROM this was made for ---- */
static uint32_t crc32_of(const u8*d,size_t n){ uint32_t c=~0u; for(size_t i=0;i<n;i++){ c^=d[i]; for(int k=0;k<8;k++) c=c>>1^(0xedb88320u&-(c&1)); } return ~c; }
#define ROL(x,n) ((x)<<(n)|(x)>>(32-(n)))
static void md5_of(const u8*d,size_t n,u8 out[16]){
    static const uint32_t K[64]={0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
    static const int S[64]={7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21};
    uint32_t a0=0x67452301,b0=0xefcdab89,c0=0x98badcfe,d0=0x10325476;
    size_t total=((n+8)/64+1)*64; u8*m=calloc(total,1); memcpy(m,d,n); m[n]=0x80; uint64_t bits=(uint64_t)n*8; for(int i=0;i<8;i++) m[total-8+i]=bits>>(8*i);
    for(size_t o=0;o<total;o+=64){ uint32_t M[16]; for(int i=0;i<16;i++) M[i]=m[o+i*4]|m[o+i*4+1]<<8|m[o+i*4+2]<<16|(uint32_t)m[o+i*4+3]<<24;
        uint32_t A=a0,B=b0,C=c0,D=d0;
        for(int i=0;i<64;i++){ uint32_t F; int g; if(i<16){F=(B&C)|(~B&D);g=i;} else if(i<32){F=(D&B)|(~D&C);g=(5*i+1)%16;} else if(i<48){F=B^C^D;g=(3*i+5)%16;} else {F=C^(B|~D);g=(7*i)%16;}
            F=F+A+K[i]+M[g]; A=D; D=C; C=B; B=B+ROL(F,S[i]); }
        a0+=A; b0+=B; c0+=C; d0+=D; }
    free(m); uint32_t r[4]={a0,b0,c0,d0}; for(int i=0;i<16;i++) out[i]=r[i/4]>>(8*(i%4));
}
static void sha1_of(const u8*d,size_t n,u8 out[20]){
    uint32_t h[5]={0x67452301,0xEFCDAB89,0x98BADCFE,0x10325476,0xC3D2E1F0};
    size_t total=((n+8)/64+1)*64; u8*m=calloc(total,1); memcpy(m,d,n); m[n]=0x80; uint64_t bits=(uint64_t)n*8; for(int i=0;i<8;i++) m[total-1-i]=bits>>(8*i);
    for(size_t o=0;o<total;o+=64){ uint32_t w[80]; for(int i=0;i<16;i++) w[i]=(uint32_t)m[o+i*4]<<24|m[o+i*4+1]<<16|m[o+i*4+2]<<8|m[o+i*4+3];
        for(int i=16;i<80;i++) w[i]=ROL(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
        uint32_t a=h[0],b=h[1],c=h[2],dd=h[3],e=h[4];
        for(int i=0;i<80;i++){ uint32_t f,k; if(i<20){f=(b&c)|(~b&dd);k=0x5A827999;} else if(i<40){f=b^c^dd;k=0x6ED9EBA1;} else if(i<60){f=(b&c)|(b&dd)|(c&dd);k=0x8F1BBCDC;} else {f=b^c^dd;k=0xCA62C1D6;}
            uint32_t t=ROL(a,5)+f+e+k+w[i]; e=dd; dd=c; c=ROL(b,30); b=a; a=t; }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=dd; h[4]+=e; }
    free(m); for(int i=0;i<20;i++) out[i]=h[i/4]>>(24-8*(i%4));
}
static int hex_is(const u8*v,int n,const char*hex){ char s[48]; for(int i=0;i<n;i++) sprintf(s+i*2,"%02X",v[i]); return !strcmp(s,hex); }
/* the file this was made for: whole file, header included */
#define ROM_SIZE 393232
#define ROM_CRC 0xF8F1865Du
#define ROM_MD5 "7F305A2C8E55806C29BF7CEB036E83BD"
#define ROM_SHA1 "C9144B473AC2A3B9BF3EA8054AFF565460E5B2D4"
/* ---- where the ROM is: asked for once, kept in crystalis.rom, asked again only if it goes missing ---- */
static char rom_path[1024];
enum { ROM_OK, ROM_MISSING, ROM_BAD, ROM_HASH };
static int rom_load(const char*p){
    FILE*f=fopen(p,"rb"); if(!f) return ROM_MISSING;
    static u8 file[ROM_SIZE+1]; size_t n=fread(file,1,sizeof file,f); fclose(f);
    const u8*h=file, *tp=file+16, *tc=file+16+sizeof prg;
    if(n<16 || memcmp(h,"NES\x1a",4) || ((h[6]>>4)|(h[7]&0xf0))!=4 || n<16+sizeof prg+sizeof chr
       || tp[0x35106]!=0x90 || tp[0x35107]!=0x1d) return ROM_BAD;        /* not a mapper-4 NES file with the code the patches hook into */
    u8 m[16], s[20]; md5_of(file,n,m); sha1_of(file,n,s);
    if(n!=ROM_SIZE || crc32_of(file,n)!=ROM_CRC || !hex_is(m,16,ROM_MD5) || !hex_is(s,20,ROM_SHA1)) return ROM_HASH;     /* a different dump or an altered file */
    memcpy(prg,tp,sizeof prg); memcpy(chr,tc,sizeof chr);
    /* QoL: no level gates. Skips "BCC no_damage" after comparing player level with the enemy's requirement. */
    if(!getenv("KEEP_LEVEL_GATES")){ prg[0x35106]=prg[0x35107]=0xea; }
    { char full[PATH_MAX]; snprintf(rom_path,sizeof rom_path,"%s",plat_abspath(p,full,sizeof full)?full:p); }        /* kept absolute, so it works from any folder */
    return ROM_OK;
}
static void rom_remember(void){ FILE*f=fopen("crystalis.rom","w"); if(f){ fprintf(f,"%s\n",rom_path); fclose(f); } }
static int rom_saved(char*out,int n){ FILE*f=fopen("crystalis.rom","r"); if(!f) return 0; int ok=fgets(out,n,f)!=NULL; fclose(f);
    if(ok){ out[strcspn(out,"\r\n")]=0; ok=out[0]!=0; } return ok; }
static char rom_picked[1024]; static volatile int rom_picked_flag;
static void SDLCALL rom_dialog_done(void*u,const char*const*list,int filter){ (void)u; (void)filter;
    if(list && list[0]){ snprintf(rom_picked,sizeof rom_picked,"%s",list[0]); rom_picked_flag=1; } else rom_picked_flag=-1; }
/* A plain screen asking for the ROM. why: 0 = first run, 1 = the saved ROM could not be found. Returns 1 once a good ROM is loaded. */
static int rom_first_rc;                 /* what went wrong with the ROM found at launch */
static int rom_prompt(SDL_Window*w,SDL_Renderer*r,int why,const char*old){
    char note[160]=""; int busy=0, dropped=0;
    SDL_Gamepad*gp=NULL; { int gn=0; SDL_JoystickID*ids=SDL_GetGamepads(&gn); if(ids&&gn) gp=SDL_OpenGamepad(ids[0]); SDL_free(ids); }
    if(why && rom_first_rc==ROM_HASH) snprintf(note,sizeof note,"CHECKSUMS DO NOT MATCH THIS ROM");
    else if(why && rom_first_rc==ROM_BAD) snprintf(note,sizeof note,"NOT A CRYSTALIS (USA) ROM");
    for(;;){
        SDL_Event e; int browse=0; char drop[1024]="";
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_EVENT_QUIT || (e.type==SDL_EVENT_KEY_DOWN && e.key.scancode==SDL_SCANCODE_ESCAPE)) return 0;
            if(e.type==SDL_EVENT_KEY_DOWN && (e.key.scancode==SDL_SCANCODE_RETURN||e.key.scancode==SDL_SCANCODE_KP_ENTER||e.key.scancode==SDL_SCANCODE_SPACE)) browse=1;
            if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) browse=1;
            if(e.type==SDL_EVENT_GAMEPAD_ADDED && !gp) gp=SDL_OpenGamepad(e.gdevice.which);
            if(e.type==SDL_EVENT_GAMEPAD_REMOVED && gp && e.gdevice.which==SDL_GetGamepadID(gp)){ SDL_CloseGamepad(gp); gp=NULL; }
            if(e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN){          /* the bottom button confirms (the right one on Nintendo pads, where it is called A) */
                int nin=gp && style_of(gp)==3, b=e.gbutton.button;
                if(b==SDL_GAMEPAD_BUTTON_START || b==(nin?SDL_GAMEPAD_BUTTON_EAST:SDL_GAMEPAD_BUTTON_SOUTH)) browse=1;
                if(b==SDL_GAMEPAD_BUTTON_BACK) return 0; }
            if(e.type==SDL_EVENT_DROP_FILE && e.drop.data) snprintf(drop,sizeof drop,"%s",e.drop.data);
        }
        if(rom_picked_flag){ if(rom_picked_flag>0) snprintf(drop,sizeof drop,"%s",rom_picked); rom_picked_flag=0; busy=0; }
        if(browse && !busy){
            static const SDL_DialogFileFilter flt[]={{"NES ROM","nes"},{"All files","*"}};
            char dir[1024]=""; if(old && old[0]){ snprintf(dir,sizeof dir,"%s",old); char*s=strrchr(dir,'/'); if(s) s[1]=0; else dir[0]=0; }
            busy=1; SDL_ShowOpenFileDialog(rom_dialog_done,NULL,w,flt,2,dir[0]?dir:NULL,false); }
        if(drop[0]){ int rc=rom_load(drop);
            if(rc==ROM_OK){ rom_remember(); return 1; }
            snprintf(note,sizeof note,"%s",rc==ROM_MISSING?"ROM NOT FOUND":rc==ROM_HASH?"CHECKSUMS DO NOT MATCH THIS ROM":"NOT A CRYSTALIS (USA) ROM"); why=1; dropped=1; }
        int ow,oh; SDL_GetRenderOutputSize(r,&ow,&oh); float sc=oh/240.f; if(sc<1) sc=1;
        SDL_SetRenderScale(r,sc,sc); SDL_SetRenderDrawColor(r,16,16,40,255); SDL_RenderClear(r);
        float W=ow/sc;
        const char*lines[8]; int n=0; SDL_Color col[8];
        lines[n]="CRYSTALIS"; col[n++]=(SDL_Color){248,216,72,255};
        if(why){ lines[n]=note[0]?note:"ROM NOT FOUND"; col[n++]=(SDL_Color){255,96,96,255}; }
        if(why && !dropped && old && old[0]){ lines[n]=old; col[n++]=(SDL_Color){168,176,224,255}; }
        lines[n]=why?"SELECT THE ROM'S NEW LOCATION":"SELECT YOUR ROM (CRYSTALIS (USA), INES HEADER):"; col[n++]=(SDL_Color){255,255,255,255};
        static char browse_txt[64]; { int st=gp?style_of(gp):0; if(gp) snprintf(browse_txt,sizeof browse_txt,"PRESS ENTER, CLICK OR %s TO BROWSE",st==2?"CROSS":"A"); else snprintf(browse_txt,sizeof browse_txt,"PRESS ENTER OR CLICK TO BROWSE"); }
        lines[n]=busy?"CHOOSING A FILE...":browse_txt; col[n++]=(SDL_Color){112,232,112,255};
        lines[n]="OR DRAG THE .NES FILE ONTO THIS WINDOW"; col[n++]=(SDL_Color){168,176,224,255};
        lines[n]=gp?"ESC OR BACK TO QUIT":"ESC TO QUIT"; col[n++]=(SDL_Color){120,128,176,255};
        float y=34; for(int i=0;i<n;i++){ SDL_SetRenderDrawColor(r,col[i].r,col[i].g,col[i].b,255);
            float tw=(float)strlen(lines[i])*SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE; if(tw>W-8){ tw=W-8; }
            { char cut[160]; const char*t=lines[i]; int mx=(int)((W-8)/8); if((int)strlen(t)>mx && mx>8){ snprintf(cut,sizeof cut,"...%s",t+strlen(t)-(mx-3)); t=cut; }   /* a long path: keep its end */
                SDL_RenderDebugText(r,(W-(float)strlen(t)*8)/2<0?0:(W-(float)strlen(t)*8)/2,y,t); } y+=i==0?28:18; (void)tw; }
        { static const char*foot[4]={"EXPECTED FILE, WITH HEADER (393232 BYTES):","CRC32: F8F1865D","MD5:   7F305A2C8E55806C29BF7CEB036E83BD","SHA-1: C9144B473AC2A3B9BF3EA8054AFF565460E5B2D4"};
          float fy=240-6-4*12; SDL_SetRenderDrawColor(r,96,104,150,255);
          for(int i=0;i<4;i++){ float fx=(W-(float)strlen(foot[i])*8)/2; if(i>0) fx=(W-47*8)/2; SDL_RenderDebugText(r,fx<0?0:fx,fy+i*12,foot[i]); } }
        SDL_RenderPresent(r); SDL_SetRenderScale(r,1,1); SDL_Delay(16);
    }
}

static void boot_state(int shot){
    FILE*f;
    if(!shot && (f=fopen("crystalis.sav","rb"))){ if(fread(wram,1,sizeof wram,f)!=sizeof wram) memset(wram,0,sizeof wram); fclose(f); }
    bank[7]=1; PC=rd16(0xfffc);
    if(!shot){ slots_adopt(); slots_scan(); front_on=!getenv("LOAD_STATE"); front_row=slot_latest()?0:1; }
    if(getenv("LOAD_STATE")) state_io(getenv("LOAD_STATE"),0);
}
int main(int argc,char**argv){
    int shot=argc>4&&!strcmp(argv[2],"--shot");
    const char*given=(argc>=2 && strncmp(argv[1],"--",2))?argv[1]:NULL;       /* a path on the command line wins */
    static char given_abs[PATH_MAX];
    { const char*b=SDL_GetBasePath(); char m[PATH_MAX+16]; snprintf(m,sizeof m,"%sdevkeys",b?b:"./"); devkeys=plat_access(m,F_OK)==0; }   /* F9 replay / F12 state capture: debugging aids, off in a release */
    if(given && plat_abspath(given,given_abs,sizeof given_abs)) given=given_abs;                    /* the data folder below changes the working directory */
    if(!shot){
        /* Saves, settings and the remembered ROM path live in the user's data folder; a file called "portable" next to the
           program keeps them beside it instead (and that is also where a read-only install would fail). */
        const char*base=SDL_GetBasePath(); char mark[PATH_MAX+16]; snprintf(mark,sizeof mark,"%sportable",base?base:"./");
        const char*dir=plat_access(mark,F_OK)==0 ? base : SDL_GetPrefPath("CrystalisHD","Crystalis");
        if(dir && plat_chdir(dir)) perror("data folder");
    }
    int why=-1; char old[PATH_MAX]="";                                           /* why: -1 = loaded, 0 = never set, 1 = gone missing */
    if(shot && !given){ fprintf(stderr,"usage: crystalis [rom] [--shot frames out.bmp [startframe...]]\n"); return 2; }
    if(given){ int rc=rom_first_rc=rom_load(given); if(rc){ fprintf(stderr,"cannot read ROM\n"); if(shot) return 1; why=1; snprintf(old,sizeof old,"%s",given); } }
    else if(rom_saved(old,sizeof old)){ if((rom_first_rc=rom_load(old))) why=1; }
    else why=0;
    if(shot){ boot_state(1); }
    if(getenv("LOAD_STATE") && 0){}
    if(shot){

        int n=atoi(argv[3]); if(getenv("SHOWPAL")){ for(int i=0;i<16;i++) fprintf(stderr,"%d,",pal[i]); } FILE*wav=getenv("AUDIO_OUT")?fopen(getenv("AUDIO_OUT"),"wb"):NULL;
        for(int i=0;i<n;i++){ if(i==60 && getenv("SWAPTEST")) for(int k=atoi(getenv("SWAPTEST"));k>0;k--) swap_sword(1); pad=0; if(i>=120 && getenv("SWAPTEST")) pad=1; for(int k=5;k<argc;k++){ int s=atoi(argv[k]); if(i>=s&&i<s+6) pad=8; } frame(); if(wav) fwrite(snd,4,snd_n*2,wav); if(getenv("DUMP")){ FILE*df=fopen(getenv("DUMP"),i?"ab":"wb"); fwrite(fb,1,sizeof fb,df); fclose(df); } }
        if(wav) fclose(wav);
        ghosts(); upscale();
        if(getenv("MENUTEST")){ slots_scan(); sscanf(getenv("MENUTEST"),"%d,%d,%d",&mcat,&mrow,&msub); menu_draw(); }
        widen(); minimap(); hp_track(); fx_tick(); fx_draw(); rim_draw(); hp_draw();
        if(getenv("FRONTTEST")){ sscanf(getenv("FRONTTEST"),"%d,%d",&front_page,&front_row); slots_scan(); front_draw(); }
        SDL_Surface*sf=SDL_CreateSurfaceFrom(WW,960,SDL_PIXELFORMAT_ARGB8888,wide,WW*4);
        return !SDL_SaveBMP(sf,argv[4]);
    }
    if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMEPAD|SDL_INIT_AUDIO)){ fprintf(stderr,"%s\n",SDL_GetError()); return 1; }
    SDL_Window*w; SDL_Renderer*r;
    SDL_CreateWindowAndRenderer("Crystalis - NEW art (F1)",1200,672,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY,&w,&r);
    if(why>=0){ if(!rom_prompt(w,r,why,old)){ SDL_Quit(); return 0; } }
    boot_state(0);
    load_size(); SDL_SyncWindow(w); apply_size(w);
    title(w);
    SDL_SetRenderLogicalPresentation(r,view_w(),896,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_Texture*tx=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,WW,960);
    SDL_SetTextureScaleMode(tx,SDL_SCALEMODE_PIXELART);
    SDL_AudioSpec spec={SDL_AUDIO_F32,2,48000};
    SDL_AudioStream*au=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,NULL,NULL);
    if(au) SDL_ResumeAudioStreamDevice(au); else fprintf(stderr,"no audio: %s\n",SDL_GetError());
    int vsync_on=SDL_SetRenderVSync(r,1) && (SDL_GetRenderVSync(r,&(int){0}), 1); Uint64 half_ns=8333333;
    { int vs=0; if(!SDL_GetRenderVSync(r,&vs) || vs!=1) vsync_on=0; }
    { const SDL_DisplayMode*dm=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(w)); if(dm && dm->refresh_rate>30) half_ns=(Uint64)(500000000.0/dm->refresh_rate); }
    SDL_Gamepad*gp=NULL; Uint64 next=SDL_GetTicksNS(); int held=0, swallow=0; Uint64 menu_ok_at=0; int was_blocked=0; static uint32_t behind[W4*H4], wsave[OUTW*960];
    for(int run=1;run;){
        /* The menu must not open from the press that closes the level-up screen or a shop, nor during the moments around them */
        int menu_blocked = lvl_on || shop_on || shop_auto || door_dark || shop_fade || shop_leaving;
        if(was_blocked && !menu_blocked) menu_ok_at=SDL_GetTicks()+350;
        was_blocked=menu_blocked;
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_EVENT_QUIT) run=0;
            if(e.type==SDL_EVENT_KEY_DOWN) pad_style=0;
            if(front_on && ((e.type==SDL_EVENT_KEY_DOWN && e.key.scancode!=SDL_SCANCODE_F4) || e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN)){
                if(gp) if(e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) pad_style=style_of(gp);
                continue; }
            if(gp && (e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN || (e.type==SDL_EVENT_GAMEPAD_AXIS_MOTION && abs(e.gaxis.value)>16000))) pad_style=style_of(gp);
            if(e.type==SDL_EVENT_GAMEPAD_REMOVED && gp && e.gdevice.which==SDL_GetGamepadID(gp)){ SDL_CloseGamepad(gp); gp=NULL; pad_style=0;
                int n=0; SDL_JoystickID*ids=SDL_GetGamepads(&n); if(ids&&n) gp=SDL_OpenGamepad(ids[0]); SDL_free(ids); }
            if(e.type==SDL_EVENT_KEY_DOWN&&!e.key.repeat){
                if(e.key.scancode==SDL_SCANCODE_F1){ hd_on=!hd_on; title(w); }
                if(e.key.scancode==SDL_SCANCODE_F2){ snd16=!snd16; title(w); }
                if(e.key.scancode==SDL_SCANCODE_F3) shadows_on=!shadows_on;
                if(e.key.scancode==SDL_SCANCODE_W) wide_on=!wide_on;
                if(e.key.scancode==SDL_SCANCODE_L) light_mode=(light_mode+1)%3;
                if(e.key.scancode==SDL_SCANCODE_E) fx_on=!fx_on;
                if(e.key.scancode==SDL_SCANCODE_F4){ windowed=!windowed; apply_size(w); save_size(); title(w); }
                if(e.key.scancode==SDL_SCANCODE_F11) SDL_SetWindowFullscreen(w,!(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN));
                if(e.key.scancode==SDL_SCANCODE_M){ map_on=!map_on; }
                if(e.key.scancode==SDL_SCANCODE_F9 && devkeys) replay_save();
                if(e.key.scancode==SDL_SCANCODE_F5){ int n=cur_slot; for(int i=SLOTS;!cur_slot&&i>0;i--) if(!slot_used(i)) n=i;
                    if(n) slot_save(n); else printf("all slots are full: save from the menu\n"); }
                if(e.key.scancode==SDL_SCANCODE_TAB || (e.key.scancode==SDL_SCANCODE_RETURN && !(e.key.mod&SDL_KMOD_SHIFT) && (menu_on||in_play()))){ if(menu_on) menu_on=0; else if(in_play() && !menu_blocked && SDL_GetTicks()>=menu_ok_at){ menu_on=1; msub=0; mrow=0; memcpy(behind,hd,sizeof hd); } }
                if(!menu_on && e.key.scancode==SDL_SCANCODE_A) swap_sword(-1);
                if(!menu_on && e.key.scancode==SDL_SCANCODE_S) swap_sword(1);
                if(e.key.scancode==SDL_SCANCODE_F8){ menu_on=0; slot_load(cur_slot); hp_reset(); fx_reset(); shop_on=shop_wait=shop_done=shop_auto=shop_leaving=shop_fade=door_dark=0; }
                if(e.key.scancode==SDL_SCANCODE_F12 && devkeys){ int n=0; char nm[32]; FILE*o; do{ snprintf(nm,sizeof nm,"capture%d.state",++n); o=fopen(nm,"rb"); if(o) fclose(o); }while(o); state_io(nm,1); printf("saved %s\n",nm); }
            }
            if(e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN){ if(e.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_STICK){ map_on=!map_on; } if(e.gbutton.button==SDL_GAMEPAD_BUTTON_NORTH || (e.gbutton.button==SDL_GAMEPAD_BUTTON_START && (menu_on||in_play()))){ if(menu_on) menu_on=0; else if(in_play() && !menu_blocked && SDL_GetTicks()>=menu_ok_at){ menu_on=1; msub=0; mrow=0; memcpy(behind,hd,sizeof hd); } } if(e.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) swap_sword(-1); if(e.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) swap_sword(1); }
            if(e.type==SDL_EVENT_GAMEPAD_ADDED&&!gp){ gp=SDL_OpenGamepad(e.gdevice.which); if(gp){ pad_style=style_of(gp); printf("controller: %s\n",SDL_GetGamepadName(gp)); } }
        }
        /* Locked to the display: every refresh shows a picture, and a new game frame is made only when one is due (60.1 a second),
           so on a 165 Hz screen the game still runs at its own speed and the window is never held up by the timer. */
        if(vsync_on && !front_on && SDL_GetTicksNS()+half_ns<next){
            SDL_RenderClear(r); SDL_FRect src={0,32,WW,896}, dst={0,0,WW,896}; SDL_RenderTexture(r,tx,&src,&dst); SDL_RenderPresent(r); continue; }
        const bool*k=SDL_GetKeyboardState(NULL);
        /* NES order: A B Select Start Up Down Left Right */
        static const SDL_Scancode keys[8]={SDL_SCANCODE_X,SDL_SCANCODE_Z,SDL_SCANCODE_RSHIFT,SDL_SCANCODE_RETURN,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT};
        static const SDL_GamepadButton btn[8]={SDL_GAMEPAD_BUTTON_EAST,SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_BACK,SDL_GAMEPAD_BUTTON_START,SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_DOWN,SDL_GAMEPAD_BUTTON_DPAD_LEFT,SDL_GAMEPAD_BUTTON_DPAD_RIGHT};
        int gpad=0; if(gp){ for(int i=0;i<8;i++) if(SDL_GetGamepadButton(gp,btn[i])) gpad|=1<<i;
            int lx=SDL_GetGamepadAxis(gp,SDL_GAMEPAD_AXIS_LEFTX), ly=SDL_GetGamepadAxis(gp,SDL_GAMEPAD_AXIS_LEFTY);
            if(ly<-14000) gpad|=16; if(ly>14000) gpad|=32; if(lx<-14000) gpad|=64; if(lx>14000) gpad|=128;
            /* in the menu, confirm is the button that controller's players expect: bottom, except Nintendo */
            if((menu_on||shop_on||front_on||lvl_on) && style_of(gp)!=3) gpad=(gpad&~3)|((gpad&1)<<1)|((gpad&2)>>1); }
        pad=gpad; for(int i=0;i<8;i++) if(k[keys[i]]) pad|=1<<i;
        /* menu: the game is paused; buttons still held when it closes are ignored until released */
        if(front_on){
            int act=front_input(pad&~held); held=pad; swallow=1;
            if(act==FRONT_QUIT) break;
            if(act==FRONT_NEW){ new_game(); front_on=0;
                /* run the SNK logo (a few seconds of white) unseen: the game starts at its own title */
                for(int i=0,white=0;i<600;i++){ pad=0; frame(); snd_n=0; int w=0; for(int p=0;p<256*240;p+=7) w+=fb[p]==0xffffffff;
                    if(w>5000) white=1; else if(white && w<100) break; }
                /* and press Start on the title screen, which waits for it: on to the opening */
                for(int i=0;i<90;i++){ pad=(i%20<4)?8:0; frame(); snd_n=0; } pad=0; }
            if(act==FRONT_LOAD){ if(slot_load(cur_slot)) front_on=0; }
            if(front_on){ front_draw(); SDL_UpdateTexture(tx,NULL,wide,WW*4); SDL_RenderClear(r);
                SDL_FRect src={0,32,WW,896}, dst={0,0,WW,896}; SDL_RenderTexture(r,tx,&src,&dst); SDL_RenderPresent(r);
                SDL_Delay(16); }
            next=SDL_GetTicksNS(); continue;
        }
        int paused=menu_on||shop_on||lvl_on;
        if(paused){ int now=pad; if(menu_on) menu_input(now&~held); else if(lvl_on) lvl_input(now&~held); else shop_input(now&~held); held=now; swallow=1;
            if(menu_do){ int d=menu_do; menu_do=0;
                if(d==DO_QUIT) run=0;
                else if(d==DO_OPT) save_size();
                else if(d>=DO_SIZE){ if(d==DO_SIZE+9) windowed=!windowed; else res=d-DO_SIZE; apply_size(w); save_size(); title(w); }
                else if(d>=DO_LOAD){ menu_on=0; slot_load(d-DO_LOAD); hp_reset(); fx_reset(); shop_on=shop_wait=shop_done=shop_auto=shop_leaving=shop_fade=door_dark=0; }
                else menu_note=slot_save(d-DO_SAVE)?"SAVED":"FAILED"; }
            memcpy(hd,behind,sizeof hd); if(menu_on) menu_draw(); else if(lvl_on) lvl_draw(); else if(shop_on) shop_draw(); snd_n=0; }
        else { held=pad; if(swallow){ if(pad) pad=0; else swallow=0; } if(shop_auto) pad=shop_pad(); if(door_dark||shop_fade) pad=0; talk_arm(); swing_arm(); hit_arm(); dress_arm(); mob_arm(); frame(); hold_still(); swing_track(); hp_track(); fx_tick(); ghosts(); }
        int fresh = !paused && shop_skip();
        if(!paused) door_track();
        if(au && snd_n && SDL_GetAudioStreamQueued(au)<48000*8/10) SDL_PutAudioStreamData(au,snd,snd_n*8);
        if(!paused){ if(hd_on) upscale(); else for(int y=0;y<960;y++) for(int x=0;x<1024;x++) hd[y*1024+x]=fb[y/4*256+x/4];
            if(fresh){ memcpy(behind,hd,sizeof hd); shop_draw(); }
            widen(); memcpy(wsave,wide,sizeof wide);
            if(lvl_flag && ram[0x421]!=lvl_old[0] && !menu_on && !shop_on){ lvl_flag=0; lvlup_open(); memcpy(behind,hd,sizeof hd); } }
        else { memcpy(wide,wsave,sizeof wide);      /* borders as they were: minimap() shifts them each time */
            /* The outer 8 NES pixels are blank in hd but filled in wsave: there, take only what a box drew. */
            for(int y=0;y<960;y++){ uint32_t*to=wide+y*WW+EXT*4; memcpy(to+32,hd+y*1024+32,(1024-64)*4);
                for(int x=0;x<1024;x+= x==31?961:1) if(hd[y*1024+x]!=behind[y*1024+x]) to[x]=hd[y*1024+x]; } }
        { static int since; if(++since>=60){ since=0; save_wram(); } }   /* about once a second */
        minimap(); if(!paused){ fx_draw(); rim_draw(); hp_draw(); }
        replay_add();
        /* shop_leaving: the shop menu has just closed, and the frame under it is the game's own shop screen. The next
           pass runs the game unseen until the hero is out, which takes a moment, so leave black up meanwhile. */
        if(door_dark || (shop_leaving && !shop_on)) for(int i=0;i<OUTW*960;i++) wide[i]=0xff000000;
        else if(shop_fade){ int k=16-shop_fade--;           /* fade in on arriving somewhere */
            for(int i=0;i<OUTW*960;i++){ uint32_t c=wide[i]; wide[i]=0xff000000|((c&0xff00ff)*k>>4&0xff00ff)|((c&0xff00)*k>>4&0xff00); } } SDL_UpdateTexture(tx,NULL,wide,WW*4); SDL_RenderClear(r); { SDL_FRect src={0,32,WW,896}; SDL_FRect dst={0,0,WW,896}; SDL_RenderTexture(r,tx,&src,&dst); } SDL_RenderPresent(r);
        next+=16639267; Uint64 now=SDL_GetTicksNS(); if(next>now){ if(!vsync_on) SDL_DelayNS(next-now); } else if(now-next>100000000ull) next=now;   /* behind: catch up, but never by more than a moment */
    }
    save_wram();
    SDL_Quit(); return 0;
}
