/* Run in a private temporary directory with roxas.bin and the unrelocated
 * xa_ex_0010.mdls from the local disc. Output chains for tools/vu/rb_stream.py. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
int kh1_action=2;
#include "../../host/ovr/field_costume.h"

static int calls;
void kh1c_func_00162058(void *p) { assert(p); calls++; }
int main(void) {
    static uint32_t file[682432/4];
    FILE *f=fopen("xa_ex_0010.mdls","rb");
    assert(f && fread(file,1,sizeof file,f)==sizeof file && fgetc(f)==EOF);
    fclose(f);
    uint32_t *h=file+32, *t=h+16;
    kh1_action=1;
    func_00162058(h);
    assert(calls==1 && t[15]==0x1f0f0);
    kh1_action=2;
    func_00162058(h);
    assert(calls==2 && t[15]==(uint32_t)(uintptr_t)rx_head);
    assert(t[39]==(uint32_t)(uintptr_t)rx_other);
    assert(!memcmp((uint8_t *)h+h[4]+32768,rx.pixels,sizeof rx.pixels));
    assert(rx_head[5]==150 && rx_other[5]==(rx_blade.count ? 205 : 150));
    assert(t[37]==(rx_blade.count ? 6u : 2u) && t[37]==t[38]);
    if (rx_blade.count) assert(!memcmp((uint8_t *)h+h[4]+6*16384,rx_blade.pixels,16384));
    for (unsigned i=0;i<2;i++) {
        unsigned size=RX_WORDS(!rx_blade.count ? RX_COUNT : i ? rx_blade.count : 2*RX_COUNT);
        uint32_t *chain=i ? rx_other : rx_head;
        assert(chain[size-8]==0x8000 && chain[size-7]==0);
        f=fopen(i ? "second.mesh" : "first.mesh","wbx");
        assert(f && fwrite(chain,4,size,f)==size);
        assert(!fclose(f));
    }
    f=tmpfile();
    assert(f && fwrite(&rx,1,sizeof rx,f)==sizeof rx && fputc(1,f)==1);
    rewind(f);
    assert(!rx_read(f));
    fclose(f);
    puts("Field model and both chains passed");
}
