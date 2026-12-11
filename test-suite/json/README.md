# JSON conformance suites

FRED is a superset of JSON, so every implementation must also be a
correct JSON parser. These suites are vendored unchanged from upstream.

| Folder | Upstream | Commit | License |
|---|---|---|---|
| `jsontestsuite/` | https://github.com/nst/JSONTestSuite | `1ef36fa` | MIT |
| `simd-json/` | https://github.com/simd-lite/simd-json (`data/pass`, `data/fail`, `data/crash`) | `00a71f6` | MIT or Apache-2.0 |

`jsontestsuite/test_parsing/` file prefixes:

- `y_`: valid JSON, must be accepted.
- `n_`: invalid JSON, must be rejected by a strict JSON parser. Some of
  them are valid FRED (trailing commas, unquoted keys, comments). FRED
  must list each of these explicitly with its expected value.
- `i_`: implementation-defined in JSON. FRED must define the behavior.

`simd-json/data/fail/fail01_EXCLUDE.json` is a bare string at the top
level, which RFC 8259 accepts; simd-json excludes it.
