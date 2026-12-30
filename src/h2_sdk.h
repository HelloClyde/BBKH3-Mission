#pragma once
#include "h3.h"
typedef H3File H2File;
typedef struct {uint32_t total,free,sectors,bytes;} H2DiskSpace;
typedef struct {
 H3File *(*open)(const char*,const char*);
 int (*close)(H3File*);
 size_t (*read)(void*,size_t,size_t,H3File*);
 size_t (*write)(const void*,size_t,size_t,H3File*);
 int (*seek)(H3File*,int,int),(*tell)(H3File*);
 int (*remove)(const char*),(*rename)(const char*,const char*);
 int (*get_disk_space)(unsigned,H2DiskSpace*);
} H2Files;
const H2Files *h2_files(void);
#define H2_DRIVE_B 3
#define H2_SEEK_SET H3_SEEK_SET
#define h2_file_read_exact h3_file_read_exact
#define h2_malloc h3_malloc
#define h2_free h3_free
static inline int h2_file_size(H3File *f){return h3_seek(f,0,H3_SEEK_END);}
typedef H3Pcm H2Pcm;
#define h2_pcm_open(rate,ch) h3_pcm_open_stereo()
#define h2_pcm_close h3_pcm_close
unsigned h2_pcm_write(H2Pcm *,const int16_t *,unsigned);
enum { H2_KEY_ESCAPE,H2_KEY_ENTER,H2_KEY_LEFT,H2_KEY_RIGHT,H2_POINTER_PRESSED=1 };
typedef struct {int x,y,buttons;} H2Pointer;
typedef struct {unsigned char down[4];} H2Keys;
void pump(void);
int h2_poll_keys(H2Keys *);
int h2_poll_pointer(H2Pointer *);
uint16_t *h2_framebuffer(void);
void h2_present_full(void);
