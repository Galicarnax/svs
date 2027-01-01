#ifndef SVS_PROC_H
#define SVS_PROC_H

#include <stddef.h>
#include <sys/types.h>

// Write the name of the user that process pid runs as into user, or the
// numeric UID if that user has no passwd entry. Returns 0, or -1 if the
// process cannot be examined (it has exited, or /proc is not readable).
int proc_user(pid_t pid, char *user, size_t user_size);

#endif
