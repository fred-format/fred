// Copyright 2020 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred

import (
	"bytes"
	"encoding"
	"errors"
	"io"
	"reflect"
	"sync"
	"time"

	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal"
	"github.com/fred-format/fred/fred-go/internal/jsonflags"
	"github.com/fred-format/fred/fred-go/internal/jsonopts"
)

// Reference encoding and time packages to assist pkgsite
// in being able to hotlink references to those packages.
var (
	_ encoding.TextMarshaler
	_ encoding.TextAppender
	_ encoding.TextUnmarshaler
	_ time.Time
	_ time.Duration
)

var (
	// Once a FRED object has begun processing without duplicate name verification,
	// it does not track the history of names that have been seen so far.
	// Reject changing the setting for the current FRED object namespace,
	// otherwise we would be operating with inconsistent state.
	// Note that you can change the setting before processing the start
	// of a different FRED object.
	//
	// TODO: We could loosen this restriction in certain conditions.
	// If we are already checking for duplicate names,
	// we can momentarily disable it for the next FRED object member name.
	// However, if we are already NOT checking for duplicate names,
	// we cannot momentarily enable it for the next FRED object member name
	// since we already lack prior history of FRED object names.
	errChangingDuplicateNames = errors.New("cannot change duplicate name checks after a FRED object has already begun processing")

	// The presence of invalid UTF-8 has an interesting intersection
	// with checking for duplicate names. Due to the semantic of mangling
	// invalid UTF-8 as the Unicode replacement character,
	// two string keys in a Go map (both with invalid UTF-8)
	// may encode as the same FRED string. Thus, we forbid changing of
	// invalid UTF-8 checks in the current FRED object namespace.
	errChangingInvalidUTF8 = errors.New("cannot change UTF-8 checks after a FRED object has already begun processing")

	// TODO(https://go.dev/issue/79559): Changing whitespace currently
	// leads to strange effects and will need more careful adjustment.
	// For now, we just report an error.
	errChangingWhitespace = errors.New("cannot change whitespace formatting within a MarshalEncode call")
)

// export exposes internal functionality of the "fredtext" package.
var export = fredtext.Internal.Export(&internal.AllowInternalUse)

