#include "port.h"
#include "game/resources/images.h"
#include "compat/data_layout.h"

/* Contiguous FIFO of native, cropped scanlines. Offsets are stable across
   scene changes. Drop a cache entry before reusing any part of its memory. */
enum { CACHE_BYTES=2560*1024, CACHED=512, BUCKETS=1024 };
static uint8_t cache[CACHE_BYTES] __attribute__((section(".pool"),aligned(8)));
typedef struct {U key,start; uint16_t next;} Tile;
static Tile tiles[CACHED];
/* IDs in the chains are one greater than the FIFO slot. Zero ends a chain. */
static uint16_t buckets[BUCKETS];
static unsigned head,tail,write_at;

/* Map atlases stay resident independently of transient character and UI
   frames. Each atlas is one contiguous range in the existing pack. */
enum { MAP_IMAGE_BUDGET=5*1024*1024, PRELOAD_CHUNK=64*1024, MAP_ATLAS_SLOTS=256 };
static uint8_t *map_images;
typedef struct {U id; const uint8_t *data;} MapAtlas;
static MapAtlas map_atlases[MAP_ATLAS_SLOTS];
/* Packed scanline tables can start 2 bytes off a word boundary when an
   atlas is read whole, although their RGB565 spans are always aligned. */
typedef struct __attribute__((packed, may_alias)) { U offset; } RowStart;

static MapAtlas *map_atlas_slot(U id)
{
    unsigned slot=(id*2654435761u)>>24;
    while(map_atlases[slot].id && map_atlases[slot].id!=id) slot=(slot+1)%MAP_ATLAS_SLOTS;
    return &map_atlases[slot];
}

enum { ENEMY_SHEETS=16, ENEMY_LIMIT=6*1024*1024 };
static uint8_t *enemy_data[ENEMY_SHEETS];
static U enemy_count,enemy_bytes;
typedef struct {U id,done; uint8_t loaded[32];} Pending;
static Pending pending[ENEMY_SHEETS];
static int shared_shadow;
static U pending_count, prediction[ENEMY_SHEETS],predict_cursor;

static struct {U map,id;} recent[48];
static U history_pos;
static U skill_desc,skill_id,skill_done;
static uint8_t skill_buf[256*1024] __attribute__((section(".pool"),aligned(32)));
static void queue_ui(void);

U enemy_hits,enemy_misses,enemy_peak;
void map_images_release(void)
{
    while(enemy_count)game_free(enemy_data[--enemy_count]);
    enemy_bytes=pending_count=skill_desc=skill_id=skill_done=0;
    if(!map_images) return;
    memset(map_atlases,0,sizeof(map_atlases));
    game_free(map_images);
    map_images=NULL;
}

static U atlas_bytes(const Atlas *a)
{
    if(!a || a->offsets[a->count]<=a->offsets[0]) return 0;
    return a->offsets[a->count]-a->offsets[0];
}

/* Each species shares one body and one optional shadow. Avoid extra
   reads per direction and retain a contiguous reserve for UI and scripts. */
static void cache_sheet(U id,int defer)
{
    if(!map_images || !id || enemy_count>=ENEMY_SHEETS)return;
    if(shared_shadow && id==3222)id=3218;
    MapAtlas *slot=map_atlas_slot(id);
    if(slot->data)return;
    for(U i=0;i<enemy_count;i++)if(pending[i].id==id)return;
    const Atlas *a=atlas(id);
    U n=atlas_bytes(a);
    if(!n || n>ENEMY_LIMIT-enemy_bytes)return;
    uint8_t *data=game_alloc(n);
    if(!data)return;
    void *reserve=h3_malloc(3*1024*1024);
    if(!reserve){game_free(data);return;}
    h3_free(reserve);
    prediction[enemy_count]=0;
    Pending *job=pending+enemy_count;
    *job=(Pending){.id=id};
    if(defer && a->count<=256)pending_count++;
    else {
        if(!read_at(a->offsets[0],data,n)){game_free(data);return;}
        *slot=(MapAtlas){id,data};
        job->done=n;
    }
    enemy_data[enemy_count++]=data;
    enemy_bytes+=n;
    if(enemy_bytes>enemy_peak)enemy_peak=enemy_bytes;
}
void cache_enemy(const uint16_t *desc)
{
    if(!desc)return;
    for(int j=4;j<=5;j++){
        U id=desc[j];
        if(!id || (j==5 && !g_ui_settings_state_previous))continue;
        U i=0;
        while(i<48 && (recent[i].map!=g_map_resource_id || recent[i].id!=id))i++;
        if(i==48){
            i=history_pos++%48;
            recent[i].map=g_map_resource_id;recent[i].id=id;
        }
        cache_sheet(id,1);
    }
}

