/*
 * In-process synchronization primitives
 *
 * Copyright (C) 2021-2022 Elizabeth Figura for CodeWeavers
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include "config.h"

#include <assert.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "winternl.h"

#include "file.h"
#include "handle.h"
#include "process.h"
#include "request.h"
#include "thread.h"
#include "user.h"

#ifdef HAVE_LINUX_NTSYNC_H
# include <linux/ntsync.h>
#endif

#ifdef NTSYNC_IOC_EVENT_READ
# include <sys/ioctl.h>
# include <sys/stat.h>
#endif

#define UMESHU_NTSYNC_ABI_VERSION 1u
#define UMESHU_NTSYNC_MAX_CLIENTS 32u

struct umeshu_sync_arena;

struct umeshu_ntsync_sem_args
{
    uint32_t count;
    uint32_t max;
};

struct umeshu_ntsync_mutex_args
{
    uint32_t owner;
    uint32_t count;
};

struct umeshu_ntsync_event_args
{
    uint32_t manual;
    uint32_t signaled;
};

struct umeshu_sync_server_api
{
    void *library;
    struct umeshu_sync_arena *arena;
    uint32_t client_mask;
    int32_t (*memfd_create)( int *out_fd, struct umeshu_sync_arena **out_arena );
    int32_t (*memfd_unmap)( struct umeshu_sync_arena *arena );
    int32_t (*client_bind)( struct umeshu_sync_arena *arena, uint32_t client_idx, uint32_t pid );
    int32_t (*create_sem)( struct umeshu_sync_arena *arena, const struct umeshu_ntsync_sem_args *args );
    int32_t (*create_mutex)( struct umeshu_sync_arena *arena, const struct umeshu_ntsync_mutex_args *args );
    int32_t (*create_event)( struct umeshu_sync_arena *arena, const struct umeshu_ntsync_event_args *args );
    int32_t (*acquire_client_ref)( struct umeshu_sync_arena *arena, int32_t obj, uint32_t client_idx );
    int32_t (*server_destroy)( struct umeshu_sync_arena *arena, int32_t obj );
    int32_t (*cleanup_client)( struct umeshu_sync_arena *arena, uint32_t client_idx );
    int32_t (*event_set)( struct umeshu_sync_arena *arena, int32_t obj, uint32_t *out_prev );
    int32_t (*event_reset)( struct umeshu_sync_arena *arena, int32_t obj, uint32_t *out_prev );
    int32_t (*mutex_kill)( struct umeshu_sync_arena *arena, int32_t obj, uint32_t dead_tid );
};

static struct umeshu_sync_server_api umeshu_sync;
static int inproc_device_fd_cached = -2;

static void *open_umeshu_sync_library(void)
{
    const char *dir = getenv( "WINEUNIXLIBDIR" );
    void *library = NULL;

    if (dir && *dir)
    {
        char path[4096];
        int n = snprintf( path, sizeof(path), "%s/libumeshu_sync.so", dir );
        if (n > 0 && (size_t)n < sizeof(path)) library = dlopen( path, RTLD_LOCAL | RTLD_NOW );
    }
    if (!library) library = dlopen( "libumeshu_sync.so", RTLD_LOCAL | RTLD_NOW );
#ifdef __APPLE__
    if (!library) library = dlopen( "libumeshu_sync.dylib", RTLD_LOCAL | RTLD_NOW );
#endif
    return library;
}

static int try_init_umeshu_sync( int *out_fd )
{
    uint32_t (*abi_version)(void);
    void *library;
    int fd = -1;

    if (!(library = open_umeshu_sync_library())) return 0;

    abi_version = dlsym( library, "umeshu_ntsync_abi_version" );
    if (!abi_version || abi_version() != UMESHU_NTSYNC_ABI_VERSION) goto failed;

    umeshu_sync.memfd_create       = dlsym( library, "umeshu_ntsync_memfd_create" );
    umeshu_sync.memfd_unmap        = dlsym( library, "umeshu_ntsync_memfd_unmap" );
    umeshu_sync.client_bind        = dlsym( library, "umeshu_ntsync_client_bind" );
    umeshu_sync.create_sem         = dlsym( library, "umeshu_ntsync_create_sem" );
    umeshu_sync.create_mutex       = dlsym( library, "umeshu_ntsync_create_mutex" );
    umeshu_sync.create_event       = dlsym( library, "umeshu_ntsync_create_event" );
    umeshu_sync.acquire_client_ref = dlsym( library, "umeshu_ntsync_acquire_client_ref" );
    umeshu_sync.server_destroy     = dlsym( library, "umeshu_ntsync_server_destroy" );
    umeshu_sync.cleanup_client     = dlsym( library, "umeshu_ntsync_cleanup_client" );
    umeshu_sync.event_set          = dlsym( library, "umeshu_ntsync_event_set" );
    umeshu_sync.event_reset        = dlsym( library, "umeshu_ntsync_event_reset" );
    umeshu_sync.mutex_kill         = dlsym( library, "umeshu_ntsync_mutex_kill" );

    if (!umeshu_sync.memfd_create || !umeshu_sync.memfd_unmap || !umeshu_sync.client_bind ||
        !umeshu_sync.create_sem || !umeshu_sync.create_mutex || !umeshu_sync.create_event ||
        !umeshu_sync.acquire_client_ref || !umeshu_sync.server_destroy || !umeshu_sync.cleanup_client ||
        !umeshu_sync.event_set || !umeshu_sync.event_reset || !umeshu_sync.mutex_kill)
        goto failed;

    if (umeshu_sync.memfd_create( &fd, &umeshu_sync.arena ) != 0 || fd < 0 || !umeshu_sync.arena)
        goto failed;

    umeshu_sync.library = library;
    *out_fd = fd;
    return 1;

failed:
    if (fd >= 0) close( fd );
    memset( &umeshu_sync, 0, sizeof(umeshu_sync) );
    dlclose( library );
    return 0;
}

int get_inproc_device_fd(void)
{
    if (inproc_device_fd_cached == -2)
    {
        const char *env = getenv( "UMESHU_SYNC" );
        int prefer_umeshu = env && !strcmp( env, "1" );
        int fd = -1;

        if (env && !strcmp( env, "0" ))
        {
            inproc_device_fd_cached = -1;
            return -1;
        }

        if (prefer_umeshu && try_init_umeshu_sync( &fd ))
        {
            inproc_device_fd_cached = fd;
            return fd;
        }

#ifdef NTSYNC_IOC_EVENT_READ
        fd = open( "/dev/ntsync", O_CLOEXEC | O_RDONLY );
#endif
        if (fd < 0 && !prefer_umeshu)
            try_init_umeshu_sync( &fd );

        inproc_device_fd_cached = fd;
    }
    return inproc_device_fd_cached;
}

int is_umeshu_inproc_sync(void)
{
    if (inproc_device_fd_cached == -2) get_inproc_device_fd();
    return umeshu_sync.arena != NULL;
}

int alloc_inproc_sync_client( int unix_pid )
{
    uint32_t i;

    if (!is_umeshu_inproc_sync()) return -1;
    for (i = 0; i < UMESHU_NTSYNC_MAX_CLIENTS; i++)
    {
        uint32_t bit = 1u << i;
        if (!(umeshu_sync.client_mask & bit))
        {
            umeshu_sync.client_mask |= bit;
            umeshu_sync.client_bind( umeshu_sync.arena, i, unix_pid > 0 ? (uint32_t)unix_pid : 0u );
            return (int)i;
        }
    }
    return -1;
}

void free_inproc_sync_client( int client_idx )
{
    if (!umeshu_sync.arena || client_idx < 0 || (uint32_t)client_idx >= UMESHU_NTSYNC_MAX_CLIENTS)
        return;
    umeshu_sync.cleanup_client( umeshu_sync.arena, (uint32_t)client_idx );
    umeshu_sync.client_mask &= ~(1u << (uint32_t)client_idx);
}

int acquire_inproc_sync_client_ref( int obj, int client_idx )
{
    if (!umeshu_sync.arena || client_idx < 0 || (uint32_t)client_idx >= UMESHU_NTSYNC_MAX_CLIENTS)
        return -1;
    return umeshu_sync.acquire_client_ref( umeshu_sync.arena, obj, (uint32_t)client_idx );
}

struct inproc_sync
{
    struct object          obj;  /* object header */
    enum inproc_sync_type  type;
    int                    fd;
    struct list            entry;
};

