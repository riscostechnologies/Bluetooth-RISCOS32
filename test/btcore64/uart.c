/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (C) RISC OS Technologies 2026 */
/* Host checks for the UART transport's pure half (c/btuartcalc): H4
 * framing, the 16550 divisor, Broadcom's baud command and the .hcd patch
 * file reader. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "btuartcalc.h"
#include "usb_service.h"
#include "usb_stream_path.h"
#include "rtl_firmware.h"
#include "hci_bootstrap.h"

static int feed(struct h4_rx *p, const uint8_t *d, size_t n)
{
    size_t i;
    int packets = 0;
    for (i = 0; i < n; ++i) packets += h4_rx_byte(p, d[i]);
    return packets;
}

static uint8_t *read_fixture(const char *leaf, size_t *bytes)
{
    char path[160];
    FILE *file;
    long length;
    uint8_t *data;
    snprintf(path, sizeof path, "../../desktop/firmware/%s,ffd", leaf);
    file = fopen(path, "rb");
    if (file == NULL) return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) { fclose(file); return NULL; }
    data = malloc((size_t)length + 1u);
    if (data == NULL || fread(data, 1, (size_t)length, file) != (size_t)length)
    { free(data); fclose(file); return NULL; }
    fclose(file);
    *bytes = (size_t)length;
    return data;
}

static void realtek_checks(void)
{
    static const struct {
        uint8_t version, project, config_required;
        uint16_t revision, lmp;
        const char *fw, *config;
    } cases[] = {
        { 10, 14, 0, 0x000b, 0x8761, "rtl8761bu_fw", "rtl8761bu_config" },
        { 13, 51, 0, 0x000e, 0x8761, "rtl8761cu_fw", "rtl8761cu_config" },
        {  6,  3, 0, 0x000a, 0x8761, "rtl8761a_fw",  "rtl8761a_config" },
        {  6,  1, 0, 0x000b, 0x8723, "rtl8723b_fw",  "rtl8723b_config" },
        {  8,  9, 1, 0x000d, 0x8723, "rtl8723d_fw",  "rtl8723d_config" },
        {  6,  2, 0, 0x000a, 0x8821, "rtl8821a_fw",  "rtl8821a_config" },
        {  8, 10, 0, 0x000c, 0x8821, "rtl8821c_fw",  "rtl8821c_config" },
        {  7,  8, 1, 0x000b, 0x8822, "rtl8822b_fw",  "rtl8822b_config" }
    };
    unsigned int i;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        uint8_t project = 0, *fw, *cfg, *out;
        int required = -1, matched = 0;
        size_t fw_bytes = 0, cfg_bytes = 0, patch_bytes = 0, j, count;
        const char *leaf = btv_rtl_firmware_name(cases[i].version, cases[i].revision,
                                                  cases[i].lmp, &project, &required);
        CHECK("Realtek USB identity selects the correct firmware",
              leaf != NULL && strcmp(leaf, cases[i].fw) == 0 &&
              project == cases[i].project && required == cases[i].config_required);
        if (!(cases[i].lmp == 0x8761 &&
              (cases[i].revision == 0x000b || cases[i].revision == 0x000e)))
            CHECK("wrong HCI version does not select this firmware",
                  btv_rtl_firmware_name((uint8_t)(cases[i].version + 1), cases[i].revision,
                                        cases[i].lmp, &project, &required) == NULL);
        fw = read_fixture(cases[i].fw, &fw_bytes);
        cfg = read_fixture(cases[i].config, &cfg_bytes);
        CHECK("included firmware and config can be read", fw != NULL && cfg != NULL);
        if (fw == NULL || cfg == NULL || fw_bytes < 14u) { free(fw); free(cfg); continue; }
        out = malloc(fw_bytes + cfg_bytes + 4u);
        CHECK("firmware output buffer allocated", out != NULL);
        if (out == NULL) { free(fw); free(cfg); continue; }
        count = (size_t)fw[12] | ((size_t)fw[13] << 8);
        CHECK("firmware chip table is bounded", count != 0 && 14u + 8u * count <= fw_bytes);
        if (count != 0 && 14u + 8u * count <= fw_bytes)
            for (j = 0; j < count; ++j)
            {
                unsigned int chip = fw[14 + 2 * j] | (unsigned int)fw[15 + 2 * j] << 8;
                size_t length = fw[14 + 2 * count + 2 * j] |
                                (size_t)fw[15 + 2 * count + 2 * j] << 8;
                size_t p = 14 + 4 * count + 4 * j;
                size_t offset = (size_t)fw[p] | (size_t)fw[p + 1] << 8 |
                                (size_t)fw[p + 2] << 16 | (size_t)fw[p + 3] << 24;
                if (chip == 0 || chip > 256 || length < 4 || offset > fw_bytes ||
                    length > fw_bytes - offset) continue;
                CHECK("ROM-specific patch is constructed", btv_rtl_build_patch(fw, fw_bytes, cfg, cfg_bytes,
                      (uint8_t)(chip - 1u), cases[i].project, out, fw_bytes + cfg_bytes + 4u, &patch_bytes) == 0);
                CHECK("patch payload, version and config are intact", patch_bytes == length + cfg_bytes &&
                      memcmp(out, fw + offset, length - 4u) == 0 &&
                      memcmp(out + length - 4u, fw + 8, 4) == 0 &&
                      memcmp(out + length, cfg, cfg_bytes) == 0);
                ++matched;
            }
        CHECK("at least one ROM revision in fixture", matched != 0);
        CHECK("wrong firmware project is rejected", btv_rtl_build_patch(fw, fw_bytes, cfg, cfg_bytes, 0,
              (uint8_t)(cases[i].project + 1), out, fw_bytes + cfg_bytes + 4u, &patch_bytes) == -5);
        if (i == 0 && matched != 0)
        {
            unsigned int chip = fw[14] | (unsigned int)fw[15] << 8;
            size_t sentinel = 12345u;
            uint8_t *extra = malloc(fw_bytes + 4u);
            CHECK("missing config storage is rejected", btv_rtl_build_patch(fw, fw_bytes, NULL, 1,
                  (uint8_t)(chip - 1u), cases[i].project, out, fw_bytes + cfg_bytes, &sentinel) == -1 &&
                  sentinel == 12345u);
            CHECK("oversized config cannot overflow output check", btv_rtl_build_patch(fw, fw_bytes, cfg,
                  (size_t)-1, (uint8_t)(chip - 1u), cases[i].project, out, fw_bytes + cfg_bytes, &sentinel) == -8 &&
                  sentinel == 12345u);
            CHECK("missing output is rejected", btv_rtl_build_patch(fw, fw_bytes, cfg, cfg_bytes,
                  (uint8_t)(chip - 1u), cases[i].project, NULL, fw_bytes + cfg_bytes, &sentinel) == -1);
            CHECK("extended firmware buffer allocated", extra != NULL);
            if (extra != NULL)
            {
                size_t valid_bytes = 0, extended_bytes = 0;
                uint8_t *reference = malloc(fw_bytes + cfg_bytes + 4u);
                CHECK("reference firmware buffer allocated", reference != NULL);
                memcpy(extra, fw, fw_bytes - 4u);
                memcpy(extra + fw_bytes - 4u, (const uint8_t[]){0xaa,0xbb,2,0x30}, 4);
                memcpy(extra + fw_bytes, fw + fw_bytes - 4u, 4);
                CHECK("realtek v1 accepts a later two-byte extension instruction",
                      reference != NULL && btv_rtl_build_patch(extra,fw_bytes+4u,cfg,cfg_bytes,(uint8_t)(chip-1u),
                                          cases[i].project,out,fw_bytes+cfg_bytes+4u,&extended_bytes)==0 &&
                      btv_rtl_build_patch(fw,fw_bytes,cfg,cfg_bytes,(uint8_t)(chip-1u),cases[i].project,
                                          reference,fw_bytes+cfg_bytes+4u,&valid_bytes)==0 &&
                      extended_bytes == valid_bytes && memcmp(out,reference,valid_bytes)==0);
                /* The selected payload must not be the file header. */
                memcpy(extra, fw, fw_bytes);
                memset(extra + 14u + 4u*count, 0, 4);
                sentinel = 12345u;
                CHECK("realtek v1 rejects patch offsets into its header",
                      btv_rtl_build_patch(extra,fw_bytes,cfg,cfg_bytes,(uint8_t)(chip-1u),
                                          cases[i].project,out,fw_bytes+cfg_bytes+4u,&sentinel)==-7 &&
                      sentinel==12345u);
                free(reference);
                free(extra);
            }
        }
        free(out); free(cfg); free(fw);
    }
    CHECK("RTL8761CU permits reported HCI version variants with exact revision",
          btv_rtl_firmware_format(0x0d,0x000e,0x8761)==1 &&
          btv_rtl_firmware_format(0x0c,0x000e,0x8761)==1 &&
          btv_rtl_firmware_format(0x0d,0x000f,0x8761)==0);
}

static void realtek_fragments(size_t patch_size, uint32_t delay)
{
    static const uint8_t version[] = { 0x0e, 12, 1, 0x01, 0x10, 0,
                                       6, 0x0a, 0, 6, 0x5d, 0, 0x61, 0x87 };
    static const uint8_t rom_reply[] = { 0x0e, 5, 1, 0x6d, 0xfc, 0, 2 };
    uint8_t done[] = { 0x0e, 5, 1, 0x20, 0xfc, 0, 0 };
    btv_hci_bootstrap boot;
    uint8_t command[260], hci, rom, *patch;
    uint16_t rev, sub;
    size_t i, at = 0, fragments = patch_size / 252u + 1u, n;
    uint32_t now = 1;
    patch = malloc(patch_size + 1u);
    CHECK("fragment test buffer allocated", patch != NULL);
    if (patch == NULL) return;
    for (i = 0; i < patch_size; ++i) patch[i] = (uint8_t)(i * 17u);
    btv_hci_bootstrap_start(&boot, now, 0);
    CHECK("vendor probing starts", btv_hci_bootstrap_vendor_probe(&boot));
    CHECK("version command sent", btv_hci_bootstrap_command(&boot, command, sizeof command) == 3 &&
          command[0] == 1 && command[1] == 0x10 && btv_hci_bootstrap_sent(&boot, ++now));
    CHECK("version accepted", btv_hci_bootstrap_event(&boot, version, sizeof version, ++now) == 1);
    CHECK("ROM command sent", btv_hci_bootstrap_command(&boot, command, sizeof command) == 3 &&
          command[0] == 0x6d && command[1] == 0xfc && btv_hci_bootstrap_sent(&boot, ++now));
    CHECK("ROM reply accepted", btv_hci_bootstrap_event(&boot, rom_reply, sizeof rom_reply, ++now) == 1);
    CHECK("identity reaches firmware provider", btv_hci_bootstrap_needs_patch(&boot, &hci, &rev, &sub, &rom) &&
          hci == 6 && rev == 0x000a && sub == 0x8761 && rom == 2);
    btv_hci_bootstrap_patch(&boot, patch, (uint32_t)patch_size);
    for (i = 0; i < fragments; ++i)
    {
        size_t part = i + 1 == fragments ? patch_size % 252u : 252u;
        uint8_t index = (uint8_t)(i < 128u ? i : ((i - 1u) % 127u) + 1u);
        if (i + 1 == fragments) index |= 0x80u;
        n = btv_hci_bootstrap_command(&boot, command, sizeof command);
        now += delay;
        if (n != part + 4u || command[0] != 0x20 || command[1] != 0xfc ||
            command[2] != part + 1u || command[3] != index ||
            memcmp(command + 4, patch + at, part) != 0 ||
            !btv_hci_bootstrap_sent(&boot, now)) break;
        done[6] = index;
        now += delay;
        if (btv_hci_bootstrap_event(&boot, done, sizeof done, now) != 1) break;
        at += part;
    }
    CHECK("all firmware fragments have correct index and bytes", i == fragments && at == patch_size);
    CHECK("controller proceeds to reset after download", boot.vendor == BTV_VENDOR_NONE &&
          btv_hci_bootstrap_command(&boot, command, sizeof command) == 3 &&
          command[0] == 3 && command[1] == 0x0c);
    free(patch);
}

static void realtek_8723a_checks(void)
{
    static const uint8_t version[]={0x0e,12,1,1,0x10,0,6,0x0b,0,6,0x5d,0,0,0x12};
    btv_hci_bootstrap boot; uint8_t command[260], project=99, rom=99, hci=0;
    uint16_t revision=0, subversion=0; int required=-1;
    uint8_t *fw, *out, *wrong; size_t fw_bytes=0, patch_bytes=12345;
    const char *name=btv_rtl_firmware_name(6,0x000b,0x1200,&project,&required);
    CHECK("RTL8723A exact identity selects raw firmware", name &&
          strcmp(name,"rtl8723a_fw")==0 && btv_rtl_firmware_format(6,0x000b,0x1200)==3 &&
          project==0 && !required);
    CHECK("RTL8723A wrong HCI version or revision is rejected",
          !btv_rtl_firmware_name(7,0x000b,0x1200,&project,&required) &&
          !btv_rtl_firmware_name(6,0x000c,0x1200,&project,&required));
    fw=read_fixture("rtl8723a_fw",&fw_bytes);
    CHECK("RTL8723A raw image is supplied",fw && fw_bytes==24548u);
    if (!fw) return;
    out=malloc(fw_bytes); wrong=calloc(1,fw_bytes);
    CHECK("RTL8723A image buffers allocated",out && wrong);
    if (!out || !wrong) {free(wrong);free(out);free(fw);return;}
    memset(out,0x5a,fw_bytes);
    CHECK("truncated raw image rejected without publishing",
          btv_rtl_build_patch_simple(fw,fw_bytes-1,out,fw_bytes,&patch_bytes)<0 &&
          patch_bytes==12345 && out[0]==0x5a);
    CHECK("unrelated raw image rejected without publishing",
          btv_rtl_build_patch_simple(wrong,fw_bytes,out,fw_bytes,&patch_bytes)<0 &&
          patch_bytes==12345 && out[0]==0x5a);
    CHECK("short output rejected without publishing",
          btv_rtl_build_patch_simple(fw,fw_bytes,out,fw_bytes-1,&patch_bytes)<0 &&
          patch_bytes==12345 && out[0]==0x5a);
    CHECK("verified raw image copied intact",
          btv_rtl_build_patch_simple(fw,fw_bytes,out,fw_bytes,&patch_bytes)==0 &&
          patch_bytes==fw_bytes && memcmp(out,fw,fw_bytes)==0);
    btv_hci_bootstrap_start(&boot,0,0);
    CHECK("RTL8723A version query starts",btv_hci_bootstrap_vendor_probe(&boot) &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          btv_hci_bootstrap_sent(&boot,1) &&
          btv_hci_bootstrap_event(&boot,version,sizeof version,2)==1);
    CHECK("RTL8723A bypasses unsupported ROM query",
          boot.vendor==BTV_VENDOR_NEED_PATCH &&
          btv_hci_bootstrap_needs_patch(&boot,&hci,&revision,&subversion,&rom) &&
          hci==6 && revision==0x000b && subversion==0x1200 &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==0);
    btv_hci_bootstrap_patch(&boot,out,(uint32_t)patch_bytes);
    CHECK("RTL8723A begins standard Realtek download",
          btv_hci_bootstrap_command(&boot,command,sizeof command)==256 &&
          command[0]==0x20 && command[1]==0xfc && command[2]==253 &&
          command[3]==0 && memcmp(command+4,fw,252)==0);
    free(wrong);free(out);free(fw);
}