/* Common HUD, effects and nearby scenery identified by walking traces.
   Only populate after the terrain to avoid duplicate resident atlases. */
static uint8_t common[1728*1024] __attribute__((section(".pool"),aligned(32)));
static void cache_common(void)
{
    static const uint16_t ids[]={6,9,17,1026,1032,1033,1050,1051,1125,
                                 8024,8025,8028,8342,8345,8349,8350};
    static const uint16_t grass[]={21,11,7,42,8119,3206,1002,6,9,17,1026,1125};
    const uint16_t *set=g_map_resource_id==408?grass:ids;
    U count=(set==grass?sizeof(grass):sizeof(ids))/sizeof(*set);
    U used=0;
    for(U i=0;i<count;i++){
        U id=set[i];
        if(id==3206 && !g_ui_settings_state_previous)continue;
        MapAtlas *slot=map_atlas_slot(id);
        if(slot->data)continue;
        const Atlas *a=atlas(id);
        U bytes=atlas_bytes(a);
        if(!bytes || bytes>sizeof(common)-used)continue;
        if(!read_at(a->offsets[0],common+used,bytes))continue;
        *slot=(MapAtlas){id,common+used};
        used+=(bytes+3)&~3u;

    }
}

void map_images_preload(const uint16_t *ids,unsigned count)
{
    menu_release();
    map_images_release();
    cache_steps();
    if(count>MAP_ATLAS_SLOTS/2) count=MAP_ATLAS_SLOTS/2;
    U capacity=0;
    for(unsigned i=0;i<count;i++) {
        U size=atlas_bytes(atlas(ids[i]));
        if(size<=MAP_IMAGE_BUDGET-capacity) capacity+=(size+3)&~3u;
    }
    for(;capacity>=64*1024;capacity=(capacity/2)&~3u) {
        map_images=game_alloc(capacity);
        if(map_images) break;
    }
    if(!map_images) return;

    U used=0;
    for(unsigned i=0;i<count;i++) {
        U id=ids[i];
        const Atlas *a=atlas(id);
        U size=atlas_bytes(a);
        if(!size || size>capacity-used) continue;
        MapAtlas *slot=map_atlas_slot(id);
        if(slot->data) continue;
        U read=0;
        while(read<size) {
            U chunk=size-read;
            if(chunk>PRELOAD_CHUNK) chunk=PRELOAD_CHUNK;
            if(!read_at(a->offsets[0]+read,map_images+used+read,chunk)) break;
            read+=chunk;

        }
        if(read!=size) continue;
        *slot=(MapAtlas){id,map_images+used};
        used+=(size+3)&~3u;
    }
    if(!used) map_images_release();
    else {
        /* The two snake shadows in HD02 are byte-identical. */
        const Atlas *a=atlas(3218),*b=atlas(3222);
        shared_shadow=a && b && a->count==64 && b->count==64 &&
                      atlas_bytes(a)==641722 && atlas_bytes(b)==641722;
        for(U j=0;shared_shadow && j<=64;j++)
            if(a->offsets[j]-a->offsets[0]!=b->offsets[j]-b->offsets[0])shared_shadow=0;
        cache_common();
        if(g_map_resource_id==408){
            /* Scenario 4000, map 408. Prioritize the three common variants. */
            static const uint16_t snakes[]={3205,3221,3217,3218,3225,3206,3222,3229};
            for(U i=0;i<8;i++){
                U id=snakes[i];
                if(!g_ui_settings_state_previous && (id==3218 || i>=5))continue;
                cache_sheet(id,0);
            }
        }
        for(U i=0;i<48;i++)
            if(recent[i].map==g_map_resource_id)cache_sheet(recent[i].id,0);
        queue_ui();
    }
}