static struct list inproc_mutexes = LIST_INIT( inproc_mutexes );

static void inproc_sync_dump( struct object *obj, int verbose );
static int inproc_sync_signal( struct object *obj, unsigned int access, int signal );
static void inproc_sync_destroy( struct object *obj );

static const struct object_ops inproc_sync_ops =
{
    sizeof(struct inproc_sync), /* size */
    &no_type,                   /* type */
    inproc_sync_dump,           /* dump */
    no_add_queue,               /* add_queue */
    NULL,                       /* remove_queue */
    NULL,                       /* signaled */
    NULL,                       /* satisfied */
    inproc_sync_signal,         /* signal */
    no_get_fd,                  /* get_fd */
    default_get_sync,           /* get_sync */
    default_map_access,         /* map_access */
    default_get_sd,             /* get_sd */
    default_set_sd,             /* set_sd */
    default_get_full_name,      /* get_full_name */
    no_lookup_name,             /* lookup_name */
    directory_link_name,        /* link_name */
    default_unlink_name,        /* unlink_name */
    no_open_file,               /* open_file */
    no_kernel_obj_list,         /* get_kernel_obj_list */
    no_close_handle,            /* close_handle */
    inproc_sync_destroy,        /* destroy */
};

int get_inproc_sync_fd( struct inproc_sync *sync )
{
    if (!sync) return -1;
    return sync->fd;
}

