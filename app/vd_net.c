// Networking for the web UI: SceNet start-up, the Vita's IP address, and the
// BSD socket calls DSPicoDrive's web server uses (shim/vd_bsdnet.h).
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/clib.h>
#include <string.h>
#include "shim/vd_bsdnet.h"
#include "vd_net.h"

#define NET_MEMORY (1024 * 1024)
static unsigned char sNetMemory[NET_MEMORY] __attribute__((aligned(64)));
static int sNetUp;
int vd_webPort = 80;

int vdnet_init(void)
{
    if (sNetUp)
        return 0;
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    if (r < 0)
        return r;
    SceNetInitParam p;
    p.memory = sNetMemory;
    p.size = sizeof(sNetMemory);
    p.flags = 0;
    r = sceNetInit(&p);
    if (r < 0 && r != (int)0x80410201)   // already initialised
        return r;
    r = sceNetCtlInit();
    if (r < 0 && r != (int)0x80412102)   // already initialised
        return r;
    sNetUp = 1;
    return 0;
}

void vdnet_term(void)
{
    if (!sNetUp)
        return;
    sceNetCtlTerm();
    sceNetTerm();
    sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
    sNetUp = 0;
}

int vdnet_connected(char* ip, int ipLen)
{
    if (!sNetUp)
        return 0;
    int state = 0;
    if (sceNetCtlInetGetState(&state) < 0 || state != SCE_NETCTL_STATE_CONNECTED)
        return 0;
    SceNetCtlInfo info;
    memset(&info, 0, sizeof(info));
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0)
        return 0;
    sceClibSnprintf(ip, ipLen, "%s", info.ip_address);
    ip[ipLen - 1] = 0;
    return 1;
}

// ---- BSD sockets ---------------------------------------------------------------
void vd_fdSet(int fd, fd_set* s)
{
    for (int i = 0; i < s->count; i++)
        if (s->fds[i] == fd)
            return;
    if (s->count < VD_FD_MAX)
        s->fds[s->count++] = fd;
}

int vd_fdIsSet(int fd, const fd_set* s)
{
    for (int i = 0; i < s->count; i++)
        if (s->fds[i] == fd)
            return 1;
    return 0;
}

int socket(int domain, int type, int protocol) { return sceNetSocket("vitadrive_web", domain, type, protocol); }
int bind(int s, const struct sockaddr* addr, socklen_t len)
{
    (void)len;
    struct sockaddr_in a = *(const struct sockaddr_in*)addr;
    a.sin_len = sizeof(a);
    return sceNetBind(s, (const SceNetSockaddr*)&a, sizeof(a));
}
int listen(int s, int backlog) { return sceNetListen(s, backlog); }
int accept(int s, struct sockaddr* addr, socklen_t* len) { return sceNetAccept(s, (SceNetSockaddr*)addr, (unsigned int*)len); }
int recv(int s, void* buf, size_t len, int flags) { return sceNetRecv(s, buf, (unsigned)len, flags); }
int send(int s, const void* buf, size_t len, int flags) { return sceNetSend(s, buf, (unsigned)len, flags); }
int setsockopt(int s, int level, int name, const void* value, socklen_t len) { return sceNetSetsockopt(s, level, name, value, len); }
int shutdown(int s, int how) { return sceNetShutdown(s, how); }
int closesocket(int s) { return sceNetSocketClose(s); }
uint16_t htons(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }

// Only read sets are used (the server polls with a zero timeout).
int select(int nfds, fd_set* rd, fd_set* wr, fd_set* ex, struct timeval* tv)
{
    (void)nfds; (void)wr; (void)ex;
    if (!rd || rd->count == 0)
        return 0;
    int ep = sceNetEpollCreate("vitadrive_select", 0);
    if (ep < 0)
        return -1;
    for (int i = 0; i < rd->count; i++)
    {
        SceNetEpollEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.events = SCE_NET_EPOLLIN | SCE_NET_EPOLLHUP | SCE_NET_EPOLLERR;
        ev.data.fd = rd->fds[i];
        sceNetEpollControl(ep, SCE_NET_EPOLL_CTL_ADD, rd->fds[i], &ev);
    }
    SceNetEpollEvent out[VD_FD_MAX];
    int timeout = tv ? (int)(tv->tv_sec * 1000000 + tv->tv_usec) : -1;
    int n = sceNetEpollWait(ep, out, VD_FD_MAX, timeout);
    sceNetEpollDestroy(ep);
    FD_ZERO(rd);
    if (n <= 0)
        return n < 0 ? -1 : 0;
    for (int i = 0; i < n; i++)
        vd_fdSet(out[i].data.fd, rd);
    return rd->count;
}
