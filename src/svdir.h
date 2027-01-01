#ifndef SVS_SVDIR_H
#define SVS_SVDIR_H

#include <stddef.h>

#include "runit.h"

struct service
{
    char *name;
    struct sv_status status;
    int has_log; // the service has a log/ subservice
    struct sv_status log;
};

struct svdir
{
    struct service *services; // sorted by name
    size_t count;
};

// Read every service in the directory at path. Returns 0, or -1 with errno
// set; *dir is valid (and empty) in that case too.
//
// Like runsvdir, this skips names that start with a dot and anything that
// is not a directory. A symlink that does not resolve is kept and reported
// as SV_UNKNOWN: it is most likely a service someone meant to enable.
int svdir_scan(const char *path, struct svdir *dir);

// Whether reading any service, or its log service, failed with errno err.
int svdir_has_error(const struct svdir *dir, int err);

void svdir_free(struct svdir *dir);

#endif
