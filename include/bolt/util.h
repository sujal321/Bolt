#ifndef BOLT_UTIL_H
#define BOLT_UTIL_H

#include <stdarg.h>

#if defined(__GNUC__) || defined(__clang__)
#define BOLT_PRINTF_FORMAT(format_index, first_argument) \
    __attribute__((format(printf, format_index, first_argument)))
#else
#define BOLT_PRINTF_FORMAT(format_index, first_argument)
#endif

/* Print an errno-aware error message. Kept in one place for consistency. */
void log_errno(const char *context);

/* Print a formatted warning without changing errno. */
void log_warning(const char *format, ...)
    BOLT_PRINTF_FORMAT(1, 2);

#endif /* BOLT_UTIL_H */
