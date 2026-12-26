/* Copyright (c) RISC OS Technologies 2026. All rights reserved.
 * Closed source — not for redistribution. */
#include <stdint.h>
#include <string.h>
#include "hci_bootstrap.h"
#include "check.h"
static void put32(uint8_t *p, uint32_t n) { p[0]=n;p[1]=n>>8;p[2]=n>>16;p[3]=n>>24; }
static uint8_t image[164];
static const uint8_t hci[]={0x0e,4,1,0x6f,0xfc,0};
static const uint8_t wmt_patch[]={0xe4,5,2,1,1,0,0};
static const uint8_t wmt_enable[]={0xe4,5,2,6,1,0,0};
static int action(btv_mtk_startup *s,uint32_t now,int kind,btv_mtk_action *a)
{ return btv_mtk_startup_next(s,now,a)==1 && a->kind==kind && btv_mtk_startup_sent(s,kind,now); }
static int identify(btv_mtk_startup *s,uint32_t now)
{
    btv_mtk_action a; uint8_t value[4]; unsigned i;
    const uint32_t words[]={0x700163c0u,0x800263c0u,0x700163c0u};
    const uint32_t indices[]={0x00040200u,0x00041004u,0x00040020u};
    btv_mtk_startup_begin(s,now);
    for(i=0;i<3;i++) {
        if (!action(s,now,BTV_MTK_ACTION_CONTROL_IN,&a) || a.bytes!=4 ||
            a.request_word!=words[i] || a.length_word!=indices[i]) return 0;
        put32(value,i?0:0x7922u);
        if (btv_mtk_startup_control_done(s,1,value,4,now)!=1) return 0;
    }
    return s->phase==BTV_MTK_NEED_IMAGE &&
           !strcmp(btv_mtk_startup_firmware(s),"mtk_7922_1_1");
}
static int all_replies(btv_mtk_startup *s,uint32_t now,int enable,int order)
{
    static const unsigned orders[6][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    btv_mtk_action a; unsigned i; int r;
    if (!action(s,now,BTV_MTK_ACTION_COMMAND,&a) ||
        !action(s,now,BTV_MTK_ACTION_CONTROL_IN,&a) || a.bytes!=64) return 0;
    for(i=0;i<3;i++) {
        switch(orders[order][i]) {
        case 0: r=btv_mtk_startup_command_done(s,1,now);break;
        case 1: r=btv_mtk_startup_hci_event(s,hci,sizeof hci,now);break;
        default:r=btv_mtk_startup_control_done(s,1,enable?wmt_enable:wmt_patch,7,now);break;
        }
        if(r!=1) return 0;
        if(i<2 && ((enable && s->phase!=BTV_MTK_ENABLING) ||
                   (!enable && !s->plan.inflight))) return 0;
    }
    return 1;
}
int main(void)
{
    btv_mtk_startup s,copy; btv_mtk_action a; uint8_t shortval[4]; int i;
    static const struct { uint16_t vendor, product; } ids[] = {
        {0x0489,0xe0d8}, {0x0489,0xe0c8}, {0x04ca,0x38e4},
        {0x0e8d,0x0616}, {0x0e8d,0x7902}, {0x0e8d,0x7961},
        {0x13d3,0x3567}, {0x13d3,0x3579}, {0x13d3,0x3585},
        {0x13d3,0x3605}, {0x13d3,0x3606}, {0x13d3,0x3607},
        {0x13d3,0x3610}, {0x13d3,0x3614}, {0x13d3,0x3615}
    };
    memset(image,0,sizeof image);put32(image+44,1);put32(image+100,160);
    put32(image+104,4);put32(image+112,4);memcpy(image+160,"TEST",4);
    CHECK("known 79xx USB identities select guarded startup",
          btv_mtk_usb(0x0489,0xe0d8) && btv_mtk_usb(0x0489,0xe0c8) &&
          btv_mtk_usb(0x0e8d,0x7902) && btv_mtk_usb(0x0e8d,0x7961) && btv_mtk_usb(0x13d3,0x3579));
    CHECK("unknown or unrelated identities keep generic startup",
          !btv_mtk_usb(0x0489,0xe0d9) && !btv_mtk_usb(0x0e8d,0x7668) && !btv_mtk_usb(0x13d3,0x3578));
    for (i=0; i<(int)(sizeof ids / sizeof ids[0]); ++i) {
        CHECK("documented MediaTek USB identity selects guarded startup",
              btv_mtk_usb(ids[i].vendor, ids[i].product));
        CHECK("same product with a different vendor does not select startup",
              !btv_mtk_usb((uint16_t)(ids[i].vendor ^ 0x8000u), ids[i].product));
    }
    CHECK("new unsupported products are not matched by range",
          !btv_mtk_usb(0x13d3,0x3611) && !btv_mtk_usb(0x04ca,0x38e5) &&
          !btv_mtk_usb(0x0e8d,0x0617));
    CHECK("MediaTek controller identity and revision",identify(&s,100));
    copy=s; CHECK("invalid image fails without transfer",btv_mtk_startup_image(&copy,image,100,100)<0 && copy.phase==BTV_MTK_START_FAILED);
    CHECK("validated image starts patch",btv_mtk_startup_image(&s,image,sizeof image,100)==1);
    copy=s; CHECK("wrong action cannot reserve command",!btv_mtk_startup_sent(&copy,BTV_MTK_ACTION_CONTROL_IN,100) && !copy.plan.inflight);
    for(i=0;i<6;i++) { copy=s;
      CHECK("patch tolerates response ordering",all_replies(&copy,100,0,i) && copy.plan.phase==BTV_MTK_DATA); }
    CHECK("patch query succeeds",all_replies(&s,100,0,0) && s.plan.phase==BTV_MTK_DATA);
    CHECK("patch data succeeds",all_replies(&s,101,0,5) && s.phase==BTV_MTK_ACTIVATING);
    CHECK("activation waits 100ms",btv_mtk_startup_next(&s,200,&a)==0 && s.phase==BTV_MTK_ACTIVATING);
    CHECK("endpoint reset follows activation",action(&s,201,BTV_MTK_ACTION_CONTROL_OUT,&a) && a.request_word==0x7401025eu && a.bytes==4);
    copy=s; CHECK("partial endpoint reset fails",btv_mtk_startup_control_done(&copy,1,NULL,3,201)<0);
    CHECK("endpoint reset completes",btv_mtk_startup_control_done(&s,1,NULL,4,201)==1 && s.phase==BTV_MTK_ENABLING);
    for(i=0;i<6;i++) { copy=s;
      CHECK("enable tolerates response ordering",all_replies(&copy,202,1,i) && copy.phase==BTV_MTK_START_DONE); }
    copy=s; CHECK("enable command and event read posted",action(&copy,202,BTV_MTK_ACTION_COMMAND,&a) && action(&copy,202,BTV_MTK_ACTION_CONTROL_IN,&a));
    CHECK("empty WMT read is retried later",btv_mtk_startup_control_done(&copy,1,NULL,0,202)==1 && btv_mtk_startup_next(&copy,202,&a)==0 && action(&copy,203,BTV_MTK_ACTION_CONTROL_IN,&a));
    CHECK("bad enable response fails",btv_mtk_startup_control_done(&copy,1,wmt_patch,7,203)<0);
    copy=s; CHECK("failed command stops sequence",action(&copy,202,BTV_MTK_ACTION_COMMAND,&a) && btv_mtk_startup_command_done(&copy,0,202)<0);
    copy=s; CHECK("unrelated HCI ignored",action(&copy,202,BTV_MTK_ACTION_COMMAND,&a) && btv_mtk_startup_hci_event(&copy,(const uint8_t *)"\001\000",2,202)==0);
    { static const uint8_t unrelated[]={0x0e,12,1,1,0x10,0,0,0,0,0,0,0,0,0};
      CHECK("unrelated long HCI complete ignored",btv_mtk_startup_hci_event(&copy,unrelated,sizeof unrelated,202)==0); }
    CHECK("enable deadline enforced",btv_mtk_startup_next(&copy,5202,&a)<0);
    btv_mtk_startup_begin(&copy,0xfffffff0u); CHECK("identity request starts",action(&copy,0xfffffff0u,BTV_MTK_ACTION_CONTROL_IN,&a));
    CHECK("identity deadline across wrap",btv_mtk_startup_next(&copy,0xfffffff0u+5000u,&a)<0);
    btv_mtk_startup_begin(&copy,0); action(&copy,0,BTV_MTK_ACTION_CONTROL_IN,&a);put32(shortval,0x7922);
    CHECK("short register read fails",btv_mtk_startup_control_done(&copy,1,shortval,3,0)<0);
    btv_mtk_startup_begin(&copy,0);action(&copy,0,BTV_MTK_ACTION_CONTROL_IN,&a);put32(shortval,0x9999);
    btv_mtk_startup_control_done(&copy,1,shortval,4,0);action(&copy,0,BTV_MTK_ACTION_CONTROL_IN,&a);put32(shortval,0);
    btv_mtk_startup_control_done(&copy,1,shortval,4,0);action(&copy,0,BTV_MTK_ACTION_CONTROL_IN,&a);
    CHECK("unknown controller fails closed",btv_mtk_startup_control_done(&copy,1,shortval,4,0)<0);
    return check_summary("MediaTek startup");
}