// Marshal serializes a Go value as a []byte according to the provided
// marshal and encode options (while ignoring unmarshal or decode options).
// It does not terminate the output with a newline.
//
// Type-specific marshal functions and methods take precedence
// over the default representation of a value.
// Functions or methods that operate on *T are only called when encoding
// a value of type T (by taking its address) or a non-nil value of *T.
// Marshal ensures that a value is always addressable
// (by copying the value if necessary) so that
// these functions and methods can be consistently called. For performance,
// it is recommended that Marshal be passed a non-nil pointer to the value.
//
// The input value is encoded as FRED according to the following rules:
//
//   - If any type-specific functions in a [WithMarshalers] option match
//     the value type, then those functions are called to encode the value.
//     If all applicable functions return [errors.ErrUnsupported],
//     then the value is encoded according to subsequent rules.
//
//   - If the value type implements [MarshalerTo],
//     then the MarshalFREDTo method is called to encode the value.
//     If the method returns [errors.ErrUnsupported],
//     then the input is encoded according to subsequent rules.
//
//   - If the value type implements [Marshaler],
//     then the MarshalFRED method is called to encode the value.
//
//   - If the value type implements [encoding.TextAppender],
//     then the AppendText method is called to encode the value and
//     subsequently encode its result as a FRED string.
//
//   - If the value type implements [encoding.TextMarshaler],
//     then the MarshalText method is called to encode the value and
//     subsequently encode its result as a FRED string.
//
//   - Otherwise, the value is encoded according to the value's type
//     as described in detail below.
//
// Most Go types have a default FRED representation as follows:
//
//   - A Go boolean is encoded as a FRED boolean (e.g., true or false).
//
//   - A Go string is encoded as a FRED string.
//
//   - A Go []byte or [N]byte is encoded as FRED bytes (e.g., #"AQI=").
//     As a FRED object name, it is a FRED string
//     with the Base 64 Encoding per RFC 4648, section 4.
//
//   - A Go [math/big.Int] is encoded as a FRED number, like a Go integer.
//
//   - A Go integer is encoded as a FRED number without fractions or exponents.
//     If [StringifyNumbers] is specified or encoding a FRED object name,
//     then the FRED number is encoded within a FRED string.
//
//   - A Go float is encoded as a FRED number.
//     If [StringifyNumbers] is specified or encoding a FRED object name,
//     then the FRED number is encoded within a FRED string.
//     A NaN or ±Inf is encoded as nan, inf, or -inf.
//     A float above 1<<53 always has an exponent, so that it cannot
//     be taken for an exact integer.
//
//   - A Go map is encoded as a FRED object, where each Go map key and value
//     is recursively encoded as a name and value pair in the FRED object.
//     The Go map key must encode as a FRED string, otherwise this results
//     in a [SemanticError]. The Go map is traversed in a non-deterministic order.
//     For deterministic encoding, consider using the [Deterministic] option.
//     By default, a nil map is encoded as an empty FRED object,
//     unless the [FormatNilMapAsNull] option is specified.
//
//   - A Go struct is encoded as a FRED object.
//     See the “FRED Representation of Go structs” section
//     in the package-level documentation for more details.
//
//   - A Go slice is encoded as a FRED array, where each Go slice element
//     is recursively FRED-encoded as the elements of the FRED array.
//     By default, a nil slice is encoded as an empty FRED array,
//     unless the [FormatNilSliceAsNull] option is specified.
//
//   - A Go array is encoded as a FRED array, where each Go array element
//     is recursively FRED-encoded as the elements of the FRED array.
//     The FRED array length is always identical to the Go array length.
//
//   - A Go pointer is encoded as a FRED null if nil, otherwise it is
//     the recursively FRED-encoded representation of the underlying value.
//
//   - A Go interface is encoded as a FRED null if nil, otherwise it is
//     the recursively FRED-encoded representation of the underlying value.
//
//   - A Go [time.Time] is encoded as a FRED date-time with a UTC offset
//     and nanosecond precision, and [LocalDateTime], [LocalDate], and
//     [LocalTime] as the FRED value of the same name.
//     As FRED object names, they are FRED strings with the same text.
//     It fails with a [SemanticError] if the year is not from 0 to 9999
//     or if the UTC offset has seconds.
//
//   - A Go [Tag] is encoded as its value with the tag.
//     The zero Tag is encoded as a FRED null.
//
//   - A Go [time.Duration] currently has no default representation and
//     results in a [SemanticError].
//
//   - All other Go types (e.g., complex numbers, channels, and functions)
//     have no default representation and result in a [SemanticError].
//
// FRED cannot represent cyclic data structures and Marshal does not handle them.
func Marshal(in any, opts ...Options) (out []byte, err error) {
	enc := export.GetBufferedEncoder(opts...)
	defer export.PutBufferedEncoder(enc)
	xe := export.Encoder(enc)
	xe.Flags.Set(jsonflags.OmitTopLevelNewline | 1)
	err = marshalEncode(enc, in, &xe.Struct)

	return bytes.Clone(xe.Buf), err
}

// MarshalWrite serializes a Go value into an [io.Writer] according to the provided
// marshal and encode options (while ignoring unmarshal or decode options).
// It does not terminate the output with a newline.
// See [Marshal] for details about the conversion of a Go value into FRED.
func MarshalWrite(out io.Writer, in any, opts ...Options) (err error) {
	enc := export.GetStreamingEncoder(out, opts...)
	defer export.PutStreamingEncoder(enc)
	xe := export.Encoder(enc)
	xe.Flags.Set(jsonflags.OmitTopLevelNewline | 1)
	err = marshalEncode(enc, in, &xe.Struct)

	return err
}