static int create_backend_event( int manual, int signaled )
{
    if (is_umeshu_inproc_sync())
    {
        struct umeshu_ntsync_event_args args = {.manual = manual ? 1u : 0u, .signaled = signaled ? 1u : 0u};
        return umeshu_sync.create_event( umeshu_sync.arena, &args );
    }
#ifdef NTSYNC_IOC_EVENT_READ
    {
        struct ntsync_event_args args = {.signaled = signaled, .manual = manual};
        return ioctl( get_inproc_device_fd(), NTSYNC_IOC_CREATE_EVENT, &args );
    }
#else
    return -1;
#endif
}

struct inproc_sync *create_inproc_internal_sync( int manual, int signaled )
{
    struct inproc_sync *event;

    if (get_inproc_device_fd() < 0) return NULL;
    if (!(event = alloc_object( &inproc_sync_ops ))) return NULL;
    event->type = INPROC_SYNC_INTERNAL;
    event->fd   = create_backend_event( manual, signaled );
    list_init( &event->entry );

    if (event->fd < 0)
    {
        set_error( STATUS_TOO_MANY_OPENED_FILES );
        release_object( event );
        return NULL;
    }
    return event;
}

struct inproc_sync *create_inproc_event_sync( int manual, int signaled )
{
    struct inproc_sync *event;

    if (get_inproc_device_fd() < 0) return NULL;
    if (!(event = alloc_object( &inproc_sync_ops ))) return NULL;
    event->type = INPROC_SYNC_EVENT;
    event->fd   = create_backend_event( manual, signaled );
    list_init( &event->entry );

    if (event->fd < 0)
    {
        set_error( STATUS_TOO_MANY_OPENED_FILES );
        release_object( event );
        return NULL;
    }
    return event;
}

struct inproc_sync *create_inproc_mutex_sync( thread_id_t owner, unsigned int count )
{
    struct inproc_sync *mutex;

    if (get_inproc_device_fd() < 0) return NULL;
    if (!(mutex = alloc_object( &inproc_sync_ops ))) return NULL;
    mutex->type = INPROC_SYNC_MUTEX;
    if (is_umeshu_inproc_sync())
    {
        struct umeshu_ntsync_mutex_args args = {.owner = owner, .count = count};
        mutex->fd = umeshu_sync.create_mutex( umeshu_sync.arena, &args );
    }
    else
    {
#ifdef NTSYNC_IOC_EVENT_READ
        struct ntsync_mutex_args args = {.owner = owner, .count = count};
        mutex->fd = ioctl( get_inproc_device_fd(), NTSYNC_IOC_CREATE_MUTEX, &args );
#else
        mutex->fd = -1;
#endif
    }
    list_add_tail( &inproc_mutexes, &mutex->entry );

    if (mutex->fd < 0)
    {
        set_error( STATUS_TOO_MANY_OPENED_FILES );
        release_object( mutex );
        return NULL;
    }
    return mutex;
}

struct inproc_sync *create_inproc_semaphore_sync( unsigned int initial, unsigned int max )
{
    struct inproc_sync *sem;

    if (get_inproc_device_fd() < 0) return NULL;
    if (!(sem = alloc_object( &inproc_sync_ops ))) return NULL;
    sem->type = INPROC_SYNC_SEMAPHORE;
    if (is_umeshu_inproc_sync())
    {
        struct umeshu_ntsync_sem_args args = {.count = initial, .max = max};
        sem->fd = umeshu_sync.create_sem( umeshu_sync.arena, &args );
    }
    else
    {
#ifdef NTSYNC_IOC_EVENT_READ
        struct ntsync_sem_args args = {.count = initial, .max = max};
        sem->fd = ioctl( get_inproc_device_fd(), NTSYNC_IOC_CREATE_SEM, &args );
#else
        sem->fd = -1;
#endif
    }
    list_init( &sem->entry );

