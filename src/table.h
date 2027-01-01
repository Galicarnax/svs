#ifndef SVS_TABLE_H
#define SVS_TABLE_H

#include "svdir.h"
#include "term.h"

// Print the status of every service as a table on stdout.
void table_print(const struct svdir *dir, const struct term *t);

#endif
