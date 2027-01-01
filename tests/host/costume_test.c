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
    assert(calls==2 && t[15]==(uint32_t)(uintptr_t)rx_chain[0]);
    assert(t[39]==(uint32_t)(uintptr_t)rx_chain[1]);
    assert(!memcmp((uint8_t *)h+h[4]+32768,rx.pixels,sizeof rx.pixels));
    for (unsigned i=0;i<2;i++) {
        f=fopen(i ? "second.mesh" : "first.mesh","wbx");
        assert(f && fwrite(rx_chain[i],1,sizeof rx_chain[i],f)==sizeof rx_chain[i]);
        assert(!fclose(f));
    }
    puts("Field model and both head chains passed");
}
