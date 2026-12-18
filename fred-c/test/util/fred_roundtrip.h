/*==============================================================================
 Writes a document in every way, reads the text again and compares.
 Shared by the tests and the fuzzer.
 *============================================================================*/

#ifndef fred_roundtrip_h
#define fred_roundtrip_h

#include "fred.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define rt_assert(expr, dat, len) do { \
    if (!(expr)) { \
        fprintf(stderr, "Assertion failed: %s (%s: %d)\n", \
                #expr, __FILE__, __LINE__); \
        fprintf(stderr, "in: %.*s\n", \
                (int)((len) > 4000 ? 4000 : (len)), (const char *)(dat)); \
        abort(); \
    } \
} while (0)

static fred_val *rt_root(fred_doc *doc) {
    return fred_doc_get_root(doc);
}

/** Read a copy of the text in a buffer of the exact size, where a sanitizer
    sees a read or a write past the end. */
static fred_doc *rt_read_exact(const char *dat, size_t len,
                               fred_read_flag flg, fred_read_err *err) {
    size_t pad = (flg & FRED_READ_INSITU) ? FRED_PADDING_SIZE : 0;
    char *buf = (char *)malloc(len + pad + (len + pad == 0));
    fred_doc *doc;
    memcpy(buf, dat, len);
    if (pad) memset(buf + len, 0, pad);
    doc = fred_read_opts(buf, len, flg, NULL, err);
    if ((flg & FRED_READ_INSITU) && doc) {
        /* the values point to the buffer: copy them before it is released */
        fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
        fred_doc *copy = fred_mut_doc_imut_copy(mdoc, NULL);
        rt_assert(fred_equals(rt_root(doc), rt_root(copy)), dat, len);
        copy->dat_read = doc->dat_read;
        fred_mut_doc_free(mdoc);
        fred_doc_free(doc);
        doc = copy;
    }
    free(buf);
    return doc;
}

/** Copy a document with more or less whitespace after its first bracket, which
    makes `fred_read_opts()` choose its other parser. Returns NULL if the
    document does not begin with a bracket. */
static char *rt_other_parser(const char *dat, size_t len, size_t *new_len) {
    size_t pos = 0, end;
    char *buf;
    while (pos < len && strchr(" \t\r\n/", dat[pos]) && dat[pos]) {
        if (dat[pos++] == '/') while (pos < len && dat[pos] != '\n') pos++;
    }
    if (pos == len || (dat[pos] != '[' && dat[pos] != '{')) return NULL;
    end = ++pos;
    while (end < len && strchr(" \t\r\n", dat[end]) && dat[end]) end++;
    buf = (char *)malloc(len + 2);
    memcpy(buf, dat, pos);
    if (end - pos < 2) buf[pos] = buf[pos + 1] = ' ';
    *new_len = pos + (end - pos < 2 ? 2 : 0);
    memcpy(buf + *new_len, dat + end, len - end);
    *new_len += len - end;
    return buf;
}

/** Read in every way: in a buffer of the exact size, in-situ, and with both
    parsers. All must agree. Returns the document, or NULL with the error. */
static fred_doc *rt_read(const char *dat, size_t len, fred_read_err *err) {
    size_t other_len;
    char *other;
    int i;
    fred_doc *doc = rt_read_exact(dat, len, 0, err);
    for (i = 1; i < 4; i++) {
        fred_read_err err2;
        fred_doc *doc2;
        fred_read_flag flg = (i & 1) ? FRED_READ_INSITU : 0;
        if (i < 2) {
            doc2 = rt_read_exact(dat, len, flg, &err2);
            rt_assert(err->code == err2.code, dat, len);
            rt_assert(err->pos == err2.pos, dat, len);
        } else {
            other = rt_other_parser(dat, len, &other_len);
            if (!other) break;
            doc2 = rt_read_exact(other, other_len, flg, &err2);
            rt_assert(err->code == err2.code, dat, len);
            /* the same position, before or after the change */
            rt_assert(err->pos == err2.pos ||
                      len - err->pos == other_len - err2.pos, dat, len);
            free(other);
        }
        rt_assert((doc != NULL) == (doc2 != NULL), dat, len);
        if (doc) {
            rt_assert(fred_equals(rt_root(doc), rt_root(doc2)), dat, len);
        }
        fred_doc_free(doc2);
    }
    rt_assert(doc || (err->msg && err->code && err->pos <= len), dat, len);
    return doc;
}

