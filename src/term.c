#include "term.h"

#include <langinfo.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static const char *const sgr[] = {
    [C_NONE] = "",
    [C_BOLD] = "\033[1m",
    [C_ITALIC] = "\033[3m",
    [C_GREEN] = "\033[0;32m",
    [C_RED] = "\033[0;31m",
    [C_YELLOW] = "\033[0;33m",
    [C_GRAY] = "\033[0;90m",
    [C_WHITE] = "\033[0;37m",
    [C_BLUE] = "\033[0;34m",
    [C_CYAN] = "\033[0;36m",
    [C_MAGENTA] = "\033[0;35m",
    [C_ORANGE] = "\033[0;38;5;208m",
};

int term_parse_color_mode(const char *s, enum color_mode *mode)
{
    if (strcmp(s, "auto") == 0)
        *mode = COLOR_AUTO;
    else if (strcmp(s, "always") == 0)
        *mode = COLOR_ALWAYS;
    else if (strcmp(s, "never") == 0)
        *mode = COLOR_NEVER;
    else
        return -1;
    return 0;
}

static int env_is(const char *name, const char *value)
{
    const char *v = getenv(name);
    return v && strcmp(v, value) == 0;
}

static int env_is_set(const char *name)
{
    const char *v = getenv(name);
    return v && *v;
}

static int locale_is_utf8(void)
{
    // Only the character set is taken from the environment; everything
    // else (sorting, number formats) stays in the C locale.
    setlocale(LC_CTYPE, "");
    const char *codeset = nl_langinfo(CODESET);
    return strcasecmp(codeset, "UTF-8") == 0 || strcasecmp(codeset, "UTF8") == 0;
}

void term_init(struct term *t, enum color_mode mode, int force_ascii)
{
    switch (mode)
    {
    case COLOR_ALWAYS:
        t->color = 1;
        break;
    case COLOR_NEVER:
        t->color = 0;
        break;
    default:
        t->color = isatty(STDOUT_FILENO) && !env_is_set("NO_COLOR") && env_is_set("TERM") && !env_is("TERM", "dumb");
        break;
    }

    t->utf8 = !force_ascii && locale_is_utf8() && !env_is("TERM", "linux");
}

const char *term_start(const struct term *t, enum color c)
{
    return t->color ? sgr[c] : "";
}

const char *term_end(const struct term *t, enum color c)
{
    return t->color && c != C_NONE ? "\033[0m" : "";
}
