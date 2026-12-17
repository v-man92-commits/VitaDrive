// TinyUSB's MSC class driver (msc_device.c) runs on top of these functions,
// which TinyUSB's own device stack (usbd.c) would normally provide. Here they
// use the Vita's SceUdcd, the same way xerpi's udcd-uvc webcam plugin does:
// VitaDrive registers its own USB driver, and while an image is mounted the
// Vita stops being an MTP device and becomes a USB drive.
//
// Threading: SceUdcd calls back from its own context; those callbacks only
// record what happened and wake the USB thread (ImageDisk's thread running
// tud_task), which calls into TinyUSB. TinyUSB is never entered concurrently.

#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/sysclib.h>
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/udcd.h>
#include "tusb.h"
#include "device/usbd_pvt.h"
#include "device/dcd.h"
#include "vd_usbd.h"
#include "vd_files.h"
#include "vd_log.h"

#define DRIVER_NAME "VITADRIVE"
#define EP_IN  0x81
#define EP_OUT 0x02
#define BOUNCE_SIZE (32 * 1024)   // = CFG_TUD_MSC_EP_BUFSIZE

// ---- descriptors -------------------------------------------------------------
static SceUdcdEndpoint sEndpoints[3] = {
    { USB_ENDPOINT_OUT, 0, 0, 0 },   // control
    { USB_ENDPOINT_IN, 1, 0, 0 },    // bulk in
    { USB_ENDPOINT_OUT, 2, 0, 0 },   // bulk out
};
static SceUdcdInterface sInterface = { -1, 0, 1 };

static SceUdcdStringDescriptor sProduct = { 2 + 2 * 9, USB_DT_STRING, { 'V', 'i', 't', 'a', 'D', 'r', 'i', 'v', 'e' } };
static SceUdcdStringDescriptor sSerial = { 2 + 2 * 12, USB_DT_STRING, { '0', '0', '0', '0', 'V', 'I', 'T', 'A', 'D', 'R', 'V', '1' } };

#define DEVDESC { USB_DT_DEVICE_SIZE, USB_DT_DEVICE, 0x200, 0, 0, 0, 64, 0, 0, 0x100, 0, 2, 3, 1 }
static SceUdcdDeviceDescriptor sDevHi = DEVDESC;
static SceUdcdDeviceDescriptor sDevFull = DEVDESC;   // bcdUSB 0x200 there too (udcd-uvc: the Vita freezes otherwise)

static SceUdcdEndpointDescriptor sEpHi[3] = {
    { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, EP_IN, USB_ENDPOINT_TYPE_BULK, 512, 0, NULL, 0 },
    { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, EP_OUT, USB_ENDPOINT_TYPE_BULK, 512, 0, NULL, 0 },
    { 0 },
};
static SceUdcdEndpointDescriptor sEpFull[3] = {
    { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, EP_IN, USB_ENDPOINT_TYPE_BULK, 64, 0, NULL, 0 },
    { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, EP_OUT, USB_ENDPOINT_TYPE_BULK, 64, 0, NULL, 0 },
    { 0 },
};
// mass storage, SCSI transparent, bulk-only transport
static SceUdcdInterfaceDescriptor sItfHi[2] = {
    { USB_DT_INTERFACE_SIZE, USB_DT_INTERFACE, 0, 0, 2, USB_CLASS_MASS_STORAGE, 0x06, 0x50, 0, sEpHi, NULL, 0 },
    { 0 },
};
static SceUdcdInterfaceDescriptor sItfFull[2] = {
    { USB_DT_INTERFACE_SIZE, USB_DT_INTERFACE, 0, 0, 2, USB_CLASS_MASS_STORAGE, 0x06, 0x50, 0, sEpFull, NULL, 0 },
    { 0 },
};
static SceUdcdInterfaceSettings sSettingsHi[1] = { { sItfHi, 0, 1 } };
static SceUdcdInterfaceSettings sSettingsFull[1] = { { sItfFull, 0, 1 } };
#define CONF_TOTAL (USB_DT_CONFIG_SIZE + USB_DT_INTERFACE_SIZE + 2 * USB_DT_ENDPOINT_SIZE)
static SceUdcdConfigDescriptor sConfHi = { USB_DT_CONFIG_SIZE, USB_DT_CONFIG, CONF_TOTAL, 1, 1, 0, 0x80, 250, sSettingsHi, NULL, 0 };
static SceUdcdConfigDescriptor sConfFull = { USB_DT_CONFIG_SIZE, USB_DT_CONFIG, CONF_TOTAL, 1, 1, 0, 0x80, 250, sSettingsFull, NULL, 0 };
static SceUdcdConfiguration sConfigHi = { &sConfHi, sSettingsHi, sItfHi, sEpHi };
static SceUdcdConfiguration sConfigFull = { &sConfFull, sSettingsFull, sItfFull, sEpFull };

