#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define BUF 4096

static void die(const char *msg) {
    write(2, msg, strlen(msg));
    write(2, "\n", 1);
    exit(1);
}

static void write_all(int fd, const void *data, size_t len) {
    const char *p = data;
    while (len) {
        ssize_t n = write(fd, p, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            die("write");
        }
        p += n;
        len -= (size_t)n;
    }
}

static ssize_t read_line(int fd, char **out) {
    size_t cap = 128, len = 0;
    char *buf = malloc(cap);
    if (!buf) die("malloc");

    for (;;) {
        char c;
        ssize_t n = read(fd, &c, 1);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf);
            return -1;
        }
        if (n == 0) {
            if (len == 0) { free(buf); return -1; }
            break;
        }
        if (c == '\n') break;
        if (len + 1 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) { free(buf); die("realloc"); }
            buf = nb;
        }
        buf[len++] = c;
    }
    buf[len] = '\0';
    *out = buf;
    return (ssize_t)len;
}

int main(void) {
    for (;;) {
        char *line = NULL;
        ssize_t len = read_line(0, &line);
        if (len < 0) break;

        for (ssize_t i = 0, j = len - 1; i < j; i++, j--) {
            char t = line[i];
            line[i] = line[j];
            line[j] = t;
        }

        write_all(1, line, (size_t)len);
        write_all(1, "\n", 1);

        free(line);
    }
    return 0;
}
