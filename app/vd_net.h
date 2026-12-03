#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int vdnet_init(void);                     // SceNet up (0 or an error code)
void vdnet_term(void);
int vdnet_connected(char* ip, int ipLen); // 1 + IP address text when on WiFi
#ifdef __cplusplus
}
#endif