// The interface as TinyUSB's mscd_open() expects it (raw bytes)
static const uint8_t sItfBytes[] = {
    9, TUSB_DESC_INTERFACE, 0, 0, 2, TUSB_CLASS_MSC, 0x06, 0x50, 0,
    7, TUSB_DESC_ENDPOINT, EP_IN, TUSB_XFER_BULK, 0x00, 0x02, 0,
    7, TUSB_DESC_ENDPOINT, EP_OUT, TUSB_XFER_BULK, 0x00, 0x02, 0,
};

// ---- state ---------------------------------------------------------------------
enum
{
    EV_IN_DONE = 1, EV_OUT_DONE = 2, EV_ATTACH = 4, EV_DETACH = 8,
    EV_CONTROL = 0x10, EV_DEFERRED = 0x20, EV_STOP = 0x40, EV_ALL = 0x7F
};

static VdUsbStats sStats;
static SceUID sEvf = -1;
static SceUID sInBlock = -1, sOutBlock = -1;
static uint8_t* sInBounce;
static uint8_t* sOutBounce;
static SceUdcdDeviceRequest sInReq, sOutReq, sCtlReq;
static uint8_t sCtlBuf[64] __attribute__((aligned(64)));
static volatile int sInBusy, sOutBusy, sInStalled, sOutStalled;
static volatile int sInRc, sOutRc, sInLen, sOutLen;
static uint8_t* sOutDest;
static uint16_t sOutWant;
static uint32_t sInCmdBytes;
static uint8_t sLastOp;             // SCSI operation of the current command        // data sent to the host for the current command
static uint32_t sLastInLen;         // length of the last IN transfer
static volatile int sZlpPending;    // our own zero-length packet (not TinyUSB's) is on its way           // what TinyUSB asked for (the request may be bigger)
static unsigned sTrace;             // the first USB events are logged one by one
#define TRACE_MAX 400
// the first TRACE_MAX events of a connection go in the main log, every event in the recent-events ring
#define TRACE(...) do { int first_ = sTrace < TRACE_MAX; if (first_) sTrace++; vdtrace(first_, __VA_ARGS__); } while (0)
static volatile int sAttached, sConnected, sRegistered, sStopping, sHighSpeed;

// control requests from SceUdcd's context, handled in the USB thread
#define CTL_QUEUE 8
static tusb_control_request_t sCtlQueue[CTL_QUEUE];
static volatile unsigned sCtlHead, sCtlTail;
// TinyUSB's own deferred completions (dcd_event_xfer_complete)
#define DEF_QUEUE 8
static struct { uint8_t ep; uint32_t len; uint8_t result; } sDefQueue[DEF_QUEUE];
static volatile unsigned sDefHead, sDefTail;

const VdUsbStats* vdusb_stats(void)
{
    sStats.connected = sConnected;
    sStats.configured = sAttached;
    sStats.highSpeed = sHighSpeed;
    return &sStats;
}

// ---- SceUdcd callbacks (not the USB thread) -------------------------------------
static void inDone(SceUdcdDeviceRequest* req)
{
    sInRc = req->returnCode;
    sInLen = req->transmitted;
    ksceKernelSetEventFlag(sEvf, EV_IN_DONE);
}

static void outDone(SceUdcdDeviceRequest* req)
{
    sOutRc = req->returnCode;
    sOutLen = req->transmitted;
    ksceKernelSetEventFlag(sEvf, EV_OUT_DONE);
}

static int queueControl(const SceUdcdEP0DeviceRequest* r)
{
    unsigned next = (sCtlHead + 1) % CTL_QUEUE;
    if (next == sCtlTail)
        return -1;
    tusb_control_request_t* q = &sCtlQueue[sCtlHead];
    q->bmRequestType = r->bmRequestType;
    q->bRequest = r->bRequest;
    q->wValue = r->wValue;
    q->wIndex = r->wIndex;
    q->wLength = r->wLength;
    sCtlHead = next;
    ksceKernelSetEventFlag(sEvf, EV_CONTROL);
    return 0;
}

