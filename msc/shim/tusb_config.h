#pragma once
#define CFG_TUSB_MCU OPT_MCU_NONE
#define CFG_TUD_ENABLED 1
#define CFG_TUSB_OS OPT_OS_NONE
#define CFG_TUD_MSC 1
#define CFG_TUD_MSC_EP_BUFSIZE 32768   // was 8192: 2.0 MB/s in TeraCopy (test 04 Dec 08:04); one USB request per 32 KB now
#define CFG_TUD_ENDPOINT0_SIZE 64
#define TUP_DCD_ENDPOINT_MAX 16
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(64)))
#define CFG_TUSB_DEBUG 0
