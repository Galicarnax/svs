#ifndef SVS_CHECK_H
#define SVS_CHECK_H

#include "svdir.h"

// Verdicts, in order of precedence. They are the exit codes of `svs -q`.
enum
{
    CHECK_OK = 0,
    CHECK_EMPTY = 1,   // no services in the directory
    CHECK_FAILED = 2,  // at least one service is down but wants to be up
    CHECK_UNKNOWN = 3, // at least one service is unsupervised or unreadable
};

// Log services count like the services they belong to.

int check_run(const struct svdir *dir);

#endif
