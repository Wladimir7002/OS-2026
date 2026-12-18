#include "library.h"
#include <stdlib.h>

#ifdef _MSC_VER
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif


static int is_prime_naive(int n) {
    if (n < 2) {
        return 0;
    }
    for (int d = 2; d < n; d++) {
        if (n % d == 0) {
            return 0;
        }
    }
    return 1;
}

EXPORT int prime_count(int a, int b) {
    if (a > b) {
        int t = a;
        a = b;
        b = t;
    }
    int count = 0;
    for (int i = a; i <= b; i++) {
        count += is_prime_naive(i);
    }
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
            tmp[pos++] = (char)('0' + (ux & 1u));
            ux >>= 1;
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
