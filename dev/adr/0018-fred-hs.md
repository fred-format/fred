---
type: adr
status: accepted
tags: [implementations, haskell]
relatedTo: [0005-tags, 0006-streaming, 0007-dates-and-bytes, 0012-implementations, 0014-big-integers]
created: 2026-12-18
decided: 2026-12-18
deciders: [fabio, claude]
---

# fred-hs: a fork of aeson

## Context

ADR 0012 bases each everyday implementation on the usual JSON library of its
language. In Haskell that is aeson (BSD-3-Clause). It turns the input into a
lazy stream of tokens and the tokens into a `Value`, and from there into other
types. Encoding goes straight to a builder. `Value` is a closed type with no
room for tags, dates and bytes, so an add-on package cannot read FRED.

## Decision

- `fred-hs/` is a **fork of aeson 2.3.3.0**, package `fred-format`, module
  `Data.Fred`, classes `FromFRED` and `ToFRED`. The import, the renaming and
  the FRED work are separate commits. The architecture, the errors with a path
  and the dependencies are those of aeson.
- Left out: the RFC 8785 encoder, the support for GHC older than 9.6, and the
  version of `KeyMap` over a HashMap.
- The decoder accepts exactly FRED. There is one lexer for strict and lazy
  input, specialized for each. `Text` is read through UTF-8, and
  `encodeToLazyText` goes through UTF-8 too.

### Values

- `Value` has four new constructors: `NonFinite`, `Temporal`, `Bytes` and
  `Tag` (name, metadata, value). `Number` keeps its `Scientific`, so JSON has
  the same values as in aeson.
- `Temporal` uses the types of `time`: `Day`, `TimeOfDay`, `LocalTime` and
  `ZonedTime`. More than 12 digits in the fraction of a second, the resolution
  of `Pico`, are an error. `UTCTime` reads the second 60 only at 23:59:60 UTC,
  the one leap second it can hold.
- `ByteString` is written as bytes and read only from bytes. aeson has no
  instance because a JSON string does not say how it encodes bytes. FRED does.
- The **last of two equal keys wins**, as the specification says and an append
  needs. In aeson the first one does.

### Tags

- Every type other than `Value` ignores the tags of a value, so `Some 3` is an
  `Int`. `withTag` gives them to a parser, and `untag` removes them.
- Deriving has a new choice of `sumEncoding`, **`TaggedValue`, which is the
  default**: `Circle {"radius": 1.0}`, `.None`. Tags exist in FRED for sum
  types, and the object of aeson with the keys `tag` and `contents` imitates
  them. Records, lists and numbers still come out as JSON. Programs that need
  JSON use `sumEncoding = defaultTaggedObject`.
- `allNullaryToStringTag` stays on, as in aeson: an enumeration is written as a
  string, and is read from a string or a tag.
- A constructor whose tag is not an identifier is a compile error with Template
  Haskell, and a runtime error with Generic. `constructorTagModifier` fixes it.

### Encoding

- Keys have quotes by default. `encodeWith` with `bareKeys` removes them from
  the encoded text, so no `ToFRED` instance needs to know the option.

## Alternatives considered

- An add-on to aeson with a newtype around `Value`: tags, dates and bytes would
  be objects with special keys, as in the envelope of the test suite, and every
  instance would have to handle them.
- `Number` with a type of its own that includes `inf` and `nan`: one
  constructor less, but every function of aeson over `Scientific` changes.
- `defaultTaggedObject` as the default: plain JSON for every type, but the data
  of a Haskell program would not use the feature made for it.
- An error for a tag on a type that cannot hold it: safer, but `Some 3` would
  not be read as an `Int`.
- A bridge to types with only `FromJSON` and `ToJSON`: a newtype needs no orphan
  instances, but it needs `aeson` as a dependency, so it belongs in a package of
  its own. Its dates, bytes and tags would also be lost on the way. Left out.

## Consequences

- An instance that matches the constructors of `Value` directly does not see
  through a tag. It must use `withObject` and the others, or call `untag`.
- A type with the new encoding must have its own tag: `cm Circle {...}` is not a
  `Circle`, since the first tag is the constructor.
- In a `Maybe`, `.None` and `.Nothing` (also in lower case) are `Nothing`,
  unless the type inside reads them. Any other tag without a value goes to the
  type inside: a misspelled constructor is an error, and so is `.x` for a
  `Maybe Int`, which other implementations read as null.
- `Value` does not distinguish `1.0` from `1`, nor `-0.0` from `0`, as in aeson.
- `1e400` is `Infinity` in a `Double`, as in aeson; `fred_ref.Config` makes it an
  error. In `Value` it is exact. An exponent outside the range of `Int` is an
  error everywhere (one case of the JSON suites, `i_number_huge_exp`).
- A time that has no literal in FRED, such as a year after 9999, is written as
  the string that aeson writes. Those strings are read.
- The shared suites are not in the package for Hackage. Its tests run without
  them and say so; the variable `FRED_TEST_SUITE` makes their absence an error.
- An update of aeson means applying its changes to the fork by hand.

## Results

`cabal run fred-bench` with GHC 9.6.7 and the default optimization, on an AMD
Ryzen 5 3600, with eight documents of the corpus. Each number is the time of
`fred-hs` divided by the time of aeson 2.3.3.0 (best of 60 alternated runs),
as the geometric mean of the documents and as the largest ratio. "Bare keys" is
the same data with its keys unquoted, against aeson with the JSON.

| operation | JSON | largest | bare keys | largest |
|---|---|---|---|---|
| decode to `Value` | 1.02 | 1.07 (mesh) | | |
| the same, lazy input | 0.98 | 1.03 (mesh) | | |
| the same, without white space | 0.94 | 1.06 (citm_catalog) | 1.02 | 1.15 |
| encode from `Value` | 0.98 | 1.01 | 1.66 | 2.36 |
| encode from records | 1.00 | 1.00 | | |

Decoding to records takes 1.02 times as long for canada and 1.12 for twitter.
The second depends on the garbage collector: with an allocation area of 5, 8 or
16 MB (`+RTS -A8m`) it is 1.01 to 1.02, and with 3, 4 (the default) or 6 MB it is
1.12 to 1.39. Those sizes put a collection after 12 MB, where the decoding ends,
and in `fred-hs` the `Value` is still alive at that point. The time outside the
collector differs by 2%.

`bareKeys` makes the encoding slower because it goes over the encoded text
again.

`canada` and `citm_catalog` vary by 0.03 between measurements. The machine was
shared, with a load average of about 1 on 12 threads.

150,000 documents generated by `tests/differential.py` gave the same result in
`fred-hs` and `fred-ref`.
