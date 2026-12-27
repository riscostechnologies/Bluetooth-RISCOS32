# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
"""Exercise the production AR3011 native transport with a fake USB stack."""
from pathlib import Path
import sys

base, target = map(Path, sys.argv[1:])
source = (base / 'port/c/native_usb').read_text()
def part(start, end):
    return source[source.index(start):source.index(end, source.index(start))]
code = (part('static int bulk_output_kind(', 'static int service_connected(') +
        part('static btv_native_usb_ticket *find_ticket(', 'static int find_alternate(') +
        part('static int find_alternate(', '/* After a bounded close,') +
        part('/* Startup fallback excludes', 'int btv_native_usb_submit(') +
        part('int btv_native_usb_submit(', 'static int poll_input(') +
        part('static int poll_output(', 'int btv_native_usb_cancel(') +
        source[source.index('int btv_native_usb_cancel('):])

pre = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_usb.h"
#include "usb_stream_path.h"
#define STREAM_BUFFER_BYTES 4096u
#define EVENT_BUFFER_BYTES 16384u
#define CLOSE_CONTROL_CS 100u
#define CLOSE_DISCONNECT_CS 300u
#define CLOSE_START 0u
#define CLOSE_CONTROL 1u
#define CLOSE_EVENT 2u
#define CLOSE_STREAMS 3u
#define USB_STATUS_PENDING 0u
#define USB_STATUS_COMPLETE 1u
#define USB_STATUS_NAK 2u
#define USB_STATUS_STALL 3u
#define USB_STATUS_RETRY 4u
#define USB_STATUS_TIMEOUT 5u
#define USB_STATUS_INACTIVE 6u
#define USB_STALLED_ERROR 0x819031u
#define ATH3K_CONTROL_KIND 9u
struct node { struct node *next; uint8_t record[128]; };
static struct node nodes[3];
static int node_count, opened, closed, freed_records, fail_release, fail_record, firmware_frees, bad_image;
static int fail_output, submit_failure;
static const char *busy_device, *no_async_device;
static uint32_t clock_cs, streamed, header_submissions, output_blocks;
static volatile uint8_t control_status;
static uint8_t *expected;
static int service_connected(uint8_t **out) {
    int i; for(i=0;i<node_count;++i) nodes[i].next=i+1<node_count?&nodes[i+1]:NULL;
    *out=node_count?(uint8_t *)&nodes[0]:NULL; return 1;
}
static int free_service_record(void *p) { (void)p; return ++freed_records != fail_record; }
int btv_native_usb_reap(btv_native_usb *t) { return !t->quarantined; }
static int supports_async_control(const char *p) { return !no_async_device || strcmp(p,no_async_device); }
static int supports_control_length(const char *p) { (void)p; return 1; }
static int open_handle(const char *p,int output) { (void)output; if(busy_device && strstr(p,busy_device))return 0; return ++opened; }
static void close_handle(int h) { if(h) ++closed; }
static int devicefs_handle(const char *p,int h,uint32_t *owner,uint32_t *stream)
{ (void)p;(void)h;*owner=55;*stream=77;return 1; }
static uint32_t centiseconds(void) { return clock_cs; }
static void trace_note(btv_native_usb *t,uint8_t c,uint32_t a,uint32_t b)
{ (void)t;(void)c;(void)a;(void)b; }
static void trace_add(btv_native_usb *t,uint8_t c,const uint8_t *p,uint32_t n)
{ (void)t;(void)c;(void)p;(void)n; }
void btv_host_bridge_note(const char *a,const char *b) { (void)a;(void)b; }
static int control_submit_words(const btv_usb_device *d,uint8_t *p,uint32_t a,uint32_t b,volatile uint8_t **status) {
    (void)d; assert(a==0x140 && b==(20u<<16) && !memcmp(p,expected,20));
    ++header_submissions; streamed=20; control_status=0; *status=&control_status; return !submit_failure;
}
static int control_submit(const btv_usb_device *d,uint8_t *p,uint32_t n,volatile uint8_t **s)
{ (void)d;(void)p;(void)n;(void)s;return 0; }
static int control_length(const char *p,volatile uint8_t *s,uint32_t *n)
{ (void)p;(void)s;(void)n;return 0; }
static int release_control(const char *p,volatile uint8_t *s)
{ (void)p;(void)s; if(fail_release) {--fail_release;return 0;} return 1; }
static int buffer_space(const char *p,int h,uint32_t *available,uint32_t *free_bytes)
{ (void)p;(void)h;*available=0;*free_bytes=4096;return 1; }
static int transfer_info(const char *p,int h,uint32_t *count,uint32_t *total,int32_t *status,uint32_t *padded)
{ (void)p;(void)h;*count=*total=*padded=0;*status=fail_output?-1:1;return 1; }
static int gbpb(int h,uint8_t *p,uint32_t n,int out,uint32_t *sent) {
    (void)h; assert(out && streamed+n<=BTV_ATH3K_IMAGE_BYTES && !memcmp(p,expected+streamed,n));
    streamed+=n; ++output_blocks; *sent=n; return 1;
}
static void wake_tx(const char *p,uint32_t h) { (void)p;(void)h; }
uint32_t btv_native_usb_monitor_output(btv_native_usb *t) { (void)t;return USB_STALLED_ERROR; }
static int clear_output_stall(btv_native_usb *t) { (void)t;return 1; }
static void note_event(btv_native_usb *t,const uint8_t *p,uint32_t n) { (void)t;(void)p;(void)n; }
static int poll_input(btv_native_usb *t,btv_native_usb_ticket *s,btv_host_bridge_completion *c)
{ (void)t;(void)s;(void)c;return BTV_HOST_BRIDGE_PENDING; }
const uint8_t *btm_firmware_load(const char *name,uint32_t *bytes) {
    FILE *f; uint8_t *p; assert(!strcmp(name,"ath3k_1"));
    f=fopen("../../desktop/firmware/ath3k_1,ffd","rb"); if(!f)return NULL;
    p=malloc(BTV_ATH3K_IMAGE_BYTES); assert(p && fread(p,1,BTV_ATH3K_IMAGE_BYTES,f)==BTV_ATH3K_IMAGE_BYTES);
    fclose(f); if(bad_image)p[30]^=1; *bytes=BTV_ATH3K_IMAGE_BYTES; return p;
}
void btm_firmware_free(const uint8_t *p) { ++firmware_frees; free((void *)p); }
'''

post = r'''
static void node(int index,const char *name,int boot,int bus) {
    static const uint8_t boot_cfg[]={9,2,25,0,1,1,0,0x80,50,9,4,0,0,1,0xff,0,0,0,7,5,2,2,64,0,0};
    static const uint8_t run_cfg[]={9,2,39,0,1,1,0,0x80,50,9,4,0,0,3,0xe0,1,1,0,
        7,5,0x81,3,16,0,1,7,5,0x82,2,64,0,0,7,5,2,2,64,0,0};
    uint8_t *r=nodes[index].record,*d=r+32;
    size_t n=boot?sizeof boot_cfg:sizeof run_cfg;
    memset(&nodes[index],0,sizeof nodes[index]);r[0]=(uint8_t)(32+18+n);r[2]=32;
    strcpy((char *)r+4,name);r[24]=(uint8_t)bus;r[25]=(uint8_t)(index+1);r[28]=BTV_USB_SPEED_FULL;
    d[0]=18;d[1]=1;d[4]=boot?0xff:0xe0;d[5]=boot?0:1;d[6]=boot?0:1;
    d[8]=0xf3;d[9]=0x0c;d[10]=boot?0:5;d[11]=0x30;
    memcpy(d+18,boot?boot_cfg:run_cfg,n);
}
static void setup(btv_native_usb *t) {
    memset(t,0,sizeof *t);memset(nodes,0,sizeof nodes);node_count=1;node(0,"USB1",1,1);
    opened=closed=freed_records=fail_release=fail_record=firmware_frees=bad_image=fail_output=submit_failure=0;busy_device=no_async_device=NULL;
    clock_cs=streamed=header_submissions=output_blocks=0;control_status=0;
    btv_native_usb_reset_start_failures();
    assert(btv_native_usb_inspect(t) && t->device.bootloader && t->async_control);
    assert(btv_native_usb_open(t) && t->opened && opened==1);
}
static int tick(btv_native_usb *t) { ++clock_cs; return btv_native_usb_boot(t); }
static void until(btv_native_usb *t,int wanted,int pending,int used) {
    unsigned i;
    for(i=0;i<600;++i) {
        btv_native_usb_ticket *p=find_ticket(t,t->ath3k_ticket);
        if(t->ath3k_started && t->ath3k.phase==wanted &&
           (!pending || (t->ath3k.pending && p && (used<0 || (int)p->used==used)))) return;
        assert(tick(t)==0);
        if(t->ath3k.phase==BTV_ATH3K_HEADER && t->ath3k.pending) control_status=USB_STATUS_COMPLETE;
    }
    assert(!"boot state not reached");
}
int main(void) {
    static btv_native_usb t; FILE *f=fopen("../../desktop/firmware/ath3k_1,ffd","rb");
    unsigned i; int result;
    expected=malloc(BTV_ATH3K_IMAGE_BYTES);assert(f && expected && fread(expected,1,BTV_ATH3K_IMAGE_BYTES,f)==BTV_ATH3K_IMAGE_BYTES);fclose(f);
    setup(&t); until(&t,BTV_ATH3K_WAIT_REMOVE,0,0);
    assert(streamed==BTV_ATH3K_IMAGE_BYTES && header_submissions==1 && output_blocks==61);
    btv_native_usb_device_dead(&t,0x79,55,"USB1");node(0,"USB2",0,1);
    assert(tick(&t)==1 && !t.device.bootloader && t.device.product==0x3005 && t.opened && firmware_frees==1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);

    setup(&t); until(&t,BTV_ATH3K_BULK,1,0);
    btv_native_usb_device_dead(&t,0x79,55,"USB1"); assert(tick(&t)==-1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && firmware_frees==1);

    setup(&t);
    for(i=0;i<600;++i) {
        btv_native_usb_ticket *p=find_ticket(&t,t.ath3k_ticket);
        if(t.ath3k.phase==BTV_ATH3K_BULK && t.ath3k.pending && p &&
           t.ath3k.offset+t.ath3k.pending_bytes==t.ath3k.bytes && p->used==0) break;
        assert(tick(&t)==0); if(t.ath3k.phase==BTV_ATH3K_HEADER && t.ath3k.pending)control_status=1;
    }
    assert(i<600);btv_native_usb_device_dead(&t,0x79,55,"USB1");assert(tick(&t)==-1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && firmware_frees==1);

    setup(&t);
    for(i=0;i<600;++i) {
        btv_native_usb_ticket *p=find_ticket(&t,t.ath3k_ticket);
        if(t.ath3k.phase==BTV_ATH3K_BULK && t.ath3k.pending && p &&
           t.ath3k.offset+t.ath3k.pending_bytes==t.ath3k.bytes && p->used==t.ath3k.pending_bytes) break;
        assert(tick(&t)==0); if(t.ath3k.phase==BTV_ATH3K_HEADER && t.ath3k.pending)control_status=1;
    }
    assert(i<600 && streamed==BTV_ATH3K_IMAGE_BYTES);
    btv_native_usb_device_dead(&t,0x79,55,"USB1");node(0,"USB2",0,1);
    assert(tick(&t)==1 && t.device.product==0x3005 && firmware_frees==1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);

    setup(&t); bad_image=1; assert(tick(&t)==-1 && header_submissions==0 && firmware_frees==1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);
    setup(&t); until(&t,BTV_ATH3K_BULK,1,0); assert(tick(&t)==0);fail_output=1;
    assert(tick(&t)==-1 && output_blocks==1 && firmware_frees==1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);
    setup(&t); assert(tick(&t)==0 && t.ath3k_ticket && control_status==0);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_PENDING && firmware_frees==1);
    control_status=1; assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && firmware_frees==1);

    setup(&t); until(&t,BTV_ATH3K_WAIT_REMOVE,0,0);
    btv_native_usb_device_dead(&t,0x79,55,"USB1");node_count=2;node(0,"USB2",0,1);node(1,"USB3",0,1);
    assert(tick(&t)==-1);assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);
    setup(&t); until(&t,BTV_ATH3K_WAIT_REMOVE,0,0);
    btv_native_usb_device_dead(&t,0x79,55,"USB1");node(0,"USB2",0,2);
    assert(tick(&t)==0);clock_cs+=1500;assert(tick(&t)==-1);assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);

    memset(&t,0,sizeof t);node_count=2;node(0,"USB1",1,1);node(1,"USB2",0,1);
    btv_native_usb_reset_start_failures();assert(btv_native_usb_inspect(&t) && !t.device.bootloader && !strcmp(t.device.name,"USB2"));
    /* An occupied HCI adapter can fall back to a boot-only controller. */
    busy_device="USB2";opened=closed=0;
    assert(btv_native_usb_open(&t) && t.device.bootloader && !strcmp(t.device.name,"USB1") && opened==1);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && opened==closed);

    /* A running HCI alternative wins even when a boot device is listed first. */
    memset(&t,0,sizeof t);node_count=3;node(0,"USB1",1,1);node(1,"USB2",0,1);node(2,"USB3",0,1);
    busy_device="USB2";opened=closed=0;btv_native_usb_reset_start_failures();
    assert(btv_native_usb_inspect(&t) && !strcmp(t.device.name,"USB2"));
    assert(btv_native_usb_open(&t) && !t.device.bootloader && !strcmp(t.device.name,"USB3") && opened==3);
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && opened==closed);

    /* Startup failure can exclude a radio and discover the AR3011 next. */
    memset(&t,0,sizeof t);node_count=2;node(0,"USB1",1,1);node(1,"USB2",0,1);
    busy_device=NULL;opened=closed=0;btv_native_usb_reset_start_failures();
    assert(btv_native_usb_inspect(&t) && btv_native_usb_open(&t));
    assert(btv_native_usb_has_alternative(&t) && btv_native_usb_exclude_failed(&t));
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK);
    assert(btv_native_usb_inspect(&t) && t.device.bootloader && !strcmp(t.device.name,"USB1"));
    assert(btv_native_usb_open(&t));assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && opened==closed);

    /* A boot device without asynchronous control cannot be a fallback. */
    memset(&t,0,sizeof t);node_count=2;node(0,"USB1",1,1);node(1,"USB2",0,1);
    no_async_device="USB1";busy_device=NULL;opened=closed=0;btv_native_usb_reset_start_failures();
    assert(btv_native_usb_inspect(&t) && btv_native_usb_open(&t));
    assert(!btv_native_usb_has_alternative(&t));
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && opened==closed);
    no_async_device=NULL;

    /* Try more than one boot device; a failed record release unwinds opens. */
    memset(&t,0,sizeof t);node_count=2;node(0,"USB1",1,1);node(1,"USB2",1,1);
    busy_device="USB1";opened=closed=freed_records=0;btv_native_usb_reset_start_failures();
    assert(btv_native_usb_inspect(&t) && btv_native_usb_open(&t) && !strcmp(t.device.name,"USB2"));
    assert(btv_native_usb_close(&t)==BTV_HOST_BRIDGE_OK && opened==closed);
    memset(&t,0,sizeof t);opened=closed=freed_records=0;fail_record=0;
    assert(btv_native_usb_inspect(&t));fail_record=freed_records+4;
    assert(!btv_native_usb_open(&t) && !t.opened && !strcmp(t.device.name,"USB1") && opened==closed);
    fail_record=0;busy_device=NULL;
    free(expected);puts("AR3011 native upload, ownership, re-enumeration and failure cases passed");return 0;
}
'''
target.write_text(pre + code + post)
