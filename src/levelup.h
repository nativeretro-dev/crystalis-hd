/* The level-up screen: what each stat went from and to, and a wait for the confirm button. The game's level-up
   routine ($35188) records the old values in core.c; once it has finished, lvlup_open() reads the new ones. */
static int lvl_new[6];
static void lvlup_open(void){
    lvl_new[0]=ram[0x421]; lvl_new[1]=ram[0x3c0]; lvl_new[2]=ram[0x709];
    stats(ram[0x711],ram[0x713],ram[0x714],ram[0x716],&lvl_new[3],&lvl_new[4],&lvl_new[5]);
    lvl_on=1;
}
static void lvl_input(int k){ if(k&(1|8)) lvl_on=0; }
static void lvl_draw(void){
    static const char*lab[6]={"LEVEL","LIFE","FORCE","ATTACK","ARMOR","SHIELD"};
    box(212,150,600,420); mtext(262,184,"LEVEL UP!",5,0xfff8d848);
    for(int i=0;i<6;i++){ int y=270+i*40; char t[24];
        mtext(262,y,lab[i],3,0xffd8d8f0);
        snprintf(t,sizeof t,"%d",lvl_old[i]); mtext(520,y,t,3,0xffa8b0e0);
        mtext(590,y,">",3,0xfff8d848);
        snprintf(t,sizeof t,"%d",lvl_new[i]); mtext(650,y,t,3,lvl_new[i]>lvl_old[i]?0xff70e870:0xffffffff); }
    if(!pad_style) mtext(262,520,"PRESS X TO CONTINUE",2,0xffffffff);
    else { mtext(262,520,"PRESS",2,0xffffffff); button_icon(380,527,pad_style==3); mtext(410,520,"TO CONTINUE",2,0xffffffff); }
}
