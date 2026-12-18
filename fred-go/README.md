# fred-go (FRED for Go)

The everyday Go implementation of FRED: package `fred`, a fork of
`encoding/json/v2` of Go 1.27.5 with the same API, and package `fredtext`, a
fork of `encoding/json/jsontext`. Needs Go 1.27. No dependencies.

```sh
go get github.com/fred-format/fred/fred-go
```

```go
type Service struct {
	Name    string    `fred:"name"`
	Started time.Time `fred:"started"`
	Key     []byte    `fred:"key"`
	Ports   []int     `fred:"ports"`
}

input := `
{
  name: "api"
  started: 2026-12-11T03:00:00Z   // a date, without quotes
  key: #"aGVsbG8="
  ports: [80, 0x1F90]
}`

var service Service
if err := fred.Unmarshal([]byte(input), &service); err != nil {
	log.Fatal(err)
}
fmt.Println(service.Started.Year(), string(service.Key), service.Ports)
// 2026 hello [80 8080]

output, err := fred.Marshal(service, fredtext.BareKeys(true))
// {name:"api",started:2026-12-11T03:00:00Z,key:#"aGVsbG8=",ports:[80,8080]}
```

`Marshal`, `Unmarshal`, `MarshalWrite`, `UnmarshalRead`, `MarshalEncode`,
`UnmarshalDecode` and their options work as in `encoding/json/v2`.
`fredtext.Decoder` and `fredtext.Encoder` read and write tokens.

## Types

| FRED | `any` | Other Go types | Token kind |
|---|---|---|---|
| object, array, string, `true`, `null` | as in `json/v2` | as in `json/v2` | as in `jsontext` |
| number, `inf`, `-inf`, `nan` | `float64`, or `*big.Int` for an integer that a `float64` cannot hold exactly | integers, floats, `big.Int` | `KindNumber` |
| `2026-12-17` | `fred.LocalDate` | | `KindDate` |
| `12:30:00` | `fred.LocalTime` | | `KindDate` |
| `2026-12-17T12:30:00` | `fred.LocalDateTime` | | `KindDate` |
| `2026-12-17T12:30:00Z` | `time.Time` | | `KindDate` |
| `#"..."` | `[]byte` | `[N]byte` | `KindBytes` |
| `name (meta) value`, `.name` | `fred.Tag` | any type, without the tag | `KindTag`, then the metadata and the value |

- An append stream (`[...] * a * b`, `{...} * k: v`) is read as the array or
  object it builds.
- A field without a `fred` tag uses its `json` tag.
- A value that the Go type cannot hold is an error: a number out of range, more
  than 9 digits in the fraction of a second, the second 60 in a `time.Time`.
- Dates and bytes are also read from strings with the same text.

### Tags

A type with no place for a tag ignores it: `Some 3` is the `int` 3, and `.None`
is a nil pointer. `any` and `fred.Tag` keep it.

To choose a Go type by the tag, call `ReadTag` in a function or in an
`UnmarshalFREDFrom` method. `WriteTag` is the reverse:

```go
func unmarshalEvent(dec *fredtext.Decoder, event *Event) error {
	name, err := fred.ReadTag(dec, nil)
	if err != nil {
		return err
	}
	switch name {
	case "started":
		*event = Started{}
		return dec.SkipValue() // the null of .started
	case "failed":
		var failed Failed
		err := fred.UnmarshalDecode(dec, &failed)
		*event = failed
		return err
	default:
		return fmt.Errorf("unknown event %q", name)
	}
}

unmarshalers := fred.WithUnmarshalers(fred.UnmarshalFromFunc(unmarshalEvent))

var events []Event
if err := fred.Unmarshal([]byte(`[.started, failed {code: 0xFF}]`), &events, unmarshalers); err != nil {
	log.Fatal(err)
}
```

The second argument of `ReadTag` receives the metadata, in a struct or map.

## Writing

Keys have quotes, so a value with nothing that JSON lacks is written as JSON.
With the option `fredtext.BareKeys(true)`, the keys that are identifiers have no
quotes.

## Differences from encoding/json/v2

- The methods for custom types are `MarshalFRED`, `MarshalFREDTo`,
  `UnmarshalFRED` and `UnmarshalFREDFrom`. `MarshalJSON` and the others for JSON
  are not called. `MarshalText` and `UnmarshalText` are.
- An `UnmarshalFREDFrom` method sees the tag of its value as the first token.
  Call `ReadTag`, also to ignore it.
- NaN and the infinities are written as `nan`, `inf` and `-inf`, not an error.
- A float above 2^53 is written with an exponent, and negative zero as `-0.0`.
- A repeated key is an error, as in `json/v2`. With `AllowDuplicateNames` the
  last value replaces the others instead of merging with them.
  `* key: value` always replaces, without the option.
- A `fredtext.Decoder` reads past the last `]` or `}` of a document before it
  returns it, since a `*` may follow. To exchange documents over a connection
  that stays open, use `fredtext.RejectAppends(true)` on the reading side.
- There is no compatibility layer for v1.

No option makes the decoder accept more than FRED, or only JSON.

The nesting limit is 10000, which counts arrays, objects, tags and metadata. An
integer of more than 10000 characters is an error in `any` and `big.Int`, since
its conversion takes quadratic time.

## Development

```sh
go test ./...    # shared suites, unit tests and the tests of encoding/json/v2
uv run --project ../fred-ref --with hypothesis pytest internal/fredtest/differential.py
go test ./fredtext -run '^$' -fuzz FuzzDocument -fuzztime 3m
go test . -run '^$' -bench Corpus    # against json/v2; needs ../fred-rs/fetch-corpus.sh
```

The second command compares `fred-go` with `fred-ref` on generated documents.

## License

BSD-3-Clause, as Go. See `LICENSE`.
