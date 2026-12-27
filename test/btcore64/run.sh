#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Copyright (C) RISC OS Technologies 2026
# The 64-bit core's host suites, built against bv70's sources (port/c), with
# the 10-line check.c harness.  Run: sh test/btcore64/run.sh
set -eu
cd "$(dirname "$0")"; T=$PWD; B=$(cd ../.. && pwd); O=${TMPDIR:-/tmp}/bv70-tests; mkdir -p $O
[ -d $B/build/include ] || { echo "build the module first (scripts/build-module70.sh)"; exit 1; }
src(){ for f in "$@"; do printf -- "-x c $B/port/c/%s " $f; done; }
CF="-funsigned-char -g -w -I$B/build/include -I$T"
run(){ name=$1; shift; t=$1; shift; gcc $CF $t $(src "$@") -x c $T/check.c -o $O/$name ${TEST_LINK_FLAGS:-}; if $O/$name > $O/$name.log; then grep -E "FAIL|checks|passed|skipped" $O/$name.log; else cat $O/$name.log; return 1; fi; }
TEST_LINK_FLAGS='-Wl,--wrap=btc_le_send,--wrap=btc_command_queue' run lesc "-x c $T/lesc.c" bt_core bt_reconnect bt_l2cap bt_le le_crypto p256 hid_input hid_report hid_extras hid_pad hci_bootstrap hci_stream hci_frame hci_version
run a2dp "-x c $T/a2dp.c" bt_core bt_reconnect bt_l2cap bt_a2dp avrcp bt_profiles bt_sdp_server hid_input bt_hid bt_sdpc hid_sdp hid_report hid_extras hid_pad sdp_data sbc_encoder sound_ring hci_bootstrap hci_stream hci_frame hci_version bt_info
CF="$CF -DBTC_TEST_DIRECT_EVENTS" run checks "-x c $T/checks.c" bt_core bt_reconnect hci_bootstrap hci_stream hci_frame hci_version rtl_firmware
run le "-x c $T/le.c" le_crypto p256
run hidmap "-x c $T/hidmap.c" hid_report hid_input
run hidx "-x c $T/hidx.c" bt_sdpc hid_sdp hid_extras hid_pad sdp_data
run hid "-x c $T/hid.c" hid_input
run feel "-x c $T/feel.c" hid_input
run pure "$(for f in $T/pure.c $T/test_*.c; do printf -- '-x c %s ' $f; done)" hci_inquiry hci_pairing hci_security hci_frame l2cap_signal l2cap_channel l2cap_dispatch acl_transmit acl_receive acl_link sdp_query sdp_record sdp_data sdp_session
run sbc "-x c $T/sbc.c" sbc_encoder
run uart "-x c $T/uart.c" btuartcalc usb_transport usb_service usb_stream_path rtl_firmware hci_bootstrap hci_frame hci_version
run mtk-start "-x c $T/mtk_start.c" hci_bootstrap hci_frame hci_version
run ath3k "-x c $T/ath3k.c" ath3k_boot usb_service usb_transport

# Exercise the real native trace writer, including ring-slot reuse.
python3 - "$B" "$O/trace-privacy.c" <<'PYTEST'
from pathlib import Path
import sys
src = (Path(sys.argv[1]) / 'port/c/native_usb').read_text()
start = src.index('static void trace_add(')
end = src.index('/* Record link lifetimes', start)
pre = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "native_usb.h"
'''
post = r'''
static btv_native_usb device;
static void check(uint8_t kind, uint8_t event, uint32_t length, uint32_t expected)
{
    uint8_t bytes[64]; unsigned i; btv_native_usb_trace *entry;
    for (i=0;i<sizeof bytes;++i) bytes[i]=(uint8_t)(0x40+i);
    bytes[0]=event;
    trace_add(&device,kind,bytes,length);
    entry=&device.trace[device.trace_sequence % BTV_NATIVE_USB_TRACE];
    assert(entry->length==length && entry->captured==expected && entry->kind==kind);
    for(i=0;i<expected;++i) assert(entry->data[i]==bytes[i]);
    for(i=expected;i<BTV_NATIVE_USB_TRACE_BYTES;++i) assert(entry->data[i]==0);
}
int main(void)
{
    unsigned i;
    memset(&device,0xa5,sizeof device); device.trace_sequence=0;
    check(1,0x0e,64,5); check(1,0x0f,64,6); check(1,0x3e,64,3);
    check(1,0x18,64,2); check(1,0x0e,2,2); check(1,0,0,0);
    check(2,0x42,64,4); check(3,0x42,64,4); check(4,0x19,64,3);
    check(5,0x90,9,9); check(9,0x42,64,0);
    for(i=0;i<60;++i) check(3,0x42,64,4);
    puts("native USB traces retain headers only, including after ring reuse");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre + src[start:end] + post)
PYTEST
gcc $CF -std=c99 "$O/trace-privacy.c" -o "$O/trace-privacy"
"$O/trace-privacy"

