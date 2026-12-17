// This file is used to test the accuracy of the error codes of 
// json_read and json_write.

#include "fred.h"
#include "yy_test_utils.h"



#define is_json_space(x) \
    (((u8)x) == ' ' || ((u8)x) == '\r' || ((u8)x) == '\n' || ((u8)x) == '\t')

#define is_alphabet(x) \
    (('a' <= ((u8)x) && ((u8)x) <= 'z') || ('A' <= ((u8)x) && ((u8)x) <= 'Z'))



static void test_read_err_code(void) {
#if !FRED_DISABLE_READER
    fred_read_err err;
    const char *str;
    fred_alc alc;
    char buf[1024];
    usize len;
    
    
    
    // -------------------------------------------------------------------------
    // Success, no error.
    str = "[]";
    //     ^
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_SUCCESS);
    yy_assert(err.pos == 0);
    
    
    
    // -------------------------------------------------------------------------
    // Invalid parameter, such as NULL input string or 0 input length.
    str = "";
    //     ^ input length is 0
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, 0, 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_PARAMETER);
    yy_assert(err.pos == 0);
    
    str = NULL;
    //    ^ input data is NULL
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, 0, 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_PARAMETER);
    yy_assert(err.pos == 0);
    
#if !FRED_DISABLE_FILE
    str = NULL;
    //    ^ input path is NULL
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_file(str, 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_PARAMETER);
    yy_assert(err.pos == 0);
