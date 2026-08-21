#include "bolt/util.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

void log_errno(const char *context)
{
    const int saved_errno = errno;
    (void)fprintf(stderr, "bolt: %s: %s\n", context, strerror(saved_errno));
}

void log_warning(const char *format, ...)
{
    va_list arguments;

    (void)fputs("bolt: warning: ", stderr);
    va_start(arguments, format);
    (void)vfprintf(stderr, format, arguments);
    va_end(arguments);
    (void)fputc('\n', stderr);
}