    if (sem->fd < 0)
    {
        set_error( STATUS_TOO_MANY_OPENED_FILES );
        release_object( sem );
        return NULL;
    }
    return sem;
}

static void inproc_sync_dump( struct object *obj, int verbose )
{
    struct inproc_sync *sync = (struct inproc_sync *)obj;
    assert( obj->ops == &inproc_sync_ops );
    fprintf( stderr, "Inproc sync type=%d, fd=%d\n", sync->type, sync->fd );
}

void signal_inproc_sync( struct inproc_sync *sync )
{
    if (debug_level) fprintf( stderr, "set_inproc_event %d\n", sync->fd );
    if (is_umeshu_inproc_sync())
    {
        umeshu_sync.event_set( umeshu_sync.arena, sync->fd, NULL );
        return;
    }
#ifdef NTSYNC_IOC_EVENT_READ
    {
        __u32 count;
        ioctl( sync->fd, NTSYNC_IOC_EVENT_SET, &count );
    }
#endif
}

void reset_inproc_sync( struct inproc_sync *sync )
{
    if (debug_level) fprintf( stderr, "reset_inproc_event %d\n", sync->fd );
    if (is_umeshu_inproc_sync())
    {
        umeshu_sync.event_reset( umeshu_sync.arena, sync->fd, NULL );
        return;
    }
#ifdef NTSYNC_IOC_EVENT_READ
    {
        __u32 count;
        ioctl( sync->fd, NTSYNC_IOC_EVENT_RESET, &count );
    }
#endif
}

static int inproc_sync_signal( struct object *obj, unsigned int access, int signal )
{
    struct inproc_sync *sync = (struct inproc_sync *)obj;
    assert( obj->ops == &inproc_sync_ops );

    assert( sync->type == INPROC_SYNC_INTERNAL || sync->type == INPROC_SYNC_EVENT ); /* never called for mutex / semaphore */
    assert( signal == 0 || signal == 1 ); /* never called from signal_object */

    if (signal) signal_inproc_sync( sync );
    else reset_inproc_sync( sync );
    return 1;
}

static void inproc_sync_destroy( struct object *obj )
{
    struct inproc_sync *sync = (struct inproc_sync *)obj;
    assert( obj->ops == &inproc_sync_ops );
    list_remove( &sync->entry );
    if (sync->fd >= 0)
    {
        if (is_umeshu_inproc_sync())
            umeshu_sync.server_destroy( umeshu_sync.arena, sync->fd );
        else
            close( sync->fd );
    }
}

void abandon_inproc_mutexes( thread_id_t tid )
{
    struct inproc_sync *mutex;

    LIST_FOR_EACH_ENTRY( mutex, &inproc_mutexes, struct inproc_sync, entry )
    {
        if (is_umeshu_inproc_sync())
            umeshu_sync.mutex_kill( umeshu_sync.arena, mutex->fd, tid );
#ifdef NTSYNC_IOC_EVENT_READ
        else
            ioctl( mutex->fd, NTSYNC_IOC_MUTEX_KILL, &tid );
#endif
    }
}

static int get_obj_inproc_sync( struct object *obj, int *type )
{
    struct object *sync;
    int fd = -1;

    if (!(sync = get_obj_sync( obj ))) return -1;
    if (sync->ops == &inproc_sync_ops)
    {
        struct inproc_sync *inproc = (struct inproc_sync *)sync;
        *type = inproc->type;
        fd = inproc->fd;
    }

    release_object( sync );
    return fd;
}

DECL_HANDLER(get_inproc_sync_fd)
{
    struct object *obj;
    int fd;

    if (!(obj = get_handle_obj( current->process, req->handle, 0, NULL ))) return;

    reply->access = get_handle_access( current->process, req->handle );

    if ((fd = get_obj_inproc_sync( obj, &reply->type )) < 0) set_error( STATUS_NOT_IMPLEMENTED );
    else if (is_umeshu_inproc_sync())
    {
        if (current->process->sync_client_idx < 0 ||
            acquire_inproc_sync_client_ref( fd, current->process->sync_client_idx ) < 0)
            set_error( STATUS_NOT_IMPLEMENTED );
        else
            reply->type = (int)(((unsigned int)fd << 3) | ((unsigned int)reply->type & 7u));
    }
    else send_client_fd( current->process, fd, req->handle );

    release_object( obj );
}