static int processRequest(int recipient, int arg, SceUdcdEP0DeviceRequest* req, void* user)
{
    (void)recipient; (void)user;
    if (arg < 0)
        return -1;
    if (req->bmRequestType == 0xA1 && req->bRequest == 0xFE)   // GET MAX LUN: one LUN
    {
        sStats.maxLunRequests++;
        sCtlBuf[0] = 0;
        ksceKernelDcacheCleanRange(sCtlBuf, sizeof(sCtlBuf));
        memset(&sCtlReq, 0, sizeof(sCtlReq));
        sCtlReq.endpoint = &sEndpoints[0];
        sCtlReq.data = sCtlBuf;
        sCtlReq.size = 1;
        ksceUdcdReqSend(&sCtlReq);
        return 0;
    }
    if (req->bmRequestType == 0x21 && req->bRequest == 0xFF)   // bulk-only mass storage reset
    {
        sStats.resets++;
        return queueControl(req);
    }
    if (req->bmRequestType == 0x02 && req->bRequest == 0x01 && req->wValue == 0)   // CLEAR_FEATURE(ENDPOINT_HALT)
    {
        sStats.clearHalts++;
        return queueControl(req);
    }
    return 0;   // anything else (SET_INTERFACE etc.): accept, nothing to do
}

static int changeSetting(int interfaceNumber, int alternateSetting, int bus)
{
    (void)interfaceNumber; (void)alternateSetting; (void)bus;
    return 0;
}

static int attach(int usbVersion, void* user)
{
    (void)user;
    sHighSpeed = usbVersion == 2;
    ksceKernelSetEventFlag(sEvf, EV_ATTACH);
    return 0;
}

static void detach(void* user)
{
    (void)user;
    ksceKernelSetEventFlag(sEvf, EV_DETACH);
}

static void configure(int usbVersion, int descCount, SceUdcdInterfaceSettings* settings, void* user)
{
    (void)usbVersion; (void)descCount; (void)settings; (void)user;
}

static int driverStart(int size, void* p, void* user) { (void)size; (void)p; (void)user; return 0; }
static int driverStop(int size, void* p, void* user) { (void)size; (void)p; (void)user; return 0; }

static SceUdcdDriver sDriver = {
    .driverName = DRIVER_NAME,
    .numEndpoints = 3,
    .endpoints = sEndpoints,
    .interface = &sInterface,
    .descriptor_hi = &sDevHi,
    .configuration_hi = &sConfigHi,
    .descriptor = &sDevFull,
    .configuration = &sConfigFull,
    .stringDescriptors = NULL,
    .stringDescriptorProduct = &sProduct,
    .stringDescriptorSerial = &sSerial,
    .processRequest = processRequest,
    .changeSetting = changeSetting,
    .attach = attach,
    .detach = detach,
    .configure = configure,
    .start = driverStart,
    .stop = driverStop,
    .user_data = NULL,
};

// ---- TinyUSB device hooks (USB thread) --------------------------------------------
__attribute__((unused)) static SceUdcdEndpoint* epFor(uint8_t ep)
{
    return (ep & 0x80) ? &sEndpoints[1] : &sEndpoints[2];
}

bool usbd_open_edpt_pair(uint8_t rhport, uint8_t const* desc, uint8_t count, uint8_t type, uint8_t* out, uint8_t* in)
{
    (void)rhport;
    for (int i = 0; i < count; i++)
    {
        const tusb_desc_endpoint_t* d = (const tusb_desc_endpoint_t*)desc;
        if (d->bDescriptorType != TUSB_DESC_ENDPOINT || d->bmAttributes.xfer != type)
            return false;
        if (d->bEndpointAddress & 0x80)
            *in = d->bEndpointAddress;
        else
            *out = d->bEndpointAddress;
        desc += d->bLength;
    }
    return true;
}