static unsigned tile_bucket(U key)
{
    return ((key ^ (key>>11))*2654435761u)>>22;
}

static void evict_tile(void)
{
    unsigned slot=tail++%CACHED;
    Tile *tile=&tiles[slot];
    uint16_t *link=&buckets[tile_bucket(tile->key)];
    while(*link!=slot+1) link=&tiles[*link-1].next;
    *link=tile->next;
}

/* Keep the two active animation sheets out of the general eviction queue. */
static uint8_t poses[3584*1024] __attribute__((section(".pool"),aligned(32)));
static U pose_ids[2],pose_starts[2],pose_used;
static const uint8_t *animation_sheet(U id,const Atlas *a)
{
    if(a->width!=150 || a->height!=150 || a->count!=168) return NULL;
    for(unsigned s=0;s<2;s++) if(pose_ids[s]==id) return poses+pose_starts[s];
    U size=atlas_bytes(a);
    unsigned slot=pose_ids[0]?1:0;
    if(!size || size>sizeof(poses)-pose_used || pose_ids[slot])return NULL;
    if(!read_at(a->offsets[0],poses+pose_used,size))return NULL;
    pose_starts[slot]=pose_used;pose_used+=(size+3)&~3u;
    pose_ids[slot]=id;
    return poses+pose_starts[slot];
}

/* Menu assets and world animation sheets have disjoint lifetimes.
   Each idle pass does at most one transfer. An early tap only finishes
   the particular sheet the selected page needs. */
typedef struct {U id,start,bytes,done; uint8_t *data;} MenuAsset;
static MenuAsset ui[5];
static uint8_t panel[440*1024] __attribute__((aligned(32)));
static uint8_t icons[240*1024] __attribute__((section(".pool"),aligned(32)));
static void queue_ui(void){
    U ids[]={g_actors_record_field_34?20:14,64,10,30,16};
    U used=0;
    for(U i=0;i<5;i++){
        const Atlas *a=atlas(ids[i]);
        U n=atlas_bytes(a);
        if(ui[i].id==ids[i] && ui[i].bytes==n)continue;
        ui[i]=(MenuAsset){0};
        if(!n || n>(i?sizeof(icons)-used:sizeof(panel)))continue;
        ui[i]=(MenuAsset){ids[i],a->offsets[0],n,0,i?icons+used:panel};
        if(i)used+=(n+3)&~3u;
    }
}
static MenuAsset menu_assets[7];
static U menu_count,menu_cursor;
/* Settings can be opened from the title or over a running map. Never
   borrow the hero animation buffer while the map is active. */
