#ifndef HD_INTEGRITY_H
#define HD_INTEGRITY_H

#include <stddef.h>

// Returns a rejection reason, or NULL when the complete file matches its adjacent index.
const char *hd_integrity_check(const char *directory, const char *name, const void *data, size_t size);

#endif
