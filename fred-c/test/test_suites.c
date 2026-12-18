/*==============================================================================
 The shared suites of `test-suite/`: JSON conformance and the FRED corpus.

 Every input is in a buffer of the exact size, so that ASan sees an over-read,
 and is read again in-situ and cut at every byte.
 *============================================================================*/

#include "fred.h"
#include "yy_test_utils.h"
#include "fred_roundtrip.h"

#if !FRED_DISABLE_READER && !FRED_DISABLE_WRITER

#define SUITE FRED_TEST_SUITE_PATH

/* Cases of the suites that the library cannot represent. There is none. */

/* JSONTestSuite cases that depend on the implementation and are accepted; the
   other `i_` cases must be errors: numbers that overflow a double, UTF-8 and
   UTF-16 errors, lone surrogates and the BOM without its flag. */
static const char *const i_accepted[] = {
    "i_number_double_huge_neg_exp.json",
    "i_number_real_underflow.json",
    "i_number_too_big_neg_int.json",
    "i_number_too_big_pos_int.json",
    "i_number_very_big_negative_int.json",
    "i_structure_500_nested_arrays.json",
    NULL
};

/* Files of `simd-json/fail` that are valid JSON, which simd-json also excludes
   or refuses because of its limits, and the ones that are valid FRED. */
static const char *const fail_accepted[] = {
    "fail01_EXCLUDE.json",          /* a string at the top level */
    "fail18_EXCLUDE.json",          /* 20 nested arrays */
    "fail39_EXCLUDE.json",          /* repeated name */
    "fail40_s64boverflow.json",     /* integers of any size */
    "fail41_toolarge.json",
    "fail69.json",
    "fail03.json",                  /* FRED: identifier as key */
    "fail04.json",                  /* FRED: comma at the end */
    "fail09.json",
    "fail55.json",
    "fail56.json",
    "fail14.json",                  /* FRED: hexadecimal integer */
    NULL
};

/* Files of `simd-json/crash` that are valid. The others are not JSON, or have
   lone surrogates. */
static const char *const crash_accepted[] = {
    "crash000003.json",
    "crash000030.json",
    "crash000035.json",
    "crash000036.json",
    NULL
};

static char *valid_fred = NULL;
static usize case_count = 0;

static bool in_list(const char *name, const char *const *list) {
    for (; *list; list++) if (!strcmp(name, *list)) return true;
    return false;
}

/** Check whether a file is in `valid-fred.txt`. */
static bool is_valid_fred(const char *name) {
    usize len = strlen(name);
    const char *cur = valid_fred;
    while ((cur = strstr(cur, name))) {
        if ((cur == valid_fred || cur[-1] == '\n') &&
            (cur[len] == ' ' || cur[len] == '\n')) return true;
        cur += len;
    }
    return false;
}

/** Digits of an integer in base 10^9, little endian. */
typedef struct big_int { bool neg; usize len; u32 dig[64]; } big_int;

static void big_parse(big_int *big, const char *str, usize len) {
    u64 base = 10;
    usize i, j;
    memset(big, 0, sizeof(*big));
    big->neg = (*str == '-');
    str += big->neg; len -= big->neg;
    if (len > 2 && str[0] == '0') {
        base = str[1] == 'x' ? 16 : str[1] == 'o' ? 8 : 2;
        str += 2; len -= 2;
    }
    for (i = 0; i < len; i++) {
        char c = str[i];
        u64 carry;
        if (c == '_') continue;
        carry = (u64)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
        for (j = 0; j < big->len || carry; j++) {
            yy_assert(j < 64);
            carry += big->dig[j] * base;
            big->dig[j] = (u32)(carry % 1000000000);
            carry /= 1000000000;
        }
        if (j > big->len) big->len = j;
    }
}

static bool is_number_equal(fred_val *lhs, fred_val *rhs) {
    if (fred_is_bigint(lhs) && fred_is_bigint(rhs)) {
        big_int l, r;
        big_parse(&l, fred_get_bigint(lhs), fred_get_len(lhs));
        big_parse(&r, fred_get_bigint(rhs), fred_get_len(rhs));
        return !memcmp(&l, &r, sizeof(l));
    }
    return fred_equals(lhs, rhs);
}

static bool has_text(fred_val *val, const char *str) {
    return str && strlen(str) == fred_get_len(val) &&
        !memcmp(unsafe_fred_get_str(val), str, strlen(str));
}

/** Compare a value with the JSON that describes it, where an object such as
    `{"$tag": ...}` stands for what JSON does not have. */