static MenuAsset tabs[4];
static U tab_cursor;
static int settings_open;
static void tabs_release(void){
    for(U i=0;i<4;i++)game_free(tabs[i].data);
    memset(tabs,0,sizeof tabs);
    tab_cursor=0;
}
static void tabs_prepare(void){
    static const U ids[]={50,48,54,16};
    for(U i=0;i<4;i++){
        const Atlas *a=atlas(ids[i]);
        U n=atlas_bytes(a);
        if(!n || n>768*1024)continue;
        uint8_t *data=game_alloc(n);
        if(!data)continue;
        tabs[i]=(MenuAsset){ids[i],a->offsets[0],n,0,data};
    }
}
void settings_cache(int active){
    settings_open=active;
    if(menu_count)return;
    if(active)tabs_prepare();
    else tabs_release();
}
void menu_release(void){
    tabs_release();
    menu_count=menu_cursor=0;
}
void menu_prepare(void){
    static const U ids[]={5,3,4,100,21,49,51};
    if(menu_count)return;
    tabs_prepare();
    pose_used=pose_ids[0]=pose_ids[1]=0;
    U used=0;
    for(U i=0;i<sizeof(ids)/sizeof(ids[0]);i++){
        U id=ids[i],start,n;
        if(id==100){
            start=directory[id].offset;n=directory[id].size;
        }else{
            const Atlas *a=atlas(id);
            if(!a)continue;
            start=a->offsets[0];n=atlas_bytes(a);
        }
        if(!n || n>sizeof(poses)-used)continue;
        menu_assets[menu_count++]=(MenuAsset){id,start,n,0,poses+used};
        used+=(n+3)&~3u;
    }
}
static int menu_fill(MenuAsset *m,U n){
    if(!read_at(m->start+m->done,m->data+m->done,n)){
        m->bytes=0;return 0;
    }
    m->done+=n;return 1;
}
int menu_art_idle(void){
    while(menu_cursor<menu_count){
        MenuAsset *m=menu_assets+menu_cursor;
        if(m->done<m->bytes)return menu_fill(m,small(m->bytes-m->done,32768));
        menu_cursor++;
    }
    return 0;
}
int settings_idle(void){
    if(!settings_open && (!mission_plain || !menu_count))return 0;
    while(tab_cursor<4){
        MenuAsset *m=tabs+tab_cursor;
        if(m->done<m->bytes)return menu_fill(m,small(m->bytes-m->done,32768));
        tab_cursor++;
    }
    return settings_font_idle();
}
const uint8_t *menu_data(U id,U n){
    for(U i=0;i<menu_count;i++){
        MenuAsset *m=menu_assets+i;
        if(m->id!=id || m->bytes!=n || !n)continue;
        if(m->done<n && !menu_fill(m,n-m->done))return NULL;
        return m->data;
    }
    return NULL;
}

/* A single speculative transfer per quiet world tick. Foreground misses
   can populate individual frames before the sequential pass reaches them. */
void world_prefetch(void){
    if(!map_images)return;
    if(pending_count){
        for(U k=0;k<enemy_count;k++){
            U i=predict_cursor++%enemy_count;
            U n=prediction[i];prediction[i]=0;
            Pending *j=pending+i;
            if(!n || !j->id || (j->loaded[n>>3]&(1u<<(n&7))))continue;
            const Atlas *a=atlas(j->id);
            U pos=a->offsets[n],end=a->offsets[n+1];
            if(pos<a->offsets[0] || end>a->offsets[a->count] || end-a->offsets[0]<=j->done || end<=pos || end-pos>8192)continue;
            if(read_at(pos,enemy_data[i]+(pos-a->offsets[0]),end-pos))j->loaded[n>>3]|=1u<<(n&7);
            return;
        }
    }
    for(U i=0;pending_count && i<enemy_count;i++){
        Pending *j=pending+i;
        const Atlas *a=atlas(j->id);
        U bytes=atlas_bytes(a);
        if(j->done>=bytes)continue;
        U n=small(bytes-j->done,8192);
        if(!read_at(a->offsets[0]+j->done,enemy_data[i]+j->done,n)){
            j->id=0;pending_count--;return;
        }
        j->done+=n;
        if(j->done==bytes){
            *map_atlas_slot(j->id)=(MapAtlas){j->id,enemy_data[i]};
            pending_count--;
        }
        return;
    }
    /* The equipped skill's descriptor stores the sprite atlas at +8. */
    U slot=g_actors_selected_weapon;
    if(slot<20 && slot<g_actors_record_field_82){
        const uint16_t *skill=&g_actors_record_field_204+slot*36;
        U id=skill[34];
        if(id && id<RECORDS && skill_desc!=id){
            skill_desc=id;skill_id=skill_done=0;
            Record *r=directory+id;
            uint16_t desc[5];
            if(r->kind!=1 && r->kind!=9 && r->size>=sizeof desc &&
               read_at(r->offset,desc,sizeof desc) && atlas(desc[4]))skill_id=desc[4];
            return;
        }
    }
    if(skill_id){
        const Atlas *a=atlas(skill_id);
        U bytes=small(atlas_bytes(a),sizeof skill_buf);
        if(skill_done<bytes){
            U n=small(bytes-skill_done,8192);
            if(read_at(a->offsets[0]+skill_done,skill_buf+skill_done,n))skill_done+=n;
            else skill_id=0;
            return;
        }
    }
}
void ui_prefetch(void){
    if(!map_images)return;
    if(pending_count)return;
    for(U i=0;i<5;i++)if(ui[i].done<ui[i].bytes){
        menu_fill(ui+i,small(8192,ui[i].bytes-ui[i].done));return;
    }
}

