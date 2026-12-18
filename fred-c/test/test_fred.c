/*==============================================================================
 The values that JSON does not have: tags, dates, byte strings and integers
 beyond 64 bits. Reader, writer and mutable documents.
 *============================================================================*/

#include "yy_test_utils.h"
#include "fred_roundtrip.h"

#if !FRED_DISABLE_READER && !FRED_DISABLE_WRITER

static fred_doc *read_ok(const char *str) {
    fred_read_err err;
    fred_doc *doc = rt_read_exact(str, strlen(str), 0, &err);
    yy_assertf(doc, "%s\n%s at %d\n", str, err.msg, (int)err.pos);
    rt_check(doc, str, strlen(str));
    return doc;
}

static void read_fail(const char *str, fred_read_code code, size_t pos) {
    fred_read_err err;
    fred_doc *doc = rt_read_exact(str, strlen(str), 0, &err);
    yy_assertf(!doc, "%s\n", str);
    yy_assertf(err.code == code && err.pos == pos, "%s\ncode %d at %d: %s\n",
               str, (int)err.code, (int)err.pos, err.msg);
}

/** Compare the text of a document with the one of the mutable copy as well. */
static void check_write(const char *str, fred_write_flag flg,
                        const char *expected) {
    fred_doc *doc = read_ok(str);
    fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
    char *out = fred_write(doc, flg, NULL);
    char *mout = fred_mut_write(mdoc, flg, NULL);
    yy_assertf(out && !strcmp(out, expected), "%s\n%s\n", str, out);
    yy_assertf(mout && !strcmp(mout, expected), "%s\n%s\n", str, mout);
    free(out);
    free(mout);
    fred_mut_doc_free(mdoc);
    fred_doc_free(doc);
}



/*==============================================================================
 * Dates and times
 *============================================================================*/

