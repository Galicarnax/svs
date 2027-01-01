#ifndef SVS_TERM_H
#define SVS_TERM_H

enum color
{
    C_NONE,
    C_BOLD,
    C_ITALIC,
    C_GREEN,
    C_RED,
    C_YELLOW,
    C_GRAY,
    C_WHITE,
    C_BLUE,
    C_CYAN,
    C_MAGENTA,
    C_ORANGE,
};

enum color_mode
{
    COLOR_AUTO,
    COLOR_ALWAYS,
    COLOR_NEVER,
};

// What standard output can be trusted to display.
struct term
{
    int color; // SGR escape sequences
    int utf8;  // characters outside ASCII
};

// Parse "auto", "always" or "never". Returns 0, or -1 if s is none of them.
int term_parse_color_mode(const char *s, enum color_mode *mode);

// Decide what to send to standard output.
//
// Colour, in COLOR_AUTO mode: only if stdout is a terminal, NO_COLOR is
// not set (https://no-color.org) and TERM is set to something other than
// "dumb".
//
// UTF-8: only if the locale's character set is UTF-8 and the terminal is
// not the Linux console, whose fonts lack the glyphs svs uses. force_ascii
// turns it off regardless.
void term_init(struct term *t, enum color_mode mode, int force_ascii);

// The escape sequence that switches to a colour, and the one that switches
// back. Both are "" when colour is off or c is C_NONE.
const char *term_start(const struct term *t, enum color c);
const char *term_end(const struct term *t, enum color c);

#endif