// MarshalEncode serializes a Go value into an [fredtext.Encoder] according to
// the provided marshal or encode options (while ignoring unmarshal or decode options).
// The options provided take precedence over options already applied on
// the [fredtext.Encoder] and only apply for the duration of the marshal call.
//
// See [Marshal] for details about the conversion of a Go value into FRED.
func MarshalEncode(out *fredtext.Encoder, in any, opts ...Options) (err error) {
	xe := export.Encoder(out)
	if len(opts) > 0 {
		optsOriginal := xe.Struct
		defer func() { xe.Struct = optsOriginal }()
		xe.Struct.Join(opts...)
		if xe.Tokens.Last.NeedObjectName() {
			if optsOriginal.Flags.Get(jsonflags.AllowDuplicateNames) != xe.Struct.Flags.Get(jsonflags.AllowDuplicateNames) {
				return newMarshalErrorBefore(out, reflect.TypeOf(in), errChangingDuplicateNames)
			}
			if optsOriginal.Flags.Get(jsonflags.AllowInvalidUTF8) != xe.Struct.Flags.Get(jsonflags.AllowInvalidUTF8) {
				return newMarshalErrorBefore(out, reflect.TypeOf(in), errChangingInvalidUTF8)
			}
		}
		if xe.Struct.Flags.Has(jsonflags.AnyWhitespace) {
			if xe.Struct.Flags.Get(jsonflags.Multiline) {
				xe.Struct.InitializeMultiline()
			}
			if jsonopts.ChangedWhitespace(optsOriginal, xe.Struct) {
				return newMarshalErrorBefore(out, reflect.TypeOf(in), errChangingWhitespace)
			}
		}
	}
	err = marshalEncode(out, in, &xe.Struct)

	return err
}

func marshalEncode(out *fredtext.Encoder, in any, mo *jsonopts.Struct) (err error) {
	v := reflect.ValueOf(in)
	if !v.IsValid() || (v.Kind() == reflect.Pointer && v.IsNil()) {
		return out.WriteToken(fredtext.Null)
	}
	// Shallow copy non-pointer values to obtain an addressable value.
	// It is beneficial to performance to always pass pointers to avoid this.
	if v.Kind() != reflect.Pointer {
		v2 := reflect.New(v.Type())
		v2.Elem().Set(v)
		v = v2
	}
	va := addressableValue{v.Elem()} // dereferenced pointer is always addressable
	t := va.Type()

	// Lookup and call the marshal function for this type.
	marshal := lookupArshaler(t).marshal
	if mo.Marshalers != nil {
		marshal, _ = mo.Marshalers.(*Marshalers).lookup(marshal, t)
	}
	if err := marshal(out, va, mo); err != nil {
		if !mo.Flags.Get(jsonflags.AllowDuplicateNames) {
			export.Encoder(out).Tokens.InvalidateDisabledNamespaces()
		}
		return err
	}
	return nil
}

