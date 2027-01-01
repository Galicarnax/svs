#define _GNU_SOURCE

#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "svdir.h"
#include "table.h"
#include "term.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

#define DEFAULT_SVDIR "/var/service"

// Exit codes for errors, after the daemontools and runit convention. They
// are kept apart from the check results (0 to 3, see check.h) so that a
// script can tell "a service failed" from "svs could not look".
enum
{
    EXIT_USAGE = 100,
    EXIT_ERROR = 111,
};

enum mode
{
    MODE_TABLE,
    MODE_QUIET,
    MODE_LIST,
};

static const char usage_line[] = "usage: svs [-d dir] [-q | -l] [-c when] [-a]";

static void print_help(void)
{
    puts("Usage: svs [-d dir] [-q | -l] [-c when] [-a]\n"
         "\n"
         "Show the status of the services in a runit service directory.\n"
         "\n"
         "  -d, --dir=DIR     service directory (default: $SVDIR, or " DEFAULT_SVDIR ")\n"
         "  -q, --quiet       print nothing; report through the exit status\n"
         "  -l, --list        like -q, but name the services that are not well\n"
         "  -c, --color=WHEN  colour the output: auto (default), always or never\n"
         "  -a, --ascii       use ASCII characters only\n"
         "  -h, --help        show this help\n"
         "  -v, --version     show the version\n"
         "\n"
         "Exit status with -q and -l:\n"
         "  0  every service is running, paused, stopping, finishing or stopped\n"
         "  1  the service directory is empty\n"
         "  2  a service is down but should be up\n"
         "  3  a service has no supervisor or cannot be read\n"
         "Otherwise 0. On a usage error 100; if the directory cannot be read 111.");
}

// Report a usage error and exit. msg may be NULL when getopt has already
// printed one.
static void usage_error(const char *msg)
{
    if (msg) fprintf(stderr, "svs: %s\n", msg);
    fprintf(stderr, "%s\n", usage_line);
    exit(EXIT_USAGE);
}

int main(int argc, char *argv[])
{
    static const struct option long_options[] = {
        {"dir", required_argument, NULL, 'd'}, {"quiet", no_argument, NULL, 'q'},
        {"list", no_argument, NULL, 'l'},      {"color", required_argument, NULL, 'c'},
        {"ascii", no_argument, NULL, 'a'},     {"help", no_argument, NULL, 'h'},
        {"version", no_argument, NULL, 'v'},   {NULL, 0, NULL, 0},
    };

    enum mode mode = MODE_TABLE;
    int quiet = 0;
    int list = 0;
    const char *svdir = NULL;
    enum color_mode color_mode = COLOR_AUTO;
    int ascii = 0;

    int opt;
    while ((opt = getopt_long(argc, argv, "d:qlc:ahv", long_options, NULL)) != -1)
    {
        switch (opt)
        {
        case 'd':
            svdir = optarg;
            break;
        case 'q':
            quiet = 1;
            break;
        case 'l':
            list = 1;
            break;
        case 'c':
            if (term_parse_color_mode(optarg, &color_mode) == -1)
                usage_error("the argument of -c must be auto, always or never");
            break;
        case 'a':
            ascii = 1;
            break;
        case 'h':
            print_help();
            return 0;
        case 'v':
            puts("svs version " VERSION);
            return 0;
        default:
            usage_error(NULL);
        }
    }

    if (optind < argc) usage_error("unexpected argument");
    if (quiet && list) usage_error("-q and -l cannot be used together");
    if (quiet) mode = MODE_QUIET;
    if (list) mode = MODE_LIST;

    if (svdir)
    {
        if (!*svdir) usage_error("the argument of -d is empty");
    }
    else
    {
        svdir = getenv("SVDIR");
        if (!svdir)
            svdir = DEFAULT_SVDIR;
        else if (!*svdir)
            usage_error("SVDIR is set but empty");
    }

    struct svdir dir;
    if (svdir_scan(svdir, &dir) == -1)
    {
        fprintf(stderr, "svs: cannot read %s: %s\n", svdir, strerror(errno));
        return EXIT_ERROR;
    }

    int ret = 0;
    switch (mode)
    {
    case MODE_QUIET:
        ret = check_run(&dir, NULL);
        break;
    case MODE_LIST:
        ret = check_run(&dir, stdout);
        break;
    case MODE_TABLE:
    {
        struct term term;
        term_init(&term, color_mode, ascii);
        table_print(&dir, &term);
        break;
    }
    }

    if (fflush(stdout) == EOF || ferror(stdout))
    {
        fprintf(stderr, "svs: write error: %s\n", strerror(errno));
        ret = EXIT_ERROR;
    }
    else if (mode == MODE_TABLE && geteuid() != 0 && svdir_has_error(&dir, EACCES))
    {
        // runsv creates supervise/ with mode 0700, so for system services
        // this is what an ordinary user gets.
        fprintf(stderr, "svs: permission denied for some services; their supervise directory is closed to this user\n");
    }

    svdir_free(&dir);
    return ret;
}
