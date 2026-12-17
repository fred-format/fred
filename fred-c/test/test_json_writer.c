// This file is used to test the functionality of JSON writer.

#include "fred.h"
#include "yy_test_utils.h"
#include "goo_double_conv.h"


#if !FRED_DISABLE_WRITER

static yy_inline bool f64_isfinite(double x) {
#if GOO_HAS_IEEE_754
    u64 u; memcpy(&u, &x, 8);
    return ((u >> 52) & 0x7FF) != 0x7FF;
#else
    return true;
#endif
}

static bool mut_val_has_inf_nan(fred_mut_val *val) {
    usize idx, max;
    fred_mut_val *k, *v;
    
    if (fred_mut_is_real(val)) {
        f64 num = fred_mut_get_real(val);
        if (!f64_isfinite(num)) return true;
        return false;
    }
    if (fred_mut_is_arr(val)) {
        fred_mut_arr_foreach(val, idx, max, v) {
            if (mut_val_has_inf_nan(v)) return true;
        }
    }else if (fred_mut_is_obj(val)) {
        fred_mut_obj_foreach(val, idx, max, k, v) {
            if (mut_val_has_inf_nan(v)) return true;
        }
    }
    return false;
}

static usize mut_val_get_num(fred_mut_val *val) {
    usize idx, max, num;
    fred_mut_val *k, *v;
    
    if (!val) return 0;
    if (!fred_mut_is_ctn(val)) return 1;
    
    num = 1;
    if (fred_mut_is_arr(val)) {
        fred_mut_arr_foreach(val, idx, max, v) {
            num += mut_val_get_num(v);
        }
    }else if (fred_mut_is_obj(val)) {
        fred_mut_obj_foreach(val, idx, max, k, v) {
            num += 1;
            num += mut_val_get_num(v);
        }
    }
    return num;
}


