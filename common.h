/*
 * common.h   (VERSI BERKOMENTAR - isi kodenya sama persis dengan aslinya)
 *
 * File ini bukan program. Ia adalah "perpustakaan kecil" yang di-#include oleh
 * serial.c dan parallel.c supaya keduanya memakai fungsi uji, pengukur waktu,
 * dan pembaca argumen yang SAMA. Dengan begitu perbandingan serial vs paralel adil.
 *
 * Isi file ini, berurutan:
 *   1. #include dan pengaturan dasar
 *   2. Enam fungsi uji (f_sin, f_x2, ...)
 *   3. Tabel PROBLEMS: fungsi + batas integral + nilai eksak
 *   4. now_sec()      : pengukur waktu
 *   5. parse_count()  : membaca angka seperti "1e8"
 *   6. take_flag()    : mengambil opsi "--csv" dari argumen
 *
 * Proyek : Parallel Numerical Integration (Trapezoidal Rule + OpenMP)
 * Mata kuliah : Komputasi Paralel
 */

/* "Include guard": mencegah file ini terbaca dua kali oleh compiler dalam satu
 * program (kalau terbaca dua kali, definisi yang sama akan dianggap bentrok).  */
#ifndef COMMON_H
#define COMMON_H

/* ---- Pustaka standar C yang dibutuhkan --------------------------------- */
#include <math.h>     /* sin(), exp(), fabs()                                */
#include <stdio.h>    /* printf(), fprintf(), FILE                           */
#include <stdlib.h>   /* strtod() (teks -> angka), atoi()                    */
#include <string.h>   /* strcmp() (bandingkan teks), strncpy(), strpbrk()    */
#include <time.h>     /* clock_gettime() - hanya dipakai bila TANPA OpenMP   */

/* _OPENMP adalah makro yang otomatis didefinisikan compiler HANYA bila kode
 * dikompilasi dengan opsi -fopenmp. Jadi omp.h hanya dimuat bila OpenMP aktif. */
#ifdef _OPENMP
#include <omp.h>      /* omp_get_wtime(), omp_set_num_threads(), dll.        */
#endif

/* Sebagian compiler (mis. mode ketat) tidak menyediakan M_PI. Bila belum ada,
 * kita definisikan sendiri nilai pi-nya.                                     */
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Fungsi uji. Semuanya punya nilai integral eksak, sehingga error     */
/* hasil numerik bisa dihitung dan hasil paralel bisa divalidasi.      */
/* ------------------------------------------------------------------ */

/* func_t = "pointer ke fungsi yang menerima satu double dan mengembalikan
 * satu double". Dengan tipe ini, SATU kode integrasi bisa dipakai untuk fungsi
 * apa saja: fungsinya dikirim sebagai argumen (f).                          */
typedef double (*func_t)(double);

/* Kata "static" di depan fungsi = fungsi ini hanya terlihat di file yang
 * meng-include-nya. Karena serial.c dan parallel.c sama-sama meng-include file
 * ini, tanpa "static" akan terjadi nama ganda saat linking.                  */
static double f_sin(double x)    { return sin(x); }          /* sin(x)              */
static double f_x2(double x)     { return x * x; }           /* x^2                 */
static double f_pi(double x)     { return 4.0 / (1.0 + x * x); } /* 4/(1+x^2): integralnya 0..1 = pi */
static double f_exp(double x)    { return exp(x); }          /* e^x                 */
static double f_sin2(double x)   { double s = sin(x); return s * s; } /* sin^2(x); sin dihitung sekali saja */
static double f_damped(double x) { return exp(-x) * sin(x); } /* getaran teredam e^-x * sin(x) */

/* Satu "soal integral" = satu baris di tabel di bawah. */
typedef struct {
    const char *name;   /* nama yang dipakai di command line */
    const char *rumus;  /* untuk ditampilkan */
    func_t f;
    double a, b;        /* batas integral */
    double exact;       /* nilai eksak integral dari a sampai b */
} problem_t;

/* Tabel semua soal. Urutan kolom: name, rumus, f, a, b, exact.
 * Asal nilai eksak (dihitung dengan kalkulus):
 *   sin    : [-cos x] dari 0 ke pi = 1 + 1 = 2
 *   x2     : x^3/3 dari 0 ke 1     = 1/3
 *   pi     : 4*arctan(x) dari 0 ke 1 = 4*(pi/4) = pi
 *   exp    : e^x dari 0 ke 1       = e - 1   (2.71828... adalah bilangan e)
 *   sin2   : (x/2 - sin(2x)/4) dari 0 ke pi = pi/2
 *   damped : (1 + e^-pi) / 2  ; 0.0432139... adalah nilai e^-pi
 * Karena nilai eksaknya diketahui, kita bisa menghitung galat = |hasil - eksak|. */
