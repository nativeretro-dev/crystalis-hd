/* Three save slots (save1.state .. save3.state), each a full snapshot of the machine. */
#include <sys/stat.h>
#include <time.h>
enum { SLOTS=3 };
static int cur_slot;                     /* 1..3: what F5 and F8 use; 0 until a slot is saved or loaded */
static char slot_text[SLOTS][64];
static const char*slot_path(int n){ static char p[24]; snprintf(p,sizeof p,"save%d.state",n); return p; }
static int slot_used(int n){ struct stat s; return !stat(slot_path(n),&s); }
/* a state file begins with the game's 2K of RAM, so a slot can be described without loading it */
static void slots_scan(void){
    for(int n=1;n<=SLOTS;n++){
        static u8 m[2048]; struct stat s; FILE*f=fopen(slot_path(n),"rb"); char*t=slot_text[n-1];
        if(!f){ snprintf(t,64,"%d  - EMPTY -",n); continue; }
        if(fread(m,1,sizeof m,f)!=sizeof m || stat(slot_path(n),&s)) snprintf(t,64,"%d  UNREADABLE",n);
        else { char when[24]; strftime(when,sizeof when,"%m/%d %H:%M",localtime(&s.st_mtime));
            snprintf(t,64,"%d  LV %-2d  LIFE %d/%d  %s",n,m[0x421],m[0x3c1],m[0x3c0],when); }
        fclose(f);
    }
}
/* the most recently written slot, or 0 when all are empty */
static int slot_latest(void){
    int best=0; time_t when=0;
    for(int n=1;n<=SLOTS;n++){ struct stat s; if(!stat(slot_path(n),&s) && (!best || s.st_mtime>when)){ best=n; when=s.st_mtime; } }
    return best;
}
/* the old single quick save becomes slot 1; the original file is left where it is */
static void slots_adopt(void){
    if(slot_used(1)) return;
    FILE*in=fopen("quicksave.state","rb"); if(!in) return;
    FILE*out=fopen("save1.state","wb");
    if(out){ static u8 b[65536]; size_t n; while((n=fread(b,1,sizeof b,in))) fwrite(b,1,n,out); fclose(out); }
    fclose(in);
}