static bool is_expected(fred_val *val, fred_val *exp) {
    fred_val *env;
    if (fred_is_obj(exp)) {
        if ((env = fred_obj_get(exp, "$tag"))) {
            fred_val *meta = fred_obj_get(exp, "$meta");
            fred_val *got = fred_tag_get_meta(val);
            if (!fred_is_tag(val)) return false;
            if ((meta != NULL) != (got != NULL)) return false;
            if (meta && !is_expected(got, meta)) return false;
            return fred_tag_equals_name(val, fred_get_str(env)) &&
                   is_expected(fred_tag_get_val(val),
                               fred_obj_get(exp, "$value"));
        }
        if ((env = fred_obj_get(exp, "$date"))) {
            return fred_is_date(val) && has_text(val, fred_get_str(env));
        }
        if ((env = fred_obj_get(exp, "$time"))) {
            return fred_is_time(val) && has_text(val, fred_get_str(env));
        }
        if ((env = fred_obj_get(exp, "$datetime"))) {
            return (fred_is_local_datetime(val) ||
                    fred_is_offset_datetime(val)) &&
                   has_text(val, fred_get_str(env));
        }
        if ((env = fred_obj_get(exp, "$float"))) {
            char buf[40];
            if (!fred_is_real(val)) return false;
            yy_assert(fred_write_number(val, buf));
            return !strcmp(buf, fred_get_str(env));
        }
        if ((env = fred_obj_get(exp, "$bytes"))) {
            /* the writer gives the same base64 as the suite */
            char *txt = fred_val_write(val, 0, NULL);
            usize len = fred_get_len(env);
            bool ret = fred_is_bytes(val) && strlen(txt) == len + 3 &&
                !memcmp(txt + 2, fred_get_str(env), len);
            free(txt);
            return ret;
        }
    }
    if (fred_is_obj(exp)) {
        fred_obj_iter iter = fred_obj_iter_with(exp);
        fred_val *key;
        usize num = 0;
        if (!fred_is_obj(val)) return false;
        while ((key = fred_obj_iter_next(&iter))) {
            fred_val *item = fred_obj_getn(val, fred_get_str(key),
                                           fred_get_len(key));
            if (!is_expected(item, fred_obj_iter_get_val(key))) return false;
        }
        /* repeated names are in the object, and the last one is found */
        iter = fred_obj_iter_with(val);
        while ((key = fred_obj_iter_next(&iter))) {
            num += fred_obj_getn(val, fred_get_str(key), fred_get_len(key)) ==
                   fred_obj_iter_get_val(key);
        }
        return num == fred_obj_size(exp);
    }
    if (fred_is_arr(exp)) {
        usize i, max;
        fred_val *item;
        if (!fred_is_arr(val) || fred_arr_size(val) != fred_arr_size(exp)) {
            return false;
        }
        fred_arr_foreach(exp, i, max, item) {
            if (!is_expected(fred_arr_get(val, i), item)) return false;
        }
        return true;
    }
    if (fred_is_num(exp)) return is_number_equal(val, exp);
    return fred_equals(val, exp);
}

static void check_file(const char *path, const char *name, bool valid,
                       const char *exp_path) {
    u8 *dat;
    usize len, i;
    fred_read_err err;
    fred_doc *doc;

    case_count++;
    yy_assertf(yy_file_read(path, &dat, &len), "%s", path);
    doc = rt_read((char *)dat, len, &err);
    yy_assertf((doc != NULL) == valid, "%s: %s", name, doc ? "ok" : err.msg);
    if (valid) {
        yy_assertf(doc->dat_read == len, "%s", name);
        rt_check(doc, (char *)dat, len);
    }
    rt_check_flags(doc, (char *)dat, len);
    if (exp_path) {
        fred_doc *exp = fred_read_file(exp_path, 0, NULL, &err);
        yy_assertf(exp, "%s: %s", exp_path, err.msg);
        yy_assertf(is_expected(doc->root, exp->root), "%s", name);
        fred_doc_free(exp);
    }
    fred_doc_free(doc);

    /* Cut at every byte: any result, without reading past the end. */
    for (i = 0; i < len && i < 2000; i++) {
        fred_doc_free(rt_read((char *)dat, i, &err));
    }
    free(dat);
}

/** Run every file of a folder with the suffix. */
static int check_dir(const char *dir, const char *suffix,
                     int (*is_valid)(const char *), bool expected) {
    int i, count = 0, ran = 0;
    char **names = yy_dir_read(dir, &count);
    yy_assertf(names && count, "%s", dir);
    for (i = 0; i < count; i++) {
        char path[YY_MAX_PATH], exp[YY_MAX_PATH];
        if (!yy_str_has_suffix(names[i], suffix)) continue;
        yy_path_combine(path, dir, names[i], NULL);
        if (expected) {
            yy_path_remove_ext(exp, path);
            yy_path_append_ext(exp, exp, "json");
        }
        check_file(path, names[i], is_valid(names[i]), expected ? exp : NULL);
        ran++;
    }
    yy_dir_free(names);
    printf("%s: %d\n", dir + strlen(SUITE), ran);
    yy_assert(ran);
    return ran;
}

static int always(const char *name) { return 1; }
static int never(const char *name) { return 0; }

static int is_json_test_valid(const char *name) {
    if (name[0] == 'y') return 1;
    if (name[0] == 'n') return is_valid_fred(name);
    return in_list(name, i_accepted);
}

static int is_simd_json_fail_valid(const char *name) {
    return in_list(name, fail_accepted);
}

static int is_simd_json_crash_valid(const char *name) {
    return in_list(name, crash_accepted);
}

yy_test_case(test_suites) {
    usize len;
    u8 *dat;
    yy_assert(yy_file_read(SUITE "/json/valid-fred.txt", &dat, &len));
    valid_fred = (char *)malloc(len + 1);
    memcpy(valid_fred, dat, len);
    valid_fred[len] = '\0';
    free(dat);

    check_dir(SUITE "/fred/valid", ".fred", always, true);
    check_dir(SUITE "/fred/invalid", ".fred", never, false);
    check_dir(SUITE "/json/jsontestsuite/test_parsing", ".json",
              is_json_test_valid, false);
    check_dir(SUITE "/json/simd-json/pass", ".json", always, false);
    check_dir(SUITE "/json/simd-json/fail", ".json",
              is_simd_json_fail_valid, false);
    check_dir(SUITE "/json/simd-json/crash", ".json",
              is_simd_json_crash_valid, false);
    printf("%d cases\n", (int)case_count);
    free(valid_fred);
}

#else
yy_test_case(test_suites) {}
#endif