static const problem_t PROBLEMS[] = {
    {"sin",    "sin(x)",          f_sin,    0.0, M_PI, 2.0},
    {"x2",     "x^2",             f_x2,     0.0, 1.0,  1.0 / 3.0},
    {"pi",     "4 / (1 + x^2)",   f_pi,     0.0, 1.0,  M_PI},
    {"exp",    "e^x",             f_exp,    0.0, 1.0,  2.71828182845904523536 - 1.0},
    {"sin2",   "sin(x)^2",        f_sin2,   0.0, M_PI, M_PI / 2.0},
    {"damped", "e^(-x) * sin(x)", f_damped, 0.0, M_PI, 0.5 * (1.0 + 0.04321391826377225)},
};
/* Jumlah baris tabel = ukuran seluruh array dibagi ukuran satu elemen. */
#define N_PROBLEMS ((int)(sizeof(PROBLEMS) / sizeof(PROBLEMS[0])))

/* Mencari soal berdasarkan nama (mis. "sin"). Mengembalikan NULL bila tidak ada. */
static const problem_t *find_problem(const char *name) {
    for (int i = 0; i < N_PROBLEMS; i++)
        if (strcmp(PROBLEMS[i].name, name) == 0) return &PROBLEMS[i];  /* strcmp == 0 artinya teksnya sama */
    return NULL;
}

/* Mencetak daftar fungsi yang tersedia ke "out" (layar biasa atau stderr).
 * "%-8s" = teks rata kiri selebar 8 karakter; "%.6g" = 6 angka signifikan.   */
static void print_problems(FILE *out) {
    fprintf(out, "Fungsi yang tersedia:\n");
    for (int i = 0; i < N_PROBLEMS; i++)
        fprintf(out, "  %-8s f(x) = %-16s  [%.6g, %.6g]  eksak = %.12g\n",
                PROBLEMS[i].name, PROBLEMS[i].rumus,
                PROBLEMS[i].a, PROBLEMS[i].b, PROBLEMS[i].exact);
}

/* ------------------------------------------------------------------ */
/* Pengukur waktu (wall-clock, satuan detik)                           */
/* ------------------------------------------------------------------ */

/* "Wall-clock" = waktu jam dinding, yaitu berapa lama kita MENUNGGU. Ini yang
 * kita inginkan untuk speedup. (Waktu CPU, mis. lewat clock() di Linux, bisa
 * menjumlahkan waktu semua thread sehingga paralel tampak "lebih lama".)
 * Dipakai: t0 = now_sec(); ...kerja...; dt = now_sec() - t0;                 */
static double now_sec(void) {
#ifdef _OPENMP
    return omp_get_wtime();          /* jam dinding bawaan OpenMP */
#else
    struct timespec ts;              /* cadangan bila tanpa OpenMP (serial.c) */
    clock_gettime(CLOCK_MONOTONIC, &ts);   /* jam yang tidak terpengaruh perubahan jam sistem */
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;   /* detik + nanodetik */
#endif
}

/* ------------------------------------------------------------------ */
/* Pembaca argumen                                                     */
/* ------------------------------------------------------------------ */

/* Menerima "100000000" maupun "1e8". Mengembalikan -1 jika tidak valid. */
static long long parse_count(const char *s) {
    char *end = NULL;
    double v = strtod(s, &end);   /* ubah teks -> double; "end" menunjuk karakter pertama yang tidak terbaca */
    /* Tidak valid bila: tidak ada angka terbaca (end == s), ada sisa teks aneh
     * setelah angka (*end != '\0', mis. "12abc"), kurang dari 1, atau terlalu
     * besar (> 4e18, mendekati batas long long ~9.2e18).                     */
    if (end == s || *end != '\0' || v < 1.0 || v > 4e18) return -1;
    return (long long)(v + 0.5);  /* +0.5 = pembulatan ke bilangan bulat terdekat */
}

/* Mengembalikan 1 jika flag (mis. "--csv") ada di argv, dan membuangnya. */
static int take_flag(int *argc, char **argv, const char *flag) {
    int found = 0;
    int w = 0;                         /* w = posisi tulis, r = posisi baca */
    for (int r = 0; r < *argc; r++) {
        if (strcmp(argv[r], flag) == 0) { found = 1; continue; }  /* flag ditemukan: lewati (tidak disalin) */
        argv[w++] = argv[r];           /* argumen lain disalin merapat ke depan */
    }
    *argc = w;                         /* jumlah argumen baru (tanpa flag) */
    return found;
    /* Akibatnya urutan argumen sisanya tetap rapi, apa pun posisi "--csv". */
}

/* Statistik dari beberapa kali pengulangan.
 * (Catatan: struct ini disiapkan tetapi saat ini tidak dipakai oleh kode C;
 *  statistik dihitung langsung di main().)                                   */
typedef struct { double avg, min, result; } run_stats_t;

#endif /* COMMON_H */