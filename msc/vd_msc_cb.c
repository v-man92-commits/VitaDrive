// TinyUSB's optional MSC callbacks, defined with their default behaviour.
// (Left undefined they would be weak undefined symbols, which a Vita module
// shouldn't rely on.)
#include "tusb.h"

uint8_t tud_msc_get_maxlun_cb(void) { return 1; }
void tud_msc_read10_complete_cb(uint8_t lun) { (void)lun; }
void tud_msc_write10_complete_cb(uint8_t lun) { (void)lun; }
void tud_msc_scsi_complete_cb(uint8_t lun, uint8_t const scsi_cmd[16]) { (void)lun; (void)scsi_cmd; }
int32_t tud_msc_request_sense_cb(uint8_t lun, void* buffer, uint16_t bufsize)
{
    // keep TinyUSB's own fixed-format sense data
    (void)lun; (void)buffer;
    return bufsize < sizeof(scsi_sense_fixed_resp_t) ? bufsize : (int32_t)sizeof(scsi_sense_fixed_resp_t);
}
