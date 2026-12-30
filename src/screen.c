#include "port.h"

Surface surfaces[CANVASES];
static Pixel permanent[2][PIXELS] __attribute__((section(".pool"),aligned(32)));
int dirty;
typedef struct __attribute__((packed, may_alias)) { U word; } UnalignedWord;

static Pixel color(U bgr)
{
    return ((bgr&248)<<8) | ((bgr>>5)&0x7e0) | ((bgr>>19)&31);
}

void copy_pixels(Pixel *dst,const Pixel *src,int count)
{
    if (dst==src || count<=0) return;
    if((U)dst&2) { *dst++=*src++; --count; }
    if(!((U)src&2)) {
        U *d=(U *)dst;
        const U *s=(const U *)src;
        while(count>=16) {
            U a=s[0],b=s[1],c=s[2],e=s[3],f=s[4],g=s[5],h=s[6],i=s[7];
            d[0]=a;d[1]=b;d[2]=c;d[3]=e;d[4]=f;d[5]=g;d[6]=h;d[7]=i;
            count-=16; d+=8; s+=8;
        }
        dst=(Pixel *)d;
        src=(const Pixel *)s;
    } else {
        /* A one-pixel camera shift misaligns the source. GCC uses MIPS
           unaligned word loads while the destination stays aligned. */
        U *d=(U *)dst;
        const UnalignedWord *s=(const UnalignedWord *)src;
        while(count>=8) {
            U a=s[0].word,b=s[1].word,c=s[2].word,e=s[3].word;
            d[0]=a;d[1]=b;d[2]=c;d[3]=e;
            count-=8;d+=4;s+=4;
        }
        dst=(Pixel *)d;
        src=(const Pixel *)s;
    }
    while(count-->0) *dst++=*src++;
}

void fill(Pixel *p,int x,int y,int w,int h,Pixel c)
{
    int right=small(x+w,WIDTH),bottom=small(y+h,HEIGHT);
    x=large(x,0);
    if(right<=x) return;
    if(bottom<=0 || bottom<=y)return;
    x=X(x);right=X(right);bottom=Y(bottom);
    for(int row=Y(large(0,y));row<bottom;row++) {
        Pixel *d=p+row*PW+x;
        int n=right-x;
        if((U)d&2) { *d++=c; n--; }
        U pair=c|((U)c<<16);
        for(;n>=2;n-=2,d+=2) *(U *)d=pair;
        if(n) *d=c;
    }
}

static void region(Pixel *dst,Pixel *src,int dx,int dy,int w,int h,int sx,int sy)
{
    int l=large(0,large(-dx,-sx)), t=large(0,large(-dy,-sy));
    w=small(w,WIDTH-large(sx,dx))-l;
    h=small(h,HEIGHT-large(sy,dy))-t;
    if(w<=0||h<=0) return;
    dx+=l;sx+=l;dy+=t;sy+=t;
    w=small(X(dx+w)-X(dx),PW-X(sx));h=small(Y(dy+h)-Y(dy),PH-Y(sy));
    dx=X(dx);sx=X(sx);dy=Y(dy);sy=Y(sy);l=t=0;
    int step=1;
    if(dst==src && dy>sy) {t+=h-1; step=-1;}
    for(int i=t;h--;i+=step) {
        Pixel *d=dst+(dy+i)*PW+(dx+l),*s=src+(sy+i)*PW+(sx+l);
        if (dst==src && dy==sy && dx>sx) {
            for(int j=w-1;j>=0;--j) d[j]=s[j];
        } else copy_pixels(d,s,w);
    }
}

/* Two-bit antialiased coverage baked from Noto Sans CJK SC. */
typedef struct {U key; uint8_t data[400];} Glyph;
static U last_used[512],glyph_clock;
static Glyph glyphs[512] __attribute__((section(".pool")));
void dialogue_fonts_load(void){}
static const uint8_t *glyph(unsigned code,int h){
    U key=code|((U)h<<16);
    unsigned bucket=(key*2654435761u)>>23;
    Glyph *g=glyphs+bucket;
    glyph_clock++;
    for(U k=0;k<8;k++){
        Glyph *probe=glyphs+((bucket+k)&511);
        if(probe->key==key){last_used[probe-glyphs]=glyph_clock;return probe->data;}
        if(glyph_clock-last_used[probe-glyphs]>glyph_clock-last_used[g-glyphs])g=probe;
        if(!probe->key){g=probe;break;}
    }
    unsigned ix=code;
    if(code>127){
        unsigned l=code>>8,r=code&255;
        if(l<129 || l>254 || r<64 || r>254 || r==127)return NULL;
        ix=128+(l-129)*190+r-64-(r>127);
    }
    U size=(h*h+3)/4;
    if(read_at(fonts[h==20?0:h==27?1:2]+size*ix,g->data,size)){
        last_used[g-glyphs]=glyph_clock;g->key=key;return g->data;
    }
    g->key=0;return NULL;
}
static U warm_key;
int settings_font_idle(void){
    static const unsigned char labels[]="主页左键右搜索魔法攻击：普通";
    if(warm_key+1<sizeof(labels)-1){
        glyph(labels[warm_key]*256+labels[warm_key+1],20);
        warm_key+=2;
        return 1;
    }
    U letter=warm_key-(sizeof(labels)-1);
    if(letter>=26)return 0;
    glyph('A'+letter,20);warm_key++;
    return 1;
}
static U warm_char;
void menu_font_reset(void){warm_key=warm_char=0;}
int menu_font_idle(void){
    static const unsigned char name[]="EEBBK GTeam";
    static const unsigned char tab[]="机身按键";
    if(warm_char<sizeof(name)-1){glyph(name[warm_char++],27);return 1;}
    U pos=(warm_char-(sizeof(name)-1))*2;
    if(pos+1>=sizeof(tab)-1)return 0;
    glyph(tab[pos]*256+tab[pos+1],20);warm_char++;return 1;
}
void cache_label(const char *s){
    const uint8_t *q=(const uint8_t *)s;
    while(*q){
        U code=*q++;
        if(code>=128 && *q)code=code*256+*q++;
        (void)glyph(code,20);
    }
}
void text(Pixel *p,int x,int y,int h,Pixel fg,int bg,const char *s){
    const uint8_t *q=(const uint8_t *)s;
    int size=h==12?20:h==16?27:40;
    int top=y<0?-Y(-y):Y(y);
    while(q && *q && x<WIDTH){
        unsigned code=*q++;
        if(code>=128 && *q)code=code*256+*q++;
        int advance=code>127?h:h/2, width=code>127?size:size/2;
        int left=x<0?-X(-x):X(x);
        const uint8_t *bits=glyph(code,size);
        if(bits)for(int j=large(0,-top);j<size && top+j<PH;j++){
            for(int i=large(0,-left);i<width && left+i<PW;i++){
                int bit=j*size+i;
                U a=(bits[bit/4]>>(2*(bit%4)))&3;
                Pixel *d=p+(top+j)*PW+left+i;
                if(!a && bg<0)continue;
                if(a==3){*d=fg;continue;}
                U old=bg<0?*d:(U)bg;
                U mask=0x07e0f81f,from=(old|(old<<16))&mask,to=(fg|((U)fg<<16))&mask;
                U v=(from+(((to-from)*(a*11))>>5))&mask;
                *d=(Pixel)(v|(v>>16));
            }
        }
        x+=advance;
    }
}

