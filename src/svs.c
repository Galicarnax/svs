#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "svdir.h"
#include "table.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

static void print_version(void)
{
    printf("svs version " VERSION "\n");
}

static void print_help(void)
{
    printf("Usage: svs [options]\n");
    printf("Check the status of services in a runit service directory.\n");
    printf("Without options, svs will pretty-print the status of all services.\n");
    printf("Options:\n");
    printf("  -d <dir>  Specify service directory (default: $SVDIR or /var/service).\n");
    printf("  -q        Quiet mode, only return status code:\n"
           "              1 if no entries in service directory,\n"
           "              2 if at least one service fails,\n"
           "              3 if at least one service cannot be checked,\n"
           "              0 otherwise.\n");
    printf("  -v        Print version information.\n");
    printf("  -h        Print this help message.\n");
}

int main(int argc, char *argv[])
{
    int opt;
    int quiet_mode = 0;
    const char *svdir = NULL;
    while ((opt = getopt(argc, argv, "hqvd:")) != -1)
    {
        switch (opt)
        {
        case 'q':
            quiet_mode = 1;
            break;
        case 'd':
            svdir = optarg;
            break;
        case 'v':
            print_version();
            return 0;
        case 'h':
            print_help();
            return 0;
        default:
            fprintf(stderr, "Unknown option: -%c\n", optopt);
            return 1;
        }
    }

    if (!svdir)
    {
        svdir = getenv("SVDIR");
        if (!svdir)
        {
            svdir = "/var/service";
        }
    }

    struct svdir dir;
    if (svdir_scan(svdir, &dir) == -1)
    {
        fprintf(stderr, "Error: Cannot open %s: %s\n", svdir, strerror(errno));
        return 1;
    }

    int ret = 0;
    if (quiet_mode)
        ret = check_run(&dir);
    else
        table_print(&dir);

    svdir_free(&dir);
    return ret;
}
