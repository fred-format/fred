/* Smoke test for old compilers and environments without CMake support */

#include "fred.h"

#define SMOKE_BUF_SIZE ((size_t)32 * 1024)
static unsigned char smoke_buf[SMOKE_BUF_SIZE];
static fred_alc smoke_alc;

#if FRED_FREESTANDING
#define yy_assert(expr) do { \
    if (!(expr)) return 1; \
} while (0)
#else
#define yy_assert(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Assertion failed: %s (%s:%d)\n", \
                #expr, __FILE__, __LINE__); \
        abort(); \
    } \
} while (0)
#endif

static int str_eq(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    return la == lb && memcmp(a, b, la) == 0;
}

static int test_read(void) {
    const char *json = "{\"str\":\"Harry\",\"fp\":0.5,\"arr\":[42,-42,null]}";
    fred_doc *doc;
    fred_val *root, *arr;
    char *out;

    doc = fred_read_opts((char *)(void *)json, strlen(json), 0, &smoke_alc, NULL);
    yy_assert(doc != NULL);
    
    root = fred_doc_get_root(doc);
    yy_assert(fred_is_str(fred_obj_get(root, "str")));
    yy_assert(fred_equals_str(fred_obj_get(root, "str"), "Harry"));
    yy_assert(fred_is_real(fred_obj_get(root, "fp")));
    yy_assert(fred_get_real(fred_obj_get(root, "fp")) == 0.5);
    
    arr = fred_obj_get(root, "arr");
    yy_assert(fred_is_arr(arr) && fred_arr_size(arr) == 3);
    yy_assert(fred_get_int(fred_arr_get(arr, 0)) == 42);
    yy_assert(fred_get_int(fred_arr_get(arr, 1)) == -42);
    yy_assert(fred_is_null(fred_arr_get(arr, 2)));
    
    out = fred_write_opts(doc, 0, &smoke_alc, NULL, NULL);
    yy_assert(out != NULL);
    yy_assert(str_eq(json, out));
    smoke_alc.free(smoke_alc.ctx, out);
    
    fred_doc_free(doc);
    return 0;
}

static int test_write(void) {
    const char *json = "{\"str\":\"Harry\",\"fp\":0.5,\"arr\":[42,-42,null]}";
    fred_mut_doc *doc;
    fred_mut_val *root, *arr;
    char *out;

    doc = fred_mut_doc_new(&smoke_alc);
    yy_assert(doc != NULL);

    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_obj_add_str(doc, root, "str", "Harry");
    fred_mut_obj_add_real(doc, root, "fp", 0.5);

    arr = fred_mut_arr(doc);
    fred_mut_obj_add(root, fred_mut_str(doc, "arr"), arr);
    fred_mut_arr_add_int(doc, arr, 42);
    fred_mut_arr_add_int(doc, arr, -42);
    fred_mut_arr_add_null(doc, arr);

    out = fred_mut_write_opts(doc, 0, &smoke_alc, NULL, NULL);
    yy_assert(out != NULL);
    yy_assert(str_eq(out, json));
    smoke_alc.free(smoke_alc.ctx, out);
    
    fred_mut_doc_free(doc);
    return 0;
}

int main(void) {
#if !FRED_FREESTANDING && !FRED_DISABLE_FILE
    printf("fred %s smoke test...\n", FRED_VERSION_STRING);
#endif

    fred_alc_pool_init(&smoke_alc, smoke_buf, sizeof(smoke_buf));
    if (test_read()) return 1;
    if (test_write()) return 1;

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE
    printf("All smoke tests passed\n");
#endif

    return 0;
}
