# FRED: Flexible REpresentation of Data

Status: draft. This document follows the structure of RFC 8259 (The
JavaScript Object Notation Data Interchange Format) and states where FRED
departs from it. The design decisions and their rationale are in
`dev/adr/`; this document only states the rules.

## 1. Introduction

FRED is a text format for structured data. It is a strict superset of
JSON: every JSON text is a FRED text with the same meaning. FRED adds:

- line comments (`// ...`);
- optional commas between items, and a trailing comma;
- unquoted keys (identifiers);
- raw strings, single-line or multiline, in backtick fences;
- tags, with optional metadata, nullary tags (`.Name`) and standard
  tags (`@name`);
- `inf`, `-inf` and `nan`;
- dates, times and date-times (RFC 3339);
- byte strings in base64;
- append streams: a top-level array or object extended with `*`.

A document written as plain JSON uses none of these and should parse as
fast as JSON does.

### 1.1. Conventions

The key words "MUST", "MUST NOT", "REQUIRED", "SHALL", "SHALL NOT",
"SHOULD", "SHOULD NOT", "RECOMMENDED", "NOT RECOMMENDED", "MAY", and
"OPTIONAL" in this document are to be interpreted as described in BCP 14
(RFC 2119, RFC 8174) when, and only when, they appear in all capitals.

The grammar uses ABNF (RFC 5234) with one change: quoted literals are
case-sensitive, as if written with `%s` (RFC 7405). `"true"` matches only
`true`, and `"T"` matches only `T`.

Characters are Unicode scalar values (code points except the surrogates
U+D800..U+DFFF). `%x` values in the grammar are code points, not bytes.

`spec/grammar.lark` is an executable form of this grammar (Lark, LALR).
Where it and this document disagree, one of them has a bug.

### 1.2. Relation to JSON

Section numbers below follow RFC 8259 for the parts both formats share
(sections 2 to 9). Sections 10 to 14 cover what FRED adds.

Where FRED is silent, RFC 8259 applies.

## 2. FRED Grammar

A FRED text is a sequence of tokens, optionally separated by whitespace
and comments. It encodes one value, or an append stream (section 14).

```abnf
FRED-text     = ws ( list-stream / object-stream / scalar ) ws
```

A text with no value, such as an empty text or one made only of comments,
is invalid.

### 2.1. Structural characters

```abnf
begin-array     = "["
end-array       = "]"
begin-object    = "{"
end-object      = "}"
begin-meta      = "("    ; tag metadata, section 12
end-meta        = ")"
name-separator  = ":"
attr-separator  = "="    ; tag metadata, section 12
value-separator = ","
append          = "*"    ; append streams, section 14
```

### 2.2. Whitespace and comments

```abnf
ws            = *( ws-char / comment )
ws-char       = %x20 / %x09 / %x0A / %x0D
              ; space, horizontal tab, line feed, carriage return
comment       = "//" *comment-char
comment-char  = %x00-09 / %x0B-10FFFF   ; anything but line feed
```

A comment starts with `//` outside a string and runs up to, not
including, the next line feed, or to the end of the text. A comment is
whitespace: it may appear wherever `ws` may. A `/` outside a string that
does not start a comment is an error. `/* */` comments do not exist.

Whitespace is only the four JSON characters. Other Unicode spaces
(U+00A0, U+3000, ...) are errors outside strings and comments.

### 2.3. Delimiters

Some tokens have no closing character of their own: numbers, keywords,
dates and times. Such a token MUST be followed by a delimiter:

```abnf
delimiter = ws-char / "," / "{" / "}" / "[" / "]" / ":" / "/"
          / "(" / ")" / "=" / "*" / end-of-text
```

So `[1true]`, `[1"a"]`, `[1-inf]` and `[1989-10-14x]` are errors, while
`[3[4]]` is `[3, [4]]` and `[1// c` + LF + `]` is `[1]`. Strings,
raw strings, byte strings, arrays, objects and metadata delimit themselves:
`["a""b"]` is `["a", "b"]`.

An identifier (section 4.1) runs to the first character that cannot
appear in one.