#endif
    
    
    
    // -------------------------------------------------------------------------
    // Memory allocation failure occurs.
    str = "[]";
    //     ^ memory allocation failed
    fred_alc_pool_init(&alc, NULL, 0);
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, &alc, &err));
    yy_assert(err.code == FRED_READ_ERROR_MEMORY_ALLOCATION);
    yy_assert(err.pos == 0);
    
    
    
    // -------------------------------------------------------------------------
    // Input JSON string is empty.
    str = " ";
    //     ^ input data is empty
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_EMPTY_CONTENT);
    yy_assert(err.pos == 0);
    
    str = "\n\n\r\n";
    //     ^ input data is empty
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_EMPTY_CONTENT);
    yy_assert(err.pos == 0);
    
    
    
    // -------------------------------------------------------------------------
    // Unexpected content after document, such as `[1]abc`.
    str = "[1]abc";
    //        ^ unexpected content after document
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_CONTENT);
    yy_assert(err.pos == strlen(str) - 3);
    
    str = "[1],";
    //        ^ unexpected content after document
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_CONTENT);
    yy_assert(err.pos == strlen(str) - 1);
    
    
    
    // -------------------------------------------------------------------------
    // Unexpected ending, such as `[123`.
    
    // test truncated single value
    const char *truncated_single_values[] = {
        "-",
        "-1.",
        "123.",
        "123e",
        "123e-",
        "123.1e",
        "123.1e-",
        "t",
        "tr",
        "tru",
        "f",
        "fa",
        "fal",
        "fals",
        "n",
        "nu",
        "nul",
    };
    for (usize i = 0; i < yy_nelems(truncated_single_values); i++) {
        // check unexpected end
        str = truncated_single_values[i];
        len = strlen(str);
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)str, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
        yy_assert(err.pos == len);
        
        // add a space after invalid json
        memcpy(buf, str, len);
        memcpy(buf + len, " ", 2);
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len + 1, 0, NULL, &err));
        if (is_alphabet(*buf)) {
            // the name of a tag, before its value
            yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
            yy_assert(err.pos == len + 1);
        } else {
            yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER);
            yy_assert(err.pos == len);
        }
    }
    
    // `-inf` is the only token that begins with `-` and a letter
    const char *truncated_inf_values[] = { "-i", "-in" };
    for (usize i = 0; i < yy_nelems(truncated_inf_values); i++) {
        str = truncated_inf_values[i];
        len = strlen(str);
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)str, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
        yy_assert(err.pos == len);
    }
    const char *invalid_inf_values[] = { "-n", "-nan", "-In", "-infi", "-Inf" };
    for (usize i = 0; i < yy_nelems(invalid_inf_values); i++) {
        str = invalid_inf_values[i];
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER ||
                  err.code == FRED_READ_ERROR_UNEXPECTED_CHARACTER);
    }
    
    // test truncated JSON
    const char *valid_jsons[] = {
        "[0]",
        "[\n  0\n]",
        "[123]",
        "[\n  123\n]",
        "[123e4]",
        "[\n  123e4\n]",
        "[-123.4e-56]",
        "[\n  -123.4e-56\n]",
        "\"Check✅©\\t2020®яблоко////แอปเปิ้ล\\\\\\\\リンゴ|تفاحة|蘋果|사과|\"",
        "\"Check\\u2705\\u00A9\\t2020\\u00AE\\u044F\\u0431\\u043B\\u043E\\u043A\\u043E\\/\\/\\/\\/\\u0E41\\u0E2D\\u0E1B\\u0E40\\u0E1B\\u0E34\\u0E49\\u0E25\\\\\\\\\\u30EA\\u30F3\\u30B4|\\u062A\\u0641\\u0627\\u062D\\u0629|\\u860B\\u679C|\\uC0AC\\uACFC|\\uF8FF\"",
        "[[[{}]]]",
        "[\n  [\n    [\n      {}\n    ]\n  ]\n]",
        "{\"name\":\"Harry\",\"id\":123,\"star\":[1,2,3]}",
        "[x-1 (a=1 b=[2]) {c:3}, .y (d=`e`)]",
        "{a:2026-12-11T10:30:00.5Z}",
        "{a:#\"aGk=\"}",
        "{\n  \"name\": \"Harry\",\n  \"id\": 123,\n  \"star\": [\n    1,\n    2,\n    3\n  ]\n}",
    };
    for (usize i = 0; i < yy_nelems(valid_jsons); i++) {
        str = valid_jsons[i];
        len = strlen(str);
        for (usize l = 1; l <= len; l++) {
            memset(&err, -1, sizeof(err));
            fred_doc_free(fred_read_opts((char *)str, l, 0, NULL, &err));
            if (l == len) {
                yy_assert(err.code == FRED_READ_SUCCESS);
                yy_assert(err.pos == 0);
            } else {
                yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
                yy_assert(err.pos == l);
            }
        }
    }
    
    // test with `JSONTestSuite` files
    char dir[YY_MAX_PATH];
    yy_path_combine(dir, FRED_TEST_SUITE_PATH, "json", "jsontestsuite", "test_parsing", NULL);
    int count;
    char **names = yy_dir_read(dir, &count);
    yy_assertf(names && count, "read dir fail: %s", dir);
    for (int i = 0; i < count; i++) {
        char *name = names[i];
        char path[YY_MAX_PATH];
        yy_path_combine(path, dir, name, NULL);
        if (!yy_str_has_prefix(name, "y_")) continue;
        
        // read files, trim spaces, ignore too large files
        u8 *dat;
        if (!yy_file_read(path, &dat, &len)) continue;
        str = (char *)dat;
        while (len && is_json_space(str[0])) { str++; len--; }
        while (len && is_json_space(str[len - 1])) { len--; }
        if (len > 256) len = 0;
        
        // some numbers are still valid after being truncated
        // but other truncated JSON should report `unexpected end` errors
        for (usize l = 1; l < len; l++) {
            memset(&err, -1, sizeof(err));
            fred_doc_free(fred_read_opts((char *)str, l, 0, NULL, &err));
            if (err.code == FRED_READ_SUCCESS) {
                yy_assert(*str == '-' || ('0' <= *str && *str <= '9'));
            } else {
                yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
                yy_assert(err.pos == l);
            }
        }
        free(dat);
    }
    yy_dir_free(names);
    

    
    
    // -------------------------------------------------------------------------
    // Unexpected character inside the document, such as `[abc]`.
    const struct { const char *str; fred_read_code code; usize pos; } errs[] = {
        { "[abc]", FRED_READ_ERROR_INVALID_TAG, 4 }, // no value
        { "'a'", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 0 },
        { "{1:2}", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 1 },
        { "[,]", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 1 },
        { "[1,,2]", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 3 },
        { "[123]/*", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 5 },
        { "[123/*", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 4 },
        { "{a 1}", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 3 },
        { "x (a:1) 2", FRED_READ_ERROR_UNEXPECTED_CHARACTER, 4 },
        { "[2026-02-30]", FRED_READ_ERROR_INVALID_TEMPORAL, 9 },
        { "[24:00:00]", FRED_READ_ERROR_INVALID_TEMPORAL, 1 },
        { "[#\"a\"]", FRED_READ_ERROR_INVALID_STRING, 4 },
        { "[`a", FRED_READ_ERROR_UNEXPECTED_END, 3 },
        { "[0x]", FRED_READ_ERROR_INVALID_NUMBER, 3 },
        { "[1_]", FRED_READ_ERROR_INVALID_NUMBER, 3 },
        { "[1e999]", FRED_READ_ERROR_INVALID_NUMBER, 1 },
        { "[.true]", FRED_READ_ERROR_INVALID_TAG, 2 },
        { "[true\"a\"]", FRED_READ_ERROR_LITERAL, 5 },
        { "1 * 2", FRED_READ_ERROR_UNEXPECTED_CONTENT, 2 },
    };
    for (usize i = 0; i < yy_nelems(errs); i++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)errs[i].str, strlen(errs[i].str),
                                     0, NULL, &err));
        yy_assertf(err.code == errs[i].code && err.pos == errs[i].pos,
                   "%s: code %d, pos %d", errs[i].str, (int)err.code,
                   (int)err.pos);
    }
    
    
    
    // -------------------------------------------------------------------------
    // Invalid number, such as `123.e12`, `000`.
    str = "123.e12";
    //         ^ no digit after decimal point
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER);
    yy_assert(err.pos == 4);
    
    str = "000";
    //     ^ number with leading zero is not allowed
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER);
    yy_assert(err.pos == 0);
    
    str = "[01";
    //      ^ number with leading zero is not allowed
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER);
    yy_assert(err.pos == 1);
    
    str = "[123.]";
    //          ^ no digit after decimal point
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_NUMBER);
    yy_assert(err.pos == 5);
    
    
    
    // -------------------------------------------------------------------------
    // Invalid string, such as invalid escaped character inside a string.
    
    str = "\"\\uD800\"";
    //              ^ no low surrogate in string
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)str, strlen(str), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
    yy_assert(err.pos == 1);
    
    // invalid 1-byte UTF-8
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0x01;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    buf[1] = 0xA0;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    buf[1] = 0xFF;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    
    // invalid 2-bytes UTF-8
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xC0;
    buf[2] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    
    // invalid 3-bytes UTF-8
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xE0;
    buf[2] = 0x80;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        if (len == 2) {
            yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
            yy_assert(err.pos == 2);
        } else {
            yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
            yy_assert(err.pos == 1);
        }
    }
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xED;
    buf[2] = 0xA0;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        if (len == 2) {
            yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
            yy_assert(err.pos == 2);
        } else {
            yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
            yy_assert(err.pos == 1);
        }
    }
    
    // invalid 4-bytes UTF-8
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xF0;
    buf[2] = 0x80;
    buf[3] = 0x80;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        if (len == 2) {
            yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
            yy_assert(err.pos == len);
        } else {
            yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
            yy_assert(err.pos == 1);
        }
    }
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xF4;
    buf[2] = 0xA0;
    buf[3] = 0x80;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        if (len == 2) {
            yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_END);
            yy_assert(err.pos == len);
        } else {
            yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
            yy_assert(err.pos == 1);
        }
    }
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xF5;
    buf[2] = 0x80;
    buf[3] = 0x80;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xF8;
    buf[2] = 0x80;
    buf[3] = 0x80;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    memcpy(buf, "\"abcdefgh\"", 10);
    buf[1] = 0xF9;
    buf[2] = 0x80;
    buf[3] = 0xC0;
    buf[3] = 0x80;
    for (len = 2; len < 10; len++) {
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts((char *)buf, len, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_INVALID_STRING);
        yy_assert(err.pos == 1);
    }
    
    
    
    // -------------------------------------------------------------------------
    // UTF-8 BOM
    buf[0] = 0xEF;
    buf[1] = 0xBB;
    buf[2] = 0xBF;
    memcpy(buf + 3, "]bcde", 6);
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)buf, strlen(buf), 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_CHARACTER);
    yy_assert(err.pos == 0);
    
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_opts((char *)buf, strlen(buf), FRED_READ_ALLOW_BOM, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_CHARACTER);
    yy_assert(err.pos == 3);
    
    
