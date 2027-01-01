#define _GNU_SOURCE

#include "runit.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// supervise/status, as written by runsv (and daemontools' supervise):
//
//   bytes 0-7    time of the last state change, TAI64 seconds, big-endian
//   bytes 8-11   nanoseconds
//   bytes 12-15  pid, little-endian
//   byte  16     paused
//   byte  17     'u' if the service wants to be up, 'd' otherwise
//   byte  18     TERM has been sent
//   byte  19     0 down, 1 run, 2 finish
//
// runsv writes the file under another name and renames it, so a reader
// never sees a partial update.
#define STATUS_SIZE 20

enum
{
    PHASE_DOWN = 0,
    PHASE_RUN = 1,
    PHASE_FINISH = 2,
};

// TAI64 label of the Unix epoch, as runit computes it (2^62 + 10 s).
#define TAI_EPOCH 4611686018427387914ULL

// Read up to size bytes; returns the number read (short only at end of
// file) or -1.
static ssize_t read_full(int fd, unsigned char *buf, size_t size)
{
    size_t got = 0;
    while (got < size)
    {
        ssize_t n = read(fd, buf + got, size - got);
        if (n == -1)
        {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) break;
        got += (size_t)n;
    }
    return (ssize_t)got;
}

static enum sv_state derive_state(int phase, int paused, int want_up)
{
    switch (phase)
    {
    case PHASE_DOWN:
        return want_up ? SV_FAILED : SV_STOPPED;
    case PHASE_RUN:
        if (paused) return SV_PAUSED;
        if (!want_up) return SV_STOPPING;
        return SV_RUNNING;
    case PHASE_FINISH:
        if (paused) return SV_PAUSED;
        if (!want_up) return SV_STOPPING;
        return SV_FINISHING;
    default:
        return SV_UNKNOWN;
    }
}

void runit_read(int dirfd, struct sv_status *st)
{
    memset(st, 0, sizeof(*st));
    st->state = SV_UNKNOWN;

    // O_NONBLOCK: never hang on something that is not a regular file.
    int fd = openat(dirfd, "supervise/status", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd == -1)
    {
        st->err = errno;
        return;
    }

    // One byte more than needed, to notice a file that is too long.
    unsigned char b[STATUS_SIZE + 1];
    ssize_t n = read_full(fd, b, sizeof(b));
    int read_errno = errno;
    close(fd);
    if (n == -1)
    {
        st->err = read_errno;
        return;
    }
    if (n != STATUS_SIZE)
    {
        st->err = EPROTO;
        return;
    }

    struct stat sb;
    int normally_up;
    if (fstatat(dirfd, "down", &sb, 0) == 0)
    {
        normally_up = 0;
    }
    else if (errno == ENOENT)
    {
        normally_up = 1;
    }
    else
    {
        st->err = errno;
        return;
    }

    int phase = b[19];
    enum sv_state state = derive_state(phase, b[16] != 0, b[17] == 'u');
    if (state == SV_UNKNOWN)
    {
        st->err = EPROTO;
        return;
    }

    unsigned long long tai = 0;
    for (int i = 0; i < 8; i++) tai = (tai << 8) | b[i];

    unsigned long pid = 0;
    for (int i = 15; i >= 12; i--) pid = (pid << 8) | b[i];

    st->state = state;
    st->finish = (phase == PHASE_FINISH);
    st->pid = (pid_t)pid;
    st->normally_up = normally_up;
    st->since = tai >= TAI_EPOCH ? (long long)(tai - TAI_EPOCH) : 0;
}