bool usbd_edpt_xfer(uint8_t rhport, uint8_t ep, uint8_t* buf, uint16_t len)
{
    (void)rhport;
    if (!sAttached || len > BOUNCE_SIZE)
        return false;
    int r;
    if (ep & 0x80)
    {
        if (sInBusy)
            return false;
        if (len)
            memcpy(sInBounce, buf, len);
        ksceKernelDcacheCleanRange(sInBounce, len ? len : 64);
        memset(&sInReq, 0, sizeof(sInReq));
        sInReq.endpoint = &sEndpoints[1];
        sInReq.data = sInBounce;
        sInReq.attributes = SCE_UDCD_DEVICE_REQUEST_ATTR_PHYCONT;
        sInReq.size = len;
        sInReq.onComplete = inDone;
        sInBusy = 1;
        sLastInLen = len;
        if (!(len == 13 && buf[0] == 'U' && buf[1] == 'S' && buf[2] == 'B' && buf[3] == 'S'))
            sInCmdBytes += len;
        else if (buf[12] != 0)
            vdlog("command %02x failed (status %u, residue %u)", sLastOp, buf[12],
                  buf[8] | (buf[9] << 8) | (buf[10] << 16) | ((unsigned)buf[11] << 24));
        r = ksceUdcdReqSend(&sInReq);
        if (r < 0)
            sInBusy = 0;
        sStats.inXfers++;
        TRACE("IN send %u -> %x", len, r);
    }
    else
    {
        if (sOutBusy)
            return false;
        sOutDest = buf;
        sOutWant = len;
        // Receive requests are made in whole 512-byte packets (a CBW is 31
        // bytes; the host's short packet ends the transfer). Test 04 Dec
        // 07:41: asking for exactly 31 bytes got the host's commands stalled.
        uint32_t size = (len + 511) & ~511u;
        if (size == 0)
            size = 512;
        ksceKernelDcacheInvalidateRange(sOutBounce, size);
        memset(&sOutReq, 0, sizeof(sOutReq));
        sOutReq.endpoint = &sEndpoints[2];
        sOutReq.data = sOutBounce;
        sOutReq.attributes = SCE_UDCD_DEVICE_REQUEST_ATTR_PHYCONT;
        sOutReq.size = size;
        sOutReq.onComplete = outDone;
        sOutBusy = 1;
        r = ksceUdcdReqRecv(&sOutReq);
        if (r < 0)
            sOutBusy = 0;
        sStats.outXfers++;
        TRACE("OUT recv want %u (req %u) -> %x", len, (unsigned)size, r);
    }
    if (r < 0)
    {
        sStats.xferErrors++;
        vdlog("xfer ep %02x len %u failed: %08x", ep, len, r);
    }
    return r >= 0;
}

bool usbd_edpt_busy(uint8_t rhport, uint8_t ep)
{
    (void)rhport;
    return (ep & 0x80) ? sInBusy : sOutBusy;
}

// SceUdcd doesn't tell us when the host clears a halt (CLEAR_FEATURE), and a
// transfer queued behind a stalled endpoint gets cancelled (tests 04 Dec 07:47
// and 07:52). So the IN endpoint is never really stalled. Where TinyUSB would
// stall it (the host asked for more data than the command returns, or the
// command failed before sending any), the data stage is ended the other way
// the BOT spec allows, as Linux's USB gadget does: with a short packet - the
// data's own last packet if it was short, else a zero-length packet - and the
// status follows straight away (TinyUSB's "clear halt" path, like its CXD56
// workaround).
static void queueClearHalt(uint8_t ep)
{
    SceUdcdEP0DeviceRequest req;
    req.bmRequestType = 0x02;
    req.bRequest = 0x01;
    req.wValue = 0;
    req.wIndex = ep;
    req.wLength = 0;
    queueControl(&req);
}

void usbd_edpt_stall(uint8_t rhport, uint8_t ep)
{
    (void)rhport;
    if (ep & 0x80)
    {
        uint32_t mps = sHighSpeed ? 512 : 64;
        sInStalled = 1;     // as far as TinyUSB knows
        if (sInCmdBytes > 0 && (sLastInLen % mps) != 0)
        {
            TRACE("data ended with a short packet: status next (no stall)");
            queueClearHalt(EP_IN);
        }
        else if (!sInBusy)
        {
            memset(&sInReq, 0, sizeof(sInReq));
            sInReq.endpoint = &sEndpoints[1];
            sInReq.data = sInBounce;
            sInReq.attributes = SCE_UDCD_DEVICE_REQUEST_ATTR_PHYCONT;
            sInReq.size = 0;
            sInReq.onComplete = inDone;
            sInBusy = 1;
            sZlpPending = 1;
            int r = ksceUdcdReqSend(&sInReq);
            TRACE("zero-length packet ends the data stage -> %x", r);
            if (r < 0)
            {
                sInBusy = 0;
                sZlpPending = 0;
                queueClearHalt(EP_IN);
            }
        }
        else
            queueClearHalt(EP_IN);
        return;
    }
    sOutStalled = 1;
    sStats.stalls++;
    int r = ksceUdcdStall(&sEndpoints[2]);
    vdlog("stall ep 02 -> %x", r);
}

