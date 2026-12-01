#pragma once

FILE *g_Random;

int sys_init(void)
{
    if ((g_Random = fopen("/dev/urandom", "rb")) == NULL) {
        return 1;
    }

    return 0;
}

int sys_free(void)
{
    if (g_Random) {
        fclose(g_Random);
        g_Random = NULL;
    }
    return 0;
}

int sys_errno(void)
{
    return errno;
}

int sys_get_utc_time(UtcTime *time)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        log_error("clock_gettime failed, err: %d", errno);
        return ERR_UNSUCCESSFUL;
    }

    struct tm system_time;
    if (gmtime_r(&ts.tv_sec, &system_time) == NULL) {
        log_error("gmtime_r failed, err: %d", errno);
        return ERR_UNSUCCESSFUL;
    }

    time->year = system_time.tm_year + 1900;
    time->month = system_time.tm_mon + 1;
    time->day = system_time.tm_mday;
    time->hour = system_time.tm_hour;
    time->minute = system_time.tm_min;
    time->second = system_time.tm_sec;
    time->millisecond = (int)(ts.tv_nsec / 1000000);
    return 0;
}

void sys_sleep_ms(uint32_t ms)
{
    struct timespec ts = { .tv_sec = (time_t)(ms / 1000), .tv_nsec = (long)(ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {
    }
}

uint64_t sys_get_monotonic_time_ms()
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        log_error("clock_gettime(CLOCK_MONOTONIC) failed, err: %d", errno);
        abort();
    }
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

int sys_socket(uintptr_t *result, int af, int type, int protocol)
{
    int fd;
    if ((fd = socket(af, type, protocol)) != -1) {
        *result = (uintptr_t) fd;
        return 0;
    } else {
        return errno;
    }
}

void sys_closesocket(uintptr_t fd)
{
    close((int)fd);
}

int sys_shutdown(uintptr_t fd, int flags)
{
    // SYS_SHUT_RECV/SEND/BOTH match SHUT_RD/WR/RDWR.
    if (shutdown((int)fd, flags) == 0) {
        return 0;
    } else {
        return errno;
    }
}

int sys_enable_nonblocking(uintptr_t fd, bool enable)
{
    int err;

    if ((err = fcntl((int)fd, F_GETFL)) == -1) {
        log_error("fcntl(F_GETFL) failed, err: %d", errno);
        return ERR_UNSUCCESSFUL;
    }

    int mask = enable ? (err | O_NONBLOCK) : (err & ~O_NONBLOCK);
    if (fcntl((int)fd, F_SETFL, mask) == -1) {
        log_error("fcntl(F_SETFL) failed, err: %d", errno);
        return ERR_UNSUCCESSFUL;
    }

    return 0;
}

int sys_set_reuseaddr(uintptr_t fd, bool enable)
{
    int optval = enable ? 1 : 0;
    if (setsockopt((int)fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) != 0) {
        log_error("setsockopt(SOL_SOCKET, SO_REUSEADDR) failed, err: %d", sys_errno);
        return ERR_UNSUCCESSFUL;
    }
    return 0;
}

int sys_set_timeouts(uintptr_t fd, uint32_t timeout_ms)
{
    struct timeval tv;
    tv.tv_sec = (time_t)(timeout_ms / 1000);
    tv.tv_usec = (suseconds_t)((timeout_ms % 1000) * 1000);
    if (setsockopt((int)fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0 ||
        setsockopt((int)fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) != 0) {
        return errno;
    }
    return 0;
}

int sys_connect(uintptr_t fd, const struct sockaddr *addr, int namelen)
{
    if (connect(fd, addr, namelen) != -1) {
        return 0;
    } else if (errno == EINPROGRESS) {
        // A non-blocking connect that hasn't finished yet. Windows reports this
        // as WSAEWOULDBLOCK so callers check it with `sys_would_block`.
        return EWOULDBLOCK;
    } else {
        return errno;
    }
}

int sys_connect_timeout(uintptr_t fd, const struct sockaddr *addr, int namelen, uint32_t timeout_ms)
{
    int flags = fcntl((int)fd, F_GETFL, 0);
    if (flags < 0 || fcntl((int)fd, F_SETFL, flags | O_NONBLOCK) != 0) {
        return errno;
    }

    int err = 0;
    if (connect((int)fd, addr, (socklen_t)namelen) != 0) {
        err = errno;
        if (err == EINPROGRESS) {
            struct pollfd pfd = { .fd = (int)fd, .events = POLLOUT };
            int ready = poll(&pfd, 1, (int)timeout_ms);
            if (ready == 0) {
                err = ETIMEDOUT;
            } else if (ready < 0) {
                err = errno;
            } else {
                socklen_t len = sizeof(err);
                if (getsockopt((int)fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0) {
                    err = errno;
                }
            }
        }
    }

    fcntl((int)fd, F_SETFL, flags);
    return err;
}

int sys_bind(uintptr_t fd, const struct sockaddr *addr, int namelen)
{
    if (bind((int)fd, addr, namelen) != -1) {
        return 0;
    } else {
        return errno;
    }
}

int sys_listen(uintptr_t fd, int backlog)
{
    if (listen((int)fd, backlog) != -1) {
        return 0;
    } else {
        return errno;
    }
}

int sys_accept(uintptr_t *result, uintptr_t fd, struct sockaddr *addr, int *addrlen)
{
    socklen_t socklen = (socklen_t)*addrlen;

    int socket;
    if ((socket = accept((int)fd, addr, &socklen)) == -1) {
        return errno;
    }

    // Unlike Windows an accepted socket on Linux doesn't inherit O_NONBLOCK
    // from the listener so copy it. The AuthSrv listener is non-blocking
    // because a blocking socket stalls the edge-triggered read loops that read
    // until EWOULDBLOCK. The webgate listener is blocking and its connections
    // must be too since it waits for the request with a receive timeout.
    int listener_flags, flags;
    if ((listener_flags = fcntl((int)fd, F_GETFL)) == -1 || (flags = fcntl(socket, F_GETFL)) == -1) {
        int err = errno;
        close(socket);
        return err;
    }
    if ((listener_flags & O_NONBLOCK) != 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == -1) {
        int err = errno;
        close(socket);
        return err;
    }

    *addrlen = (int)socklen;
    *result = socket;
    return 0;
}

int sys_recv(uintptr_t fd, uint8_t *buffer, size_t size, size_t *result)
{
    int ret;
    int isize = (int)min_size_t(size, INT_MAX);
    if ((ret = recv((int)fd, (char *) buffer, isize, 0)) < 0) {
        return errno;
    }

    *result = (size_t) ret;
    return 0;
}

int sys_send(uintptr_t fd, const uint8_t *buffer, size_t size, size_t *result)
{
    int ret;
    int isize = (int)min_size_t(size, INT_MAX);
    if ((ret = send((int)fd, (const char *) buffer, isize, 0)) < 0) {
        return errno;
    }

    *result = (size_t) ret;
    return 0;
}

int sys_getsockname(uintptr_t fd, struct sockaddr_storage *result)
{
    int ret;
    socklen_t len = sizeof(*result);
    if ((ret = getsockname((int)fd, (struct sockaddr *)result, &len)) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    return ERR_OK;
}

int sys_getpeername(uintptr_t fd, struct sockaddr_storage *result)
{
    int ret;
    socklen_t len = sizeof(*result);
    if ((ret = getpeername((int)fd, (struct sockaddr *)result, &len)) != 0) {
        return ERR_UNSUCCESSFUL;
    }
    return ERR_OK;
}

bool sys_would_block(int err)
{
    return err == EWOULDBLOCK;
}

int sys_getrandom(uint8_t *buffer, size_t size)
{
    if (fread(buffer, size, 1, g_Random) != 1)
        return 1;
    return 0;
}

void* ThreadProc(void* param)
{
    Thread *thread = (Thread *) param;
    thread->start(thread->param);
    return 0;
}

int sys_thread_create(Thread *thread, sys_thread_start_t start, void *param)
{
    int err;

    thread->start = start;
    thread->param = param;

    pthread_attr_t attr;
    if ((err = pthread_attr_init(&attr)) != 0) {
        log_error("pthread_attr_init failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    pthread_t hThread;
    err = pthread_create(&hThread, &attr, ThreadProc, thread);
    pthread_attr_destroy(&attr);

    if (err != 0) {
        log_error("pthread_create failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    thread->handle = (uintptr_t) hThread;
    return 0;
}

int sys_thread_join(Thread *thread)
{
    if (thread->handle == 0) {
        return ERR_UNSUCCESSFUL;
    }

    pthread_t hThread = (pthread_t) thread->handle;
    void* retval;
    if (pthread_join(hThread, &retval) != 0) {
        return ERR_UNSUCCESSFUL;
    }

    thread->handle = 0;
    return 0;
}

int sys_thread_detach(Thread *thread)
{
    if (thread->handle == 0) {
        return ERR_UNSUCCESSFUL;
    }

    pthread_t hThread = (pthread_t) thread->handle;
    int err = pthread_detach(hThread);
    thread->handle = 0;
    return err != 0 ? ERR_UNSUCCESSFUL : 0;
}

int sys_mutex_init(Mutex *mtx)
{
    int err;

    pthread_mutexattr_t attr;
    if ((err = pthread_mutexattr_init(&attr)) != 0) {
        log_error("pthread_mutexattr_init failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    if ((err = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE)) != 0) {
        pthread_mutexattr_destroy(&attr);
        log_error("failed to make the mutex recursive, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    err = pthread_mutex_init(&mtx->section, &attr);
    pthread_mutexattr_destroy(&attr);

    if (err != 0) {
        log_error("pthread_mutex_init failed, err: %d", err);
    }

    return 0;
}

int sys_mutex_free(Mutex *mtx)
{
    int err;
    if ((err = pthread_mutex_destroy(&mtx->section)) != 0) {
        log_error("pthread_mutex_destroy failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }
    return 0;
}

void sys_mutex_lock(Mutex *mtx)
{
    int err;
    if ((err = pthread_mutex_lock(&mtx->section)) != 0) {
        log_error("pthread_mutex_lock failed, err: %d", err);
        abort();
    }
}

bool sys_mutex_try_lock(Mutex *mtx)
{
    int err;
    if ((err = pthread_mutex_trylock(&mtx->section)) != 0) {
        if (err != EBUSY) {
            log_error("pthread_mutex_lock failed, err: %d", err);
            abort();
        }
        return false;
    }
    return true;
}

void sys_mutex_unlock(Mutex *mtx)
{
    int err;
    if ((err = pthread_mutex_unlock(&mtx->section)) != 0) {
        log_error("pthread_mutex_unlock failed, err: %d", err);
        abort();
    }
}

int sys_create_dir(const char *path)
{
    char buffer[4096];
    size_t len = strlen(path);
    if (len == 0 || sizeof(buffer) <= len) {
        log_error("Invalid folder '%s'", path);
        return ERR_UNSUCCESSFUL;
    }
    memcpy(buffer, path, len + 1);

    // Creates each parent in turn. The first character is skipped so an
    // absolute path doesn't try to create "".
    for (size_t idx = 1; idx <= len; ++idx) {
        if (buffer[idx] != '/' && buffer[idx] != 0) {
            continue;
        }
        char saved = buffer[idx];
        buffer[idx] = 0;
        if (mkdir(buffer, 0700) != 0 && errno != EEXIST) {
            log_error("Couldn't create the folder '%s' (errno: %d)", buffer, errno);
            return ERR_UNSUCCESSFUL;
        }
        buffer[idx] = saved;
    }

    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
        log_error("'%s' isn't a folder", path);
        return ERR_UNSUCCESSFUL;
    }
    return 0;
}

int sys_get_app_data_dir(char *result, size_t size)
{
    // Only an absolute $XDG_DATA_HOME is used, as the XDG spec says.
    const char *xdg = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    if (xdg != NULL && xdg[0] == '/') {
        stbsp_snprintf(result, (int)size, "%s/opentyria", xdg);
    } else if (home != NULL && home[0] != 0) {
        stbsp_snprintf(result, (int)size, "%s/.local/share/opentyria", home);
    } else {
        log_error("$HOME isn't set so there's no folder to keep the database in");
        return ERR_UNSUCCESSFUL;
    }

    // "//" when $HOME is "/" is harmless but a trailing one isn't expected.
    size_t len = strlen(result);
    while (len > 1 && result[len - 1] == '/') {
        result[--len] = 0;
    }
    return sys_create_dir(result);
}