static void test_temporal(void) {
    static const struct {
        const char *str;
        const char *out; /* NULL if it is the same text */
        fred_temporal tmp;
    } cases[] = {
        /* kind, month, day, hour, minute, second, fraction digits,
           unknown_offset, year, offset, nanosecond */
        { "2026-12-17", NULL,
          { FRED_SUBTYPE_DATE, 12, 17, 0, 0, 0, 0, 0, 2026, 0, 0 } },
        { "0000-02-29", NULL,
          { FRED_SUBTYPE_DATE, 2, 29, 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "9999-12-31", NULL,
          { FRED_SUBTYPE_DATE, 12, 31, 0, 0, 0, 0, 0, 9999, 0, 0 } },
        { "00:00:00", NULL,
          { FRED_SUBTYPE_TIME, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "23:59:60.5", NULL,
          { FRED_SUBTYPE_TIME, 0, 0, 23, 59, 60, 1, 0, 0, 0, 500000000 } },
        { "14:35:54.830", NULL,
          { FRED_SUBTYPE_TIME, 0, 0, 14, 35, 54, 3, 0, 0, 0, 830000000 } },
        { "14:35:54.000000001", NULL,
          { FRED_SUBTYPE_TIME, 0, 0, 14, 35, 54, 9, 0, 0, 0, 1 } },
        { "14:35:54.12345678900", "14:35:54.123456789",
          { FRED_SUBTYPE_TIME, 0, 0, 14, 35, 54, 9, 0, 0, 0, 123456789 } },
        { "2026-12-17t14:35:54", "2026-12-17T14:35:54",
          { FRED_SUBTYPE_LOCAL, 12, 17, 14, 35, 54, 0, 0, 2026, 0, 0 } },
        { "2026-12-17T14:35:54z", "2026-12-17T14:35:54Z",
          { FRED_SUBTYPE_OFFSET, 12, 17, 14, 35, 54, 0, 0, 2026, 0, 0 } },
        { "2026-12-17T14:35:54+00:00", "2026-12-17T14:35:54Z",
          { FRED_SUBTYPE_OFFSET, 12, 17, 14, 35, 54, 0, 0, 2026, 0, 0 } },
        { "2026-12-17T14:35:54-00:00", NULL,
          { FRED_SUBTYPE_OFFSET, 12, 17, 14, 35, 54, 0, 1, 2026, 0, 0 } },
        { "2026-12-17T14:35:54.5+23:59", NULL,
          { FRED_SUBTYPE_OFFSET, 12, 17, 14, 35, 54, 1, 0, 2026, 1439,
            500000000 } },
        { "2026-12-17T14:35:54-03:30", NULL,
          { FRED_SUBTYPE_OFFSET, 12, 17, 14, 35, 54, 0, 0, 2026, -210, 0 } }
    };
    static const char *invalid[] = {
        "", "2", "2026", "2026-", "2026-12", "2026-12-1", "2026-12-177",
        "2026-1-17", "2026-00-17", "2026-13-17", "2026-12-00", "2026-12-32",
        "2026-02-29", "1900-02-29", "2026-04-31", "202-12-17", "12026-12-17",
        "-2026-12-17", "2026-12-17 ", " 2026-12-17", "2026-12-17T",
        "2026-12-17T14", "2026-12-17T14:35", "2026-12-17T14:35:5",
        "2026-12-17 14:35:54", "2026-12-17T14:35:54.", "14:35", "24:00:00",
        "14:60:00", "14:35:61", "14:35:54.", "14:35:54.a", "14:35:54Z",
        "14:35:54+01:00", "2026-12-17Z", "2026-12-17T14:35:54+24:00",
        "2026-12-17T14:35:54+01:60", "2026-12-17T14:35:54+01",
        "2026-12-17T14:35:54+0100", "2026-12-17T14:35:54Zz", "2026_12_17"
    };
    static const struct {
        const char *str;
        fred_temporal tmp;
    } fraction[] = {
        /* the digits that the nanosecond needs are written in any case */
        { "01:02:03.5",
          { FRED_SUBTYPE_TIME, 0, 0, 1, 2, 3, 0, 0, 0, 0, 500000000 } },
        { "01:02:03.123",
          { FRED_SUBTYPE_TIME, 0, 0, 1, 2, 3, 1, 0, 0, 0, 123000000 } },
        { "01:02:03.1230",
          { FRED_SUBTYPE_TIME, 0, 0, 1, 2, 3, 4, 0, 0, 0, 123000000 } },
        { "01:02:03.000000000",
          { FRED_SUBTYPE_TIME, 0, 0, 1, 2, 3, 9, 0, 0, 0, 0 } }
    };
    fred_temporal tmp;
    char buf[FRED_TEMPORAL_BUF_LEN];
    size_t i, len;

    for (i = 0; i < yy_nelems(cases); i++) {
        const fred_temporal *exp = &cases[i].tmp;
        const char *str = cases[i].str;
        const char *out = cases[i].out ? cases[i].out : str;
        fred_doc *doc;
        fred_val *val;

        memset(&tmp, 0xFF, sizeof(tmp));
        yy_assertf(fred_temporal_parse(str, strlen(str), &tmp), "%s\n", str);
        yy_assert(tmp.kind == exp->kind && tmp.year == exp->year &&
                  tmp.month == exp->month && tmp.day == exp->day &&
                  tmp.hour == exp->hour && tmp.minute == exp->minute &&
                  tmp.second == exp->second && tmp.offset == exp->offset &&
                  tmp.nanosecond == exp->nanosecond &&
                  tmp.fraction == exp->fraction &&
                  tmp.unknown_offset == exp->unknown_offset);
        len = fred_temporal_write(&tmp, buf);
        yy_assertf(len == strlen(out) && !strcmp(buf, out), "%s\n", buf);

        /* the same from a document, which keeps the text */
        doc = read_ok(str);
        val = fred_doc_get_root(doc);
        yy_assert(fred_is_temporal(val));
        yy_assert(fred_is_date(val) == (exp->kind == FRED_SUBTYPE_DATE));
        yy_assert(fred_is_time(val) == (exp->kind == FRED_SUBTYPE_TIME));
        yy_assert(fred_is_local_datetime(val) ==
                  (exp->kind == FRED_SUBTYPE_LOCAL));
        yy_assert(fred_is_offset_datetime(val) ==
                  (exp->kind == FRED_SUBTYPE_OFFSET));
        yy_assert(!strcmp(fred_get_temporal_str(val), str));
        yy_assert(fred_get_len(val) == strlen(str));
        memset(&tmp, 0xFF, sizeof(tmp));
        yy_assert(fred_get_temporal(val, &tmp));
        yy_assert(tmp.nanosecond == exp->nanosecond);
        yy_assert(!fred_is_str(val) && !fred_is_num(val) && !fred_is_ctn(val));
        yy_assert(!fred_get_str(val) && !fred_get_bytes(val));
        fred_doc_free(doc);
    }
    for (i = 0; i < yy_nelems(invalid); i++) {
        yy_assertf(!fred_temporal_parse(invalid[i], strlen(invalid[i]), &tmp),
                   "%s\n", invalid[i]);
    }
    for (i = 0; i < yy_nelems(fraction); i++) {
        yy_assert(fred_temporal_write(&fraction[i].tmp, buf));
        yy_assertf(!strcmp(buf, fraction[i].str), "%s\n", buf);
    }

    /* more digits than the fields can hold: the text has them */
    {
        const char *str = "14:35:54.1234567891";
        fred_doc *doc = read_ok(str);
        fred_val *val = fred_doc_get_root(doc);
        yy_assert(fred_temporal_parse(str, strlen(str), NULL));
        yy_assert(!fred_temporal_parse(str, strlen(str), &tmp));
        yy_assert(!fred_get_temporal(val, &tmp));
        yy_assert(!strcmp(fred_get_temporal_str(val), str));
        fred_doc_free(doc);
    }

    /* fields out of range */
#define bad_field(_field, _num) do { \
        yy_assert(fred_temporal_parse("2026-12-17T14:35:54.5+01:00", 27, &tmp)); \
        tmp._field = _num; \
        yy_assert(!fred_temporal_write(&tmp, buf)); \
    } while (0)
    bad_field(kind, 0xFF);
    bad_field(year, -1);
    bad_field(year, 10000);
    bad_field(month, 0);
    bad_field(month, 13);
    bad_field(day, 0);
    bad_field(day, 32);
    bad_field(hour, 24);
    bad_field(minute, 60);
    bad_field(second, 61);
    bad_field(fraction, 10);
    bad_field(nanosecond, 1000000000);
    bad_field(offset, 1440);
    bad_field(offset, -1440);
#undef bad_field

    yy_assert(!fred_temporal_parse(NULL, 0, &tmp));
    yy_assert(!fred_temporal_write(NULL, buf));
    yy_assert(!fred_is_temporal(NULL) && !fred_is_date(NULL));
    yy_assert(!fred_get_temporal(NULL, &tmp) && !fred_get_temporal_str(NULL));

    read_fail("2026-02-30", FRED_READ_ERROR_INVALID_TEMPORAL, 8);
    read_fail("[2026-12-17T14:35:54z1]",
              FRED_READ_ERROR_UNEXPECTED_CHARACTER, 21);
}



/*==============================================================================
 * Bytes
 *============================================================================*/

static void test_bytes(void) {
    static const struct { const char *str, *dat; size_t len; } cases[] = {
        { "#\"\"", "", 0 },
        { "#\"AA==\"", "\0", 1 },
        { "#\"AAE=\"", "\0\1", 2 },
        { "#\"aGVsbG8=\"", "hello", 5 },
        { "#\"aGVsbG8\"", "hello", 5 },
        { "#\" aGV\r\n\tsb G8 = \"", "hello", 5 },
        { "#\"/+8=\"", "\xFF\xEF", 2 }
    };
    unsigned char dat[256];
    char str[400];
    size_t i, len;

    for (i = 0; i < yy_nelems(cases); i++) {
        fred_doc *doc = read_ok(cases[i].str);
        fred_val *val = fred_doc_get_root(doc);
        yy_assert(fred_is_bytes(val) && !fred_is_str(val));
        yy_assert(fred_get_len(val) == cases[i].len);
        yy_assert(!memcmp(fred_get_bytes(val), cases[i].dat, cases[i].len));
        yy_assert(fred_get_bytes(val)[cases[i].len] == 0);
        fred_doc_free(doc);
    }

    /* every length, with every value of a byte */
    for (i = 0; i < 256; i++) dat[i] = (unsigned char)(i * 167 + 13);
    for (len = 0; len <= 256; len++) {
        fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
        fred_mut_val *val = fred_mut_bytescpy(mdoc, dat, len);
        fred_doc *doc;
        char *out;
        fred_mut_doc_set_root(mdoc, val);
        yy_assert(fred_mut_is_bytes(val));
        yy_assert(!memcmp(fred_mut_get_bytes(val), dat, len));
        out = fred_mut_write(mdoc, 0, NULL);
        yy_assert(out && strlen(out) == 3 + (len + 2) / 3 * 4);
        doc = read_ok(out);
        yy_assert(fred_get_len(fred_doc_get_root(doc)) == len);
        yy_assert(!memcmp(fred_get_bytes(fred_doc_get_root(doc)), dat, len));
        fred_doc_free(doc);

        /* a character that is not base64, in every place */
        for (i = 2; i < 2 + (len + 2) / 3 * 4; i++) {
            fred_read_err err;
            strcpy(str, out);
            str[i] = '.';
            doc = rt_read_exact(str, strlen(str), 0, &err);
            yy_assertf(!doc && err.code == FRED_READ_ERROR_INVALID_STRING,
                       "%s\n", str);
        }
        free(out);
        fred_mut_doc_free(mdoc);
    }
    yy_assert(!fred_is_bytes(NULL) && !fred_get_bytes(NULL));
}



/*==============================================================================
 * Integers beyond 64 bits
 *============================================================================*/

static void test_bigint(void) {
    static const struct { const char *str, *text; double num; } cases[] = {
        { "18446744073709551616", NULL, 18446744073709551616.0 },
        { "-9223372036854775809", NULL, -9223372036854775808.0 },
        { "18_446_744_073_709_551_616", "18446744073709551616",
          18446744073709551616.0 },
        { "0x1_0000_0000_0000_0000", "0x10000000000000000",
          18446744073709551616.0 },
        /* a tie, and one bit more */
        { "0x1000000000000080000", NULL, 4722366482869645213696.0 },
        { "0x1000000000000080001", NULL, 4722366482869646262272.0 },
        { "0o2000000000000000000000", NULL, 18446744073709551616.0 },
        { "0b1" "00000000000000000000000000000000"
          "00000000000000000000000000000000", NULL, 18446744073709551616.0 }
    };
    static const char *invalid[] = {
        "", "-", "1.5", "1e5", "01", "0x", "0xG", "0b2", "0o8", "1_0", " 1",
        "1 ", "+1", "-0x1", "18446744073709551616a", "inf", "a"
    };
    fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
    fred_mut_val *mval;
    size_t i;

    for (i = 0; i < yy_nelems(cases); i++) {
        const char *text = cases[i].text ? cases[i].text : cases[i].str;
        fred_doc *doc = read_ok(cases[i].str);
        fred_val *val = fred_doc_get_root(doc);
        char buf[40];
        yy_assert(fred_is_bigint(val) && fred_is_num(val));
        yy_assert(!fred_write_number(val, buf)); /* no maximum length */
        yy_assert(!fred_is_int(val) && !fred_is_real(val));
        yy_assert(!strcmp(fred_get_bigint(val), text));
        yy_assert(fred_get_len(val) == strlen(text));
        yy_assertf(fred_get_num(val) == cases[i].num, "%s\n%.17g\n", text,
                   fred_get_num(val));
        mval = fred_mut_bigint(mdoc, text, strlen(text));
        yy_assert(fred_mut_is_bigint(mval));
        yy_assert(!strcmp(fred_mut_get_bigint(mval), text));
        fred_doc_free(doc);
    }

    /* integers that fit */
    mval = fred_mut_bigint(mdoc, "18446744073709551615", 20);
    yy_assert(fred_mut_is_uint(mval) && !fred_mut_is_bigint(mval));
    yy_assert(fred_mut_get_uint(mval) == UINT64_MAX);
    mval = fred_mut_bigint(mdoc, "-9223372036854775808", 20);
    yy_assert(fred_mut_is_sint(mval));
    yy_assert(fred_mut_get_sint(mval) == INT64_MIN);
    mval = fred_mut_bigint(mdoc, "0xff", 4);
    yy_assert(fred_mut_get_uint(mval) == 255);

    for (i = 0; i < yy_nelems(invalid); i++) {
        yy_assertf(!fred_mut_bigint(mdoc, invalid[i], strlen(invalid[i])),
                   "%s\n", invalid[i]);
    }
    yy_assert(!fred_mut_bigint(mdoc, NULL, 0) && !fred_mut_bigint(NULL, "1", 1));
    yy_assert(!fred_is_bigint(NULL) && !fred_get_bigint(NULL));
    fred_mut_doc_free(mdoc);

    /* a long one, over the range of a double */
    {
        size_t len = 100000;
        char *str = (char *)malloc(len + 1);
        fred_doc *doc;
        memset(str, '7', len);
        str[len] = '\0';
        doc = read_ok(str);
        yy_assert(fred_get_len(fred_doc_get_root(doc)) == len);
        yy_assert(fred_get_num(fred_doc_get_root(doc)) > 1.7976931348623157e308);
        fred_doc_free(doc);
        free(str);
    }
}



/*==============================================================================
 * Tags
 *============================================================================*/

static void test_tag(void) {
    fred_doc *doc = read_ok("[a 1 .b c(x=1 y=2){z:3} .d(w=.e) f g [] h null]");
    fred_val *root = fred_doc_get_root(doc), *val, *meta;

    yy_assert(fred_arr_size(root) == 6);
    val = fred_arr_get(root, 0);
    yy_assert(fred_is_tag(val) && !fred_is_ctn(val) && !fred_is_str(val));
    yy_assert(fred_tag_equals_name(val, "a") && !fred_tag_equals_name(val, "b"));
    yy_assert(!fred_tag_get_meta(val));
    yy_assert(fred_get_int(fred_tag_get_val(val)) == 1);
    val = fred_arr_get(root, 1);
    yy_assert(fred_tag_equals_name(val, "b") && !fred_tag_get_meta(val));
    yy_assert(fred_is_null(fred_tag_get_val(val)));
    val = fred_arr_get(root, 2);
    meta = fred_tag_get_meta(val);
    yy_assert(fred_is_obj(meta) && fred_obj_size(meta) == 2);
    yy_assert(fred_get_int(fred_obj_get(meta, "y")) == 2);
    yy_assert(fred_get_int(fred_obj_get(fred_tag_get_val(val), "z")) == 3);
    val = fred_arr_get(root, 3);
    yy_assert(fred_is_null(fred_tag_get_val(val)));
    meta = fred_tag_get_meta(val);
    yy_assert(fred_tag_equals_name(fred_obj_get(meta, "w"), "e"));
    val = fred_arr_get(root, 4);
    yy_assert(fred_tag_equals_name(val, "f"));
    val = fred_tag_get_val(val);
    yy_assert(fred_tag_equals_name(val, "g"));
    yy_assert(fred_is_arr(fred_tag_get_val(val)));
    /* `.h` and `h null` are the same value */
    val = fred_arr_get_last(root);
    yy_assert(fred_tag_equals_name(val, "h"));
    yy_assert(fred_is_null(fred_tag_get_val(val)));
    fred_doc_free(doc);

    yy_assert(!fred_is_tag(NULL) && !fred_tag_get_name(NULL));
    yy_assert(!fred_tag_get_meta(NULL) && !fred_tag_get_val(NULL));
    yy_assert(!fred_tag_equals_name(NULL, "a"));

    read_fail("a", FRED_READ_ERROR_UNEXPECTED_END, 1);
    read_fail("[null 1 a]", FRED_READ_ERROR_INVALID_TAG, 9);
    read_fail(".true", FRED_READ_ERROR_INVALID_TAG, 1);
    read_fail("a(b:1) 1", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 3);
}

/** Build a document with every kind of value, then compare with its text. */
static void test_tag_build(void) {
    static const uint8_t dat[] = { 1, 2, 3 };
    const char *text = "{\"t\":x(\"k\"=1,\"a b\"=2)[1],\"n\":.y,"
                       "\"m\":.y(\"q\"=true),"
                       "\"d\":2026-12-17,\"b\":#\"AQID\","
                       "\"i\":18446744073709551616,\"o\":z w \"s\"}";
    fred_mut_doc *doc = fred_mut_doc_new(NULL);
    fred_mut_val *root = fred_mut_obj(doc), *val, *meta, *arr;
    fred_temporal tmp;
    fred_doc *imut;
    char name[] = "z", *out;

    fred_mut_doc_set_root(doc, root);
    arr = fred_mut_arr(doc);
    yy_assert(fred_mut_arr_add_int(doc, arr, 1));
    val = fred_mut_tag(doc, "x", arr);
    meta = fred_mut_obj(doc);
    yy_assert(fred_mut_tag_set_meta(val, meta));
    yy_assert(fred_mut_tag_get_meta(val) == meta);
    yy_assert(fred_mut_obj_add_int(doc, meta, "k", 1));
    yy_assert(fred_mut_obj_add_int(doc, meta, "a b", 2));
    yy_assert(fred_mut_obj_add_val(doc, root, "t", val));
    yy_assert(fred_mut_tag_get_val(val) == arr);
    yy_assert(fred_mut_tag_equals_name(val, "x"));

    val = fred_mut_tag(doc, "y", NULL);
    yy_assert(fred_mut_is_null(fred_mut_tag_get_val(val)));
    yy_assert(fred_mut_obj_add_val(doc, root, "n", val));

    val = fred_mut_tag(doc, "y", NULL);
    meta = fred_mut_obj(doc);
    yy_assert(fred_mut_obj_add_bool(doc, meta, "q", true));
    yy_assert(fred_mut_tag_set_meta(val, meta));
    yy_assert(fred_mut_obj_add_val(doc, root, "m", val));

    yy_assert(fred_temporal_parse("2026-12-17", 10, &tmp));
    val = fred_mut_temporal(doc, &tmp);
    yy_assert(fred_mut_is_date(val) && fred_mut_get_temporal(val, &tmp));
    yy_assert(fred_mut_obj_add_val(doc, root, "d", val));
    yy_assert(fred_mut_obj_add_val(doc, root, "b", fred_mut_bytes(doc, dat, 3)));
    yy_assert(fred_mut_obj_add_val(doc, root, "i",
              fred_mut_bigint(doc, "18446744073709551616", 20)));

    val = fred_mut_tagncpy(doc, name, 1, fred_mut_int(doc, 0));
    name[0] = '?'; /* it was copied */
    yy_assert(fred_mut_tag_set_val(val,
              fred_mut_tag(doc, "w", fred_mut_str(doc, "s"))));
    yy_assert(fred_mut_obj_add_val(doc, root, "o", val));

    out = fred_mut_write(doc, 0, NULL);
    yy_assertf(out && !strcmp(out, text), "%s\n", out);
    imut = fred_mut_doc_imut_copy(doc, NULL);
    free(out);
    out = fred_write(imut, 0, NULL);
    yy_assertf(out && !strcmp(out, text), "%s\n", out);
    rt_check(imut, out, strlen(out));
    free(out);
    {
        fred_doc *read = read_ok(text);
        yy_assert(fred_equals(fred_doc_get_root(read), fred_doc_get_root(imut)));
        fred_doc_free(read);
    }
    fred_doc_free(imut);

    /* set the value and the metadata of a tag that has both */
    val = fred_mut_obj_get(root, "t");
    yy_assert(fred_mut_tag_set_val(val, fred_mut_int(doc, 5)));
    yy_assert(fred_mut_obj_size(fred_mut_tag_get_meta(val)) == 2);
    yy_assert(fred_mut_get_int(fred_mut_tag_get_val(val)) == 5);
    yy_assert(fred_mut_tag_set_meta(val, NULL));
    yy_assert(!fred_mut_tag_get_meta(val));
    out = fred_mut_val_write(val, 0, NULL);
    yy_assertf(out && !strcmp(out, "x 5"), "%s\n", out);
    free(out);
    /* empty metadata is not written */
    yy_assert(fred_mut_tag_set_meta(val, fred_mut_obj(doc)));
    out = fred_mut_val_write(val, 0, NULL);
    yy_assertf(out && !strcmp(out, "x 5"), "%s\n", out);
    free(out);
    /* equal to a tag without metadata */
    yy_assert(fred_mut_equals(val, fred_mut_tag(doc, "x", fred_mut_int(doc, 5))));
    yy_assert(!fred_mut_equals(val, fred_mut_tag(doc, "y", fred_mut_int(doc, 5))));
    yy_assert(!fred_mut_equals(val, fred_mut_tag(doc, "x", fred_mut_int(doc, 6))));

    /* invalid calls */
    yy_assert(!fred_mut_tag(NULL, "a", NULL) && !fred_mut_tag(doc, NULL, NULL));
    yy_assert(!fred_mut_tag_set_meta(val, fred_mut_arr(doc)));
    yy_assert(!fred_mut_tag_set_meta(root, NULL));
    yy_assert(!fred_mut_tag_set_val(val, NULL));
    yy_assert(!fred_mut_tag_set_val(root, fred_mut_null(doc)));
    yy_assert(!fred_mut_temporal(doc, NULL));
    yy_assert(!fred_mut_temporal_strn(doc, "2026-02-30", 10));
    yy_assert(!fred_mut_bytes(doc, NULL, 1));
    val = fred_mut_temporal_strn(doc, "12:00:00.123456789123", 21);
    yy_assert(fred_mut_is_time(val) && !fred_mut_get_temporal(val, &tmp));
    yy_assert(!strcmp(fred_mut_get_temporal_str(val), "12:00:00.123456789123"));

    /* a name that cannot be read again is an error of the writer */
    {
        static const char *names[] = { "", "true", "a b", "1a", ".a", "a(", "$a",
                                       "\xC2\xA0", "\xFF" };
        size_t i;
        for (i = 0; i < yy_nelems(names); i++) {
            fred_write_err err;
            size_t len;
            fred_mut_val *one = fred_mut_tag(doc, names[i], NULL);
            fred_mut_val *in = fred_mut_arr(doc);
            yy_assert(!fred_mut_val_write_opts(one, 0, NULL, &len, &err));
            yy_assert(err.code == FRED_WRITE_ERROR_INVALID_TAG);
            fred_mut_arr_append(in, one);
            yy_assert(!fred_mut_val_write_opts(in, FRED_WRITE_PRETTY, NULL,
                                               &len, &err));
            yy_assert(err.code == FRED_WRITE_ERROR_INVALID_TAG);
        }
    }
    fred_mut_doc_free(doc);
}



/*==============================================================================
 * Writer
 *============================================================================*/

static void test_write(void) {
    const char *all = "{a:t(m=1 \"n o\"=[2] p={q:3})[4 {r:u 5}] b:.v(w=x 6)"
                      " c:y z{} d:.e}";

    /* plain data is written as JSON */
    check_write("{a:1_0 b:0xff, c:[true `x`] d:{} true:1.50}", 0,
                "{\"a\":10,\"b\":255,\"c\":[true,\"x\"],\"d\":{},\"true\":1.5}");
    check_write("[inf -inf nan 0x1_0000_0000_0000_0000]", 0,
                "[inf,-inf,nan,0x10000000000000000]");
    check_write("[inf -inf nan]", FRED_WRITE_INF_AND_NAN_AS_NULL,
                "[null,null,null]");
    check_write("inf", 0, "inf");

    check_write(all, 0,
                "{\"a\":t(\"m\"=1,\"n o\"=[2],\"p\"={\"q\":3})[4,{\"r\":u 5}],"
                "\"b\":.v(\"w\"=x 6),\"c\":y z {},\"d\":.e}");
    check_write(all, FRED_WRITE_BARE_KEYS,
                "{a:t(m=1,\"n o\"=[2],p={q:3})[4,{r:u 5}],"
                "b:.v(w=x 6),c:y z {},d:.e}");
    check_write(all, FRED_WRITE_PRETTY_TWO_SPACES | FRED_WRITE_BARE_KEYS,
                "{\n"
                "  a: t (\n"
                "    m=1,\n"
                "    \"n o\"=[\n"
                "      2\n"
                "    ],\n"
                "    p={\n"
                "      q: 3\n"
                "    }\n"
                "  ) [\n"
                "    4,\n"
                "    {\n"
                "      r: u 5\n"
                "    }\n"
                "  ],\n"
                "  b: .v (\n"
                "    w=x 6\n"
                "  ),\n"
                "  c: y z {},\n"
                "  d: .e\n"
                "}");
    check_write(all, FRED_WRITE_PRETTY | FRED_WRITE_NEWLINE_AT_END,
                "{\n"
                "    \"a\": t (\n"
                "        \"m\"=1,\n"
                "        \"n o\"=[\n"
                "            2\n"
                "        ],\n"
                "        \"p\"={\n"
                "            \"q\": 3\n"
                "        }\n"
                "    ) [\n"
                "        4,\n"
                "        {\n"
                "            \"r\": u 5\n"
                "        }\n"
                "    ],\n"
                "    \"b\": .v (\n"
                "        \"w\"=x 6\n"
                "    ),\n"
                "    \"c\": y z {},\n"
                "    \"d\": .e\n"
                "}\n");

    /* comments in every place, in the parser of each layout */
    check_write("{//\na//\n://\n1//\n,//\nb://\n[//\n1//\n2//\n]//\n"
                "c:t//\n//\n(//\nm//\n=//\n1//\n)//\n3//\n}//", 0,
                "{\"a\":1,\"b\":[1,2],\"c\":t(\"m\"=1)3}");
    check_write("{\n  //\na//\n://\n1//\n,//\nb://\n[\n  //\n1//\n2//\n]"
                "//\nc:2026-12-17//\n}//", 0,
                "{\"a\":1,\"b\":[1,2],\"c\":2026-12-17}");

    /* tags at the root */
    check_write(".a", FRED_WRITE_PRETTY, ".a");
    check_write(".a", FRED_WRITE_NEWLINE_AT_END, ".a\n");
    check_write("a null", 0, ".a");
    check_write(".a (b=1)", 0, ".a(\"b\"=1)");
    check_write("a() 1", 0, "a 1");
}

static void test_bare_keys(void) {
    static const struct { const char *key; bool bare; } cases[] = {
        { "a", true }, { "_", true }, { "@a", true }, { "a-b", true },
        { "true", true }, { "null", true }, { "inf", true }, { "A9", true },
        { "", false }, { "9a", false }, { "a b", false }, { "-a", false },
        { "$a", false }, { ".a", false }, { "a\"", false }, { "a:", false },
        { "a\n", false }, { "a=", false }, { "a/b", false },
        { "\xC3\xA9", true }, { "a\xC2\xA0", false },
        { "a\xEF\xBB\xBF", false }, { "a\xE2\x80\x8B", false }
    };
    size_t i;
    for (i = 0; i < yy_nelems(cases); i++) {
        const char *key = cases[i].key;
        fred_mut_doc *doc = fred_mut_doc_new(NULL);
        fred_mut_val *root = fred_mut_obj(doc);
        fred_doc *read;
        char *out;
        yy_assertf(fred_is_identifier(key, strlen(key)) == cases[i].bare,
                   "%s\n", key);
        fred_mut_obj_add_int(doc, root, key, 1);
        fred_mut_doc_set_root(doc, root);
        out = fred_mut_write(doc, FRED_WRITE_BARE_KEYS, NULL);
        yy_assertf((out[1] != '"') == cases[i].bare, "%s\n", out);
        read = read_ok(out);
        yy_assert(fred_obj_get(fred_doc_get_root(read), key));
        fred_doc_free(read);
        free(out);
        /* an identifier has no escapes */
        out = fred_mut_write(doc, FRED_WRITE_BARE_KEYS |
                             FRED_WRITE_ESCAPE_UNICODE, NULL);
        yy_assertf((out[1] != '"') == (cases[i].bare && key[0] > 0),
                   "%s\n", out);
        free(out);
        fred_mut_doc_free(doc);
    }
}



/*==============================================================================
 * Utils
 *============================================================================*/

#if !FRED_DISABLE_UTILS
static void test_utils(void) {
    fred_doc *doc = read_ok("{a:t{b:1} d:[2026-12-17 .x]}");
    fred_val *root = fred_doc_get_root(doc);
    fred_doc *patch = read_ok("{a:u{c:2} d:#\"AQ==\" e:.y}");
    fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
    fred_mut_val *val;
    char *out;

    /* a pointer finds a tag, and does not go into its value */
    yy_assert(fred_tag_equals_name(fred_ptr_get(root, "/a"), "t"));
    yy_assert(!fred_ptr_get(root, "/a/b"));
    yy_assert(fred_is_date(fred_ptr_get(root, "/d/0")));
    yy_assert(!fred_ptr_get(root, "/d/0/0"));

    /* merge patch replaces a tag as a whole */
    val = fred_merge_patch(mdoc, root, fred_doc_get_root(patch));
    out = fred_mut_val_write(val, 0, NULL);
    yy_assertf(!strcmp(out, "{\"a\":u {\"c\":2},\"d\":#\"AQ==\",\"e\":.y}"),
               "%s\n", out);
    free(out);
    fred_doc_free(patch);

    /* patch adds and tests the new values */
    patch = read_ok("[{op:\"test\" path:\"/a\" value:t{b:1}}"
                    " {op:\"test\" path:\"/d/0\" value:2026-12-17}"
                    " {op:\"add\" path:\"/d/-\" value:inf}"
                    " {op:\"copy\" from:\"/a\" path:\"/f\"}"
                    " {op:\"remove\" path:\"/a\"}]");
    val = fred_patch(mdoc, root, fred_doc_get_root(patch), NULL);
    out = fred_mut_val_write(val, 0, NULL);
    yy_assertf(out && !strcmp(out, "{\"d\":[2026-12-17,.x,inf],\"f\":t {\"b\":1}}"),
               "%s\n", out);
    free(out);
    fred_doc_free(patch);
    fred_mut_doc_free(mdoc);
    fred_doc_free(doc);
}
#endif

yy_test_case(test_fred) {
    test_temporal();
    test_bytes();
    test_bigint();
    test_tag();
    test_tag_build();
    test_write();
    test_bare_keys();
#if !FRED_DISABLE_UTILS
    test_utils();
#endif
}

#else
yy_test_case(test_fred) {}
#endif
