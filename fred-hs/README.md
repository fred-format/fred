# fred-hs (FRED for Haskell)

The everyday Haskell implementation of FRED: package `fred-format`, module
`Data.Fred`, a fork of [aeson](https://hackage.haskell.org/package/aeson)
2.3.3.0 with the same API. `FromJSON` is `FromFRED`, `ToJSON` is `ToFRED`, and
the other functions keep their names. Both packages can be used in one program.

Needs GHC 9.6 or later. Not on Hackage yet.

```haskell
import Data.ByteString (ByteString)
import Data.Fred
import Data.Text (Text)
import Data.Time (UTCTime)
import GHC.Generics (Generic)

data Level = Debug | Warn
    deriving (Show, Generic)

data Check = Http { path :: Text } | Tcp Int | None
    deriving (Show, Generic)

data Service = Service
    { name    :: Text
    , level   :: Level
    , started :: UTCTime
    , key     :: ByteString
    , ports   :: [Int]
    , check   :: Check
    } deriving (Show, Generic)

instance FromFRED Level
instance FromFRED Check
instance FromFRED Service

instance ToFRED Level
instance ToFRED Check
instance ToFRED Service where
    toEncoding = genericToEncoding defaultOptions -- in the order of the fields
```

`eitherDecode` reads a `Service` from this document:

```fred
{
  name: "api"
  level: .Warn
  started: 2026-12-11T03:00:00Z   // a date, without quotes
  key: #"aGVsbG8="
  ports: [80, 0x1F90]
  check: Http {path: "/health"}
}
```

`encodeWith defaultEncodeOptions { bareKeys = True }` writes it back:

```fred
{name:"api",level:"Warn",started:2026-12-11T03:00:00Z,key:#"aGVsbG8=",ports:[80,8080],check:Http {path:"/health"}}
```

`encode` writes the keys with quotes. A value with nothing that JSON lacks then
comes out as JSON.

## Types

| FRED | `Value` | Other Haskell types |
|---|---|---|
| object, array, string, `true`, `null` | as in aeson | as in aeson |
| number | `Number Scientific` | as in aeson |
| `inf`, `-inf`, `nan` | `NonFinite` | `Double`, `Float` |
| `2026-12-17` | `Temporal (Date ..)` | `Day` |
| `12:30:00` | `Temporal (Time ..)` | `TimeOfDay` |
| `2026-12-17T12:30:00` | `Temporal (LocalDateTime ..)` | `LocalTime` |
| `2026-12-17T12:30:00Z` | `Temporal (OffsetDateTime ..)` | `ZonedTime`, `UTCTime` |
| `#"..."` | `Bytes` | strict, lazy and short `ByteString` |
| `name (meta) value`, `.name` | `Tag` | a constructor of a sum type, or any type, without the tag |

- An append stream (`[...] * a * b`, `{...} * k: v`) is read as the array or
  object it builds.
- A value that the type cannot hold is an error: a number out of the range of
  an `Int`, more than 12 digits in the fraction of a second, the second 60 in a
  `UTCTime` that is not 23:59:60.
- A `ByteString` is read only from bytes, not from a string.

### Tags

The constructors of a sum type are written as tags, by Generic and by Template
Haskell deriving. `sumEncoding = TaggedValue` is the default. The other choices
of aeson are there too: with `sumEncoding = defaultTaggedObject` the output is
the one of aeson, plain JSON.

A type whose constructors all have no fields, like `Level`, is written as a
string and read from a string or a tag. `allNullaryToStringTag = False` writes
tags.

Any other type ignores a tag: `Some 3` is the `Int` 3. `Value` keeps it, and
`withTag` gives the name, the metadata and the value to a parser:

```haskell
parseFRED = withTag "Shape" $ \tag meta v -> case tag of
    "circle" -> withObject "circle" (\o -> Circle <$> o .: "radius") v
    "point"  -> Point <$> meta .:? "label"
    _        -> fail ("unknown shape " ++ show tag)
```

## Differences from aeson

- The last of two equal keys wins, as the specification says. In aeson the
  first one does.
- Dates, bytes, NaN and the infinities are written as FRED literals. The strings
  that aeson writes for dates and for numbers are also read.
- `Value` has the constructors `Tag`, `Temporal`, `Bytes` and `NonFinite`. An
  instance that matches `Object` or another constructor does not see through a
  tag: use `withObject` and the others, or call `untag` first.
- Instances of `FromJSON` and `ToJSON` are not used.
- Not included: the RFC 8785 encoder and the HashMap version of `KeyMap`.

No option makes the decoder accept more than FRED, or only JSON. As in aeson, a
lone surrogate in a string is an error, and a very large number such as
`1e1000000000` is an error for integer types and `Infinity` for `Double`.

## Development

```sh
cabal test    # shared suites, unit and property tests, and the tests of aeson
FRED_HS_TESTS=$(cabal list-bin fred-tests) \
  uv run --project ../fred-ref --with hypothesis pytest tests/differential.py
(cd bench && cabal run fred-bench)    # against aeson; needs ../fred-rs/fetch-corpus.sh
```

The second command compares `fred-hs` with `fred-ref` on generated documents.

## License

BSD-3-Clause, as aeson. See `LICENSE`.
