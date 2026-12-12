#include <stdlib.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>
#include <stddef.h>
#include <sys/time.h>
#include <stdint.h>


typedef struct {
    double x, y, z;
} Point;

typedef struct {
    Point *points;
    int n;
    int start_i, end_i;
    double max_area;
    int best_i, best_j, best_k;
} ThreadArg;

static double triangle_area(Point a, Point b, Point c) {
    double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    double vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    double cx = uy * vz - uz * vy;
    double cy = uz * vx - ux * vz;
    double cz = ux * vy - uy * vx;
    return 0.5 * sqrt(cx*cx + cy*cy + cz*cz);
}

static void max_triangle_seq(Point *pts, int n,
                                  double *max_area, int *bi, int *bj, int *bk) {
    *max_area = 0.0; *bi = *bj = *bk = -1;
    for (int i = 0; i < n - 2; i++)
        for (int j = i + 1; j < n - 1; j++)
            for (int k = j + 1; k < n; k++) {
                double s = triangle_area(pts[i], pts[j], pts[k]);
                if (s > *max_area) {
                    *max_area = s; *bi = i; *bj = j; *bk = k;
                }
            }
}

static void *worker(void *arg) {
    ThreadArg *a = (ThreadArg *)arg;
    a->max_area = 0.0;
    a->best_i = a->best_j = a->best_k = -1;
    for (int i = a->start_i; i < a->end_i && i < a->n - 2; i++)
        for (int j = i + 1; j < a->n - 1; j++)
            for (int k = j + 1; k < a->n; k++) {
                double s = triangle_area(a->points[i], a->points[j], a->points[k]);
                if (s > a->max_area) {
                    a->max_area = s;
                    a->best_i = i; a->best_j = j; a->best_k = k;
                }
            }
    return NULL;
}

static void max_triangle_par(Point *pts, int n, int num_threads,
                                  double *max_area, int *bi, int *bj, int *bk) {
    pthread_t *tids = malloc((size_t)num_threads * sizeof(pthread_t));
    ThreadArg *args = malloc((size_t)num_threads * sizeof(ThreadArg));
    int chunk = (n - 2 + num_threads - 1) / num_threads;
    if (chunk < 1) chunk = 1;

    for (int t = 0; t < num_threads; t++) {
        args[t].points  = pts;
        args[t].n       = n;
        args[t].start_i = t * chunk;
        int end = (t + 1) * chunk;
        if (end > n - 2) end = n - 2;
        args[t].end_i = end;
        pthread_create(&tids[t], NULL, worker, &args[t]);
    }

    *max_area = 0.0; *bi = *bj = *bk = -1;
    for (int t = 0; t < num_threads; t++) {
        pthread_join(tids[t], NULL);
        if (args[t].max_area > *max_area) {
            *max_area = args[t].max_area;
            *bi = args[t].best_i; *bj = args[t].best_j; *bk = args[t].best_k;
        }
    }
    free(tids);
    free(args);
}

static void write_str(int fd, const char *s, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, s, len);
        if (n <= 0) return;
        s += n;
        len -= (size_t)n;
    }
}

static size_t str_len(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

static void print_str(int fd, const char *s) {
    write_str(fd, s, str_len(s));
}

static void print_int(int fd, long v) {
    char buf[32];
    int i = 0;
    if (v == 0) { write_str(fd, "0", 1); return; }
    int neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    while (v > 0) {
        buf[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    if (neg) buf[i++] = '-';
    for (int a = 0, b = i - 1; a < b; a++, b--) {
        char t = buf[a]; buf[a] = buf[b]; buf[b] = t;
    }
    write_str(fd, buf, (size_t)i);
}

static void print_double(int fd, double v, int prec) {
    if (v < 0) { write_str(fd, "-", 1); v = -v; }
    unsigned long ip = (unsigned long)v;
    print_int(fd, (long)ip);
    write_str(fd, ".", 1);
    double frac = v - (double)ip;
    for (int i = 0; i < prec; i++) frac *= 10.0;
    unsigned long fp = (unsigned long)(frac + 0.5);
    unsigned long tmp = fp;
    int digits = 0;
    if (tmp == 0) digits = 1;
    while (tmp > 0) { digits++; tmp /= 10; }
    for (int i = digits; i < prec; i++) write_str(fd, "0", 1);
    print_int(fd, (long)fp);
}

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        print_str(2, "Usage: ");
        print_str(2, argv[0]);
        print_str(2, " <N> <threads> [seed]\n");
        return 1;
    }
    int n = atoi(argv[1]);
    int threads = atoi(argv[2]);
    unsigned seed = (argc > 3) ? (unsigned)atoi(argv[3]) : 42u;

    if (n < 3 || threads < 1) {
        print_str(2, "Error: N>=3 and threads>=1 required\n");
        return 1;
    }

    srand(seed);
    Point *pts = malloc((size_t)n * sizeof(Point));
    for (int i = 0; i < n; i++) {
        pts[i].x = (double)rand() / RAND_MAX * 1000.0;
        pts[i].y = (double)rand() / RAND_MAX * 1000.0;
        pts[i].z = (double)rand() / RAND_MAX * 1000.0;
    }

    double area_seq; int s1, s2, s3;
    double t0 = now_ms();
    max_triangle_seq(pts, n, &area_seq, &s1, &s2, &s3);
    double t_seq = now_ms() - t0;

    double area_par; int p1, p2, p3;
    t0 = now_ms();
    max_triangle_par(pts, n, threads, &area_par, &p1, &p2, &p3);
    double t_par = now_ms() - t0;

    print_str(1, "N=");        print_int(1, n);
    print_str(1, " threads="); print_int(1, threads);
    print_str(1, "\nSeq: time="); print_double(1, t_seq, 3);
    print_str(1, " ms, area=");   print_double(1, area_seq, 6);
    print_str(1, ", points=(");
    print_int(1, s1); print_str(1, ","); print_int(1, s2);
    print_str(1, ","); print_int(1, s3); print_str(1, ")\n");

    print_str(1, "Par: time="); print_double(1, t_par, 3);
    print_str(1, " ms, area="); print_double(1, area_par, 6);
    print_str(1, ", points=(");
    print_int(1, p1); print_str(1, ","); print_int(1, p2);
    print_str(1, ","); print_int(1, p3); print_str(1, ")\n");

    double speedup = (t_par > 0.0) ? t_seq / t_par : 0.0;
    double eff     = speedup / (double)threads;

    print_str(1, "Speedup=");    print_double(1, speedup, 3);
    print_str(1, "  Efficiency="); print_double(1, eff, 3);
    print_str(1, "\n");

    free(pts);
    return 0;
}