static void realtek_v2_checks(void)
{
    static const struct {
        uint8_t hci, project, rom;
        uint16_t revision, lmp;
        const char *fw, *cfg;
    } cases[] = {
        { 0x0a,13,3,0x000c,0x8822,"rtl8822cu_fw","rtl8822cu_config" },
        { 0x0c,36,0,0x000b,0x8851,"rtl8851bu_fw","rtl8851bu_config" },
        { 0x0b,18,1,0x000a,0x8852,"rtl8852au_fw","rtl8852au_config" },
        { 0x0b,20,0,0x000b,0x8852,"rtl8852bu_fw","rtl8852bu_config" },
        { 0x0b,20,1,0x000b,0x8852,"rtl8852bu_fw","rtl8852bu_config" },
        { 0x0c,25,0,0x000c,0x8852,"rtl8852cu_fw","rtl8852cu_config" },
        { 0x0c,25,1,0x000c,0x8852,"rtl8852cu_fw","rtl8852cu_config" },
        { 0x0c,47,0,0x0087,0x8852,"rtl8852btu_fw","rtl8852btu_config" },
        { 0x0c,44,1,0x000a,0x8922,"rtl8922au_fw","rtl8922au_config" }
    };
    unsigned int i;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        uint8_t project = 0, *fw, *cfg, *out;
        int required = -1;
        size_t fw_bytes = 0, cfg_bytes = 0, patch_bytes = 0, pos, part = 0, part_at = 0, n;
        const char *name = btv_rtl_firmware_name(cases[i].hci, cases[i].revision,
                                                  cases[i].lmp, &project, &required);
        CHECK("v2 identity chooses its exact firmware", name && strcmp(name,cases[i].fw)==0 &&
              project == cases[i].project && !required &&
              btv_rtl_firmware_format(cases[i].hci,cases[i].revision,cases[i].lmp)==2);
        CHECK("other HCI versions do not claim v2 device",
              btv_rtl_firmware_format((uint8_t)(cases[i].hci+1),cases[i].revision,cases[i].lmp)==0);
        fw=read_fixture(cases[i].fw,&fw_bytes); cfg=read_fixture(cases[i].cfg,&cfg_bytes);
        CHECK("v2 firmware and config are available", fw && cfg);
        if (!fw || !cfg) { free(fw); free(cfg); continue; }
        out=malloc(fw_bytes+cfg_bytes);
        CHECK("v2 output allocated", out != NULL);
        if (!out) { free(fw); free(cfg); continue; }
        pos=32; n=(size_t)fw[28] | ((size_t)fw[29]<<8);
        while (n-- && pos+8 <= fw_bytes)
        {
            size_t len=(size_t)fw[pos+4] | ((size_t)fw[pos+5]<<8) |
                       ((size_t)fw[pos+6]<<16) | ((size_t)fw[pos+7]<<24);
            if (len > fw_bytes - pos - 8) break;
            if (fw[pos] == cases[i].rom+1) { part = len; part_at = pos+8; break; }
            pos += 8+len;
        }
        CHECK("v2 ROM section exists in the real fixture", part != 0);
        CHECK("v2 patch is built from matching ROM data and config",
              part && btv_rtl_build_patch_v2(fw,fw_bytes,cfg,cfg_bytes,cases[i].rom,
                      cases[i].project,0,out,fw_bytes+cfg_bytes,&patch_bytes)==0 &&
              patch_bytes==part+cfg_bytes && memcmp(out,fw+part_at,part)==0 &&
              memcmp(out+part,cfg,cfg_bytes)==0);
        patch_bytes = 999;
        CHECK("wrong v2 project is rejected", btv_rtl_build_patch_v2(fw,fw_bytes,cfg,cfg_bytes,
              cases[i].rom,(uint8_t)(cases[i].project+1),0,out,fw_bytes+cfg_bytes,&patch_bytes)==-5 && patch_bytes==999);
        CHECK("unknown ROM is not sent another ROM's data", btv_rtl_build_patch_v2(fw,fw_bytes,cfg,cfg_bytes,
              250,cases[i].project,0,out,fw_bytes+cfg_bytes,&patch_bytes)==-7 && patch_bytes==999);
        if (strcmp(cases[i].fw,"rtl8852bu_fw") == 0)
            CHECK("RTL8852BU ROM 3 does not receive an unrelated ROM section",
                  btv_rtl_build_patch_v2(fw,fw_bytes,cfg,cfg_bytes,3,cases[i].project,
                                         0,out,fw_bytes+cfg_bytes,&patch_bytes)==-7 && patch_bytes==999);
        CHECK("secured controller cannot use a patch without its matching header",
              btv_rtl_build_patch_v2(fw,fw_bytes,cfg,cfg_bytes,cases[i].rom,
              cases[i].project,7,out,fw_bytes+cfg_bytes,&patch_bytes)==-7 && patch_bytes==999);
        free(out); free(cfg); free(fw);
    }
    {
        static const uint8_t synthetic[] = {
            'R','T','B','T','C','o','r','e', 0,0,0,0,0,0,0,0, 3,0,0,0,
            1,0,0,0, 26,0,0,0, 2,0,0,0,
            1,5,0,0,3,0,0,0,'O','N','E', 1,1,0,0,3,0,0,0,'T','W','O',
            2,0,0,0, 15,0,0,0, 1,0,0,0, 1,1,0,0,3,0,0,0,'D','U','M',
            3,0,0,0, 26,0,0,0, 2,0,0,0,
            1,0,7,0,3,0,0,0,'S','I','G', 1,0,8,0,3,0,0,0,'B','A','D',
            0xff,20,1,0,0x51,4,0xfd,0x77
        };
        static const uint8_t cfg[] = { 'C' };
        uint8_t out[64]; size_t n = 0;
        CHECK("v2 fragments sort by priority and reverse equal-priority encounter order",
              btv_rtl_build_patch_v2(synthetic,sizeof synthetic,cfg,sizeof cfg,0,20,0,
                                     out,sizeof out,&n)==0 && n==10 && memcmp(out,"DUMTWOONEC",10)==0);
        CHECK("v2 selects the matching security header",
              btv_rtl_build_patch_v2(synthetic,sizeof synthetic,cfg,sizeof cfg,0,20,7,
                                     out,sizeof out,&n)==0 && n==13 && memcmp(out,"SIGDUMTWOONEC",13)==0);
        {
            uint8_t extra[sizeof synthetic + 4];
            memcpy(extra,synthetic,sizeof synthetic-4);
            memcpy(extra+sizeof synthetic-4,(const uint8_t[]){0xaa,0xbb,2,0x30},4);
            memcpy(extra+sizeof synthetic,synthetic+sizeof synthetic-4,4);
            CHECK("v2 skips extra metadata after the project instruction",
                  btv_rtl_build_patch_v2(extra,sizeof extra,cfg,sizeof cfg,0,20,0,
                                         out,sizeof out,&n)==0 && n==10 && memcmp(out,"DUMTWOONEC",10)==0);
        }
        memset(out,0x5a,sizeof out); n=99;
        CHECK("unknown v2 security selector does not publish a patch",
              btv_rtl_build_patch_v2(synthetic,sizeof synthetic,cfg,sizeof cfg,0,20,9,
                                     out,sizeof out,&n)==-7 && n==99 && out[0]==0x5a);
        CHECK("too-small v2 output leaves its buffer and length intact",
              btv_rtl_build_patch_v2(synthetic,sizeof synthetic,cfg,sizeof cfg,0,20,0,
                                     out,3,&n)==-8 && n==99 && out[0]==0x5a);
        {
            uint8_t broken[sizeof synthetic];
            memcpy(broken, synthetic, sizeof broken);
            memset(broken+24, 0xff, 4);
            CHECK("v2 section length outside the image is rejected",
                  btv_rtl_build_patch_v2(broken,sizeof broken,cfg,sizeof cfg,0,20,0,
                                         out,sizeof out,&n)==-6 && n==99 && out[0]==0x5a);
            memcpy(broken, synthetic, sizeof broken);
            memset(broken+36, 0xff, 4);
            CHECK("v2 subsection length outside its section is rejected",
                  btv_rtl_build_patch_v2(broken,sizeof broken,cfg,sizeof cfg,0,20,0,
                                         out,sizeof out,&n)==-6 && n==99 && out[0]==0x5a);
            memcpy(broken, synthetic, sizeof broken);
            memset(broken+16, 0xff, 4);
            CHECK("v2 impossible section count is rejected",
                  btv_rtl_build_patch_v2(broken,sizeof broken,cfg,sizeof cfg,0,20,0,
                                         out,sizeof out,&n)==-6 && n==99 && out[0]==0x5a);
        }
    }
}

static void mtk_put32(uint8_t *p, uint32_t n)
{ p[0]=(uint8_t)n; p[1]=(uint8_t)(n>>8); p[2]=(uint8_t)(n>>16); p[3]=(uint8_t)(n>>24); }

static int mtk_ack(btv_mtk_plan *plan, uint32_t now, uint8_t flag, int order)
{
    static const uint8_t complete[]={0x0e,4,1,0x6f,0xfc,0};
    uint8_t event[]={0xe4,5,2,1,1,0,0};
    event[6]=flag;
    if (order) return btv_mtk_plan_wmt_event(plan,event,sizeof event,now)==1 &&
        btv_mtk_plan_hci_event(plan,complete,sizeof complete,now)==1 &&
        btv_mtk_plan_usb_done(plan,1,now)==1;
    return btv_mtk_plan_usb_done(plan,1,now)==1 &&
        btv_mtk_plan_hci_event(plan,complete,sizeof complete,now)==1 &&
        btv_mtk_plan_wmt_event(plan,event,sizeof event,now)==1;
}

