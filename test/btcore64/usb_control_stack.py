# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
"""Build a host harness from the actual driver, native transport and bridge."""
from pathlib import Path
import sys
base, generated, out = map(Path, sys.argv[1:])
provider = generated.read_text().split('static void begin(void)', 1)[0]
src = (base / 'port/c/native_usb').read_text()
host = (base / 'port/c/host_bridge').read_text()
def part(start, end):
    return src[src.index(start):src.index(end, src.index(start))]
code = (part('static int bulk_output_kind(', 'static int service_connected(') +
        part('static btv_native_usb_ticket *find_ticket(', 'static int find_alternate(') +
        part('int btv_native_usb_submit(', 'static int poll_input(') +
        part('int btv_native_usb_poll(', 'static void ath3k_release(') +
        src[src.index('void btv_native_usb_device_dead('):])
bridge = host[host.index('int btv_host_bridge_submit('):host.index('int btv_host_bridge_cancel(')]
for old,new in [('btv_host_bridge_submit(', 'native_test_bridge_submit('),
                ('btv_host_bridge_usb_control_supported(', 'native_test_bridge_supported('),
                ('btv_host_bridge_usb_control(', 'native_test_bridge_control('),
                ('btv_host_bridge_poll(', 'native_test_bridge_poll(')]:
    bridge=bridge.replace(old,new)
