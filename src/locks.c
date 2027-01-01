#define _DEFAULT_SOURCE

#include "locks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysmacros.h>

// A line of /proc/locks:
//
//   14: FLOCK  ADVISORY  WRITE 2404461 00:32:183521 0 EOF
//
// number, kind of lock, advisory or mandatory, READ or WRITE, pid of the
// holder, then major:minor:inode with the device numbers in hexadecimal.
// A lock somebody is waiting for has "->" after the number; those lines
// fail the test on the kind and are skipped.
static int parse_line(const char *line, struct lock_id *id)
{
    char kind[16];
    char access[16];
    if (sscanf(line, "%*u: %15s %*s %15s %*d %x:%x:%llu", kind, access, &id->major, &id->minor, &id->ino) != 5)
        return 0;
    if (strcmp(access, "WRITE") != 0) return 0;
    return strcmp(kind, "FLOCK") == 0 || strcmp(kind, "POSIX") == 0 || strcmp(kind, "OFDLCK") == 0;
}

int locks_load(struct lock_table *t)
{
    t->ids = NULL;
    t->count = 0;

    FILE *fp = fopen("/proc/locks", "r");
    if (!fp) return -1;

    size_t cap = 0;
    char line[256];
    while (fgets(line, sizeof(line), fp))
    {
        struct lock_id id;
        if (!parse_line(line, &id)) continue;

        if (t->count == cap)
        {
            size_t newcap = cap ? cap * 2 : 64;
            struct lock_id *p = realloc(t->ids, newcap * sizeof(*p));
            if (!p)
            {
                fclose(fp);
                locks_free(t);
                return -1;
            }
            t->ids = p;
            cap = newcap;
        }
        t->ids[t->count++] = id;
    }
    fclose(fp);
    return 0;
}

int locks_held(const struct lock_table *t, dev_t dev, ino_t ino)
{
    for (size_t i = 0; i < t->count; i++)
    {
        const struct lock_id *id = &t->ids[i];
        if (id->ino == (unsigned long long)ino && id->major == major(dev) && id->minor == minor(dev)) return 1;
    }
    return 0;
}

void locks_free(struct lock_table *t)
{
    free(t->ids);
    t->ids = NULL;
    t->count = 0;
}