#if !FRED_DISABLE_FILE
    // -------------------------------------------------------------------------
    // Failed to open a file.
    str = "/fred/no_such_file.test";
    //     ^ file opening failed
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_file(str, 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_FILE_OPEN);
    yy_assert(err.pos == 0);
    
    // Failed to parse a file.
    yy_path_combine(dir, FRED_TEST_SUITE_PATH, "json", "jsontestsuite",
                    "test_parsing", "n_structure_single_star.json", NULL);
    memset(&err, -1, sizeof(err));
    fred_doc_free(fred_read_file(dir, 0, NULL, &err));
    yy_assert(err.code == FRED_READ_ERROR_UNEXPECTED_CHARACTER);
    yy_assert(err.pos == 0);
#endif

#if FRED_READER_DEPTH_LIMIT
    // -------------------------------------------------------------------------
    // Nesting depth exceeded.
    {
        size_t n = (size_t)FRED_READER_DEPTH_LIMIT + 1;
        char *json = (char *)malloc(n * 2 + 2);
        size_t i;
        yy_assert(json);
        for (i = 0; i < n; i++) json[i] = '[';
        json[n] = '1';
        for (i = 0; i < n; i++) json[n + 1 + i] = ']';
        json[n * 2 + 1] = '\0';
        memset(&err, -1, sizeof(err));
        fred_doc_free(fred_read_opts(json, n * 2 + 1, 0, NULL, &err));
        yy_assert(err.code == FRED_READ_ERROR_DEPTH);
        free(json);
    }