python3 "$T/ath3k_native.py" "$B" "$O/ath3k-native.c"
gcc $CF -std=c99 "$O/ath3k-native.c" $(src ath3k_boot usb_service usb_transport usb_stream_path) -o "$O/ath3k-native"
"$O/ath3k-native"

# Check the actual module capability gate as well as the identity table.
python3 - "$B" "$O/mtk-probe.c" <<'PYTEST'
from pathlib import Path
import sys
source = (Path(sys.argv[1]) / 'port/c/module_core').read_text()
probe = source[source.index('static int mtk_usb_probe(void)'):source.index('static const uint8_t *intel_firmware_load', source.index('static int mtk_usb_probe(void)'))]
pre = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "hci_bootstrap.h"
typedef struct { uint16_t vendor, product; } btv_host_bridge_info;
static uint16_t vid, pid;
static int inspected=1, capability=1, capability_calls, notes;
static int btv_host_bridge_inspect(btv_host_bridge_info *info)
{ info->vendor=vid; info->product=pid; return inspected; }
static int btv_host_bridge_usb_control_supported(void)
{ ++capability_calls; return capability; }
static void btv_host_bridge_note(const char *a, const char *b)
{ assert(a && b); ++notes; }
'''
post = r'''
int main(void) {
    static const uint16_t ids[][2]={{0x04ca,0x38e4},{0x0e8d,0x0616},
        {0x13d3,0x3567},{0x13d3,0x3585},{0x13d3,0x3605},
        {0x13d3,0x3606},{0x13d3,0x3607},{0x13d3,0x3610},
        {0x13d3,0x3614},{0x13d3,0x3615}};
    unsigned i;
    for(i=0;i<sizeof ids/sizeof ids[0];++i) {
        vid=ids[i][0]; pid=ids[i][1]; capability=1; assert(mtk_usb_probe());
        capability=0; assert(!mtk_usb_probe() && notes==(int)i+1);
    }
    capability=1; inspected=0; capability_calls=0; assert(!mtk_usb_probe() && !capability_calls && notes==10);
    inspected=1; vid=0x13d3; pid=0x3611; assert(!mtk_usb_probe() && !capability_calls);
    puts("MediaTek identities remain gated by safe control-read capability");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre + probe + post)
PYTEST
gcc $CF -std=c99 "$O/mtk-probe.c" $(src hci_bootstrap hci_frame hci_version) -o "$O/mtk-probe"
"$O/mtk-probe"

# Exercise the actual Pi firmware startup cases without touching registers.
python3 - "$B" "$O/ro5_boot_cases.h" <<'PYTEST'
from pathlib import Path
import sys
source = (Path(sys.argv[1]) / 'port/c/ro5_bridge').read_text()
start = source.index('    case RB_RESET_WAIT:')
end = source.index('    case RB_VERSION_WAIT:', start)
Path(sys.argv[2]).write_text(source[start:end])
PYTEST
gcc $CF -I"$O" -x c "$T/ro5_boot.c" $(src btuartcalc) -x c "$T/check.c" -o "$O/ro5-boot"
"$O/ro5-boot"

