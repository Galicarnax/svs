#ifndef SVS_PROC_H
#define SVS_PROC_H

#include <stddef.h>
#include <sys/types.h>

// Write the name of the user that process pid runs as into user.
// Returns 0, or -1 if it cannot be determined.
int proc_user(pid_t pid, char *user, size_t user_size);

#endif
