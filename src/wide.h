/* Wider view: EXT extra NES pixels each side of the 256-wide picture.
   Terrain comes from the game's map data. Enemies beyond the edges are drawn by the game itself: on a
   throwaway copy of the machine they are moved into view for two frames and their sprites copied out. */
enum { EXT=72, VW=256+2*EXT, WW=VW*4, SHIFT=96 };
_Static_assert((int)WW==(int)OUTW,"picture width");
static int wide_on=1;
static uint32_t pf[240*256]; static u8 pspr[240*256], pnes[240*256], pbg[240*256]; static int pwx[240], pwy[240];
static struct { int x,y,tile,attr,rim; u8 row[16][8]; } gs[64]; static int ngs, gh16;

#undef IO
static void machine_io(u8*buf,int save){
    size_t p=0;
#define IO(x) if(save) memcpy(buf+p,&x,sizeof x); else memcpy(&x,buf+p,sizeof x); p+=sizeof x;
    STATE(IO)
    IO(dots) IO(dma) IO(padshift) IO(strobe) IO(frame_irq) IO(dmc_irq)
#undef IO
}
static int cam_x(void){ return ram[2]|ram[3]<<8; }
static int cam_y(void){ return ram[5]*240+ram[4]; }
/* where the picture on screen really is: it trails the camera variables by a pixel or two while scrolling */
static int wrapd(int d,int m){ d%=m; if(d<-m/2) d+=m; if(d>=m/2) d-=m; return d; }
static int shown_x(void){ return cam_x()+wrapd(wx[100]-cam_x(),256); }
static int shown_y(void){ return cam_y()+wrapd(wy[100]-100-cam_y(),240); }

/* copy the real picture away, then ask the game to draw whoever is just outside it */
static void edges(void);
static void ghosts(void){
    static u8 keep[65536], pmark[240*RIMW];
    memcpy(pmark,mark,sizeof mark);
    memcpy(pf,fb,sizeof fb); memcpy(pspr,isspr,sizeof isspr); memcpy(pnes,nesc,sizeof nesc); memcpy(pbg,bgsub,sizeof bgsub);
    memcpy(pwx,wx,sizeof wx); memcpy(pwy,wy,sizeof wy);
    ngs=0;
    if(!wide_on || !hd_on) return;
    int cx=cam_x(), cy=cam_y(), vx=shown_x(), vy=shown_y(), n=0, id[20], tx[20], ty[20], shift[20], lift_[20];
    for(int o=3;o<32;o++){
        if(o<13 ? !ram[0x4a0+o] : !(ram[0x4a0+o]||ram[0x300+o])) continue;      /* 3-12: the hero's shots and effects, only while they are live */
        int sx=(ram[0x90+o]<<8|ram[0x70+o])-cx, sy=ram[0xd0+o]*240+ram[0xb0+o]-cy;
        if(sy<0||sy>=226||sx<-80||sx>=336) continue;
        int d = sx<24 ? 80 : sx>=232 ? -96 : 0;
        /* top and bottom too: the game drops an enemy whole while much of its body would still show */
        int e = sy<24 ? 40 : sy>=176 ? -56 : 0;
        if(d||e){ id[n]=o; shift[n]=d; lift_[n]=e; tx[n]=sx+d; ty[n]=sy+e; n++; }
    }
    if(!n){ edges();
    memcpy(pf,fb,sizeof fb); memcpy(pspr,isspr,sizeof isspr); memcpy(pnes,nesc,sizeof nesc); memcpy(pbg,bgsub,sizeof bgsub);   /* the side areas copy from this: with the early-recoloured columns put right */
        return; }
    static u8 real[256]; memcpy(real,oam,sizeof real);     /* what the game itself drew this frame */
    machine_io(keep,1); int kpad=pad, ksnd=snd_n; ghost=1;
    pad=0;
    /* One reference frame with every edge enemy parked far away: whatever is drawn then is not an enemy's (the hero, the
       charge orbs, the sword's shot, other enemies), so it is left out of the copies. Then one frame per enemy, that enemy
       moved into view and the others still parked, so its sprites cannot be mistaken for another's. */
    static u8 rf[64][4]; int nr=0;
    for(int q=0;q<n;q++){ int h=cy+3000; ram[0xb0+id[q]]=h%240; ram[0xd0+id[q]]=h/240; }
    frame();
    for(int s=0;s<64;s++){ u8*o=ram+0x200+s*4; if(o[0]<0xef) memcpy(rf[nr++],o,4); }
    for(int m=0;m<n;m++){
        machine_io(keep,0);
        for(int q=0;q<n;q++) if(q!=m){ int h=cy+3000; ram[0xb0+id[q]]=h%240; ram[0xd0+id[q]]=h/240; }
        { int w=cx+tx[m], h=cy+ty[m]; ram[0x70+id[m]]=w&255; ram[0x90+id[m]]=w>>8; ram[0xb0+id[m]]=h%240; ram[0xd0+id[m]]=h/240; }
        frame();
        gh16=(ppuctrl&0x20)?16:8;
        int adx=cam_x()-vx, ady=cam_y()-vy;
        for(int s=0;s<64&&ngs<64;s++){
            u8 *o=ram+0x200+s*4; if(o[0]>=0xef) continue;                 /* the list just built */
            /* big and flying enemies are drawn well away from the point they are tracked by */
            int inref=0; for(int q=0;q<nr&&!inref;q++) inref=rf[q][1]==o[1] && rf[q][2]==o[2] && abs(rf[q][3]-o[3])<=1 && abs(rf[q][0]-o[0])<=1;
            if(inref) continue;
            gs[ngs].x=o[3]-shift[m]+adx; gs[ngs].y=o[0]+1+ady-lift_[m]; gs[ngs].attr=o[2]; gs[ngs].tile=o[1]; gs[ngs].rim=id[m]>=13?ram[0x420+id[m]]&31:0;
            for(int r=0;r<gh16;r++){
                u16 a; if(gh16==16) a=((o[1]&1)<<12)+(o[1]&0xfe)*16+(r&7)+(r>=8?16:0); else a=((ppuctrl&8)<<9)+o[1]*16+r;
                u8 lo=*chrp(a), hi=*chrp(a+8);
                for(int b=0;b<8;b++) gs[ngs].row[r][b]=(lo>>(7-b)&1)|(hi>>(7-b)&1)<<1;
            }
            ngs++;
        }
    }
    ghost=0; pad=kpad; snd_n=ksnd; machine_io(keep,0);
    memcpy(mark,pmark,sizeof mark);
    memcpy(fb,pf,sizeof fb); memcpy(isspr,pspr,sizeof isspr); memcpy(nesc,pnes,sizeof nesc); memcpy(bgsub,pbg,sizeof bgsub);
    memcpy(wx,pwx,sizeof wx); memcpy(wy,pwy,sizeof wy);
    edges();
    memcpy(pf,fb,sizeof fb); memcpy(pspr,isspr,sizeof isspr); memcpy(pnes,nesc,sizeof nesc); memcpy(pbg,bgsub,sizeof bgsub);   /* the side areas copy from this: with the early-recoloured columns put right */
    /* between the side areas, put the copied sprites straight onto the game's picture (widen() does the sides) */
    for(int s=0;s<ngs;s++) for(int r=0;r<gh16;r++) for(int b=0;b<8;b++){
        int v=gs[s].row[gs[s].attr&0x80?gh16-1-r:r][gs[s].attr&0x40?7-b:b];
        int x=gs[s].x+b, y=gs[s].y+r, i=y*256+x;
        if(!v || y<0 || y>=192 || x<8 || x>=248 || isspr[i] || bgsub[i]==3) continue;
        int c=pal[16+(gs[s].attr&3)*4+v]&63;
        fb[i]=0xff000000|rgb[c]; isspr[i]=1; nesc[i]=c; if(gs[s].rim) mark[y*RIMW+RIMX+x]=2;
    }
}

