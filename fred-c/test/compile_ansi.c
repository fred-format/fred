/* 
 This file is used to test the compatibility of ANSI C. 
 It should be able to compile successfully in strict ANSI C environments.
*/

#include "fred.c"

int main(void) {
    fred_mut_doc *mdoc = fred_mut_doc_new(NULL);
    fred_mut_val *root = fred_mut_int(mdoc, 0);
    fred_mut_doc_set_root(mdoc, root);
    fred_mut_doc_free(mdoc);
    return 0;
}
