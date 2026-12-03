#pragma once
// libtwl's rtos mutex API on top of the platform (Vita kernel mutexes, or a
// plain flag in the host tests). See vd_platform.c / host_platform.c.
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int id; int locked; } rtos_mutex_t;
void rtos_createMutex(rtos_mutex_t* m);
void rtos_lockMutex(rtos_mutex_t* m);
void rtos_unlockMutex(rtos_mutex_t* m);
#ifdef __cplusplus
}
#endif
