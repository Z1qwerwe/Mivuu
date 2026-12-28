#pragma once
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

// APT stores the LCD columns in 8x8 Morton tiles, with a 256 pixel stride.
// Rotate into ordinary upright 512x256 RGB565 textures. Ignore alpha on LCDs.
static inline unsigned captureBpp(unsigned fmt)
{
    return fmt < 2 ? 3 : fmt <= 4 ? 2 : 0;
}

static inline bool captureFits(unsigned bytes,unsigned offset,unsigned width,unsigned fmt)
{
    unsigned bpp=captureBpp(fmt);
    return bpp && (width==400 || width==320) && offset<=bytes &&
        width*256*bpp <= bytes-offset;
}

static inline uint16_t lcdColor(const uint8_t *p,unsigned fmt)
{
    if (fmt<2) return ((p[2]&248)<<8) | ((p[1]&252)<<3) | (p[0]>>3);
    unsigned v=p[0]|(p[1]<<8);
    if (fmt==2) return v;
    if (fmt==3) return (v&0xffc0) | ((v&0x400)>>5) | ((v>>1)&31);
    unsigned r=v>>12,g=(v>>8)&15,b=(v>>4)&15;
    return (r<<12)|((r&8)<<8)|(g<<7)|((g>>2)<<5)|(b<<1)|(b>>3);
}

static inline void rotateLCD(uint16_t *dst,uint16_t *scanout,const uint8_t *src,unsigned width,unsigned fmt)
{
    unsigned bpp=captureBpp(fmt);
    // Burst-read each strip once. Per-component reads from VRAM are slow.
    uint8_t strip[8*256*3] __attribute__((aligned(32)));
    for (unsigned x=0;x<width;x+=8) {
        memcpy(strip,src+x*256*bpp,8*256*bpp);
        for (unsigned y=0;y<240;y+=8) {
            const uint8_t *in=strip+(232-y)*8*bpp;
            uint16_t *out=dst+y*512+x*8;
            for (unsigned i=0;i<64;i++) {
                unsigned j=((i&21)<<1)|(((i&42)>>1)^21);
                out[i]=lcdColor(in+j*bpp,fmt);
                if (scanout) {
                    // j is the original Morton address in the 8x8 LCD tile.
                    unsigned row=(j&1)|((j>>1)&2)|((j>>2)&4);
                    unsigned col=((j>>1)&1)|((j>>2)&2)|((j>>3)&4);
                    scanout[(x+col)*240+232-y+row]=out[i];
                }
            }
        }
    }
}
