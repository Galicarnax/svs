#include "proc.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>

// The real UID comes from the "Uid:" line of /proc/<pid>/status.
int proc_user(pid_t pid, char *user, size_t user_size)
{
    char proc_path[64];
    snprintf(proc_path, sizeof(proc_path), "/proc/%d/status", (int)pid);
    FILE *fp = fopen(proc_path, "r");
    if (!fp) return -1;

    uid_t uid = (uid_t)-1;
    char line[256];
    while (fgets(line, sizeof(line), fp))
    {
        if (strncmp(line, "Uid:", 4) == 0)
        {
            int ruid, euid, suid, fsuid;
            if (sscanf(line, "Uid:\t%d\t%d\t%d\t%d", &ruid, &euid, &suid, &fsuid) == 4)
            {
                uid = ruid;
            }
            break;
        }
    }
    fclose(fp);

    if (uid == (uid_t)-1) return -1;

    struct passwd *pw = getpwuid(uid);
    if (!pw) return -1;

    strncpy(user, pw->pw_name, user_size);
    user[user_size - 1] = '\0';
    return 0;
}