/* current area: layout offset and tile tables; returns 0 if unknown */
static int area(int*lay,int*ts,int*pat){
    int o=ptr14(rd_prg(0x14300+ram[0x6c]*2)); if(o<0) return 0;
    int g=ptr14(rd_prg(o+2)); *lay=ptr14(rd_prg(o)); if(g<0||*lay<0) return 0;
    *ts=prg[g+3]&0x3f; pat[0]=prg[g+5]; pat[1]=prg[g+6]; return 1;
}
/* the field is showing, with or without a text box over it (walking, scripted scene, talking) */
static int scene(void){
    int m=ram[0x41];
    return (m==8||m==0x10||m==0x11) && fb[194*256+100]==0xffffffff && bgsub[200*256+100]==3;
}
static u8 mpal[32]; static int mpal_loc=-1;      /* the area's colours, kept from before any text box changed them */
/* palette number (0-3) and colour index of the map at a world position; -1 outside the area */
static int map_at(int x,int y,int lay,int ts,const int*pat,int*sub){
    int wd=prg[lay+1]+1, ht=prg[lay+2]+1;
    if(x<0||y<0||x>=wd*256||y>=ht*240) return -1;
    int sc=prg[lay+5+(y/240)*wd+x/256], m=prg[sc*256+(y%240/16)*16+x%256/16];
    int a=(prg[0x13000+(ts>>2)*0x40+(m>>2)]>>((m&3)*2))&3;
    int t=prg[0x10000+ts*0x100+((y&8)>>2|(x&8)>>3)*0x100+m];
    const u8 *c=chr+((pat[t>>7]*0x400+(t&0x7f)*16)&(sizeof chr-1));
    int v=(c[y&7]>>(7-(x&7))&1)|(c[(y&7)+8]>>(7-(x&7))&1)<<1;
    *sub=a; return (mpal_loc==ram[0x6c]?mpal:pal)[v?a*4+v:0]&63;
}

