#pragma once
// Text log the app can read and save (kernel only).
#define VD_KLOG_SIZE (64 * 1024)
#define VD_TRACE_RING (24 * 1024)   // the most recent USB events (vd_platform.c)
#ifdef __cplusplus
extern "C" {
#endif
void vdlog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int vdlog_copyToUser(char* userBuf, int size);
/// A USB event: always into the recent-events ring, and into the main log too if toMainLog.
void vdtrace(int toMainLog, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void vd_frameTick(void);      // ~10 times a second from the USB thread (ImageDisk's frame counter)
#ifdef __cplusplus
}
#endif
