#define _GNU_SOURCE

#include "runit.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "locks.h"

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

// `sv once` leaves a service running with "want down", so that alone does
// not mean it is stopping. While the run script is alive, it is stopping
// only if TERM has been sent to it. runsv clears the TERM flag when the
// process exits; a finish script running with "want down" is the tail end
// of a stop.
static enum sv_state derive_state(int phase, int paused, int want_up, int term_sent)
{
    switch (phase)
    {
    case PHASE_DOWN:
        return want_up ? SV_FAILED : SV_STOPPED;
    case PHASE_RUN:
        if (paused) return SV_PAUSED;
        if (!want_up && term_sent) return SV_STOPPING;
        return SV_RUNNING;
    case PHASE_FINISH:
        if (paused) return SV_PAUSED;
        if (!want_up) return SV_STOPPING;
        return SV_FINISHING;
    default:
        return SV_UNKNOWN;
    }
}

// Is a runsv process supervising this directory? runsv keeps the FIFO
// supervise/ok open for reading, so opening it for writing without
// blocking succeeds only while runsv is alive. This is the test sv makes;
// without it a status file left behind by a dead runsv reads as healthy.
// Returns 1, 0, or -1 with errno set.
static int supervised(int dirfd)
{
    int fd = openat(dirfd, "supervise/ok", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd != -1)
    {
        close(fd);
        return 1;
    }
    // ENXIO: nobody has the FIFO open. ENOENT: runsv was never started here.
    if (errno == ENXIO || errno == ENOENT) return 0;
    return -1;
}

void runit_read(int dirfd, struct sv_status *st)
{
    memset(st, 0, sizeof(*st));
    st->state = SV_UNKNOWN;

    // First the one thing that needs no access to supervise/.
    struct stat sb;
    if (fstatat(dirfd, "down", &sb, 0) == 0)
    {
        st->normally_up = 0;
    }
    else if (errno == ENOENT)
    {
        st->normally_up = 1;
    }
    else
    {
        st->err = errno;
        return;
    }
    st->boot_known = 1;

    // Without permission to open supervise/ok the question stays open;
    // go on and see whether the status itself can be read.
    int alive = supervised(dirfd);
    int unverified = 0;
    if (alive == -1)
    {
        if (errno != EACCES)
        {
            st->err = errno;
            return;
        }
        unverified = 1;
    }

    if (alive == 0)
    {
        st->state = SV_UNSUPERVISED;
        return;
    }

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

    int phase = b[19];
    enum sv_state state = derive_state(phase, b[16] != 0, b[17] == 'u', b[18] != 0);
    if (state == SV_UNKNOWN)
    {
        st->err = EPROTO;
        return;
    }

    unsigned long long tai = 0;
    for (int i = 0; i < 8; i++) tai = (tai << 8) | b[i];

    unsigned long pid = 0;
    for (int i = 15; i >= 12; i--) pid = (pid << 8) | b[i];

    if (unverified)
    {
        st->unverified = 1;
        // The lock file may be stat'ed by anyone who can enter supervise/.
        if (fstatat(dirfd, "supervise/lock", &sb, 0) == 0)
        {
            st->has_lock = 1;
            st->lock_dev = sb.st_dev;
            st->lock_ino = sb.st_ino;
        }
    }

    st->state = state;
    st->finish = (phase == PHASE_FINISH);
    st->pid = (pid_t)pid;
    st->since = tai >= TAI_EPOCH ? (long long)(tai - TAI_EPOCH) : 0;
}

static void set_unsupervised(struct sv_status *st)
{
    st->state = SV_UNSUPERVISED;
    st->finish = 0;
    st->pid = 0;
    st->since = 0;
}

// The state names a process, and that process does not exist. A live runsv
// records the exit of its process at once, so such a record is stale.
// (EPERM from kill means the process exists but belongs to someone else.)
static int process_gone(const struct sv_status *st)
{
    switch (st->state)
    {
    case SV_RUNNING:
    case SV_FINISHING:
    case SV_PAUSED:
    case SV_STOPPING:
        return st->pid > 0 && kill(st->pid, 0) == -1 && errno == ESRCH;
    default:
        return 0;
    }
}

void runit_verify(struct sv_status **sts, size_t n)
{
    if (n == 0) return;

    // held[i]: the lock of sts[i] is listed in /proc/locks.
    struct lock_table locks;
    char *held = calloc(n, 1);
    if (held && locks_load(&locks) == 0)
    {
        for (size_t i = 0; i < n; i++)
        {
            held[i] = sts[i]->has_lock && locks_held(&locks, sts[i]->lock_dev, sts[i]->lock_ino);
        }
        locks_free(&locks);
    }

    for (size_t i = 0; i < n; i++)
    {
        struct sv_status *st = sts[i];
        st->unverified = 0;
        if (held && held[i]) continue; // runsv is alive

        // Not listed. That means "not locked" only if lookups are known to
        // work for files on this device.
        int lookups_work = 0;
        if (held && st->has_lock)
        {
            for (size_t j = 0; j < n && !lookups_work; j++)
            {
                lookups_work = held[j] && sts[j]->lock_dev == st->lock_dev;
            }
        }

        if (lookups_work || process_gone(st)) set_unsupervised(st);
    }

    free(held);
}
