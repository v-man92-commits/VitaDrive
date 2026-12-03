#pragma once
// The parts of TinyUSB VitaDrive uses: only the MSC class driver, run by
// vd_usbd.c on the Vita's own USB device controller driver (SceUdcd).
#include "tusb_option.h"
#include "common/tusb_common.h"
#include "device/usbd.h"
#include "class/msc/msc_device.h"

#ifdef __cplusplus
extern "C" {
#endif
/// Starts the USB device (vd_usbd.c): registers VitaDrive's driver with SceUdcd.
bool tusb_init(uint8_t rhport, const tusb_rhport_init_t* rh_init);
#ifdef __cplusplus
}
#endif
