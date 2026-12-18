#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>


static char *trim(char *s) {
    if (!s) {
        return s;
    }
    while (*s && isspace((unsigned char)*s)) {
        s++;
    }
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        *--e = '\0';
    }
    return s;
}

static char **split_str(const char *s, char delim, int *out_n) {
    *out_n = 0;
    if (!s) return NULL;
    int cap = 8;
    char **arr = (char **)malloc(sizeof(char *) * cap);
    if (!arr) return NULL;

    const char *p = s;
    while (*p) {
        const char *q = strchr(p, delim);
        size_t len = q ? (size_t)(q - p) : strlen(p);
        char *part = (char *)malloc(len + 1);
        if (!part) { *out_n = 0; return arr; }
        memcpy(part, p, len);
        part[len] = '\0';
        char *t = trim(part);
        if (*t) {
            if (*out_n >= cap) {
                cap *= 2;
                arr = (char **)realloc(arr, sizeof(char *) * cap);
            }
            arr[(*out_n)++] = strdup(t);
        }
        free(part);
        if (!q) break;
        p = q + 1;
    }
    return arr;
}

static void free_split(char **arr, int n) {
    if (!arr) return;
    for (int i = 0; i < n; i++) free(arr[i]);
    free(arr);
}

#define INI_MAX_SECTIONS 256
#define INI_MAX_KEYS     64
#define INI_STR          1024

typedef struct {
    char key[128];
    char val[INI_STR];
} IniKV;

typedef struct {
    char name[128];
    IniKV kv[INI_MAX_KEYS];
    int n;
} IniSection;

typedef struct {
    IniSection sec[INI_MAX_SECTIONS];
    int n;
} IniFile;

static void ini_init(IniFile *f) {
    memset(f, 0, sizeof(*f));
}

static bool ini_load(IniFile *f, const char *path) {
    ini_init(f);
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    char line[INI_STR];
    IniSection *cur = NULL;

    while (fgets(line, sizeof(line), fp)) {
        char *c = strpbrk(line, ";#");
        if (c) *c = '\0';
        char *t = trim(line);
        if (!*t) continue;

        if (*t == '[' && t[strlen(t) - 1] == ']') {
            t[strlen(t) - 1] = '\0';
            char *name = trim(t + 1);
            if (f->n >= INI_MAX_SECTIONS) break;
            cur = &f->sec[f->n++];
            strncpy(cur->name, name, sizeof(cur->name) - 1);
            cur->name[sizeof(cur->name) - 1] = '\0';
            cur->n = 0;
            continue;
        }
        if (!cur) continue;

        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = trim(t);
        char *val = trim(eq + 1);

        if (cur->n >= INI_MAX_KEYS) continue;
        strncpy(cur->kv[cur->n].key, key, sizeof(cur->kv[cur->n].key) - 1);
        cur->kv[cur->n].key[sizeof(cur->kv[cur->n].key) - 1] = '\0';
        strncpy(cur->kv[cur->n].val, val, sizeof(cur->kv[cur->n].val) - 1);
        cur->kv[cur->n].val[sizeof(cur->kv[cur->n].val) - 1] = '\0';
        cur->n++;
    }
    fclose(fp);
    return true;
}

static IniSection *ini_find(IniFile *f, const char *name) {
    for (int i = 0; i < f->n; i++)
        if (strcmp(f->sec[i].name, name) == 0) return &f->sec[i];
    return NULL;
}

static const char *ini_get(IniFile *f, const char *sec, const char *key, const char *def) {
    IniSection *s = ini_find(f, sec);
    if (!s) return def;
    for (int i = 0; i < s->n; i++)
        if (strcmp(s->kv[i].key, key) == 0) return s->kv[i].val;
    return def;
}

#define MAX_JOBS 1024
#define MAX_EDGES 4096

typedef struct {
    int id;
    char command[INI_STR];
    int timeout_sec;
    int depends[MAX_JOBS];
    int ndepends;
    int children[MAX_JOBS];
    int nchildren;
    bool present;
} Job;

typedef struct {
    Job jobs[MAX_JOBS];
    int ids[MAX_JOBS];
    int n;
} Dag;

static Job *dag_find(Dag *d, int id) {
    for (int i = 0; i < d->n; i++)
        if (d->ids[i] == id) return &d->jobs[id];
    return NULL;
}

