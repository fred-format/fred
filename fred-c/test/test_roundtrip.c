// This file is used to test the round-trip JSON reading and writing.

#include "fred.h"
#include "yy_test_utils.h"
#include <locale.h>



void test_roundtrip_locale(void) {
    
    // Check version
    yy_assert(fred_version() == FRED_VERSION_HEX);
    
    uint32_t ver = (FRED_VERSION_MAJOR << 16) +
                   (FRED_VERSION_MINOR << 8) +
                   (FRED_VERSION_PATCH);
    yy_assert(fred_version() == ver);
    
    char buf[16];
    snprintf(buf, sizeof(buf), "%d.%d.%d",
             FRED_VERSION_MAJOR, FRED_VERSION_MINOR, FRED_VERSION_PATCH);
    yy_assert(strcmp(FRED_VERSION_STRING, buf) == 0);
    ver = FRED_VERSION_MAJOR << 16;
    
    // Check JSON file roundtrip
#if !FRED_DISABLE_READER && !FRED_DISABLE_WRITER
    
    char dir[YY_MAX_PATH];
    yy_path_combine(dir, FRED_TEST_DATA_PATH, "data", "json", "test_roundtrip", NULL);
    
    int count;
    char **names = yy_dir_read(dir, &count);
    yy_assertf(names != NULL && count != 0, "read dir fail: %s\n", dir);
    
    for (int i = 0; i < count; i++) {
        char *name = names[i];
        char path[YY_MAX_PATH];
        yy_path_combine(path, dir, name, NULL);
        
        char *in_dat;
        usize in_len;
        bool read_suc = yy_file_read(path, (u8 **)&in_dat, &in_len);
        yy_assertf(read_suc == true, "file read fail: %s\n", path);
        yy_assertf(in_len > 0, "file is empty: %s\n", path);
        
        fred_doc *doc = fred_read((const char *)in_dat, in_len, 0);
        yy_assertf(doc != NULL, "json read fail: %s\n", path);
        
        usize out_len;
        char *out_dat = fred_write(doc, 0, &out_len);
        yy_assertf(out_dat != NULL, "json write fail: %s\n", path);
        
#if !FRED_DISABLE_FAST_FP_CONV
        yy_assertf(in_len == out_len && memcmp(in_dat, out_dat, in_len) == 0,
                   "roundtrip fail: %s\nin:  %.*s\nout: %.*s\n",
                   path, (int)in_len, in_dat, (int)out_len, out_dat);
#endif
        
        usize mout_len;
        fred_mut_doc *mdoc = fred_doc_mut_copy(doc, NULL);
        char *mout_dat = fred_mut_write(mdoc, 0, &mout_len);
        yy_assertf(mout_dat != NULL, "json mut write fail: %s\n", path);
        
#if !FRED_DISABLE_FAST_FP_CONV
        yy_assertf(in_len == mout_len && memcmp(in_dat, mout_dat, in_len) == 0,
                   "roundtrip (mut) fail: %s\nin:  %.*s\nout: %.*s\n",
                   path, (int)in_len, in_dat, (int)mout_len, mout_dat);
#endif
        
        fred_doc_free(doc);
        fred_mut_doc_free(mdoc);
        free(in_dat);
        free(out_dat);
        free(mout_dat);
    }
    
    yy_dir_free(names);
    
#endif
}


yy_test_case(test_roundtrip) {
    // decimal point is '.'
    setlocale(LC_ALL, "C");
    test_roundtrip_locale();
    
    // decimal point is ','
    setlocale(LC_ALL, "fr_FR");
    test_roundtrip_locale();
}