// Unmarshal decodes a []byte input into a Go value according to the provided
// unmarshal and decode options (while ignoring marshal or encode options).
// The input must be a single FRED value with optional whitespace interspersed.
// The output must be a non-nil pointer.
//
// Type-specific unmarshal functions and methods take precedence
// over the default representation of a value.
// Functions or methods that operate on *T are only called when decoding
// a value of type T (by taking its address) or a non-nil value of *T.
// Unmarshal ensures that a value is always addressable
// (by copying the value if necessary) so that
// these functions and methods can be consistently called.
// If a value must be shallow copied to call a pointer-receiver
// [Unmarshaler], [UnmarshalerFrom], or [encoding.TextUnmarshaler] method,
// then any mutations performed by the method are shallow copied back
// into the destination value.
//
// The input is decoded into the output according to the following rules:
//
//   - If any type-specific functions in a [WithUnmarshalers] option match
//     the value type, then those functions are called to decode the FRED
//     value. If all applicable functions return [errors.ErrUnsupported],
//     then the input is decoded according to subsequent rules.
//
//   - If the value type implements [UnmarshalerFrom],
//     then the UnmarshalFREDFrom method is called to decode the FRED value.
//     If the method returns [errors.ErrUnsupported],
//     then the input is decoded according to subsequent rules.
//
//   - If the value type implements [Unmarshaler],
//     then the UnmarshalFRED method is called to decode the FRED value.
//
//   - If the value type implements [encoding.TextUnmarshaler],
//     then the input is decoded as a FRED string and
//     the UnmarshalText method is called with the decoded string value.
//     This fails with a [SemanticError] if the input is not a FRED string.
//
//   - Otherwise, the FRED value is decoded according to the value's type
//     as described in detail below.
//
// A type that does not read the tag of a value ignores it:
// the rules below are about the value without its tags.
// Only [Tag], the Go interface types, [fredtext.Value], and types
// with their own UnmarshalFREDFrom or UnmarshalFRED method get the tag.
//
// Most Go types have a default FRED representation.
// A FRED null may be decoded into every supported Go value where
// it is equivalent to storing the zero value of the Go value.
// If the input FRED kind is not handled by the current Go value type,
// then this fails with a [SemanticError]. Unless otherwise specified,
// the decoded value replaces any pre-existing value.
//
// The representation of each type is as follows:
//
//   - A Go boolean is decoded from a FRED boolean (e.g., true or false).
//
//   - A Go string is decoded from a FRED string.
//
//   - A Go []byte or [N]byte is decoded from FRED bytes or from a FRED string
//     containing a binary value using Base 64 Encoding per RFC 4648, section 4.
//     When decoding into a non-nil []byte, the slice length is reset to zero
//     and the decoded input is appended to it.
//     When decoding into a [N]byte, the input must decode to exactly N bytes,
//     otherwise it fails with a [SemanticError].
//
//   - A Go integer or [math/big.Int] is decoded from a FRED number.
//     It must be decoded from a FRED string containing a FRED number
//     if [StringifyNumbers] is specified or decoding a FRED object name.
//     It fails with a [SemanticError] if the FRED number
//     has a fractional or exponent component.
//     It also fails if it overflows the representation of the Go integer type.
//
//   - A Go float is decoded from a FRED number.
//     It must be decoded from a FRED string containing a FRED number
//     if [StringifyNumbers] is specified or decoding a FRED object name.
//     It fails if it overflows the representation of the Go float type.
//     The FRED numbers nan, inf, and -inf are decoded as a NaN or ±Inf.
//
//   - A Go map is decoded from a FRED object,
//     where each FRED object name and value pair is recursively decoded
//     as the Go map key and value. Maps are not cleared.
//     If the Go map is nil, then a new map is allocated to decode into.
//     If the decoded key matches an existing Go map entry, the entry value
//     is reused by decoding the FRED object value into it, except for
//     an entry that comes from the same FRED object, which is replaced.
//
//   - A Go struct is decoded from a FRED object.
//     See the “FRED Representation of Go structs” section
//     in the package-level documentation for more details.
//
//   - A Go slice is decoded from a FRED array, where each FRED element
//     is recursively decoded and appended to the Go slice.
//     Before appending into a Go slice, a new slice is allocated if it is nil,
//     otherwise the slice length is reset to zero.
//
//   - A Go array is decoded from a FRED array, where each FRED array element
//     is recursively decoded as each corresponding Go array element.
//     Each Go array element is zeroed before decoding into it.
//     It fails with a [SemanticError] if the FRED array does not contain
//     the exact same number of elements as the Go array.
//
//   - A Go pointer is decoded based on the FRED kind and underlying Go type.
//     If the input is a FRED null, then this stores a nil pointer.
//     Otherwise, it allocates a new underlying value if the pointer is nil,
//     and recursively FRED decodes into the underlying value.
//
//   - A Go interface is decoded based on the FRED kind and underlying Go type.
//     If the input is a FRED null, then this stores a nil interface value.
//     Otherwise, a nil interface value of an empty interface type is initialized
//     with a zero Go bool, string, float64, map[string]any, or []any if the
//     input is a FRED boolean, string, number, object, or array, respectively.
//     For the other FRED values, it is initialized with a zero []byte for bytes,
//     [time.Time], [LocalDateTime], [LocalDate], or [LocalTime] for a date,
//     [Tag] for a value with a tag, and *[math/big.Int] for a number without fraction
//     or exponent that a float64 cannot represent exactly.
//     If the interface value is still nil, then this fails with a [SemanticError]
//     since decoding could not determine an appropriate Go type to decode into.
//     For example, unmarshaling into a nil io.Reader fails since
//     there is no concrete type to populate the interface value with.
//     Otherwise an underlying value exists and it recursively decodes
//     the FRED input into it.
//
//   - A Go [time.Time] is decoded from a FRED date-time with a UTC offset, and
//     [LocalDateTime], [LocalDate], and [LocalTime] from the FRED value of
//     the same name. All are also decoded from a FRED string with the same text.
//     It fails with a [SemanticError] if the time has more precision than
//     nanoseconds, or if a time.Time has the second 60.
//
//   - A Go [Tag] is decoded from a value with a tag. The value is decoded
//     into the Value field. It fails with a [SemanticError]
//     if the value has no tag and is not null.
//
//   - A Go [time.Duration] currently has no default representation and
//     results in a [SemanticError].
//
//   - All other Go types (e.g., complex numbers, channels, and functions)
//     have no default representation and result in a [SemanticError].
//
// In general, unmarshaling follows merge semantics (similar to RFC 7396)
// where the decoded Go value replaces the destination value
// for any FRED kind other than an object.
// For FRED objects, the input object is merged into the destination value
// where matching object members recursively apply merge semantics.
// A member that replaces another in the same input does not merge with it.
func Unmarshal(in []byte, out any, opts ...Options) (err error) {
	dec := export.GetBufferedDecoder(in, opts...)
	defer export.PutBufferedDecoder(dec)
	xd := export.Decoder(dec)
	err = unmarshalDecode(dec, out, &xd.Struct, true)

	return err
}

