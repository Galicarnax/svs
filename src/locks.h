#ifndef SVS_LOCKS_H
#define SVS_LOCKS_H

#include <stddef.h>
#include <sys/types.h>

// The exclusive file locks held on the system, as listed in /proc/locks.
// A lock is identified there by the device and inode of the locked file,
// so anyone who can stat a file can tell whether it is locked, without
// being allowed to open it.
struct lock_id
{
    unsigned int major;
    unsigned int minor;
    unsigned long long ino;
};

struct lock_table
{
    struct lock_id *ids;
    size_t count;
};

// Read /proc/locks. Returns 0, or -1 if it cannot be read; the table is
// empty then, and locks_free is still safe to call.
int locks_load(struct lock_table *t);

// Whether an exclusive lock is held on the file with this device and inode.
int locks_held(const struct lock_table *t, dev_t dev, ino_t ino);

void locks_free(struct lock_table *t);

#endif