static void mediatek_plan_checks(void)
{
    uint8_t image[793], bad[sizeof image], command[260], again[260];
    uint8_t data[4], wmt[]={0xe4,5,2,1,1,0,0}, complete[]={0x0e,4,1,0x6f,0xfc,0};
    static const uint8_t status[]={0x0f,4,0,1,0x6f,0xfc};
    static const uint8_t other[]={0x0e,4,1,3,0x0c,0};
    btv_mtk_plan plan, copy, untouched;
    uint32_t r3=0, r4=0, now=0xfffffff0u;
    size_t i, n; unsigned int attempt;
    CHECK("MT7902 exact firmware identity",strcmp(btv_mtk_firmware_leaf(0x7902,0x100,0),"mtk_7902_1_1")==0);
    CHECK("MT7922 exact firmware identity",strcmp(btv_mtk_firmware_leaf(0x7922,0,0),"mtk_7922_1_1")==0);
    CHECK("MT7961 revision and flavor select distinct files",
          strcmp(btv_mtk_firmware_leaf(0x7961,1,0),"mtk_7961_1_2")==0 &&
          strcmp(btv_mtk_firmware_leaf(0x7961,1,0x80),"mtk_7961_1a_2")==0);
    CHECK("unknown MediaTek revisions do not select guessed images",
          !btv_mtk_firmware_leaf(0x7961,0,0) && !btv_mtk_firmware_leaf(0x7925,0,0));
    CHECK("MediaTek register setup packs vendor read and exact address",
          btv_mtk_register_read_setup(0x70010200u,&r3,&r4) && r3==0x700163c0u && r4==0x00040200u);
    CHECK("MediaTek WMT event request is bounded to 64 bytes",
          btv_mtk_event_read_setup(&r3,&r4) && r3==0x003001c0u && r4==0x00400000u);
    CHECK("MediaTek endpoint reset option encodes value and data",
          btv_mtk_endpoint_reset_setup(&r3,&r4,data) && r3==0x7401025eu && r4==0x00041890u &&
          data[0]==1 && data[1]==0 && data[2]==1 && data[3]==0);
    r3=123; CHECK("request setup rejects aliased outputs without writing",
          !btv_mtk_register_read_setup(0,&r3,&r3) && r3==123);
    { static const uint8_t enable[]={0x6f,0xfc,6,1,6,2,0,0,1};
      CHECK("MediaTek function-enable command has the documented WMT format",
            btv_mtk_enable_command(command,sizeof command)==sizeof enable &&
            memcmp(command,enable,sizeof enable)==0); }
    memset(command,0xa5,sizeof command);
    CHECK("MediaTek function-enable short buffer stays unchanged",
          btv_mtk_enable_command(command,8)==0 && command[0]==0xa5);
    memset(image,0,sizeof image); mtk_put32(image+44,3);
    mtk_put32(image+96+4,288); mtk_put32(image+96+8,501); mtk_put32(image+96+16,501);
    mtk_put32(image+160+4,789); mtk_put32(image+160+8,4); mtk_put32(image+160+16,4);
    mtk_put32(image+224+4,793);
    for(i=288;i<sizeof image;i++) image[i]=(uint8_t)(i*17u);
    memset(&plan,0xa5,sizeof plan); untouched=plan;
    { btv_mtk_plan blank; memset(&blank,0,sizeof blank);
      CHECK("unopened MediaTek plan cannot submit",!btv_mtk_plan_sent(&blank,now)); }
    CHECK("MediaTek short header fails without publishing",!btv_mtk_plan_open(&plan,image,95,now) &&
          memcmp(&plan,&untouched,sizeof plan)==0);
    memcpy(bad,image,sizeof bad); mtk_put32(bad+44,0xffffffffu);
    CHECK("MediaTek section-count overflow fails without publishing",!btv_mtk_plan_open(&plan,bad,sizeof bad,now) &&
          memcmp(&plan,&untouched,sizeof plan)==0);
    memcpy(bad,image,sizeof bad); mtk_put32(bad+96+4,0xfffffff0u);
    CHECK("MediaTek out-of-range section fails before any output",!btv_mtk_plan_open(&plan,bad,sizeof bad,now));
    memcpy(bad,image,sizeof bad); mtk_put32(bad+96+4,100);
    CHECK("MediaTek section cannot overlap its map",!btv_mtk_plan_open(&plan,bad,sizeof bad,now));
    memcpy(bad,image,sizeof bad); mtk_put32(bad+160+16,5);
    CHECK("MediaTek download cannot exceed section size",!btv_mtk_plan_open(&plan,bad,sizeof bad,now));
    { int rejected=1;
      for (i=0;i<sizeof image;i++) if (btv_mtk_plan_open(&copy,image,i,now)) {rejected=0;break;}
      CHECK("all truncated MediaTek images are rejected",rejected); }
    {
      static const uint8_t orders[6][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
      int good=1; unsigned int a,j;
      for(a=0;a<6 && good;a++) {
        if (!btv_mtk_plan_open(&copy,image,sizeof image,now) || !btv_mtk_plan_sent(&copy,now)) {good=0;break;}
        for(j=0;j<3;j++) {
          int result=orders[a][j]==0 ? btv_mtk_plan_usb_done(&copy,1,now) :
              orders[a][j]==1 ? btv_mtk_plan_hci_event(&copy,complete,sizeof complete,now) :
                                btv_mtk_plan_wmt_event(&copy,wmt,sizeof wmt,now);
          if (result!=1 || (j<2 && (copy.phase!=BTV_MTK_QUERY || !copy.inflight))) {good=0;break;}
        }
        if(copy.phase!=BTV_MTK_DATA || copy.inflight) good=0;
      }
      CHECK("all six MediaTek completion orders wait for all three signals",good);
    }
    CHECK("MediaTek valid complete section table opens",btv_mtk_plan_open(&plan,image,sizeof image,now) &&
          plan.phase==BTV_MTK_QUERY && plan.section==0);
    memset(command,0xa5,sizeof command);
    CHECK("MediaTek query does not partially write a short buffer",
          btv_mtk_plan_command(&plan,command,60)==0 && command[0]==0xa5);
    n=btv_mtk_plan_command(&plan,command,sizeof command);
    CHECK("MediaTek query packs WMT header and untouched map data",n==61 &&
          command[0]==0x6f && command[1]==0xfc && command[2]==58 &&
          command[3]==1 && command[4]==1 && command[5]==54 && command[6]==0 &&
          command[7]==0 && command[8]==0 && memcmp(command+9,image+108,52)==0 &&
          btv_mtk_plan_command(&plan,again,sizeof again)==n && memcmp(command,again,n)==0);
    CHECK("MediaTek command records submission",btv_mtk_plan_sent(&plan,now) &&
          !btv_mtk_plan_sent(&plan,now) && btv_mtk_plan_command(&plan,again,sizeof again)==0);
    CHECK("empty MediaTek control-IN is pending",btv_mtk_plan_wmt_event(&plan,NULL,0,now)==0 && plan.inflight);
    CHECK("unrelated HCI completion does not advance",btv_mtk_plan_hci_event(&plan,other,sizeof other,now)==0 && plan.inflight);
    copy=plan; CHECK("short WMT event fails rather than guessing a length",
          btv_mtk_plan_wmt_event(&copy,wmt,6,now)<0 && copy.phase==BTV_MTK_FAILED);
    copy=plan; wmt[4]=2; CHECK("inconsistent WMT length fails",
          btv_mtk_plan_wmt_event(&copy,wmt,sizeof wmt,now)<0 && copy.phase==BTV_MTK_FAILED); wmt[4]=1;
    copy=plan; wmt[3]=7; CHECK("unexpected WMT opcode fails closed",
          btv_mtk_plan_wmt_event(&copy,wmt,sizeof wmt,now)<0 && copy.phase==BTV_MTK_FAILED); wmt[3]=1;
    copy=plan; wmt[6]=3; CHECK("unknown WMT status fails closed",
          btv_mtk_plan_wmt_event(&copy,wmt,sizeof wmt,now)<0 && copy.phase==BTV_MTK_FAILED); wmt[6]=0;
    copy=plan; CHECK("truncated matching HCI acknowledgement fails",
          btv_mtk_plan_hci_event(&copy,complete,sizeof complete-1,now)<0 && copy.phase==BTV_MTK_FAILED);
    copy=plan; complete[5]=1; CHECK("rejected HCI command fails",
          btv_mtk_plan_hci_event(&copy,complete,sizeof complete,now)<0 && copy.phase==BTV_MTK_FAILED); complete[5]=0;
    copy=plan; CHECK("uncertain USB control transfer is never retried",
          btv_mtk_plan_usb_done(&copy,0,now)<0 && copy.phase==BTV_MTK_FAILED &&
          btv_mtk_plan_command(&copy,again,sizeof again)==0);
    copy=plan; btv_mtk_plan_tick(&copy,now+5000u);
    CHECK("MediaTek response timeout works across clock wrap",copy.phase==BTV_MTK_FAILED);
    CHECK("MediaTek vendor reply may arrive before HCI and USB completion",
          btv_mtk_plan_wmt_event(&plan,wmt,sizeof wmt,now)==1 && plan.phase==BTV_MTK_QUERY &&
          btv_mtk_plan_hci_event(&plan,status,sizeof status,now)==1 && plan.inflight &&
          btv_mtk_plan_usb_done(&plan,1,now)==1 && plan.phase==BTV_MTK_DATA);
    n=btv_mtk_plan_command(&plan,command,sizeof command);
    CHECK("first MediaTek chunk is 250 bytes with start flag",n==258 && command[2]==255 &&
          command[5]==251 && command[6]==0 && command[7]==1 && memcmp(command+8,image+288,250)==0);
    CHECK("MediaTek first chunk submitted",btv_mtk_plan_sent(&plan,now));
    copy=plan; CHECK("unexpected in-progress reply during payload fails",
          !mtk_ack(&copy,now,1,0) && copy.phase==BTV_MTK_FAILED);
    CHECK("MediaTek first chunk acknowledged",mtk_ack(&plan,now,0,0) && plan.sent==250);
    n=btv_mtk_plan_command(&plan,command,sizeof command);
    CHECK("second MediaTek chunk has continue flag",n==258 && command[7]==2 &&
          memcmp(command+8,image+538,250)==0 && btv_mtk_plan_sent(&plan,now) && mtk_ack(&plan,now,0,1));
    n=btv_mtk_plan_command(&plan,command,sizeof command);
    CHECK("final MediaTek chunk has end flag",n==9 && command[7]==3 && command[8]==image[788] &&
          btv_mtk_plan_sent(&plan,now) && mtk_ack(&plan,now,2,0) && plan.section==1 && plan.phase==BTV_MTK_QUERY);
    copy=plan;
    CHECK("already-patched MediaTek section is skipped",btv_mtk_plan_sent(&copy,now) && mtk_ack(&copy,now,2,1) && copy.phase==BTV_MTK_DONE);
    CHECK("small MediaTek section is queried",btv_mtk_plan_sent(&plan,now) && mtk_ack(&plan,now,0,0));
    n=btv_mtk_plan_command(&plan,command,sizeof command);
    CHECK("single MediaTek chunk follows first-block flag",n==12 && command[7]==1 &&
          memcmp(command+8,image+789,4)==0 && btv_mtk_plan_sent(&plan,now) &&
          mtk_ack(&plan,now,0,0) && plan.phase==BTV_MTK_DONE);
    CHECK("completed MediaTek plan cannot submit more",!btv_mtk_plan_sent(&plan,now) &&
          btv_mtk_plan_command(&plan,command,sizeof command)==0);
    CHECK("retry fixture reopens",btv_mtk_plan_open(&plan,image,sizeof image,now));
    for(attempt=0;attempt<20;attempt++) {
        if (!btv_mtk_plan_sent(&plan,now) || mtk_ack(&plan,now,1,0)<0) break;
        if (plan.phase==BTV_MTK_FAILED) break;
        btv_mtk_plan_tick(&plan,now+99); if (plan.phase!=BTV_MTK_DELAY) break;
        now+=100; btv_mtk_plan_tick(&plan,now);
    }
    CHECK("MediaTek busy section retries at most 20 times",plan.phase==BTV_MTK_FAILED && attempt==19);
    CHECK("MediaTek plan can be reopened after failure",btv_mtk_plan_open(&plan,image,sizeof image,now));
    btv_mtk_plan_abort(&plan);
    CHECK("aborted MediaTek plan cannot send",plan.phase==BTV_MTK_FAILED && !btv_mtk_plan_sent(&plan,now));
}

static void mediatek_real_fixture_checks(void)
{
    static const struct { const char *upstream, *packaged; } names[]={
        {"BT_RAM_CODE_MT7902_1_1_hdr.bin","mtk_7902_1_1,ffd"},
        {"BT_RAM_CODE_MT7922_1_1_hdr.bin","mtk_7922_1_1,ffd"},
        {"BT_RAM_CODE_MT7961_1_2_hdr.bin","mtk_7961_1_2,ffd"},
        {"BT_RAM_CODE_MT7961_1a_2_hdr.bin","mtk_7961_1a_2,ffd"}};
    const char *dir=getenv("BTV_MTK_FIXTURE_DIR"); unsigned int i;
    for(i=0;i<sizeof names/sizeof names[0];++i) {
        char path[512]; FILE *file; long length; uint8_t *image, cmd[260];
        btv_mtk_plan plan; size_t n, total=0; unsigned int packets=0, queries=0; uint32_t now=1;
        if (dir && *dir) snprintf(path,sizeof path,"%s/%s",dir,names[i].upstream);
        else snprintf(path,sizeof path,"../../desktop/firmware/%s",names[i].packaged);
        file=fopen(path,"rb");
        CHECK("MediaTek real image is readable",file!=NULL); if (!file) continue;
        if (fseek(file,0,SEEK_END) || (length=ftell(file))<0 || fseek(file,0,SEEK_SET)) {fclose(file);CHECK("MediaTek real image length",0);continue;}
        image=malloc((size_t)length); if (!image || fread(image,1,(size_t)length,file)!=(size_t)length) {
            free(image);fclose(file);CHECK("MediaTek real image data",0);continue;
        }
        fclose(file);
        { int valid=btv_mtk_plan_open(&plan,image,(size_t)length,now);
          CHECK("MediaTek real image passes full section validation",valid);
          if (!valid) {free(image);continue;} }
        while ((plan.phase==BTV_MTK_QUERY || plan.phase==BTV_MTK_DATA) && packets<10000) {
            uint32_t offset=plan.offset, sent=plan.sent, remain=plan.length-plan.sent;
            int query=plan.phase==BTV_MTK_QUERY;
            n=btv_mtk_plan_command(&plan,cmd,sizeof cmd);
            if (query) { if (n!=61 || memcmp(cmd+9,image+96u+64u*plan.section+12u,52)) break; ++queries; }
            else { size_t part=remain>250?250:remain;
                if (n!=part+8 || memcmp(cmd+8,image+offset+sent,part)) break;
                total+=part; ++packets;
            }
            if (!btv_mtk_plan_sent(&plan,now) || !mtk_ack(&plan,now,0,(int)(packets&1))) break;
            ++now;
        }
        CHECK("MediaTek real image data is planned byte-for-byte through all sections",
              plan.phase==BTV_MTK_DONE && queries==2 && packets>1000 && total>400000);
        free(image);
    }
}

static void intel_sfi_checks(void)
{
    uint8_t image[964 + 256], command[260], type, type_again;
    const uint8_t *data, *again;
    size_t bytes, again_bytes, i, count, total;
    btv_intel_sfi plan, untouched;
    memset(image, 0, sizeof image);
    image[10] = 1;
    /* One 252-byte transport record with the boot parameter, then one
     * four-byte record. Payload is treated as opaque by the planner. */
    image[644] = 0x0e; image[645] = 0xfc; image[646] = 249;
    image[647] = 0x78; image[648] = 0x56; image[649] = 0x34; image[650] = 0x12;
    image[896] = 1; image[897] = 0xfc; image[898] = 1; image[899] = 0xaa;
    memset(&plan, 0xa5, sizeof plan); untouched = plan;
    CHECK("Intel image requires a recognised variant and engine",
          !btv_intel_sfi_open(&plan,image,900,0x15,0) &&
          !btv_intel_sfi_open(&plan,image,900,0x0b,1) &&
          memcmp(&plan,&untouched,sizeof plan)==0);
    CHECK("Intel image validates before any transfer",
          btv_intel_sfi_open(&plan,image,900,0x0b,0) && plan.boot_param==0x12345678u);
    CHECK("Intel cannot acknowledge before a fragment is staged", !btv_intel_sfi_ack(&plan));
    memset(command,0xa5,sizeof command);
    CHECK("Intel fragment rejects a short transport buffer",
          btv_intel_sfi_command(&plan,command,131)==0 && command[0]==0xa5);
    CHECK("Intel fragment is wrapped as a bulk HCI command without changing image bytes",
          btv_intel_sfi_command(&plan,command,sizeof command)==132 &&
          command[0]==9 && command[1]==0xfc && command[2]==129 && command[3]==0 &&
          memcmp(command+4,image,128)==0);
    {
        static const uint8_t done[]={0x0e,4,1,9,0xfc,0};
        static const uint8_t reject[]={0x0e,4,1,9,0xfc,1};
        static const uint8_t other[]={0x0e,4,1,3,0x0c,0};
        static const uint8_t status[]={0x0f,4,0,1,9,0xfc};
        btv_intel_sfi copy=plan;
        CHECK("Intel fragment stays staged on unrelated or intermediate responses",
              btv_intel_sfi_ack_event(&copy,other,sizeof other)==0 &&
              btv_intel_sfi_ack_event(&copy,status,sizeof status)==0 && copy.staged && copy.header_step==0);
        CHECK("Intel fragment rejects controller errors without advancing",
              btv_intel_sfi_ack_event(&copy,reject,sizeof reject)<0 && copy.staged && copy.header_step==0);
        CHECK("Intel fragment rejects truncated acknowledgements",
              btv_intel_sfi_ack_event(&copy,done,sizeof done-1)<0 && copy.staged);
        CHECK("Intel fragment advances on its own successful bulk acknowledgement",
              btv_intel_sfi_ack_event(&copy,done,sizeof done)==1 && !copy.staged && copy.header_step==1);
    }
    count=total=0;
    while (btv_intel_sfi_next(&plan,&type,&data,&bytes)==1)
    {
        int good = btv_intel_sfi_next(&plan,&type_again,&again,&again_bytes)==1 &&
                   type==type_again && data==again && bytes==again_bytes;
        if (count < 5)
        {
            static const unsigned offsets[]={0,128,256,388,516};
            static const unsigned types[]={0,3,3,2,2};
            good = good && data==image+offsets[count] && bytes==128 && type==types[count];
        }
        else
        {
            size_t expected = count==5 ? 252 : 4;
            good = good && type==1 && bytes==expected && data==image+644+total;
            total += bytes;
        }
        if (!good || !btv_intel_sfi_ack(&plan)) break;
        ++count;
    }
    CHECK("Intel header and aligned payload fragments are stable until acknowledged",
          count==7 && total==256 && !btv_intel_sfi_ack(&plan));
    plan=untouched;
    CHECK("truncated Intel command is rejected without changing the plan",
          !btv_intel_sfi_open(&plan,image,899,0x0b,0) && memcmp(&plan,&untouched,sizeof plan)==0);
    image[10]=0;
    CHECK("Intel image rejects a wrong header version", !btv_intel_sfi_open(&plan,image,900,0x0b,0));
    image[10]=1; image[644]=1;
    CHECK("Intel image requires a boot parameter record", !btv_intel_sfi_open(&plan,image,900,0x0b,0));
    image[644]=0x0e; image[898]=2;
    CHECK("Intel image rejects an unaligned command stream", !btv_intel_sfi_open(&plan,image,901,0x0b,0));
    image[898]=1;

    /* Newer images contain both headers. Select only the controller's
     * matching header, but keep its command stream at the common offset. */
    memmove(image+964,image+644,256);
    memset(image+644,0,320); image[644]=6; image[654]=2;
    CHECK("newer Intel image accepts its alternate engine",
          btv_intel_sfi_open(&plan,image,sizeof image,0x17,1));
    for (i=0;i<3;i++)
    {
        static const unsigned offsets[]={644,772,868};
        static const unsigned lengths[]={128,96,96};
        static const unsigned types[]={0,3,2};
        if (btv_intel_sfi_next(&plan,&type,&data,&bytes)!=1 || data!=image+offsets[i] ||
            bytes!=lengths[i] || type!=types[i] || !btv_intel_sfi_ack(&plan)) break;
    }
    CHECK("newer Intel engine uses the matching header fragments", i==3 &&
          btv_intel_sfi_next(&plan,&type,&data,&bytes)==1 && type==1 && data==image+964);
    image[654]=0;
    CHECK("newer Intel image rejects a mismatched header", !btv_intel_sfi_open(&plan,image,sizeof image,0x17,1));

    memset(image,0,sizeof image); image[10]=1;
    image[644]=0x0e; image[645]=0xfc; image[646]=4;
    image[651]=2; image[652]=0xfc; image[653]=251;
    image[905]=3; image[906]=0xfc; image[907]=4;
    CHECK("Intel planner accepts records that cross fragment boundaries",
          btv_intel_sfi_open(&plan,image,912,0x0c,0));
    for (i=0;i<5;i++)
        if (btv_intel_sfi_next(&plan,&type,&data,&bytes)!=1 || !btv_intel_sfi_ack(&plan)) break;
    CHECK("Intel planner combines and splits records on four-byte boundaries",
          i==5 && btv_intel_sfi_next(&plan,&type,&data,&bytes)==1 && type==1 && bytes==252 &&
          data==image+644 && btv_intel_sfi_ack(&plan) &&
          btv_intel_sfi_next(&plan,&type,&data,&bytes)==1 && type==1 && bytes==16 &&
          data==image+896 && btv_intel_sfi_ack(&plan) &&
          btv_intel_sfi_next(&plan,&type,&data,&bytes)==0);
}

static void intel_transfer_checks(void)
{
    static const uint8_t done[]={0x0e,4,1,9,0xfc,0};
    static const uint8_t rejected[]={0x0e,4,1,9,0xfc,1};
    static const uint8_t finished[]={0xff,5,6,0,0,0,0};
    static const uint8_t rebooted[]={0xff,1,2};
    static const uint8_t running[]={0x0e,13,1,5,0xfc,0,0x37,0x0b,1,0x23,0,0,0,0,0};
    static const uint8_t cold[]={0x0e,13,1,5,0xfc,0,0x37,0x0b,1,6,0,0,0,0,0};
    uint8_t image[652]={0}, command[260];
    btv_hci_bootstrap boot, again;
    btv_intel_sfi plan;
    btv_intel_transfer transfer;
    unsigned int i;
    uint32_t now=1;
    image[10]=1; image[644]=0x0e; image[645]=0xfc; image[646]=5;
    image[647]=0x11; image[648]=0x22; image[649]=0x33; image[650]=0x44;
    btv_hci_bootstrap_start(&boot,now,0); boot.vendor=BTV_VENDOR_INTEL_NEED_IMAGE;
    boot.intel_variant=0x0b;
    CHECK("Intel transfer starts only with a prevalidated image",
          btv_hci_bootstrap_intel_supply_image(&boot,&plan,image,sizeof image) &&
          btv_intel_transfer_begin(&transfer,&boot,&plan));
    for (i=0;i<6;i++)
    {
        uint8_t old_step=plan.header_step;
        if (!btv_intel_transfer_bulk_command(&transfer,command,sizeof command) ||
            !btv_intel_transfer_bulk_sent(&transfer)) break;
        if (i==5 && btv_intel_transfer_interrupt(&transfer,finished,sizeof finished,++now)!=1) break;
        if ((i&1u)==0)
        {
            if (btv_intel_transfer_bulk_event(&transfer,done,sizeof done,++now)!=1 ||
                plan.header_step!=old_step ||
                btv_intel_transfer_bulk_done(&transfer,1,++now)!=1) break;
        }
        else
        {
            if (btv_intel_transfer_bulk_done(&transfer,1,++now)!=1 ||
                plan.header_step!=old_step ||
                btv_intel_transfer_bulk_event(&transfer,done,sizeof done,++now)!=1) break;
        }
    }
    CHECK("Intel fragment and early completion events tolerate either USB completion order",
          i==6 && transfer.phase==BTV_INTEL_RESET_READY && transfer.result_seen);
    CHECK("Intel reset carries the image boot address",
          btv_intel_transfer_reset_command(&transfer,command,sizeof command)==11 &&
          command[0]==1 && command[1]==0xfc && command[2]==8 && command[6]==1 &&
          command[7]==0x11 && command[8]==0x22 && command[9]==0x33 && command[10]==0x44 &&
          btv_intel_transfer_reset_sent(&transfer));
    CHECK("Intel boot notification can precede completion of the reset transfer",
          btv_intel_transfer_interrupt(&transfer,rebooted,sizeof rebooted,++now)==1 &&
          transfer.phase==BTV_INTEL_WAIT_BOOT &&
          btv_intel_transfer_reset_done(&transfer,1,++now)==1 && transfer.phase==BTV_INTEL_DONE &&
          boot.vendor==BTV_VENDOR_INTEL_VERSION && boot.intel_attempted);
    again=boot; again.started=1; again.changed=350000;
    btv_hci_bootstrap_tick(&again,350001);
    CHECK("long Intel downloads retain their timeout allowance after boot",
          again.stage==BTV_BOOT_RESET && again.error==BTV_BOOT_NO_ERROR);
    CHECK("Intel firmware is queried again after boot",
          btv_hci_bootstrap_command(&boot,command,sizeof command)==4 &&
          btv_hci_bootstrap_sent(&boot,++now));
    again=boot;
    CHECK("Intel adapter remaining in bootloader cannot repeat the download indefinitely",
          btv_hci_bootstrap_event(&again,cold,sizeof cold,++now)<0 &&
          again.error==BTV_BOOT_CONTROLLER_ERROR);
    CHECK("Intel operational firmware can request board configuration",
          btv_hci_bootstrap_event(&boot,running,sizeof running,++now)==1 &&
          boot.vendor==BTV_VENDOR_INTEL_NEED_CONFIG);
    {
        static const uint8_t config[]={3,0x11,0x22,0x33, 2,0x44,0x55};
        static const uint8_t bad[]={2,0x11};
        static const uint8_t config_done[]={0x0e,4,1,0x8b,0xfc,0};
        again=boot;
        CHECK("absent optional Intel board configuration can be skipped",
              btv_hci_bootstrap_intel_config(&again,NULL,0) && again.vendor==BTV_VENDOR_VERSION);
        again=boot;
        CHECK("truncated Intel board configuration is rejected before sending",
              !btv_hci_bootstrap_intel_config(&again,bad,sizeof bad) && again.error==BTV_BOOT_FIRMWARE_ERROR);
        CHECK("Intel board configuration validates before sending",
              btv_hci_bootstrap_intel_config(&boot,config,sizeof config));
        CHECK("Intel DDC record includes its length byte and complete payload",
              btv_hci_bootstrap_command(&boot,command,sizeof command)==7 && command[0]==0x8b &&
              command[1]==0xfc && command[2]==4 && memcmp(command+3,config,4)==0 &&
              btv_hci_bootstrap_sent(&boot,++now) &&
              btv_hci_bootstrap_event(&boot,config_done,sizeof config_done,++now)==1);
        CHECK("each Intel DDC record is acknowledged before ordinary discovery",
              btv_hci_bootstrap_command(&boot,command,sizeof command)==6 &&
              command[2]==3 && memcmp(command+3,config+4,3)==0 &&
              btv_hci_bootstrap_sent(&boot,++now) &&
              btv_hci_bootstrap_event(&boot,config_done,sizeof config_done,++now)==1 &&
              boot.vendor==BTV_VENDOR_VERSION);
    }

    btv_hci_bootstrap_start(&boot,1,0); boot.vendor=BTV_VENDOR_INTEL_NEED_IMAGE;
    boot.intel_variant=0x0b;
    (void)btv_hci_bootstrap_intel_supply_image(&boot,&plan,image,sizeof image);
    (void)btv_intel_transfer_begin(&transfer,&boot,&plan);
    (void)btv_intel_transfer_bulk_command(&transfer,command,sizeof command);
    (void)btv_intel_transfer_bulk_sent(&transfer);
    CHECK("Intel fragment rejection stops the download",
          btv_intel_transfer_bulk_event(&transfer,rejected,sizeof rejected,2)<0 &&
          transfer.phase==BTV_INTEL_FAILED && boot.stage==BTV_BOOT_FAILED);

    btv_hci_bootstrap_start(&boot,1,0); boot.vendor=BTV_VENDOR_INTEL_NEED_IMAGE;
    boot.intel_variant=0x0b;
    (void)btv_hci_bootstrap_intel_supply_image(&boot,&plan,image,sizeof image);
    (void)btv_intel_transfer_begin(&transfer,&boot,&plan);
    for(i=0;i<6;i++)
    {
        if (!btv_intel_transfer_bulk_command(&transfer,command,sizeof command) ||
            !btv_intel_transfer_bulk_sent(&transfer) ||
            btv_intel_transfer_bulk_done(&transfer,1,2+i*2)!=1 ||
            btv_intel_transfer_bulk_event(&transfer,done,sizeof done,3+i*2)!=1) break;
    }
    CHECK("Intel download waits for a later completion event",
          i==6 && transfer.phase==BTV_INTEL_WAIT_RESULT &&
          btv_intel_transfer_reset_command(&transfer,command,sizeof command)==0 &&
          btv_intel_transfer_interrupt(&transfer,finished,sizeof finished,15)==1 &&
          transfer.phase==BTV_INTEL_RESET_READY);
}

static void intel_old_firmware(void)
{
    static const uint8_t reset[] = {0x0e,4,0,0x03,0x0c,0};
    static const uint8_t version[] = {0x0e,13,1,0x05,0xfc,0,
                                      0x37,0x08,0x10,0x22,0x50,0x19,0x14,0x0f,0};
    static const uint8_t mode[] = {0x0e,4,1,0x11,0xfc,0};
    uint8_t command[260], event[260], alternate[sizeof version];
    btv_hci_bootstrap boot, copy;
    uint8_t *image; size_t bytes=0, n, at, event_bytes;
    unsigned int records=0;
    image=read_fixture("ibt_old_3168", &bytes);
    CHECK("legacy Intel fixture is available", image != NULL && bytes == 46893u);
    if (image == NULL) return;
    CHECK("legacy Intel identities are exact", btv_hci_intel_old_usb(0x8087,0x0a2a) &&
          btv_hci_intel_old_usb(0x8087,0x0aa7) && !btv_hci_intel_old_usb(0x8087,0x0a2b) &&
          !btv_hci_intel_old_usb(0x1234,0x0aa7));
    btv_hci_bootstrap_start(&boot,1,0);
    CHECK("legacy Intel starts with reset", btv_hci_bootstrap_intel_old_probe(&boot) &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 && command[0]==3 &&
          btv_hci_bootstrap_sent(&boot,2));
    CHECK("the first zero-credit completion can proceed to version",
          btv_hci_bootstrap_event(&boot,reset,sizeof reset,3)==1 && boot.credits==1 &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 && command[0]==5 &&
          btv_hci_bootstrap_sent(&boot,4));
    copy=boot; memcpy(alternate,version,sizeof version); alternate[10]^=1;
    CHECK("unrecognised firmware revision cannot receive the image",
          btv_hci_bootstrap_event(&copy,alternate,sizeof alternate,5)<0 &&
          copy.error==BTV_BOOT_FIRMWARE_ERROR);
    copy=boot; memcpy(alternate,version,sizeof version); alternate[14]=1;
    CHECK("already patched legacy controller skips firmware loading",
          btv_hci_bootstrap_event(&copy,alternate,sizeof alternate,5)==1 && copy.vendor==BTV_VENDOR_NONE);
    CHECK("exact unpatched revision asks for its firmware",
          btv_hci_bootstrap_event(&boot,version,sizeof version,5)==1 &&
          boot.vendor==BTV_VENDOR_INTEL_OLD_NEED_IMAGE);
    copy=boot;
    CHECK("truncated Intel firmware is rejected before manufacturer mode",
          !btv_hci_bootstrap_intel_old_image(&copy,image,bytes-1u) &&
          copy.vendor==BTV_VENDOR_INTEL_OLD_NEED_IMAGE);
    copy=boot; image[100]^=1;
    CHECK("changed image is rejected before manufacturer mode",
          !btv_hci_bootstrap_intel_old_image(&copy,image,bytes) &&
          copy.vendor==BTV_VENDOR_INTEL_OLD_NEED_IMAGE);
    image[100]^=1;
    CHECK("complete supplied Intel image is validated",
          btv_hci_bootstrap_intel_old_image(&boot,image,bytes) &&
          boot.vendor==BTV_VENDOR_INTEL_OLD_ENTER &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==5 &&
          command[0]==0x11 && command[3]==1 && command[4]==0 &&
          btv_hci_bootstrap_sent(&boot,6) &&
          btv_hci_bootstrap_event(&boot,mode,sizeof mode,7)==1);
    while (boot.vendor==BTV_VENDOR_INTEL_OLD_DOWNLOAD && records<200)
    {
        at=boot.patch_sent;
        n=btv_hci_bootstrap_command(&boot,command,sizeof command);
        if (n != 3u+image[at+3] || memcmp(command,image+at+1,n)) break;
        at += 4u+image[at+3];
        event_bytes=2u+image[at+2];
        memcpy(event,image+at+1,event_bytes);
        event[2]=2; /* live command credits need not match the image */
        if (!btv_hci_bootstrap_sent(&boot,8+records*2)) break;
        if (records==0)
        {
            copy=boot; event[event_bytes-1]^=1;
            CHECK("unexpected Intel record response stops the download",
                  btv_hci_bootstrap_event(&copy,event,event_bytes,9)<0);
            event[event_bytes-1]^=1;
        }
        if (btv_hci_bootstrap_event(&boot,event,event_bytes,9+records*2)!=1) break;
        ++records;
    }
    CHECK("all 189 image commands receive their expected events", records==189 &&
          boot.patch_sent==bytes && boot.vendor==BTV_VENDOR_INTEL_OLD_EXIT);
    CHECK("exit manufacturer mode activates the patch",
          btv_hci_bootstrap_command(&boot,command,sizeof command)==5 &&
          command[0]==0x11 && command[3]==0 && command[4]==2 &&
          btv_hci_bootstrap_sent(&boot,400) &&
          btv_hci_bootstrap_event(&boot,mode,sizeof mode,401)==1 && boot.vendor==BTV_VENDOR_NONE);
    free(image);
}

static void intel_old_multiple_revisions(void)
{
    static const struct { const char *leaf; uint8_t v[7]; unsigned int commands; } cases[] = {
        {"ibt_old_701",{7,0x10,1,0x00,1,0x2d,0x0d},93},
        {"ibt_old_702",{7,0x10,1,0x00,2,0x03,0x0d},109},
        {"ibt_old_781",{7,0x10,1,0x80,1,0x2d,0x0d},97},
        {"ibt_old_782",{7,0x10,1,0x80,2,0x03,0x0d},107},
        {"ibt_old_812",{8,0x10,1,0x10,2,0x27,0x0d},128},
        {"ibt_old_813",{8,0x10,1,0x10,3,0x11,0x0e},159},
        {"ibt_old_3168",{8,0x10,0x22,0x50,0x19,0x14,0x0f},189}
    };
    static const uint8_t reset[]={0x0e,4,1,3,0x0c,0},mode[]={0x0e,4,1,0x11,0xfc,0};
    unsigned int c;
    CHECK("Intel 7260 identity is accepted",btv_hci_intel_old_usb(0x8087,0x07dc));
    for (c=0;c<sizeof cases/sizeof cases[0];++c)
    {
        btv_hci_bootstrap b, copy;
        uint8_t version[]={0x0e,13,1,5,0xfc,0,0x37,0,0,0,0,0,0,0,0};
        uint8_t command[260], event[260];
        uint8_t *image; size_t bytes=0, at, n; unsigned int records=0, multi=0;
        int ok=1;
        image=read_fixture(cases[c].leaf,&bytes);
        CHECK("legacy revision image exists",image!=NULL);
        if (!image) continue;
        memcpy(version+7,cases[c].v,7);
        btv_hci_bootstrap_start(&b,1,0);
        ok=btv_hci_bootstrap_intel_old_probe(&b) && btv_hci_bootstrap_sent(&b,2) &&
           btv_hci_bootstrap_event(&b,reset,sizeof reset,3)==1 && btv_hci_bootstrap_sent(&b,4) &&
           btv_hci_bootstrap_event(&b,version,sizeof version,5)==1 &&
           btv_hci_intel_old_firmware_leaf(&b)!=NULL &&
           !strcmp(btv_hci_intel_old_firmware_leaf(&b),cases[c].leaf) &&
           btv_hci_bootstrap_intel_old_image(&b,image,bytes) &&
           btv_hci_bootstrap_sent(&b,6) && btv_hci_bootstrap_event(&b,mode,sizeof mode,7)==1;
        while (ok && b.vendor==BTV_VENDOR_INTEL_OLD_DOWNLOAD && records<200)
        {
            unsigned int num=0;
            at=b.patch_sent; n=btv_hci_bootstrap_command(&b,command,sizeof command);
            if (n!=3u+image[at+3] || memcmp(command,image+at+1,n) ||
                !btv_hci_bootstrap_sent(&b,8+records*3)) {ok=0;break;}
            at+=1u+n;
            while (at<bytes && image[at]==2)
            {
                n=2u+image[at+2]; memcpy(event,image+at+1,n);
                if (event[0]==0x0e) event[2]=2;
                if (event[0]==0x0f) event[3]=2;
                if (btv_hci_bootstrap_event(&b,event,n,9+records*3)!=1) {ok=0;break;}
                at+=1u+n; ++num;
                if (at<bytes && image[at]==2)
                {
                    static const uint8_t unrelated[]={0xff,2,0x20,0};
                    uint8_t bad_vendor[]={0xff,2,0x19,1};
                    copy=b;
                    if (!b.awaiting || btv_hci_bootstrap_command(&b,command,sizeof command)!=0 ||
                        btv_hci_bootstrap_event(&copy,unrelated,sizeof unrelated,9+records*3)!=0 ||
                        !copy.awaiting) ok=0;
                    if (c==0)
                    {
                        copy=b;
                        CHECK("unexpected matching Intel vendor response fails",
                              btv_hci_bootstrap_event(&copy,bad_vendor,sizeof bad_vendor,9+records*3)<0 &&
                              copy.error==BTV_BOOT_BAD_EVENT);
                        copy=b;
                        btv_hci_bootstrap_tick(&copy,9+records*3+5000);
                        CHECK("missing second Intel event times out",copy.stage==BTV_BOOT_FAILED &&
                              copy.error==BTV_BOOT_TIMEOUT);
                    }
                }
            }
            if (num>1) ++multi;
            ++records;
        }
        CHECK("whole revision image and ordered responses reach patch activation",
              ok && records==cases[c].commands && b.patch_sent==bytes &&
              b.vendor==BTV_VENDOR_INTEL_OLD_EXIT && (c==6 || multi==1));
        free(image);
    }
}

static void intel_firmware_selection(void)
{
    static const uint8_t legacy[] = {0x0e,13,1,0x05,0xfc,0,0x37,0x0b,1,6,2,0,0,0,0};
    static const uint8_t legacy_other[] = {0x0e,13,1,0x05,0xfc,0,0x37,0x13,32,6,4,0,0,0,0};
    static const uint8_t modern[] = {0x0e,31,1,0x05,0xfc,0,
        0x10,4,0x20,0x05,0,1, 0x11,4,0x10,4,0,0, 0x12,4,0,0x37,0x17,0,
        0x1c,1,1, 0x2e,1,0, 0x2f,1,1};
    uint8_t params[28]={0x0e,26,1,0x0d,0xfc,0}, modified[sizeof modern];
    uint8_t image[652]={0}, command[260];
    char name[48];
    btv_hci_bootstrap boot, started, copy;
    btv_intel_sfi plan;
    btv_hci_bootstrap_start(&boot,1,0);
    CHECK("Intel download requires explicit transport support",
          btv_hci_bootstrap_intel_enable_download(&boot) && btv_hci_bootstrap_intel_probe(&boot) &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==4 && btv_hci_bootstrap_sent(&boot,2));
    started=boot;
    CHECK("legacy Intel bootloader requests boot parameters before selecting firmware",
          btv_hci_bootstrap_event(&boot,legacy,sizeof legacy,3)==1 &&
          boot.vendor==BTV_VENDOR_INTEL_PARAMS &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          command[0]==0x0d && command[1]==0xfc && btv_hci_bootstrap_sent(&boot,4));
    copy=boot; params[9]=5;
    CHECK("truncated Intel boot parameters cannot select firmware",
          btv_hci_bootstrap_event(&copy,params,sizeof params-1,5)<0 && copy.stage==BTV_BOOT_FAILED);
    copy=boot; params[26]=1;
    CHECK("unsupported Intel acknowledgement mode fails before firmware transfer",
          btv_hci_bootstrap_event(&copy,params,sizeof params,5)<0 &&
          copy.error==BTV_BOOT_INTEL_FIRMWARE_REQUIRED);
    params[26]=0;
    CHECK("legacy Intel firmware uses the reported device revision",
          btv_hci_bootstrap_event(&boot,params,sizeof params,5)==1 &&
          boot.vendor==BTV_VENDOR_INTEL_NEED_IMAGE && boot.intel_device_revision==5 &&
          btv_hci_intel_firmware_leaf(&boot,name,sizeof name) && strcmp(name,"ibt_11_5_sfi")==0);
    CHECK("Intel firmware aliases resolve only exact upstream mappings",
          strcmp(btv_hci_intel_firmware_alias("ibt_19_32_4_sfi"),"ibt_19_0_4_sfi")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_19_32_4_ddc"),"ibt_19_0_4_ddc")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_0040_1050_sfi"),"ibt_0040_0041_sfi")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_19_32_40_sfi"),"ibt_19_32_40_sfi")==0);
    CHECK("Intel 9260, 22161 and modern firmware aliases use their upstream files",
          strcmp(btv_hci_intel_firmware_alias("ibt_18_0_1_sfi"),"ibt_17_0_1_sfi")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_18_16_1_ddc"),"ibt_17_16_1_ddc")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_20_1_3_sfi"),"ibt_20_0_3_sfi")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_1040_2120_sfi"),"ibt_0040_1020_sfi")==0 &&
          strcmp(btv_hci_intel_firmware_alias("ibt_1040_2120_ddc"),"ibt_0040_1020_ddc")==0);
    strcpy(name,"unchanged");
    CHECK("short Intel firmware name buffer remains unchanged",
          !btv_hci_intel_firmware_leaf(&boot,name,5) && strcmp(name,"unchanged")==0);
    image[10]=1; image[644]=0x0e; image[645]=0xfc; image[646]=5;
    image[647]=0x11; image[648]=0x22; image[649]=0x33; image[650]=0x44;
    copy=boot;
    CHECK("missing Intel image fails before transfer",
          !btv_hci_bootstrap_intel_supply_image(&copy,&plan,NULL,0) &&
          copy.error==BTV_BOOT_FIRMWARE_ERROR && copy.stage==BTV_BOOT_FAILED);
    CHECK("selected Intel image enters the bulk transfer stage",
          btv_hci_bootstrap_intel_supply_image(&boot,&plan,image,sizeof image) &&
          boot.vendor==BTV_VENDOR_INTEL_TRANSFER && plan.boot_param==0x44332211u &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==0 &&
          btv_intel_sfi_command(&plan,command,sizeof command)==132);
    boot=started;
    CHECK("other legacy Intel revisions select by hardware and firmware revisions",
          btv_hci_bootstrap_event(&boot,legacy_other,sizeof legacy_other,3)==1 &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          btv_hci_bootstrap_sent(&boot,4) &&
          btv_hci_bootstrap_event(&boot,params,sizeof params,5)==1 &&
          btv_hci_intel_firmware_leaf(&boot,name,sizeof name) && strcmp(name,"ibt_19_32_4_sfi")==0);
    boot=started;
    CHECK("newer Intel firmware uses both reported top identifiers",
          btv_hci_bootstrap_event(&boot,modern,sizeof modern,3)==1 &&
          boot.vendor==BTV_VENDOR_INTEL_NEED_IMAGE && boot.intel_engine==1 &&
          btv_hci_intel_firmware_leaf(&boot,name,sizeof name) && strcmp(name,"ibt_0152_0041_sfi")==0);
    memcpy(modified,modern,sizeof modified); modified[32]=2; boot=started;
    CHECK("unknown Intel authentication engine cannot select a firmware image",
          btv_hci_bootstrap_event(&boot,modified,sizeof modified,3)<0 &&
          boot.error==BTV_BOOT_INTEL_FIRMWARE_REQUIRED);
    memcpy(modified,modern,sizeof modified); modified[1]=28; boot=started;
    CHECK("missing Intel download fields cannot be guessed",
          btv_hci_bootstrap_event(&boot,modified,sizeof modified-3,3)<0 &&
          boot.error==BTV_BOOT_INTEL_FIRMWARE_REQUIRED);
}