static void validate_json_write_with_flag(fred_write_flag flg,
                                          fred_mut_doc *doc,
                                          fred_alc *alc, bool is_alc_err,
                                          const char *expect) {
#if !FRED_DISABLE_READER
    usize expect_len = expect ? strlen(expect) : 0;
    
    // ---------------------------
    // write mutable doc to buffer
    usize buf_len, buf_suc;
    usize buf_len_min = expect_len > 64 ? expect_len - 64 : 0;
    usize buf_len_max = buf_len_min + (expect ? 1024 : 64);
    
    for (buf_suc = 0, buf_len = buf_len_min; !is_alc_err && buf_len < buf_len_max; buf_len++) {
        char *buf = malloc(buf_len);
        usize ret_len = fred_mut_write_buf(buf, buf_len, doc, flg, NULL);
        if (!expect) {
            yy_assert(!ret_len);
        } else if (ret_len) {
            yy_assert(ret_len == expect_len && memcmp(buf, expect, ret_len + 1) == 0);
        }
        free(buf);
        buf_suc += (ret_len > 0); // count success
        if (buf_suc > 16) break; // enough
    }
    yy_assert(expect ? buf_suc > 0 : buf_suc == 0);
    
    for (buf_suc = 0, buf_len = buf_len_min; !is_alc_err && buf_len < buf_len_max; buf_len++) {
        char *buf = malloc(buf_len);
        usize ret_len = fred_mut_val_write_buf(buf, buf_len, fred_mut_doc_get_root(doc), flg, NULL);
        if (!expect) {
            yy_assert(!ret_len);
        } else if (ret_len) {
            yy_assert(ret_len == expect_len && memcmp(buf, expect, ret_len + 1) == 0);
        }
        free(buf);
        buf_suc += (ret_len > 0); // count success
        if (buf_suc > 16) break; // enough
    }
    yy_assert(expect ? buf_suc > 0 : buf_suc == 0);
    
    
    // ---------------------------
    // write immutable doc to buffer
    fred_doc *doc_cpy = fred_mut_doc_imut_copy(doc, NULL);
    
    for (buf_suc = 0, buf_len = buf_len_min; !is_alc_err && buf_len < buf_len_max; buf_len++) {
        char *buf = malloc(buf_len);
        usize ret_len = fred_write_buf(buf, buf_len, doc_cpy, flg, NULL);
        if (!expect) {
            yy_assert(!ret_len);
        } else if (ret_len) {
            yy_assert(ret_len == expect_len && memcmp(buf, expect, ret_len + 1) == 0);
        }
        free(buf);
        buf_suc += (ret_len > 0); // count success
        if (buf_suc > 16) break; // enough
    }
    yy_assert(expect ? buf_suc > 0 : buf_suc == 0);
    
    for (buf_suc = 0, buf_len = buf_len_min; !is_alc_err && buf_len < buf_len_max; buf_len++) {
        char *buf = malloc(buf_len);
        usize ret_len = fred_val_write_buf(buf, buf_len, fred_doc_get_root(doc_cpy), flg, NULL);
        if (!expect) {
            yy_assert(!ret_len);
        } else if (ret_len) {
            yy_assert(ret_len == expect_len && memcmp(buf, expect, ret_len + 1) == 0);
        }
        free(buf);
        buf_suc += (ret_len > 0); // count success
        if (buf_suc > 16) break; // enough
    }
    yy_assert(expect ? buf_suc > 0 : buf_suc == 0);
    
    fred_doc_free(doc_cpy);
    
    
    // ---------------------------
    // write mutable doc to string
    usize len;
    char *ret = fred_mut_write_opts(doc, flg, alc, &len, NULL);
    if (!expect) {
        yy_assertf(!ret && len == 0, "write with flag 0x%x\nexpect fail, but return:\n%s\n", flg, ret);
        return;
    }
    yy_assertf(ret && len > 0, "write with flag 0x%x\nexpect:\n%s\noutput:\n%s\n", flg, expect, ret);
    yy_assertf(strlen(ret) == len, "write with flag 0x%x\nexpect:\n%s\noutput:\n%s\n", flg, expect, ret);
    yy_assertf(strlen(expect) == len, "write with flag 0x%x\nexpect:\n%s\noutput:\n%s\n", flg, expect, ret);
    yy_assertf(memcmp(ret, expect, len) == 0, "write with flag 0x%x\nexpect:\n%s\noutput:\n%s\n", flg, expect, ret);
    
    
#if !FRED_DISABLE_FILE
    
    // ---------------------------
    // temp file path
    const char *tmp_file_path = "__fred_test_tmp__.json";
    FILE *tmp_fp;
    u8 *dat, num = '0';
    usize dat_len;
    
    
    // ---------------------------
    // write mutable doc to file
    yy_file_delete(tmp_file_path);
    yy_assert(fred_mut_write_file(tmp_file_path, doc, flg, alc, NULL));
    yy_assert(yy_file_read(tmp_file_path, &dat, &dat_len));
    yy_assert(dat_len == len);
    yy_assert(memcmp(dat, ret, len) == 0);
    free(dat);
    yy_file_delete(tmp_file_path);
    
    
    // ---------------------------
    // write mutable doc to file pointer
    tmp_fp = yy_file_open(tmp_file_path, "wb");
    yy_assert(fred_mut_write_fp(tmp_fp, doc, flg, alc, NULL));
    fclose(tmp_fp);
    yy_assert(yy_file_read(tmp_file_path, &dat, &dat_len));
    yy_assert(dat_len == len);
    yy_assert(memcmp(dat, ret, len) == 0);
    free(dat);
    yy_file_delete(tmp_file_path);
    
    
    // ---------------------------
    // write to read-only fp
    yy_file_write(tmp_file_path, (void *)&num, 1);
    tmp_fp = yy_file_open(tmp_file_path, "rb");
    yy_assert(!fred_mut_write_fp(tmp_fp, doc, flg, alc, NULL));
    fclose(tmp_fp);
    yy_file_delete(tmp_file_path);
    
    yy_assert(!fred_mut_write_fp(NULL, doc, flg, alc, NULL));
    
    
    // ---------------------------
    // read
    fred_read_flag rflg = FRED_READ_NOFLAG;
    if (flg & FRED_WRITE_ALLOW_INF_AND_NAN) rflg |= FRED_READ_ALLOW_INF_AND_NAN;
    fred_doc *idoc = fred_read_opts(ret, len, rflg, NULL, NULL);
    yy_assert(idoc);
    if (mut_val_get_num(doc->root) != idoc->val_read) {
        idoc = fred_read_opts(ret, len, rflg, NULL, NULL);
    }
    yy_assert(mut_val_get_num(doc->root) == idoc->val_read);
    
    
    // ---------------------------
    // write immutable doc to string
    usize len2;
    char *ret2 = fred_write_opts(idoc, flg, NULL, &len2, NULL);
    yy_assert(len == len2 && ret2);
    yy_assert(memcmp(ret, ret2, len) == 0);
    free(ret2);
    
    ret2 = fred_val_write_opts(idoc->root, flg, NULL, &len2, NULL);
    yy_assert(len == len2 && ret2);
    yy_assert(memcmp(ret, ret2, len) == 0);
    free(ret2);
    
    
    // ---------------------------
    // write immutable doc to file
    yy_assert(fred_write_file(tmp_file_path, idoc, flg, alc, NULL));
    u8 *dat2;
    usize dat2_len;
    yy_assert(yy_file_read(tmp_file_path, &dat2, &dat2_len));
    yy_assert(dat2_len == len);
    yy_assert(memcmp(dat2, ret, len) == 0);
    free(dat2);
    yy_file_delete(tmp_file_path);
    
    tmp_fp = yy_file_open(tmp_file_path, "wb");
    yy_assert(fred_write_fp(tmp_fp, idoc, flg, alc, NULL));
    fclose(tmp_fp);
    yy_assert(yy_file_read(tmp_file_path, &dat2, &dat2_len));
    yy_assert(dat2_len == len);
    yy_assert(memcmp(dat2, ret, len) == 0);
    free(dat2);
    yy_file_delete(tmp_file_path);
    
    yy_file_write(tmp_file_path, (void *)&num, 1);
    tmp_fp = yy_file_open(tmp_file_path, "rb");
    yy_assert(!fred_write_fp(tmp_fp, idoc, flg, alc, NULL));
    fclose(tmp_fp);
    yy_file_delete(tmp_file_path);
    
    yy_assert(!fred_write_fp(NULL, idoc, flg, alc, NULL));
    
    
    // ---------------------------
    // write immutable val to file
    yy_assert(fred_val_write_file(tmp_file_path, idoc->root, flg, alc, NULL));
    yy_assert(yy_file_read(tmp_file_path, &dat2, &dat2_len));
    yy_assert(dat2_len == len);
    yy_assert(memcmp(dat2, ret, len) == 0);
    free(dat2);
    yy_file_delete(tmp_file_path);
    
    tmp_fp = yy_file_open(tmp_file_path, "wb");
    yy_assert(fred_val_write_fp(tmp_fp, idoc->root, flg, alc, NULL));
    fclose(tmp_fp);
    yy_assert(yy_file_read(tmp_file_path, &dat2, &dat2_len));
    yy_assert(dat2_len == len);
    yy_assert(memcmp(dat2, ret, len) == 0);
    free(dat2);
    yy_file_delete(tmp_file_path);
    
    yy_file_write(tmp_file_path, (void *)&num, 1);
    tmp_fp = yy_file_open(tmp_file_path, "rb");
    yy_assert(!fred_val_write_fp(tmp_fp, idoc->root, flg, alc, NULL));
    fclose(tmp_fp);
    yy_file_delete(tmp_file_path);
    
    yy_assert(!fred_val_write_fp(NULL, idoc->root, flg, alc, NULL));
    
    
    // ---------------------------
    // copy mutable doc and write again
    fred_mut_doc *mdoc = fred_doc_mut_copy(idoc, NULL);
    yy_assert(mdoc);
    usize len3;
    char *ret3 = fred_mut_write_opts(doc, flg, NULL, &len3, NULL);
    yy_assert(len == len3 && ret3);
    yy_assert(memcmp(ret, ret3, len) == 0);
    free(ret3);
    
    ret3 = fred_mut_val_write_opts(doc->root, flg, NULL, &len3, NULL);
    yy_assert(len == len3 && ret3);
    yy_assert(memcmp(ret, ret3, len) == 0);
    free(ret3);
    
    
    // ---------------------------
    // cleanup
    fred_doc_free(idoc);
    fred_mut_doc_free(mdoc);
    
#endif
    
    if (alc) alc->free(alc->ctx, (void *)ret);
    else free((void *)ret);
#endif
}

