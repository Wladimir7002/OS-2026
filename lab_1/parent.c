#include <stdint.h>
#include <stdbool.h>

#include <unistd.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>

static const char CHILD_PROGRAM_NAME[] = "child";

static ssize_t read_line(int fd, char **out) {
    size_t cap = 128, len = 0;
    char *buf = malloc(cap);
    if (!buf) return -1;

    for (;;) {
        char c;
        ssize_t n = read(fd, &c, 1);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf); return -1;
        }
        if (n == 0) {
            if (len == 0) { free(buf); return -1; }
            break;
        }
        if (c == '\n') break;
        if (len + 1 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) { free(buf); return -1; }
            buf = nb;
        }
        buf[len++] = c;
    }
    buf[len] = '\0';
    *out = buf;
    return (ssize_t)len;
}

static void write_all(int fd, const void *data, size_t len) {
    const char *p = data;
    while (len) {
        ssize_t n = write(fd, p, len);
        if (n < 0) { if (errno == EINTR) continue; exit(EXIT_FAILURE); }
        p += n; len -= (size_t)n;
    }
}

static pid_t spawn_child(const char *progpath, int in_fd, int out_fd) {
    const pid_t child = fork();
    switch (child) {
    case -1: {
        const char msg[] = "error: failed to spawn new process\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        exit(EXIT_FAILURE);
    }
    case 0: {
        say("", (uint32_t)getpid(), ": I'm a child");

        if (dup2(in_fd, STDIN_FILENO) < 0) exit(EXIT_FAILURE);
        if (dup2(out_fd, STDOUT_FILENO) < 0) exit(EXIT_FAILURE);

        char path[1024];
        size_t n = strlen(progpath);
        if (n + 1 + sizeof(CHILD_PROGRAM_NAME) > sizeof(path)) exit(EXIT_FAILURE);
        memcpy(path, progpath, n);
        path[n++] = '/';
        memcpy(path + n, CHILD_PROGRAM_NAME, sizeof(CHILD_PROGRAM_NAME));
        n += sizeof(CHILD_PROGRAM_NAME);

        char *const args[] = { (char *)CHILD_PROGRAM_NAME, NULL };
        execv(path, args);

        const char msg[] = "error: failed to exec into new executable image\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        exit(EXIT_FAILURE);
    }
    default:
        say("", (uint32_t)getpid(), ": I'm a parent");
        return child;
    }
}

int main(int argc, char **argv) {
    if (argc != 1) {
        char msg[1024];
        size_t off = 0;
        const char *usage = "usage: ";
        while (*usage && off < sizeof(msg) - 1) msg[off++] = *usage++;
        const char *a0 = argv[0];
        while (*a0 && off < sizeof(msg) - 1) msg[off++] = *a0++;
        const char *tail = "\n";
        while (*tail && off < sizeof(msg) - 1) msg[off++] = *tail++;
        write(STDERR_FILENO, msg, off);
        exit(EXIT_SUCCESS);
    }

    char progpath[1024];
    {
        ssize_t len = readlink("/proc/self/exe", progpath, sizeof(progpath) - 1);
        if (len == -1) {
            const char msg[] = "error: failed to read full program path\n";
            write(STDERR_FILENO, msg, sizeof(msg) - 1);
            exit(EXIT_FAILURE);
        }
        while (progpath[len] != '/') --len;
        progpath[len] = '\0';
    }

    write(STDOUT_FILENO, "file1: ", 7);
    char *file1 = NULL;
    if (read_line(STDIN_FILENO, &file1) < 0) exit(EXIT_FAILURE);

    write(STDOUT_FILENO, "file2: ", 7);
    char *file2 = NULL;
    if (read_line(STDIN_FILENO, &file2) < 0) exit(EXIT_FAILURE);

    int p1[2], p2[2];
    if (pipe(p1) == -1 || pipe(p2) == -1) {
        const char msg[] = "error: failed to create pipe\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        exit(EXIT_FAILURE);
    }

    int fd1 = open(file1, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd1 < 0) exit(EXIT_FAILURE);
    int fd2 = open(file2, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd2 < 0) exit(EXIT_FAILURE);

    pid_t c1 = spawn_child(progpath, p1[0], fd1);
    pid_t c2 = spawn_child(progpath, p2[0], fd2);

    close(p1[0]); close(p2[0]);
    close(fd1); close(fd2);

    for (;;) {
        char *line = NULL;
        ssize_t len = read_line(STDIN_FILENO, &line);
        if (len < 0) break; /* EOF */

        int dst = (len > 10) ? p2[1] : p1[1];
        write_all(dst, line, (size_t)len);
        write_all(dst, "\n", 1);
        free(line);
    }

    close(p1[1]); close(p2[1]);

    waitpid(c1, NULL, 0);
    waitpid(c2, NULL, 0);

    free(file1); free(file2);
    return 0;
}
