/*==============================================================================
 Appends, hostile input, the depth limit and allocation failures.
 *============================================================================*/

#include "yy_test_utils.h"
#include "fred_roundtrip.h"

#if !FRED_DISABLE_READER && !FRED_DISABLE_WRITER

/*==============================================================================
 * Text builder
 *============================================================================*/

typedef struct text {
    char *str;
    size_t len, cap;
} text;

static void text_add(text *txt, const char *str, size_t count) {
    size_t len = strlen(str);
    while (txt->len + len * count + 1 > txt->cap) {
        txt->cap = txt->cap ? txt->cap * 2 : 1024;
        txt->str = (char *)realloc(txt->str, txt->cap);
        yy_assert(txt->str);
    }
    while (count-- > 0) {
        memcpy(txt->str + txt->len, str, len);
        txt->len += len;
    }
    txt->str[txt->len] = '\0';
}

static void text_free(text *txt) {
    free(txt->str);
    memset(txt, 0, sizeof(*txt));
}



/*==============================================================================
 * Appends
 *============================================================================*/

static void check_append(const char *str, const char *expected) {
    fred_read_err err;
    fred_doc *doc = rt_read_exact(str, strlen(str), 0, &err);
    char *out;
    yy_assertf(doc, "%s\n%s\n", str, err.msg);
    out = fred_write(doc, 0, NULL);
    yy_assertf(out && !strcmp(out, expected), "%s\n%s\n", str, out);
    rt_check(doc, str, strlen(str));
    free(out);
    fred_doc_free(doc);
}

static void test_append(void) {
    const int num = 200000;
    fred_doc *doc;
    fred_val *root, *key, *val;
    size_t idx, max;
    text txt = { NULL, 0, 0 };
    char buf[64];
    int i;

    check_append("[] * 1 * [2] * a 3 * .b", "[1,[2],a 3,.b]");
    check_append("[1] //x\n * 2 // y", "[1,2]");
    check_append("{} * a: 1", "{\"a\":1}");
    /* a member that is replaced keeps its place */
    check_append("{a:1 b:{x:1}} * c: 3 * a: [4] * b: {y:2} * \"a\": 5",
                 "{\"a\":5,\"b\":{\"y\":2},\"c\":3}");
    /* appends only act on the root */
    check_append("{a:1} * b: {a:2}", "{\"a\":1,\"b\":{\"a\":2}}");
    /* repeated keys stay if there are no appends; get returns the last */
    check_append("{a:1 b:2 a:3}", "{\"a\":1,\"b\":2,\"a\":3}");
    check_append("{a:1 b:2 a:3} * c: 4", "{\"a\":3,\"b\":2,\"c\":4}");
    doc = fred_read("{a:1 b:2 a:3}", 13, 0);
    yy_assert(fred_get_int(fred_obj_get(fred_doc_get_root(doc), "a")) == 3);
    fred_doc_free(doc);

    /* many appends: the same key, then keys that were there before */
    text_add(&txt, "{k:0}", 1);
    text_add(&txt, "*k:[1 {a:2}]", (size_t)num);
    for (i = 0; i < num; i++) {
        snprintf(buf, sizeof(buf), "*k%d:%d\n", i % 1000, i);
        text_add(&txt, buf, 1);
    }
    doc = fred_read(txt.str, txt.len, 0);
    yy_assert(doc);
    root = fred_doc_get_root(doc);
    yy_assert(fred_obj_size(root) == 1001);
    yy_assert(fred_arr_size(fred_obj_get(root, "k")) == 2);
    fred_obj_foreach(root, idx, max, key, val) {
        if (!idx) continue;
        snprintf(buf, sizeof(buf), "k%d", (int)idx - 1);
        yy_assert(fred_equals_str(key, buf));
        yy_assert(fred_get_int(val) == num - 1000 + (int)idx - 1);
    }
    fred_doc_free(doc);
    text_free(&txt);

    /* every key is different */
    text_add(&txt, "{}", 1);
    for (i = 0; i < num; i++) {
        snprintf(buf, sizeof(buf), "*k%d:%d\n", i, i);
        text_add(&txt, buf, 1);
    }
    doc = fred_read(txt.str, txt.len, 0);
    yy_assert(fred_obj_size(fred_doc_get_root(doc)) == (size_t)num);
    fred_doc_free(doc);
    text_free(&txt);

    text_add(&txt, "[]", 1);
    text_add(&txt, " * .a", (size_t)num);
    doc = fred_read(txt.str, txt.len, 0);
    yy_assert(fred_arr_size(fred_doc_get_root(doc)) == (size_t)num);
    fred_doc_free(doc);
    text_free(&txt);
}



/*==============================================================================
 * Depth and hostile input
 *============================================================================*/

