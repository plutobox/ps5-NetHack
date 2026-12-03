/* NativeAOT glibc names that SharpProspero does not supply. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

void *__dso_handle = &__dso_handle;
extern int prospero_vfscanf(FILE *, const char *, va_list) __asm__("vfscanf");

void *
__sched_cpualloc(size_t cpus)
{
    const size_t bits = sizeof(unsigned long) * 8;
    return calloc(cpus / bits + (cpus % bits != 0), sizeof(unsigned long));
}

void
__sched_cpufree(void *mask)
{
    free(mask);
}

int
__isoc99_fscanf(FILE *stream, const char *format, ...)
{
    va_list args;
    int result;

    va_start(args, format);
    result = prospero_vfscanf(stream, format, args);
    va_end(args);
    return result;
}
