// Copyright 2020 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package fred implements semantic processing of FRED
// (Flexible REpresentation of Data), a data interchange format that
// extends JSON (RFC 8259) with dates, bytes, tags, comments and a lighter
// syntax. Every JSON text is also FRED. The specification is at
// https://github.com/fred-format/fred/blob/main/spec/fred.md.
//
// The package is a fork of [encoding/json/v2], with the same API: a program
// that uses Marshal and Unmarshal only changes the import. The section
// “Differences from encoding/json/v2” lists the rest.
//
// [Marshal] and [Unmarshal] encode and decode Go values
// to/from FRED text contained within a []byte.
// [MarshalWrite] and [UnmarshalRead] operate on FRED text
// by writing to or reading from an [io.Writer] or [io.Reader].
// [MarshalEncode] and [UnmarshalDecode] operate on FRED text
// by encoding to or decoding from a [fredtext.Encoder] or [fredtext.Decoder].
// [Options] may be passed to each of the marshal or unmarshal functions
// to configure the semantic behavior of marshaling and unmarshaling
// (i.e., alter how FRED data is understood as Go data and vice versa).
// [fredtext.Options] may also be passed to the marshal or unmarshal functions
// to configure the syntactic behavior of encoding or decoding.
//
// The data types of FRED are mapped to/from the data types of Go based on
// the closest logical equivalent between the two type systems. For example,
// a FRED boolean corresponds with a Go bool,
// a FRED string corresponds with a Go string,
// a FRED number corresponds with a Go int, uint or float,
// FRED bytes correspond with a Go []byte,
// a FRED date-time corresponds with a Go [time.Time],
// a FRED array corresponds with a Go slice or array, and
// a FRED object corresponds with a Go struct or map.
// See the documentation on [Marshal] and [Unmarshal] for a comprehensive list
// of how the FRED and Go type systems correspond.
//
// Arbitrary Go types can customize their FRED representation by implementing
// [Marshaler], [MarshalerTo], [Unmarshaler], or [UnmarshalerFrom].
// This provides authors of Go types with control over how their types are
// serialized as FRED. Alternatively, users can implement functions that match
// [MarshalFunc], [MarshalToFunc], [UnmarshalFunc], or [UnmarshalFromFunc]
// to specify the FRED representation for arbitrary types.
// This provides callers of FRED functionality with control over
// how any arbitrary type is serialized as FRED.
//
// # Tags
//
// A FRED value may have a tag with a name and metadata, such as
// `Circle (unit="cm") {"r": 1}`. The value `.None` is a tag on a null.
//
// Unmarshal gives a [Tag] to a target of type any or Tag. For any other type it
// ignores the tag, so `Some 3` unmarshals into an int.
//
// A type that needs the tag implements [UnmarshalerFrom] and starts with
// [ReadTag], and [MarshalerTo] and starts with [WriteTag].
// The same works in a [MarshalToFunc] or [UnmarshalFromFunc], which can choose
// the concrete type of an interface by the name of the tag.
// See the example of ReadTag.
//
// # Differences from encoding/json/v2
//
//   - The struct tag is `fred`. A field without one uses its `json` tag.
//
//   - The methods are MarshalFRED, MarshalFREDTo, UnmarshalFRED, and
//     UnmarshalFREDFrom. MarshalJSON and the other methods for JSON are never
//     called, since what they write does not have to be what a
//     FRED document needs. The methods of [encoding.TextMarshaler] are.
//
//   - Marshal writes what JSON lacks as FRED: []byte as #"AQI=", [time.Time]
//     as 2026-12-17T12:30:00Z, and NaN and the infinities as nan, inf, and
//     -inf. Other data comes out as JSON. With the [fredtext.BareKeys]
//     option, Marshal writes the names that are identifiers without quotes.
//
//   - Unmarshal into an any value gives a *[math/big.Int] for an integer
//     that a float64 cannot represent exactly. See [Unmarshal].
//
//   - A member that replaces an earlier one, because it comes from an append
//     stream or because [fredtext.AllowDuplicateNames] is set,
//     does not merge with it.
//
//   - The compatibility layer for the v1 package does not exist.
//
// # FRED Representation of Go structs
//
// A Go struct is naturally represented as a FRED object,
// where each Go struct field corresponds with a FRED object member.
// When marshaling, all Go struct fields are recursively encoded in depth-first
// order as FRED object members except those that are ignored or omitted.
// When unmarshaling, FRED object members are recursively decoded
// into the corresponding Go struct fields.
// Object members that do not match any struct fields,
// also known as “unknown members”, are ignored by default or rejected
// if [RejectUnknownMembers] is specified.
//
// The representation of each struct field can be customized in the
// "fred" struct field tag, where the tag is a comma-separated list of options.
// A field without a "fred" tag uses its "json" tag, with the same meaning.
// As a special case, if the entire tag is `fred:"-"`,
// then the field is ignored with regard to its FRED representation.
// Some options also have equivalent behavior controlled by a caller-specified [Options].
// Field-specified options take precedence over caller-specified options.
//
// The first option is the FRED object name override for the Go struct field.
// If the name is not specified, then the Go struct field name
// is used as the FRED object name.
// By default, unmarshaling uses case-sensitive matching to identify
// the Go struct field associated with a FRED object name.
//
// After the name, the following tag options are supported:
//
//   - omitzero: When marshaling, the "omitzero" option specifies that
//     the struct field should be omitted if the field value is zero
//     as determined by the "IsZero() bool" method if present,
//     otherwise based on whether the field is the zero Go value.
//     This option has no effect when unmarshaling.
//
//   - omitempty: When marshaling, the "omitempty" option specifies that
//     the struct field should be omitted if the field value would have been
//     encoded as a FRED null, empty string, empty object, or empty array.
//     This option has no effect when unmarshaling.
//
//   - string: The "string" option specifies that [StringifyNumbers] be set
//     when marshaling or unmarshaling a struct field value.
//     This causes types that would normally be encoded as a FRED number
//     to instead be encoded as a FRED number quoted within a FRED string,
//     and to be decoded from a FRED string containing the FRED number
//     without any surrounding whitespace.
//     The "string" option only applies to the top-level of the Go struct field
//     value. It is an error to apply this option to any type that does not
//     encode as a FRED number.
//     Note that composite types such as arrays, slices, structs, and maps do
//     not encode as a FRED number, so applying this option will cause an error
//     rather than affecting FRED numbers within such types.
//     This extra level of encoding is often necessary since many FRED parsers
//     cannot precisely represent 64-bit integers.
//
//   - case: When unmarshaling, the "case" option specifies how
//     FRED object names are matched with the FRED name for Go struct fields.
//     The option is a key-value pair specified as "case:value" where
//     the value must either be 'ignore' or 'strict'.
//     The 'ignore' value specifies that matching is case-insensitive,
//     and also ignores dashes and underscores. If multiple fields match,
//     then the field with an exact name match is selected, otherwise an error
//     is reported because the choice of field to unmarshal into is ambiguous.
//     The 'strict' value specifies that matching is case-sensitive.
//     This takes precedence over the [MatchCaseInsensitiveNames] option.
//
//   - embed: The "embed" option specifies that
//     the FRED representable content of this field type is to be promoted
//     as if it were specified in the parent struct.
//     It is the FRED equivalent of Go struct embedding.
//     A Go embedded field is implicitly FRED embedded unless
//     an explicit FRED name is specified. The embedded field must be a Go struct
//     (that does not implement any FRED methods), [fredtext.Value],
//     map[~string]T, or an unnamed pointer to such types. When marshaling,
//     embedded fields from a pointer type are omitted if it is nil.
//     Embedded fields of type [fredtext.Value] and map[~string]T are called
//     “embedded fallbacks” as they can represent all possible
//     FRED object members not directly handled by the parent struct.
//     Only one embedded fallback field may be specified in a struct,
//     while many non-fallback fields may be specified. This option
//     must not be specified with any other option (including the FRED name).
//
// The "omitzero" and "omitempty" options behave similarly.
// The former is defined in terms of the Go type system,
// while the latter in terms of the FRED type system.
// Consequently they behave differently in some circumstances.
// For example, only a nil slice or map is omitted under "omitzero", while
// an empty slice or map is omitted under "omitempty" regardless of nilness.
// The "omitzero" option is useful for types with a well-defined zero value
// (e.g., [net/netip.Addr]) or have an IsZero method (e.g., [time.Time.IsZero]).
//
// Every Go struct corresponds to a list of FRED-representable fields
// which is constructed by performing a breadth-first search over
// all struct fields (excluding unexported or ignored fields),
// where the search recursively descends into embedded structs.
// The set of non-embedded fields in a struct must have unique FRED names.
// If multiple fields all have the same FRED name, then the one
// at shallowest depth takes precedence and the other fields at deeper depths
// are excluded from the list of FRED-representable fields.
// If multiple fields at the shallowest depth have the same FRED name,
// but exactly one is explicitly tagged with a FRED name,
// then that field takes precedence and all others are excluded from the list.
// This is analogous to Go visibility rules for struct field selection
// with embedded struct types.
//
// Marshaling or unmarshaling a non-empty struct
// without any FRED-representable fields results in a [SemanticError],
// unless the Go struct has a field with an explicit `fred` or `json` tag,
// which signals that the type has a valid FRED representation (even if empty).
// Unexported fields must not have any of those tags except for `fred:"-"`.
//
// # Security Considerations
//
// FRED is frequently used as a data interchange format to communicate
// between different systems, possibly implemented in different languages.
// For interoperability and security reasons, it is important that
// all implementations agree upon the semantic meaning of the data.
//
// [For example, suppose we have two micro-services.]
// The first service is responsible for authenticating a FRED request,
// while the second service is responsible for executing the request,
// assuming that it was authenticated.
// If an attacker were able to maliciously craft a FRED request such that
// both services believe that the same request is from different users,
// it could bypass the authenticator with valid credentials for one user,
// but maliciously perform an action on behalf of a different user.
//
// FRED leaves some texts to each implementation, as JSON does.
// This package makes these choices:
//
//   - Invalid UTF-8 is an error, and so is an escaped surrogate without its
//     pair. The [fredtext.AllowInvalidUTF8] option replaces them
//     with the Unicode replacement character, which alters the strings.
//
//   - Duplicate names within an object are an error. With the
//     [fredtext.AllowDuplicateNames] option, the last member wins.
//     An item `* name: value` of an append stream is not a duplicate:
//     the language defines that it replaces an earlier member.
//
//   - The order of the members of an object has no meaning. It can be observed
//     with the [fredtext] package, but no application should depend on it.
//
//   - The match of an object name with a struct field is case-sensitive.
//     To change that, specify the [MatchCaseInsensitiveNames] option.
//     That is another way for duplicate names to occur, and most other
//     implementations would interpret the object differently.
//
//   - Unmarshal ignores an unknown name in an object for a Go struct.
//     To change that, specify the [RejectUnknownMembers] option.
//
//   - Unmarshal ignores a tag if the Go type has no place for it. A program
//     for which the tag matters must read it.
//
//   - A value that the Go type cannot hold is an error: a number out of
//     range, or a time with more digits than nanoseconds.
//     The exception is a number with a fraction or an exponent, which is
//     rounded to the nearest float.
//
//   - The nesting of arrays, objects, tags and metadata has a limit of 10000.
//
// Integers above 1<<53 are exact in this package, but other implementations
// of JSON may read them as a float64. The `string` tag option can be
// used to specify that an integer type is to be quoted within a string.
//
// [For example, suppose we have two micro-services.]: https://www.youtube.com/watch?v=avilmOcHKHE&t=1057s
package fred

// requireKeyedLiterals can be embedded in a struct to require keyed literals.
type requireKeyedLiterals struct{}

// nonComparable can be embedded in a struct to prevent comparability.
type nonComparable [0]func()
