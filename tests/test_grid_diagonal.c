/* SPDX-License-Identifier: MIT
 * Linux host harness for the actual LCD drawing path. No camera I/O. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "z62.h"
#define Z62_USER_CONFIG_H
#define Z62_USER_CONFIG_OK 0x043a0080u
#define Z62_GRID_DIAGONAL 1
#define Z62_RAW12_VIDEO 1
#define Z62_WITH_OPENGATE 1
static unsigned mode,og_active;
static unsigned z62_opengate_mode(void) { return og_active; }
static unsigned z62_user_config_get(unsigned key,unsigned fallback)
{ (void)key; (void)fallback; return mode; }
static unsigned z62_user_config_set(unsigned key,unsigned value)
{ (void)key; mode=value; return Z62_USER_CONFIG_OK; }

static unsigned char screen[480][720];
static unsigned calls,presents,flushes,mock_time,busy;
static unsigned short mock_size[2]={720,480};
static void mock_GUIDE_TILE(const unsigned short *r,unsigned ink)
{
    assert(r[2] && r[3] && r[0]+r[2]<=720 && r[1]+r[3]<=480);
    assert(ink==0x2d7 || ink==0x2ed);
    for(unsigned y=r[1];y<r[1]+r[3];++y)
        memset(screen[y]+r[0],ink==0x2d7,r[2]);
    ++calls;
}
#define mock_GUIDE_PENDING() busy
#define mock_GUIDE_TICK() mock_time
#define mock_GUIDE_LCD_SIZE(i) mock_size
#define mock_GUIDE_PRESENT() (++presents)
#define mock_GUIDE_FLUSH(i) (++flushes)
#define CALL(name,...) mock_##name
#define WORD(a) (*(volatile unsigned *)(a))
#include "../z62_extensions/plugins/framing_guide.c"
#include "grid_geometry.h"
volatile z62_u32 selected_style;
z62_u32 grid_apply(z62_u32 style) { return !grid_style_valid(style); }

static void verify(unsigned top,unsigned height)
{
    unsigned pixels=0;
    for(unsigned y=0;y<480;++y) {
        int in=y>=top && y<top+height;
        unsigned count=0;
        for(unsigned x=0;x<720;++x) {
            assert(screen[y][x]==screen[y][719-x]);
            assert(screen[y][x]==screen[479-y][x]);
            count+=screen[y][x];
        }
        if(!in) { assert(!count); continue; }
        unsigned x=(2*(y-top)+1)*720/(2*height);
        if(!screen[y][x] || !screen[y][719-x] || count>8)
            fprintf(stderr,"top=%u h=%u x=%u y=%u count=%u calls=%u mode=%u style=%u\n",
                    top,height,x,y,count,calls,mode,selected_style);
        assert(screen[y][x] && screen[y][719-x] && count<=8);
        pixels+=count;
    }
    assert(pixels==(height ? 4u*720u : 0u));
    if(height) assert(screen[top][0] && screen[239][359] && screen[240][360]);
}
int main(void)
{
    void *base=(void *)0xc1800000ul;
    assert(mmap(base,0x1000000,PROT_READ|PROT_WRITE,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==base);
    WORD(GUIDE_APP_ROOTS)=GUIDE_LIVE_APP;
    WORD(GUIDE_DISPLAY_OUTPUTS)=WORD(GUIDE_DISPLAY_ACTIVE)=1;
    assert(grid_style_valid(5) && !grid_style_valid(6));
    assert(grid_style_valid(4)==Z62_GRID_2X2);
    assert(z62_grid_style_order[Z62_GRID_MENU_ROWS-2]==5 || z62_grid_style_order[2]==5);
    unsigned short a[24]={0},b[24];
    a[12]=720; a[19]=480; a[13]=a[18]=2;
    memcpy(b,a,sizeof(b));
    assert(grid_transform(a,1) && grid_transform(b,5) && !memcmp(a,b,sizeof(a)));
    assert(grid_transform(b,5) && !memcmp(a,b,sizeof(a)));
    selected_style=1; mock_time=500; framing_guide_update(); assert(!calls);
    selected_style=5; framing_guide_update(); verify(0,480);
    assert(calls==480 && presents==1);
    mock_time+=20; framing_guide_update(); assert(presents==1);
    WORD(GUIDE_SHOOTING_MODE)=1; framing_guide_update(); verify(38,404);
    og_active=1; framing_guide_update(); verify(0,480);
    mode=3; framing_guide_update(); assert(screen[120][350]);
    selected_style=1; framing_guide_update(); assert(screen[120][350] && !screen[0][0]);
    mode=0; framing_guide_update(); verify(0,0);
    selected_style=5; busy=1; framing_guide_update(); verify(0,0);
    busy=0; framing_guide_update(); verify(0,480);
    WORD(GUIDE_MENU_REQUEST)=1; framing_guide_update(); verify(0,0);
    WORD(GUIDE_MENU_REQUEST)=0; framing_guide_update(); verify(0,480);
    selected_style=0; framing_guide_update(); verify(0,0);
    assert(presents==flushes);
    puts("4x4 + X geometry, clipping, switching and cleanup passed");
}
