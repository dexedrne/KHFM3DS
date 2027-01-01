/* Optional, local RXH1 or RXH2 field costume. The file carries quantized vertices and
 * indexed pixels only. Build the DMA commands here, never load pointers or code. */
#include <stdio.h>

#ifdef KH1_N3DS
#define RX_PATH "sdmc:/3ds/kh1/roxas.bin"
#elif defined(KH1_VITA)
#define RX_PATH "ux0:data/kh1/roxas.bin"
#else
#define RX_PATH "roxas.bin"
#endif

enum { RX_COUNT=581, RX_BATCH=19, RX_BLADE=478 };
#define RX_WORDS(n) (44*((n)+((n)+RX_BATCH-1)/RX_BATCH))
typedef int16_t RxTriangle[3][8];
typedef struct {
    uint8_t magic[4], pixels[16384], colors[1024];
    RxTriangle vertex[2*RX_COUNT];
} RxModel;
static uint32_t rx_head[RX_WORDS(2*RX_COUNT)] __attribute__((aligned(64)));
static uint32_t rx_other[RX_WORDS(RX_COUNT)] __attribute__((aligned(64)));
static RxModel rx;
static struct {
    uint32_t count;
    uint8_t pixels[16384], colors[1024];
    RxTriangle vertex[RX_BLADE];
} rx_blade;

static void rx_build(uint32_t *p, const RxTriangle *tri, unsigned total, unsigned bone, float scale) {
    unsigned i, j, k, n;
    for (i=0; i<total; i+=n) {
        n = total-i > RX_BATCH ? RX_BATCH : total-i;
        unsigned count = 8+11*n+1;
        int last = i+n == total;
        p[0] = (last ? 0x70000000 : 0x10000000) | (count+1);
        p[2] = 0x01000101;
        p[3] = 0x6c008000 | (count<<16);
        p += 4;
        p[1] = bone;
        p += 32;
        for (j=0; j<n; j++) {
            p[0]=1; p[1]=176; p[2]=3;
            p[4]=3; p[5]=0x303e4000; p[6]=0x412;
            p += 8;
            for (k=0; k<3; k++) {
                const int16_t *v=tri[i+j][k];
                float fields[12]={v[0]/16384.f,v[1]/16384.f,v[2]/16384.f,0,
                    v[3]*scale,v[4]*scale,v[5]*scale,1,v[6]/8192.f,v[7]/8192.f,1,0};
                __builtin_memcpy(p,fields,sizeof fields);
                p += 12;
            }
        }
        p[0]=0x8000; p[1]=last ? 0 : 48; p[4]=0x17000000;
        p += 8;
    }
}

static int rx_read(FILE *f) {
    if (fread(&rx,1,sizeof rx,f)!=sizeof rx) return 0;
    rx_blade.count=0;
    if (!__builtin_memcmp(rx.magic,"RXH2",4)) {
        if (fread(&rx_blade,1,sizeof rx_blade - sizeof rx_blade.vertex,f)!=
            sizeof rx_blade - sizeof rx_blade.vertex) return 0;
        if (rx_blade.count!=460 && rx_blade.count!=RX_BLADE) return 0;
        if (fread(rx_blade.vertex,sizeof(RxTriangle),rx_blade.count,f)!=rx_blade.count) return 0;
    } else if (__builtin_memcmp(rx.magic,"RXH1",4)) return 0;
    if (fgetc(f)!=EOF || ferror(f)) return 0;
    if (rx_blade.count) {
        rx_build(rx_head,rx.vertex,2*RX_COUNT,150,1.f/512);
        rx_build(rx_other,rx_blade.vertex,rx_blade.count,205,1.f/128);
    } else {
        rx_build(rx_head,rx.vertex,RX_COUNT,150,1.f/512);
        rx_build(rx_other,rx.vertex+RX_COUNT,RX_COUNT,150,1.f/512);
    }
    return 1;
}

static int rx_load(void) {
    static int loaded;
    if (!loaded) {
        FILE *f=fopen(RX_PATH,"rb");
        loaded=(f && rx_read(f)) ? 1 : -1;
        if (f) fclose(f);
    }
    return loaded==1;
}

/* The boot texture is shared with a fringe. Degenerate only the old hair
 * strips. Validate both the layout and each slot before changing the model. */
static int rx_fringe(uint32_t *p, uint32_t *end, int apply) {
    unsigned bones[3]={0}, removed=0;
    while (end-p >= 12) {
        unsigned size=p[0]&65535;
        if (size<3 || (unsigned)(end-p)<4*(size+1)) return 0;
        uint32_t *next=p+4*(size+1);
        p+=4;
        while (next-p>=8) {
            if (*p==0x8000) break;
            if (*p==0) {
                if (next-p<32 || p[2]>2) return 0;
                bones[p[2]]=p[1];
                p+=32;
            } else {
                if (*p!=1 || p[2]>80 || p[1]!=32+48*p[2] || (unsigned)(next-p)<p[1]/4) return 0;
                unsigned i;
                for (i=0;i<p[2];i++) {
                    uint32_t *v=p+8+i*12;
                    if (v[3]>2) return 0;
                    if (bones[v[3]]>50) {
                        if (apply) v[4]=v[5]=v[6]=0;
                        removed++;
                    }
                }
                p+=p[1]/4;
            }
        }
        p=next;
    }
    return p==end && removed==175;
}

void kh1c_func_00162058(void *);
void func_00162058(void *model) {
    uint32_t *h=model, *t=h+16;
    int swap=kh1_action==2 && h[0]==0x4a424f4d && h[1]==0x83ef8 &&
        h[4]==0x66300 && h[6]==0x82300 && h[8]==64 && t[0]==293 &&
        t[3]==9 && t[11]==0x16c10 && t[15]==0x1f0f0 && t[37]==6 && t[38]==6 && t[39]==0x50b90 &&
        rx_load() && rx_fringe(t+0x16c10/4,t+0x1f0f0/4,0);
    if (swap) {
        uint8_t *data=model;
        rx_fringe(t+0x16c10/4,t+0x1f0f0/4,1);
        __builtin_memcpy(data+h[4]+2*16384,rx.pixels,16384);
        __builtin_memcpy(data+h[6]+2*1024,rx.colors,1024);
        if (rx_blade.count) {
            __builtin_memcpy(data+h[4]+6*16384,rx_blade.pixels,16384);
            __builtin_memcpy(data+h[6]+6*1024,rx_blade.colors,1024);
        } else t[37]=t[38]=2;
    }
    kh1c_func_00162058(model);
    if (swap) {
        t[15]=(uint32_t)(uintptr_t)rx_head;
        t[39]=(uint32_t)(uintptr_t)rx_other;
    }
}
