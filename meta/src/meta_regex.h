#ifndef META_REGEX_H
#define META_REGEX_H

#include <stddef.h>

#include <meta_common.h>

typedef struct regex_tag *regex;

regex regex_new(void)
   __attribute__((warn_unused_result))
   __attribute__((malloc));

void regex_free(regex p);

status_t regex_comp(regex p, const char *expr)
    __attribute__((nonnull))
    __attribute__((warn_unused_result));

// Return the number of addressable match indices, including the
// full match at index 0, or 0 if no match was found, or -1 on error.
// Individual subexpressions may be unmatched.
// Valid indices are in the range [0, return value).
// A new compilation or execution invalidates previous matches.
int regex_exec(regex p, const char *haystack)
    __attribute__((nonnull))
    __attribute__((warn_unused_result));

// Get start and end offsets of a match. The end offset is exclusive.
// Index 0 is the full match; indices 1..n are subexpressions.
// An unmatched subexpression returns failure with errno set to ENOENT.
// An invalid index is a programming error.
// Output arguments are unchanged on failure.
status_t regex_get_match_index(regex p, int index, size_t *pso, size_t *peo)
    __attribute__((nonnull))
    __attribute__((warn_unused_result));

status_t regex_get_match(regex p, int index, const char *src, char *dest, size_t destsize)
    __attribute__((warn_unused_result, nonnull));

// If buf is NULL and bufsize is 0, function returns the
// required buffer size to store the error message.
size_t regex_error(regex p, char *buf, size_t bufsize);

#endif
