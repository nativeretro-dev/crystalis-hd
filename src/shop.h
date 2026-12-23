/* Shops and inns, in the equip menu's style. The game is paused while it is open. Stock and prices are
   the ones the game loads ($6470, $6478); buying does what PRG $21970 does. */
enum { SHOP_ARMOR=0x20, SHOP_ITEM=0x21, SHOP_INN=0x22, SHOP_PAWN=0x23 };
static int shop_on, shop_lvl, shop_row, shop_top, shop_qty, shop_wait, shop_done, shop_auto, shop_rest, shop_leaving, shop_loc, shop_fade;
static char shop_msg[48]; static uint32_t shop_msgc;

static int shop_index(void){ for(int i=0;i<33;i++) if(prg[0x21f54+i]==ram[0x6c]) return prg[0x21f75+i]; return -1; }
static int gold(void){ return ram[0x702]|ram[0x703]<<8; }
static int inn_price(void){ int i=shop_index(); return i<0?0:prg[0x21eac+2*i]|prg[0x21ead+2*i]<<8; }
static int stock(int*id,int*price){
    int n=0; for(int i=0;i<4;i++) if(wram[0x470+i]<0x49){ id[n]=wram[0x470+i]; price[n]=wram[0x478+2*i]|wram[0x479+2*i]<<8; n++; }
    return n;
}
/* the part of the inventory an item goes into */
static void shop_block(int id,int*off,int*len){
    if(ram[0x41]==SHOP_ITEM){ if(id==0x29){ *off=0x18; *len=8; } else { *off=0x10; *len=8; } }
    else if(id<0x15){ *off=8; *len=4; } else { *off=4; *len=4; }
}
static int shop_free(int id){ int o,l,n=0; shop_block(id,&o,&l); for(int i=0;i<l;i++) n+=wram[0x430+o+i]==0xff; return n; }
static int shop_owned(int id){ int o,l,n=0; shop_block(id,&o,&l); for(int i=0;i<l;i++) n+=wram[0x430+o+i]==id; return n; }
static int shop_max(int id,int price){ int n=shop_free(id), a=price?gold()/price:n; if(a<n) n=a; if(ram[0x41]!=SHOP_ITEM&&n>1) n=1; return n; }
static void say(const char*s,uint32_t c){ snprintf(shop_msg,sizeof shop_msg,"%s",s); shop_msgc=c; }
static void shop_close(int rest){ shop_leaving=1; shop_loc=ram[0x6c]; shop_on=0; shop_done=1; shop_auto=1; shop_rest=rest; }
static int shop_buy(int id,int price,int qty){
    int o,l,got=0; shop_block(id,&o,&l);
    for(int i=0;i<l && got<qty;i++) if(wram[0x430+o+i]==0xff && gold()>=price){
        int g=gold()-price; ram[0x702]=g; ram[0x703]=g>>8; wram[0x430+o+i]=id; got++; }
    return got;
}
/* ---- pawn shop: sell-back prices are at PRG $21EC2; flag $40 at $20FF0 marks items that cannot be sold ---- */
static const int blk_off[8]={0,4,8,12,16,24,32,40}, blk_len[8]={4,4,4,4,8,8,8,8};
static int sell_price(int id){ return id>=0x49 || (prg[0x20ff0+id]&0x40) ? 0 : prg[0x21ec2+2*id]|prg[0x21ec3+2*id]<<8; }
static int blk_of(int slot){ int b=7; while(blk_off[b]>slot) b--; return b; }
static int chosen(int slot){ int b=blk_of(slot); return wram[0x428+b]==slot-blk_off[b]; }
/* a copy that may be sold: anything but the piece of armor or accessory being worn */
static int may_sell(int slot){ int b=blk_of(slot); return b==4 || !chosen(slot); }
static int sell_list(int*id,int*have,int*can){
    int n=0;
    for(int i=0;i<32;i++){ int it=wram[0x430+i], k;
        if(it==0xff || !sell_price(it)) continue;
        for(k=0;k<n && id[k]!=it;k++);
        if(k==n){ id[n]=it; have[n]=can[n]=0; n++; }
        have[k]++; can[k]+=may_sell(i); }
    return n;
}
/* remove one copy, close the gap, and keep the block's chosen entry pointing at the same thing */
static void take_slot(int slot){
    int b=blk_of(slot), o=blk_off[b], l=blk_len[b], c=wram[0x428+b], was=chosen(slot), pick = c<l ? wram[0x430+o+c] : 0xff, n=0;
    wram[0x430+slot]=0xff;
    for(int i=0;i<l;i++){ int it=wram[0x430+o+i]; if(it!=0xff){ wram[0x430+o+i]=0xff; wram[0x430+o+n++]=it; } }
    wram[0x428+b]=0xff;
    for(int i=0;i<n;i++) if(wram[0x430+o+i]==pick){ wram[0x428+b]=i; break; }
    if(was && wram[0x428+b]==0xff && ram[0x715]==pick-0x1c) ram[0x715]=0;     /* the last one on the B button */
}
static int shop_sell(int id,int qty){
    int got=0;
    while(got<qty){
        int slot=-1;                                   /* spare copies first, the one on B last */
        for(int i=31;i>=0;i--) if(wram[0x430+i]==id && may_sell(i) && (slot<0 || chosen(slot))) slot=i;
        if(slot<0) break;
        take_slot(slot); got++;
        int g=gold()+sell_price(id); if(g>65535) g=65535; ram[0x702]=g; ram[0x703]=g>>8;
    }
    return got;
}
static void pawn_input(int k){
    int id[32], have[32], can[32], n=sell_list(id,have,can);
    if(n && shop_top>=n) shop_top=n-1;
    if(shop_lvl==0){
        if(k&(16|32)) shop_row^=1;
        if((k&2) || ((k&1)&&shop_row==1)) shop_close(0);
        else if(k&1){ if(n){ shop_lvl=1; shop_top=0; } else say("NOTHING TO SELL",0xffff6060); }
    } else if(shop_lvl==1){
        if(k&16) shop_top=(shop_top+n-1)%n;
        if(k&32) shop_top=(shop_top+1)%n;
        if(k&2) shop_lvl=0;
        else if(k&1){ if(can[shop_top]){ shop_lvl=2; shop_qty=1; } else say("UNEQUIP IT FIRST",0xffff6060); }
    } else {
        if((k&(16|128)) && shop_qty<can[shop_top]) shop_qty++;
        if((k&(32|64)) && shop_qty>1) shop_qty--;
        if(k&2) shop_lvl=1;
        else if(k&1){
            char t[48]; snprintf(t,sizeof t,"SOLD %d",shop_sell(id[shop_top],shop_qty)); say(t,0xff70e870);
            n=sell_list(id,have,can); if(shop_top>=n) shop_top=n?n-1:0; shop_lvl=n?1:0;
        }
    }
}
static void pawn_draw(void){
    int id[32], have[32], can[32], n=sell_list(id,have,can); char t[64];
    mtext(350,78,"YOUR ITEMS",4,0xffffffff);
    int first = shop_top>4 ? shop_top-4 : 0;
    for(int i=first;i<n && i<first+5;i++){ int y=140+(i-first)*40, sel=shop_lvl>0&&i==shop_top;
        uint32_t c=!shop_lvl?0xff7078b0:sel?0xffffffff:0xffa8b0e0;
        mtext(392,y,item_name(id[i]),3,c);
        if(have[i]>1){ snprintf(t,sizeof t,"X%d",have[i]); mtext(790,y,t,3,c); }
        snprintf(t,sizeof t,"%d",sell_price(id[i])); mtext(1000-(int)strlen(t)*18,y,t,3,c);
        if(sel) mtext(356,y,">",3,0xfff8d848); }
    if(!n) mtext(356,140,"NOTHING TO SELL",3,0xff8890c0);
    if(n>first+5) mtext(356,340,"+ MORE BELOW",2,0xff8890c0);
    if(shop_lvl==2){
        mtext(356,384,"QUANTITY",3,0xfff8d848); snprintf(t,sizeof t,"- %d +",shop_qty); mtext(560,384,t,3,0xffffffff);
        mtext(356,432,"YOU GET",3,0xfff8d848); snprintf(t,sizeof t,"%d",shop_qty*sell_price(id[shop_top])); mtext(560,432,t,3,0xffffffff);
    }
}