/** `count` times the opening, a value, and `count` times the closing. */
static fred_doc *read_deep(const char *open, const char *val, const char *close,
                           size_t count, fred_read_err *err) {
    text txt = { NULL, 0, 0 };
    fred_doc *doc;
    text_add(&txt, open, count);
    text_add(&txt, val, 1);
    text_add(&txt, close, count);
    doc = rt_read_exact(txt.str, txt.len, 0, err);
    text_free(&txt);
    return doc;
}

static void test_depth(void) {
    static const struct { const char *open, *val, *close; size_t level; } cases[] = {
        { "[", "", "]", 1 },
        { "[ ", "1", "]", 1 },
        { "{a:", "1", "}", 1 },
        { "{\n  \"a\": ", "{}", "\n}", 1 },
        { "a ", "1", "", 1 },
        { "a [", "1", "]", 2 },
        { "a(b=", "1", ") 1", 2 },
        { "\n.a(b=", "1", ")", 2 }
    };
    const size_t limit = FRED_READER_DEPTH_LIMIT;
    fred_read_err err;
    fred_doc *doc;
    size_t i;

    if (!limit) return;
    for (i = 0; i < yy_nelems(cases); i++) {
        size_t num = limit / cases[i].level;
        doc = read_deep(cases[i].open, cases[i].val, cases[i].close, num / 2,
                        &err);
        yy_assertf(doc, "%s\n%s\n", cases[i].open, err.msg);
        fred_doc_free(doc);
        doc = read_deep(cases[i].open, cases[i].val, cases[i].close, num + 1,
                        &err);
        yy_assertf(!doc && err.code == FRED_READ_ERROR_DEPTH, "%s\n%s\n",
                   cases[i].open, err.msg);
        /* no matter how long, with and without the closing */
        doc = read_deep(cases[i].open, cases[i].val, cases[i].close, 1000000,
                        &err);
        yy_assert(!doc && err.code == FRED_READ_ERROR_DEPTH);
        doc = read_deep(cases[i].open, "", "", 1000000, &err);
        yy_assert(!doc && err.code == FRED_READ_ERROR_DEPTH);
    }
    /* a tag that is read is not open any more */
    doc = read_deep(".a a 1 .b(c=d 2)", "", "", 10, &err);
    yy_assert(!doc);
    doc = read_deep("[", ".a a 1 .b(c=d 2)", "]", 10, &err);
    yy_assert(doc);
    fred_doc_free(doc);
    {
        text txt = { NULL, 0, 0 };
        text_add(&txt, "[", 1);
        text_add(&txt, ".a a 1 .b(c=d 2) e(){} f(g=[]) [] ", 10000);
        text_add(&txt, "]", 1);
        doc = rt_read_exact(txt.str, txt.len, 0, &err);
        yy_assertf(doc, "%s\n", err.msg);
        yy_assert(fred_arr_size(fred_doc_get_root(doc)) == 50000);
        fred_doc_free(doc);
        text_free(&txt);
    }
}

/** Long runs of one token, where a wrong reader takes quadratic time: these are
    a few megabytes, and have to end in milliseconds. */
static void test_long_input(void) {
    static const char *tokens[] = {
        "//\n", "/", " ", "\n", "1", "1_", "0.", "-", "\"", "\\", "`", "#",
        "#\"", "a", "a-", "a:", ".", ".a", "a ", "(", "a(", ")", "*", "* ",
        "*1", "*a:1", ",", "1,", "2026-12-17", "12:", "0x", "1e", "true",
        "null ", "n", "\xC3\xA9", "\xE2\x80\x8B", "\xFF", "``", "```", "```` ",
        "{a:1}", "[]"
    };
    static const char *starts[] = {
        "", "[", "{", "{a:", "a(", "[]", "{}", "\"", "`", "``", "#\"", "#`", "1",
        ".a("
    };
    size_t i, j;
    for (i = 0; i < yy_nelems(tokens); i++) {
        for (j = 0; j < yy_nelems(starts); j++) {
            text txt = { NULL, 0, 0 };
            fred_doc *doc;
            text_add(&txt, starts[j], 1);
            text_add(&txt, tokens[i], 300000 / strlen(tokens[i]));
            doc = fred_read(txt.str, txt.len, 0);
            fred_doc_free(doc);
            doc = fred_read(txt.str, txt.len, FRED_READ_STOP_WHEN_DONE);
            fred_doc_free(doc);
            text_free(&txt);
        }
    }
}



/*==============================================================================
 * Allocation failures
 *============================================================================*/

/** An allocator that fails at the call number `fail_at`, and after it. */
typedef struct fail_ctx {
    size_t calls, fail_at;
    long live;
} fail_ctx;

