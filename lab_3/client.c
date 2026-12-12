#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <semaphore.h>

#define MAX_LINE 4096

struct shm_slot {
    int    has_data;
    size_t len;
    char   data[MAX_LINE];
};

static void die(const char *msg) { perror(msg); exit(EXIT_FAILURE); }

static void write_all(int fd, const void *data, size_t len) {
    const char *p = data;
    while (len) {
        ssize_t n = write(fd, p, len);
        if (n < 0) { if (errno == EINTR) continue; die("write"); }
        p += n; len -= (size_t)n;
    }
}

int main(int argc, char **argv) {
    if (argc != 5) {
        write_all(STDERR_FILENO, "usage: client <shm> <sem_data> <sem_free> <outfile>\n", 54);
        return EXIT_FAILURE;
    }
    const char *shm_name  = argv[1];
    const char *sem_data  = argv[2];
    const char *sem_free  = argv[3];
    const char *out_file  = argv[4];

    int fd = shm_open(shm_name, O_RDWR, 0);
    if (fd < 0) die("shm_open");
    void *p = mmap(NULL, sizeof(struct shm_slot), PROT_READ | PROT_WRITE,
                   MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) die("mmap");
    close(fd);
    struct shm_slot *slot = p;

    sem_t *sd = sem_open(sem_data, 0);
    sem_t *sf = sem_open(sem_free, 0);
    if (sd == SEM_FAILED || sf == SEM_FAILED) die("sem_open");

    int outfd = open(out_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (outfd < 0) die("open outfile");

    for (;;) {
        if (sem_wait(sd) < 0) die("sem_wait data");
        if (slot->has_data == -1) {
            sem_post(sf);
            break;
        }
        size_t len = slot->len;
        char *buf = malloc(len + 1);
        if (!buf) die("malloc");
        memcpy(buf, slot->data, len);
        buf[len] = '\0';
        for (size_t i = 0, j = len ? len - 1 : 0; i < j; i++, j--) {
            char t = buf[i]; buf[i] = buf[j]; buf[j] = t;
        }
        slot->has_data = 0;
        sem_post(sf);

        write_all(outfd, buf, len);
        write_all(outfd, "\n", 1);
        free(buf);
    }

    close(outfd);
    sem_close(sd); sem_close(sf);
    munmap(p, sizeof(struct shm_slot));
    return 0;
}