// UnmarshalRead deserializes a Go value from an [io.Reader] according to the
// provided unmarshal and decode options (while ignoring marshal or encode options).
// The input must be a single FRED value with optional whitespace interspersed.
// It consumes the entirety of [io.Reader] until [io.EOF] is encountered,
// without reporting an error for EOF. The output must be a non-nil pointer.
// See [Unmarshal] for details about the conversion of FRED into a Go value.
func UnmarshalRead(in io.Reader, out any, opts ...Options) (err error) {
	dec := export.GetStreamingDecoder(in, opts...)
	defer export.PutStreamingDecoder(dec)
	xd := export.Decoder(dec)
	err = unmarshalDecode(dec, out, &xd.Struct, true)

	return err
}

// UnmarshalDecode deserializes a Go value from a [fredtext.Decoder] according to
// the provided unmarshal or decode options (while ignoring marshal or encode options).
// The options provided take precedence over options already applied on
// the [fredtext.Decoder] and only apply for the duration of the unmarshal call.
//
// The input may be a stream of zero or more FRED values.
// UnmarshalDecode unmarshals only the next FRED value in the stream.
// If there are no more top-level FRED values, it reports [io.EOF].
// The output must be a non-nil pointer.
// See [Unmarshal] for details about the conversion of FRED into a Go value.
func UnmarshalDecode(in *fredtext.Decoder, out any, opts ...Options) (err error) {
	xd := export.Decoder(in)

	if len(opts) > 0 {
		optsOriginal := xd.Struct
		defer func() { xd.Struct = optsOriginal }()
		xd.Struct.Join(opts...)
		if xd.Tokens.Last.NeedObjectName() {
			if optsOriginal.Flags.Get(jsonflags.AllowDuplicateNames) != xd.Struct.Flags.Get(jsonflags.AllowDuplicateNames) {
				return newUnmarshalErrorBefore(in, reflect.TypeOf(out), errChangingDuplicateNames)
			}
			if optsOriginal.Flags.Get(jsonflags.AllowInvalidUTF8) != xd.Struct.Flags.Get(jsonflags.AllowInvalidUTF8) {
				return newUnmarshalErrorBefore(in, reflect.TypeOf(out), errChangingInvalidUTF8)
			}
		}
	}
	err = unmarshalDecode(in, out, &xd.Struct, false)

	return err
}