static void edges(void){
    int lay,ts,pat[2];
    if(!(scene() && area(&lay,&ts,pat))) return;
    int cx=shown_x(), cy=shown_y();
    /* The outer 8 pixels are always redrawn from the map. While scrolling, the game also recolours the next
       16 early (streaks of the wrong palette), so those are redrawn wherever their palette disagrees with the map. */
    for(int y=0;y<192;y++) for(int k=0;k<48;k++){
        int x=k<24?k:208+k, i=y*256+x, a=0, c; if(isspr[i] || bgsub[i]==3 || (c=map_at(cx+x,cy+y,lay,ts,pat,&a))<0) continue;
        if(x>=8 && x<248 && nesc[i]==c) continue;
        fb[i]=0xff000000|rgb[c]; nesc[i]=c; bgsub[i]=a;
    }
}

/* call after upscale() has drawn the normal picture into hd */
static void widen(void){
    _Static_assert((int)EXT==(int)RIMX,"rim mask width");
    for(int y=0;y<240;y++){ memset(mark+y*RIMW,0,RIMX); memset(mark+y*RIMW+RIMX+256,0,RIMX); }
    for(int y=0;y<960;y++) memcpy(wide+y*WW+EXT*4,hd+y*W4,W4*4);
    int lay,ts,pat[2];
    int on=wide_on && hd_on && scene() && area(&lay,&ts,pat);
    if(in_play()){ memcpy(mpal,pal,32); mpal_loc=ram[0x6c]; }
    for(int y=0;y<960;y++) for(int x=0;x<EXT*4;x++) wide[y*WW+x]=wide[y*WW+WW-1-x]=0xff000000;
    if(!on) return;
    int cx=shown_x(), cy=shown_y(), bar=192; while(bar>150 && pbg[(bar-1)*256+128]==3) bar--;
    for(int side=0;side<2;side++){
        int dx=side?-SHIFT:SHIFT;                 /* virtual x = real x + dx */
        for(int y=0;y<240;y++) for(int x=0;x<256;x++){
            int i=y*256+x, sx=x-dx;
            if(y>=bar){ fb[i]=0xff000000; isspr[i]=0; nesc[i]=0x0f; bgsub[i]=0; continue; }
            if((sx>=8&&sx<248) || (sx>=0&&sx<256&&pbg[y*256+sx]==3&&ram[0x41]!=8)){ fb[i]=pf[y*256+sx];   /* text box reaches the edge */ isspr[i]=pspr[y*256+sx]; nesc[i]=pnes[y*256+sx]; bgsub[i]=pbg[y*256+sx]; continue; }
            int a=0, mx=cx+sx, mw=(prg[lay+1]+1)*256;
            if(mx<0) mx=-1-mx; else if(mx>=mw) mx=2*mw-1-mx;      /* past the edge of the map: mirror it instead of leaving black */
            int c=map_at(mx,cy+y,lay,ts,pat,&a);
            if(c<0) c=0x0f;
            fb[i]=0xff000000|rgb[c]; isspr[i]=0; nesc[i]=c; bgsub[i]=a;
        }
        for(int s=ngs-1;s>=0;s--) for(int r=0;r<gh16;r++) for(int b=0;b<8;b++){
            int v=gs[s].row[gs[s].attr&0x80?gh16-1-r:r][gs[s].attr&0x40?7-b:b];
            int sx=gs[s].x+b, y=gs[s].y+r, x=sx+dx;
            if(!v || y<0 || y>=bar || x<0||x>=256 || (sx>=8&&sx<248)) continue;
            int c=pal[16+(gs[s].attr&3)*4+v]&63;
            if(gs[s].rim && sx+RIMX>=0 && sx+RIMX<RIMW) mark[y*RIMW+RIMX+sx]=2;
            fb[y*256+x]=0xff000000|rgb[c]; isspr[y*256+x]=1; nesc[y*256+x]=c;
        }
        for(int y=0;y<240;y++) wx[y]=pwx[y]-dx;
        int x0=side?248:-EXT, x1=side?256+EXT:8;          /* real x range this pass supplies */
        ux0=(x0+dx)*4; ux1=(x1+dx)*4; side_pass=1; upscale(); side_pass=0;
        for(int y=0;y<bar*4;y++) memcpy(wide+y*WW+(x0+EXT)*4,hd+y*W4+ux0,(ux1-ux0)*4);
        /* put back only the columns of the normal picture that this pass overwrote */
        for(int y=0;y<960;y++) memcpy(hd+y*W4+ux0,wide+y*WW+EXT*4+ux0,(ux1-ux0)*4);
        ux0=0; ux1=W4;
    }
    memcpy(fb,pf,sizeof fb); memcpy(isspr,pspr,sizeof isspr); memcpy(nesc,pnes,sizeof nesc); memcpy(bgsub,pbg,sizeof bgsub);
    memcpy(wx,pwx,sizeof wx);
    /* (An earlier column copy and brightness-matching fade here made a visible cut at the seams; the passes already agree.) */
}