static const uint8_t *frame_data(U id,const Atlas *a,U n)
{
    if (n>=a->count) return NULL;
    U key=a->offsets[n],end=a->offsets[n+1],size=end-key;
    if(end<=key || key<a->offsets[0] || end>a->offsets[a->count] ||
       size<4u*(1+rows_hd(a->height))) return NULL;
    const uint8_t *resident=map_images?map_atlas_slot(id)->data:NULL;
    U sheet_id=shared_shadow && id==3222?3218:id;
    if(!resident && sheet_id!=id && map_images)resident=map_atlas_slot(sheet_id)->data;
    if(!resident && id==skill_id && end-a->offsets[0]<=skill_done)resident=skill_buf;
    if(!resident && id<=64 && !menu_count){
        for(U i=0;i<5;i++){
            MenuAsset *m=ui+i;
            if(m->id==id && m->bytes && (m->done==m->bytes || menu_fill(m,m->bytes-m->done))){
                resident=m->data;break;
            }
        }
    }
    if(!resident && pending_count && n<256){
        for(U i=0;i<enemy_count;i++){
            Pending *j=pending+i;
            if(j->id!=sheet_id)continue;
            if(a->count==64 && (n&7)<7)prediction[i]=n+1;
            uint8_t mask=1u<<(n&7);
            if(end-a->offsets[0]>j->done && !(j->loaded[n>>3]&mask)){
                if(!read_at(key,enemy_data[i]+(key-a->offsets[0]),size))return NULL;
                j->loaded[n>>3]|=mask;
            }
            resident=enemy_data[i];break;
        }
    }
    if(id>=3200 && id<3700){
        if(resident)enemy_hits++;else enemy_misses++;
    }
    if(!resident && (settings_open || menu_count)){
        for(U t=0;t<4;t++){
            MenuAsset *m=tabs+t;
            if(m->id!=id || !m->bytes || m->bytes!=atlas_bytes(a))continue;
            U need=end-a->offsets[0];
            if(need<=m->bytes && (m->done>=need || menu_fill(m,need-m->done)))resident=m->data;
            break;
        }
    }
    if(!resident && menu_count)resident=menu_data(id,atlas_bytes(a));
    if(!resident && !menu_count)resident=animation_sheet(id,a);
    if(resident) {
        U start=a->offsets[0];
        if(key<start || end>a->offsets[a->count] || ((key-start)&1)) return NULL;
        const uint8_t *data=resident+(key-start);
        const RowStart *rows=(const RowStart *)data;
        return rows[0].offset==4u*(rows_hd(a->height)+1) && rows[rows_hd(a->height)].offset==size?data:NULL;
    }
    if(size>CACHE_BYTES) return NULL;
    unsigned bucket=tile_bucket(key);
    for (unsigned id=buckets[bucket];id;) {
        const Tile *tile=&tiles[id-1];
        if(tile->key==key) return cache+tile->start%CACHE_BYTES;
        id=tile->next;
    }
    /* A monotonic unsigned offset accounts for the unused gap at wrap. */
    /* A 2.5 MiB ring does not divide 2^32. Rebase before counter wrap. */
    if(write_at>=1024u*CACHE_BYTES) {
        const U offset=1022u*CACHE_BYTES;
        for(U i=tail;i!=head;i++) tiles[i%CACHED].start-=offset;
        write_at-=offset;
    }
    U left=CACHE_BYTES-write_at%CACHE_BYTES;
    if(size>left) write_at+=left;
    while(head!=tail) {
        Tile old=tiles[tail%CACHED];
        if (head-tail<CACHED && write_at-old.start<=CACHE_BYTES-size)
            break;
        evict_tile();
    }
    uint8_t *out=cache+write_at%CACHE_BYTES;
    if(!read_at(key,out,size)) return NULL;
    const U *rows=(const U *)out;
    if(rows[0]!=4u*(rows_hd(a->height)+1) || rows[rows_hd(a->height)]!=size) return NULL;
    unsigned slot=head++%CACHED;
    tiles[slot]=(Tile){key,write_at,buckets[bucket]};
    buckets[bucket]=slot+1;
    write_at+=(size+3)&~3u;
    return out;
}

