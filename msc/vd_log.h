#pragma once
// Text log the app can read and save (kernel only).
#define VD_KLOG_SIZE (64 * 1024)
#ifdef __cplusplus
extern "C" {
#endif
void vdlog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int vdlog_copyToUser(char* userBuf, int size);
void vd_frameTick(void);      // ~10 times a second from the USB thread (ImageDisk's frame counter)
#ifdef __cplusplus
}
#endif