Tokens are read by longest match: `infinity` is an identifier, not `inf`
followed by `inity`; `14:35:54` is a time, not the number `14`.

## 3. Values

```abnf
value  = object / array / scalar
scalar = string / number / keyword / date / time / date-time
       / bytes / tagged

keyword = false / null / true / inf / neg-inf / nan
false   = "false"
null    = "null"
true    = "true"
inf     = "inf"
neg-inf = "-inf"
nan     = "nan"
```

Keywords are lowercase only. `True`, `NULL`, `NaN`, `Infinity`,
`+inf` and `-nan` are not values.

## 4. Objects

```abnf
object = begin-object ws [ member *( sep member ) trail ] end-object
member = key ws name-separator ws value
key    = string / identifier
       / "true" / "false" / "null" / "inf" / "nan"

sep    = ws [ value-separator ws ]
trail  = ws [ value-separator ws ]
```

Members are separated by whitespace, by one comma, or both. A trailing
comma is allowed. `{a: 1 b: 2}`, `{a: 1, b: 2,}` are valid; `{,}`,
`{a: 1,, b: 2}` and `{"a":, 1}` are errors. The same rule applies to
arrays and to tag metadata.

A key written as an identifier or a keyword is the string with the same
characters: `{a: 1}`, `{"a": 1}` are the same object, and so are
`{null: 1}` and `{"null": 1}`.

The names within an object SHOULD be unique. When a parser accepts an
object with repeated names, the last member with a given name MUST win,
as in append streams (section 14). A parser MAY instead reject such
objects; it MUST document which it does.

Members keep the order in which they are written. As in JSON, an
application SHOULD NOT give meaning to that order unless it controls
both ends.

### 4.1. Identifiers

An identifier is defined by the characters it may not contain, so that
text in any script is allowed without Unicode tables:

```abnf
identifier = name-start *name-char     ; but not a keyword
name-start = %x40-5A / %x5F / %x61-7A / non-ascii
                                       ; @, A-Z, _, a-z
name-char  = %x21 / %x23-26 / %x2B / %x2D-2E / %x30-39 / %x3C
           / %x3E-5A / %x5E-5F / %x61-7A / %x7C / %x7E / non-ascii
non-ascii  = %xA1-167F / %x1681-1FFF
           / %x200C-2027 / %x202A-202E / %x2030-205E / %x2060-2FFF
           / %x3001-D7FF / %xE000-FEFE / %xFF00-10FFFF
```

In words:

- An identifier never contains whitespace, the controls (C0
  U+0000..U+001F, U+007F, and C1 U+0080..U+009F), the delimiters
  `{ } [ ] : , " ' / ( ) = ; *` and the backtick, the backslash,
  the other Unicode White_Space characters (U+0085, U+00A0, U+1680,
  U+2000..U+200A, U+2028, U+2029, U+202F, U+205F, U+3000), U+200B
  (zero width space) or U+FEFF (byte order mark).
- An identifier does not start with a digit, `+`, `-`, `.` or one of
  `# $ ! ? & | < > ~ % ^`. These may appear after
  the first character: `my-key`, `geo.point`, `x@y`, `ação`, `名前`.
  The ASCII characters allowed first are exactly `@`, `A-Z`, `a-z` and
  `_`: `{@id: 1}` is valid.
- The words `true`, `false`, `null`, `inf` and `nan` are keywords, not
  identifiers. They are valid keys but not tag names.

An identifier has no escapes. A key that is not a valid identifier is
written as a string: `{"my key": 1, ".hidden": 2, "1st": 3}`.

## 5. Arrays

```abnf
array = begin-array ws [ value *( sep value ) trail ] end-array
```

Values are separated by whitespace, by one comma, or both, with an
optional trailing comma: `[1 2 3]`, `[1, 2, 3,]`. `[,]`, `[1,,2]` and
`[,1]` are errors.

## 6. Numbers