void warm_world(void){
    if(menu_count || !map_images)return;
    U id=g_actors_sprite_id;
    if(id && id<RECORDS && directory[id].kind==4 && directory[id].size>=12){
        uint16_t desc[6];
        if(read_at(directory[id].offset,desc,sizeof desc)){
            for(U j=4;j<=5;j++){
                if(j==5 && !g_ui_settings_state_previous)break;
                const Atlas *a=atlas(desc[j]);
                if(a)animation_sheet(desc[j],a);
            }
        }
    }
    const U ids[]={21,11};
    for(U i=0;i<2;i++){
        const Atlas *a=atlas(ids[i]);
        if(a && a->count==1)frame_data(ids[i],a,0);
    }
}

/* Avoid a divide in the inner loop of every translucent sprite. */
static uint8_t alpha32[33][256];
void init_alpha(void){
    for(U a=0;a<=32;a++)
        for(U b=0;b<256;b++)alpha32[a][b]=(a*b+127)/255;
}
static inline Pixel blend(U dst,U src,U alpha)
{
    /* 5+6+5-bit lanes in parallel, rounded to 32 levels of opacity. */
    const U mask=0x07e0f81f;
    dst=(dst|dst<<16)&mask;
    src=(src|src<<16)&mask;
    U c=(dst+(((src-dst)*alpha)>>5))&mask;
    return (Pixel)(c|(c>>16));
}

static void paint_tile(Pixel *p,U id,const Atlas *a,unsigned tile,int x,int y,
                       int l,int t,int r,int b,U opacity)
{
    const uint8_t *base=frame_data(id,a,tile);
    if (!base) return;
    const RowStart *row=(const RowStart *)base;
    U length=a->offsets[tile+1]-a->offsets[tile];
    const uint8_t *levels=alpha32[opacity];
    int dx=X(x+l),dy=Y(y+t);
    int width=X(x+r)-dx,height=Y(y+b)-dy;
    l=small(X(l),(a->width*5+2)/3-width);
    t=small(Y(t),(int)rows_hd(a->height)-height);
    x=dx-l;y=dy-t;r=l+width;b=t+height;
    for (int j=t;j<b;j++) {
        U begin=row[j].offset,end_row=row[j+1].offset;
        if(begin>=end_row || end_row>length || ((begin|end_row)&1)) continue;
        const Pixel *s=(const Pixel *)(base+begin), *end=(const Pixel *)(base+end_row);
        while(s+2<=end) {
            int start=*s++, tag=*s++, pitch=1+(tag>>15), n=tag&32767;
            if (start>=r || n*pitch>end-s) break;
            int first=large(start,l), count=small(start+n,r)-first;
            if (count>0) {
                Pixel *d=p+(y+j)*PW+(x+first);
                const Pixel *source=s+(first-start)*pitch;
                if(pitch==1 && opacity==32) copy_pixels(d,source,count);
                else if(pitch==1 && opacity==16){
                    for(int i=0;i<count;i++){
                        U v=d[i],w=source[i];
                        d[i]=(v&w)+(((v^w)&0xf7de)>>1);
                    }
                } else if(pitch==1) {
                    for(int i=0;i<count;i++) d[i]=blend(d[i],source[i],opacity);
                } else {
                    for(int i=0;i<count;i++)
                        d[i]=blend(d[i],source[2*i],levels[source[2*i+1]&255]);
                }
            }
            s+=n*pitch;
        }
    }
}

