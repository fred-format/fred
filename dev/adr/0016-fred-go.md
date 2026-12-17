---
type: adr
status: accepted
tags: [implementations, go]
relatedTo: [0005-tags, 0006-streaming, 0007-dates-and-bytes, 0012-implementations, 0014-big-integers]
created: 2026-12-17
decided: 2026-12-17
deciders: [fabio, claude]
---

# fred-go: a fork of encoding/json/v2

## Context

ADR 0012 bases each everyday implementation on the usual JSON library of
its language. In Go that is the standard library. Since Go 1.27 it has
`encoding/json/v2`, which maps values to Go types, over
`encoding/json/jsontext`, which reads and writes tokens. Neither has an
extension point for syntax.

## Decision

- `fred-go/` is a **fork of both packages** of Go 1.27.5, without the
  compatibility layer for v1. It needs Go 1.27 and has no dependencies. The
  package `fred` has the API of v2, and `fredtext` the API of jsontext.
- The methods for custom types have FRED in their names (`MarshalFRED`,
  `UnmarshalFREDFrom`). The methods for **JSON are not called**: what they
  write is right for JSON, such as a date in a string. A field without a
  `fred` tag uses its `json` tag.
- The decoder accepts exactly FRED. Duplicate names and invalid UTF-8 are
  errors unless an option allows them, as in v2.
- **Tags are tokens** before the value: the tag, then the metadata between
  two tokens. `any` and `fred.Tag` receive the whole tag, and any other type
  ignores it. To choose a type by the tag, an `UnmarshalFREDFrom` method or a
  function calls `ReadTag`. There is no registry of types.
- **Dates**: `time.Time` for a date-time with an offset, and the new types
  `LocalDateTime`, `LocalDate` and `LocalTime` for the others. What a type
  cannot hold is an error: the second 60 in a `time.Time`, more than 9 digits
  in the fraction.
- **Numbers into `any`** are `float64` as in v2, except an integer that a
  `float64` cannot hold exactly, which is a `*big.Int` (ADR 0014).
- Keys are written with quotes by default, so plain data is written as JSON.
  `fredtext.BareKeys` writes them without quotes.

## Alternatives considered

- A fork of `github.com/go-json-experiment/json`: works with older versions
  of Go, but the code in the standard library is the stable one.
- A translator from FRED to JSON before `encoding/json/v2`: small, but tags,
  dates and big integers would be lost, and error offsets would be wrong.
- `float64` for every number in `any`: one type less to handle, but it
  changes large integers without a warning.
- Calling `MarshalJSON` when there is no `MarshalFRED`: more types would work
  at once, but their dates and bytes would be strings.
- A map from tag names to Go types, global or in an option: a function with
  `ReadTag` does the same without reflection on interfaces.
- An error for a tag on a type that cannot hold it: safer, but `Some 3`
  would not be read as an `int`.

## Consequences

- An `UnmarshalJSONFrom` method ported to FRED must call `ReadTag`, or it
  fails when the value has a tag. `UnmarshalFRED`, which receives the bytes of
  the value, receives the tag too.
- A `*` may follow the last `]` or `}`, so the decoder reads up to the next
  token before it returns it, and `UnmarshalDecode` waits for more input. The
  option `fredtext.RejectAppends` turns append streams off for a connection
  that stays open.
- A name repeated by an append replaces the earlier member. So the last value
  of a duplicate name allowed by the option also replaces, where v2 merges
  objects.
- As in v2, a number out of the range of `float64` is an error. So is the
  second 60. These are the only cases of the shared suites that `Unmarshal`
  into `any` cannot read; the token decoder reads them.
- An integer of more than 10000 characters is an error in `any` and `big.Int`:
  `math/big` takes quadratic time, and one of 4 MB took 23 seconds. The token
  decoder still gives its text.
- Floats above 2^53 are written with an exponent, and negative zero as `-0.0`.
  Without that, a reader that has integers would take them for one.
- `Value.Format` writes an append stream as one array or object.
- A misspelled literal, such as `nul`, is read as a tag, so its error is about
  a missing value.
- An update of `encoding/json/v2` means applying its changes to the fork by
  hand.

## Results

`BenchmarkCorpus` on Go 1.27.5 and an AMD Ryzen 5 3600, eight documents of
the corpus. Each number is the time of `fred-go` divided by the time of
`encoding/json/v2` or `jsontext` (geometric mean of the documents, best of ten
runs of each), with the largest ratio of one document. "Bare keys" is the same
data with its keys unquoted.

| operation | JSON | largest | bare keys | largest |
|---|---|---|---|---|
| tokens | 1.04 | 1.16 | 1.08 | 1.21 |
| one `ReadValue` | 1.07 | 1.27 | 1.03 | 1.15 |
| `Unmarshal` to `any` | 1.07 | 1.24 | 1.08 | 1.18 |
| `Marshal` from `any` | 1.10 | 1.19 | 1.17 | 1.29 |

With the benchmarks that came from Go, all with JSON, the mean is 1.08 for Go
structs and 1.18 for `Unmarshal` of very small documents, where the largest
ratio is 1.34. The largest of all is 1.52, for `Marshal` of many empty maps.

So JSON is 4 to 10% slower than upstream, more than the few percent that was
the target. The cost is in every token and not in one place: a digit may
start a date, a literal may be the start of a tag, a comma is optional, and
the state machine has tags. The allocations are the same, except for integers
that become a `*big.Int`.

Other processes used the CPUs (load average from 3 to 9 on 12 threads), and
the ratio of one document changed by up to 0.15 between measurements.
