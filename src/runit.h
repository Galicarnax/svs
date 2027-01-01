#ifndef SVS_RUNIT_H
#define SVS_RUNIT_H

#include <sys/types.h>

// What a service is doing, as far as its supervise/ directory tells.
enum sv_state
{
    SV_RUNNING,   // run
    SV_FAILED,    // down, but wants to be up
    SV_STOPPED,   // down, and wants to be down
    SV_FINISHING, // the finish script is running
    SV_PAUSED,    // run or finish, paused
    SV_STOPPING,  // run or finish, wants to be down
    SV_UNKNOWN,   // could not be read; see err
};

struct sv_status
{
    enum sv_state state;
    int finish;       // paused or stopping while in the finish script
    pid_t pid;        // 0 if there is no process
    int normally_up;  // no `down` file: started on boot
    long long since;  // Unix time of the last state change
    int err;          // errno, when state is SV_UNKNOWN
};

// Read the status of the service whose directory is open at dirfd.
// Always fills in every field of *st.
void runit_read(int dirfd, struct sv_status *st);

#endif
