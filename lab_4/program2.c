#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#include "library.h"


static prime_count_func *prime_count = NULL;
static convert_func *convert = NULL;

static void *lib_handle = NULL;
static int current_impl = 1;

static int prime_count_stub(int a, int b) {
    (void)a; (void)b; return -1;
}
static char *convert_stub(int x) {
    (void)x; return NULL;
}

static int load_library(const char *path) {
    if (lib_handle) {
        dlclose(lib_handle);
        lib_handle = NULL;
    }
    prime_count = NULL;
    convert = NULL;

    lib_handle = dlopen(path, RTLD_LOCAL | RTLD_NOW);
    if (!lib_handle) {
        fprintf(stderr, "Ошибка загрузки %s: %s\n", path, dlerror());
        prime_count = prime_count_stub;
        convert = convert_stub;
        return -1;
    }

    prime_count = (prime_count_func *)dlsym(lib_handle, "prime_count");
    if (!prime_count) {
        fprintf(stderr, "Не найдена функция prime_count: %s\n", dlerror());
        prime_count = prime_count_stub;
    }

    convert = (convert_func *)dlsym(lib_handle, "convert");
    if (!convert) {
        fprintf(stderr, "Не найдена функция convert: %s\n", dlerror());
        convert = convert_stub;
    }
    return 0;
}

int main(void) {
    if (load_library("./libimpl1.so") != 0) {
        return EXIT_FAILURE;
    }

    char line[1024];

    while (1) {
        printf("[impl%d] > ", current_impl);
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) break;

        int cmd = -1;
        if (sscanf(line, "%d", &cmd) != 1) {
            printf("Ошибка: не удалось разобрать команду\n");
            continue;
        }

        if (cmd == 0) {
            current_impl = (current_impl == 1) ? 2 : 1;
            const char *path = (current_impl == 1) ? "./libimpl1.so"
                                                   : "./libimpl2.so";
            if (load_library(path) != 0) {
                printf("Не удалось переключиться на impl%d\n", current_impl);
            } else {
                printf("Переключено на реализацию №%d (%s)\n",
                       current_impl, path);
            }
        } else if (cmd == 1) {
            int a, b;
            if (sscanf(line, "1 %d %d", &a, &b) != 3) {
                printf("Использование: 1 a b\n");
                continue;
            }
            if (a < 1 || b < 1) {
                printf("Ошибка: a и b должны быть натуральными\n");
                continue;
            }
            int res = prime_count(a, b);
            printf("prime_count(%d, %d) = %d\n", a, b, res);
        } else if (cmd == 2) {
            int x;
            if (sscanf(line, "2 %d", &x) != 2) {
                printf("Использование: 2 x\n");
                continue;
            }
            char *s = convert(x);
            if (s) {
                printf("convert(%d) = %s\n", x, s);
                free(s);
            } else {
                printf("Ошибка преобразования\n");
            }
        } else {
            printf("Неизвестная команда: %d\n", cmd);
        }
    }

    if (lib_handle) {
        dlclose(lib_handle);
    }
    return 0;
}
