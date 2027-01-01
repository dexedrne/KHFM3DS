#ifndef KH1_N3DS_RENDER_H
#define KH1_N3DS_RENDER_H
/* host/n3ds/render.c and main.c to each other, in plain C types (render.c has the game's headers, main.c libctru's) */
typedef struct {
    unsigned frames, shown;                            /* pictures drawn; with the 3D target in them */
    unsigned list_us, draw_us, wait_us, gpu_us;        /* since the last look: the call list, handing it over, waiting for the chip, the chip */
    unsigned insane; /* TEX0s that cannot be */
    unsigned loose_same; /* read again and found the same */
    unsigned uploads, loose, held, missing, lost, readbacks, take_us, stores, puts, ups, blits;      /* texels taken, pictures read from GS memory, bytes kept, not drawn, past the tables */
    unsigned madeway, v_hi, v_over, v_room, u_hi, u_over, u_room;               /* the frame's vertex and matrix memory: the most a picture took, requests refused */
} RenderStats;
extern RenderStats render_stats;
int kh1_n3ds_render_start(void);
void *kh1_n3ds_ring(unsigned int bytes); /* host/null/pipes.c: the vertices' memory, which the chip reads */
unsigned int kh1_n3ds_us(void);
unsigned kh1_n3ds_beats_not(void);      /* 3: they would be, but for KH1_N3DS_BEAT=0; else 0 */
bool kh1_n3ds_beats(void);              /* the pictures are held to the game's beat (main.c) */
void kh1_n3ds_shown(unsigned n);         /* the n-th picture was handed to the chip */
bool kh1_n3ds_keeps(void);               /* a picture is asked for */
void kh1_n3ds_keep(void);                /* before the next one: writes it to the card if shots.txt asks */
#endif