// @param min Expected minify string
// @param pre Expected pretty
// @param min_null Expected minify string with flat NAN_INF_AS_NULL
// @param pre_null Expected pretty string with flat NAN_INF_AS_NULL
static void validate_json_write_ex(fred_mut_doc *doc,
                                   fred_alc *alc, bool is_alc_err,
                                   const char *min,
                                   const char *pre,
                                   const char *min_null,
                                   const char *pre_null) {
    fred_write_flag flg;
    bool has_nan_inf = mut_val_has_inf_nan(fred_mut_doc_get_root(doc));
    
    // nan inf should fail without 'INF_AND_NAN' flag
    if (has_nan_inf) {
        flg = FRED_WRITE_NOFLAG;
        validate_json_write_with_flag(flg, doc, alc, is_alc_err, NULL);
        flg = FRED_WRITE_PRETTY;
        validate_json_write_with_flag(flg, doc, alc, is_alc_err, NULL);
    }
    
    // minify
    flg = FRED_WRITE_NOFLAG;
    if (has_nan_inf) flg |= FRED_WRITE_ALLOW_INF_AND_NAN;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, min);
    
    flg = FRED_WRITE_NOFLAG;
    if (has_nan_inf) flg |= FRED_WRITE_INF_AND_NAN_AS_NULL;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, min_null);
    
    flg = FRED_WRITE_NOFLAG;
    if (has_nan_inf) flg |= FRED_WRITE_ALLOW_INF_AND_NAN |
                            FRED_WRITE_INF_AND_NAN_AS_NULL;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, min_null);
    
    // pretty
    flg = FRED_WRITE_PRETTY;
    if (has_nan_inf) flg |= FRED_WRITE_ALLOW_INF_AND_NAN;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, pre);
    
    flg = FRED_WRITE_PRETTY;
    if (has_nan_inf) flg |= FRED_WRITE_INF_AND_NAN_AS_NULL;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, pre_null);
    
    flg = FRED_WRITE_PRETTY;
    if (has_nan_inf) flg |= FRED_WRITE_ALLOW_INF_AND_NAN |
                            FRED_WRITE_INF_AND_NAN_AS_NULL;
    validate_json_write_with_flag(flg, doc, alc, is_alc_err, pre_null);
    
    // use small allocator to test allocation failure
    if (min && pre && alc && strlen(min) > 8) {
        char buf[64];
        fred_alc small_alc;
        fred_alc_pool_init(&small_alc, buf, 8 * sizeof(void *));
        for (int i = 1; i < 64; i++) small_alc.malloc(small_alc.ctx, i);
        validate_json_write_ex(doc, &small_alc, true, NULL, NULL, NULL, NULL);
    }
}

