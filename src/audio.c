#include "port.h"

/* PCM is 11025 Hz, mono, signed little endian. */
enum { CHUNK=512, SAMPLES=4096 };
typedef struct {
    U descriptor, offset, length, cursor, loops, first, past;
    int16_t samples[SAMPLES];
} Voice;
static Voice voices[8] __attribute__((section(".directory")));
static H2Pcm *stream;
static int volume=70,running;
static U checked_at, retry_at;
static unsigned idle_polls;
static int16_t mix[CHUNK];
static int ready;
/* One block of lookahead per voice. Keep the music cursor separate from
   sprite and script reads in the same archive. */
static H3File *music;
static U music_pos;
static int tried_music;
static int16_t ahead[8][SAMPLES] __attribute__((aligned(32)));
static U ahead_count[8];
static int music_read(U off,void *dst,U bytes)
{
    if(!tried_music){
        tried_music=1;
        music=h3_open(MISSION_PACK,"rb");
        music_pos=0;
    }
    if(music){
        if((music_pos==off || h3_seek(music,off,H3_SEEK_SET)==(int)off) &&
           !h3_file_read_exact(music,dst,bytes)){
            music_pos=off+bytes;
            pack_reads++;pack_bytes+=bytes;
            return 1;
        }
        h3_close(music);music=NULL;
    }
    return pack_read_raw(off,dst,bytes);
}
static void prefetch_music(void)
{
    for(int i=0;i<8;i++){
        Voice *v=voices+i;
        if(!v->length || v->loops || !v->past || ahead_count[i] ||
           v->length<=2*SAMPLES)continue;
        U next=v->past==v->length?0:v->past;
        U count=small(SAMPLES,v->length-next);
        if(music_read(v->offset+2*next,ahead[i],2*count))ahead_count[i]=count;
        return;
    }
}
static uint8_t steps[100*1024] __attribute__((aligned(32)));
static U step_base,step_bytes;
void cache_steps(void)
{
    if(step_bytes)return;
    step_base=directory[10601].offset;
    U end=directory[10609].offset+directory[10609].size;
    if(end>step_base && end-step_base<=sizeof steps && pack_read_raw(step_base,steps,end-step_base))
        step_bytes=end-step_base;
}
static uint8_t clips[12][16384] __attribute__((aligned(32)));
static U clip_ids[12],clip_next;
static int samples_read(Voice *v)
{
    U off=v->offset+2*v->cursor,bytes=(v->past-v->cursor)*2;
    if(step_bytes && off>=step_base && off+bytes<=step_base+step_bytes){
        memcpy(v->samples,steps+(off-step_base),bytes);
        return 1;
    }
    U index=v-voices;
    if(ahead_count[index]){
        U count=ahead_count[index];
        ahead_count[index]=0;
        if(2*count==bytes){
            memcpy(v->samples,ahead[index],bytes);
            return 1;
        }
    }
    if(v->length<=sizeof(clips[0])/2){
        U i=0;
        while(i<12 && clip_ids[i]!=v->offset)i++;
        if(i==12){
            i=clip_next++%12;clip_ids[i]=0;
            if(!pack_read_raw(v->offset,clips[i],v->length*2))return 0;
            clip_ids[i]=v->offset;
        }
        memcpy(v->samples,clips[i]+2*v->cursor,bytes);return 1;
    }
    return v->loops?pack_read_raw(off,v->samples,bytes):music_read(off,v->samples,bytes);
}

void sound_close(void)
{
    if(music)h3_close(music);
    music=NULL;tried_music=0;
    memset(ahead_count,0,sizeof ahead_count);
    running=ready=idle_polls=0;
    if(stream) h2_pcm_close(stream);
    stream=NULL;
    memset(voices,0,sizeof(voices));
}
U sound_api(U op,const U *a)
{
    switch(op) {
    case 0x40:volume=small(a[0]&255,100);break;
    case 0x44:return volume;
    case 0x50:case 0x54:
        for(int i=0;i<8;i++) if(voices[i].descriptor==a[0]) voices[i].length=0;
        break;
    case 0x58:
        if(!stream) stream=h2_pcm_open(11025,1);
        if(!stream) retry_at=now_ms()+500;
        return stream!=NULL;
    case 0x60:running=1;idle_polls=0;break;
    case 0x64:running=ready=0;if(stream){h2_pcm_close(stream);stream=NULL;}break;
    case 0x68:sound_close();break;
    case 0x5c: {
        if(a[0]>=8) return 0;
        Voice *v=&voices[a[0]];
        ahead_count[a[0]]=0;
        v->length=0;
        if(a[1]) {
            const Record *r=*(const Record **)a[1];
            if((U)r<(U)directory || (U)r>=(U)(directory+RECORDS) ||
               ((U)r-(U)directory)%sizeof(Record) || r->kind!=9) return 0;
            v->descriptor=a[1]; v->offset=r->offset; v->length=r->size/2;
            v->cursor=v->first=v->past=0; v->loops=a[2];
            idle_polls=0;
            /* Prime looping music before the title/map starts drawing. */
            if(!v->loops)sound_pump();
        }
        break;
    }
    }
    return 1;
}

void sound_pump(void)
{
    if(!running || !volume) return;
    if(!ready) {
        unsigned i=0;
        while(i<8 && !voices[i].length) i++;
        if(i==8) return;
    }
    U now=now_ms();
    if(!stream) {
        /* Another player may still be closing when the game starts. */
        if((int)(now-retry_at)<0) return;
        stream=h2_pcm_open(11025,1);
        if(!stream) {retry_at=now+500;return;}
    }
    /* H3 owns the four submitted wave buffers. A busy slot returns zero;
       keep its unsent successor in mix until the next idle pass. */
    if(idle_polls && now-checked_at<8 && --idle_polls) return;
    checked_at=now;
    idle_polls=0;
    if(!ready) {
        int accum[CHUNK]={0},active=0;
        for(int i=0;i<8;i++) {
            Voice *v=voices+i;
            if(!v->length) continue;
            active++;
            for(int j=0;j<CHUNK;j++) {
                if(v->cursor==v->length) {
                    if(v->loops && !--v->loops) {v->length=0;break;}
                    v->cursor=0;
                }
                if(v->cursor<v->first || v->cursor>=v->past) {
                    v->first=v->cursor;
                    v->past=v->cursor+small(SAMPLES,v->length-v->cursor);
                    if(!samples_read(v)) {
                        v->length=0;break;
                    }
                }
                accum[j]+=v->samples[v->cursor++ - v->first];
            }
        }
        if(!active) return;
        for(int j=0;j<CHUNK;j++) mix[j]=small(32767,large(-32768,accum[j]*volume/100));
        ready=CHUNK;
    }
    U written=h2_pcm_write(stream,mix+CHUNK-ready,ready);
    ready-=written;
    if(!written){idle_polls=8;prefetch_music();}
}


/* During synchronous loads now_ms() may stand still. Poll the actual
   wave slots, stopping immediately on a busy slot. Audio reads use the
   raw archive path, so a refill cannot recursively start another mix. */
void sound_refill(void)
{
    if(!running || !volume || !stream)return;
    for(int i=0;i<4;i++){
        idle_polls=0;
        sound_pump();
        if(ready)break;
    }
}