void usbd_edpt_clear_stall(uint8_t rhport, uint8_t ep)
{
    (void)rhport;
    if (ep & 0x80)
        sInStalled = 0;
    else
        sOutStalled = 0;
}

bool usbd_edpt_stalled(uint8_t rhport, uint8_t ep)
{
    (void)rhport;
    return (ep & 0x80) ? sInStalled : sOutStalled;
}

bool tud_control_xfer(uint8_t rhport, tusb_control_request_t const* request, void* buffer, uint16_t len)
{
    // Only GET MAX LUN sends data, and processRequest answers that itself.
    (void)rhport; (void)request; (void)buffer; (void)len;
    return true;
}

bool tud_control_status(uint8_t rhport, tusb_control_request_t const* request)
{
    // SceUdcd completes the status stage of requests without data itself.
    (void)rhport; (void)request;
    return true;
}

void dcd_event_handler(dcd_event_t const* event, bool in_isr)
{
    (void)in_isr;
    if (event->event_id != DCD_EVENT_XFER_COMPLETE)
        return;
    unsigned next = (sDefHead + 1) % DEF_QUEUE;
    if (next == sDefTail)
        return;
    sDefQueue[sDefHead].ep = event->xfer_complete.ep_addr;
    sDefQueue[sDefHead].len = event->xfer_complete.len;
    sDefQueue[sDefHead].result = event->xfer_complete.result;
    sDefHead = next;
    ksceKernelSetEventFlag(sEvf, EV_DEFERRED);
}

// ---- connection ----------------------------------------------------------------------
extern void tud_mount_cb(void);

static int connectUsb(void)
{
    int r = ksceUdcdDeactivate();
    if (r < 0 && r != (int)SCE_UDCD_ERROR_INVALID_ARGUMENT)
        vdlog("deactivate: %08x", r);
    ksceUdcdStop("USB_MTP_Driver", 0, NULL);
    ksceUdcdStop("USBPSPCommunicationDriver", 0, NULL);
    ksceUdcdStop("USBSerDriver", 0, NULL);
    ksceUdcdStop("USBDeviceControllerDriver", 0, NULL);
    r = ksceUdcdStart("USBDeviceControllerDriver", 0, NULL);
    if (r < 0)
    {
        sStats.lastStartError = r;
        vdlog("start USBDeviceControllerDriver: %08x", r);
        return r;
    }
    r = ksceUdcdStart(DRIVER_NAME, 0, NULL);
    if (r < 0)
    {
        sStats.lastStartError = r;
        vdlog("start " DRIVER_NAME ": %08x", r);
        ksceUdcdStop("USBDeviceControllerDriver", 0, NULL);
        return r;
    }
    r = ksceUdcdActivate(VD_USB_PID);
    sStats.lastActivate = r;
    vdlog("USB drive on (activate %08x)", r);
    if (r < 0)
    {
        ksceUdcdStop(DRIVER_NAME, 0, NULL);
        ksceUdcdStop("USBDeviceControllerDriver", 0, NULL);
        return r;
    }
    sConnected = 1;
    return 0;
}

static void disconnectUsb(void)
{
    if (!sConnected)
        return;
    ksceUdcdDeactivate();
    ksceUdcdStop(DRIVER_NAME, 0, NULL);
    ksceUdcdStop("USBDeviceControllerDriver", 0, NULL);
    // back to the Vita's normal USB (content manager / MTP)
    ksceUdcdStart("USBDeviceControllerDriver", 0, NULL);
    ksceUdcdStart("USB_MTP_Driver", 0, NULL);
    ksceUdcdActivate(0x4E4);
    sConnected = 0;
    sAttached = 0;
    vdlog("USB drive off, MTP back");
}

bool tusb_init(uint8_t rhport, const tusb_rhport_init_t* init)
{
    (void)rhport; (void)init;
    mscd_init();
    return connectUsb() == 0;
}

bool tud_connect(void)
{
    return connectUsb() == 0;
}

bool tud_disconnect(void)
{
    disconnectUsb();
    return true;
}