void screen_init(void)
{
    init_alpha();
    surfaces[0]=(Surface){permanent[0],0xffff,0,12};
    dirty=1;
}

void screen_close(void)
{
    for(int i=2;i<CANVASES;i++) {
        game_free(surfaces[i].p);
        surfaces[i].p=NULL;
    }
}

void screen_present(void)
{
    if(!dirty) return;
    dirty=0;
    present_pixels(surfaces[0].p);
}

static void line(Pixel *p,int x,int y,int x2,int y2,Pixel c)
{
    int dx=abs(x2-x),dy=-abs(y2-y),sx=x<x2?1:-1,sy=y<y2?1:-1,err=dx+dy;
    for(;;) {
        if((unsigned)x<WIDTH && (unsigned)y<HEIGHT) fill(p,x,y,1,1,c);
        if(x==x2 && y==y2) break;
        int e=2*err;
        if(e>=dy){err+=dy; x+=sx;}
        if(e<=dx){err+=dx; y+=sy;}
    }
}

U graphic_call(U op,const U *a)
{
    U id;
    switch(op) {
    case 0x898:
        for(int i=1;i<CANVASES;i++) if(!surfaces[i].p) {
            Pixel *pixels=i==1?permanent[1]:game_alloc(PIXELS*2);
            if(!pixels) return 0;
            surfaces[i]=(Surface){pixels,0xffff,0,12};
            fill(pixels,0,0,WIDTH,HEIGHT,0);
            return i;
        }
        return 0;
    case 0x89c:case 0x8a0:case 0x8bc: id=a[0];break;
    case 0x8a8:case 0x8dc:case 0x8e0: id=a[6];break;
    case 0x8e4: id=a[5];break;
    case 0x8c0: id=a[4];break;
    case 0x910:case 0x914: id=a[3];break;
    case 0x8f4: return 0;
    default: id=a[1]; break;
    }
    if(id>=CANVASES || !surfaces[id].p) return 0;
    Surface *s=surfaces+id;
    Pixel *p=s->p;
    if(!id) dirty=1;
    int x=(int16_t)a[0],y=(int16_t)a[1],r=(int16_t)a[2],b=(int16_t)a[3];
    switch(op) {
    case 0x89c:
        if(id>1) game_free(p);
        if(id) s->p=NULL;
        break;
    case 0x8a0:
        if(a[1]<CANVASES && surfaces[a[1]].p) copy_pixels(p,surfaces[a[1]].p,PIXELS);
        break;
    case 0x8a8:
        if(a[7]<CANVASES && surfaces[a[7]].p)
            region(p,surfaces[a[7]].p,x,y,r,b,(short)a[4],(short)a[5]);
        break;
    case 0x8bc: fill(p,0,0,WIDTH,HEIGHT,0xffff); break;
    case 0x8c0:
        for(int j=Y(large(0,y));j<Y(b+1) && j<PH;j++) for(int i=X(large(0,x));i<X(r+1) && i<PW;i++)
            p[j*PW+i]^=0xffff;
        break;
    case 0x8dc: line(p,x,y,r,b,color(a[4])); break;
    case 0x8e0:
        line(p,x,y,r,y,color(a[4])); line(p,x,b,r,b,color(a[4]));
        line(p,x,y,x,b,color(a[4])); line(p,r,y,r,b,color(a[4])); break;
    case 0x8e4: fill(p,small(x,r),small(y,b),abs(x-r)+1,abs(y-b)+1,color(a[4]));break;
    case 0x8fc: s->bg=color(a[0]); break;
    case 0x900: s->fg=color(a[0]); break;
    case 0x908: s->font=a[0]<3?12:a[0]<6?16:24;break;
    case 0x910: case 0x914:
        text(p,x,y,s->font,s->fg,(op==0x910 || a[4]==1)?-1:s->bg,(char *)a[2]);break;
    }
    return 1;
}