static void intel_bootstrap(void)
{
    static const uint8_t operational[] = {0x0e,13,1,0x05,0xfc,0,0x37,0x0b,1,0x23,0,0,0,0,0};
    static const uint8_t newer[] = {0x0e,13,1,0x05,0xfc,0,
                                    0x12,4,0,0x37,0x17,0, 0x1c,1,3};
    static const uint8_t truncated[] = {0x0e,9,1,0x05,0xfc,0,0x12,4,0,0x37,0x17};
    static const uint8_t duplicate[] = {0x0e,16,1,0x05,0xfc,0,
                                        0x12,4,0,0x37,0x17,0, 0x1c,1,3,0x1c,1,1};
    uint8_t command[260], cold[sizeof operational], newer_cold[sizeof newer];
    btv_hci_bootstrap boot, probe;
    CHECK("known Intel USB IDs are restricted to the Intel vendor",
          btv_hci_intel_usb(0x8087,0x0a2b) && btv_hci_intel_usb(0x8087,0x0029) &&
          btv_hci_intel_usb(0x8087,0x0032) && !btv_hci_intel_usb(0x8087,0x07dc) &&
          !btv_hci_intel_usb(0x1234,0x0029));
    btv_hci_bootstrap_start(&boot,1,0);
    CHECK("Intel probe starts", btv_hci_bootstrap_intel_probe(&boot));
    CHECK("Intel read version requests extended format",
          btv_hci_bootstrap_command(&boot,command,sizeof command)==4 &&
          command[0]==5 && command[1]==0xfc && command[2]==1 && command[3]==0xff &&
          btv_hci_bootstrap_sent(&boot,2));
    probe=boot;
    CHECK("fixed operational image continues with standard version",
          btv_hci_bootstrap_event(&probe,operational,sizeof operational,3)==1 &&
          probe.intel_variant==0x0b && probe.intel_image==3 &&
          btv_hci_bootstrap_command(&probe,command,sizeof command)==3 &&
          command[0]==1 && command[1]==0x10);
    memcpy(cold,operational,sizeof cold); cold[9]=0x06;
    probe=boot;
    CHECK("fixed bootloader stops before standard Reset",
          btv_hci_bootstrap_event(&probe,cold,sizeof cold,3)<0 &&
          probe.error==BTV_BOOT_INTEL_FIRMWARE_REQUIRED && probe.intel_image==1 &&
          btv_hci_bootstrap_command(&probe,command,sizeof command)==0);
    probe=boot;
    CHECK("TLV operational image continues",
          btv_hci_bootstrap_event(&probe,newer,sizeof newer,3)==1 &&
          probe.intel_variant==0x17 && probe.intel_image==3 &&
          probe.vendor==BTV_VENDOR_VERSION);
    memcpy(newer_cold,newer,sizeof newer_cold); newer_cold[14]=1;
    probe=boot;
    CHECK("TLV bootloader stops with a firmware-needed error",
          btv_hci_bootstrap_event(&probe,newer_cold,sizeof newer_cold,3)<0 &&
          probe.error==BTV_BOOT_INTEL_FIRMWARE_REQUIRED && probe.intel_variant==0x17);
    probe=boot;
    CHECK("truncated Intel TLV is rejected",
          btv_hci_bootstrap_event(&probe,truncated,sizeof truncated,3)<0 &&
          probe.error==BTV_BOOT_BAD_EVENT);
    probe=boot;
    CHECK("conflicting Intel image tags are rejected",
          btv_hci_bootstrap_event(&probe,duplicate,sizeof duplicate,3)<0 &&
          probe.error==BTV_BOOT_BAD_EVENT);
}

