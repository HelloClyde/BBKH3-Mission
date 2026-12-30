#include "port.h"
extern int remove_file(const char *),rename_file(const char *,const char *),space(unsigned,H2DiskSpace *);
extern int mission_stack(void);
extern void mission_abort(void) __attribute__((noreturn));
static H2Pointer pen;
static H2Keys keys;
static Pixel lcd[PIXELS];
static U output[480][800] __attribute__((aligned(32)));
static const H2Files files={h3_open,h3_close,h3_read,h3_write,h3_seek,h3_tell,remove_file,rename_file,space};
const H2Files *h2_files(void){return &files;}
Pixel *h2_framebuffer(void){return lcd;}
enum { TOP=13, VIEW=453 };
static inline U rgb(U c){
    U v=((c&0xf800)<<8)|((c&0x07e0)<<5)|((c&31)<<3);
    return v|((v>>5)&0x070007)|((v>>6)&0x300);
}
U world_frames,present_ticks,world_ticks;
static U low[256],high[256];
extern void mission_mxu(const Pixel *src,U *dst,U blocks);
static int use_mxu=-1;
static int check_mxu(void){
    H3File *skip=h3_open(MISSION_DATA "NO_MXU.TXT","rb");
    if(skip){h3_close(skip);return 0;}
    static const Pixel pattern[8] __attribute__((aligned(32)))={
        0,65535,0x07e0,0xf800,0x001f,0x9c74,0x1234,0xabcd};
    U out[8]={0};
    mission_mxu(pattern,out,2);
    for(int i=0;i<8;i++)if(out[i]!=rgb(pattern[i]))return 0;
    return 1;
}
void present_pixels(const Pixel *src){
    if(use_mxu<0)use_mxu=check_mxu();
    U before=h3_ticks();
    if(!high[255])for(U i=0;i<256;i++){low[i]=rgb(i);high[i]=rgb(i<<8);}
    for(int y=0;y<PH;y++){
        U *dst=output[TOP+y];
        if(use_mxu && !((U)src&3)){
            mission_mxu(src,dst,PW/4);
            src+=PW;
            continue;
        }
        for(int x=0;x<PW;x+=4){
            U c0=src[0],c1=src[1],c2=src[2],c3=src[3];
            dst[x]=low[c0&255]|high[c0>>8];
            dst[x+1]=low[c1&255]|high[c1>>8];
            dst[x+2]=low[c2&255]|high[c2>>8];
            dst[x+3]=low[c3&255]|high[c3>>8];
            src+=4;
        }
    }
    h3_present(&output[0][0],NULL,0);
    present_ticks+=h3_ticks()-before;
}
void h2_present_full(void){present_pixels(lcd);}
void pump(void){
    H3Event e;
    h3_event(&e,0);
    if(h3_closing())mission_abort();
    if(e.type==H3_UP)pen.buttons=0;
    if(e.type==H3_DOWN || (e.type==H3_MOVE && pen.buttons)){
        if((unsigned)e.x<800 && (unsigned)(e.y-TOP)<VIEW)
            pen=(H2Pointer){e.x*3/5,(e.y-TOP)*HEIGHT/VIEW,1};
    }
    if(e.type==H3_KEYUP || e.type==H3_KEYDOWN){
        static const unsigned codes[]={H3_KEY_HOME,H3_KEY_LEFT,H3_KEY_RIGHT,H3_KEY_SEARCH};
        for(int i=0;i<4;i++)if(e.key==codes[i])keys.down[i]=e.type==H3_KEYDOWN;
    }
}
int h2_poll_pointer(H2Pointer *out){*out=pen;return 0;}
int h2_poll_keys(H2Keys *out){*out=keys;return 0;}
unsigned h2_pcm_write(H2Pcm *p,const int16_t *src,unsigned count){
    static int16_t stereo[2048];
    if(count>512)count=512;
    for(unsigned i=0;i<count;i++){
        int16_t v=src[i],mid=i+1<count?(v+src[i+1])/2:v;
        stereo[4*i]=stereo[4*i+1]=v;
        stereo[4*i+2]=stereo[4*i+3]=mid;
    }
    return h3_pcm_write(p,stereo,count*2)/2;
}
int h3_main(void){
    if(h3_init("使命"))return -1;
    int rc=mission_stack();
    if(rc){sound_close();pack_close();all_free();}
    h3_shutdown();
    return 0;
}
