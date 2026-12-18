/*==============================================================================
 Decodes documents for `differential.py`, which compares them with the
 reference implementation.

 Every input line is a JSON string with a document. Every output line is a JSON
 object with the value in the format of `test-suite/fred/` and the texts that
 the writer gives, or with the error.
 *============================================================================*/

#include "fred.h"
#include "fred_roundtrip.h"

static fred_mut_val *envelope(fred_mut_doc *doc, const char *kind,
                              fred_mut_val *val) {
    fred_mut_val *obj = fred_mut_obj(doc);
    fred_mut_obj_add(obj, fred_mut_str(doc, kind), val);
    return obj;
}

static fred_mut_val *to_json(fred_mut_doc *doc, fred_val *val);

static fred_mut_val *obj_to_json(fred_mut_doc *doc, fred_val *val) {
    fred_mut_val *obj = fred_mut_obj(doc);
    fred_obj_iter iter = fred_obj_iter_with(val);
    fred_val *key;
    while ((key = fred_obj_iter_next(&iter))) {
        /* a repeated name has the first position and the last value */
        const char *str = fred_get_str(key);
        size_t len = fred_get_len(key);
        if (fred_mut_obj_getn(obj, str, len)) continue;
        fred_mut_obj_add(obj, fred_mut_strn(doc, str, len),
                         to_json(doc, fred_obj_getn(val, str, len)));
    }
    return obj;
}

static fred_mut_val *to_json(fred_mut_doc *doc, fred_val *val) {
    const char *str = unsafe_fred_get_str(val);
    size_t len = fred_get_len(val);
    if (fred_is_tag(val)) {
        fred_val *name = fred_tag_get_name(val), *meta = fred_tag_get_meta(val);
        fred_mut_val *obj = envelope(doc, "$tag", fred_val_mut_copy(doc, name));
        if (meta) {
            fred_mut_obj_add(obj, fred_mut_str(doc, "$meta"),
                             obj_to_json(doc, meta));
        }
        fred_mut_obj_add(obj, fred_mut_str(doc, "$value"),
                         to_json(doc, fred_tag_get_val(val)));
        return obj;
    }
    if (fred_is_temporal(val)) {
        fred_mut_val *txt = fred_mut_strn(doc, str, len);
        return envelope(doc, fred_is_date(val) ? "$date" :
                        fred_is_time(val) ? "$time" : "$datetime", txt);
    }
    if (fred_is_bigint(val)) {
        return envelope(doc, "$int", fred_mut_strn(doc, str, len));
    }
    if (fred_is_bytes(val)) {
        char *txt = fred_val_write(val, 0, &len);
        fred_mut_val *ret;
        ret = envelope(doc, "$bytes", fred_mut_strncpy(doc, txt + 2, len - 3));
        free(txt);
        return ret;
    }
    if (fred_is_real(val)) {
        char buf[40];
        fred_write_number(val, buf);
        if (strpbrk(buf, "in")) {
            return envelope(doc, "$float", fred_mut_strcpy(doc, buf));
        }
        return fred_val_mut_copy(doc, val);
    }
    if (fred_is_arr(val)) {
        fred_mut_val *arr = fred_mut_arr(doc);
        fred_arr_iter iter = fred_arr_iter_with(val);
        fred_val *item;
        while ((item = fred_arr_iter_next(&iter))) {
            fred_mut_arr_append(arr, to_json(doc, item));
        }
        return arr;
    }
    if (fred_is_obj(val)) return obj_to_json(doc, val);
    return fred_val_mut_copy(doc, val);
}

static char *read_line(size_t *len) {
    size_t cap = 1 << 16;
    char *buf = (char *)malloc(cap);
    int c;
    *len = 0;
    while ((c = getchar()) != EOF && c != '\n') {
        if (*len == cap) buf = (char *)realloc(buf, cap *= 2);
        buf[(*len)++] = (char)c;
    }
    if (c == EOF && !*len) {
        free(buf);
        return NULL;
    }
    return buf;
}

int main(void) {
    static const fred_write_flag flags[] = {
        FRED_WRITE_NOFLAG, FRED_WRITE_PRETTY | FRED_WRITE_BARE_KEYS,
        FRED_WRITE_BARE_KEYS | FRED_WRITE_ESCAPE_UNICODE
    };
    char *line;
    size_t len;
    while ((line = read_line(&len))) {
        fred_doc *input = fred_read(line, len, 0), *doc;
        fred_mut_doc *out = fred_mut_doc_new(NULL);
        fred_mut_val *root = fred_mut_obj(out);
        fred_read_err err;
        const char *dat = fred_get_str(input->root);
        size_t i, dat_len = fred_get_len(input->root);

        fred_mut_doc_set_root(out, root);
        doc = rt_read(dat, dat_len, &err);
        if (doc) {
            fred_mut_val *texts = fred_mut_arr(out);
            rt_check(doc, dat, dat_len);
            fred_mut_obj_add_val(out, root, "value", to_json(out, doc->root));
            fred_mut_obj_add_val(out, root, "texts", texts);
            for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
                size_t txt_len;
                char *txt = fred_write(doc, flags[i], &txt_len);
                fred_mut_arr_add_strncpy(out, texts, txt, txt_len);
                free(txt);
            }
        } else {
            fred_mut_obj_add_str(out, root, "error", err.msg);
        }
        line = (free(line), fred_mut_write(out, 0, NULL));
        puts(line);
        fflush(stdout);
        free(line);
        fred_doc_free(doc);
        fred_doc_free(input);
        fred_mut_doc_free(out);
    }
    return 0;
}