```abnf
number        = decimal / hex / octal / binary
decimal       = [ minus ] int [ frac ] [ exp ]
decimal-point = %x2E       ; .
digit1-9      = %x31-39
e             = %x65 / %x45
exp           = e [ minus / plus ] digits
frac          = decimal-point digits
int           = zero / ( digit1-9 *( [ "_" ] DIGIT ) )
digits        = DIGIT *( [ "_" ] DIGIT )
minus         = %x2D
plus          = %x2B
zero          = %x30

hex           = "0x" HEXDIG *( [ "_" ] HEXDIG )   ; HEXDIG in either case
octal         = "0o" %x30-37 *( [ "_" ] %x30-37 )
binary        = "0b" BIT *( [ "_" ] BIT )
```

As in JSON: no leading zeros, no leading `+`, no `.5` or `5.`, and a
number ends at a delimiter (section 2.3).

- `_` separates digits: `1_000_000`, `3.141_592`, `1e1_0`. It appears
  only between two digits: `1__0`, `1_`, `1_.5`, `1._5`, `1e_5` and
  `0_1` are errors.
- `0x`, `0o` and `0b` write non-negative integers in base 16, 8 and 2:
  `0xFF`, `0o755`, `0b1010`. The prefix is lowercase; there is no sign,
  fraction or exponent, and no `_` right after the prefix.
- Separators and bases are syntax: `0xFF`, `255` and `2_55` are the same
  number. A number's value is the decimal number it denotes.

The three keywords `inf`, `-inf` and `nan` stand for positive infinity,
negative infinity and NaN as in IEEE 754. NaN has a single value: no
sign and no payload. FRED defines no equality between values; whether
`nan` equals itself is up to the implementation, which MUST document it.

The range and precision of numbers are not limited by this document.
Section 6 of RFC 8259 applies: for interoperability, writers SHOULD
expect readers to hold numbers as IEEE 754 binary64, so integers beyond
±(2^53 - 1) and decimals with more than 15 to 17 significant digits may
not round-trip. A parser MUST document what it does with a number it
cannot represent exactly or at all (`1e400`, `1e-400`): reject it, or
round it.

## 7. Strings

```abnf
string         = quoted-string / raw-string    ; raw-string: section 7.1
quoted-string  = quotation-mark *char quotation-mark
char           = unescaped / escape (
                   %x22 / %x5C / %x2F / %x62 / %x66 /
                   %x6E / %x72 / %x74 / %x75 4HEXDIG )
                 ; \" \\ \/ \b \f \n \r \t \uXXXX
escape         = %x5C
quotation-mark = %x22
unescaped      = %x20-21 / %x23-5B / %x5D-10FFFF
```

Quoted strings are exactly JSON strings. There are no single-quoted
strings.

### 7.1. Raw strings

A raw string is delimited by backtick fences, as code spans are in
Markdown:

```abnf
raw-string = fence 1*raw-char fence   ; both fences the same length
fence      = 1*%x60
raw-char   = %x09 / %x0A / %x0D.0A / %x20-10FFFF
```

- A fence is a run of backticks, as long as possible. The string ends
  at the next run of exactly the same length; shorter and longer runs
  are content: ``` ``a`b`` ``` is `` a`b ``.
- The content has no escapes: `\`, `"` and `'` stand for themselves.
  It is never empty and never starts or ends with a backtick. The empty
  string is written `""`.
- A raw string is a string: it may be a value or a key. `` `a\b` ``
  and `"a\\b"` are the same string.

A raw string whose opening fence is followed by a line feed (or CR LF)
is multiline:

- That first line break is not part of the content.
- The closing fence is on a line of its own, preceded only by spaces and
  tabs. That prefix is the indentation, and the line break before it is
  not part of the content.
- Every content line starts with the indentation, which is removed. A
  line made only of spaces and tabs may be shorter, and becomes empty.
  Any other line is an error. Spaces and tabs are compared literally.
- CR LF in the content becomes LF.
- A multiline raw string with no content lines is the empty string.

Any other raw string that contains a line break is an error.

````
{
  pattern: `\d+\.\d+`
  query: ```
    SELECT "name" FROM users
    WHERE path LIKE 'C:\%'
    ```
}
````

The `query` is `SELECT "name" FROM users` + LF + `WHERE path LIKE 'C:\%'`.

## 8. String and Character Issues

### 8.1. Character encoding

A FRED text MUST be encoded in UTF-8 (RFC 3629). A text that is not
valid UTF-8 is invalid.