#endif
    
#endif
}



static void test_write_err_code(void) {
#if !FRED_DISABLE_WRITER
    fred_mut_doc *doc;
    fred_mut_val *val;
    fred_write_err err;
    char *json;
    fred_alc alc;
    
    
    
    // -------------------------------------------------------------------------
    // Success, no error.
    memset(&err, -1, sizeof(err));
    doc = fred_mut_doc_new(NULL);
    val = fred_mut_int(doc, 123);
    fred_mut_doc_set_root(doc, val);
    json = fred_mut_write_opts(doc, 0, NULL, NULL, &err);
    yy_assert(strcmp(json, "123") == 0);
    fred_mut_doc_free(doc);
    free(json);
    yy_assert(err.code == FRED_WRITE_SUCCESS);
    
    
    
    // -------------------------------------------------------------------------
    // Invalid parameter, such as NULL document.
    memset(&err, -1, sizeof(err));
    json = fred_mut_write_opts(NULL, 0, NULL, NULL, &err);
    yy_assert(json == NULL);
    yy_assert(err.code == FRED_WRITE_ERROR_INVALID_PARAMETER);
    
    
    
    // -------------------------------------------------------------------------
    // Memory allocation failure occurs.
    fred_alc_pool_init(&alc, NULL, 0);
    memset(&err, -1, sizeof(err));
    doc = fred_mut_doc_new(NULL);
    val = fred_mut_int(doc, 123);
    fred_mut_doc_set_root(doc, val);
    json = fred_mut_write_opts(doc, 0, &alc, NULL, &err);
    yy_assert(json == NULL);
    fred_mut_doc_free(doc);
    yy_assert(err.code == FRED_WRITE_ERROR_MEMORY_ALLOCATION);
    
    
    
    // -------------------------------------------------------------------------
    // Invalid value type in JSON document.
    memset(&err, -1, sizeof(err));
    doc = fred_mut_doc_new(NULL);
    val = fred_mut_int(doc, 123);
    unsafe_fred_set_type(val, FRED_TYPE_NONE, FRED_SUBTYPE_NONE);
    fred_mut_doc_set_root(doc, val);
    json = fred_mut_write_opts(doc, 0, NULL, NULL, &err);
    yy_assert(json == NULL);
    fred_mut_doc_free(doc);
    yy_assert(err.code == FRED_WRITE_ERROR_INVALID_VALUE_TYPE);
    
    
    
    // -------------------------------------------------------------------------
    // Invalid unicode in string.
    memset(&err, -1, sizeof(err));
    doc = fred_mut_doc_new(NULL);
    val = fred_mut_strn(doc, "abc\x80", 4);
    fred_mut_doc_set_root(doc, val);
    json = fred_mut_write_opts(doc, 0, NULL, NULL, &err);
    yy_assert(json == NULL);
    fred_mut_doc_free(doc);
    yy_assert(err.code == FRED_WRITE_ERROR_INVALID_STRING);

#if FRED_WRITER_DEPTH_LIMIT
    // -------------------------------------------------------------------------
    // Nesting depth exceeded.
    {
        int i, depth = FRED_WRITER_DEPTH_LIMIT + 1;
        doc = fred_mut_doc_new(NULL);
        val = fred_mut_int(doc, 1);
        for (i = 0; i < depth; i++) {
            fred_mut_val *arr = fred_mut_arr(doc);
            fred_mut_arr_append(arr, val);
            val = arr;
        }
        fred_mut_doc_set_root(doc, val);
        memset(&err, -1, sizeof(err));
        json = fred_mut_write_opts(doc, 0, NULL, NULL, &err);
        yy_assert(json == NULL);
        yy_assert(err.code == FRED_WRITE_ERROR_DEPTH);
        json = fred_mut_write_opts(doc, FRED_WRITE_PRETTY, NULL, NULL, &err);
        yy_assert(json == NULL);
        yy_assert(err.code == FRED_WRITE_ERROR_DEPTH);
        fred_mut_doc_free(doc);
    }
#endif
    
#endif
}



