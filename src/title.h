/* The start screen: load the latest save (the default), new game, load game (pick one of the slots) or quit. The game does not run behind it. */
static int front_on, front_page, front_row;      /* page 0: the choices, 1: the slots */
enum { FRONT_STAY, FRONT_NEW, FRONT_LOAD, FRONT_QUIT };
static void front_draw(void){
    for(int y=0;y<960;y++){ uint32_t c=0xff000000|(10+y/60)<<16|(10+y/40)<<8|(40+y/10); for(int x=0;x<OUTW;x++) wide[y*OUTW+x]=c; }
    cv=wide; cvw=OUTW;
    mtext(OUTW/2-9*30+3,170,"CRYSTALIS",10,0xfff8d848);
    static const char*first[4]={"LOAD LATEST SAVE","NEW GAME","LOAD GAME","END GAME"};
    int n=front_page?SLOTS+1:4, wd=front_page?880:560, x=OUTW/2-wd/2, y=370;
    box(x,y,wd,n*60+80);
    for(int i=0;i<n;i++){
        const char*s=!front_page?first[i]:i<SLOTS?slot_text[i]:"BACK";
        uint32_t c=i==front_row?0xffffffff:0xffa8b0e0;
        if(front_page ? i<SLOTS && !slot_used(i+1) : !i && !slot_latest()) c=i==front_row?0xffc0c0d8:0xff6870a8;
        mtext(x+80,y+50+i*60,s,4,c);
        if(i==front_row) mtext(x+40,y+50+i*60,">",4,0xfff8d848);
    }
    mtext(OUTW/2-200,860,pad_style?"PICK WITH THE D-PAD":"UP/DOWN: PICK   X: SELECT   Z: BACK",2,0xffd8d8e8);
    cv=hd; cvw=W4;
}
/* k: NES pad bits newly pressed; bit 0 and Start confirm, bit 1 goes back */
static int front_input(int k){
    int n=front_page?SLOTS+1:4;
    if(k&16) front_row=(front_row+n-1)%n;
    if(k&32) front_row=(front_row+1)%n;
    if(front_page && (k&2)){ front_page=0; front_row=2; return FRONT_STAY; }
    if(!(k&(1|8))) return FRONT_STAY;
    if(!front_page){
        if(front_row==0){ int s=slot_latest(); if(!s) return FRONT_STAY; cur_slot=s; return FRONT_LOAD; }
        if(front_row==1) return FRONT_NEW;
        if(front_row==3) return FRONT_QUIT;
        slots_scan(); front_page=1; front_row=0; return FRONT_STAY;
    }
    if(front_row==SLOTS){ front_page=0; front_row=2; return FRONT_STAY; }
    if(!slot_used(front_row+1)) return FRONT_STAY;
    cur_slot=front_row+1; return FRONT_LOAD;
}
/* a fresh cartridge. The old battery save is set aside first. */
static void new_game(void){
    static const u8 blank[8192];
    if(memcmp(wram,blank,sizeof blank)){
        FILE*f=fopen("crystalis.sav.before-newgame","wb");
        if(!f || fwrite(wram,1,sizeof wram,f)!=sizeof wram){ perror("backup"); if(f) fclose(f); return; }
        fclose(f); memset(wram,0,sizeof wram);
    }
    cur_slot=0; for(int n=SLOTS;n>0;n--) if(!slot_used(n)) cur_slot=n;
}