static bool load_dag(const char *path, Dag *dag, char *err, size_t errsz) {
    memset(dag, 0, sizeof(*dag));
    for (int i = 0; i < MAX_JOBS; i++) {
        dag->jobs[i].timeout_sec = -1;
        dag->jobs[i].present = false;
    }

    IniFile ini;
    if (!ini_load(&ini, path)) {
        snprintf(err, errsz, "Не удалось открыть файл: %s", path);
        return false;
    }

    const char *list = ini_get(&ini, "jobs", "list", NULL);
    if (!list) {
        snprintf(err, errsz, "Отсутствует секция [jobs] list");
        return false;
    }

    int nparts = 0;
    char **parts = split_str(list, ',', &nparts);
    if (nparts == 0) {
        snprintf(err, errsz, "Список джобов в [jobs] list пуст");
        free_split(parts, nparts);
        return false;
    }

    for (int i = 0; i < nparts; i++) {
        char *endp = NULL;
        long id = strtol(parts[i], &endp, 10);
        if (!endp || *endp != '\0' || id < 0 || id >= MAX_JOBS) {
            snprintf(err, errsz, "Некорректный id джоба: %s", parts[i]);
            free_split(parts, nparts);
            return false;
        }
        if (dag->jobs[id].present) {
            snprintf(err, errsz, "Дублирующийся id джоба: %ld", id);
            free_split(parts, nparts);
            return false;
        }

        Job *j = &dag->jobs[id];
        j->id = (int)id;
        j->present = true;

        char sec[64];
        snprintf(sec, sizeof(sec), "job.%ld", id);
        if (!ini_find(&ini, sec)) {
            snprintf(err, errsz, "Нет секции [%s]", sec);
            free_split(parts, nparts);
            return false;
        }

        const char *cmd = ini_get(&ini, sec, "command", "");
        if (!*cmd) {
            snprintf(err, errsz, "У джоба %ld не задана command", id);
            free_split(parts, nparts);
            return false;
        }
        strncpy(j->command, cmd, sizeof(j->command) - 1);

        const char *dep = ini_get(&ini, sec, "depends", "");
        int nd = 0;
        char **dparts = split_str(dep, ',', &nd);
        for (int k = 0; k < nd; k++) {
            char *e = NULL;
            long did = strtol(dparts[k], &e, 10);
            if (!e || *e != '\0' || did < 0 || did >= MAX_JOBS) {
                snprintf(err, errsz, "Некорректный depends у джоба %ld: %s", id, dparts[k]);
                free_split(dparts, nd);
                free_split(parts, nparts);
                return false;
            }
            j->depends[j->ndepends++] = (int)did;
        }
        free_split(dparts, nd);

        const char *to = ini_get(&ini, sec, "timeout", "");
        if (*to) {
            char *e = NULL;
            long t = strtol(to, &e, 10);
            if (!e || *e != '\0') {
                snprintf(err, errsz, "Некорректный timeout у джоба %ld", id);
                free_split(parts, nparts);
                return false;
            }
            j->timeout_sec = (int)t;
        }

        dag->ids[dag->n++] = (int)id;
    }
    free_split(parts, nparts);

    for (int i = 0; i < dag->n; i++) {
        Job *j = &dag->jobs[dag->ids[i]];
        for (int k = 0; k < j->ndepends; k++) {
            int did = j->depends[k];
            if (!dag->jobs[did].present) {
                snprintf(err, errsz, "Джоб %d зависит от несуществующего %d", j->id, did);
                return false;
            }
            Job *p = &dag->jobs[did];
            p->children[p->nchildren++] = j->id;
        }
    }
    return true;
}

static bool validate_dag(Dag *dag, char *err, size_t errsz) {
    if (dag->n == 0) {
        snprintf(err, errsz, "DAG пуст");
        return false;
    }

    int indeg[MAX_JOBS];
    memset(indeg, 0, sizeof(indeg));
    for (int i = 0; i < dag->n; i++) {
        Job *j = &dag->jobs[dag->ids[i]];
        indeg[j->id] = j->ndepends;
    }

    int queue[MAX_JOBS], qh = 0, qt = 0;
    for (int i = 0; i < dag->n; i++) {
        int id = dag->ids[i];
        if (indeg[id] == 0) queue[qt++] = id;
    }
    int visited = 0;
    while (qh < qt) {
        int u = queue[qh++];
        visited++;
        Job *ju = &dag->jobs[u];
        for (int k = 0; k < ju->nchildren; k++) {
            int v = ju->children[k];
            if (--indeg[v] == 0) queue[qt++] = v;
        }
    }
    if (visited != dag->n) {
        snprintf(err, errsz, "Обнаружен цикл в DAG");
        return false;
    }

    bool seen[MAX_JOBS];
    memset(seen, 0, sizeof(seen));
    int bfs[MAX_JOBS], bh = 0, bt = 0;
    int start = dag->ids[0];
    bfs[bt++] = start;
    seen[start] = true;
    int seen_cnt = 1;

    while (bh < bt) {
        int u = bfs[bh++];
        Job *ju = &dag->jobs[u];
        for (int k = 0; k < ju->nchildren; k++) {
            int v = ju->children[k];
            if (!seen[v]) { seen[v] = true; bfs[bt++] = v; seen_cnt++; }
        }
        for (int k = 0; k < ju->ndepends; k++) {
            int v = ju->depends[k];
            if (!seen[v]) { seen[v] = true; bfs[bt++] = v; seen_cnt++; }
        }
    }
    if (seen_cnt != dag->n) {
        snprintf(err, errsz, "DAG состоит более чем из одной компоненты связности");
        return false;
    }

    int starts = 0, ends = 0;
    for (int i = 0; i < dag->n; i++) {
        Job *j = &dag->jobs[dag->ids[i]];
        if (j->ndepends == 0) starts++;
        if (j->nchildren == 0) ends++;
    }
    if (starts == 0) {
        snprintf(err, errsz, "Нет стартовых джобов");
        return false;
    }
    if (ends == 0) {
        snprintf(err, errsz, "Нет завершающих джобов");
        return false;
    }
    return true;
}