/** Write with all flags, read again and compare. */
static void rt_check(fred_doc *doc, const char *dat, size_t dat_len) {
    static const fred_write_flag flags[] = {
        FRED_WRITE_NOFLAG,
        FRED_WRITE_BARE_KEYS,
        FRED_WRITE_ESCAPE_UNICODE | FRED_WRITE_ESCAPE_SLASHES,
        FRED_WRITE_ESCAPE_UNICODE | FRED_WRITE_BARE_KEYS,
        FRED_WRITE_PRETTY,
        FRED_WRITE_PRETTY_TWO_SPACES | FRED_WRITE_BARE_KEYS |
            FRED_WRITE_NEWLINE_AT_END
    };
    size_t i;
    fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
    fred_mut_doc *mcopy = fred_mut_doc_mut_copy(mdoc, NULL);
    fred_doc *copy = fred_mut_doc_imut_copy(mcopy, NULL);
    rt_assert(mdoc && mcopy && copy, dat, dat_len);
    rt_assert(fred_mut_equals(mdoc->root, mcopy->root), dat, dat_len);
    rt_assert(fred_equals(rt_root(doc), rt_root(copy)), dat, dat_len);
    rt_assert(fred_equals(rt_root(doc), rt_root(doc)), dat, dat_len);

    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
        size_t len = 0, mlen = 0, len2 = 0;
        fred_read_err rerr;
        fred_write_err werr, merr;
        char *txt = fred_write_opts(doc, flags[i], NULL, &len, &werr);
        char *mtxt = fred_mut_write_opts(mdoc, flags[i], NULL, &mlen, &merr);
        char *txt2;
        fred_doc *again;
        rt_assert(txt && mtxt, dat, dat_len);
        rt_assert(len == mlen && !memcmp(txt, mtxt, len), dat, dat_len);
        rt_assert(strlen(txt) == len, dat, dat_len);
        again = rt_read_exact(txt, len, 0, &rerr);
        if (!again) fprintf(stderr, "out: %s\nmsg: %s at %d\n", txt, rerr.msg,
                            (int)rerr.pos);
        rt_assert(again, dat, dat_len);
        if (!fred_equals(rt_root(doc), rt_root(again))) {
            fprintf(stderr, "out: %s\n", txt);
            rt_assert(0 && "the text is another value", dat, dat_len);
        }
        txt2 = fred_write_opts(again, flags[i], NULL, &len2, &werr);
        rt_assert(txt2 && len2 == len && !memcmp(txt, txt2, len), dat, dat_len);
        free(txt2);
        free(txt);
        free(mtxt);
        fred_doc_free(again);
    }
    fred_doc_free(copy);
    fred_mut_doc_free(mcopy);
    fred_mut_doc_free(mdoc);
}

/** Read with the other flags, and in the memory that
    fred_read_max_memory_usage() says. */
static void rt_check_flags(fred_doc *doc, const char *dat, size_t len) {
    fred_read_err err;
    fred_doc *doc2;
    char *txt;
    size_t i, txt_len;
    fred_alc alc;

    for (i = 0; i < 2; i++) {
        fred_read_flag flg = i ? FRED_READ_INSITU : 0;
        size_t size = fred_read_max_memory_usage(len, flg);
        void *mem = malloc(size);
        char *buf = (char *)calloc(1, len + FRED_PADDING_SIZE);
        rt_assert(fred_alc_pool_init(&alc, mem, size), dat, len);
        memcpy(buf, dat, len);
        doc2 = fred_read_opts(buf, len, flg, &alc, &err);
        rt_assert((doc != NULL) == (doc2 != NULL), dat, len);
        if (doc) rt_assert(fred_equals(rt_root(doc), rt_root(doc2)), dat, len);
        fred_doc_free(doc2);
        free(buf);
        free(mem);
    }

    /* raw numbers are written as they are */
    doc2 = rt_read_exact(dat, len, FRED_READ_NUMBER_AS_RAW, &err);
    rt_assert(!doc || doc2, dat, len);
    if (doc2) {
        txt = fred_write(doc2, 0, &txt_len);
        rt_assert(txt, dat, len);
        fred_doc_free(doc2);
        doc2 = rt_read_exact(txt, txt_len, 0, &err);
        rt_assert((doc != NULL) == (doc2 != NULL), dat, len);
        if (doc) rt_assert(fred_equals(rt_root(doc), rt_root(doc2)), dat, len);
        fred_doc_free(doc2);
        free(txt);
    }

    /* stop at the first value; every document can start in this way */
    doc2 = rt_read_exact(dat, len, FRED_READ_STOP_WHEN_DONE, &err);
    if (doc2) {
        rt_assert(doc2->dat_read > 0 && doc2->dat_read <= len, dat, len);
        rt_check(doc2, dat, len);
    } else {
        rt_assert(!doc, dat, len);
    }
    fred_doc_free(doc2);
}

#endif