bool tud_mounted(void)
{
    return sAttached;
}

bool tud_suspended(void)
{
    return false;
}

void vdusb_requestStop(void)
{
    sStopping = 1;
    if (sEvf >= 0)
        ksceKernelSetEventFlag(sEvf, EV_STOP);
}

static void cancelAll(void)
{
    ksceUdcdReqCancelAll(&sEndpoints[1]);
    ksceUdcdReqCancelAll(&sEndpoints[2]);
    ksceUdcdClearFIFO(&sEndpoints[1]);
    ksceUdcdClearFIFO(&sEndpoints[2]);
    sInBusy = sOutBusy = 0;
    sInStalled = sOutStalled = 0;
    sZlpPending = 0;
}

// One round of USB work: waits up to timeout_ms for something to happen and
// hands it to TinyUSB. ImageDisk's USB thread calls this forever.
static SceInt64 sLastOut;   // last OUT transfer (data from the PC)

void tud_task_ext(uint32_t timeout_ms, bool in_isr)
{
    (void)in_isr;
    if (sStopping)
        ksceKernelExitDeleteThread(0);
    // ImageDisk's frame counter (used for "last I/O" times): 10 ticks a second
    static SceInt64 nextTick;
    SceInt64 now = ksceKernelGetSystemTimeWide();
    if (now >= nextTick)
    {
        nextTick = now + 100000;
        vd_frameTick();
    }
    // write out held writes once the PC has paused for 100 ms (vd_files.c)
    if (vdfiles_pending() && now - sLastOut > 100000)
        vdfiles_flush();
    unsigned int bits = 0;
    SceUInt timeout = (timeout_ms > 100 ? 100 : timeout_ms) * 1000;
    int r = ksceKernelWaitEventFlag(sEvf, EV_ALL, SCE_EVENT_WAITOR | SCE_EVENT_WAITCLEAR_PAT, &bits, &timeout);
    if (r < 0)
        return;     // timeout
    if (bits & EV_STOP)
        ksceKernelExitDeleteThread(0);
    if (bits & EV_DETACH)
    {
        sStats.detached++;
        sAttached = 0;
        vdfiles_flush();
        cancelAll();
        mscd_reset(0);
        vdlog("host detached");
    }
    if (bits & EV_ATTACH)
    {
        sStats.attached++;
        sTrace = 0;     // trace the start of every connection
        cancelAll();
        mscd_reset(0);
        sAttached = 1;
        uint16_t n = mscd_open(0, (tusb_desc_interface_t const*)sItfBytes, sizeof(sItfBytes));
        vdlog("host configured us (%s speed), msc open %u", sHighSpeed ? "high" : "full", n);
        tud_mount_cb();
    }
    while (sCtlTail != sCtlHead)
    {
        tusb_control_request_t req = sCtlQueue[sCtlTail];
        TRACE("control %02x %02x value %x index %x", req.bmRequestType, req.bRequest, req.wValue, req.wIndex);
        sCtlTail = (sCtlTail + 1) % CTL_QUEUE;
        if (req.bmRequestType == 0x02)
        {
            uint8_t ep = (req.wIndex & 0x80) ? EP_IN : EP_OUT;
            req.wIndex = ep;
            usbd_edpt_clear_stall(0, ep);     // the host just cleared the halt
        }
        if (sAttached)
            mscd_control_xfer_cb(0, CONTROL_STAGE_SETUP, &req);
    }
    if ((bits & EV_OUT_DONE) && sOutBusy)
    {
        sOutBusy = 0;
        sLastOut = ksceKernelGetSystemTimeWide();
        int len = sOutLen;
        TRACE("OUT done rc %d len %d%s", sOutRc, len,
              len == 31 && sOutBounce[0] == 'U' && sOutBounce[1] == 'S' && sOutBounce[2] == 'B' && sOutBounce[3] == 'C' ? " (CBW)" : "");
        if (len > sOutWant)
            len = sOutWant;
        if (sOutRc == SCE_UDCD_RETCODE_SUCCESS && len >= 0)
        {
            ksceKernelDcacheInvalidateRange(sOutBounce, len ? len : 64);
            if (len)
                memcpy(sOutDest, sOutBounce, len);
            if (len == 31 && sOutBounce[0] == 'U' && sOutBounce[1] == 'S' && sOutBounce[2] == 'B' && sOutBounce[3] == 'C')
            {
                sInCmdBytes = 0;    // a new command
                sLastOp = sOutBounce[15];
                // Any command but a read or write (sync cache, eject, test unit
                // ready, ...) gets the held writes on the card first.
                switch (sOutBounce[15])
                {
                case 0x28: case 0xA8: case 0x88: case 0xBE: case 0xB9:   // reads (flush if they overlap)
                case 0x2A: case 0xAA: case 0x8A:                         // writes
                    break;
                default:
                    vdfiles_flush();
                }
                TRACE("  SCSI op %02x, host wants %u bytes", sOutBounce[15],
                      sOutBounce[8] | (sOutBounce[9] << 8) | (sOutBounce[10] << 16) | ((unsigned)sOutBounce[11] << 24));
                // CD-Text requests are always logged (they come long after the trace limit)
                if (sOutBounce[15] == 0x43 && (sOutBounce[17] & 0x0F) == 5)
                    vdlog("READ TOC CD-Text requested, host wants %u bytes", (sOutBounce[22] << 8) | sOutBounce[23]);
            }
            mscd_xfer_cb(0, EP_OUT, XFER_RESULT_SUCCESS, (uint32_t)len);
        }
        else if (sOutRc != SCE_UDCD_RETCODE_CANCEL && sOutRc != SCE_UDCD_RETCODE_CANCEL_ALL)
        {
            sStats.xferErrors++;
            vdlog("OUT completion rc %d", sOutRc);
        }
    }
    if ((bits & EV_IN_DONE) && sInBusy && sZlpPending)
    {
        // our zero-length packet went: now the status (TinyUSB never saw it)
        sInBusy = 0;
        sZlpPending = 0;
        TRACE("zero-length packet done rc %d", sInRc);
        queueClearHalt(EP_IN);
    }
    else if ((bits & EV_IN_DONE) && sInBusy)
    {
        sInBusy = 0;
        TRACE("IN done rc %d len %d", sInRc, sInLen);
        if (sInRc == SCE_UDCD_RETCODE_SUCCESS)
            mscd_xfer_cb(0, EP_IN, XFER_RESULT_SUCCESS, (uint32_t)sInLen);
        else if (sInRc != SCE_UDCD_RETCODE_CANCEL && sInRc != SCE_UDCD_RETCODE_CANCEL_ALL)
        {
            sStats.xferErrors++;
            vdlog("IN completion rc %d", sInRc);
        }
    }
    while (sDefTail != sDefHead)
    {
        unsigned i = sDefTail;
        sDefTail = (sDefTail + 1) % DEF_QUEUE;
        mscd_xfer_cb(0, sDefQueue[i].ep, (xfer_result_t)sDefQueue[i].result, sDefQueue[i].len);
    }
}

