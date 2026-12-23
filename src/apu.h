/* NES APU: 2 pulse, triangle, noise, DMC */
typedef struct { u8 r[4], len, env, decay, estart, seq, swdiv, swreload, lin, linreload; int timer, period; } Ch;
static Ch ch[4]; static u8 apu_en, fc_mode, fc_inhibit=0x40, frame_irq, dmc_irq, dmc[4], dmc_out, dmc_buf, dmc_bits=8, dmc_shift, dmc_full, dmc_silent=1;
static u16 dmc_addr, dmc_left, lfsr=1; static int fc, dmc_timer;
static float snd[8192]; static int snd_n; static double snd_acc, snd_sum, hp_in, hp_out; static int snd_cnt;
static const u8 lentab[32]={10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30};
static const u16 noisep[16]={4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068};
static const u16 dmcp[16]={428,380,340,320,286,254,226,214,190,160,142,128,106,84,72,54};
static u8 rd(u16 a);
static void dmc_restart(void){ dmc_addr=0xc000+dmc[2]*64; dmc_left=dmc[3]*16+1; }
static int ghost;   /* set while running a throwaway frame: leave the sound chip alone */
static void apu_wr(u16 a,u8 d){ if(ghost) return;
    if(a<0x4010){ Ch*c=&ch[(a>>2)&3]; int i=(a>>2)&3, reg=a&3; c->r[reg]=d;
        if(reg==1) c->swreload=1;
        if(reg==2 && i<3) c->period=(c->period&0x700)|d;
        if(reg==3){ if(apu_en&(1<<i)) c->len=lentab[d>>3]; if(i<3) c->period=(c->period&0xff)|((d&7)<<8);
                    c->estart=1; if(i<2) c->seq=0; if(i==2) c->linreload=1; }
    } else if(a<0x4014){ dmc[a&3]=d; if(a==0x4010&&!(d&0x80)) dmc_irq=0; if(a==0x4011) dmc_out=d&127; }
    else if(a==0x4015){ apu_en=d; for(int i=0;i<4;i++) if(!(d&(1<<i))) ch[i].len=0;
        dmc_irq=0; if(!(d&16)) dmc_left=0; else if(!dmc_left) dmc_restart(); }
}
static u8 apu_status(void){ u8 r=0; for(int i=0;i<4;i++) if(ch[i].len) r|=1<<i;
    if(dmc_left) r|=16; if(frame_irq) r|=64; if(dmc_irq) r|=128; frame_irq=0; return r; }
static void quarter(void){
    for(int i=0;i<4;i++){ Ch*c=&ch[i]; if(i==2) continue;
        if(c->estart){ c->estart=0; c->decay=15; c->env=c->r[0]&15; }
        else if(c->env) c->env--; else { c->env=c->r[0]&15; if(c->decay) c->decay--; else if(c->r[0]&0x20) c->decay=15; } }
    Ch*t=&ch[2]; if(t->linreload) t->lin=t->r[0]&127; else if(t->lin) t->lin--; if(!(t->r[0]&0x80)) t->linreload=0;
}
static int sweep_target(int i){ int d=ch[i].period>>(ch[i].r[1]&7); return (ch[i].r[1]&8)?ch[i].period-d-(i==0):ch[i].period+d; }
static void half(void){
    for(int i=0;i<4;i++){ Ch*c=&ch[i]; if(c->len && !(c->r[0]&(i==2?0x80:0x20))) c->len--;
        if(i<2){ if(!c->swdiv && (c->r[1]&0x80) && (c->r[1]&7) && c->period>=8 && sweep_target(i)<=0x7ff) c->period=sweep_target(i)&0x7ff;
                 if(!c->swdiv||c->swreload){ c->swdiv=(c->r[1]>>4)&7; c->swreload=0; } else c->swdiv--; } }
}
#include "snd16.h"
static void apu_tick(int cycles){ if(ghost) return;
    static const u8 duty[4]={0x02,0x06,0x1e,0xf9};
    while(cycles--){
        fc++;
        if(fc==7457||fc==22371) quarter();
        if(fc==14913){ quarter(); half(); }
        if(!fc_mode && fc==29829){ quarter(); half(); if(!fc_inhibit) frame_irq=1; }
        if(fc_mode && fc==37281){ quarter(); half(); }
        if(fc>=(fc_mode?37282:29830)) fc=0;
        for(int i=0;i<2;i++) if(--ch[i].timer<0){ ch[i].timer=ch[i].period*2+1; ch[i].seq=(ch[i].seq+1)&7; }
        if(--ch[2].timer<0){ ch[2].timer=ch[2].period; if(ch[2].len&&ch[2].lin) ch[2].seq=(ch[2].seq+1)&31; }
        if(--ch[3].timer<0){ ch[3].timer=noisep[ch[3].r[2]&15]-1; int b=(lfsr^(lfsr>>((ch[3].r[2]&0x80)?6:1)))&1; lfsr=lfsr>>1|b<<14; }
        if(!dmc_full && dmc_left){ dmc_buf=rd(dmc_addr); dmc_full=1; dmc_addr=(dmc_addr+1)|0x8000;
            if(!--dmc_left){ if(dmc[0]&0x40) dmc_restart(); else if(dmc[0]&0x80) dmc_irq=1; } }
        if(--dmc_timer<0){ dmc_timer=dmcp[dmc[0]&15]-1;
            if(!dmc_silent){ if(dmc_shift&1){ if(dmc_out<=125) dmc_out+=2; } else if(dmc_out>=2) dmc_out-=2; }
            dmc_shift>>=1;
            if(!--dmc_bits){ dmc_bits=8; dmc_silent=!dmc_full; if(dmc_full){ dmc_shift=dmc_buf; dmc_full=0; } } }
        int p=0; for(int i=0;i<2;i++){ Ch*c=&ch[i];
            if(c->len && c->period>=8 && sweep_target(i)<=0x7ff && (duty[c->r[0]>>6]>>c->seq&1)) p+=(c->r[0]&0x10)?c->r[0]&15:c->decay; }
        int s=ch[2].seq, tri=s<16?15-s:s-16;
        int nz_=(ch[3].len && !(lfsr&1))?((ch[3].r[0]&0x10)?ch[3].r[0]&15:ch[3].decay):0;
        float tn=tri/8227.f+nz_/12241.f+dmc_out/22638.f;
        snd_sum += (p?95.88f/(8128.f/p+100):0) + (tn>0?159.79f/(1/tn+100):0); snd_cnt++;
        snd_acc += 48000.0/(29780.5*60.0988);
        if(snd_acc>=1){ snd_acc-=1; double in=snd_sum/snd_cnt; hp_out=0.996*(hp_out+in-hp_in); hp_in=in; snd_sum=0; snd_cnt=0;
            if(snd_n<4096){ float l=hp_out,r=hp_out; if(snd16) voice16(&l,&r); snd[snd_n*2]=l; snd[snd_n*2+1]=r; snd_n++; } }
    }
}
