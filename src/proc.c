#include "proc.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>

// The real UID is the first number on the "Uid:" line of
// /proc/<pid>/status. (The owner of /proc/<pid> itself is not reliable:
// it is root for a process that dropped privileges on its own.)
int proc_user(pid_t pid, char *user, size_t user_size)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%ld/status", (long)pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;

    unsigned int uid = 0;
    int found = 0;
    char line[256];
    while (fgets(line, sizeof(line), fp))
    {
        if (strncmp(line, "Uid:", 4) == 0)
        {
            found = (sscanf(line + 4, "%u", &uid) == 1);
            break;
        }
    }
    fclose(fp);
    if (!found) return -1;

    struct passwd *pw = getpwuid((uid_t)uid);
    if (pw)
        snprintf(user, user_size, "%s", pw->pw_name);
    else
        snprintf(user, user_size, "%u", uid);
    return 0;
}