static void *fail_malloc(void *ctx_ptr, size_t size) {
    fail_ctx *ctx = (fail_ctx *)ctx_ptr;
    if (++ctx->calls >= ctx->fail_at) return NULL;
    ctx->live++;
    return malloc(size);
}

static void *fail_realloc(void *ctx_ptr, void *ptr, size_t old_size,
                          size_t size) {
    fail_ctx *ctx = (fail_ctx *)ctx_ptr;
    (void)old_size;
    if (++ctx->calls >= ctx->fail_at) return NULL;
    return realloc(ptr, size);
}

static void fail_free(void *ctx_ptr, void *ptr) {
    fail_ctx *ctx = (fail_ctx *)ctx_ptr;
    if (ptr) ctx->live--;
    free(ptr);
}

typedef bool (*fail_func)(const fred_alc *alc, const char *str, size_t len);

/** Run with a failure at every allocation, until a run without failures. */
static void run_fail(fail_func func, const char *str, size_t len) {
    size_t i;
    for (i = 1; ; i++) {
        fail_ctx ctx;
        fred_alc alc;
        bool suc;
        memset(&ctx, 0, sizeof(ctx));
        ctx.fail_at = i;
        alc.malloc = fail_malloc;
        alc.realloc = fail_realloc;
        alc.free = fail_free;
        alc.ctx = &ctx;
        suc = func(&alc, str, len);
        yy_assertf(ctx.live == 0, "leak, failure at call %d\n", (int)i);
        yy_assertf(suc == (ctx.calls < i), "failure at call %d\n", (int)i);
        if (suc) break;
    }
    yy_assert(i > 1);
}

static bool fail_read(const fred_alc *alc, const char *str, size_t len) {
    fred_read_err err;
    fred_doc *doc = fred_read_opts((char *)(void *)(size_t)str, len, 0, alc,
                                   &err);
    yy_assert(doc || err.code == FRED_READ_ERROR_MEMORY_ALLOCATION);
    fred_doc_free(doc);
    return doc != NULL;
}

static bool fail_read_insitu(const fred_alc *alc, const char *str, size_t len) {
    fred_read_err err;
    char *buf = (char *)calloc(1, len + FRED_PADDING_SIZE);
    fred_doc *doc;
    memcpy(buf, str, len);
    doc = fred_read_opts(buf, len, FRED_READ_INSITU, alc, &err);
    yy_assert(doc || err.code == FRED_READ_ERROR_MEMORY_ALLOCATION);
    fred_doc_free(doc);
    free(buf);
    return doc != NULL;
}

static bool fail_write(const fred_alc *alc, const char *str, size_t len) {
    static const fred_write_flag flags[] = {
        0, FRED_WRITE_PRETTY, FRED_WRITE_BARE_KEYS,
        FRED_WRITE_PRETTY | FRED_WRITE_BARE_KEYS | FRED_WRITE_NEWLINE_AT_END
    };
    fred_doc *doc = fred_read(str, len, 0);
    fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
    bool suc = true;
    size_t i;
    for (i = 0; i < yy_nelems(flags) * 2 && suc; i++) {
        fred_write_flag flg = flags[i / 2];
        fred_write_err err;
        char *out = (i & 1) ? fred_mut_write_opts(mdoc, flg, alc, NULL, &err)
                            : fred_write_opts(doc, flg, alc, NULL, &err);
        yy_assert(out || err.code == FRED_WRITE_ERROR_MEMORY_ALLOCATION);
        suc = out != NULL;
        if (out) alc->free(alc->ctx, out);
    }
    fred_mut_doc_free(mdoc);
    fred_doc_free(doc);
    return suc;
}

static bool fail_copy(const fred_alc *alc, const char *str, size_t len) {
    fred_doc *doc = fred_read(str, len, 0), *imut = NULL;
    fred_mut_doc *mdoc = fred_doc_mut_copy(doc, alc), *copy = NULL;
    if (mdoc) copy = fred_mut_doc_mut_copy(mdoc, alc);
    if (copy) imut = fred_mut_doc_imut_copy(copy, alc);
    if (imut) yy_assert(fred_equals(rt_root(doc), rt_root(imut)));
    fred_mut_doc_free(mdoc);
    fred_mut_doc_free(copy);
    fred_doc_free(imut);
    fred_doc_free(doc);
    return imut != NULL;
}

/** The functions that create values must return NULL and leave the document
    valid. */
