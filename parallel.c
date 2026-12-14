/*
 * parallel.c
 * Integrasi numerik dengan Trapezoidal Rule - VERSI PARALEL (OpenMP).
 *
 * Ide dasar: n trapesium saling independen, jadi iterasi loop dibagi ke
 * beberapa thread. Setiap thread menjumlah bagiannya (jumlah parsial),
 * lalu jumlah parsial itu digabung. Cara menggabungkannya yang menjadi
 * bahan perbandingan, sehingga ada beberapa MODE:
 *
 *   reduction      parallel for + reduction(+:sum)          <- cara yang benar & cepat
 *   local_critical tiap thread punya sum lokal, critical 1x per thread
 *   atomic         atomic pada setiap iterasi                (benar, lambat)
 *   critical       critical pada setiap iterasi              (benar, paling lambat)
 *   race           TANPA sinkronisasi                        (SALAH - hanya demo race condition)
 *
 * SCHEDULE menentukan cara iterasi dibagi ke thread:
 *   static | static:<chunk> | dynamic:<chunk> | guided   (pemisah ',' juga boleh)
 *
 * Pemakaian:
 *   ./bin/parallel <fungsi> <n> <threads> [mode=reduction] [schedule=static] [repeat=5] [--csv]
 *
 * Contoh:
 *   ./bin/parallel sin 1e8 4
 *   ./bin/parallel sin 1e6 4 critical
 *   ./bin/parallel sin 1e7 4 reduction dynamic:1000
 */
#include "common.h"

#ifndef _OPENMP
#error "parallel.c harus dikompilasi dengan OpenMP (gcc -fopenmp). Lihat Makefile."
#endif

typedef double (*trap_fn)(func_t, double, double, long long);

/* ---- MODE 1: reduction ------------------------------------------------ */
static double trap_reduction(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;
    double sum = 0.5 * (f(a) + f(b));
    #pragma omp parallel for schedule(runtime) reduction(+:sum)
    for (long long i = 1; i < n; i++) {
        sum += f(a + (double)i * h);
    }
    return h * sum;
}

/* ---- MODE 2: sum lokal per thread + critical sekali per thread -------- */
static double trap_local_critical(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;
    double sum = 0.5 * (f(a) + f(b));
    #pragma omp parallel
    {
        double local = 0.0;
        #pragma omp for schedule(runtime) nowait
        for (long long i = 1; i < n; i++) {
            local += f(a + (double)i * h);
        }
        #pragma omp critical
        sum += local;
    }
    return h * sum;
}

/* ---- MODE 3: atomic pada setiap iterasi -------------------------------- */
static double trap_atomic(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;
    double sum = 0.5 * (f(a) + f(b));
    #pragma omp parallel for schedule(runtime)
    for (long long i = 1; i < n; i++) {
        const double v = f(a + (double)i * h);
        #pragma omp atomic
        sum += v;
    }
    return h * sum;
}

/* ---- MODE 4: critical pada setiap iterasi ------------------------------ */
static double trap_critical(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;
    double sum = 0.5 * (f(a) + f(b));
    #pragma omp parallel for schedule(runtime)
    for (long long i = 1; i < n; i++) {
        const double v = f(a + (double)i * h);
        #pragma omp critical
        sum += v;
    }
    return h * sum;
}

/* ---- MODE 5: race condition (SENGAJA SALAH, untuk demonstrasi) --------- */
static double trap_race(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;
    double sum = 0.5 * (f(a) + f(b));
    #pragma omp parallel for schedule(runtime)
    for (long long i = 1; i < n; i++) {
        sum += f(a + (double)i * h);   /* semua thread menulis sum bersamaan! */
    }
    return h * sum;
}

typedef struct { const char *name; trap_fn fn; } mode_t_;
static const mode_t_ MODES[] = {
    {"reduction",      trap_reduction},
    {"local_critical", trap_local_critical},
    {"atomic",         trap_atomic},
    {"critical",       trap_critical},
    {"race",           trap_race},
};
#define N_MODES ((int)(sizeof(MODES) / sizeof(MODES[0])))

static const mode_t_ *find_mode(const char *name) {
    for (int i = 0; i < N_MODES; i++)
        if (strcmp(MODES[i].name, name) == 0) return &MODES[i];
    return NULL;
}

/* Membaca "static", "static,100", "dynamic,1000", "guided", "auto".
 * Pemisah chunk boleh ',' atau ':' (':' dipakai di keluaran CSV agar tidak bentrok dengan koma). */
