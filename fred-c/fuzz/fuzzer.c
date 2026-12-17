/*==============================================================================
 libFuzzer target: reads a document in every way, writes it with every flag,
 reads the text again and compares. Any difference aborts.
 *============================================================================*/

#include <stdint.h>
#include "fred.h"
#include "fred_roundtrip.h"

/** The functions that read a single value from a string. */
static void test_values(const char *str, size_t len) {
    fred_temporal tmp, again;
    char buf[FRED_TEMPORAL_BUF_LEN];
    fred_val val;
    const char *end;

    if (fred_temporal_parse(str, len, &tmp)) {
        size_t buf_len = fred_temporal_write(&tmp, buf);
        rt_assert(buf_len, str, len);
        rt_assert(fred_temporal_parse(buf, buf_len, &again), str, len);
        rt_assert(!memcmp(&tmp, &again, sizeof(tmp)), str, len);
    }

    end = fred_read_number(str, &val, 0, NULL, NULL);
    if (end) {
        fred_read_err err;
        fred_doc *doc = rt_read_exact(str, (size_t)(end - str), 0, &err);
        rt_assert(end > str && end <= str + len, str, len);
        rt_assert(doc && fred_equals(&val, doc->root), str, len);
        fred_doc_free(doc);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    const char *dat = (const char *)data;
    fred_read_err err;
    fred_doc *doc = rt_read(dat, size, &err);
    char *str;
    if (doc) rt_check(doc, dat, size);
    rt_check_flags(doc, dat, size);
    fred_doc_free(doc);

    str = (char *)malloc(size + 1); /* with a null terminator */
    memcpy(str, dat, size);
    str[size] = '\0';
    test_values(str, size);
    free(str);
    return 0;
}