static bool fail_build(const fred_alc *alc, const char *str, size_t len) {
    static const uint8_t dat[40] = { 1, 2, 3 };
    fred_mut_doc *doc = fred_mut_doc_new(alc);
    fred_mut_val *root, *val;
    fred_temporal tmp;
    bool suc = false;
    int i;
    (void)str; (void)len;
    if (!doc) return false;
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    yy_assert(fred_temporal_parse("2026-12-17T14:35:54.5+01:00", 27, &tmp));
    for (i = 0; root && i < 40; i++) {
        val = fred_mut_bytescpy(doc, dat, sizeof(dat));
        if (!val || !fred_mut_arr_append(root, val)) goto done;
        val = fred_mut_temporal(doc, &tmp);
        if (!val || !fred_mut_arr_append(root, val)) goto done;
        val = fred_mut_temporal_strn(doc, "2026-12-17", 10);
        if (!val || !fred_mut_arr_append(root, val)) goto done;
        val = fred_mut_bigint(doc, "18446744073709551616", 20);
        if (!val || !fred_mut_arr_append(root, val)) goto done;
        val = fred_mut_tag(doc, "a", NULL);
        if (!val || !fred_mut_arr_append(root, val)) goto done;
        val = fred_mut_tagncpy(doc, "bc", 2, NULL);
        if (!val || !fred_mut_arr_append(root, val)) goto done;
    }
    suc = root != NULL;
done:
    if (root) {
        char *out = fred_mut_write(doc, 0, NULL);
        fred_doc *read = out ? fred_read(out, strlen(out), 0) : NULL;
        yy_assert(read);
        fred_doc_free(read);
        free(out);
    }
    fred_mut_doc_free(doc);
    return suc;
}

static void test_fail(void) {
    static const char *cases[] = {
        "1", "a b 1", "\"abc\"", "2026-12-17", "18446744073709551616",
        "[1,2]", "{a:t(m=1 \"n o\"=[2] p={q:3})[4 {r:u 5}] b:.v(w=x 6)}",
        "{\n  \"a\": [1, 2.5, \"x\", 2026-12-17]\n}",
        "{a:1 b:2} * c: 3 * a: 4 * b: {c: 5}"
    };
    static const fail_func funcs[] = {
        fail_read, fail_read_insitu, fail_write, fail_copy
    };
    text txt = { NULL, 0, 0 };
    size_t i, j;
    for (j = 0; j < yy_nelems(funcs); j++) {
        for (i = 0; i < yy_nelems(cases); i++) {
            run_fail(funcs[j], cases[i], strlen(cases[i]));
        }
        /* large enough for every buffer to grow, in both parsers */
        text_add(&txt, "[", 1);
        text_add(&txt, "1,", 400);
        text_add(&txt, "[{a:t(m=1)[.b(c=#\"AQ==\") 1_0]}]", 200);
        text_add(&txt, "]*2*a 3", 1);
        run_fail(funcs[j], txt.str, txt.len);
        text_free(&txt);
        text_add(&txt, "[\n  ", 1);
        text_add(&txt, "1,", 400);
        text_add(&txt, "a [", 200);
        text_add(&txt, "]", 201);
        run_fail(funcs[j], txt.str, txt.len);
        text_free(&txt);
    }
    run_fail(fail_build, NULL, 0);
}



/*==============================================================================
 * Files
 *============================================================================*/

#if !FRED_DISABLE_FILE
static void test_file(void) {
    const char *path = "test_limits.tmp.fred";
    const char *str = "{a: t 1, b: 2026-12-17} * b: .x";
    const char *exp = "{a:t 1,b:.x}";
    fred_read_err err;
    fred_doc *doc, *copy;
    char *dat;
    size_t len;

    yy_assert(yy_file_write(path, (u8 *)(void *)(size_t)str, strlen(str)));
    doc = fred_read_file(path, 0, NULL, &err);
    yy_assertf(doc, "%s\n", err.msg);
    yy_assert(fred_write_file(path, doc, FRED_WRITE_BARE_KEYS, NULL, NULL));
    yy_assert(yy_file_read(path, (u8 **)(void *)&dat, &len));
    yy_assert(len == strlen(exp) && !memcmp(dat, exp, len));
    free(dat);
    copy = fred_read_file(path, 0, NULL, &err);
    yy_assert(fred_equals(rt_root(doc), rt_root(copy)));
    fred_doc_free(copy);
    {
        fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
        yy_assert(fred_mut_write_file(path, mdoc, FRED_WRITE_PRETTY, NULL,
                                      NULL));
        fred_mut_doc_free(mdoc);
    }
    copy = fred_read_file(path, 0, NULL, &err);
    yy_assert(fred_equals(rt_root(doc), rt_root(copy)));
    fred_doc_free(copy);
    fred_doc_free(doc);
    yy_assert(yy_file_delete(path));
}
#endif

yy_test_case(test_limits) {
    test_append();
    test_depth();
    test_long_input();
    test_fail();
#if !FRED_DISABLE_FILE
    test_file();
#endif
}

#else
yy_test_case(test_limits) {}
#endif
