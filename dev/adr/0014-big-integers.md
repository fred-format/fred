---
type: adr
status: accepted
tags: [implementation, numbers, rust]
relatedTo: [0001-design-principles, 0011-number-literals, 0012-implementations]
created: 2026-12-16
decided: 2026-12-16
deciders: [fabio, claude]
---

# Integers beyond 64 bits in fred-rs

## Context

FRED puts no limit on the size of an integer; each implementation documents
what it does with those it cannot hold (ADR 0011). `fred-rs` rejected
integers beyond 64 bits. In the native decoder of `fred-py`, one of them
sent the whole document to pure Python, about 30 times slower.

## Options

- The `128bit` feature of simd-json: every node and value grows, and the
  limit only moves.
- A variant behind a Cargo feature: features are unified in a build, so a
  crate that enables it breaks the exhaustive `match` of the others.
- A variant that is always there and holds a parsed
  `num_bigint::BigInt` when the `num-bigint` feature is on: the feature
  changes a public type, with the same problem. On the tape it cannot work:
  nodes are `Copy`, are written without destructors, and a `BigInt` owns
  memory.
- A variant that is always there and holds the text.

## Decision

- `Node`, `OwnedValue` and `BorrowedValue` have a `BigInt` variant, with no
  feature. It holds `fred::BigInt<S>`, an opaque type over the literal as
  written: a slice of the input on the tape, owned in `OwnedValue`.
- The literal keeps its form (`0x`, `_`), and writing the value writes it
  back. Two `BigInt` are equal when they are the same number.
- The feature `num-bigint` only adds methods: `to_num` and a conversion
  from `num_bigint::BigInt`.
- Integers that fit in 64 bits stay static nodes in every form.
- With `128bit`, `BigInt` starts beyond 128 bits. With `big-int-as-float`
  there are none: decimals become floats and the other bases are errors.
- serde has no type for them, so they are an error there, as tagged values
  are.

## Implementation notes

The number parser writes a `StaticNode`, a type of `value-trait` that
cannot hold the new variant. So it still fails, and the cold function that
already handles its failures (dates and times, ADR 0007) checks whether
the token is an integer literal. Negative numbers, which had no such
handler, now share it.

An integer before a `:` is refused there: the `:` belongs to a time that
did not parse (`[18446744073709551616:5]`), and the machine reads the
literal again from its start when it finds the `:`.

## Results

`perf stat` on the JSON corpus (16 files, best of 7 interleaved rounds)
against `ce1f5aa`, geometric mean of the cycles: -0.3% on the tape (worst
file +1.4%), -0.8% on owned values (worst +0.5%). A separate call for the
negative numbers, instead of the shared handler, cost +1.0% on the tape
and up to +2.4% on one file.

In `fred-py`, a 160 kB document with one big integer takes 1.2 ms instead
of 33 ms, the same as without it. A document of nothing but big integers
takes 2.6 ms (pure Python 17 ms, `json` in C 1.2 ms): each one goes
through a call to `int`.
