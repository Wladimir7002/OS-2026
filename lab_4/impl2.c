#include "library.h"
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif


EXPORT int prime_count(int a, int b) {
    if (a > b) {
        int t = a;
        a = b;
        b = t;
    }
    if (b < 2) {
        return 0;
    }
    if (a < 2) {
        a = 2;
    }

    unsigned char *sieve = (unsigned char *)malloc((size_t)b + 1);
    if (!sieve) {
        return -1;
    }

    memset(sieve, 1, (size_t)b + 1);
    sieve[0] = sieve[1] = 0;

    for (int p = 2; (long long)p * p <= b; p++) {
        if (sieve[p]) {
            for (long long m = (long long)p * p; m <= b; m += p) {
                sieve[m] = 0;
            }
        }
    }

    int count = 0;
    for (int i = a; i <= b; i++) {
        count += sieve[i];
    }

    free(sieve);
    return count;
}

EXPORT char *convert(int x) {
    int negative = x < 0;
    unsigned int ux = negative ? (unsigned int)(-x) : (unsigned int)x;

    char tmp[64];
    int pos = 0;

    if (ux == 0) {
        tmp[pos++] = '0';
    } else {
        while (ux > 0) {
            tmp[pos++] = (char)('0' + (ux % 3u));
            ux /= 3u;
        }
    }

    int len = pos + (negative ? 1 : 0);
    char *result = (char *)malloc((size_t)len + 1);
    if (!result) {
        return NULL;
    }

    int idx = 0;
    if (negative) {
        result[idx++] = '-';
    }
    for (int i = pos - 1; i >= 0; i--) {
        result[idx++] = tmp[i];
    }
    result[idx] = '\0';
    return result;
}
