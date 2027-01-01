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
    SV_STOPPING,  // on its way down: TERM sent, or finish script running
    SV_UNSUPERVISED, // no runsv is running for it
    SV_UNKNOWN,   // could not be read; see err
};

struct sv_status
{
    enum sv_state state;
    int finish;       // paused or stopping while in the finish script
    pid_t pid;        // 0 if there is no process
    int normally_up;  // no `down` file: started on boot (not set if unknown)
    long long since;  // Unix time of the last state change
    int err;          // errno, when state is SV_UNKNOWN
};

// Read the status of the service whose directory is open at dirfd.
// Always fills in every field of *st.
void runit_read(int dirfd, struct sv_status *st);

#endif
