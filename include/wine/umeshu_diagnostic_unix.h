/* Unix producer for the optional diagnostic channel. Keep the Wine fork in sync. */
#ifndef UMESHU_DIAGNOSTIC_UNIX_H
#define UMESHU_DIAGNOSTIC_UNIX_H

#include "umeshu_diagnostic.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* A single nonblocking send keeps records atomic across threads and processes.
 * No inherited descriptor, signal handler, logging, locks or heap allocation. */
static inline void umeshu_diagnostic_emit(struct umeshu_diagnostic *event)
{
    const int previous_errno = errno;
    const char *path = getenv(UMESHU_DIAGNOSTIC_SOCKET_ENV);
    struct sockaddr_un address;
    int fd;
    if (!path || !*path || strlen(path) >= sizeof(address.sun_path)) goto done;
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    memcpy(address.sun_path, path, strlen(path) + 1);
#ifdef SOCK_CLOEXEC
    fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
#else
    fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd >= 0) fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
    if (fd < 0) goto done;
    event->magic = UMESHU_DIAGNOSTIC_MAGIC;
    event->version = UMESHU_DIAGNOSTIC_VERSION;
    if (!event->pid) event->pid = getpid();
    sendto(fd, event, sizeof(*event), MSG_DONTWAIT, (struct sockaddr *)&address, sizeof(address));
    close(fd);
done:
    errno = previous_errno;
}

static inline void umeshu_diagnostic_send(uint16_t kind, uint32_t status, uint32_t flags,
                                          const char *module, const char *detail)
{
    struct umeshu_diagnostic event;
    memset(&event, 0, sizeof(event));
    event.kind = kind;
    event.status = status;
    event.flags = flags;
    if (module)
    {
        size_t n = strlen(module);
        if (n >= sizeof(event.module)) { n = sizeof(event.module) - 1; event.flags |= UMESHU_DIAGNOSTIC_TRUNCATED; }
        memcpy(event.module, module, n);
    }
    if (detail)
    {
        size_t n = strlen(detail);
        if (n >= sizeof(event.detail)) { n = sizeof(event.detail) - 1; event.flags |= UMESHU_DIAGNOSTIC_TRUNCATED; }
        memcpy(event.detail, detail, n);
    }
    umeshu_diagnostic_emit(&event);
}

#endif