// ---- module -------------------------------------------------------------------------
static int allocBounce(const char* name, SceUID* block, uint8_t** base)
{
    SceKernelAllocMemBlockKernelOpt opt;
    memset(&opt, 0, sizeof(opt));
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_PHYCONT | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
    opt.alignment = 4 * 1024;
    *block = ksceKernelAllocMemBlock(name, 0x10208006, BOUNCE_SIZE, &opt);
    if (*block < 0)
        return *block;
    return ksceKernelGetMemBlockBase(*block, (void**)base);
}

int vdusb_init(void)
{
    sEvf = ksceKernelCreateEventFlag("vd_usb", 0, 0, NULL);
    if (sEvf < 0)
        return sEvf;
    int r = allocBounce("vd_usb_in", &sInBlock, &sInBounce);
    if (r >= 0)
        r = allocBounce("vd_usb_out", &sOutBlock, &sOutBounce);
    if (r < 0)
    {
        vdlog("USB buffers: %08x", r);
        return r;
    }
    r = ksceUdcdRegister(&sDriver);
    vdlog("register USB driver: %08x", r);
    if (r < 0)
        return r;
    sRegistered = 1;
    return 0;
}

void vdusb_term(void)
{
    disconnectUsb();
    if (sRegistered)
        ksceUdcdUnregister(&sDriver);
    sRegistered = 0;
    if (sInBlock >= 0)
        ksceKernelFreeMemBlock(sInBlock);
    if (sOutBlock >= 0)
        ksceKernelFreeMemBlock(sOutBlock);
    if (sEvf >= 0)
        ksceKernelDeleteEventFlag(sEvf);
    sInBlock = sOutBlock = sEvf = -1;
}
