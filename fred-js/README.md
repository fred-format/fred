# fred-js (FRED for JavaScript and TypeScript)

The everyday JavaScript implementation of FRED, to be published as
`fred-format`. Written in TypeScript, no dependencies, ESM only. It is a
fork of [json5](https://github.com/json5/json5) 2.2.3, and its API is the
one of `JSON`:

```js
import FRED, { Tag } from 'fred-format'

FRED.parse('{level: .Warn, at: 2026-12-11T03:00:00Z, data: #"aGk="}')
// { level: Tag { name: 'Warn', value: null, meta: {} },
//   at: OffsetDateTime { ... },
//   data: Uint8Array [104, 105] }

FRED.stringify({ 'my key': [1, new Tag('Some', 2)], at: new Date(0) })
// '{"my key":[1,Some 2],at:1970-01-01T00:00:00.000Z}'
```

A JSON document is read by the native `JSON.parse`, at its speed.

## Types

| FRED | JavaScript |
|---|---|
| object, array | plain object, `Array` |
| string, raw string | `string` |
| number, `inf`, `-inf`, `nan` | `number`; integers are `bigint` with `integers: 'bigint'` |
| `true`, `false`, `null` | `true`, `false`, `null` |
| date, local time | `LocalDate`, `LocalTime` |
| local, offset date-time | `LocalDateTime`, `OffsetDateTime` |
| `#"..."` | `Uint8Array` |
| `name (meta) value`, `.name`, `@name value` | `Tag` with `name`, `value` and `meta` |

A stream (`[...] * a * b`, `{...} * k: v`) is read as the array or object
it builds.

The date classes hold any valid FRED date. `toTemporal()` converts them to
the `Temporal` type (in runtimes that have it), and
`OffsetDateTime.toDate()` to a `Date`, truncated to milliseconds. Both
throw a `RangeError` for second 60, and `toTemporal()` also for more than
nanoseconds.

## `parse(text, reviver)` and `parse(text, options)`

- `reviver`: as in `JSON.parse`. It also receives each `Tag`, after the
  values of its metadata and its value (key `'value'`). It does not enter
  dates and bytes.
- `integers`: `'number'` (the default) or `'bigint'`. As a `number`, an
  integer beyond 2^53 is rounded, as in `JSON.parse`. As a `bigint`, every
  number written with no fraction or exponent is a `bigint`, whatever its
  size, and the others are still a `number`.

Errors are a `SyntaxError` with `lineNumber` and `columnNumber`.

As in `JSON.parse`, a number too large becomes `Infinity`, a repeated key
keeps the last value, a lone surrogate (`"\ud800"`) is kept, and integer
keys come first in an object. Nesting is limited only by memory, except
with a `reviver`.

## `stringify(value, replacer, space)` and `stringify(value, options)`

`replacer` and `space` are those of `JSON.stringify`. The differences:

- Keys that are identifiers have no quotes, and indented objects and
  arrays end with a trailing comma, as in json5. For JSON output, use
  `JSON.stringify`.
- `Infinity`, `NaN`, `bigint`, `Uint8Array`, `Date` and `Temporal` values,
  the date classes and `Tag` are written as FRED values.
- An object may define `toFRED(key)`, used instead of `toJSON(key)`.
- A list of keys as `replacer` does not filter tag metadata.

## Development

```sh
npm ci
npm test        # type check, shared suites and unit tests (Node 22.18+)
npm run build   # dist/
npm run bench   # against JSON.parse and json5; needs ../fred-rs/fetch-corpus.sh
uv run --project ../fred-ref --with hypothesis pytest test/differential.py
```

The last command compares `fred-js` with `fred-ref` on generated documents.

## License

MIT, as json5. See `LICENSE.md`.