static int apply_schedule(const char *spec) {
    char buf[64];
    strncpy(buf, spec, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    int chunk = 0;
    char *sep = strpbrk(buf, ",:");   /* "dynamic,1000" atau "dynamic:1000" */
    if (sep) { *sep = '\0'; chunk = atoi(sep + 1); }

    omp_sched_t kind;
    if      (strcmp(buf, "static")  == 0) kind = omp_sched_static;
    else if (strcmp(buf, "dynamic") == 0) kind = omp_sched_dynamic;
    else if (strcmp(buf, "guided")  == 0) kind = omp_sched_guided;
    else if (strcmp(buf, "auto")    == 0) kind = omp_sched_auto;
    else return 0;

    omp_set_schedule(kind, chunk);
    return 1;
}

static void usage(const char *prog) {
    fprintf(stderr,
            "Pemakaian: %s <fungsi> <n> <threads> [mode=reduction] [schedule=static] [repeat=5] [--csv]\n"
            "           %s --list\n\n"
            "Mode     : reduction | local_critical | atomic | critical | race\n"
            "Schedule : static | static:<chunk> | dynamic:<chunk> | guided   (',' juga boleh)\n\n",
            prog, prog);
    print_problems(stderr);
}

int main(int argc, char **argv) {
    const int csv = take_flag(&argc, argv, "--csv");

    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        print_problems(stdout);
        return 0;
    }
    if (argc < 4) { usage(argv[0]); return 1; }

    const problem_t *p = find_problem(argv[1]);
    if (!p) { fprintf(stderr, "Fungsi '%s' tidak dikenal.\n\n", argv[1]); usage(argv[0]); return 1; }

    const long long n = parse_count(argv[2]);
    if (n < 2) { fprintf(stderr, "n harus bilangan >= 2 (contoh: 1000000 atau 1e6).\n"); return 1; }

    const int threads = atoi(argv[3]);
    if (threads < 1) { fprintf(stderr, "threads harus >= 1.\n"); return 1; }

    const char *mode_name = argc >= 5 ? argv[4] : "reduction";
    const mode_t_ *mode = find_mode(mode_name);
    if (!mode) { fprintf(stderr, "Mode '%s' tidak dikenal.\n\n", mode_name); usage(argv[0]); return 1; }

    const char *sched = argc >= 6 ? argv[5] : "static";
    if (!apply_schedule(sched)) {
        fprintf(stderr, "Schedule '%s' tidak dikenal.\n\n", sched);
        usage(argv[0]);
        return 1;
    }

    int repeat = 5;
    if (argc >= 7) {
        repeat = atoi(argv[6]);
        if (repeat < 1) { fprintf(stderr, "repeat harus >= 1.\n"); return 1; }
    }

    omp_set_num_threads(threads);

    /* Jumlah thread yang benar-benar dipakai OpenMP. */
    int used = 1;
    #pragma omp parallel
    {
        #pragma omp single
        used = omp_get_num_threads();
    }

    /* Pemanasan: membuat thread pool terlebih dahulu (tidak dihitung). */
    volatile double warm = mode->fn(p->f, p->a, p->b, n < 100000 ? n : 100000);
    (void)warm;

    double total = 0.0, best = 1e300, result = 0.0;
    for (int r = 0; r < repeat; r++) {
        const double t0 = now_sec();
        result = mode->fn(p->f, p->a, p->b, n);
        const double dt = now_sec() - t0;
        total += dt;
        if (dt < best) best = dt;
    }
    const double avg = total / repeat;
    const double err = fabs(result - p->exact);

    if (csv) {
        char sched_csv[64];
        strncpy(sched_csv, sched, sizeof(sched_csv) - 1);
        sched_csv[sizeof(sched_csv) - 1] = '\0';
        for (char *c = sched_csv; *c; c++) if (*c == ',') *c = ':';
        printf("parallel,%s,%lld,%d,%s,%s,%d,%.9f,%.9f,%.17g,%.17g,%.6e\n",
               p->name, n, used, mode->name, sched_csv, repeat, avg, best, result, p->exact, err);
    } else {
        printf("=== Integrasi Trapezoidal - PARALEL (OpenMP) ===\n");
        printf("Fungsi      : %s  ->  f(x) = %s\n", p->name, p->rumus);
        printf("Interval    : [%.10g, %.10g]\n", p->a, p->b);
        printf("n           : %lld\n", n);
        printf("Thread      : diminta %d, dipakai %d\n", threads, used);
        printf("Mode        : %s   | schedule: %s\n", mode->name, sched);
        printf("Hasil       : %.15f\n", result);
        printf("Nilai eksak : %.15f\n", p->exact);
        printf("Error abs   : %.3e\n", err);
        printf("Waktu       : rata-rata %.6f s | tercepat %.6f s  (%d kali run)\n", avg, best, repeat);
        if (strcmp(mode->name, "race") == 0)
            printf("PERINGATAN  : mode 'race' sengaja tanpa sinkronisasi; hasilnya salah dan berubah-ubah.\n");
    }
    return 0;
}