static void realtek_v2_bootstrap(void)
{
    static const uint8_t version[] = {0x0e,12,1,1,0x10,0,0x0b,0x0b,0,0x0b,0x5d,0,0x52,0x88};
    static const uint8_t rom[] = {0x0e,5,1,0x6d,0xfc,0,1};
    static const uint8_t selector[] = {0x0e,6,1,0x61,0xfc,0,7,0};
    static const uint8_t expected[] = {0x61,0xfc,5,0x10,0xa4,0x0d,0,0xb0};
    btv_hci_bootstrap boot, failed;
    uint8_t command[260], hci, rv;
    uint16_t rev, sub;
    btv_hci_bootstrap_start(&boot, 1, 0);
    CHECK("v2 probe starts", btv_hci_bootstrap_vendor_probe(&boot));
    CHECK("v2 version command", btv_hci_bootstrap_command(&boot,command,sizeof command)==3 && btv_hci_bootstrap_sent(&boot,2));
    CHECK("v2 version reply", btv_hci_bootstrap_event(&boot,version,sizeof version,3)==1);
    CHECK("v2 ROM command", btv_hci_bootstrap_command(&boot,command,sizeof command)==3 && btv_hci_bootstrap_sent(&boot,4));
    failed = boot;
    {
        static const uint8_t rejected_rom[] = {0x0e,4,1,0x6d,0xfc,1};
        CHECK("failed ROM query is recorded", btv_hci_bootstrap_event(&failed,rejected_rom,sizeof rejected_rom,5)==1 &&
              !failed.rom_known && failed.rom_status==1);
        CHECK("v2 refuses to guess a ROM after a rejected query",
              !btv_hci_bootstrap_read_security(&failed) && failed.stage==BTV_BOOT_FAILED &&
              failed.error==BTV_BOOT_CONTROLLER_ERROR);
    }
    failed = boot;
    {
        static const uint8_t short_rom[] = {0x0e,4,1,0x6d,0xfc,0};
        CHECK("truncated ROM reply is recorded", btv_hci_bootstrap_event(&failed,short_rom,sizeof short_rom,5)==1 &&
              !failed.rom_known);
        CHECK("v2 refuses to guess a ROM from a truncated reply",
              !btv_hci_bootstrap_read_security(&failed) && failed.stage==BTV_BOOT_FAILED &&
              failed.error==BTV_BOOT_BAD_EVENT);
        failed = boot;
        CHECK("legacy controllers retain the ROM-zero fallback",
              btv_hci_bootstrap_event(&failed,short_rom,sizeof short_rom,5)==1 &&
              btv_hci_bootstrap_needs_patch(&failed,&hci,&rev,&sub,&rv) && rv==0);
    }
    CHECK("v2 ROM reply", btv_hci_bootstrap_event(&boot,rom,sizeof rom,5)==1 &&
          btv_hci_bootstrap_needs_patch(&boot,&hci,&rev,&sub,&rv));
    CHECK("v2 security query starts", btv_hci_bootstrap_read_security(&boot));
    CHECK("v2 security query is encoded exactly",
          btv_hci_bootstrap_command(&boot,command,sizeof command)==sizeof expected &&
          memcmp(command,expected,sizeof expected)==0 && btv_hci_bootstrap_sent(&boot,6));
    failed = boot;
    {
        uint8_t rejected[] = {0x0e,6,1,0x61,0xfc,1,0,0};
        CHECK("failed v2 security query stops boot instead of guessing a selector",
              btv_hci_bootstrap_event(&failed,rejected,sizeof rejected,7)<0 &&
              failed.stage==BTV_BOOT_FAILED && failed.error==BTV_BOOT_CONTROLLER_ERROR);
    }
    failed = boot;
    {
        uint8_t short_reply[] = {0x0e,5,1,0x61,0xfc,0,7};
        CHECK("truncated v2 selector reply stops boot",
              btv_hci_bootstrap_event(&failed,short_reply,sizeof short_reply,7)<0 &&
              failed.stage==BTV_BOOT_FAILED && failed.error==BTV_BOOT_BAD_EVENT);
    }
    CHECK("v2 selector reaches the firmware provider",
          btv_hci_bootstrap_event(&boot,selector,sizeof selector,7)==1 && boot.security_checked &&
          boot.security_id==7 && btv_hci_bootstrap_needs_patch(&boot,&hci,&rev,&sub,&rv));
    {
        static const uint8_t patch[] = {1,2,3};
        failed = boot;
        btv_hci_bootstrap_patch(&failed, patch, sizeof patch);
        btv_hci_bootstrap_tick(&failed, 5007);
        CHECK("long-patch allowance retains the inactivity timeout",
              failed.stage == BTV_BOOT_FAILED && failed.error == BTV_BOOT_TIMEOUT);
        failed = boot;
        btv_hci_bootstrap_patch(&failed, patch, sizeof patch);
        CHECK("v2 fragment starts", btv_hci_bootstrap_command(&failed,command,sizeof command)==7 &&
              btv_hci_bootstrap_sent(&failed,8));
        {
            static const uint8_t incomplete[] = {0x0e,4,1,0x20,0xfc,0};
            CHECK("missing fragment index cannot advance the download",
                  btv_hci_bootstrap_event(&failed,incomplete,sizeof incomplete,9)<0 &&
                  failed.stage==BTV_BOOT_FAILED && failed.error==BTV_BOOT_BAD_EVENT);
        }
        failed = boot;
        btv_hci_bootstrap_patch(&failed, patch, sizeof patch);
        (void)btv_hci_bootstrap_command(&failed,command,sizeof command);
        (void)btv_hci_bootstrap_sent(&failed,8);
        {
            static const uint8_t missing_status[] = {0x0e,3,1,0x20,0xfc};
            CHECK("missing fragment status cannot be mistaken for success",
                  btv_hci_bootstrap_event(&failed,missing_status,sizeof missing_status,9)<0 &&
                  failed.stage==BTV_BOOT_FAILED && failed.error==BTV_BOOT_BAD_EVENT);
        }
        failed = boot;
        btv_hci_bootstrap_patch(&failed, patch, sizeof patch);
        (void)btv_hci_bootstrap_command(&failed,command,sizeof command);
        (void)btv_hci_bootstrap_sent(&failed,8);
        {
            static const uint8_t rejected[] = {0x0e,5,1,0x20,0xfc,1,0x80};
            CHECK("controller fragment rejection stops the download",
                  btv_hci_bootstrap_event(&failed,rejected,sizeof rejected,9)<0 &&
                  failed.stage==BTV_BOOT_FAILED && failed.error==BTV_BOOT_CONTROLLER_ERROR);
        }
    }
}