static volatile sig_atomic_t g_abort = 0;

#define MAX_CHILDREN 256
static pid_t g_children[MAX_CHILDREN];
static int g_nchildren = 0;

static void register_child(pid_t pid) {
    if (g_nchildren < MAX_CHILDREN) g_children[g_nchildren++] = pid;
}
static void unregister_child(pid_t pid) {
    for (int i = 0; i < g_nchildren; i++) {
        if (g_children[i] == pid) {
            g_children[i] = g_children[--g_nchildren];
            return;
        }
    }
}

static void kill_all_children(void) {
    for (int i = 0; i < g_nchildren; i++) {
        pid_t p = g_children[i];
        if (p > 0) {
            kill(-p, SIGTERM);
            kill(p, SIGTERM);
        }
    }
    struct timespec ts = {0, 200 * 1000 * 1000};
    nanosleep(&ts, NULL);
    for (int i = 0; i < g_nchildren; i++) {
        pid_t p = g_children[i];
        if (p > 0) {
            kill(-p, SIGKILL);
            kill(p, SIGKILL);
        }
    }
    g_nchildren = 0;
}

static void on_signal(int sig) {
    (void)sig;
    g_abort = 1;
    kill_all_children();
}

static int run_command(const Job *job) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        setpgid(0, 0);
        if (g_abort) _exit(125);
        execl("/bin/sh", "sh", "-c", job->command, (char *)NULL);
        _exit(127);
    }

    register_child(pid);

    int status = 0;
    bool timed_out = false;
    time_t start = time(NULL);

    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) break;
        if (w < 0) { status = -1; break; }

        if (g_abort) {
            kill(-pid, SIGTERM);
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            break;
        }
        if (job->timeout_sec > 0 && (time(NULL) - start) >= job->timeout_sec) {
            timed_out = true;
            kill(-pid, SIGTERM);
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            break;
        }
        struct timespec ts = {0, 50 * 1000 * 1000};
        nanosleep(&ts, NULL);
    }

    unregister_child(pid);

    if (timed_out) return 124;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}

static bool run_dag_sequential(Dag *dag) {
    bool done[MAX_JOBS];
    memset(done, 0, sizeof(done));

    int done_cnt = 0;
    while (done_cnt < dag->n) {
        if (g_abort) return false;

        int ready = -1;
        for (int i = 0; i < dag->n; i++) {
            int id = dag->ids[i];
            Job *j = &dag->jobs[id];
            if (done[id]) continue;
            bool ok = true;
            for (int k = 0; k < j->ndepends; k++) {
                if (!done[j->depends[k]]) { ok = false; break; }
            }
            if (ok) { ready = id; break; }
        }
        if (ready < 0) {
            fprintf(stderr, "[scheduler] Нет готовых джобов, но работа не завершена — ошибка\n");
            return false;
        }

        Job *j = &dag->jobs[ready];
        printf("[scheduler] Запуск job %d: %s\n", ready, j->command);
        fflush(stdout);

        int rc = run_command(j);
        printf("[scheduler] job %d завершён с кодом %d\n", ready, rc);
        fflush(stdout);

        if (rc != 0) {
            fprintf(stderr, "[scheduler] ОШИБКА в job %d (код %d). Прерываю DAG.\n", ready, rc);
            g_abort = 1;
            kill_all_children();
            return false;
        }
        done[ready] = true;
        done_cnt++;
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Использование: %s <config.ini>\n", argv[0]);
        return 2;
    }

    Dag dag;
    char err[512];

    if (!load_dag(argv[1], &dag, err, sizeof(err))) {
        fprintf(stderr, "[validate] Ошибка загрузки: %s\n", err);
        return 1;
    }
    if (!validate_dag(&dag, err, sizeof(err))) {
        fprintf(stderr, "[validate] DAG некорректен: %s\n", err);
        return 1;
    }
    printf("[validate] DAG корректен: %d джобов\n", dag.n);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    bool ok = run_dag_sequential(&dag);
    if (!ok) {
        fprintf(stderr, "[scheduler] DAG прерван из-за ошибки.\n");
        return 1;
    }
    printf("[scheduler] DAG выполнен успешно.\n");
    return 0;
}