# Compile the actual discovery/selection functions with fake service records.
# Their surrounding platform calls use ARM SWIs and cannot run on the host.
python3 - "$B" "$O/selection.c" <<'PYTEST'
from pathlib import Path
import sys
base = Path(sys.argv[1])
usb=(base / 'port/c/native_usb').read_text()
host=(base / 'port/c/host_bridge').read_text()
usb=usb[usb.index('/* Startup fallback excludes'):usb.index('int btv_native_usb_submit(')]
host=host[host.index('int btv_host_bridge_inspect('):host.index('int btv_host_bridge_voice(')]
pre=r'''
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "native_usb.h"
#include "usb_stream_path.h"
#define EVENT_BUFFER_BYTES 16384u
#define STREAM_BUFFER_BYTES 4096u
#define CLOSE_START 0u
enum bridge_backend { BRIDGE_NONE, BRIDGE_HOST, BRIDGE_NATIVE, BRIDGE_UART, BRIDGE_RO5 };
static enum bridge_backend selected_backend;
static btv_native_usb native_backend;
static unsigned char nodes[3][128];
static int n_nodes, freed, service_ok=1, pine, pi, pine_open, pi_open;
static char opened_paths[16][128];
static int n_opened, n_closed, first_attempts, first_handles, fail_stage, fail_free, usb1_async, usb2_fail;
static int open_handle(const char *path, int output) {
    (void)output;
    if (strstr(path,"USB1") && ++first_attempts == fail_stage) return 0;
    if (strstr(path,"USB2") && usb2_fail) return 0;
    assert(n_opened < 16);
    strcpy(opened_paths[n_opened], path);
    return ++n_opened;
}
static void close_handle(int handle) { if (handle) n_closed++; }
static int devicefs_handle(const char *device, int stream, uint32_t *owner, uint32_t *result) {
    if (!strcmp(device,"USB1") && ++first_handles + 3 == fail_stage) return 0;
    *owner = 1; *result = (uint32_t)stream; return 1;
}
int btv_native_usb_reap(btv_native_usb *t) { (void)t; return 1; }
static int service_connected(uint8_t **out) { *out = n_nodes ? nodes[0] : NULL; return service_ok; }
static int free_service_record(uint8_t *p) { (void)p; freed++; return freed != fail_free; }
static int supports_async_control(const char *name) { return !strcmp(name, "USB2") || (usb1_async && !strcmp(name,"USB1")); }
static int btv_uart_inspect(void) { return pine; }
static int btv_ro5_inspect(void) { return pi; }
static int btv_uart_is_open(void) { return pine_open; }
static int btv_ro5_is_open(void) { return pi_open; }
static int btv_uart_open(void) { return pine_open=1; }
static int btv_ro5_open(void) { return pi_open=1; }
void btv_host_bridge_note(const char *a, const char *b) { (void)a; (void)b; }
static int bridge_call(uint32_t r[6]) { (void)r; return 0; }
static int find_alternate(btv_native_usb *t, uint8_t a, btv_usb_device *d) { (void)t; (void)a; (void)d; return 0; }
'''
post=r'''
static void setup(int count, const char *first, const char *second) {
    const uint8_t config[] = {9,2,39,0,1,1,0,0x80,50, 9,4,0,0,3,0xe0,1,1,0,
        7,5,0x81,3,16,0,1, 7,5,0x82,2,64,0,0, 7,5,2,2,64,0,0};
    int i; const char *names[]={first,second};
    memset(nodes,0,sizeof nodes); n_nodes=count; freed=0; service_ok=1;
    for (i=0;i<count;i++) {
        uint8_t *next=i+1<count ? nodes[i+1] : NULL, *r=nodes[i]+sizeof next, *dev=r+32;
        memcpy(nodes[i],&next,sizeof next); r[0]=32+18+sizeof config; r[2]=32;
        strcpy((char *)r+4,names[i]); r[24]=1; r[25]=(uint8_t)(i+1); r[28]=2;
        dev[0]=18; dev[1]=1; dev[4]=0xe0; dev[5]=1; dev[6]=1; dev[8]=(uint8_t)(i+1);
        memcpy(dev+18,config,sizeof config);
    }
}
static void reset(void) { selected_backend=BRIDGE_NONE; memset(&native_backend,0,sizeof native_backend); btv_native_usb_reset_start_failures(); pine=pi=pine_open=pi_open=0; n_opened=n_closed=first_attempts=first_handles=fail_stage=fail_free=usb1_async=usb2_fail=0; }
int main(void) {
    btv_host_bridge_info info;
    reset(); setup(2,"USB1","USB2");
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE && native_backend.async_control && !strcmp(native_backend.device.name,"USB2") && freed==2);
    reset(); setup(2,"USB2","USB1");
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE && !strcmp(native_backend.device.name,"USB2") && freed==2);
    reset(); setup(1,"USB1",NULL); pine=1;
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_UART && info.result==BTV_HOST_BRIDGE_OK && freed==1);
    reset(); setup(1,"USB1",NULL); pi=1;
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_RO5 && info.result==BTV_HOST_BRIDGE_OK);
    reset(); setup(1,"USB1",NULL);
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE && (int32_t)info.result==BTV_HOST_BRIDGE_UNSUPPORTED && freed==1);
    reset(); setup(1,"USB2",NULL); pine=1;
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE && info.result==BTV_HOST_BRIDGE_OK);
    reset(); setup(0,NULL,NULL); pi=1;
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_RO5);
    reset(); setup(1,"USB1",NULL); assert(btv_host_bridge_inspect(&info));
    setup(0,NULL,NULL); assert(!btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NONE);
    reset(); setup(1,"USB2",NULL); selected_backend=BRIDGE_NATIVE; native_backend.opened=1; native_backend.async_control=1;
    assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE && freed==0);
    reset(); setup(1,"USB2",NULL);
    {
        uint8_t *r=nodes[0]+sizeof(uint8_t *), *cfg=r+32+18;
        r[28]=BTV_USB_SPEED_HIGH; cfg[29]=0; cfg[30]=2; cfg[36]=0; cfg[37]=2;
        assert(btv_host_bridge_inspect(&info) && native_backend.device.speed==BTV_USB_SPEED_HIGH);
        n_opened=0; assert(btv_native_usb_open(&native_backend) && n_opened==3);
        assert(btv_native_usb_voice(&native_backend,1)==BTV_HOST_BRIDGE_UNSUPPORTED);
        assert(btv_native_usb_voice(&native_backend,0)==BTV_HOST_BRIDGE_OK);
    }
    reset(); setup(1,"USB2",NULL);
    {
        uint8_t *r=nodes[0]+sizeof(uint8_t *), *dev=r+32, *cfg=dev+18;
        dev[4]=0xff; dev[8]=0xb4; dev[9]=0x0b; dev[10]=6; dev[11]=3; cfg[14]=0xff;
        assert(btv_host_bridge_inspect(&info) && info.vendor==0x0bb4 && info.product==0x0306);
        n_opened=0; assert(btv_native_usb_open(&native_backend) && n_opened==3);
    }
    reset(); setup(1,"USB2",NULL); assert(btv_host_bridge_inspect(&info));
    native_backend.device.endpoints.hci_interface = 2;
    native_backend.device.endpoints.composite = 1;
    n_opened=0;
    assert(btv_native_usb_open(&native_backend) && n_opened==3);
    assert(strstr(opened_paths[0], "interface2;alternate0;endpoint1;interrupt") &&
           strstr(opened_paths[1], "interface2;alternate0;endpoint2;bulk") &&
           strstr(opened_paths[2], "interface2;alternate0;endpoint2;bulk"));
    {
        int stage;
        for (stage=1; stage<=6; stage++) {
            reset(); setup(2,"USB1","USB2"); usb1_async=1; fail_stage=stage;
            assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB1"));
            assert(btv_native_usb_open(&native_backend));
            assert(!strcmp(native_backend.device.name,"USB2") && native_backend.opened);
            assert(n_closed == (stage < 4 ? stage-1 : 3));
            assert(n_opened-n_closed == 3 && freed == 4);
            assert(btv_host_bridge_inspect(&info) && info.vendor == 2 && freed == 4);
            assert(strstr(opened_paths[n_opened-3], "USB2") &&
                   strstr(opened_paths[n_opened-2], "USB2") &&
                   strstr(opened_paths[n_opened-1], "USB2"));
        }
        reset(); setup(2,"USB1","USB2"); usb1_async=1; fail_stage=2;
        assert(btv_host_bridge_inspect(&info)); service_ok=0;
        assert(!btv_native_usb_open(&native_backend) && !native_backend.opened &&
               !strcmp(native_backend.device.name,"USB1") && n_opened==n_closed);
        reset(); setup(2,"USB1","USB2"); usb1_async=1; fail_stage=2;
        assert(btv_host_bridge_inspect(&info)); fail_free=3;
        assert(!btv_native_usb_open(&native_backend) && !native_backend.opened &&
               !strcmp(native_backend.device.name,"USB1") && n_opened==n_closed && freed==4);
        reset(); setup(2,"USB1","USB3"); usb1_async=1; fail_stage=2;
        assert(btv_host_bridge_inspect(&info));
        assert(!btv_native_usb_open(&native_backend) && !native_backend.opened &&
               !strcmp(native_backend.device.name,"USB1") && n_opened==n_closed && freed==6);
    }
    {
        uint32_t error=99;
        reset(); setup(2,"USB1","USB3"); usb1_async=1; fail_stage=2; pine=1;
        assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE);
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK && !error &&
               selected_backend==BRIDGE_UART && pine_open && n_opened==n_closed);
        assert(btv_host_bridge_inspect(&info) && info.vendor==0x0a5c);
        reset(); setup(2,"USB1","USB3"); usb1_async=1; fail_stage=2; pi=1;
        assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_NATIVE);
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK && !error &&
               selected_backend==BRIDGE_RO5 && pi_open && n_opened==n_closed);
        assert(btv_host_bridge_inspect(&info) && info.vendor==0x0a5c);
        reset(); setup(2,"USB1","USB3"); usb1_async=1; fail_stage=2;
        assert(btv_host_bridge_inspect(&info));
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_IO_ERROR &&
               selected_backend==BRIDGE_NATIVE && n_opened==n_closed);
    }
    {
        uint32_t error=0;
        reset(); setup(2,"USB1","USB2"); usb1_async=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        assert(!strcmp(native_backend.device.name,"USB1"));
        assert(btv_host_bridge_start_failed() && btv_native_usb_has_exclusions());
        native_backend.opened=0; n_opened=0;
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB2"));
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK && !strcmp(native_backend.device.name,"USB2"));
        /* No third radio: permit the original radio on a later retry. */
        assert(!btv_host_bridge_start_failed() && !btv_native_usb_has_exclusions());
        native_backend.opened=0;
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB1"));

        /* A single adapter remains eligible for its ordinary retry. */
        reset(); setup(1,"USB1",NULL); usb1_async=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        assert(!btv_host_bridge_start_failed() && !btv_native_usb_has_exclusions());
        native_backend.opened=0;
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB1"));

        /* A built-in radio is a valid fallback after USB startup fails. */
        reset(); setup(1,"USB1",NULL); usb1_async=1; pi=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        assert(btv_host_bridge_start_failed()); native_backend.opened=0;
        assert(btv_host_bridge_inspect(&info) && selected_backend==BRIDGE_RO5);
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK && pi_open);
        /* A built-in radio that itself fails must not hide the USB radio. */
        assert(!btv_host_bridge_start_failed() && !btv_native_usb_has_exclusions());

        /* An alternative unplugged after failure must not hide the first. */
        reset(); setup(2,"USB1","USB2"); usb1_async=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        assert(btv_host_bridge_start_failed()); native_backend.opened=0;
        setup(1,"USB1",NULL);
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB1") &&
               !btv_native_usb_has_exclusions());

        /* If the replacement exists but cannot open, retrying may use the
         * original controller rather than repeatedly choosing the busy one. */
        reset(); setup(2,"USB1","USB2"); usb1_async=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        assert(btv_host_bridge_start_failed()); native_backend.opened=0; usb2_fail=1;
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB2"));
        assert(btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_IO_ERROR && !btv_native_usb_has_exclusions());
        assert(btv_host_bridge_inspect(&info) && !strcmp(native_backend.device.name,"USB1"));

        /* A failed service-record release cannot schedule a fallback. */
        reset(); setup(2,"USB1","USB2"); usb1_async=1;
        assert(btv_host_bridge_inspect(&info) && btv_host_bridge_open(&error)==BTV_HOST_BRIDGE_OK);
        fail_free=freed+1;
        assert(!btv_host_bridge_start_failed() && !btv_native_usb_has_exclusions());
    }
    puts("adapter selection, fallback and composite stream opening passed");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre+usb+host+post)
PYTEST
gcc $CF -std=c99 "$O/selection.c" $(src usb_service usb_transport usb_stream_path) -o "$O/selection"
"$O/selection"

# Check the real module pump's fallback decision, including failures after the
# radio is Ready, which must not silently move a live session to another one.
python3 - "$B" "$O/start-fallback.c" <<'PYTEST'
from pathlib import Path
import sys
source=(Path(sys.argv[1])/'port/c/module_core').read_text()
start=source.index('static void pump_body(void)\n{')
end=source.index('    if (core.state == BTC_READY && discoverable_wanted',start)
body=source[start:end]+'}\n'
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
enum { BTC_OFF, BTC_BOOTING, BTC_CONFIGURING, BTC_READY, BTC_FAILED, BTC_STOPPING };
static struct { unsigned int state; } core;
static unsigned int next_state, failures, resets;
static void btm_boot_start(void) {}
static void settings_step(uint32_t n) { (void)n; }
static uint32_t now_ms(void) { return 1; }
static void btc_pump(void *p,uint32_t n) { (void)p; (void)n; core.state=next_state; }
static int btv_host_bridge_start_failed(void) { ++failures; return 1; }
static void btv_host_bridge_reset_start_failures(void) { ++resets; }
'''
post=r'''
int main(void) {
    core.state=BTC_BOOTING; next_state=BTC_FAILED; pump_body(); assert(failures==1 && resets==0);
    core.state=BTC_CONFIGURING; next_state=BTC_FAILED; pump_body(); assert(failures==2);
    core.state=BTC_READY; next_state=BTC_FAILED; pump_body(); assert(failures==2);
    core.state=BTC_STOPPING; next_state=BTC_FAILED; pump_body(); assert(failures==2);
    core.state=BTC_CONFIGURING; next_state=BTC_READY; pump_body(); assert(resets==1);
    core.state=BTC_READY; next_state=BTC_READY; pump_body(); assert(resets==1);
    puts("startup failure fallback excludes only failed startup radios");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre+body+post)
PYTEST
gcc $CF -std=c99 "$O/start-fallback.c" -o "$O/start-fallback"
"$O/start-fallback"

# Exercise the actual native bulk-output state machine with deterministic
# transfer failures. Firmware packets must never be resent after a stall.
python3 - "$B" "$O/bulk-output.c" <<'PYTEST'
from pathlib import Path
import sys
source=(Path(sys.argv[1])/'port/c/native_usb').read_text()
start=source.index('static int bulk_output_kind(')
kind=source[start:source.index('\n}',start)+2]
output=source[source.index('static int poll_output('):source.index('int btv_native_usb_poll(')]
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "native_usb.h"
#define USB_STALLED_ERROR 0x819031u
static int writes, clears, monitors;
static int32_t transfer_status=-1;
static int buffer_space(const char *d, int h, uint32_t *a, uint32_t *f)
{ (void)d; (void)h; *a=0; *f=4096; return 1; }
static int transfer_info(const char *d, int h, uint32_t *c, uint32_t *t, int32_t *s, uint32_t *p)
{ (void)d; (void)h; *c=*t=*p=0; *s=transfer_status; return 1; }
uint32_t btv_native_usb_monitor_output(btv_native_usb *t)
{ (void)t; ++monitors; return USB_STALLED_ERROR; }
static int clear_output_stall(btv_native_usb *t) { (void)t; ++clears; return 1; }
static int gbpb(int h,uint8_t *d,uint32_t n,int out,uint32_t *transferred)
{ (void)h; (void)d; (void)out; ++writes; *transferred=n; return 1; }
static void wake_tx(const char *d,uint32_t h) { (void)d; (void)h; }
static void trace_note(btv_native_usb *t,uint8_t c,uint32_t a,uint32_t b)
{ (void)t; (void)c; (void)a; (void)b; }
static void trace_add(btv_native_usb *t,uint8_t c,const uint8_t *d,uint32_t n)
{ (void)t; (void)c; (void)d; (void)n; }
static int finish_ticket(btv_native_usb_ticket *t,btv_host_bridge_completion *c,uint32_t e,uint32_t n)
{ c->kind=t->kind; c->error=e; c->bytes=n; return BTV_HOST_BRIDGE_OK; }
'''
post=r'''
int main(void) {
    static btv_native_usb transport;
    btv_host_bridge_completion completion;
    btv_native_usb_ticket *first=&transport.tickets[0], *other=&transport.tickets[1];
    memset(&transport,0,sizeof transport); memset(&completion,0,sizeof completion);
    first->id=1; first->kind=BTV_HOST_BRIDGE_FIRMWARE_OUT; first->limit=first->used=4;
    other->id=2; other->kind=BTV_HOST_BRIDGE_ACL_OUT; other->used=4;
    assert(poll_output(&transport,first,&completion)==BTV_HOST_BRIDGE_PENDING && monitors==0);
    other->id=0;
    assert(poll_output(&transport,first,&completion)==BTV_HOST_BRIDGE_OK && completion.error==1);
    assert(monitors==1 && clears==0 && writes==0);
    memset(&transport,0,sizeof transport); memset(&completion,0,sizeof completion);
    writes=clears=monitors=0; first->id=3; first->kind=BTV_HOST_BRIDGE_ACL_OUT;
    first->limit=first->used=4; other->id=4; other->kind=BTV_HOST_BRIDGE_FIRMWARE_OUT; other->used=4;
    assert(poll_output(&transport,first,&completion)==BTV_HOST_BRIDGE_PENDING && monitors==0);
    other->id=0;
    assert(poll_output(&transport,first,&completion)==BTV_HOST_BRIDGE_PENDING);
    assert(monitors==1 && clears==1 && writes==1 && first->used==4);
    transfer_status=1;
    assert(poll_output(&transport,first,&completion)==BTV_HOST_BRIDGE_OK && completion.error==0);
    puts("native firmware bulk transfer retry and serialization passed");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre+kind+'\n'+output+post)
PYTEST
gcc $CF -std=c99 "$O/bulk-output.c" -o "$O/bulk-output"
"$O/bulk-output"

# Exercise the module's actual firmware provider with host file and USB stubs.
python3 - "$B" "$O/vendor-provider.c" <<'PYTEST'
from pathlib import Path
import sys
source=(Path(sys.argv[1])/'port/c/module_core').read_text()
provider=source[source.index('static void release_vendor_patch('):source.index('static int vendor_needs_security(')]
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rtl_firmware.h"
static uint8_t *vendor_patch;
static int usb=1, corrupt, config_reads;
static void btv_host_bridge_note(const char *a,const char *b) { (void)a;(void)b; }
static void file_note(const char *a,const char *b,const char *c,uint32_t d) { (void)a;(void)b;(void)c;(void)d; }
static int btv_host_bridge_is_usb(void) { return usb; }
static uint8_t *read_firmware(const char *leaf,uint32_t *length) {
    char path[160]; FILE *f; long n; uint8_t *p;
    if (strstr(leaf,"config")) ++config_reads;
    snprintf(path,sizeof path,"../../desktop/firmware/%s,ffd",leaf);
    f=fopen(path,"rb"); if (!f) return NULL;
    if (fseek(f,0,SEEK_END) || (n=ftell(f))<0 || fseek(f,0,SEEK_SET)) {fclose(f);return NULL;}
    p=malloc((size_t)n+1); if (!p || fread(p,1,(size_t)n,f)!=(size_t)n) {free(p);fclose(f);return NULL;}
    fclose(f); *length=(uint32_t)n;
    if (corrupt) memset(p,0,(size_t)n);
    return p;
}
'''
post=r'''
int main(void) {
    const uint8_t *image; uint8_t *expected; uint32_t n, bytes;
    image=make_vendor_patch(6,0x000b,0x1200,0,0,&n);
    expected=read_firmware("rtl8723a_fw",&bytes);
    assert(image && expected && n==24548 && n==bytes && !config_reads && !memcmp(image,expected,n));
    free(expected); release_vendor_patch(); assert(!vendor_patch);
    corrupt=1; image=make_vendor_patch(6,0x000b,0x1200,0,0,&n);
    assert(!image && n==UINT32_MAX && !vendor_patch && !config_reads); corrupt=0;
    image=make_vendor_patch(12,0x000a,0x8922,1,0,&n);
    expected=read_firmware("rtl8922au_fw",&bytes);
    assert(image && expected && n==71307 && bytes==71360 && config_reads==1 &&
           !memcmp(image,expected+40,71301));
    free(expected); release_vendor_patch();
    image=make_vendor_patch(12,0x000a,0x8922,1,7,&n);
    assert(!image && n==UINT32_MAX && !vendor_patch);
    image=make_vendor_patch(12,0x000b,0x8922,1,0,&n); assert(!image && n==0);
    usb=0; image=make_vendor_patch(6,0x000b,0x1200,0,0,&n); assert(!image && n==0);
    puts("native firmware provider validates both new Realtek images");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre+provider+post)
PYTEST
gcc $CF -std=c99 "$O/vendor-provider.c" $(src rtl_firmware) -o "$O/vendor-provider"
"$O/vendor-provider"

# Run the real native close/reap and module-finalisation logic with a fake
# USBDriver. Pending control payloads must outlive a bounded close.
python3 - "$B" "$O/native-lifetime.c" <<'PYTEST'
from pathlib import Path
import sys
base=Path(sys.argv[1])
usb=(base/'port/c/native_usb').read_text()
host=(base/'port/c/host_bridge').read_text()
module=(base/'port/c/module').read_text()
reap=usb[usb.index('int btv_native_usb_reap('):usb.index('static int open_selected(')]
close=usb[usb.index('static int close_links('):]
bridge=host[host.index('int btv_host_bridge_can_unload('):host.index('/* ---- 64-bit core interface additions')]
final=module[module.index('_kernel_oserror *Mod_Final('):module.index('void Mod_Service(')]
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "native_usb.h"
#define CLOSE_START 0u
#define CLOSE_CONTROL 1u
#define CLOSE_EVENT 2u
#define CLOSE_STREAMS 3u
#define CLOSE_CONTROL_CS 100u
#define CLOSE_DISCONNECT_CS 300u
#define USB_STATUS_PENDING 0u
#define USB_STATUS_COMPLETE 1u
#define USB_STATUS_NAK 2u
#define USB_STATUS_STALL 3u
#define USB_STATUS_RETRY 4u
#define USB_STATUS_TIMEOUT 5u
#define USB_STATUS_INACTIVE 6u
static btv_native_usb native_backend;
static uint32_t fake_time;
static int closed, releases, fail_release, submissions, final_calls, enumerations;
static void ath3k_release(btv_native_usb *t) { (void)t; }
static volatile uint8_t disconnect_status;
static int service_connected(uint8_t **p) {++enumerations;*p=NULL;return 0;}
static int free_service_record(uint8_t *p) {(void)p;return 1;}
static int supports_async_control(const char *p) {(void)p;return 1;}
static void trace_note(btv_native_usb *t,uint8_t c,uint32_t a,uint32_t b)
{ (void)t;(void)c;(void)a;(void)b; }
static int release_control(const char *d,volatile uint8_t *s)
{ (void)d;(void)s; ++releases; if (fail_release) {--fail_release;return 0;} return 1; }
static int control_submit(const btv_usb_device *d,uint8_t *data,uint32_t n,volatile uint8_t **s)
{ (void)d; assert(n==6 && data[0]==6); ++submissions; *s=&disconnect_status; return 1; }
static uint32_t centiseconds(void) {return fake_time;}
static int buffer_space(const char *d,int h,uint32_t *a,uint32_t *f)
{(void)d;(void)h;*a=0;*f=1;return 1;}
static int gbpb(int h,uint8_t *d,uint32_t n,int o,uint32_t *x)
{(void)h;(void)d;(void)n;(void)o;*x=0;return 0;}
static void note_event(btv_native_usb *t,const uint8_t *d,uint32_t n)
{(void)t;(void)d;(void)n;}
static void close_handle(int h) {if(h) ++closed;}
int btv_native_usb_voice(btv_native_usb *t,uint8_t alt)
{(void)t;(void)alt;return BTV_HOST_BRIDGE_OK;}
typedef struct {int number;} _kernel_oserror;
static _kernel_oserror busy;
static _kernel_oserror *error_Busy=&busy;
static uint32_t session_handle;
static int btm_final(void) {++final_calls;return 1;}
static void btv_sound_device_sync(void *p,int n) {(void)p;(void)n;}
static int btv_sound_device_registered(void) {return 0;}
static void btv_sound_device_orphan(void) {}
'''
post=r'''
static void setup(void) {
    memset(&native_backend,0,sizeof native_backend);
    strcpy(native_backend.device.name,"USB1");
    native_backend.detected=1; native_backend.opened=1; native_backend.async_control=1;
    native_backend.devicefs_handle=55;
    native_backend.event_handle=1; native_backend.acl_in_handle=2; native_backend.acl_out_handle=3;
    fake_time=0; closed=releases=fail_release=submissions=final_calls=enumerations=0; disconnect_status=0;
}
int main(void) {
    static volatile uint8_t status;
    btv_native_usb_ticket *ticket; uint8_t snapshot[6]; unsigned int i;
    setup(); status=USB_STATUS_PENDING; ticket=&native_backend.tickets[0];
    ticket->id=1;ticket->kind=BTV_HOST_BRIDGE_COMMAND;ticket->limit=4;
    ticket->control_status=&status; memcpy(ticket->data,"keep",4);
    for(i=0;i<399;i++) assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_PENDING);
    assert(!memcmp(ticket->data,"keep",4) && !releases && !closed);
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_OK && !native_backend.opened &&
           native_backend.quarantined && native_backend.devicefs_handle==55 &&
           closed==3 && ticket->id==1 && !memcmp(ticket->data,"keep",4));
    assert(!btv_native_usb_reap(&native_backend) && !btv_host_bridge_can_unload());
    assert(!btv_native_usb_inspect(&native_backend) && !enumerations && !memcmp(ticket->data,"keep",4));
    assert(Mod_Final(0,0,NULL)==error_Busy && final_calls==0 && !memcmp(ticket->data,"keep",4));
    status=USB_STATUS_COMPLETE; fail_release=1;
    assert(!btv_native_usb_reap(&native_backend) && ticket->id==1 && !memcmp(ticket->data,"keep",4));
    assert(btv_native_usb_reap(&native_backend) && !native_backend.quarantined &&
           native_backend.devicefs_handle==0 && ticket->id==0 && releases==2);
    assert(Mod_Final(0,0,NULL)==NULL && final_calls==1);
    setup(); native_backend.links[0]=0x42; native_backend.link_open[0]=1;
    native_backend.links[1]=0x43; native_backend.link_open[1]=1;
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_PENDING && submissions==1);
    memcpy(snapshot,native_backend.close_command,sizeof snapshot);
    fake_time=100;
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_OK &&
           native_backend.quarantined && submissions==1 && closed==3 &&
           native_backend.close_status==&disconnect_status && !memcmp(snapshot,native_backend.close_command,sizeof snapshot));
    assert(!btv_host_bridge_can_unload()); disconnect_status=USB_STATUS_COMPLETE;
    assert(btv_host_bridge_can_unload() && !native_backend.close_status && releases==1);
    setup(); native_backend.links[0]=0x42; native_backend.link_open[0]=1;
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_PENDING && submissions==1);
    memcpy(snapshot,native_backend.close_command,sizeof snapshot);
    for(i=1;i<399;i++) assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_PENDING);
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_OK &&
           native_backend.quarantined && native_backend.close_status==&disconnect_status &&
           submissions==1 && !memcmp(snapshot,native_backend.close_command,sizeof snapshot));
    disconnect_status=USB_STATUS_COMPLETE; assert(btv_native_usb_reap(&native_backend));
    setup(); status=USB_STATUS_COMPLETE; fail_release=1;
    native_backend.links[0]=0x42; native_backend.link_open[0]=1;
    disconnect_status=USB_STATUS_COMPLETE;
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_PENDING);
    assert(btv_native_usb_close(&native_backend)==BTV_HOST_BRIDGE_OK && native_backend.quarantined);
    assert(btv_native_usb_reap(&native_backend) && releases==2);
    setup(); native_backend.opened=0;native_backend.quarantined=1;
    native_backend.tickets[0].id=1;native_backend.tickets[0].control_status=(volatile uint8_t *)(uintptr_t)1;
    native_backend.close_status=(volatile uint8_t *)(uintptr_t)1;
    btv_host_bridge_device_dead(0x79,55,"USB2");
    assert(native_backend.quarantined && !native_backend.removed);
    btv_host_bridge_device_dead(0x79,56,NULL);
    assert(native_backend.quarantined && !native_backend.removed);
    btv_host_bridge_device_dead(0x79,55,NULL);
    assert(native_backend.removed && !native_backend.quarantined && !native_backend.close_status &&
           !native_backend.tickets[0].control_status && btv_host_bridge_can_unload());
    setup(); native_backend.opened=0;native_backend.quarantined=1;
    native_backend.tickets[0].control_status=(volatile uint8_t *)(uintptr_t)1;
    btv_host_bridge_device_dead(0x79,0,NULL);
    assert(native_backend.removed && !native_backend.quarantined && btv_host_bridge_can_unload());
    puts("native USB bounded close retains pending control buffers until safe");
    return 0;
}
'''
Path(sys.argv[2]).write_text(pre+reap+close+bridge+final+post)
PYTEST
gcc $CF -std=c99 "$O/native-lifetime.c" $(src usb_service usb_transport) -o "$O/native-lifetime"
"$O/native-lifetime"

# Exercise the recovered driver's actual asynchronous control path on the host.
python3 "$T/usb_control.py" "$B" "$O/usb-control.c"
gcc $CF -std=c99 "$O/usb-control.c" -o "$O/usb-control"
"$O/usb-control"
python3 "$T/usb_control_bridge.py" "$B" "$O/usb-control.c" "$O/usb-control-bridge.c"
gcc $CF -std=c99 "$O/usb-control-bridge.c" -o "$O/usb-control-bridge"
"$O/usb-control-bridge"
# Exercise the core, host bridge, native tickets and USBDriver control code
# together, with only the controller and DeviceFS SWIs simulated.
python3 "$T/usb_control_stack.py" "$B" "$O/usb-control.c" "$O/usb-control-stack.c"
CF="$CF -DBTV_TEST_NATIVE_CONTROL" run native-stack "-x c $T/checks.c -x c $O/usb-control-stack.c" bt_core bt_reconnect hci_bootstrap hci_stream hci_frame hci_version rtl_firmware usb_transport
# Validate the RISC OS variable parser without invoking a host SWI.
python3 "$T/hid_options.py" "$B" "$O/hid-options.c"
gcc $CF -std=c99 "$O/hid-options.c" -o "$O/hid-options"
"$O/hid-options"