static void validate_json_write(fred_mut_doc *doc,
                                fred_alc *alc,
                                const char *min,
                                const char *pre) {
    validate_json_write_ex(doc, alc, false, min, pre, min, pre);
}

static void test_json_write(fred_alc *alc) {
    
    fred_mut_doc *doc;
    fred_mut_val *root, *val, *val2;
    char *str1, *str2, *cur1, *cur2;
    usize len;
    fred_write_err err;
    
    doc = fred_mut_doc_new(NULL);
    
    
    // invalid params
    yy_assert(!fred_mut_write(NULL, 0, NULL));
    yy_assert(!fred_mut_write(doc, 0, NULL));
    
    len = 1;
    yy_assert(!fred_mut_write(NULL, 0, &len));
    yy_assert(len == 0);
    len = 1;
    yy_assert(!fred_mut_write(doc, 0, &len));
    yy_assert(len == 0);
    
    yy_assert(!fred_mut_write_opts(NULL, 0, NULL, NULL, NULL));
    yy_assert(!fred_mut_write_opts(doc, 0, NULL, NULL, NULL));
    
    len = 1;
    yy_assert(!fred_mut_write_opts(NULL, 0, NULL, &len, NULL));
    yy_assert(len == 0);
    len = 1;
    yy_assert(!fred_mut_write_opts(doc, 0, NULL, &len, NULL));
    yy_assert(len == 0);
    
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_mut_write_opts(NULL, 0, NULL, NULL, &err));
    yy_assert(err.code && err.msg);
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_mut_write_opts(doc, 0, NULL, NULL, &err));
    yy_assert(err.code && err.msg);
    
    len = 1;
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_mut_write_opts(NULL, 0, NULL, &len, &err));
    yy_assert(len == 0);
    yy_assert(err.code && err.msg);
    len = 1;
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_mut_write_opts(doc, 0, NULL, &len, &err));
    yy_assert(len == 0);
    yy_assert(err.code && err.msg);
    
    yy_assert(!fred_write_buf(NULL, 0, NULL, 0, NULL));
    yy_assert(!fred_mut_write_buf(NULL, 0, NULL, 0, NULL));
    yy_assert(!fred_val_write_buf(NULL, 0, NULL, 0, NULL));
    yy_assert(!fred_mut_val_write_buf(NULL, 0, NULL, 0, NULL));
    
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_write_buf(NULL, 0, NULL, 0, &err));
    yy_assert(err.code && err.msg);
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_val_write_buf(NULL, 0, NULL, 0, &err));
    yy_assert(err.code && err.msg);
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_val_write_buf(NULL, 0, NULL, 0, &err));
    yy_assert(err.code && err.msg);
    memset(&err, 0, sizeof(err));
    yy_assert(!fred_mut_val_write_buf(NULL, 0, NULL, 0, &err));
    yy_assert(err.code && err.msg);
    
    
    // invalid
    root = fred_mut_null(doc);
    root->tag = 0;
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, NULL, NULL);
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_null(doc);
    val->tag = 0;
    fred_mut_arr_add_val(root, val);
    validate_json_write(doc, alc, NULL, NULL);
    
    
    // single
#if !FRED_DISABLE_NON_STANDARD
    root = fred_mut_real(doc, NAN);
    fred_mut_doc_set_root(doc, root);
    validate_json_write_ex(doc, alc, false,
                           "NaN", "NaN",
                           "null", "null");
    
    root = fred_mut_real(doc, -INFINITY);
    fred_mut_doc_set_root(doc, root);
    validate_json_write_ex(doc, alc, false,
                           "-Infinity", "-Infinity",
                           "null", "null");
#else
    root = fred_mut_real(doc, NAN);
    fred_mut_doc_set_root(doc, root);
    validate_json_write_ex(doc, alc, false,
                           NULL, NULL,
                           "null", "null");
    
    root = fred_mut_real(doc, -INFINITY);
    fred_mut_doc_set_root(doc, root);
    validate_json_write_ex(doc, alc, false,
                           NULL, NULL,
                           "null", "null");
