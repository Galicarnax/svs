#define _GNU_SOURCE

#include "svdir.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// O_PATH: search permission on the directory is enough, as it is for sv.
#define DIR_FLAGS (O_PATH | O_DIRECTORY | O_CLOEXEC)

static void unknown(struct sv_status *st, int err)
{
    memset(st, 0, sizeof(*st));
    st->state = SV_UNKNOWN;
    st->err = err;
}

// Fill in *sv for the entry called name. Returns 1 if it is a service,
// 0 if it is to be skipped, -1 if out of memory.
static int load_service(int dfd, const char *name, struct service *sv)
{
    memset(sv, 0, sizeof(*sv));
    unknown(&sv->status, 0);
    unknown(&sv->log, 0);

    struct stat sb;
    if (fstatat(dfd, name, &sb, 0) == -1)
    {
        int err = errno;
        if (fstatat(dfd, name, &sb, AT_SYMLINK_NOFOLLOW) == -1 || !S_ISLNK(sb.st_mode))
            return 0;
        unknown(&sv->status, err);
    }
    else if (!S_ISDIR(sb.st_mode))
    {
        return 0;
    }
    else
    {
        int fd = openat(dfd, name, DIR_FLAGS);
        if (fd == -1)
        {
            unknown(&sv->status, errno);
        }
        else
        {
            runit_read(fd, &sv->status);

            int logfd = openat(fd, "log", DIR_FLAGS);
            if (logfd != -1)
            {
                sv->has_log = 1;
                runit_read(logfd, &sv->log);
                close(logfd);
            }
            else if (errno != ENOENT && errno != ENOTDIR)
            {
                sv->has_log = 1;
                unknown(&sv->log, errno);
            }
            close(fd);
        }
    }

    sv->name = strdup(name);
    return sv->name ? 1 : -1;
}

// Hand the statuses that could not be checked against supervise/ok to
// runit_verify, all at once. If memory runs out they stay as recorded.
static void verify(struct svdir *dir)
{
    size_t n = 0;
    for (size_t i = 0; i < dir->count; i++)
    {
        n += (size_t)(dir->services[i].status.unverified != 0);
        n += (size_t)(dir->services[i].log.unverified != 0);
    }
    if (n == 0) return;

    struct sv_status **list = malloc(n * sizeof(*list));
    if (!list) return;

    size_t k = 0;
    for (size_t i = 0; i < dir->count; i++)
    {
        struct service *sv = &dir->services[i];
        if (sv->status.unverified) list[k++] = &sv->status;
        if (sv->log.unverified) list[k++] = &sv->log;
    }
    runit_verify(list, n);
    free(list);
}

static int by_name(const void *a, const void *b)
{
    const struct service *x = a;
    const struct service *y = b;
    return strcmp(x->name, y->name);
}

int svdir_scan(const char *path, struct svdir *dir)
{
    dir->services = NULL;
    dir->count = 0;

    DIR *d = opendir(path);
    if (!d) return -1;
    int dfd = dirfd(d);
    if (dfd == -1)
    {
        int err = errno;
        closedir(d);
        errno = err;
        return -1;
    }

    size_t cap = 0;
    int err = 0;
    for (;;)
    {
        errno = 0;
        struct dirent *e = readdir(d);
        if (!e)
        {
            err = errno;
            break;
        }
        if (e->d_name[0] == '.') continue;

        if (dir->count == cap)
        {
            size_t newcap = cap ? cap * 2 : 32;
            struct service *p = realloc(dir->services, newcap * sizeof(*p));
            if (!p)
            {
                err = ENOMEM;
                break;
            }
            dir->services = p;
            cap = newcap;
        }

        int r = load_service(dfd, e->d_name, &dir->services[dir->count]);
        if (r == -1)
        {
            err = ENOMEM;
            break;
        }
        dir->count += (size_t)r;
    }
    closedir(d);

    if (err)
    {
        svdir_free(dir);
        errno = err;
        return -1;
    }

    verify(dir);

    if (dir->count > 1)
        qsort(dir->services, dir->count, sizeof(*dir->services), by_name);
    return 0;
}

static int failed_with(const struct sv_status *st, int err)
{
    return st->state == SV_UNKNOWN && st->err == err;
}

int svdir_has_error(const struct svdir *dir, int err)
{
    for (size_t i = 0; i < dir->count; i++)
    {
        const struct service *sv = &dir->services[i];
        if (failed_with(&sv->status, err)) return 1;
        if (sv->has_log && failed_with(&sv->log, err)) return 1;
    }
    return 0;
}

void svdir_free(struct svdir *dir)
{
    for (size_t i = 0; i < dir->count; i++) free(dir->services[i].name);
    free(dir->services);
    dir->services = NULL;
    dir->count = 0;
}