Writers MUST NOT add a byte order mark (U+FEFF) at the start of a text.
A parser MAY ignore one at the start; elsewhere outside strings and
comments it is an error.

### 8.2. Unicode characters

As in JSON, an escape such as `\ud800` can encode a lone surrogate,
which is not a Unicode character. What a parser does with it (keep it,
replace it, reject the text) is implementation-defined and MUST be
documented. Writers SHOULD NOT produce lone surrogates.

Strings and comments may contain any character, including characters
that are invisible or that change how text is displayed. Section 15
covers the risks.

### 8.3. String comparison

Strings compare as sequences of code points, after escapes are
replaced. `"a"`, `"a"` and the identifier `a` are the same key.
No Unicode normalization is applied: `é` written as U+00E9 and as
U+0065 U+0301 are different keys.

## 9. Parsers

A FRED parser transforms a FRED text into another representation. A
parser MUST accept every text that conforms to this grammar and to the
value rules of sections 10 and 11. A parser MUST NOT accept extensions:
any other text is an error. This differs from RFC 8259, which allows
parsers to accept non-JSON forms; in FRED every extension would be a
dialect, and the language already has the extensions people tend to add.

A parser that is given a JSON text and asked to parse it as FRED MUST
produce the same data as a conforming JSON parser, apart from the
additional types FRED can represent.

A parser MAY limit the size of texts, the depth of nesting, the range
and precision of numbers and dates, and the length and content of
strings, and MUST document its limits.

## 10. Dates and Times

FRED has four temporal types, as TOML does, written as RFC 3339
literals without quotes:

```abnf
date      = date-fullyear "-" date-month "-" date-mday
time      = time-hour ":" time-minute ":" time-second [ time-secfrac ]
date-time = date ( "T" / "t" ) time [ time-offset ]

date-fullyear = 4DIGIT
date-month    = 2DIGIT   ; 01-12
date-mday     = 2DIGIT   ; 01-28, 01-29, 01-30, 01-31 by month and year
time-hour     = 2DIGIT   ; 00-23
time-minute   = 2DIGIT   ; 00-59
time-second   = 2DIGIT   ; 00-60
time-secfrac  = "." 1*DIGIT
time-offset   = "Z" / "z" / ( "+" / "-" ) time-hour ":" time-minute
```

| type | example |
|---|---|
| date | `1989-10-14` |
| local time | `14:35:54`, `14:35:54.83` |
| local date-time | `1989-10-14T14:35:54` |
| offset date-time | `1989-10-14T14:35:54Z`, `1989-10-14T14:35:54.83-03:00` |

- A date-time without an offset is a local date-time; with one, an
  offset date-time.
- Seconds are required. A space does not separate date and time:
  `1989-10-14 14:35:54` is two values.
- Like numbers, temporal values end at a delimiter (section 2.3).
- Dates are in the proleptic Gregorian calendar, from `0000-01-01` to
  `9999-12-31`. A parser MUST reject a value out of range, such as month
  13, February 30 or hour 24, as a syntax error.
- Second `60` (a leap second) is valid at any date and time. The offset
  `-00:00` is valid; RFC 3339 reads it as "UTC, local offset unknown",
  and a parser MAY treat it as `Z`.
- The fraction may have any number of digits. A parser that holds fewer
  digits, or that cannot hold a valid value (year 0, second 60), MUST
  document whether it rejects the value or rounds it, and how.

There are no durations; a tag (`duration "P1D"`) covers them by
convention.

## 11. Byte Strings

```abnf
bytes     = "#" quotation-mark *( b64-char / ws-char ) quotation-mark
b64-char  = ALPHA / DIGIT / "+" / "/" / "="
```

A byte string holds base64 data in the standard alphabet of RFC 4648,
section 4. `#""` is empty. There is no space between `#` and the quote.

The four whitespace characters may appear anywhere between the quotes
and are ignored, so long data can wrap. After removing them:

- padding `=` may appear only at the end, at most twice;
- with padding, the length is a multiple of 4: `YQ==` is valid, `YQ=`
  and `YQ===` are errors;