static void test_locate_pos(void) {
    const char *str;
    size_t len, pos, line, col, chr;
    
    // -------------------------------------------------------------------------
    // Invalid input.
    yy_assert(!fred_locate_pos(NULL, 0, 0, NULL, NULL, NULL));
    
    line = col = chr = SIZE_MAX;
    yy_assert(!fred_locate_pos(NULL, 0, 0, &line, &col, &chr));
    yy_assert(line == 0 && col == 0 && chr == 0);
    
    yy_assert(!fred_locate_pos("abc", 3, 4, NULL, NULL, NULL));
    
    line = col = chr = SIZE_MAX;
    yy_assert(!fred_locate_pos("abc", 3, 4, &line, &col, &chr));
    yy_assert(line == 0 && col == 0 && chr == 0);
    
    // -------------------------------------------------------------------------
    // Empty.
    yy_assert(fred_locate_pos("", 0, 0, &line, &col, &chr));
    yy_assert(line == 1 && col == 1 && chr == 0);
    
    // -------------------------------------------------------------------------
    // Empty new line.
    yy_assert(fred_locate_pos("\n", 1, 0, &line, &col, &chr));
    yy_assert(line == 1 && col == 1 && chr == 0);
    yy_assert(fred_locate_pos("\n", 1, 1, &line, &col, &chr));
    yy_assert(line == 2 && col == 1 && chr == 1);
    yy_assert(fred_locate_pos("\n\n", 2, 1, &line, &col, &chr));
    yy_assert(line == 2 && col == 1 && chr == 1);
    yy_assert(fred_locate_pos("\n\n", 2, 2, &line, &col, &chr));
    yy_assert(line == 3 && col == 1 && chr == 2);
    
    // -------------------------------------------------------------------------
    // 1 line.
    str = "abc";
    len = strlen(str);
    for (pos = 0; pos <= len; pos++) {
        yy_assert(fred_locate_pos(str, len, pos, &line, &col, &chr));
        yy_assert(line == 1 && col == pos + 1 && chr == pos);
    }
    
    // -------------------------------------------------------------------------
    // 2 lines.
    str = "abc\ndef";
    len = strlen(str);
    for (pos = 0; pos <= len; pos++) {
        yy_assert(fred_locate_pos(str, len, pos, &line, &col, &chr));
        if (pos <= 3) {
            yy_assert(line == 1 && col == pos + 1 && chr == pos);
        } else {
            yy_assert(line == 2 && col == pos - 4 + 1 && chr == pos);
        }
    }
    
    // -------------------------------------------------------------------------
    // 3 lines.
    str = "abc\ndef\nghijklmn";
    len = strlen(str);
    for (pos = 0; pos <= len; pos++) {
        yy_assert(fred_locate_pos(str, len, pos, &line, &col, &chr));
        if (pos <= 3) {
            yy_assert(line == 1 && col == pos + 1 && chr == pos);
        } else if (pos <= 7) {
            yy_assert(line == 2 && col == pos - 4 + 1 && chr == pos);
        } else {
            yy_assert(line == 3 && col == pos - 8 + 1 && chr == pos);
        }
    }
    
    // -------------------------------------------------------------------------
    // Unicode.
    str = "abcé果😀"; // 1-4 byte UTF-8
    len = strlen(str);
    for (pos = 0; pos <= len; pos++) {
        size_t pos_uni = pos;
        if (4 <= pos && pos <= 5) pos_uni = 4;
        if (6 <= pos && pos <= 8) pos_uni = 5;
        if (9 <= pos && pos <= 12) pos_uni = 6;
        yy_assert(fred_locate_pos(str, len, pos, &line, &col, &chr));
        yy_assert(line == 1 && col == pos_uni + 1 && chr == pos_uni);
    }
    str = "abcdef"; // invalid UTF-8
    len = strlen(str);
    char buf[7] = { 0 };
    memcpy(buf, str, len + 1);
    buf[1] = 0x80;
    buf[2] = 0xF8;
    for (pos = 0; pos <= len; pos++) {
        yy_assert(fred_locate_pos(buf, len, pos, &line, &col, &chr));
        yy_assert(line == 1 && col == pos + 1 && chr == pos);
    }
    // UTF-8 BOM.
    buf[0] = 0xEF;
    buf[1] = 0xBB;
    buf[2] = 0xBF;
    for (pos = 0; pos <= len; pos++) {
        yy_assert(fred_locate_pos(buf, len, pos, &line, &col, &chr));
        if (pos < 3) {
            // Don't allow BOM, pos should always be 0.
            yy_assert(line == 1 && col == (pos ? 2 : 1) && chr == (pos ? 1 : 0));
        } else {
            // Allow BOM, don't count BOM as a character.
            size_t pos_uni = pos - 3;
            yy_assert(line == 1 && col == pos_uni + 1 && chr == pos_uni);
        }
    }
}



yy_test_case(test_err_code) {
    test_read_err_code();
    test_write_err_code();
    test_locate_pos();
}
