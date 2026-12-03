#pragma once
#include <nds/ndstypes.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int id; void (*fn)(void*); void* arg; } rtos_thread_t;
void rtos_createThread(rtos_thread_t* t, int priority, void (*fn)(void*), void* arg, u32* stack, u32 stackSize);
void rtos_wakeupThread(rtos_thread_t* t);
#ifdef __cplusplus
}
#endif
