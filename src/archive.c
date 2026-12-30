#include "port.h"
#include "profile.h"
#include "game/resources/archive.h"
#include "compat/data_layout.h"

/* Keep the index in the old H1 code gap. Only mutable records use the heap. */
Record directory[RECORDS] __attribute__((section(".directory")));
static uint8_t metadata[112*1024] __attribute__((section(".directory"), aligned(4)));
static H2File *file;
static U length, meta_size,position;
static uint8_t combat_script[96*1024];
static U script_size;
U fonts[3];
U pack_reads,pack_bytes;

int pack_read_raw(U offset, void *buffer, U size)
{
    if (!file || offset > length || size > length-offset) return 0;
#ifdef MISSION_H2_PROFILE
    U started=profile_clock();
#endif
    if (position!=offset && h2_files()->seek(file,(int)offset,H2_SEEK_SET)!=(int)offset) {
        position=~0u;
        return 0;
    }
    int ok=!h2_file_read_exact(file,buffer,size);
    position=ok?offset+size:~0u;
    pack_reads++;pack_bytes+=size;
#ifdef MISSION_H2_PROFILE
    profile_read(started,size);
#endif
    return ok;
}

/* A wave slot lasts 46 ms. Recheck it between physical reads, including
   reads of the hero sheets and repeated small tiles. The mixer may move
   the shared cursor, so always resume at an explicit absolute offset. */
int read_at(U offset, void *buffer, U size)
{
    if(!file || offset>length || size>length-offset)return 0;
    if(size>=8192)sound_refill();
    while(size){
        U n=small(size,32768);
        if(!pack_read_raw(offset,buffer,n))return 0;
        offset+=n;
        buffer=(uint8_t *)buffer+n;
        size-=n;
        sound_refill();
    }
    return 1;
}

int pack_open(void)
{
    struct {char id[8]; U size, start, count, font[3];} head;
    file=h2_files()->open(MISSION_PACK,"rb");
    if (!file) return 0;
    position=~0u;
    int total=h2_file_size(file);
    length=total>0?(U)total:0;
    if (read_at(0,&head,sizeof(head)) && !memcmp(head.id,"SMH3HD02",8)
        && head.size==length && head.count<=sizeof(metadata)
        && read_at(sizeof(head),directory,sizeof(directory))
        && read_at(head.start,metadata,head.count)) {
        meta_size=head.count;
        memcpy(fonts,head.font,sizeof(fonts));
        return 1;
    }
    pack_close();
    return 0;
}

void pack_close(void)
{
    if (file) h2_files()->close(file);
    file=NULL;
}

const Atlas *atlas(U id)
{
    if (!id || id>=RECORDS) return NULL;
    const Record *r=directory+id;
    if(r->kind!=1 || r->offset>meta_size || r->size>meta_size-r->offset ||
       r->size<20 || (r->offset&3)) return NULL;
    const Atlas *a=(const Atlas *)(metadata+r->offset);
    if (!a->width || !a->height || !a->count || a->sw%a->width || a->sh%a->height ||
        r->size!=16u+4u*a->count || (U)(a->sw/a->width)*(a->sh/a->height)!=a->count) return NULL;
    return a;
}

uint32_t resource_index_open(uint32_t path) { (void)path; return file!=NULL; }
uint32_t resource_data_open(uint32_t path) { (void)path; return file!=NULL; }
uint32_t resource_data_close(void) { return 1; }
uint32_t resource_index_close(void) { return 1; }

uint32_t resource_load(uint32_t id, int *count)
{
    id &= 0xffff;
    if(count) *count=0;
    if(!id || id>=RECORDS || !directory[id].size) return 0;
    Record *r=&directory[id];
    if(count) *count=(int)r->size;
    if (r->kind==9) return (U)r;
    if (r->kind==1) return (U)atlas(id);
    U *slot=&g_resource_buffers+id;
    if(!*slot && r->size<=512*1024) {
        uint8_t *data=game_alloc(r->size+96);
        const uint8_t *warm=id==100?menu_data(id,r->size):NULL;
        if(id==97 && script_size==r->size)warm=combat_script;
        if(!data || (!warm && !read_at(r->offset,data,r->size))) {
            game_free(data);
            return 0;
        }
        if(warm)memcpy(data,warm,r->size);
        else if(id==97 && r->size<=sizeof combat_script){
            memcpy(combat_script,data,r->size);script_size=r->size;
        }
        memset(data+r->size,0,96);
        *slot=(U)data;
    }
    return *slot;
}
uint32_t resource_data_get(uint32_t id) { return resource_load(id,NULL); }
uint32_t resource_release(uint32_t id)
{
    id &= 0xffff;
    if(id && id<RECORDS) {
        U *slot=&g_resource_buffers+id;
        game_free((void *)*slot);
        *slot=0;
    }
    return 1;
}
uint32_t resource_release_all(void)
{
    for (U i=1;i<RECORDS;i++) if ((&g_resource_buffers)[i]) resource_release(i);
    return 1;
}
