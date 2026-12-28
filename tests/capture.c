#include <assert.h>
#include <stdio.h>
#include "../resident/capture.h"

static uint8_t src[400*256*3];
static uint16_t scanout[400*240];
static uint16_t dst[512*256];

static unsigned indexOf(unsigned stride,unsigned x,unsigned y)
{
    unsigned index=(y/8)*stride*8+(x/8)*64;
    for(unsigned i=0;i<3;i++)
        index|=(((x>>i)&1)|(((y>>i)&1)<<1))<<(2*i);
    return index;
}
int main(void)
{
    assert(!captureFits(1024,0,400,1));
    assert(!captureFits(0x100000,0xfffffff0,320,1));
    assert(!captureFits(0x100000,0,400,5));
    assert(captureFits(0x50000,0x28000,320,2));
    assert(lcdColor((uint8_t[]){0,0,255},1)==0xf800);
    assert(lcdColor((uint8_t[]){0,255,0},0)==0x07e0);
    assert(lcdColor((uint8_t[]){0xff,0xff},3)==0xffff);
    assert(lcdColor((uint8_t[]){0xf0,0xff},4)==0xffff);
    for(unsigned w=320;w<=400;w+=80) {
        for(unsigned y=0;y<240;y++) for(unsigned x=0;x<w;x++) {
            unsigned v=x*433+y;
            unsigned i=indexOf(256,239-y,x)*2;
            src[i]=v;src[i+1]=v>>8;
        }
        rotateLCD(dst,scanout,src,w,2);
        for(unsigned y=0;y<240;y++) for(unsigned x=0;x<w;x++)
        {
            assert(dst[indexOf(512,x,y)]==(uint16_t)(x*433+y));
            assert(scanout[x*240+239-y]==dst[indexOf(512,x,y)]);
        }
    }
    puts("Capture bounds, colors and both LCD orientations passed");
}
