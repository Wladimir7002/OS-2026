#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "library.h"

int main(void) {
    char line[1024];

    while (1) {
        printf("> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }

        int cmd = -1;
        if (sscanf(line, "%d", &cmd) != 1) {
            printf("Ошибка: не удалось разобрать команду\n");
            continue;
        }

        if (cmd == 1) {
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
                printf("Ошибка выделения памяти\n");
            }
        } else if (cmd == 0) {
            printf("Программа №1 не поддерживает переключение реализаций\n");
        } else {
            printf("Неизвестная команда: %d\n", cmd);
        }
    }
    return 0;
}