- without padding, the length divided by 4 does not leave a remainder
  of 1: `YQ` is valid, `Y` and `YQ==Y` are errors.

The unused low bits of the last character are ignored: `YR==` is the
same data as `YQ==`. Writers SHOULD set them to zero and SHOULD write
the padding.

## 12. Tags

A tag labels a value with a name and optional metadata:

```abnf
tagged = tag-name [ ws meta ] ws value
       / "." tag-name [ ws meta ]          ; nullary tag
tag-name = identifier                      ; keywords excluded
meta   = begin-meta ws [ attr *( sep attr ) trail ] end-meta
attr   = key ws attr-separator ws value
```

```
person {name: "Eric"}
phone (country="BR") "3213"
[.None, Some 3, Ok "x"]
div (class="note") [p "hello " b "world" .br]
```

- A tag is syntax only. The parser gives no tag a meaning. Applications
  and schemas give tags their meaning.
- Tag names that start with `@` are standard tags: `@ref "/a/b"`,
  `.@unset`. They are reserved for the FRED standard tag library, a
  separate document that defines their meaning; applications MUST NOT
  define their own. This is a convention, not syntax: for the parser a
  standard tag is a tag like any other, the `@` is an ordinary
  identifier character, and an unknown `@` name is not an error. Keys
  that start with `@` carry no reserved meaning.
- A tag always has a value: `a`, `a ()`, `[None]` and `[None, Some 3]`
  are errors. A comma cannot follow a tag name or its metadata.
- Tags nest: `nullable date "x"` is the tag `nullable` applied to the
  tagged value `date "x"`.
- Metadata mirrors an object, with `( )` for `{ }` and `=` for `:`, and
  follows the same rules for keys, separators and repeated keys. Empty
  metadata is the same as none: `a () 1` is `a 1`.
- A nullary tag, `.Name`, is the same value as `Name null`. Its metadata
  follows the name: `.img (src="a.png")`. The `.` and the name are one
  token, with no space between them. A leading `.` always starts a
  nullary tag: `{.hidden: 1}`, `.5` and `.null` are errors.

A tagged value is a node with three parts: the name (a string), the
metadata (an object, possibly empty) and the value.

## 13. Data Model

A FRED value is one of:

- `null`, `true` or `false`;
- a number: a decimal number, or `inf`, `-inf` or `nan`;
- a string: a sequence of code points (section 8.2 covers lone
  surrogates);
- a date, a local time, a local date-time or an offset date-time;
- a byte string: a sequence of octets;
- an array: an ordered sequence of values;
- an object: an ordered sequence of members, each a string key and a
  value;
- a tagged value: a name, metadata (an object) and a value.

Syntax choices do not change the data: commas, comments, quoting of keys,
raw or quoted strings, digit separators and integer bases
and the case of `T` and `Z` carry no meaning. `.None` and `None null`
are the same value, and so are `a () 1` and `a 1`.

Appendix B gives the JSON representation used by the shared test
suites.

## 14. Append Streams

A top-level array or object may be extended with the `*` operator, so
that a writer can append items to a file or a socket without reading or
rewriting what is already there:

```abnf
list-stream   = array *( ws append ws value )
object-stream = object *( ws append ws member )
```

```
[]
* {"level": "info", "msg": "start"}
* {"level": "warn", "msg": "disk 91%"}
```

- `[X] * Y * Z` is the array `[X, Y, Z]`. `{a: 1} * b: 2` is the object
  `{a: 1, b: 2}`. Appended items follow the container: values after an
  array, members after an object.
- Only the top-level value takes appends, and only when it is an
  untagged array or object: `[[1] * 2]`, `1 * 2` and `person [1] * 2`
  are errors.
- A member appended to an object overrides an earlier member with the
  same key, so an object stream reads as a log of updates. This is the
  same rule as section 4, and a parser that rejects repeated names in
  objects still accepts them across appends.
- An empty stream is `[]` or `{}`. A writer starts the file with one of
  them, so the file is a valid text after every append.

Writers SHOULD start each append on its own line. A writer that does
not write multiline raw strings (section 7.1) gives readers a stronger
guarantee: since a line feed then cannot appear in a string or end a
comment early, and `*` appears nowhere else outside strings and
comments, a line feed followed by optional whitespace and `*` always
starts an append, and a reader can split the stream into items by
searching for that sequence, without parsing.

