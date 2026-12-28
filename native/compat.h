#ifndef COMPAT_H
#define COMPAT_H
#include <string.h>
#include <stdlib.h>

#ifdef __WATCOMC__
double watcom_strtod(const char* nptr, char** endptr)
{
    double result;
    if (sscanf(nptr, "%lf", &result) != 1) {
        if (endptr) *endptr = const_cast<char*>(nptr);
        return 0.0;
    }
    if (endptr) *endptr = const_cast<char*>(nptr) + strlen(nptr);
    return result;
}

int watcom_rand() {
    return rand();
}
#endif

#endif // COMPAT_H