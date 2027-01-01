/* Optional, local RXH1 field costume. The file carries quantized vertices and
 * indexed pixels only. Build the DMA commands here, never load pointers or code. */
#include <stdio.h>

#ifdef KH1_N3DS
#define RX_PATH "sdmc:/3ds/kh1/roxas.bin"
#elif defined(KH1_VITA)
#define RX_PATH "ux0:data/kh1/roxas.bin"
#else
#define RX_PATH "roxas.bin"
#endif

enum { RX_COUNT=581, RX_BATCH=19, RX_PACKETS=(RX_COUNT+RX_BATCH-1)/RX_BATCH,
       RX_WORDS=4*(11*RX_COUNT+11*RX_PACKETS) };
typedef struct {
    uint8_t magic[4], pixels[16384], colors[1024];
    int16_t vertex[2][RX_COUNT][3][8];
} RxModel;
static uint32_t rx_chain[2][RX_WORDS] __attribute__((aligned(64)));
static RxModel rx;

static void rx_build(unsigned part) {
    uint32_t *p = rx_chain[part];
    unsigned i, j, k, n;
    for (i=0; i<RX_COUNT; i+=n) {
        n = RX_COUNT-i > RX_BATCH ? RX_BATCH : RX_COUNT-i;
        unsigned count = 8+11*n+1;
        int last = i+n == RX_COUNT;
        p[0] = (last ? 0x70000000 : 0x10000000) | (count+1);
        p[2] = 0x01000101;
        p[3] = 0x6c008000 | (count<<16);
        p += 4;
        p[1] = 150; /* the field head joint, slot 0 */
        p += 32;
        for (j=0; j<n; j++) {
            p[0]=1; p[1]=176; p[2]=3;
            p[4]=3; p[5]=0x303e4000; p[6]=0x412;
            p += 8;
            for (k=0; k<3; k++) {
                const int16_t *v=rx.vertex[part][i+j][k];
                float fields[12]={v[0]/16384.f,v[1]/16384.f,v[2]/16384.f,0,
                    v[3]/512.f,v[4]/512.f,v[5]/512.f,1,v[6]/8192.f,v[7]/8192.f,1,0};
                __builtin_memcpy(p,fields,sizeof fields);
                p += 12;
            }
        }
        p[0]=0x8000; p[1]=last ? 0 : 48; p[4]=0x17000000;
        p += 8;
    }
}

static int rx_load(void) {
    static int loaded;
    if (!loaded) {
        FILE *f=fopen(RX_PATH,"rb");
        loaded=-1;
        if (f) {
            if (fread(&rx,1,sizeof rx,f)==sizeof rx && fgetc(f)==EOF &&
                !ferror(f) && !__builtin_memcmp(rx.magic,"RXH1",4)) {
                rx_build(0);
                rx_build(1);
                loaded=1;
            }
            fclose(f);
        }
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
        t[3]==9 && t[11]==0x16c10 && t[15]==0x1f0f0 && t[39]==0x50b90 &&
        rx_load() && rx_fringe(t+0x16c10/4,t+0x1f0f0/4,0);
    if (swap) {
        uint8_t *data=model;
        rx_fringe(t+0x16c10/4,t+0x1f0f0/4,1);
        __builtin_memcpy(data+h[4]+2*16384,rx.pixels,16384);
        __builtin_memcpy(data+h[6]+2*1024,rx.colors,1024);
        t[37]=t[38]=2;
    }
    kh1c_func_00162058(model);
    if (swap) {
        t[15]=(uint32_t)(uintptr_t)rx_chain[0];
        t[39]=(uint32_t)(uintptr_t)rx_chain[1];
    }
}
