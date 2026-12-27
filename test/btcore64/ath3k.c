/* Copyright (c) RISC OS Technologies 2026. All rights reserved.
 * Closed source — not for redistribution. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "ath3k_boot.h"
#include "usb_service.h"

static void boot_descriptor(void)
{
    static const uint8_t config[]={
        9,2,25,0,1,1,0,0x80,50,
        9,4,0,0,1,0xff,0,0,0,
        7,5,2,2,64,0,0
    };
    uint8_t record[75]={0}, *d=record+32, *c=d+18;
    btv_usb_device out, unchanged;
    record[0]=sizeof record; record[2]=32; memcpy(record+4,"USB20",6);
    record[24]=1;record[25]=3;record[28]=BTV_USB_SPEED_FULL;
    d[0]=18;d[1]=1;d[4]=0xff;d[8]=0xf3;d[9]=0x0c;d[10]=0;d[11]=0x30;
    memcpy(c,config,sizeof config);
    memset(&out,0x5a,sizeof out); unchanged=out;
    CHECK("unpatched AR3011 is not mistaken for HCI",
          btv_usb_service_decode(record,sizeof record,0,&out)==BTV_USB_UNSUPPORTED &&
          memcmp(&out,&unchanged,sizeof out)==0);
    CHECK("documented AR3011 boot descriptor is recognised",
          btv_usb_service_ar3011(record,sizeof record,&out)==BTV_USB_READY &&
          out.bootloader && out.vendor==0x0cf3 && out.product==0x3000 &&
          out.endpoints.acl_out==2 && out.endpoints.acl_out_packet==64);
    d[10]=5; memset(&out,0x5a,sizeof out);
    CHECK("operational AR3011 is not reflashed",btv_usb_service_ar3011(record,sizeof record,&out)==BTV_USB_UNSUPPORTED &&
          memcmp(&out,&unchanged,sizeof out)==0);
    d[10]=0;c[20]=0x82;
    CHECK("wrong endpoint direction is rejected",btv_usb_service_ar3011(record,sizeof record,&out)==BTV_USB_UNSUPPORTED);
    c[20]=2;c[22]=0xff;
    CHECK("invalid full-speed packet size is rejected",btv_usb_service_ar3011(record,sizeof record,&out)==BTV_USB_UNSUPPORTED);
    c[22]=64;c[9]=1;
    CHECK("invalid interface descriptor length is rejected",btv_usb_service_ar3011(record,sizeof record,&out)==BTV_USB_INVALID);
    c[9]=9;
    CHECK("truncated boot record is rejected",btv_usb_service_ar3011(record,sizeof record-1,&out)==BTV_USB_INVALID);
}

static void plan(void)
{
    FILE *f=fopen("../../desktop/firmware/ath3k_1,ffd","rb");
    uint8_t *image=malloc(BTV_ATH3K_IMAGE_BYTES), *bad;
    btv_ath3k_boot s, copy;
    const uint8_t *data; uint32_t bytes, now=1, total=0, blocks=0;
    CHECK("AR3011 firmware fixture exists",f!=NULL && image!=NULL);
    if (!f || !image) { if(f)fclose(f); free(image); return; }
    CHECK("AR3011 firmware fixture read",fread(image,1,BTV_ATH3K_IMAGE_BYTES,f)==BTV_ATH3K_IMAGE_BYTES && fgetc(f)==EOF);
    fclose(f);
    CHECK("truncated image is rejected",!btv_ath3k_start(&s,image,BTV_ATH3K_IMAGE_BYTES-1,now));
    bad=malloc(BTV_ATH3K_IMAGE_BYTES);
    CHECK("corruption fixture allocated",bad!=NULL);
    if(bad) {
        memcpy(bad,image,BTV_ATH3K_IMAGE_BYTES);bad[120]^=1;
        CHECK("altered image is rejected",!btv_ath3k_start(&s,bad,BTV_ATH3K_IMAGE_BYTES,now));
        free(bad);
    }
    CHECK("known image opens",btv_ath3k_start(&s,image,BTV_ATH3K_IMAGE_BYTES,now));
    CHECK("header has exact initial bytes",btv_ath3k_next(&s,now,&data,&bytes)==1 && data==image && bytes==20);
    CHECK("short reservation is refused",!btv_ath3k_sent(&s,19,now));
    CHECK("header is reserved",btv_ath3k_sent(&s,20,now));
    copy=s;
    CHECK("short completion aborts",!btv_ath3k_complete(&copy,1,19,now) && copy.phase==BTV_ATH3K_FAILED);
    copy=s;
    CHECK("detach during header fails",!btv_ath3k_removed(&copy,now) && copy.phase==BTV_ATH3K_FAILED);
    CHECK("header completion advances",btv_ath3k_complete(&s,1,20,++now));
    total=20;
    while (btv_ath3k_next(&s,now,&data,&bytes)==1) {
        if (data!=image+total || bytes==0 || bytes>BTV_ATH3K_BLOCK_BYTES ||
            !btv_ath3k_sent(&s,bytes,now) || !btv_ath3k_complete(&s,1,bytes,++now)) break;
        total+=bytes; ++blocks;
    }
    CHECK("all firmware bytes are sent in bounded blocks",total==BTV_ATH3K_IMAGE_BYTES && blocks==61 && s.phase==BTV_ATH3K_WAIT_REMOVE);
    CHECK("return before detach is not accepted",!btv_ath3k_returned(&s));
    CHECK("detach followed by return completes",btv_ath3k_removed(&s,++now) && btv_ath3k_returned(&s) && s.phase==BTV_ATH3K_DONE);
    CHECK("new plan starts",btv_ath3k_start(&s,image,BTV_ATH3K_IMAGE_BYTES,now));
    btv_ath3k_sent(&s,20,now);btv_ath3k_complete(&s,1,20,now);
    copy=s; CHECK("detach before the last block fails",!btv_ath3k_removed(&copy,now));
    while (btv_ath3k_next(&s,now,&data,&bytes)==1) {
        if(!btv_ath3k_sent(&s,bytes,now)) break;
        if(s.offset+bytes==s.bytes) break;
        if(!btv_ath3k_complete(&s,1,bytes,++now)) break;
    }
    CHECK("detach while final block completes waits for re-enumeration",
          btv_ath3k_removed(&s,++now) && s.phase==BTV_ATH3K_WAIT_RETURN && btv_ath3k_returned(&s));
    CHECK("timeout plan opens",btv_ath3k_start(&s,image,BTV_ATH3K_IMAGE_BYTES,0xfffffff0u));
    CHECK("timeout survives clock wrap",btv_ath3k_next(&s,0xfffffff0u+BTV_ATH3K_TIMEOUT_MS,&data,&bytes)==-1 && s.phase==BTV_ATH3K_FAILED);
    free(image);
}

int main(void) { boot_descriptor(); plan(); return check_summary("AR3011 boot planning"); }
