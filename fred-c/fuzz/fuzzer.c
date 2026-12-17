#include <stdlib.h>
#include <string.h>
#include <fred.h>

/* Fuzzer-only allocator cap (not a library limit).
   OSS-Fuzz kills processes above ~2560MB RSS. Valid deep nesting with
   pretty-print can expand hugely; return NULL before the process is killed. */
#ifndef FRED_FUZZ_ALLOC_LIMIT
#   define FRED_FUZZ_ALLOC_LIMIT (512u * 1024u * 1024u)
#endif

static void *fuzz_malloc(void *ctx, size_t size) {
    (void)ctx;
    if (size > FRED_FUZZ_ALLOC_LIMIT) return NULL;
    return malloc(size);
}

static void *fuzz_realloc(void *ctx, void *ptr, size_t old_size, size_t size) {
    (void)ctx;
    (void)old_size;
    if (size > FRED_FUZZ_ALLOC_LIMIT) return NULL;
    return realloc(ptr, size);
}

static void fuzz_free(void *ctx, void *ptr) {
    (void)ctx;
    free(ptr);
}

static const fred_alc FUZZ_ALC = {
    fuzz_malloc, fuzz_realloc, fuzz_free, NULL
};

/*----------------------------------------------------------------------------*/

static void test_with_flags(const uint8_t *data, size_t size,
                            fred_read_flag rflg, fred_write_flag wflg) {
    fred_doc *idoc = fred_read_opts((char *)data, size, rflg, &FUZZ_ALC, NULL);
    fred_mut_doc *mdoc = fred_doc_mut_copy(idoc, &FUZZ_ALC);
    char *ijson = fred_write_opts(idoc, wflg, &FUZZ_ALC, NULL, NULL);
    if (ijson) FUZZ_ALC.free(FUZZ_ALC.ctx, ijson);
    char *mjson = fred_mut_write_opts(mdoc, wflg, &FUZZ_ALC, NULL, NULL);
    if (mjson) FUZZ_ALC.free(FUZZ_ALC.ctx, mjson);
    fred_doc_free(idoc);
    fred_mut_doc_free(mdoc);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    test_with_flags(data, size,
                    FRED_READ_NOFLAG,
                    FRED_WRITE_NOFLAG);
    test_with_flags(data, size,
                    FRED_READ_JSON5,
                    FRED_WRITE_PRETTY |
                    FRED_WRITE_ESCAPE_UNICODE |
                    FRED_WRITE_ESCAPE_SLASHES |
                    FRED_WRITE_ALLOW_INF_AND_NAN);
    return 0;
}
