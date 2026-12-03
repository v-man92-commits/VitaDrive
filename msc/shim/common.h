#pragma once
// Platform header DSPicoDrive's ImageDisk.cpp / OpticalDrive.cpp expect.
#include <nds/ndstypes.h>
#include <libtwl/rtos/rtosMutex.h>
#include <string.h>
#include <stddef.h>
extern rtos_mutex_t gCardMutex;
