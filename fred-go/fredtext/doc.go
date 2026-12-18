// Copyright 2023 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package fredtext implements syntactic processing of FRED
// (Flexible REpresentation of Data), a data interchange format that
// extends JSON (RFC 8259). Every JSON text is also FRED. The specification is at
// https://github.com/fred-format/fred/blob/main/spec/fred.md.
//
// The [Encoder] and [Decoder] types are used to encode or decode
// a stream of FRED tokens or values.
//
// The package is a fork of [encoding/json/jsontext], with the same API.
//
// # Tokens and Values
//
// A FRED token refers to the basic structural elements of FRED:
//
//   - a FRED literal (i.e., null, true, or false)
//   - a FRED string (e.g., "hello, world!")
//   - a FRED number (e.g., 123.456, 0xff, or inf)
//   - FRED bytes (e.g., #"aGVsbG8=")
//   - a FRED date, time, or date-time (e.g., 1989-10-14)
//   - a begin or end delimiter for a FRED object (i.e., '{' or '}')
//   - a begin or end delimiter for a FRED array (i.e., '[' or ']')
//   - the name of a tag, before the value that it modifies
//   - a begin or end delimiter for the metadata of a tag (i.e., '(' or ')')
//
// A FRED token is represented by the [Token] type in Go. There is no [Token]
// for the other structural characters (i.e., ':', ',', '=', and the '*' of an
// append stream) nor for comments, since their presence
// can be inferred by the structure of the FRED grammar itself.
// For example, there must always be an implicit colon between
// the name and value of a FRED object member.
//
// A FRED value refers to a complete unit of FRED data:
//
//   - a FRED literal, string, number, bytes, or date
//   - a FRED object (e.g., `{"name":"value"}`)
//   - a FRED array (e.g., `[1,2,3]`)
//   - a value with a tag (e.g., `Some(x=1) [2]` or `.None`)
//
// A FRED value is represented by the [Value] type in Go and is a []byte
// containing the raw textual representation of the value. There is some overlap
// between tokens and values as both contain literals, strings, and numbers.
// However, only a value can represent the entirety of a FRED object or array.
//
// The [Encoder] and [Decoder] types contain methods to read or write the next
// [Token] or [Value] in a sequence. They maintain a state machine to validate
// whether the sequence of FRED tokens and/or values produces valid FRED.
// [Options] may be passed to the [NewEncoder] or [NewDecoder] constructors
// to configure the behavior of encoding and decoding.
//
// # Append Streams
//
// A top-level array or object may continue with items that start with a '*':
//
//	{"a": 1}
//	* "b": 2
//	* "a": 3
//
// A [Decoder] gives them as part of the array or object: the tokens
// [EndArray] and [EndObject] come after the last item. A member that is
// appended replaces an earlier one, so a decoder does not report it as a
// duplicate name. An [Encoder] does: copying the tokens of such a stream needs
// [AllowDuplicateNames]. [Encoder.WriteValue] and the methods of [Value] that
// reformat it write a stream as one array or object, without the replaced
// members.
//
// A consequence is that a [Decoder] reads past the end of a top-level array or
// object before it returns. See [RejectAppends].
//
// # Terminology
//
// The terms "encode" and "decode" are used for syntactic functionality
// that is concerned with processing FRED based on its grammar, and
// the terms "marshal" and "unmarshal" are used for semantic functionality
// that determines the meaning of FRED values as Go values and vice versa.
// This package deals with FRED syntax,
// while [github.com/fred-format/fred/fred-go] deals with FRED semantics.
// The goal is to provide a clear distinction between functionality that
// is purely concerned with encoding versus that of marshaling.
// For example, one can directly encode a stream of FRED tokens without
// needing to marshal a concrete Go value representing them.
// Similarly, one can decode a stream of FRED tokens without
// needing to unmarshal them into a concrete Go value.
//
// # Strictness
//
// FRED leaves the meaning of duplicate names in an object to each
// implementation. By default, this package treats them and invalid UTF-8 as
// errors, as RFC 7493 does for JSON. See [AllowDuplicateNames] and
// [AllowInvalidUTF8]. An escaped surrogate without its pair is invalid UTF-8.
//
// No option makes the decoder accept a text that is not FRED otherwise.
//
// # Security Considerations
//
// See the "Security Considerations" section in [github.com/fred-format/fred/fred-go].
package fredtext

// requireKeyedLiterals can be embedded in a struct to require keyed literals.
type requireKeyedLiterals struct{}

// nonComparable can be embedded in a struct to prevent comparability.
type nonComparable [0]func()