## 15. Security Considerations

Section 12 of RFC 8259 applies. FRED is not a subset of any programming
language, so it MUST NOT be read with `eval` or a similar mechanism.

- Display tricks. The bidirectional controls U+202A..U+202E and
  U+2066..U+2069 change the order in which text is displayed without
  changing the bytes. In strings, comments and identifiers they can make
  a reviewer see a different document than the parser reads (the
  "Trojan Source" attack, CVE-2021-42574): a member that looks commented
  out, or a key that looks like another. The grammar cannot forbid them,
  since text in right-to-left scripts needs them. Tools that show FRED
  to people SHOULD make them visible, and linters SHOULD report them.
  Invisible characters such as U+200C and U+200D raise the same concern
  to a lesser degree.
- Repeated names. Parsers that disagree on repeated names can be made
  to see different data in the same text. FRED fixes the rule (the last
  member wins, section 4) and allows a parser to reject instead.
- Resource limits. Deep nesting, long strings, large numbers and long
  fractions of seconds can exhaust memory or time. Parsers SHOULD
  enforce the limits of section 9.
- Append streams. A torn write leaves the last item incomplete, which
  makes the whole text invalid. A reader that recovers by dropping the
  incomplete item (section 14) MUST NOT treat the result as the complete
  document.

## 16. File Extension

FRED files use the extension `.fred`. A media type is not yet assigned.

## Appendix A. Differences from JSON

| JSON text | FRED |
|---|---|
| `[1 2]`, `[1,]`, `{"a":1,}` | valid: optional and trailing commas |
| `{a: 1}` | valid: identifier key |
| `[1] // x` | valid: comment |
| `NaN`, `Infinity` | still invalid; FRED writes `nan`, `inf` |
| `{'a': 1}` | still invalid |
| `/* x */ 1` | still invalid |
| `[0x1]` | valid: integer bases |
| `[01]`, `[.5]`, `[+1]` | still invalid |

Every case in `test-suite/json/` that JSON rejects but FRED accepts is
listed, with the feature that makes it valid, in
`test-suite/json/valid-fred.txt`.

## Appendix B. JSON Representation in the Test Suites

The shared suite `test-suite/fred/` gives, for each valid `.fred` file,
the expected data as a `.json` file. FRED values that JSON cannot
represent are written as objects with a single `$` key, except tags:

| FRED | JSON |
|---|---|
| `1989-10-14` | `{"$date": "1989-10-14"}` |
| `14:35:54.83` | `{"$time": "14:35:54.83"}` |
| `1989-10-14T14:35:54Z` | `{"$datetime": "1989-10-14T14:35:54Z"}` |
| `` `a\b` `` | `"a\\b"` (a raw string is a string) |
| `#"aGk"` | `{"$bytes": "aGk="}` (padded, no whitespace) |
| `inf`, `-inf`, `nan` | `{"$float": "inf"}`, `"-inf"`, `"nan"` |
| `a (k=1) 2` | `{"$tag": "a", "$meta": {"k": 1}, "$value": 2}` |
| `.None` | `{"$tag": "None", "$value": null}` |
| `@ref "/a"` | `{"$tag": "@ref", "$value": "/a"}` |

Temporal values keep the text as written; `"$meta"` is left out when the
metadata is empty. This representation is a convention of the test
suites, not a FRED-to-JSON mapping: a JSON object whose only key is
`"$date"` is indistinguishable from a date.

## Appendix C. References

- RFC 8259, The JavaScript Object Notation (JSON) Data Interchange
  Format.
- RFC 3339, Date and Time on the Internet: Timestamps.
- RFC 4648, The Base16, Base32, and Base64 Data Encodings.
- RFC 3629, UTF-8.
- RFC 5234 and RFC 7405, ABNF.
- IEEE 754-2019, Floating-Point Arithmetic.
- Unicode Standard Annex #44, the White_Space property.
- N. Boucher and R. Anderson, "Trojan Source: Invisible Vulnerabilities",
  2021.
