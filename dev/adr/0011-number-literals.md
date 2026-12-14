---
type: adr
status: accepted
tags: [language, syntax, numbers]
relatedTo: [0001-design-principles, 0007-dates-and-bytes, 0008-inf-and-nan]
created: 2026-12-12
decided: 2026-12-12
deciders: [fabio, claude]
---

# Digit separators and integer bases

## Context

Configuration holds numbers that JSON makes hard to read or write: large
limits (`10000000`), file permissions (`0o755`), masks and colors
(`0xFF00FF`), bit flags (`0b1010`). TOML, Python, Rust, JavaScript, Java
and C# all accept `_` between digits and `0x`/`0o`/`0b` prefixes.

## Options

- TOML's rules: `_` between digits anywhere in a decimal number, and
  hexadecimal, octal and binary for non-negative integers.
- Only `_`; bases through tags (`@oct "755"`).
- Nothing.

## Decision

TOML's rules:

- `_` may appear between two digits, in the integer part, the fraction
  and the exponent: `1_000_000`, `3.141_592`, `1e1_0`. `1__0`, `_1`,
  `1_`, `1_.5`, `1._5`, `1e_5` and `0_1` are errors (`_1` would be an
  identifier anyway).
- `0x` (hexadecimal, digits in either case), `0o` (octal) and `0b`
  (binary) write non-negative integers: `0xFF`, `0xdead_beef`, `0o755`,
  `0b1111_0000`. The prefix is lowercase. There is no sign (`-0xFF`,
  `+0x1` are errors), no fraction and no exponent. A `_` may separate
  digits but not follow the prefix (`0x_FF` is an error).
- Separators and bases are syntax only: `0xFF`, `255` and `2_5_5` are the
  same number, as `{a: 1}` and `{"a": 1}` are the same object. An
  implementation that wants to round-trip documents may keep the written
  form; the data model does not.
- Bases follow the integer rules for range: an implementation documents
  what it does with values it cannot hold.

## Implementation notes

In simd-json every form fails today at an existing error branch of the
number parser, so plain JSON pays nothing:

- a prefix: after a leading `0` the next byte must be `.`, `e`, a
  structural character or whitespace;
- `_`: the digit loops stop at it, and the check that the number ends at
  a structural character or whitespace fails.

Those branches call a cold function that copies the token to a padded
buffer, removes the separators or converts the base, and returns the
same integer and float nodes as today. The check that ends a number
already dispatches dates and times (ADR 0007), so this adds cases to a
cold path. The `approx-number-parsing` and `128bit` variants need the
same change.

## Acceptance criteria

- `spec/grammar.lark` stays LALR without conflicts.
- `test-suite/fred/*/numbers-*` pass; JSONTestSuite `n_number_hex_*`
  become valid and are listed in `test-suite/json/valid-fred.txt`.
- No regression on the pure-JSON corpus.

## Results

In fred-rs, `parse_number` is an outlined wrapper: the JSON number parser
inlined, then a cold `fred_number` on its error path. `fred_number` tries
`-inf` (ADR 0008), the bases, and the separators, which it removes before
handing the plain number back to `parse_number`, so the node is the one
JSON gives. Integers above `u64::MAX` written in a base are errors.

`perf stat` on the JSON corpus (user-space, median of 5 interleaved
rounds, pinned to one core, machine under load), change against
`3781dc7` (floats):

| file | cycles | instructions |
|---|---|---|
| apache_builds | -0.22% | +0.26% |
| canada | -1.73% | -0.35% |
| citm_catalog | -0.66% | +0.68% |
| event_stacktrace_10kb | -1.31% | +0.07% |
| github_events | -0.95% | +0.38% |
| log | -0.93% | +0.31% |
| twitter | -0.04% | +0.47% |

The placement matters. A `match` around the call in `build_tape` cost
1.2-1.9% instructions and up to 3% branches on every file. Calling the
inlined JSON parser from `fred_number` too made LLVM outline
`f64_from_parts`, +6.8% instructions on canada.

No corpus variant: the corpus has no separators or bases, and they only
run on a cold path.