/* k: NES pad bits newly pressed. Bit 0 confirms, bit 1 goes back. */
static void shop_input(int k){
    if(ram[0x41]==SHOP_PAWN){ if(k) shop_msg[0]=0; pawn_input(k); return; }
    int id[4], price[4], n=ram[0x41]==SHOP_INN?0:stock(id,price), inn=ram[0x41]==SHOP_INN;
    if(k) shop_msg[0]=0;
    if(shop_lvl==0){                                   /* BUY / LEAVE */
        if(k&(16|32)) shop_row^=1;
        if(k&2) shop_close(0);
        else if(k&1){
            if(shop_row==1) shop_close(0);
            else if(inn){ if(gold()>=inn_price()) shop_close(1); else say("NOT ENOUGH MONEY",0xffff6060); }
            else if(n){ shop_lvl=1; shop_top=0; }
        }
    } else if(shop_lvl==1){                            /* pick an item */
        if(k&16) shop_top=(shop_top+n-1)%n;
        if(k&32) shop_top=(shop_top+1)%n;
        if(k&2) shop_lvl=0;
        else if(k&1){
            if(!shop_free(id[shop_top])) say("NO ROOM FOR THAT",0xffff6060);
            else if(gold()<price[shop_top]) say("NOT ENOUGH MONEY",0xffff6060);
            else { shop_lvl=2; shop_qty=1; }
        }
    } else {                                           /* how many */
        int max=shop_max(id[shop_top],price[shop_top]);
        if((k&(16|128)) && shop_qty<max) shop_qty++;
        if((k&(32|64)) && shop_qty>1) shop_qty--;
        if(k&2) shop_lvl=1;
        else if(k&1){
            int got=shop_buy(id[shop_top],price[shop_top],shop_qty); char t[48];
            snprintf(t,sizeof t,"BOUGHT %d",got); say(t,0xff70e870); shop_lvl=1;
        }
    }
}
static void shop_draw(void){
    int inn=ram[0x41]==SHOP_INN, id[4], price[4], n=inn?0:stock(id,price); char t[64];
    int pawn=ram[0x41]==SHOP_PAWN; const char*name = pawn?"PAWN":inn?"INN":ram[0x41]==SHOP_ITEM?"ITEMS":"ARMOR";
    box(32,56,278,300); mtext(70,78,name,4,0xfff8d848);
    const char*opt[2]={pawn?"SELL":inn?"REST":"BUY","LEAVE"};
    for(int i=0;i<2;i++){ int sel=shop_lvl==0&&i==shop_row, cur=shop_lvl>0&&i==0;
        mtext(92,150+i*40,opt[i],3,sel?0xffffffff:cur?0xfff8d848:0xff8890c0); if(sel) mtext(66,150+i*40,">",3,0xfff8d848); }
    box(32,364,278,188);
    mtext(64,390,"GOLD",3,0xfff8d848); snprintf(t,sizeof t,"%d",gold()); mtext(160,390,t,3,0xffffffff);
    box(318,56,706,496);
    if(pawn) pawn_draw();
    else if(inn){
        mtext(64,438,"LIFE",3,0xfff8d848); snprintf(t,sizeof t,"%d/%d",ram[0x3c1],ram[0x3c0]); mtext(160,438,t,2,0xffffffff);
        mtext(64,486,"MP",3,0xfff8d848); snprintf(t,sizeof t,"%d/%d",ram[0x708],ram[0x709]); mtext(160,486,t,2,0xffffffff);
        mtext(350,78,"A NIGHT'S REST",4,0xffffffff);
        mtext(356,150,"PRICE",3,0xfff8d848); snprintf(t,sizeof t,"%d",inn_price()); mtext(560,150,t,3,gold()>=inn_price()?0xffffffff:0xffff6060);
        mtext(356,206,"RESTORES LIFE AND MP",3,0xffa8b0e0);
    } else {
        mtext(350,78,"FOR SALE",4,0xffffffff);
        for(int i=0;i<n;i++){ int y=140+i*48, sel=shop_lvl>0&&i==shop_top;
            uint32_t c=!shop_lvl?0xff7078b0:sel?0xffffffff:0xffa8b0e0;
            mtext(392,y,item_name(id[i]),3,c); snprintf(t,sizeof t,"%d",price[i]); mtext(940-(int)strlen(t)*18,y,t,3,gold()<price[i]?0xffff6060:c);
            if(sel) mtext(356,y,">",3,0xfff8d848); }
        if(shop_lvl){
            int it=id[shop_top], o,l; shop_block(it,&o,&l);
            snprintf(t,sizeof t,"OWNED %d",shop_owned(it)); mtext(64,438,t,2,0xffffffff);
            snprintf(t,sizeof t,"FREE SLOTS %d/%d",shop_free(it),l); mtext(64,466,t,2,0xffffffff);
        }
        if(shop_lvl==2){
            mtext(356,368,"QUANTITY",3,0xfff8d848); snprintf(t,sizeof t,"- %d +",shop_qty); mtext(560,368,t,3,0xffffffff);
            mtext(356,416,"TOTAL",3,0xfff8d848); snprintf(t,sizeof t,"%d",shop_qty*price[shop_top]); mtext(560,416,t,3,0xffffffff);
        }
    }
    if(shop_msg[0]) mtext(356,500,shop_msg,3,shop_msgc);
    box(32,564,992,72);
    const char*ok = shop_lvl==2?(pawn?"SELL":"BUY") : shop_lvl==1?"CHOOSE":"SELECT", *back = shop_lvl?"BACK":"LEAVE";
    if(!pad_style){ snprintf(t,sizeof t,"ARROWS: %s   X: %s   Z: %s",shop_lvl==2?"QUANTITY":"PICK",ok,back); mtext(70,593,t,2,0xffffffff); }
    else { dpad_icon(90,600,1); mtext(116,593,shop_lvl==2?"QUANTITY":"PICK",2,0xffffffff);
        button_icon(520,600,pad_style==3); mtext(546,593,ok,2,0xffffffff);
        button_icon(720,600,pad_style!=3); mtext(746,593,back,2,0xffffffff); }
}
/* after each game frame. Returns 1 when the menu should open. */
static int shop_track(void){
    int m=ram[0x41];
    if(m<SHOP_ARMOR || m>SHOP_PAWN || (m!=SHOP_PAWN && shop_index()<0)){ shop_wait=shop_done=shop_auto=0; return 0; }
    if(shop_done || shop_on || ++shop_wait<150) return 0;       /* let the game finish drawing its question */
    shop_on=1; shop_lvl=shop_row=shop_top=0; shop_msg[0]=0;
    return 1;
}
/* after the menu closes, answer the game: A to take the room, then B until it sends the hero out */
static int shop_pad(void){
    int t=shop_auto++;
    if(t<8) return 0;
    if(shop_rest) return t<14 ? 64 : t>=26&&t<32 ? 1 : t>360 && t%40<4 ? 2 : 0;   /* the question starts on NO */
    return t%40>=8 && t%40<12 ? 2 : 0;
}
/* Every change of place (game mode 1): hold a black screen until the new one has settled, then fade it in.
   The game runs at its normal speed underneath, so the music is not cut. */
