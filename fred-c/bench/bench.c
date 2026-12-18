/*==============================================================================
 Speed of fred against the yyjson that it comes from, in one process.

 Usage: bench [rounds] file.json ...
 For every file, the runs of both libraries alternate and the best time of each
 one counts. The columns are MB/s of the input for reading, and of the output
 for writing. `bare` is the speed of fred with keys without quotes, against the
 same data as JSON, both without whitespace.
 *============================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fred.h"
#include "yyjson.h"
#include "yy_test_utils.h"

enum { YY_READ, FR_READ, FR_READ_MIN, FR_READ_BARE,
       YY_WRITE, FR_WRITE, FR_WRITE_BARE, YY_PRETTY, FR_PRETTY, RUN_COUNT };

#ifdef _WIN32
#define get_time yy_get_time
#else
#include <time.h>
/** yy_get_time() only has microseconds. */
static double get_time(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}
#endif

/** Run once, returns the time in seconds. */
static double run(int kind, char *dat, size_t len, char *min, size_t min_len,
                  char *bare, size_t bare_len,
                  yyjson_doc *ydoc, fred_doc *fdoc) {
    double begin = get_time(), end;
    void *out = NULL;
    switch (kind) {
        case YY_READ: out = yyjson_read(dat, len, 0); break;
        case FR_READ: out = fred_read(dat, len, 0); break;
        case FR_READ_MIN: out = fred_read(min, min_len, 0); break;
        case FR_READ_BARE: out = fred_read(bare, bare_len, 0); break;
        case YY_WRITE: out = yyjson_write(ydoc, 0, NULL); break;
        case FR_WRITE: out = fred_write(fdoc, 0, NULL); break;
        case FR_WRITE_BARE:
            out = fred_write(fdoc, FRED_WRITE_BARE_KEYS, NULL); break;
        case YY_PRETTY:
            out = yyjson_write(ydoc, YYJSON_WRITE_PRETTY, NULL); break;
        default: out = fred_write(fdoc, FRED_WRITE_PRETTY, NULL); break;
    }
    end = get_time();
    if (!out) abort();
    if (kind == YY_READ) yyjson_doc_free((yyjson_doc *)out);
    else if (kind <= FR_READ_BARE) fred_doc_free((fred_doc *)out);
    else free(out);
    return end - begin;
}

int main(int argc, char **argv) {
    int rounds = 0, i = 1, r, k, n = 0;
    double log_sum[5] = { 0, 0, 0, 0, 0 };
    if (argc > 1) rounds = atoi(argv[1]);
    if (rounds) i++; else rounds = 200;
    printf("%-24s %6s | %6s %6s %6s %6s | %6s %6s %6s %6s | %6s %6s %6s\n",
           "file", "KB", "read:y", "fred", "diff", "bare",
           "writ:y", "fred", "diff", "bare", "pret:y", "fred", "diff");
    for (; i < argc; i++) {
        double best[RUN_COUNT], mbs[RUN_COUNT], d[5];
        u8 *dat;
        char *bare, *min, *pre;
        size_t len, bare_len, min_len, pre_len;
        yyjson_doc *ydoc;
        fred_doc *fdoc;
        const char *name = strrchr(argv[i], '/');
        if (!yy_file_read(argv[i], &dat, &len)) continue;
        ydoc = yyjson_read((char *)dat, len, 0);
        fdoc = fred_read((char *)dat, len, 0);
        if (!ydoc || !fdoc) { printf("cannot read %s\n", argv[i]); continue; }
        bare = fred_write(fdoc, FRED_WRITE_BARE_KEYS, &bare_len);
        min = fred_write(fdoc, 0, &min_len);
        pre = fred_write(fdoc, FRED_WRITE_PRETTY, &pre_len);
        for (k = 0; k < RUN_COUNT; k++) best[k] = 1e9;
        for (r = 0; r < rounds; r++) {
            for (k = 0; k < RUN_COUNT; k++) {
                /* alternate which one is first */
                int kind = (r & 1) ? RUN_COUNT - 1 - k : k;
                double t = run(kind, (char *)dat, len, min, min_len,
                               bare, bare_len,
                               ydoc, fdoc);
                if (t < best[kind]) best[kind] = t;
            }
        }
        for (k = 0; k < RUN_COUNT; k++) {
            size_t size = k <= FR_READ ? len :
                          k >= YY_PRETTY ? pre_len : min_len;
            mbs[k] = (double)size / best[k] / 1e6;
        }
        d[0] = mbs[FR_READ] / mbs[YY_READ];
        d[1] = mbs[FR_WRITE] / mbs[YY_WRITE];
        d[2] = mbs[FR_PRETTY] / mbs[YY_PRETTY];
        d[3] = best[FR_READ_MIN] / best[FR_READ_BARE];
        d[4] = best[FR_WRITE] / best[FR_WRITE_BARE];
        for (k = 0; k < 5; k++) log_sum[k] += log(d[k]);
        n++;
        printf("%-24s %6d | %6.0f %6.0f %+5.1f%% %+5.0f%% | "
               "%6.0f %6.0f %+5.1f%% %+5.0f%% | %6.0f %6.0f %+5.1f%%\n",
               name ? name + 1 : argv[i], (int)(len / 1000),
               mbs[YY_READ], mbs[FR_READ], (d[0] - 1) * 100, (d[3] - 1) * 100,
               mbs[YY_WRITE], mbs[FR_WRITE], (d[1] - 1) * 100,
               (d[4] - 1) * 100,
               mbs[YY_PRETTY], mbs[FR_PRETTY], (d[2] - 1) * 100);
        fflush(stdout);
        free(bare); free(min); free(pre); free(dat);
        yyjson_doc_free(ydoc);
        fred_doc_free(fdoc);
    }
    if (n) printf("geometric mean: read %+.1f%%, write %+.1f%%, "
                  "pretty write %+.1f%%, "
                  "bare read %+.1f%%, bare write %+.1f%%\n",
                  (exp(log_sum[0] / n) - 1) * 100,
                  (exp(log_sum[1] / n) - 1) * 100,
                  (exp(log_sum[2] / n) - 1) * 100,
                  (exp(log_sum[3] / n) - 1) * 100,
                  (exp(log_sum[4] / n) - 1) * 100);
    return 0;
}
