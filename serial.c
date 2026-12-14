/*
 * serial.c   (VERSI BERKOMENTAR - isi kodenya sama persis dengan aslinya)
 * Integrasi numerik dengan Trapezoidal Rule - VERSI SERIAL (baseline).
 *
 * "Serial" = dikerjakan satu thread saja, dari awal sampai akhir. Waktunya
 * menjadi pembanding (baseline) untuk menghitung speedup versi paralel:
 *        speedup = waktu_serial / waktu_paralel
 *
 *   integral f(x) dx dari a sampai b  ~  h * [ (f(a)+f(b))/2 + sum_{i=1}^{n-1} f(a+i*h) ]
 *   dengan h = (b - a) / n
 *
 * Arti rumus: bagi [a, b] menjadi n potong selebar h. Tiap potong dianggap
 * trapesium. Titik ujung (a dan b) hanya dipakai satu trapesium, jadi dihitung
 * setengah; titik di tengah dipakai dua trapesium, jadi dihitung penuh.
 *
 * Pemakaian:
 *   ./bin/serial <fungsi> <n> [repeat=5] [--csv]
 *   ./bin/serial --list
 *
 * Contoh:
 *   ./bin/serial sin 1e8
 */
#include "common.h"   /* fungsi uji, now_sec, parse_count, take_flag (lihat common.h) */

/* ---- FUNGSI INTI: satu loop yang menjumlahkan semua titik ----------------
 * f    : fungsi yang diintegralkan (dikirim sebagai pointer fungsi)
 * a, b : batas bawah dan batas atas
 * n    : jumlah trapesium (makin besar makin teliti, makin lama)
 * Kompleksitas O(n). Galat metode ~ h^2 (n dua kali lipat -> galat turun ~4x). */
static double trapezoid_serial(func_t f, double a, double b, long long n) {
    const double h = (b - a) / (double)n;          /* lebar tiap trapesium */
    double sum = 0.5 * (f(a) + f(b));              /* dua ujung, masing-masing setengah */
    for (long long i = 1; i < n; i++) {            /* titik tengah: i = 1 .. n-1 */
        sum += f(a + (double)i * h);               /* tambahkan f di titik x_i = a + i*h */
    }
    return h * sum;                                /* kalikan lebar: hasil integral */
}
/* Versi paralel (parallel.c) hanya mengubah CARA loop ini dijalankan,
 * hasil rumusnya sama.                                                       */

/* Menampilkan cara pemakaian ke stderr (dipakai saat argumen salah). */
static void usage(const char *prog) {
    fprintf(stderr,
            "Pemakaian: %s <fungsi> <n> [repeat=5] [--csv]\n"
            "           %s --list\n\n", prog, prog);
    print_problems(stderr);
}

int main(int argc, char **argv) {
    /* argv[0] = nama program, argv[1] = fungsi, argv[2] = n, argv[3] = repeat.
     * Mula-mula opsi "--csv" diambil dulu (dan dibuang dari argv). */
    const int csv = take_flag(&argc, argv, "--csv");

    /* Perintah "--list": tampilkan daftar fungsi lalu selesai. */
    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        print_problems(stdout);
        return 0;
    }
    /* Minimal harus ada <fungsi> dan <n>. */
    if (argc < 3) { usage(argv[0]); return 1; }

    /* Cari fungsi berdasarkan nama; bila tidak ada, beri pesan dan berhenti. */
    const problem_t *p = find_problem(argv[1]);
    if (!p) { fprintf(stderr, "Fungsi '%s' tidak dikenal.\n\n", argv[1]); usage(argv[0]); return 1; }

    /* Baca n (boleh "1e8"). n minimal 2 agar ada trapesium. */
    const long long n = parse_count(argv[2]);
    if (n < 2) { fprintf(stderr, "n harus bilangan >= 2 (contoh: 1000000 atau 1e6).\n"); return 1; }

    /* Banyak pengulangan pengukuran (bawaan 5). */
    int repeat = 5;
    if (argc >= 4) {
        repeat = atoi(argv[3]);
        if (repeat < 1) { fprintf(stderr, "repeat harus >= 1.\n"); return 1; }
    }

    /* Pemanasan (tidak dihitung) agar run pertama tidak lebih lambat.
     * Memakai n kecil (maksimal 100000). "volatile" melarang compiler membuang
     * perhitungan ini karena hasilnya tidak dipakai.                          */
    volatile double warm = trapezoid_serial(p->f, p->a, p->b, n < 100000 ? n : 100000);
    (void)warm;   /* menandai bahwa variabel sengaja tidak dipakai */

    /* Pengukuran sebenarnya: ulangi "repeat" kali.
     * total = jumlah waktu semua ulangan (untuk rata-rata)
     * best  = waktu tercepat (nilai awal 1e300 = "sangat besar")
     * result = hasil integral dari ulangan terakhir.                          */
    double total = 0.0, best = 1e300, result = 0.0;
    for (int r = 0; r < repeat; r++) {
        const double t0 = now_sec();                                /* jam mulai */
        result = trapezoid_serial(p->f, p->a, p->b, n);             /* kerja yang diukur */
        const double dt = now_sec() - t0;                           /* lama = jam sekarang - jam mulai */
        total += dt;
        if (dt < best) best = dt;                                   /* simpan yang tercepat */
    }
    const double avg = total / repeat;            /* waktu rata-rata */
    const double err = fabs(result - p->exact);   /* galat absolut terhadap nilai eksak */

    if (csv) {
        /* Mode mesin: SATU baris dipisah koma, dibaca oleh scripts/runner.py.
         * Urutan kolom: jenis, fungsi, n, thread, mode, schedule, repeat,
         *               waktu_rata, waktu_tercepat, hasil, eksak, galat       */
        printf("serial,%s,%lld,1,serial,-,%d,%.9f,%.9f,%.17g,%.17g,%.6e\n",
               p->name, n, repeat, avg, best, result, p->exact, err);
    } else {
        /* Mode manusia: ringkasan yang mudah dibaca. */
        printf("=== Integrasi Trapezoidal - SERIAL ===\n");
        printf("Fungsi      : %s  ->  f(x) = %s\n", p->name, p->rumus);
        printf("Interval    : [%.10g, %.10g]\n", p->a, p->b);
        printf("n           : %lld\n", n);
        printf("Hasil       : %.15f\n", result);
        printf("Nilai eksak : %.15f\n", p->exact);
        printf("Error abs   : %.3e\n", err);
        printf("Waktu       : rata-rata %.6f s | tercepat %.6f s  (%d kali run)\n", avg, best, repeat);
    }
    return 0;   /* 0 = selesai tanpa masalah */
}