func unmarshalDecode(in *fredtext.Decoder, out any, uo *jsonopts.Struct, last bool) (err error) {
	v := reflect.ValueOf(out)
	if v.Kind() != reflect.Pointer || v.IsNil() {
		return &SemanticError{action: "unmarshal", GoType: reflect.TypeOf(out), Err: internal.ErrNonNilReference}
	}
	va := addressableValue{v.Elem()} // dereferenced pointer is always addressable
	t := va.Type()

	// Lookup and call the unmarshal function for this type.
	unmarshal := lookupArshaler(t).unmarshal
	if uo.Unmarshalers != nil {
		unmarshal, _ = uo.Unmarshalers.(*Unmarshalers).lookup(unmarshal, t)
	}
	if err := unmarshal(in, va, uo); err != nil {
		if !uo.Flags.Get(jsonflags.AllowDuplicateNames) {
			export.Decoder(in).Tokens.InvalidateDisabledNamespaces()
		}
		if err == io.EOF && last {
			offset := in.InputOffset() + int64(len(in.UnreadBuffer()))
			return &fredtext.SyntacticError{ByteOffset: offset, Err: io.ErrUnexpectedEOF}
		}
		return err
	}
	if last {
		return export.Decoder(in).CheckEOF()
	}
	return nil
}

// addressableValue is a reflect.Value that is guaranteed to be addressable
// such that calling the Addr and Set methods do not panic.
//
// There is no compile magic that enforces this property,
// but rather the need to construct this type makes it easier to examine each
// construction site to ensure that this property is upheld.
type addressableValue struct {
	reflect.Value
}

// newAddressableValue constructs a new addressable value of type t.
func newAddressableValue(t reflect.Type) addressableValue {
	return addressableValue{reflect.New(t).Elem()}
}

// TODO: Remove *jsonopts.Struct argument from [marshaler] and [unmarshaler].
// This can be directly accessed on the encoder or decoder.

// All marshal and unmarshal behavior is implemented using these signatures.
// The *jsonopts.Struct argument is guaranteed to be identical to or at least
// a strict super-set of the options in Encoder.Struct or Decoder.Struct.
// It is identical for Marshal, Unmarshal, MarshalWrite, and UnmarshalRead.
// It is a super-set for MarshalEncode and UnmarshalDecode.
type (
	marshaler   = func(*fredtext.Encoder, addressableValue, *jsonopts.Struct) error
	unmarshaler = func(*fredtext.Decoder, addressableValue, *jsonopts.Struct) error
)

type arshaler struct {
	marshal    marshaler
	unmarshal  unmarshaler
	nonDefault bool
}

var lookupArshalerCache sync.Map // map[reflect.Type]*arshaler

func lookupArshaler(t reflect.Type) *arshaler {
	if v, ok := lookupArshalerCache.Load(t); ok {
		return v.(*arshaler)
	}

	fncs := makeDefaultArshaler(t)
	fncs = makeMethodArshaler(fncs, t)
	fncs = makeTimeArshaler(fncs, t)
	fncs = makeFREDArshaler(fncs, t)

	// Use the last stored so that duplicate arshalers can be garbage collected.
	v, _ := lookupArshalerCache.LoadOrStore(t, fncs)
	return v.(*arshaler)
}

var stringsPools = &sync.Pool{New: func() any { return new(stringSlice) }}

type stringSlice []string

// getStrings returns a non-nil pointer to a slice with length n.
func getStrings(n int) *stringSlice {
	s := stringsPools.Get().(*stringSlice)
	if cap(*s) < n {
		*s = make([]string, n)
	}
	*s = (*s)[:n]
	return s
}

func putStrings(s *stringSlice) {
	if cap(*s) > 1<<10 {
		*s = nil // avoid pinning arbitrarily large amounts of memory
	}
	clear(*s) // avoid pinning a reference to each string
	stringsPools.Put(s)
}
