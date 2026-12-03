#pragma once
// TinyUSB's device-side hooks for the MSC class, on the Vita's USB device
// controller driver (SceUdcd). Kernel only.
#include <stdint.h>

#define VD_USB_PID 0x1339       // USB product id VitaDrive presents (Sony's vendor id)

#ifdef __cplusplus
extern "C" {
#endif

int vdusb_init(void);           // module start: register the driver with SceUdcd
void vdusb_term(void);          // module stop
void vdusb_requestStop(void);   // ends the USB thread (tud_task returns for good)

typedef struct
{
    uint32_t attached, detached, resets, clearHalts, stalls, maxLunRequests;
    uint32_t inXfers, outXfers, xferErrors;
    int32_t lastStartError, lastActivate;
    uint32_t connected, configured, highSpeed;
} VdUsbStats;
const VdUsbStats* vdusb_stats(void);

#ifdef __cplusplus
}
#endif
