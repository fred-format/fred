---
type: adr
status: accepted
tags: [implementations, c]
relatedTo: [0005-tags, 0006-streaming, 0007-dates-and-bytes, 0012-implementations, 0014-big-integers]
created: 2026-12-17
decided: 2026-12-17
deciders: [fabio, claude]
---

# fred-c: a fork of yyjson

## Context

ADR 0012 bases each everyday implementation on a common JSON library of its
language. yyjson (MIT) is one header and one source file in C89, and is
among the fastest JSON libraries in C. It reads a document into one array of
16-byte values: 8 bytes of tag (3 bits of type, 2 of subtype, 3 unused, 56 of
length) and 8 of payload (a number, a pointer to the text, or the distance to
the next sibling). Documents to edit have a second form, with linked values.

## Decision

- `fred-c/` is a fork of yyjson 0.13.0. The import, the renaming to `fred_`
  and the FRED work are separate commits, so the last can be read as a diff.
  Both libraries can be linked in one program.
- The API, the two forms of document, the allocators and the errors with a
  position stay. The reader accepts exactly FRED: there are no flags for
  JSON5 or for parts of it.

### Representation

- **The value keeps its 16 bytes.** The type uses one of the three unused bits
  of the tag: bit 5 marks the types that JSON does not have (temporal, bytes,
  tag). JSON values have the same bits as in yyjson, so every test for their
  type costs the same.
- A **tag** is a container with two or three children: the name (a string),
  the metadata (an object, left out when empty) and the value. The functions
  that skip or copy a container work for it. A nullary tag has the value
  `null`: `.a` and `a null` are equal, as the specification defines.
- A **date or time** is its text in the input, validated, with the kind in the
  subtype. `fred_get_temporal()` gives a struct with the fields, or false if
  the fraction has more than 9 significant digits. The fields do not fit in 8
  bytes next to the offset and any number of digits, and the text loses
  nothing. The alternative, an index to a side table, needs a second
  allocation.
- **Bytes** are decoded in place, as strings are.
- An **integer beyond 64 bits** is its text without `_`, the fourth subtype of
  a number (ADR 0014 does the same in Rust). One written in hexadecimal, octal
  or binary keeps its base, since another base needs bigint arithmetic. Two of
  these integers are equal if their texts are.
- In the mutable form, a tag is a ring of children like any container.

### Reader

- JSON stays on the paths of yyjson. What JSON lacks starts where yyjson
  reports an error: a value followed by an unexpected character is read again
  by a slower function, not inlined, that knows the whole syntax.
- Tags, metadata and appends are frames of the same loop, linked through the
  values: nothing recurses. The reader for indented text handles JSON and
  scalars, and passes its state to the other one at the first tag or append.
- **Nesting limit: 1024**, with one level for each array, object, tag and
  metadata block. yyjson has none by default, but its functions that compare
  and copy values recurse, and so do those of fred-c.
- **Appends** reopen the root. After the last one, the repeated keys of the
  object are removed with a merge sort, so a stream of n appends takes
  O(n log n). A replaced member keeps its place.

### Writer

- Keys have quotes by default, also in metadata, so plain data is JSON.
  `FRED_WRITE_BARE_KEYS` writes identifiers without them. With
  `FRED_WRITE_ESCAPE_UNICODE`, a key that is not ASCII keeps its quotes, and a
  tag name is written as it is: identifiers have no escapes.
- Each writer is compiled twice from the same source: for JSON, and with tags
  and bare keys. The first passes its state to the second at the first tag.

### Where fred-c differs from yyjson

- **Repeated keys.** yyjson keeps all members, and its lookup returns the
  first. The specification says that the last wins. fred-c keeps all and its
  lookup returns the last, so every lookup reads the whole object. The
  reader does not look for repeated keys, as that would cost time for every
  document.
- **Escaped lone surrogates, invalid UTF-8 and numbers beyond the range of a
  double** are errors, as in yyjson.
- **The incremental reader is gone.** It relies on finding where a token may
  be cut, and FRED has new tokens that continue past what looks like an end
  (`2026` and `2026-12-17`, `]` and `] * 1`).
- **JSON Pointer** does not go into tags, **Merge Patch** replaces a tag as a
  whole, and **JSON Patch** adds, copies and compares the new values. RFC 6901
  and RFC 7396 say nothing about tags, and a pointer that ignored them would
  not tell `.a` from `a {}`.

## Alternatives considered

- A value of 24 bytes, with room for dates: every JSON document would take
  half more memory.
- Dates as a number of seconds: it loses the number of digits, second 60, and
  the offset or the precision.
- The last member wins, in the reader: needs a hash table for each object.
- cJSON or jansson: more used, but they allocate each value apart and are
  several times slower in the benchmarks of yyjson.
- Binding to `fred-rs`: needs a Rust compiler to build a C program.

## Consequences

- `fred_obj_get()` on an object with n members always takes n comparisons.
  `fred_obj_iter` is faster for several keys in order, as in yyjson.
- An update of yyjson means applying its changes by hand.
- A wrong keyword is the name of a tag: the error of `[nul]` is a tag without
  a value, at the `]`.
- With `FRED_READ_INSITU` and `FRED_READ_STOP_WHEN_DONE`, the byte after a
  document that ends in a date, a tag name or a number kept as text may be
  overwritten by the terminator of the text.

## Results

Measured on 2026-12-17 against yyjson 0.13.0, on the 17 files of the corpus of
`fred-rs`: best of 40 interleaved runs at `-O3` and 30 at `-O2`, on a shared
machine with 12 threads and a load average of 1 to 4. The numbers are the
geometric means of the throughput of fred-c relative to yyjson, with the worst
and the best file of more than 10 KB.

| Compiler    | Read JSON           | Write JSON           | Write, pretty       |
|-------------|---------------------|----------------------|---------------------|
| gcc 16 -O3  | +0.6% (-12, +23)    | -6.9% (-16, +3)      | -0.6% (-5, +11)     |
| gcc 16 -O2  | +4.4% (-3, +25)     | +6.6% (-2, +29)      | +1.1% (-2, +12)     |
| clang 23 -O3| +5.2% (-3, +28)     | -2.2% (-7, +1)       | -0.2% (-6, +4)      |
| clang 23 -O2| +7.1% (-4, +22)     | -3.3% (-11, +1)      | -2.5% (-16, +3)     |

- The reader does nothing for JSON that yyjson does not, so a gain in reading
  is the layout of the code chosen by the compiler, not an improvement. The same
  effect goes the other way in other files.
- Writing minified JSON with gcc at `-O3` misses the target of 5%: the files
  with many short strings lose 9 to 16%. The writer executes about 10% more
  instructions there, mostly moves between registers. The same source at
  `-O2` is faster than yyjson.
- Keys without quotes: reading takes 16% more time than the same data as
  minified JSON, and writing 50% more (3 times the time in the worst file),
  since each key is checked to be an identifier.
- The differential test decoded 120,000 generated documents as `fred-ref` does.
  The fuzzer ran 7.3 million inputs in 20 minutes, under ASan and UBSan, and
  found nothing.