static int door_dark, door_wait, door_frames;
/* After each game frame of a transition: nothing that has arrived in the new place may move or take damage. */
static void hold_still(void){
    static u8 at[32][4], have[32], hp; static int loc=-1;
    int on = ram[0x41]==8 && (door_dark || shop_fade || (shop_leaving && ram[0x6c]!=shop_loc));
    if(!on){ loc=-1; return; }
    if(loc!=ram[0x6c]){ loc=ram[0x6c]; memset(have,0,sizeof have); hp=ram[0x3c1]; }
    static const int reg[4]={0x70,0x90,0xb0,0xd0};
    for(int i=0;i<32;i++){
        if(!(ram[0x4a0+i]||ram[0x300+i])){ have[i]=0; continue; }
        for(int k=0;k<4;k++){ if(have[i]) ram[reg[k]+i]=at[i][k]; else at[i][k]=ram[reg[k]+i]; }
        have[i]=1; }
    ram[0x3c1]=hp;
}
static void door_track(void){
    int m=ram[0x41];
    if(m==1 && !door_dark){ door_dark=1; door_wait=door_frames=0; }
    if(!door_dark) return;
    if(shop_on || m==0x10 || m==0x11){ door_dark=0; return; }          /* a menu or something to read */
    if((m==8 && ++door_wait>30) || ++door_frames>300){ door_dark=0; shop_fade=16; }
}
/* The game's own shop screens are never shown: run its frames unseen until our menu is due, and again
   after it closes until the hero is out. Returns 1 if the menu has just opened. */
static int shop_skip(void){
    int ran=0, settle=0, opened=shop_track();
    while(!opened && !shop_on && ran<3000){
        if(ram[0x41]>=SHOP_ARMOR && ram[0x41]<=SHOP_PAWN) pad = shop_auto ? shop_pad() : 0;
        else if(shop_leaving){
            /* stay unseen through the game's fade and the hero's arrival flicker, then fade in our picture */
            if(ram[0x41]==0x10 || ram[0x41]==0x11){ shop_leaving=0; break; }       /* something to read: show it */
            if(ram[0x41]==8 && (ram[0x6c]!=shop_loc ? ++settle>30 : ++settle>180)){ shop_leaving=0; shop_fade=16; break; }
            pad=0;
        } else break;
        frame(); hold_still(); ghosts(); ran++; opened=shop_track(); }
    if(ran) snd_n=0;
    return opened;
}