#endif
    
    root = fred_mut_null(doc);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "null", "null");
    
    root = fred_mut_true(doc);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "true", "true");
    
    root = fred_mut_false(doc);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "false", "false");
    
    root = fred_mut_uint(doc, 123);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "123", "123");
    
    root = fred_mut_sint(doc, -123);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "-123", "-123");
    
    root = fred_mut_real(doc, -1.5);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "-1.5", "-1.5");
    
    root = fred_mut_str(doc, "abc");
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "\"abc\"", "\"abc\"");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "[]", "[]");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    validate_json_write(doc, alc, "{}", "{}");
    
    
    // string without null-terminator
    for (len = 0; len <= 128; len++) {
        char *str = len ? malloc(len) : (char *)1;
        for (usize i = 0; i < len; i++) {
            str[i] = 'a' + (yy_rand_u32() % 26);
        }
        
        char *json = malloc(len + 3);
        json[0] = '"';
        memcpy((void *)(json + 1), (void *)str, len);
        json[len + 1] = '"';
        json[len + 2] = '\0';
        
        root = fred_mut_strn(doc, str, len);
        fred_mut_doc_set_root(doc, root);
        validate_json_write(doc, alc, json, json);
        
        if (len) free((void *)str);
        free((void *)json);
    }
    
    
    // array
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_int(doc, root, 1);
    validate_json_write(doc, alc,
                        "[1]",
                        "[\n"
                        "    1\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_int(doc, root, 1);
    fred_mut_arr_add_int(doc, root, 2);
    validate_json_write(doc, alc,
                        "[1,2]",
                        "[\n"
                        "    1,\n"
                        "    2\n"
                        "]");
    
#if !FRED_DISABLE_NON_STANDARD
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_real(doc, root, NAN);
    validate_json_write_ex(doc, alc, false,
                           "[NaN]",
                           "[\n"
                           "    NaN\n"
                           "]",
                           "[null]",
                           "[\n"
                           "    null\n"
                           "]");
#endif
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_str(doc, root, "abc");
    fred_mut_arr_add_bool(doc, root, true);
    fred_mut_arr_add_null(doc, root);
    validate_json_write(doc, alc,
                        "[\"abc\",true,null]",
                        "[\n"
                        "    \"abc\",\n"
                        "    true,\n"
                        "    null\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr(doc);
    fred_mut_arr_add_val(root, val);
    validate_json_write(doc, alc,
                        "[[]]",
                        "[\n"
                        "    []\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr_add_arr(doc, root);
    fred_mut_arr_add_arr(doc, val);
    validate_json_write(doc, alc,
                        "[[[]]]",
                        "[\n"
                        "    [\n"
                        "        []\n"
                        "    ]\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_obj(doc);
    fred_mut_arr_add_val(root, val);
    validate_json_write(doc, alc,
                        "[{}]",
                        "[\n"
                        "    {}\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_arr(doc, root);
    fred_mut_arr_add_true(doc, root);
    validate_json_write(doc, alc,
                        "[[],true]",
                        "[\n"
                        "    [],\n"
                        "    true\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_arr_add_true(doc, root);
    fred_mut_arr_add_arr(doc, root);
    validate_json_write(doc, alc,
                        "[true,[]]",
                        "[\n"
                        "    true,\n"
                        "    []\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr_add_arr(doc, root);
    fred_mut_arr_add_true(doc, val);
    validate_json_write(doc, alc,
                        "[[true]]",
                        "[\n"
                        "    [\n"
                        "        true\n"
                        "    ]\n"
                        "]");
    
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr_add_arr(doc, root);
    fred_mut_arr_add_true(doc, val);
    val = fred_mut_arr_add_arr(doc, root);
    validate_json_write(doc, alc,
                        "[[true],[]]",
                        "[\n"
                        "    [\n"
                        "        true\n"
                        "    ],\n"
                        "    []\n"
                        "]");
    
    cur1 = str1 = malloc(1024 * 2 + 4);
    cur2 = str2 = malloc(1024 * 7 + 4);
    root = fred_mut_arr(doc);
    fred_mut_doc_set_root(doc, root);
    *cur1++ = '[';
    *cur2++ = '[';
    *cur2++ = '\n';
    for (int i = 0; i < 1024; i++) {
        fred_mut_arr_add_int(doc, root, 1);
        memcpy(cur1, "1,", 2);
        cur1 += 2;
        memcpy(cur2, "    1,\n", 7);
        cur2 += 7;
    }
    cur1 -= 1;
    *cur1++ = ']';
    *cur1 = '\0';
    cur2 -= 2;
    *cur2++ = '\n';
    *cur2++ = ']';
    *cur2 = '\0';
    validate_json_write(doc, alc, str1, str2);
    free(str1);
    free(str2);
    
    
    // object
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    yy_assert(doc->root);
    fred_mut_obj_add_int(doc, root, "abc", 123);
    yy_assert(doc->root);
    validate_json_write(doc, alc,
                        "{\"abc\":123}",
                        "{\n"
                        "    \"abc\": 123\n"
                        "}");
    
#if !FRED_DISABLE_NON_STANDARD
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    yy_assert(doc->root);
    fred_mut_obj_add_real(doc, root, "abc", NAN);
    yy_assert(doc->root);
    validate_json_write_ex(doc, alc, false,
                           "{\"abc\":NaN}",
                           "{\n"
                           "    \"abc\": NaN\n"
                           "}",
                           "{\"abc\":null}",
                           "{\n"
                           "    \"abc\": null\n"
                           "}");
#endif
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    yy_assert(doc->root);
    val = fred_mut_obj(doc);
    fred_mut_obj_add_val(doc, root, "abc", val);
    yy_assert(doc->root);
    validate_json_write(doc, alc,
                        "{\"abc\":{}}",
                        "{\n"
                        "    \"abc\": {}\n"
                        "}");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_obj_add_null(doc, root, "a");
    fred_mut_obj_add_true(doc, root, "b");
    fred_mut_obj_add_int(doc, root, "c", 123);
    fred_mut_obj_add_str(doc, root, "d", "zzz");
    validate_json_write(doc, alc,
                        "{\"a\":null,\"b\":true,\"c\":123,\"d\":\"zzz\"}",
                        "{\n"
                        "    \"a\": null,\n"
                        "    \"b\": true,\n"
                        "    \"c\": 123,\n"
                        "    \"d\": \"zzz\"\n"
                        "}");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    fred_mut_obj_add_null(doc, root, "a");
    fred_mut_obj_add_true(doc, root, "a");
    fred_mut_obj_add_false(doc, root, "a");
    fred_mut_obj_add_int(doc, root, "a", 123);
    fred_mut_obj_add_str(doc, root, "a", "zzz");
    validate_json_write(doc, alc,
                        "{\"a\":null,\"a\":true,\"a\":false,\"a\":123,\"a\":\"zzz\"}",
                        "{\n"
                        "    \"a\": null,\n"
                        "    \"a\": true,\n"
                        "    \"a\": false,\n"
                        "    \"a\": 123,\n"
                        "    \"a\": \"zzz\"\n"
                        "}");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr(doc);
    fred_mut_arr_add_int(doc, val, 123);
    fred_mut_obj_add_val(doc, root, "a", val);
    validate_json_write(doc, alc,
                        "{\"a\":[123]}",
                        "{\n"
                        "    \"a\": [\n"
                        "        123\n"
                        "    ]\n"
                        "}");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_arr(doc);
    fred_mut_arr_add_val(val, fred_mut_raw(doc, "123"));
    fred_mut_obj_add_val(doc, root, "a", val);
    validate_json_write(doc, alc,
                        "{\"a\":[123]}",
                        "{\n"
                        "    \"a\": [\n"
                        "        123\n"
                        "    ]\n"
                        "}");
    
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    val = fred_mut_obj(doc);
    fred_mut_obj_add_val(doc, root, "a", val);
    val2 = fred_mut_obj(doc);
    fred_mut_obj_add_val(doc, val, "b", val2);
    validate_json_write(doc, alc,
                        "{\"a\":{\"b\":{}}}",
                        "{\n"
                        "    \"a\": {\n"
                        "        \"b\": {}\n"
                        "    }\n"
                        "}");
    
    // large object with same key
    cur1 = str1 = malloc(1024 * 6 + 32);
    cur2 = str2 = malloc(1024 * 12 + 32);
    root = fred_mut_obj(doc);
    fred_mut_doc_set_root(doc, root);
    *cur1++ = '{';
    *cur2++ = '{';
    *cur2++ = '\n';
    for (int i = 0; i < 1024; i++) {
        fred_mut_obj_add_int(doc, root, "a", 1);
        memcpy(cur1, "\"a\":1,", 6);
        cur1 += 6;
        memcpy(cur2, "    \"a\": 1,\n", 12);
        cur2 += 12;
    }
    cur1 -= 1;
    *cur1++ = '}';
    *cur1 = '\0';
    cur2 -= 2;
    *cur2++ = '\n';
    *cur2++ = '}';
    *cur2 = '\0';
    validate_json_write(doc, alc, str1, str2);
    free(str1);
    free(str2);
    
    fred_mut_doc_free(doc);
}

yy_test_case(test_json_writer) {
    // test read and roundtrip
    {
        fred_alc alc;
        usize len = 1024 * 1024;
        void *buf = malloc(len);
        fred_alc_pool_init(&alc, buf, len);
        test_json_write(&alc);
        test_json_write(NULL);
        free(buf);
    }
    
    // test invalid parameters
#if !FRED_DISABLE_FILE
    {
        fred_write_file(NULL, NULL, 0, NULL, NULL);
        fred_write_file("", NULL, 0, NULL, NULL);
        fred_write_file("tmp.json", NULL, 0, NULL, NULL);
        fred_mut_write_file(NULL, NULL, 0, NULL, NULL);
        fred_mut_write_file("", NULL, 0, NULL, NULL);
        fred_mut_write_file("tmp.json", NULL, 0, NULL, NULL);
    }
#endif

    // test zero-length output (empty raw root) to file
#if !FRED_DISABLE_FILE
    {
        const char *tmp_file_path = "__fred_test_empty__.json";
        u8 *dat;
        usize dat_len;
        FILE *tmp_fp;
        fred_mut_doc *doc = fred_mut_doc_new(NULL);
        fred_mut_doc_set_root(doc, fred_mut_rawn(doc, "", 0));

        usize len;
        char *ret = fred_mut_write(doc, 0, &len);
        yy_assert(ret && len == 0);
        free(ret);

        yy_file_delete(tmp_file_path);
        yy_assert(fred_mut_write_file(tmp_file_path, doc, 0, NULL, NULL));
        yy_assert(yy_file_read(tmp_file_path, &dat, &dat_len));
        yy_assert(dat_len == 0);
        free(dat);
        yy_file_delete(tmp_file_path);

        tmp_fp = yy_file_open(tmp_file_path, "wb");
        yy_assert(fred_mut_write_fp(tmp_fp, doc, 0, NULL, NULL));
        fclose(tmp_fp);
        yy_file_delete(tmp_file_path);

        fred_mut_doc_free(doc);
    }
#endif

#if !FRED_DISABLE_READER
    // test invalid immutable doc
    {
        fred_doc *doc = fred_read("[1]", 3, 0);
        yy_assert(doc);
        fred_val *arr = fred_doc_get_root(doc);
        yy_assert(arr);
        fred_val *one = fred_arr_get(arr, 0);
        yy_assert(one);
        one->tag = FRED_TYPE_NONE;
        yy_assert(!fred_write(doc, 0, NULL));
        yy_assert(!fred_write(doc, FRED_WRITE_PRETTY, NULL));
        one->tag = FRED_TYPE_NUM | FRED_SUBTYPE_REAL;
        one->uni.f64 = NAN;
        yy_assert(!fred_write(doc, 0, NULL));
        yy_assert(!fred_write(doc, FRED_WRITE_PRETTY, NULL));
        fred_doc_free(doc);
    }
    
    // test fail
#if !FRED_DISABLE_FILE
    {
        char path[4100];
        memset(path, 'a', sizeof(path));
        path[4099] = '\0';
        fred_doc *idoc = fred_read("1", 1, 0);
        yy_assert(!fred_write_file(path, idoc, 0, NULL, NULL));
        fred_doc_free(idoc);
        
        fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
        fred_mut_doc_set_root(mdoc, fred_mut_null(mdoc));
        yy_assert(!fred_mut_write_file(path, mdoc, 0, NULL, NULL));
        fred_mut_doc_free(mdoc);
    }
#endif
    
    // test raw
    {
        const char *str = "[1.2345678901234567890e999]";
        fred_doc *idoc = fred_read(str, strlen(str), FRED_READ_NUMBER_AS_RAW);
        fred_val *root = fred_doc_get_root(idoc);
        fred_val *raw = fred_arr_get_first(root);
        yy_assert(fred_is_raw(raw));
        yy_assert(fred_get_len(raw) == strlen(str) - 2);
        yy_assert(memcmp(fred_get_raw(raw), str + 1, strlen(str) - 2) == 0);
        
        usize ret_len;
        char *ret = fred_write(idoc, 0, &ret_len);
        yy_assert(ret_len == strlen(str) && memcmp(ret, str, ret_len) == 0);
        free(ret);
        ret = fred_write(idoc, FRED_WRITE_PRETTY, &ret_len);
        yy_assert(ret);
        free(ret);
        
        fred_mut_doc *mdoc = fred_doc_mut_copy(idoc, NULL);
        ret = fred_mut_write(mdoc, 0, &ret_len);
        yy_assert(ret_len == strlen(str) && memcmp(ret, str, ret_len) == 0);
        free(ret);
        ret = fred_mut_write(mdoc, FRED_WRITE_PRETTY, &ret_len);
        yy_assert(ret);
        free(ret);
        fred_mut_doc_free(mdoc);
        
        fred_doc_free(idoc);
    }
    
    // test modify input
    {
        char *ret;
        const char *str = "[123]";
        fred_doc *doc = fred_read(str, strlen(str), 0);
        fred_val *root = fred_doc_get_root(doc);
        fred_val *val = fred_arr_get(root, 0);
        
        yy_assert(!fred_set_bool(root, true));
        
        fred_set_raw(val, "aaa", 3);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[aaa]") == 0);
        free(ret);

        yy_assert(!fred_set_raw(val, NULL, 3));
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[aaa]") == 0);
        free(ret);
        
        fred_set_null(val);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[null]") == 0);
        free(ret);
        
        fred_set_bool(val, true);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[true]") == 0);
        free(ret);
        
        fred_set_uint(val, 111);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[111]") == 0);
        free(ret);
        
        fred_set_sint(val, -111);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[-111]") == 0);
        free(ret);
        
        fred_set_int(val, 100);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[100]") == 0);
        free(ret);
        
        fred_set_real(val, 1.5);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[1.5]") == 0);
        free(ret);
        
        fred_set_str(val, "abc");
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[\"abc\"]") == 0);
        free(ret);
        
        fred_set_str(val, "abc\n");
        fred_set_str_noesc(val, true);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[\"abc\n\"]") == 0);
        free(ret);
        fred_set_str_noesc(val, false);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[\"abc\\n\"]") == 0);
        free(ret);
        
        fred_set_strn(val, "abcd", 3);
        ret = fred_write(doc, 0, NULL);
        yy_assert(strcmp(ret, "[\"abc\"]") == 0);
        free(ret);
        
        fred_doc_free(doc);
    }
    
    
    // test 2 space indent
    {
        const char *str =
            "[\n"
            "  123\n"
            "]";
        fred_doc *doc = fred_read(str, strlen(str), 0);
        fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
        
        char *ret = fred_write(doc, FRED_WRITE_PRETTY_TWO_SPACES, NULL);
        yy_assert(strcmp(ret, str) == 0);
        free(ret);
        
        char *mret = fred_mut_write(mdoc, FRED_WRITE_PRETTY_TWO_SPACES, NULL);
        yy_assert(strcmp(mret, str) == 0);
        free(mret);
        
        fred_doc_free(doc);
        fred_mut_doc_free(mdoc);
    }
    
    
    // test newline at end
    {
        size_t len;
        const char *str;
        fred_doc *doc;
        fred_mut_doc *mdoc;
        char *ret;
        
        // single value
        str = "123";
        doc = fred_read(str, strlen(str), 0);
        ret = fred_write(doc, FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        mdoc = fred_doc_mut_copy(doc, NULL);
        ret = fred_mut_write(mdoc, FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        fred_doc_free(doc);
        fred_mut_doc_free(mdoc);
        
        // multiple values
        str = "[123]";
        doc = fred_read(str, strlen(str), 0);
        ret = fred_write(doc, FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        mdoc = fred_doc_mut_copy(doc, NULL);
        ret = fred_mut_write(mdoc, FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        fred_doc_free(doc);
        fred_mut_doc_free(mdoc);
        
        // multiple values, pretty
        str = "[\n    123\n]";
        doc = fred_read(str, strlen(str), 0);
        ret = fred_write(doc, FRED_WRITE_PRETTY | FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        mdoc = fred_doc_mut_copy(doc, NULL);
        ret = fred_mut_write(mdoc, FRED_WRITE_PRETTY | FRED_WRITE_NEWLINE_AT_END, &len);
        yy_assert(strlen(ret) == len && len == strlen(str) + 1);
        yy_assert(memcmp(str, ret, strlen(str)) == 0);
        yy_assert(ret[strlen(str)] == '\n');
        free(ret);
        
        fred_doc_free(doc);
        fred_mut_doc_free(mdoc);
    }
#endif
    
    // test build JSON on stack
    {
        const char *expect = "{\"code\":200,\"msg\":\"success\",\"arr\":[true,false,null,1,-1,0.5,inf]}";
        
        fred_mut_val root, code_key, code, msg_key, msg, arr_key, arr;
        fred_mut_val vals[7];
        fred_mut_set_obj(&root);
        fred_mut_set_str(&code_key, "code");
        fred_mut_set_int(&code, 200);
        fred_mut_set_str(&msg_key, "msg");
        fred_mut_set_str(&msg, "success");
        fred_mut_set_str_noesc(&msg, true);
        fred_mut_set_str(&arr_key, "arr");
        fred_mut_set_arr(&arr);
        fred_mut_set_bool(&vals[0], true);
        fred_mut_set_bool(&vals[1], false);
        fred_mut_set_null(&vals[2]);
        fred_mut_set_uint(&vals[3], 1);
        fred_mut_set_sint(&vals[4], -1);
        fred_mut_set_real(&vals[5], 0.5);
        fred_mut_set_raw(&vals[6], "inf", 3);
        
        fred_mut_obj_add(&root, &code_key, &code);
        fred_mut_obj_add(&root, &msg_key, &msg);
        fred_mut_obj_add(&root, &arr_key, &arr);
        for (size_t i = 0; i < yy_nelems(vals); i++) {
            fred_mut_arr_append(&arr, &vals[i]);
        }
        
        char buf[256];
        fred_alc alc;
        fred_alc_pool_init(&alc, buf, sizeof(buf));
        char *json = fred_mut_val_write_opts(&root, 0, &alc, NULL, NULL);
        yy_assert(strcmp(json, expect) == 0);
    }
    
    // test bool conversion
    // some environments don't have a native bool type
    // and the bool type may store values other than 0/1
    {
        fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
        fred_mut_val *mobj = fred_mut_obj(mdoc);
        fred_mut_doc_set_root(mdoc, mobj);
        
        for (u8 i = 0; i < 10; i++) {
            char str[2];
            snprintf(str, sizeof(str), "%d", (int)i);
            fred_mut_val *key = fred_mut_strcpy(mdoc, str);
            fred_mut_val *val = fred_mut_bool(mdoc, (bool)i);
            fred_mut_obj_add(mobj, key, val);
        }
        
        char *json = fred_mut_write(mdoc, FRED_WRITE_PRETTY, NULL);
        yy_assert(json != NULL);
        
#if !FRED_DISABLE_READER
        fred_doc *doc = fred_read(json, strlen(json), 0);
        fred_val *obj = fred_doc_get_root(doc);
        yy_assert(fred_obj_size(obj) == 10);
        for (u8 i = 0; i < 10; i++) {
            char str[2];
            snprintf(str, sizeof(str), "%d", (int)i);
            fred_val *val = fred_obj_get(obj, str);
            yy_assert(fred_is_bool(val));
            yy_assert(fred_get_bool(val) == (i != 0));
        }
        fred_doc_free(doc);
#endif
        
        fred_mut_doc_free(mdoc);
        free(json);
    }
}

#else
yy_test_case(test_json_writer) {}
#endif
