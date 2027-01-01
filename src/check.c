#include "check.h"

int check_run(const struct svdir *dir)
{
    if (dir->count == 0) return CHECK_EMPTY;

    int failed = 0;
    int unknown = 0;
    for (size_t i = 0; i < dir->count; i++)
    {
        switch (dir->services[i].status.state)
        {
        case SV_FAILED:
            failed++;
            break;
        case SV_UNKNOWN:
            unknown++;
            break;
        default:
            break;
        }
    }

    if (failed) return CHECK_FAILED;
    if (unknown) return CHECK_UNKNOWN;
    return CHECK_OK;
}