pre = r'''
#include "native_usb.h"
#define USB_STATUS_PENDING 0u
#define USB_STATUS_COMPLETE 1u
#define USB_STATUS_NAK 2u
#define USB_STATUS_STALL 3u
#define USB_STATUS_RETRY 4u
#define USB_STATUS_TIMEOUT 5u
#define USB_STATUS_INACTIVE 6u
static struct fake_device provider_dev;
static struct ugen_softc provider;
static btv_native_usb native_backend;
enum { BRIDGE_NONE, BRIDGE_HOST, BRIDGE_NATIVE, BRIDGE_UART, BRIDGE_RO5 };
static int selected_backend;
static unsigned test_control_reads, test_control_writes, test_hci_commands, test_releases, test_bad;
static uint8_t *orphan_client;
static int supports_control_length(const char *name) { (void)name; return 1; }
static int control_submit_words(const btv_usb_device *device, uint8_t *data, uint32_t r3, uint32_t r4, volatile uint8_t **status) {
    usb_device_request_t req={(uint8_t)r3, (uint16_t)(r4 >> 16)};
    (void)device;
    return async_control_start(&provider,&req,data,status)==NULL;
}
static int control_submit(const btv_usb_device *d,uint8_t *data,uint32_t bytes,volatile uint8_t **status) {
    uint32_t r3,r4;
    if (!btv_usb_command_setup(&d->endpoints,bytes,&r3,&r4)) return 0;
    return control_submit_words(d,data,r3,r4,status);
}
static int control_length(const char *device, volatile uint8_t *status, uint32_t *n) {
    (void)device; return async_control_length(&provider,status,n)==NULL;
}
static int release_control(const char *device, volatile uint8_t *status) {
    (void)device; ++test_releases; return async_control_release(&provider,status)==NULL;
}
static void trace_add(btv_native_usb *t,uint8_t kind,const uint8_t *data,uint32_t n)
{(void)t;(void)kind;(void)data;(void)n;}
static void trace_note(btv_native_usb *t,uint8_t code,uint32_t a,uint32_t b)
{(void)t;(void)code;(void)a;(void)b;}
static int poll_input(btv_native_usb *t,btv_native_usb_ticket *k,btv_host_bridge_completion *c)
{(void)t;(void)k;(void)c;return -99;}
static int poll_output(btv_native_usb *t,btv_native_usb_ticket *k,btv_host_bridge_completion *c)
{(void)t;(void)k;(void)c;return -99;}
static int btv_uart_submit(unsigned k,const uint8_t *d,uint32_t n,uint32_t *t)
{(void)k;(void)d;(void)n;(void)t;return -99;}
static int btv_ro5_submit(unsigned k,const uint8_t *d,uint32_t n,uint32_t *t)
{(void)k;(void)d;(void)n;(void)t;return -99;}
static int btv_uart_poll(uint32_t t,btv_host_bridge_completion *c)
{(void)t;(void)c;return -99;}
static int btv_ro5_poll(uint32_t t,btv_host_bridge_completion *c)
{(void)t;(void)c;return -99;}
static int result_call(uint32_t values[6],uint32_t *e) {(void)values;(void)e;return -99;}
static int bridge_call(uint32_t values[6]) {(void)values;return 0;}
'''
post = r'''
void native_test_setup(void)
{
    memset(&provider,0,sizeof provider);provider.sc_udev=&provider_dev;
    memset(&native_backend,0,sizeof native_backend);native_backend.opened=1;
    native_backend.async_control=1;native_backend.detected=1;
    memcpy(native_backend.device.name,"USB1",5);orphan_client=NULL;
    selected_backend=BRIDGE_NATIVE; scheduled=NULL; transfer_result=USBD_IN_PROGRESS;
    test_control_reads=test_control_writes=test_hci_commands=test_releases=test_bad=0;
}
void native_test_shutdown(void)
{
    usbd_xfer_handle pending[ASYNC_CONTROL_SLOTS]; unsigned i;
    for (i=0;i<ASYNC_CONTROL_SLOTS;i++) pending[i]=provider.control[i].xfer;
    async_control_abort_all(&provider);
    for (i=0;i<ASYNC_CONTROL_SLOTS;i++) if (pending[i]) {
        if (orphan_client) {
            memset(orphan_client,0xa5,4);
            if (!(pending[i]->flags & USBD_NO_COPY)) memcpy(orphan_client,pending[i]->buffer,4);
        }
        pending[i]->callback(pending[i],pending[i]->priv,USBD_IOERROR);
        provider.control[i].xfer=NULL;
        if (orphan_client && (orphan_client[0]!=0xa5 || orphan_client[3]!=0xa5)) ++test_bad;
        orphan_client=NULL;
    }
    scheduled=NULL;selected_backend=BRIDGE_NONE;
}
int native_test_unplug(uint32_t id,btv_host_bridge_completion *out)
{
    btv_native_usb_ticket *ticket=find_ticket(&native_backend,id);
    struct async_control_slot *slot=NULL; unsigned i;
    if (!ticket || !ticket->control_status) return -90;
    for(i=0;i<ASYNC_CONTROL_SLOTS;i++)
        if (&provider.control[i].status==ticket->control_status) {slot=&provider.control[i];break;}
    if (!slot || !slot->scheduled || scheduled!=slot) return -91;
    scheduled=NULL;async_control_begin(NULL,NULL,slot);
    if (!slot->xfer || !(slot->request.bmRequestType & UT_READ)) return -92;
    memset(slot->xfer->buffer,0x42,4);orphan_client=slot->data;
    async_control_abort_all(&provider);
    btv_native_usb_device_dead(&native_backend,0x79,0,NULL);
    return native_test_bridge_poll(id,out);
}
int native_test_complete(uint32_t id,const uint8_t *data,uint32_t bytes,int fail,
                         btv_host_bridge_completion *out)
{
    btv_native_usb_ticket *ticket=find_ticket(&native_backend,id);
    struct async_control_slot *slot=NULL; usbd_xfer_handle x; unsigned i;
    if (!ticket || !ticket->control_status) return -90;
    for(i=0;i<ASYNC_CONTROL_SLOTS;i++)
        if (&provider.control[i].status==ticket->control_status) {slot=&provider.control[i];break;}
    if (!slot) return -91;
    if (slot->scheduled) {
        if (scheduled!=slot) return -92;
        scheduled=NULL;async_control_begin(NULL,NULL,slot);
    }
    x=slot->xfer;if (!x) return -93;
    if (ticket->kind==BTV_HOST_BRIDGE_COMMAND) { ++test_hci_commands;bytes=ticket->limit; }
    else if (ticket->kind==BTV_HOST_BRIDGE_CONTROL_IN) ++test_control_reads;
    else if (ticket->kind==BTV_HOST_BRIDGE_CONTROL_OUT) ++test_control_writes;
    else return -94;
    if (slot->request.bmRequestType & UT_READ) {
        if (bytes>ticket->limit || (bytes && !data)) return -95;
        if (bytes) memcpy(x->buffer,data,bytes);
    } else if (ticket->limit && memcmp(x->buffer,ticket->data,ticket->limit)) ++test_bad;
    x->actlen=bytes;
    x->callback(x,x->priv,fail?USBD_STALLED:USBD_NORMAL_COMPLETION);
    return native_test_bridge_poll(id,out);
}
int native_test_counts(unsigned *reads,unsigned *writes,unsigned *commands,unsigned *releases)
{
    *reads=test_control_reads;*writes=test_control_writes;
    *commands=test_hci_commands;*releases=test_releases;
    return test_bad==0;
}
'''
out.write_text(provider + pre + code + bridge + post)