/* Service_USB records for a conventional HCI interface, optionally with
 * a zero-bandwidth voice alternate. No physical controller is needed. */
static void usb_checks(void)
{
    static const uint8_t config[] = {
        9, 2, 39, 0, 1, 1, 0, 0x80, 50,
        9, 4, 0, 0, 3, 0xe0, 1, 1, 0,
        7, 5, 0x81, 3, 16, 0, 1,
        7, 5, 0x82, 2, 64, 0, 0,
        7, 5, 0x02, 2, 64, 0, 0
    };
    static const uint8_t voice[] = {
        9, 4, 1, 0, 2, 0xe0, 1, 1, 0,
        7, 5, 0x83, 1, 0, 0, 1,
        7, 5, 0x03, 1, 0, 0, 1
    };
    uint8_t record[160] = {0};
    uint8_t *dev = record + 32, *cfg = dev + 18;
    btv_usb_device result, unchanged;
    btv_usb_endpoints ep;
    size_t bytes = 32 + 18 + sizeof config;
    record[0] = (uint8_t)bytes; record[2] = 32;
    memcpy(record + 4, "USB123", 7);
    record[24] = 1; record[25] = 2; record[28] = 2;
    dev[0] = 18; dev[1] = 1; dev[4] = 0xe0; dev[5] = 1; dev[6] = 1;
    dev[8] = 0x57; dev[9] = 0x23; dev[10] = 4; dev[11] = 6;
    memcpy(cfg, config, sizeof config);
    memset(&result, 0, sizeof result);
    CHECK("HCI-only controller is accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    CHECK("HCI endpoints retained without SCO", result.endpoints.event_in == 0x81 &&
          result.endpoints.acl_in == 0x82 && result.endpoints.acl_out == 2 &&
          result.endpoints.sco_in == 0 && result.endpoints.sco_out == 0);
    record[28]=BTV_USB_SPEED_HIGH;
    cfg[29]=0; cfg[30]=2; cfg[36]=0; cfg[37]=2;
    CHECK("high-speed Bluetooth HCI data endpoints are accepted",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_READY &&
          result.speed==BTV_USB_SPEED_HIGH && result.endpoints.acl_in_packet==512 &&
          result.endpoints.acl_out_packet==512);
    memset(&result,0xa5,sizeof result); unchanged=result;
    CHECK("high-speed SCO alternates remain unsupported and leave output unchanged",
          btv_usb_service_decode(record,bytes,1,&result)==BTV_USB_UNSUPPORTED &&
          memcmp(&result,&unchanged,sizeof result)==0);
    cfg[30]=3;
    CHECK("oversized high-speed bulk packets are rejected",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    cfg[30]=2; cfg[22]=1; cfg[23]=4;
    CHECK("oversized high-speed interrupt packets are rejected",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    cfg[22]=16; cfg[23]=8;
    CHECK("high-bandwidth interrupt multipliers remain unsupported",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    memcpy(cfg,config,sizeof config); record[28]=BTV_USB_SPEED_FULL;
    record[28]=1;
    CHECK("low-speed controllers remain unsupported",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    record[28]=4;
    CHECK("SuperSpeed controllers remain unsupported",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    record[28]=BTV_USB_SPEED_FULL;
    memset(&result, 0xa5, sizeof result); unchanged = result;
    CHECK("missing active voice alternate remains unsupported", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_UNSUPPORTED);
    CHECK("failed selection leaves output untouched", memcmp(&result, &unchanged, sizeof result) == 0);
    dev[4] = dev[5] = dev[6] = 0;
    CHECK("interface-class Bluetooth controller accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    cfg[14] = 0xff;
    CHECK("non-Bluetooth interface not mistaken for controller", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    cfg[14] = 0xe0;
    dev[4] = 0xff;
    CHECK("vendor-specific device class remains unsupported", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    dev[4] = 0xe0; dev[5] = dev[6] = 1;
    memcpy(cfg + sizeof config, voice, sizeof voice);
    bytes += sizeof voice; record[0] = (uint8_t)bytes;
    cfg[2] = (uint8_t)(sizeof config + sizeof voice); cfg[4] = 2;
    CHECK("existing dual-mode adapter still accepted", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY);
    CHECK("zero bandwidth SCO endpoints retained", result.endpoints.sco_in == 0x83 && result.endpoints.sco_out == 3);
    cfg[sizeof config + 4] = 0;
    cfg[2] = (uint8_t)(sizeof config + 9); record[0] = (uint8_t)(32 + 18 + sizeof config + 9);
    CHECK("empty SCO alternate permits HCI", btv_usb_service_decode(record, record[0], 0, &result) == BTV_USB_READY);
    memcpy(cfg + sizeof config, voice, sizeof voice);
    memcpy(cfg + sizeof config + sizeof voice, voice, sizeof voice);
    cfg[sizeof config + sizeof voice + 3] = 1;
    cfg[sizeof config + sizeof voice + 9 + 4] = 9;
    cfg[sizeof config + sizeof voice + 16 + 4] = 9;
    bytes = 32 + 18 + sizeof config + 2 * sizeof voice;
    record[0] = (uint8_t)bytes;
    cfg[2] = (uint8_t)(sizeof config + 2 * sizeof voice); cfg[4] = 2;
    CHECK("valid active voice alternate still accepted", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_READY &&
          result.endpoints.sco_in_packet == 9 && result.endpoints.sco_out_packet == 9);
    cfg[sizeof config + sizeof voice + 16 + 2] = 0x84;
    CHECK("two SCO input endpoints rejected", btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_INVALID);
    cfg[sizeof config + 5] = 0xff;
    CHECK("unrelated interface does not hide HCI", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY &&
          result.endpoints.sco_in == 0 && result.endpoints.sco_out == 0);
    memcpy(cfg, config, sizeof config);
    cfg[18 + 2] = 0x82;
    memset(&ep, 0x5a, sizeof ep);
    CHECK("duplicate HCI endpoint rejected", btv_usb_select(cfg, sizeof config, 0, &ep) == BTV_USB_INVALID);
    CHECK("truncated descriptor rejected", btv_usb_select(config, sizeof config - 1, 0, &ep) == BTV_USB_INVALID);
}

static void bcm_usb_checks(void)
{
    static const uint8_t config[] = {
        9,2,94,0,4,1,0,0x80,50,
        9,4,0,0,3,0xff,1,1,0,
        7,5,0x81,3,16,0,1, 7,5,0x82,2,64,0,0, 7,5,2,2,64,0,0,
        9,4,1,0,2,0xff,1,1,0,
        7,5,0x83,1,0,0,1, 7,5,3,1,0,0,1,
        /* Extra vendor and DFU interfaces found on BCM20702 adapters. */
        9,4,2,0,2,0xff,0xff,0xff,0,
        7,5,0x84,2,32,0,0, 7,5,4,2,32,0,0,
        9,4,3,0,0,0xfe,1,1,0
    };
    uint8_t record[256]={0};
    uint8_t *dev=record+32, *cfg=dev+18;
    size_t bytes=32+18+sizeof config;
    btv_usb_device result, untouched;
    record[0]=(uint8_t)bytes; record[2]=32; memcpy(record+4,"USB23",6);
    record[24]=1; record[25]=3; record[28]=BTV_USB_SPEED_FULL;
    dev[0]=18; dev[1]=1; dev[4]=0xff; dev[5]=dev[6]=1;
    dev[8]=0xb4; dev[9]=0x0b; dev[10]=0x06; dev[11]=0x03;
    memcpy(cfg,config,sizeof config);
    CHECK("known HTC BCM20703 vendor interface is accepted",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_READY &&
          result.endpoints.event_in==0x81 && result.endpoints.acl_in==0x82 &&
          result.endpoints.sco_in==0x83 && result.endpoints.sco_out==3);
    {
        static const uint8_t active[] = {9,4,1,1,2,0xff,1,1,0,
            7,5,0x83,1,9,0,1, 7,5,3,1,9,0,1};
        memcpy(cfg+sizeof config,active,sizeof active);
        bytes+=sizeof active; record[0]=(uint8_t)bytes; cfg[2]=(uint8_t)(sizeof config+sizeof active);
        CHECK("known BCM vendor-class active voice alternate is selectable",
              btv_usb_service_decode(record,bytes,1,&result)==BTV_USB_READY &&
              result.endpoints.sco_in_packet==9 && result.endpoints.sco_out_packet==9);
        bytes-=sizeof active; record[0]=(uint8_t)bytes; cfg[2]=sizeof config;
    }
    dev[8]=0x5c; dev[9]=0x0a; dev[10]=0x10; dev[11]=0x64;
    CHECK("known Broadcom BCM20703 vendor interface is accepted",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_READY);
    {
        static const struct { uint16_t vendor,product; const char *leaf; } ids[]={
            {0x0a5c,0x21e6,"bcm_0a5c_21e6"}, {0x0a5c,0x21e8,"bcm_0a5c_21e8"},
            {0x0b05,0x17cb,"bcm_0b05_17cb"}, {0x0b05,0x17cf,"bcm_0b05_17cf"},
            {0x050d,0x065a,"bcm_050d_065a"}, {0x13d3,0x3404,"bcm_13d3_3404"},
            {0x0a5c,0x22be,"bcm_0a5c_22be"}, {0x19ff,0x0239,"bcm_19ff_0239"}
        };
        unsigned int i; int good=1;
        for (i=0;i<sizeof ids/sizeof ids[0];++i)
        {
            int profile=btv_hci_bcm_usb(ids[i].vendor,ids[i].product);
            dev[8]=(uint8_t)ids[i].vendor; dev[9]=(uint8_t)(ids[i].vendor>>8);
            dev[10]=(uint8_t)ids[i].product; dev[11]=(uint8_t)(ids[i].product>>8);
            if (profile!=(int)i+2 || !btv_hci_bcm_firmware_leaf(profile) ||
                strcmp(btv_hci_bcm_firmware_leaf(profile),ids[i].leaf) ||
                btv_usb_service_decode(record,bytes,0,&result)!=BTV_USB_READY ||
                result.vendor!=ids[i].vendor || result.product!=ids[i].product) good=0;
        }
        CHECK("eight exact BCM20702 vendor layouts select their own firmware names",good);
    }
    {
        static const uint8_t active[] = {9,4,1,1,2,0xe0,1,1,0,
            7,5,0x83,1,17,0,1, 7,5,3,1,17,0,1};
        dev[8]=0xd3; dev[9]=0x13; dev[10]=4; dev[11]=0x34;
        memcpy(cfg+sizeof config,active,sizeof active);
        bytes+=sizeof active; record[0]=(uint8_t)bytes; cfg[2]=(uint8_t)(sizeof config+sizeof active);
        CHECK("BCM20702 accepts a documented standard-class voice alternate",
              btv_usb_service_decode(record,bytes,1,&result)==BTV_USB_READY &&
              result.endpoints.sco_in_packet==17 && result.endpoints.sco_out_packet==17);
        bytes-=sizeof active; record[0]=(uint8_t)bytes; cfg[2]=sizeof config;
    }
    dev[8]=0x5c; dev[9]=0x0a; dev[10]=0x10; dev[11]=0x64;
    dev[10]=0x11;
    memset(&result,0xa5,sizeof result); untouched=result;
    CHECK("unknown vendor-class device is not claimed",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED &&
          memcmp(&result,&untouched,sizeof result)==0);
    dev[10]=0x10; cfg[14]=0xfe;
    CHECK("known identity with wrong interface class is rejected",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_UNSUPPORTED);
    cfg[14]=0xff; cfg[27]=0x81;
    CHECK("known identity with duplicate endpoint is rejected",
          btv_usb_service_decode(record,bytes,0,&result)==BTV_USB_INVALID);
}

static int bcm_complete(btv_hci_bootstrap *boot, uint32_t now, uint16_t opcode, uint8_t status)
{
    uint8_t event[] = {0x0e,4,1,0,0,0};
    event[3]=(uint8_t)opcode; event[4]=(uint8_t)(opcode>>8); event[5]=status;
    return btv_hci_bootstrap_event(boot,event,sizeof event,now);
}

static void bcm_firmware_checks(void)
{
    static const uint8_t version[] = {0x0e,12,1,1,0x10,0,9,1,0,9,15,0,1,0};
    static const uint8_t tiny[] = {0x4c,0xfc,4,1,2,3,4, 0x4e,0xfc,4,0xff,0xff,0xff,0xff};
    uint8_t command[260], broken[sizeof tiny], wrong[sizeof version];
    btv_hci_bootstrap boot, copy;
    uint8_t *image; size_t bytes=0, n, at=0; unsigned int records=0;
    uint32_t now=100;
    CHECK("exact BCM20703 USB identities match",
          btv_hci_bcm_usb(0x0bb4,0x0306) && btv_hci_bcm_usb(0x0a5c,0x6410) &&
          !btv_hci_bcm_usb(0x0bb4,0x0307) && !btv_hci_bcm_usb(0x0a5c,0x6411));
    btv_hci_bootstrap_start(&boot,now,0);
    CHECK("BCM startup begins with reset", btv_hci_bootstrap_bcm_probe(&boot) &&
          btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          command[0]==3 && command[1]==0x0c && btv_hci_bootstrap_sent(&boot,now) &&
          bcm_complete(&boot,++now,0x0c03,0)==1);
    CHECK("BCM checks its actual manufacturer", btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          command[0]==1 && command[1]==0x10 && btv_hci_bootstrap_sent(&boot,now));
    copy=boot; memcpy(wrong,version,sizeof wrong); wrong[10]=0x5d;
    CHECK("wrong manufacturer stops before firmware", btv_hci_bootstrap_event(&copy,wrong,sizeof wrong,now+1)<0 &&
          copy.error==BTV_BOOT_FIRMWARE_ERROR);
    {
        btv_hci_bootstrap custom; uint8_t bcm702[sizeof version];
        btv_hci_bootstrap_start(&custom,now,0);
        CHECK("optional BCM20702 profile starts and checks its actual chip",
              btv_hci_bootstrap_bcm_probe_profile(&custom,3) &&
              btv_hci_bootstrap_sent(&custom,now) && bcm_complete(&custom,now+1,0x0c03,0)==1 &&
              btv_hci_bootstrap_sent(&custom,now+2));
        copy=custom;
        CHECK("wrong Broadcom LMP revision stops before firmware",
              btv_hci_bootstrap_event(&copy,version,sizeof version,now+3)<0 &&
              copy.error==BTV_BOOT_FIRMWARE_ERROR);
        memcpy(bcm702,version,sizeof version); bcm702[12]=0x0e; bcm702[13]=0x22;
        CHECK("matching BCM20702 LMP revision allows its image",
              btv_hci_bootstrap_event(&custom,bcm702,sizeof bcm702,now+3)==1 &&
              custom.vendor==BTV_VENDOR_BCM_NEED_IMAGE);
        btv_hci_bootstrap_start(&copy,now,0);
        CHECK("unknown Broadcom profile is rejected before changing startup",
              !btv_hci_bootstrap_bcm_probe_profile(&copy,99) && copy.vendor==BTV_VENDOR_NONE);
    }
    {
        unsigned int profile; int good = 1;
        for (profile=6; profile<=9; ++profile)
        {
            btv_hci_bootstrap custom, mismatch;
            uint8_t reported[sizeof version];
            btv_hci_bootstrap_start(&custom,now,0);
            if (!btv_hci_bootstrap_bcm_probe_profile(&custom,profile) ||
                !btv_hci_bootstrap_sent(&custom,now) ||
                bcm_complete(&custom,now+1,0x0c03,0)!=1 ||
                !btv_hci_bootstrap_sent(&custom,now+2)) {good=0;continue;}
            memcpy(reported,version,sizeof reported);
            reported[12]=0x0e; reported[13]=profile==9 ? 0x41 : 0x22;
            mismatch=custom; reported[13]=profile==9 ? 0x22 : 0x41;
            if (btv_hci_bootstrap_event(&mismatch,reported,sizeof reported,now+3)>=0 ||
                mismatch.error!=BTV_BOOT_FIRMWARE_ERROR) good=0;
            reported[13]=profile==9 ? 0x41 : 0x22;
            mismatch=custom; reported[10]=0x5d;
            if (btv_hci_bootstrap_event(&mismatch,reported,sizeof reported,now+3)>=0 ||
                mismatch.error!=BTV_BOOT_FIRMWARE_ERROR) good=0;
            reported[10]=0x0f;
            if (btv_hci_bootstrap_event(&custom,reported,sizeof reported,now+3)!=1 ||
                custom.vendor!=BTV_VENDOR_BCM_NEED_IMAGE ||
                !btv_hci_bootstrap_bcm_image(&custom,tiny,sizeof tiny) ||
                custom.vendor!=BTV_VENDOR_BCM_MINI) good=0;
        }
        CHECK("four added Broadcom profiles require the right manufacturer and controller revision",good);
    }
    CHECK("Broadcom manufacturer permits image selection",
          btv_hci_bootstrap_event(&boot,version,sizeof version,++now)==1 &&
          boot.vendor==BTV_VENDOR_BCM_NEED_IMAGE);
    copy=boot; memcpy(broken,tiny,sizeof tiny); broken[2]=0xff;
    CHECK("truncated HCD record rejected before minidriver", !btv_hci_bootstrap_bcm_image(&copy,broken,sizeof broken) &&
          copy.vendor==BTV_VENDOR_BCM_NEED_IMAGE);
    memcpy(broken,tiny,sizeof tiny); broken[7]=0x4c;
    CHECK("missing HCD launch rejected", !btv_hci_bootstrap_bcm_image(&copy,broken,sizeof broken));
    memcpy(broken,tiny,sizeof tiny); broken[0]=0x03;
    CHECK("unexpected HCD opcode rejected", !btv_hci_bootstrap_bcm_image(&copy,broken,sizeof broken));
    CHECK("valid minimal image accepted", btv_hci_bootstrap_bcm_image(&copy,tiny,sizeof tiny));
    CHECK("minidriver sent", btv_hci_bootstrap_command(&copy,command,sizeof command)==3 &&
          command[0]==0x2e && command[1]==0xfc && btv_hci_bootstrap_sent(&copy,now) &&
          bcm_complete(&copy,now+1,0xfc2e,0)==1);
    btv_hci_bootstrap_tick(&copy,now+50);
    CHECK("minidriver waits the complete 50 ms", copy.vendor==BTV_VENDOR_BCM_PAUSE &&
          btv_hci_bootstrap_command(&copy,command,sizeof command)==0);
    btv_hci_bootstrap_tick(&copy,now+51);
    CHECK("firmware starts after 50 ms", copy.vendor==BTV_VENDOR_BCM_DOWNLOAD &&
          btv_hci_bootstrap_command(&copy,command,sizeof command)==7 &&
          memcmp(command,tiny,7)==0 && btv_hci_bootstrap_sent(&copy,now+51));
    CHECK("a refused firmware record stops startup", bcm_complete(&copy,now+52,0xfc4c,1)<0 &&
          copy.error==BTV_BOOT_CONTROLLER_ERROR);
    image=read_fixture("bcm20703_hcd",&bytes);
    CHECK("redistributable BCM20703 image is present", image!=NULL);
    if (image==NULL) return;
    CHECK("complete BCM20703 image validates", btv_hci_bootstrap_bcm_image(&boot,image,bytes));
    n=btv_hci_bootstrap_command(&boot,command,sizeof command);
    if (n!=3 || !btv_hci_bootstrap_sent(&boot,now) || bcm_complete(&boot,++now,0xfc2e,0)!=1)
    { CHECK("full BCM minidriver handshake",0); free(image); return; }
    now+=50; btv_hci_bootstrap_tick(&boot,now);
    while (boot.vendor==BTV_VENDOR_BCM_DOWNLOAD && at<bytes)
    {
        uint16_t opcode; size_t expected;
        n=btv_hci_bootstrap_command(&boot,command,sizeof command);
        expected=3u+image[at+2]; opcode=(uint16_t)(image[at] | (image[at+1]<<8));
        if (n!=expected || memcmp(command,image+at,n)!=0 ||
            !btv_hci_bootstrap_sent(&boot,now) || bcm_complete(&boot,++now,opcode,0)!=1) break;
        at+=n; ++records;
    }
    CHECK("all real HCD commands are sent byte-for-byte and acknowledged",
          at==bytes && records==564 && boot.vendor==BTV_VENDOR_BCM_SETTLE);
    btv_hci_bootstrap_tick(&boot,now+249);
    CHECK("final firmware settle waits 250 ms", boot.vendor==BTV_VENDOR_BCM_SETTLE);
    btv_hci_bootstrap_tick(&boot,now+250);
    CHECK("BCM startup resumes normal reset", boot.vendor==BTV_VENDOR_NONE &&
          boot.patch==NULL && btv_hci_bootstrap_command(&boot,command,sizeof command)==3 &&
          command[0]==3 && command[1]==0x0c);
    free(image);
}

static void composite_usb_checks(void)
{
    /* An unrelated interface 0 precedes a Bluetooth IAD at interfaces 2/3. */
    static const uint8_t config[] = {
        9,2,88,0,3,1,0,0x80,50,
        9,4,0,0,0,0xff,0,0,0,
        8,11,2,2,0xe0,1,1,0,
        9,4,2,0,3,0xe0,1,1,0,
        7,5,0x81,3,16,0,1,
        7,5,0x82,2,64,0,0,
        7,5,0x02,2,64,0,0,
        9,4,3,0,0,0xe0,1,1,0,
        9,4,3,2,2,0xe0,1,1,0,
        7,5,0x83,1,17,0,1,
        7,5,0x03,1,17,0,1
    };
    uint8_t record[160] = {0};
    uint8_t *device = record + 32, *cfg = device + 18;
    size_t bytes = 32 + 18 + sizeof config;
    btv_usb_device result, untouched;
    btv_usb_endpoints ep;
    uint32_t r3, r4;
    char path[128];
    record[0] = (uint8_t)bytes; record[2] = 32;
    memcpy(record + 4, "USB456", 7);
    record[24] = 1; record[25] = 3; record[28] = 2;
    device[0] = 18; device[1] = 1;
    device[4] = 0xef; device[5] = 2; device[6] = 1;
    memcpy(cfg, config, sizeof config);
    CHECK("composite Bluetooth IAD is discovered", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY &&
          result.endpoints.composite && result.endpoints.hci_interface == 2 &&
          result.endpoints.voice_interface == 3 && result.endpoints.acl_in == 0x82);
    CHECK("composite SCO alternate is associated with the same function",
          btv_usb_service_decode(record, bytes, 2, &result) == BTV_USB_READY &&
          result.endpoints.sco_in == 0x83 && result.endpoints.sco_out_packet == 17);
    CHECK("composite HCI control targets its interface",
          btv_usb_command_setup(&result.endpoints, 3, &r3, &r4) && r3 == 0x21 && r4 == 0x00030002);
    CHECK("composite event stream opens the selected interface",
          btv_usb_stream_path(path, sizeof path, result.name, result.endpoints.hci_interface,
                              0, result.endpoints.event_in & 15, BTV_USB_STREAM_INTERRUPT, 4096, 1) &&
          strstr(path, "interface2;alternate0;endpoint1;interrupt") != NULL);
    /* The same composite layout is also valid at high speed for HCI data. */
    record[28] = BTV_USB_SPEED_HIGH;
    cfg[46] = 0; cfg[47] = 2; /* bulk IN: 512 bytes */
    cfg[53] = 0; cfg[54] = 2; /* bulk OUT: 512 bytes */
    CHECK("high-speed composite HCI selects its interface",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY &&
          result.speed == BTV_USB_SPEED_HIGH && result.endpoints.hci_interface == 2 &&
          result.endpoints.acl_in_packet == 512 && result.endpoints.acl_out_packet == 512 &&
          btv_usb_command_setup(&result.endpoints, 3, &r3, &r4) && r3 == 0x21 && r4 == 0x00030002);
    CHECK("high-speed composite SCO stays disabled",
          btv_usb_service_decode(record, bytes, 2, &result) == BTV_USB_UNSUPPORTED);
    record[28] = BTV_USB_SPEED_FULL;
    memcpy(cfg, config, sizeof config);
    memset(&ep, 0, sizeof ep);
    CHECK("standalone HCI control still targets the device",
          btv_usb_command_setup(&ep, 3, &r3, &r4) && r3 == 0x20 && r4 == 0x00030000);
    r3 = 0x55; r4 = 0xaa;
    CHECK("oversized control request leaves setup untouched",
          !btv_usb_command_setup(&ep, 65536u, &r3, &r4) && r3 == 0x55 && r4 == 0xaa);
    memset(&result, 0x5a, sizeof result); untouched = result;
    cfg[21] = 1;
    CHECK("one-interface Bluetooth association is rejected without publishing",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED &&
          memcmp(&result, &untouched, sizeof result) == 0);
    cfg[20] = 255; cfg[21] = 2;
    CHECK("overflowing IAD range is rejected", btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_INVALID);
    memcpy(cfg, config, sizeof config);
    cfg[22] = 0xff;
    CHECK("non-Bluetooth association is not mistaken for a controller",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    memcpy(cfg, config, sizeof config);
    cfg[28] = 4;
    CHECK("HCI interface must agree with its association",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    memcpy(cfg, config, sizeof config);
    cfg[61] = 0xff;
    CHECK("associated voice interface must belong to the Bluetooth function",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_UNSUPPORTED);
    memcpy(cfg, config, sizeof config);
    memcpy(cfg + sizeof config, config + 18, 8);
    cfg[2] = (uint8_t)(sizeof config + 8); record[0] = (uint8_t)(bytes + 8);
    CHECK("ambiguous multiple Bluetooth IADs are rejected",
          btv_usb_service_decode(record, bytes + 8, 0, &result) == BTV_USB_UNSUPPORTED);
    cfg[sizeof config + 4] = 0xff;
    CHECK("overlapping associations for different functions are rejected",
          btv_usb_service_decode(record, bytes + 8, 0, &result) == BTV_USB_INVALID);
}

static void mtk_composite_checks(void)
{
    /* Layout based on the reported 13d3:3610 MT7922: Bluetooth association
     * has three interfaces, with a separate interrupt pair after SCO. This
     * fixture omits the other SCO alternates, which are not used at startup. */
    static const uint8_t config[] = {
        9,2,116,0,3,1,0,0xe0,50,
        8,11,0,3,0xe0,1,1,0,
        9,4,0,0,3,0xe0,1,1,0,
        7,5,0x81,3,16,0,1,
        7,5,0x82,2,0,2,0,
        7,5,0x02,2,0,2,0,
        9,4,1,0,2,0xe0,1,1,0,
        7,5,0x83,1,0,0,1,
        7,5,0x03,1,0,0,1,
        9,4,1,1,2,0xe0,1,1,0,
        7,5,0x83,1,9,0,1,
        7,5,0x03,1,9,0,1,
        9,4,2,0,2,0xe0,1,1,0,
        7,5,0x8a,3,64,0,1,
        7,5,0x0a,3,64,0,1
    };
    uint8_t record[32 + 18 + sizeof config] = {0};
    uint8_t *device = record + 32;
    btv_usb_device result;
    uint32_t r3, r4;
    size_t bytes = sizeof record;
    record[0] = (uint8_t)bytes; record[1] = (uint8_t)(bytes >> 8); record[2] = 32;
    memcpy(record + 4, "USB456", 7);
    record[24] = 1; record[25] = 3; record[28] = BTV_USB_SPEED_HIGH;
    device[0] = 18; device[1] = 1; device[4] = 0xef; device[5] = 2; device[6] = 1;
    device[8] = 0xd3; device[9] = 0x13; device[10] = 0x10; device[11] = 0x36;
    memcpy(device + 18, config, sizeof config);
    CHECK("reported three-interface MediaTek composite is discovered",
          btv_usb_service_decode(record, bytes, 0, &result) == BTV_USB_READY &&
          result.vendor == 0x13d3 && result.product == 0x3610 &&
          btv_mtk_usb(result.vendor, result.product) && result.endpoints.composite &&
          result.endpoints.hci_interface == 0 && result.endpoints.voice_interface == 1);
    CHECK("MediaTek HCI endpoint roles ignore the third interface",
          result.endpoints.event_in == 0x81 && result.endpoints.acl_in == 0x82 &&
          result.endpoints.acl_out == 0x02 && result.endpoints.acl_in_packet == 512 &&
          btv_usb_command_setup(&result.endpoints, 3, &r3, &r4) && r3 == 0x21 && r4 == 0x00030000);
    CHECK("high-speed MediaTek SCO remains gated",
          btv_usb_service_decode(record, bytes, 1, &result) == BTV_USB_UNSUPPORTED);
}

int main(void)
{
    static struct h4_rx p;
    /* Command Complete for Reset, as the Pinebook's controller sends it. */
    static const uint8_t reset_done[] = { 4, 0x0E, 4, 1, 3, 0x0C, 0 };
    static const uint8_t acl[] = { 2, 0x01, 0x20, 5, 0, 1, 2, 3, 4, 5 };
    uint8_t out[300], params[6], status = 9;
    size_t at = 0, n;
    uint16_t op;
    const uint8_t *pp;
    uint8_t pl;
    /* two .hcd records: Write RAM (0xFC4C) with 3 bytes, Launch RAM (0xFC4E) */
    static const uint8_t hcd[] = { 0x4C, 0xFC, 3, 0xAA, 0xBB, 0xCC,
                                   0x4E, 0xFC, 4, 1, 2, 3, 4 };

    h4_rx_init(&p);
    CHECK("an event is one packet", feed(&p, reset_done, sizeof reset_done) == 1);
    CHECK("its type", p.type == H4_EVENT);
    CHECK("its length, header included", p.length == 6);
    CHECK("its bytes", p.buf[0] == 0x0E && p.buf[5] == 0);
    CHECK("an ACL packet", feed(&p, acl, sizeof acl) == 1 && p.type == H4_ACL &&
          p.length == 9 && p.buf[4] == 1);
    CHECK("two in a row", feed(&p, reset_done, 3) == 0 &&
          feed(&p, reset_done + 3, 4) == 1);
    /* a bad type byte is skipped, and the next packet is still found */
    {
        static const uint8_t junk[] = { 0x77, 0x00, 4, 0x0E, 4, 1, 3, 0x0C, 0 };
        h4_rx_init(&p);
        CHECK("junk then a packet", feed(&p, junk, sizeof junk) == 1);
        CHECK("junk was counted", p.dropped == 2);
    }
    /* an event with no payload */
    {
        static const uint8_t bare[] = { 4, 0x05, 0 };
        h4_rx_init(&p);
        CHECK("an empty event", feed(&p, bare, sizeof bare) == 1 && p.length == 2);
    }
    /* an over-long ACL packet is not reported, and the stream goes on */
    {
        uint8_t big[4 + 1 + 1200] = { 2, 0x01, 0x20, 0xB0, 0x04 };
        h4_rx_init(&p);
        CHECK("oversize is dropped", feed(&p, big, sizeof big) == 0 && p.oversize == 1);
        CHECK("and the next one is found", feed(&p, reset_done, sizeof reset_done) == 1);
    }
    /* The maximum ACL payload plus its header exceeds a 16-bit counter. */
    {
        unsigned int length;
        for (length = 65532u; length <= 65535u; ++length)
        {
            uint8_t header[] = { 2, 1, 0x20, (uint8_t)length, (uint8_t)(length >> 8) };
            unsigned int i, packets = 0;
            h4_rx_init(&p);
            packets += feed(&p, header, sizeof header);
            for (i = 0; i < length; ++i)
                packets += h4_rx_byte(&p, (uint8_t)i);
            CHECK("maximum-length ACL is discarded without wrapping",
                  packets == 0 && p.oversize == 1 && p.length == length + 4u);
            CHECK("valid event after maximum ACL is still found",
                  feed(&p, reset_done, sizeof reset_done) == 1 && p.type == H4_EVENT);
        }
    }

    n = h4_command(out, sizeof out, 0x0C03, NULL, 0);
    CHECK("Reset command", n == 4 && out[0] == 1 && out[1] == 3 && out[2] == 0x0C && out[3] == 0);
    n = h4_command(out, 3, 0x0C03, NULL, 0);
    CHECK("no room", n == 0);
    CHECK("completion matches", hci_command_done(reset_done + 1, 6, 0x0C03, &status) && status == 0);
    CHECK("completion for another opcode", !hci_command_done(reset_done + 1, 6, 0x1001, &status));
    {
        static const uint8_t cs[] = { 0x0F, 4, 0x12, 1, 0x2E, 0xFC };
        CHECK("command status", hci_command_done(cs, sizeof cs, 0xFC2E, &status) && status == 0x12);
    }

    CHECK("115200 from 24 MHz", uart_divisor(24000000u, 115200u) == 13);
    CHECK("1.5 Mbaud from 24 MHz", uart_divisor(24000000u, 1500000u) == 1);
    CHECK("never zero", uart_divisor(1000u, 3000000u) == 1);
    bcm_baud_params(params, 1500000u);
    CHECK("baud command parameters", params[0] == 0 && params[1] == 0 &&
          params[2] == 0x60 && params[3] == 0xE3 && params[4] == 0x16 && params[5] == 0);

    CHECK("first record", hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl) && op == 0xFC4C &&
          pl == 3 && pp[0] == 0xAA);
    CHECK("second record", hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl) && op == 0xFC4E && pl == 4);
    CHECK("end of the file", !hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl));
    at = 0;
    CHECK("a record running past the end", !hcd_next(hcd, 5, &at, &op, &pp, &pl));
    CHECK("complete HCD patch accepted", hcd_valid(hcd, sizeof hcd));
    CHECK("empty HCD patch rejected", !hcd_valid(hcd, 0) && !hcd_valid(NULL, sizeof hcd));
    CHECK("partial HCD record rejected", !hcd_valid(hcd, sizeof hcd - 1));
    CHECK("partial HCD header rejected", !hcd_valid(hcd, 7));
    at = (size_t)-1;
    CHECK("out-of-range HCD offset rejected without overflow",
          !hcd_next(hcd, sizeof hcd, &at, &op, &pp, &pl));
    {
        size_t bytes = 0;
        uint8_t *local_patch = read_fixture("BCM4345C5", &bytes);
        if (local_patch != NULL)
        {
            CHECK("locally supplied Pinebook patch has complete records",
                  hcd_valid(local_patch, bytes));
            free(local_patch);
        }
    }
    usb_checks();
    bcm_usb_checks();
    bcm_firmware_checks();
    composite_usb_checks();
    mtk_composite_checks();
    realtek_checks();
    realtek_8723a_checks();
    realtek_v2_checks();
    realtek_v2_bootstrap();
    mediatek_plan_checks();
    mediatek_real_fixture_checks();
    intel_bootstrap();
    intel_old_firmware();
    intel_old_multiple_revisions();
    intel_firmware_selection();
    intel_transfer_checks();
    intel_sfi_checks();
    realtek_fragments(252u, 1u);
    realtek_fragments(252u * 130u + 7u, 1u);
    realtek_fragments(128081u + 6u, 40u);
    return check_summary("uart, usb and firmware");
}
