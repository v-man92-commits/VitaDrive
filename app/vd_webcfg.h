#pragma once
// Settings for DSPicoDrive's web code on the Vita (included into each file):
// the port, and extra randomness for the PIN and session cookie (DSPicoDrive
// reads DS hardware registers there): the process clock in microseconds.
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint32_t vd_entropy(void);
extern int vd_webPort;   // 80, or 8080 if the Vita refuses 80 (app/vd_net.c)
// in minilibc.c; g++'s freestanding <stdlib.h> leaves these out
int rand(void);
unsigned long strtoul(const char* s, char** end, int base);
#ifdef __cplusplus
}
#endif