int mission_hit(U handle,U frame,int w,int h,int x,int y)
{
    const Atlas *a=atlas(handle);
    if(!a || a->width!=w || a->height!=h || frame>=a->count) return -1;
    const uint8_t *base=frame_data(handle,a,frame);
    if(!base) return -1;
    const RowStart *row=(const RowStart *)base;
    if(x<0 || y<0 || x>=w || y>=h)return 0;
    x=X(x);y=Y(y);h=rows_hd(h);
    for(int j=large(0,y-1);j<small(h,y+2);++j) {
        U begin=row[j].offset,end_row=row[j+1].offset;
        if(begin>=end_row || end_row>row[h].offset || ((begin|end_row)&1)) continue;
        const Pixel *s=(const Pixel *)(base+begin), *end=(const Pixel *)(base+end_row);
        while(s+2<=end) {
            int start=*s++, tag=*s++, pitch=1+(tag>>15), n=tag&32767;
            if(n*pitch>end-s) return -1;
            for(int px=large(x-1,start);px<small(x+2,start+n);px++)
                if(pitch==1 || s[(px-start)*2+1]>=32) return 1;
            s+=n*pitch;
        }
    }
    return 0;
}

static const Atlas *image_info(U id)
{
    const Atlas *a=atlas(id);
    if(a){
        (&g_image_is_decoded)[id]=1;
        *(U *)(&g_decoded_images+id*12)=id;
    }
    return a;
}

U image_draw_blended(U id,short x,short y,short w,short h,short sx,short sy,U c,U flags,U opacity)
{
    (void)flags;
    if (c>=CANVASES || !surfaces[c].p || x>=WIDTH || y>=HEIGHT || x+w<=0 || y+h<=0 || !opacity) return 0;
    id&=0xffff;
    const Atlas *a=image_info(id);
    if(!a) return 0;
    int ox=x-sx,oy=y-sy;
    int l=large(0,large(sx,-ox)),t=large(0,large(sy,-oy));
    int r=small(a->sw,small(sx+w,WIDTH-ox)),b=small(a->sh,small(sy+h,HEIGHT-oy));
    if(l>=r || t>=b) return 0;
    int tw=a->width, th=a->height, columns=a->sw/tw;
    opacity=opacity>=100?32:(opacity*32+50)/100;
    for(int j=t/th;j*th<b;j++) for(int i=l/tw;i*tw<r;i++) {
        int u=i*tw,v=j*th;
        paint_tile(surfaces[c].p,id,a,j*columns+i,ox+u,oy+v,
                   large(0,l-u),large(0,t-v),small(tw,r-u),small(th,b-v),opacity);
    }
    if(!c) dirty=1;
    return 1;
}
U image_draw(U id,short x,short y,short w,short h,short sx,short sy,U c,U flags)
{
    return image_draw_blended(id,x,y,w,h,sx,sy,c,flags,100);
}
U image_frame_draw_blended(U id,uint16_t w,uint16_t h,U frame,short x,short y,U c,U flags,U opacity)
{
    if(c>=CANVASES || !surfaces[c].p || !opacity || x>=WIDTH || y>=HEIGHT || x+w<=0 || y+h<=0)return 0;
    const Atlas *a=atlas(id&0xffff);
    if(!a || !w || !h || w>a->sw) return 0;
    if(w==a->width && h==a->height && (frame&0xffff)<a->count){
        id&=0xffff;
        (&g_image_is_decoded)[id]=1;
        *(U *)(&g_decoded_images+id*12)=id;
        paint_tile(surfaces[c].p,id,a,frame&0xffff,x,y,large(0,-x),large(0,-y),
                   small(w,WIDTH-x),small(h,HEIGHT-y),opacity>=100?32:(opacity*32+50)/100);
        if(!c)dirty=1;
        return 1;
    }
    int cols=a->sw/w;
    frame&=0xffff;
    if(frame>=(U)cols*(a->sh/h)) return 0;
    return image_draw_blended(id,x,y,w,h,(frame%cols)*w,(frame/cols)*h,c,flags,opacity);
}
U image_frame_draw(U id,uint16_t w,uint16_t h,U frame,short x,short y,U c,U flags)
{
    return image_frame_draw_blended(id,w,h,frame,x,y,c,flags,100);
}
U image_count_grid_frames(U id,U w,U h,U flags)
{
    (void)flags;
    const Atlas *a=image_info(id&0xffff);
    w&=0xffff; h&=0xffff;
    return a && w && h?(a->sw/w)*(a->sh/h):0;
}
U image_release_decoded_frames(void)
{
    memset(&g_image_is_decoded,0,15001);
    return 0;
}
