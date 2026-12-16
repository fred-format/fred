# fred-format

A fast parser for FRED, a superset of JSON made to be easy to read and write by
hand: comments, unquoted keys, optional commas, dates, bytes, raw strings, tags and
integers of any size.

```text
// Every JSON document is also FRED
{
  title: "Report"
  created: 2026-12-16T10:30:00Z
  size: 0x1000
  icon: #"aGk="
  author: person (id=7) {name: "Ana"}
}
```

It is a fork of [simd-json](https://github.com/simd-lite/simd-json) 0.19, the Rust
port of [simdjson](https://simdjson.org/), and keeps its API: replace `simd_json`
with `fred_format` in a program and it reads FRED. JSON documents cost 4-6% more
cycles than in simd-json.

The language is described in <https://github.com/fred-format/fred>.

## Usage

The parser works in place, so it takes a mutable slice.

### Values

`OwnedValue` and `BorrowedValue` are trees. The types that JSON lacks are variants
of their own (`Date`, `Time`, `DateTime`, `Bytes`, `Tagged`, `BigInt`), described in
the `fred` module.

```rust
use fred_format::{OwnedValue, fred::Date, prelude::*};

let mut doc = b"{day: 2026-12-16, tries: [1 2 3]}".to_vec();
let value = fred_format::to_owned_value(&mut doc).unwrap();
assert_eq!(value["day"], OwnedValue::Date(Date { year: 2026, month: 12, day: 16 }));
assert_eq!(value["tries"][1], 2);
```

### Serde

```rust ignore
#[derive(serde::Deserialize)]
struct Config {
    host: String,
    port: u16,
}

let mut doc = br#"{host: "localhost", port: 8_080}"#.to_vec();
let config: Config = fred_format::from_slice(&mut doc).unwrap();
```

Serde has no type for what FRED adds: dates and times become RFC 3339 text, bytes
become bytes, and tagged values and integers beyond 64 bits are errors.

### Tape

The tape is the parsed document as a flat list of nodes that borrow the input, the
cheapest form to read once.

```rust
use fred_format::prelude::*;

let mut doc = b"{the_answer: 42}".to_vec();
let tape = fred_format::to_tape(&mut doc).unwrap();
let value = tape.as_value();
// Ok(Some(_)): the key is there
assert!(value.try_get("the_answer").unwrap().unwrap() == 42);
// Ok(None): an object without the key
assert!(value.try_get("does_not_exist").unwrap() == None);
// Err(_): not an array
assert!(value.try_get_idx(0).is_err());
```

## Performance

To take advantage of this library your system needs to support SIMD instructions. On `x86`, it will
select the best available supported instruction set (`avx2` or `sse4.2`) when the `runtime-detection` feature
is enabled (default). On `aarch64` this library uses the `NEON` instruction set. On `wasm` this library uses 
the `simd128` instruction set when available. When no supported SIMD instructions are found, this library will use a
fallback implementation, but this is significantly slower.

### Allocator
For best performance, we highly suggest using [snmalloc](https://github.com/microsoft/snmalloc), [mimalloc](https://crates.io/crates/mimalloc) or [jemalloc](https://crates.io/crates/jemalloc)
instead of the system default allocator.

## Safety

`fred-format` uses **a lot** of unsafe code.

There are a few reasons for this:

* SIMD intrinsics are inherently unsafe. These uses of unsafe are inescapable in a library such as this one.
* We work around some performance bottlenecks imposed by safe rust. These are avoidable, but at a performance cost.
  This is a more considered path here.


The parser goes through extra scrutiny for unsafe code. These steps are:

* Unit tests - to test 'the obvious' cases, edge cases, and regression cases
* Structural constructive property based testing - We generate random valid JSON objects to exercise the full
  codebase stochastically. Floats are currently excluded since slightly different parsing algorithms lead to slightly
  different results here. In short "is the parser correct".
* Data-oriented property-based testing of string-like data - to assert that sequences of legal printable characters
  don't panic or crash the parser (they might and often error so - they are not valid JSON!)
* Destructive Property based testing - make sure that no illegal byte sequences crash the parser in any way
* Fuzzing - fuzz based on upstream & jsonorg simd pass/fail cases

This doesn't ensure complete safety nor is at a bulletproof guarantee, but it does go a long way
to assert that the library is of high production quality and fit for purpose for practical industrial applications.

## Features
Various features can be enabled or disabled to tweak various parts of this library. Any features not mentioned here are
for internal configuration and testing.

### `runtime-detection` (default)

This feature allows selecting the optimal algorithm based on available features during runtime. It has no effect on
non-`x86` platforms. When neither `AVX2` nor `SSE4.2` is supported, it will fall back to a native Rust implementation.

Disabling this feature (with `default-features = false`) **and** setting `RUSTFLAGS="-C target-cpu=native` will result
in better performance but the resulting binary will not be portable across `x86` processors.

### `serde_impl` (default)

Enable [Serde](https://serde.rs) support. This consist of implementing `serde::Serializer` and `serde::Deserializer`,
allowing types that implement `serde::Serialize`/`serde::Deserialize` to be constructed/serialized to 
`BorrowedValue`/`OwnedValue`.
In addition, this provides the same convenience functions that [`serde_json`](https://docs.rs/serde_json/latest/serde_json/) provides.

Disabling this feature (with `default-features = false`) will remove `serde` and `serde_json` from the dependencies.

### `swar-number-parsing` (default)
Enables a parsing method that will parse 8 digits at a time for floats. This is a common pattern but comes at a slight
performance hit if most of the float have less than 8 digits.

### `known-key`

The `known-key` feature changes the hash mechanism for the DOM representation of the underlying JSON object from
`ahash` to `fxhash`. The `ahash` hasher is faster at hashing and provides protection against DOS attacks by forcing
multiple keys into a single hashing bucket. The `fxhash` hasher allows for repeatable hashing results,
which in turn allows memoizing hashes for well known keys and saving time on lookups. In workloads that are heavy on
accessing some well-known keys, this can be a performance advantage.

The `known-key` feature is optional and disabled by default and should be explicitly configured.

### `big-int-as-float`

The `big-int-as-float` feature flag treats very large integers that won't fit into u64 as f64 floats. This prevents
parsing errors if the JSON you are parsing contains very large integers. Keep in mind that f64 loses some precision when
representing very large numbers.

Without it, such an integer is a `BigInt` (in `Node`, `OwnedValue` and `BorrowedValue`) that holds the text of the
literal, whatever its size.

### `num-bigint`

Adds `fred::BigInt::to_num`, which gives the integers beyond 64 bits as a `num_bigint::BigInt`, and the conversion in
the other direction. It changes no type, so enabling it breaks no other crate.

### `128bit`

Add support for parsing and serializing 128-bit integers. This feature is disabled by default because such large numbers
are rare in the wild and adding the support incurs a performance penalty.

### `beef`

**Enabling this feature can break dependencies in your dependency tree that are using `fred-format`.**

Replace [`std::borrow::Cow`](https://doc.rust-lang.org/std/borrow/enum.Cow.html) with
[`beef::lean::Cow`][beef] This feature is disabled by default, because
it is a breaking change in the API. 

### `ordered-float`

By default the representation of `Floats` used in `borrowed::Value ` and `owned::Value` is simply a value of `f64`. 
This however has the normally-not-a-big-deal side effect of _not_ having these `Value` types be `std::cmp::Eq`. This does,
however, introduce some incompatibilities when offering `fred-format` as a quasi-drop-in replacement for `serde-json`.

So, this feature changes the internal representation of `Floats` to be an `f64` _wrapped by [an Eq-compatible adapter](https://docs.rs/ordered-float/latest/ordered_float/)_.

This probably carries with it some small performance trade-offs, hence its enablement by feature rather than by default.

### `portable`

**Currently disabled**

An highly experimental implementation of the algorithm using `std::simd` and up to 512 byte wide registers.

## License

Apache-2.0 ([LICENSE-APACHE](LICENSE-APACHE)) or MIT ([LICENSE-MIT](LICENSE-MIT)),
at your option, as simd-json.

simd-json ports a lot of code from [simdjson](https://github.com/lemire/simdjson),
and its Serde integration is based on `serde-json`: their work and copyright should
also be respected. Most of this crate is the work of the
[contributors to simd-json](https://github.com/simd-lite/simd-json/graphs/contributors).

[beef]: https://docs.rs/beef/latest/beef/lean/type.Cow.html
