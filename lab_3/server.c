#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <semaphore.h>
#include <stdint.h>

#define MAX_LINE 4096
#define SHM_MODE 0600

struct shm_slot {
    int    has_data;   /* 1 — данные, 0 — пусто, -1 — EOF sentinel */
    size_t len;
    char   data[MAX_LINE];
};

static void die(const char *msg) {
  perror(msg); exit(EXIT_FAILURE);
}

static void write_all(int fd, const void *data, size_t len) {
    const char *p = data;
    while (len) {
        ssize_t n = write(fd, p, len);
        if (n < 0) { if (errno == EINTR) continue; die("write"); }
        p += n; len -= (size_t)n;
    }
}

static ssize_t read_line(int fd, char **out) {
    size_t cap = 128, len = 0;
    char *buf = malloc(cap);
    if (!buf) return -1;
    for (;;) {
        char c;
        ssize_t n = read(fd, &c, 1);
        if (n < 0) { if (errno == EINTR) continue; free(buf); return -1; }
        if (n == 0) { if (len == 0) { free(buf); return -1; } break; }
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

static struct shm_slot *shm_create(const char *name, int *out_fd) {
    int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, SHM_MODE);
    if (fd < 0) die("shm_open");
    if (ftruncate(fd, sizeof(struct shm_slot)) < 0) die("ftruncate");
    void *p = mmap(NULL, sizeof(struct shm_slot), PROT_READ | PROT_WRITE,
                   MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) die("mmap");
    struct shm_slot *slot = p;
    slot->has_data = 0;
    slot->len = 0;
    *out_fd = fd;
    return slot;
}

static pid_t spawn_client(const char *progpath,
                          const char *shm_name,
                          const char *sem_data, const char *sem_free,
                          const char *out_file) {
    pid_t pid = fork();
    if (pid < 0) die("fork");
    if (pid == 0) {
        char path[1024];
        size_t n = strlen(progpath);
        if (n + 1 + 6 + 1 > sizeof path) exit(EXIT_FAILURE);
        memcpy(path, progpath, n);
        path[n++] = '/';
        memcpy(path + n, "client", 6);
        n += 6;

        char *const args[] = {
            "client",
            (char *)shm_name,
            (char *)sem_data,
            (char *)sem_free,
            (char *)out_file,
            NULL
        };
        execv(path, args);
        die("execv");
    }
    return pid;
}

int main(void) {
    const pid_t self = getpid();
    char shm1_name[64], shm2_name[64];
    char sem1_data[64], sem1_free[64];
    char sem2_data[64], sem2_free[64];
    snprintf(shm1_name, sizeof shm1_name, "/lab3_shm1_%d", self);
    snprintf(shm2_name, sizeof shm2_name, "/lab3_shm2_%d", self);
    snprintf(sem1_data, sizeof sem1_data, "/lab3_sem1_data_%d", self);
    snprintf(sem1_free, sizeof sem1_free, "/lab3_sem1_free_%d", self);
    snprintf(sem2_data, sizeof sem2_data, "/lab3_sem2_data_%d", self);
    snprintf(sem2_free, sizeof sem2_free, "/lab3_sem2_free_%d", self);

    int fd1, fd2;
    struct shm_slot *s1 = shm_create(shm1_name, &fd1);
    struct shm_slot *s2 = shm_create(shm2_name, &fd2);

    sem_t *sem1_d = sem_open(sem1_data, O_CREAT | O_EXCL, SHM_MODE, 0);
    sem_t *sem1_f = sem_open(sem1_free, O_CREAT | O_EXCL, SHM_MODE, 1);
    sem_t *sem2_d = sem_open(sem2_data, O_CREAT | O_EXCL, SHM_MODE, 0);
    sem_t *sem2_f = sem_open(sem2_free, O_CREAT | O_EXCL, SHM_MODE, 1);
    if (!sem1_d || !sem1_f || !sem2_d || !sem2_f) die("sem_open");

    char progpath[1024];
    ssize_t plen = readlink("/proc/self/exe", progpath, sizeof progpath - 1);
    if (plen < 0) die("readlink");
    progpath[plen] = '\0';
    while (plen > 0 && progpath[plen] != '/') --plen;
    progpath[plen] = '\0';

    write_all(STDOUT_FILENO, "file1: ", 7);
    char *file1 = NULL;  if (read_line(STDIN_FILENO, &file1) < 0) die("read file1");
    write_all(STDOUT_FILENO, "file2: ", 7);
    char *file2 = NULL;  if (read_line(STDIN_FILENO, &file2) < 0) die("read file2");

    pid_t c1 = spawn_client(progpath, shm1_name, sem1_data, sem1_free, file1);
    pid_t c2 = spawn_client(progpath, shm2_name, sem2_data, sem2_free, file2);

    for (;;) {
        char *line = NULL;
        ssize_t len = read_line(STDIN_FILENO, &line);
        if (len < 0) break;      /* EOF на stdin */
        if ((size_t)len >= MAX_LINE) {
            len = MAX_LINE - 1;
            line[len] = '\0';
        }

        struct shm_slot *slot;
        sem_t *sem_d, *sem_f;
        if (len > 10) { slot = s2; sem_d = sem2_d; sem_f = sem2_f; }
        else          { slot = s1; sem_d = sem1_d; sem_f = sem1_f; }

        if (sem_wait(sem_f) < 0) die("sem_wait free");

        slot->len = (size_t)len;
        memcpy(slot->data, line, (size_t)len);
        slot->data[len] = '\0';
        slot->has_data = 1;

        if (sem_post(sem_d) < 0) die("sem_post data");
        free(line);
    }

    if (sem_wait(sem1_f) < 0) die("sem_wait free");
    s1->has_data = -1;
    if (sem_post(sem1_d) < 0) die("sem_post data");
    if (sem_wait(sem2_f) < 0) die("sem_wait free");
    s2->has_data = -1;
    if (sem_post(sem2_d) < 0) die("sem_post data");

    int status;
    while (waitpid(c1, &status, 0) == -1 && errno == EINTR) {}
    while (waitpid(c2, &status, 0) == -1 && errno == EINTR) {}

    munmap(s1, sizeof(struct shm_slot));
    munmap(s2, sizeof(struct shm_slot));
    close(fd1); close(fd2);
    shm_unlink(shm1_name); shm_unlink(shm2_name);

    sem_close(sem1_d); sem_close(sem1_f);
    sem_close(sem2_d); sem_close(sem2_f);
    sem_unlink(sem1_data); sem_unlink(sem1_free);
    sem_unlink(sem2_data); sem_unlink(sem2_free);

    free(file1); free(file2);
    return 0;
}
