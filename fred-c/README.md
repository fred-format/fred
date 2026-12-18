# fred-c (FRED for C)

The everyday C implementation of FRED: a fork of
[yyjson](https://github.com/ibireme/yyjson) 0.13.0 that reads and writes
FRED, with the same API under the prefix `fred_`. One header and one source
file, C89, no dependencies except libc.

```c
#include <stdio.h>
#include <string.h>
#include "fred.h"

int main(void) {
    const char *text =
        "{\n"
        "  name: \"api\"\n"
        "  started: 2026-12-11T03:00:00Z     // a date, without quotes\n"
        "  events: [.started, failed (at=\"db\") {code: 0xFF}]\n"
        "}";
    fred_read_err err;
    fred_doc *doc = fred_read_opts((char *)text, strlen(text), 0, NULL, &err);
    fred_val *root, *event;
    fred_temporal date;
    size_t idx, max;
    char *json;

    if (!doc) {
        printf("%s at byte %d\n", err.msg, (int)err.pos);
        return 1;
    }
    root = fred_doc_get_root(doc);

    if (fred_get_temporal(fred_obj_get(root, "started"), &date)) {
        printf("started in %d\n", date.year);
    }
    fred_arr_foreach(fred_obj_get(root, "events"), idx, max, event) {
        fred_val *name = fred_tag_get_name(event);
        fred_val *code = fred_obj_get(fred_tag_get_val(event), "code");
        printf("event %s, code %d\n", fred_get_str(name), fred_get_int(code));
    }

    json = fred_write(doc, 0, NULL);
    printf("%s\n", json);

    free(json);
    fred_doc_free(doc);
    return 0;
}
```

It prints:

```text
started in 2026
event started, code 0
event failed, code 255
{"name":"api","started":2026-12-11T03:00:00Z,"events":[.started,failed("at"="db"){"code":255}]}
```

The documentation of yyjson
([API](https://ibireme.github.io/yyjson/doc/doxygen/html/md_doc__a_p_i.html),
[data structures](https://ibireme.github.io/yyjson/doc/doxygen/html/md_doc__data_structure.html))
applies, apart from the differences below. `fred.h` documents every
function.

## Build

Copy `src/fred.h` and `src/fred.c` into your project, or use CMake:

```cmake
add_subdirectory(fred-c)                        # in your tree, or
find_package(fred 0.1 REQUIRED)                 # after cmake --install
target_link_libraries(app PRIVATE fred::fred)   # `fred` with add_subdirectory
```

A program can link yyjson and fred-c together.

## Types

| FRED | type | read with |
|---|---|---|
| object, array, string, `true`, `null` | as in yyjson | as in yyjson |
| integer | `FRED_TYPE_NUM`, `UINT` or `SINT` | `fred_get_uint()`, `fred_get_sint()` |
| integer beyond 64 bits | `FRED_TYPE_NUM`, `BIGINT` | `fred_get_bigint()`: its text |
| real, `inf`, `-inf`, `nan` | `FRED_TYPE_NUM`, `REAL` | `fred_get_real()` |
| date, time, date-time | `FRED_TYPE_TEMPORAL` | `fred_get_temporal()`: a `fred_temporal` |
| `#"..."` | `FRED_TYPE_BYTES` | `fred_get_bytes()`, `fred_get_len()` |
| `name (meta) value`, `.name` | `FRED_TYPE_TAG` | `fred_tag_get_name()`, `_meta()`, `_val()` |

- `fred_temporal` is a plain struct: year, month, day, hour, minute, second,
  nanosecond, offset in minutes. There are no conversions to `time_t`.
  `fred_get_temporal()` returns false if the second has digits beyond the
  nanosecond; `fred_get_temporal_str()` always has the text of the document.
- `fred_get_num()` returns the nearest `double` of an integer beyond 64
  bits.
- `.None` and `None null` are the same value. `a()` is the same as `a`.
- A stream (`[...] * a * b`, `{...} * k: v`) is read as the array or object
  that it builds. A member that is replaced keeps its place.

Mutable documents have the same functions with `fred_mut_`, and
`fred_mut_tag()`, `fred_mut_tag_set_meta()`, `fred_mut_temporal()`,
`fred_mut_bytes()` and `fred_mut_bigint()` create these values.

## Limits and edge cases

- 1024 levels of nesting. Arrays, objects, tags and metadata count as one
  level each. `FRED_READER_DEPTH_LIMIT` changes it at compile time.
- A number too large for a `double` (`1e400`) is an error. One too small
  becomes 0.
- A fraction of a second can have any number of digits: the document keeps
  the text.
- The members of an object with repeated keys are all kept, as in yyjson,
  but `fred_obj_get()` returns the **last** one. After an append to an
  object, only the last member of each key is kept.
- Invalid UTF-8, escapes of lone surrogates and a byte order mark are
  errors. `FRED_READ_ALLOW_BOM` skips the mark.
- `fred_equals()` compares integers beyond 64 bits and dates by their text
  (except the case of `T` and `Z`): `0x1_0000_0000_0000_0000` is not equal to
  `18446744073709551616`.

## Writing

Keys have quotes, so a value with nothing that JSON lacks is written as
JSON. `FRED_WRITE_BARE_KEYS` writes the keys that are identifiers without
quotes. Dates are written with their text, and an integer beyond 64 bits
read in hexadecimal, octal or binary stays in that base. A tag whose name is
not an identifier is an error.

## Differences from yyjson

- The flags that accept more than JSON are gone: the reader accepts exactly
  FRED. So is the incremental reader, and `YYJSON_READ_BIGNUM_AS_RAW`, which
  big integers replace. `FRED_READ_NUMBER_AS_RAW` is still there.
- `fred_obj_get()` and the JSON Pointer and JSON Patch functions use the last
  member with a key; yyjson uses the first.
- JSON Pointer does not go into a tag, and Merge Patch replaces a tag as a
  whole. `fred_tag_get_val()` gives the value inside.
- The functions that yyjson marks as deprecated are gone.

## Development

```sh
cmake -S . -B build -DFRED_BUILD_TESTS=ON    # -DFRED_SANITIZER=address
cmake --build build && ctest --test-dir build
FRED_CONFORM=$PWD/build/conform uv run --project ../fred-ref --with hypothesis pytest test/differential.py
```

The third command compares `fred-c` with `fred-ref` on generated documents.
The fuzzer needs clang:

```sh
CC=clang cmake -S . -B build/fuzz -DFRED_BUILD_FUZZER=ON
cmake --build build/fuzz
mkdir -p build/fuzz/corpus
build/fuzz/fuzzer -dict=fuzz/fuzzer.dict build/fuzz/corpus ../test-suite/fred/valid ../test-suite/fred/invalid
```

The benchmark compares it with yyjson. Give it the `src/` folder of yyjson
0.13.0, and the corpus of `../fred-rs/fetch-corpus.sh`:

```sh
cmake -S . -B build -DFRED_YYJSON_DIR=path/to/yyjson/src
cmake --build build --target bench
build/bench 60 ../fred-rs/data/*.json
```

## License

MIT, as yyjson. See `LICENSE`.
