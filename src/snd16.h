/* "16-bit" voicing: reads the same note/volume state as the APU, plays it with softer, wider instruments. */
#include <math.h>
static int snd16=1;
static double ph[5], vib; static float vol[4], nlp, echoL[12000], echoR[12000]; static int echo_at;
static float blep(double t,double dt){ if(t<dt){ t/=dt; return t+t-t*t-1; } if(t>1-dt){ t=(t-1)/dt; return t*t+t+t+1; } return 0; }
static float dk_lp, dk_t=9, dk_a, dk_ph, dk_nz, dk_hp, pnv; static int dk_ty=3; static unsigned dk_r=12345;
static float lp[2], cb[4][4096], cbl[4]; static int ci[4];
static float saw(double p,double dt){ return (float)(2*p-1)-blep(p,dt); }
static float apb[2][700]; static int api[2]; static float er_[2048]; static int er_i; static float rvl;
static float allpass(int k,int len,float x){ float y=apb[k][api[k]]; float z=x+y*0.5f; apb[k][api[k]]=z; api[k]=(api[k]+1)%len; return y-z*0.5f; }
static float reverb(float in){
    static const int len[4]={1557,1867,2251,2803}; float out=0;
    er_[er_i]=in; float early=er_[(er_i+2048-331)&2047]*0.30f+er_[(er_i+2048-797)&2047]*0.22f+er_[(er_i+2048-1213)&2047]*0.15f; er_i=(er_i+1)&2047;
    for(int i=0;i<4;i++){ float y=cb[i][ci[i]]; cbl[i]+=0.45f*(y-cbl[i]); cb[i][ci[i]]=in+cbl[i]*0.78f; ci[i]=(ci[i]+1)%len[i]; out+=y; }
    out=allpass(1,577,allpass(0,347,out*0.25f));              /* diffuse the comb tail so it does not ring metallically */
    rvl+=0.8f*(out-rvl);                                       /* roll off the top of the tail */
    return rvl+early*0.25f;
}
static float pulse(double *p,double f,double duty){          /* band-limited, DC-free */
    double dt=f/48000; *p+=dt; *p-=floor(*p);
    return (*p<duty?1:-1)+blep(*p,dt)-blep(fmod(*p+1-duty,1.0),dt)-(float)(2*duty-1);
}
static void voice16(float *L,float *R){
    static const double duty[4]={.125,.25,.5,.25};
    float l=0,r=0;
    vib+=5.2/48000; double wob=1+0.0025*sin(vib*6.283185);
    for(int i=0;i<2;i++){                                     /* leads: two slightly detuned oscillators */
        Ch*c=&ch[i]; int on=c->len && c->period>=8 && sweep_target(i)<=0x7ff;
        float target=on?((c->r[0]&0x10)?c->r[0]&15:c->decay)/15.f:0; vol[i]+=(target-vol[i])*0.01f;
        double f=1789773.0/(16*(c->period+1))*wob, d=duty[c->r[0]>>6];
        float a=pulse(&ph[i*2],f*1.003,d), b=pulse(&ph[i*2+1],f*0.997,d), pan=i?0.7f:0.3f;
        a=a*0.55f+saw(ph[i*2],f*1.003/48000)*0.6f; b=b*0.55f+saw(ph[i*2+1],f*0.997/48000)*0.6f;   /* string-like body */
        float cut=0.18f+0.4f*vol[i]; lp[i]+=cut*((a+b)*0.5f-lp[i]);                                  /* brighter when louder */
        l+=vol[i]*0.12f*(lp[i]*(1-pan)+b*0.18f); r+=vol[i]*0.12f*(lp[i]*pan+a*0.18f);
    }
    Ch*t=&ch[2]; float tt=(t->len&&t->lin&&t->period>1)?1:0; vol[2]+=(tt-vol[2])*0.01f;   /* bass: rounded, with an overtone */
    ph[4]+=1789773.0/(32*(t->period+1))/48000; ph[4]-=floor(ph[4]);
    float bass=vol[2]*0.17f*(sin(ph[4]*6.283185)+0.25*sin(ph[4]*12.56637)+0.08*sin(ph[4]*18.84956)); l+=bass; r+=bass;
    Ch*n=&ch[3]; float nv=n->len?((n->r[0]&0x10)?n->r[0]&15:n->decay)/15.f:0; vol[3]+=(nv-vol[3])*0.02f;   /* drums */
    float k=(n->r[2]&15)<6?0.8f:(n->r[2]&15)<11?0.35f:0.12f; nlp+=k*(((lfsr&1)?-1:1)-nlp);
    {   /* synthesized kit, struck when the game raises the noise volume; the old noise stays faintly underneath for effects */
        if(nv>pnv+0.12f && nv>0.1f){ int p=n->r[2]&15; dk_ty=(n->r[2]&0x80)?2:p<6?2:p<11?1:0; dk_t=0; dk_a=0.35f+0.65f*nv; dk_ph=0; }
        pnv=nv; float d=0;
        if(dk_t<0.5f){
            dk_r=dk_r*1664525u+1013904223u; float w=((dk_r>>9)&0xffff)/32768.f-1;
            if(dk_ty==0){ float f=45+110*expf(-dk_t*28); dk_ph+=f/48000; dk_ph-=floorf(dk_ph); d=sinf(dk_ph*6.283185f)*expf(-dk_t*11)*0.9f+w*expf(-dk_t*90)*0.12f; }
            else if(dk_ty==1){ dk_ph+=(185-60*dk_t)/48000; dk_ph-=floorf(dk_ph); dk_nz+=0.55f*(w-dk_nz); d=sinf(dk_ph*6.283185f)*expf(-dk_t*22)*0.45f+(w-dk_nz)*expf(-dk_t*17)*0.55f; }
            else { dk_hp+=0.3f*(w-dk_hp); d=(w-dk_hp)*expf(-dk_t*(n->r[2]&0x80?30:55))*0.45f; }
            dk_t+=1.f/48000; }
        float att=dk_t<0.004f?dk_t/0.004f:1; dk_lp+=0.35f*(d*att-dk_lp); float dr=dk_lp*dk_a*0.3f;   /* 4 ms attack and a gentle low-pass take the click out */ l+=dr; r+=dr; l+=vol[3]*0.05f*nlp; r+=vol[3]*0.05f*nlp;
    }
    static float din, dout; float x=dmc_out/400.f; dout=0.996f*(dout+x-din); din=x; l+=dout; r+=dout;   /* samples, DC removed */
    float el=echoL[echo_at], er=echoR[echo_at];                /* cross-fed echo, 0.25 s */
    echoL[echo_at]=l+er*0.3f; echoR[echo_at]=r+el*0.3f; echo_at=(echo_at+1)%12000;
    float wet=reverb((l+r)*0.22f);
    *L=(l*0.9f+el*0.14f+wet*0.5f)*1.6f; *R=(r*0.9f+er*0.14f+wet*0.5f)*1.6f;
}
