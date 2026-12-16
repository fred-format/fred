---
type: note
created: 2026-12-16
tags: [rust, performance]
---

# Stage 2 optimization sweep in fred-rs

The sweep that ADR 0003 left for after the features. It starts from the
first comparison of the finished parser with upstream (simd-json 0.19.0,
commit `59b5d81`) over the whole JSON corpus: each feature had been
measured against the one before, and small costs added up.

Cycles against upstream, geometric mean of 16 files (minimum of 3 to 5
interleaved runs on one core of a busy machine, so 1 to 2 points of noise):

| mode | before | after |
|---|---|---|
| tape | +8.9% | +4.1% |
| owned | +8.4% | +6.3% |
| borrowed | +7.6% | +5.3% |

In tape mode, `numbers` went from +24.7% to +1.8% and `mesh` from +26.0%
to +3.0%. Documents without numbers did not change. Against main before
the sweep, tape mode takes 4.4% fewer cycles, with quoted or unquoted keys.

## What worked: numbers go straight to the tape

`parse_number` returned the number by value. Stage 2 copied it to the tape
with a 16-byte load of what had just been written in smaller stores, and
the processor stalls there until those stores finish (store forwarding).
Upstream has one such copy per number. The dates and tags in `Node` changed
its layout and added a second one, at no cost in instructions, which is why
the instruction counts of each feature did not show it.

The parser now writes each number where it belongs, and the FRED number
forms are a tail call on its error path, so the hot path keeps nothing
alive for them.

On 200,000 generated documents, mostly numbers, the parser gives the same
values and rejections as before the change. Against `fred-ref` the only
difference is the known one: integers beyond 64 bits and floats that
overflow are errors here.

Lesson: compare cycles with upstream too, not only instructions with the
previous commit.

## What did not

- A third instance of `build_tape` with JSON only, handing over at the
  first FRED form: no change in cycles. The FRED forms in the JSON
  instance are not what costs.
- Strings written straight to the tape, as numbers: more instructions and
  no fewer cycles, though the same copy takes a quarter of the stage 2
  samples in `twitter`.
- A filter to skip the search for repeated keys when building small
  objects: -1% to -2% with many keys, +4% in `apache_builds` (borrowed).
- The FRED node types in a cold function when building values: slower.

## What is left

In `twitter`, stage 1 takes 7% more cycles than upstream (1.63 to 1.75 per
byte, for comments and raw strings) and stage 2 about 20% (0.60 to 0.72). ADR 0001 asks for at
most 2% per feature on any file; the total is above that.
