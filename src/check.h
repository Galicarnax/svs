#ifndef SVS_CHECK_H
#define SVS_CHECK_H

#include <stdio.h>

#include "svdir.h"

// Verdicts, in order of precedence. They are the exit codes of `svs -q`
// and `svs -l`.
enum
{
    CHECK_OK = 0,
    CHECK_EMPTY = 1,   // no services in the directory
    CHECK_FAILED = 2,  // at least one service is down but wants to be up
    CHECK_UNKNOWN = 3, // at least one service is unsupervised or unreadable
};

// Judge every service and return the verdict. Log services count like the
// services they belong to.
//
// If list is not NULL, one line is written to it for every service that
// is not well: a word saying what is wrong ("fail", "unsupervised" or
// "unknown"), a space, and the name. A log service is named "<name>/log".
int check_run(const struct svdir *dir, FILE *list);

#endif
