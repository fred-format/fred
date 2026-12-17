// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred

import (
	"encoding"
	"errors"
	"fmt"
	"math/big"
	"reflect"
	"slices"
	"strconv"
	"time"

	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/jsonflags"
	"github.com/fred-format/fred/fred-go/internal/jsonopts"
	"github.com/fred-format/fred/fred-go/internal/jsonwire"
)

var (
	tagType           = reflect.TypeFor[Tag]()
	bigIntType        = reflect.TypeFor[big.Int]()
	bigIntPointerType = reflect.TypeFor[*big.Int]()
	localDateType     = reflect.TypeFor[LocalDate]()
	localTimeType     = reflect.TypeFor[LocalTime]()
	localDateTimeType = reflect.TypeFor[LocalDateTime]()

	// anyTypes are the types of the values in an any value.
	anyTypes = []reflect.Type{
		anyType, boolType, stringType, float64Type, mapStringAnyType, sliceAnyType,
		bytesType, bigIntType, tagType, timeTimeType, localDateType, localTimeType, localDateTimeType,
	}
)

var (
	errNoTag         = errors.New("value has no tag")
	errEmptyTag      = errors.New("tag without a name")
	errMetaNotObject = errors.New("metadata must be a FRED object")
	errOffsetSeconds = errors.New("UTC offset has seconds")
	errNoOffset      = errors.New("not a date-time with a UTC offset")
	errLeapSecond    = errors.New("leap second")
	errPrecision     = errors.New("more precision than nanoseconds")
)

// Tag is a tagged value, such as `Circle (unit="cm") {"r": 1}`.
//
// Unmarshaling into an any value produces a Tag for every tagged value. Types
// other than any and Tag ignore the tags, except for those with a custom
// unmarshaler, which may call [ReadTag] to choose what to do by the tag.
//
// A FRED null unmarshals as the zero Tag, and the reverse.
// Any other value without a tag is an error.
type Tag struct {
	// Name is the name of the tag.
	Name string
	// Meta is the metadata. It is nil if there is none.
	Meta map[string]any
	// Value is the value after the tag. It may have another tag,
	// and is nil for a tag with no value, such as `.None`.
	Value any
}

// MarshalFREDTo implements [MarshalerTo].
func (t Tag) MarshalFREDTo(enc *fredtext.Encoder) error {
	if t.Name == "" {
		if t.Meta != nil || t.Value != nil {
			return errEmptyTag
		}
		return enc.WriteToken(fredtext.Null)
	}
	if err := WriteTag(enc, t.Name, t.Meta); err != nil {
		return err
	}
	return MarshalEncode(enc, &t.Value)
}

// UnmarshalFREDFrom implements [UnmarshalerFrom].
// The tag replaces the previous name and metadata. The value follows the rules
// of an any value: it merges into a previous one that is not nil.
func (t *Tag) UnmarshalFREDFrom(dec *fredtext.Decoder) error {
	switch dec.PeekKind() {
	case '@':
	case 'n':
		*t = Tag{}
		_, err := dec.ReadToken()
		return err
	default:
		if err := dec.SkipValue(); err != nil {
			return err
		}
		return newUnmarshalErrorAfter(dec, tagType, errNoTag)
	}
	var meta map[string]any
	name, err := ReadTag(dec, &meta)
	if err != nil {
		return err
	}
	if len(meta) == 0 {
		meta = nil
	}
	t.Name, t.Meta = name, meta
	return UnmarshalDecode(dec, &t.Value)
}

// ReadTag reads the tag of the next value, which the caller must read next.
// It returns an empty name if the value has no tag.
//
// The metadata is unmarshaled into meta, which must be a pointer to a struct
// or map, or nil to ignore it. It is left unchanged if there is no metadata.
//
// A value may have several tags, and each call reads one.
// The value of a nullary tag, such as `.None`, is null.
//
// It lets an [UnmarshalerFrom] or [UnmarshalFromFunc] select
// a concrete type by the tag.
func ReadTag(dec *fredtext.Decoder, meta any) (name string, err error) {
	if dec.PeekKind() != '@' {
		return "", nil // reading the value returns any error
	}
	tok, err := dec.ReadToken()
	if err != nil {
		return "", err
	}
	name = tok.String()
	xd := export.Decoder(dec)
	if meta == nil {
		return name, xd.SkipMeta()
	}
	if dec.PeekKind() != '(' {
		return name, nil
	}
	metaObject := xd.MetaObject
	xd.MetaObject = xd.Tokens.Depth()
	err = UnmarshalDecode(dec, meta)
	xd.MetaObject = metaObject
	return name, err
}

// WriteTag writes a tag for the next value, which the caller must write next.
// Writing a null after the tag produces a nullary tag, such as `.None`.
//
// The metadata is a struct or a map, or any other value that marshals as a
// FRED object. It is omitted if it is nil or has no members.
func WriteTag(enc *fredtext.Encoder, name string, meta any) error {
	if err := enc.WriteToken(fredtext.Tag(name)); err != nil {
		return err
	}
	if meta, ok := meta.(map[string]any); ok {
		if len(meta) == 0 {
			return nil
		}
		return writeMeta(enc, meta)
	}
	if v := reflect.ValueOf(meta); !v.IsValid() || v.Kind() == reflect.Pointer && v.IsNil() {
		return nil
	}

	// Marshal it as a FRED object, and then copy the members.
	enc2 := export.GetBufferedEncoder(enc.Options())
	defer export.PutBufferedEncoder(enc2)
	xe2 := export.Encoder(enc2)
	xe2.Flags.Set(jsonflags.OmitTopLevelNewline | 1)
	xe2.Tokens.SetBaseNesting(export.Encoder(enc).Tokens.Nesting())
	if err := marshalEncode(enc2, meta, &xe2.Struct); err != nil {
		return collapseSemanticErrors(newMarshalErrorBefore(enc, reflect.TypeOf(meta), err))
	}
	dec := export.GetBufferedDecoder(xe2.Buf, enc.Options())
	defer export.PutBufferedDecoder(dec)
	switch tok, err := dec.ReadToken(); {
	case err != nil:
		return err
	case tok.Kind() == 'n':
		return nil
	case tok.Kind() != '{':
		return newMarshalErrorBefore(enc, reflect.TypeOf(meta), errMetaNotObject)
	}
	if err := enc.WriteToken(fredtext.BeginMeta); err != nil {
		return err
	}
	for dec.PeekKind() != '}' {
		val, err := dec.ReadValue() // either a name or a value
		if err != nil {
			return err
		}
		if err := enc.WriteValue(val); err != nil {
			return err
		}
	}
	return enc.WriteToken(fredtext.EndMeta)
}

// writeMeta writes metadata that is not empty.
func writeMeta(enc *fredtext.Encoder, meta map[string]any) error {
	if err := enc.WriteToken(fredtext.BeginMeta); err != nil {
		return err
	}
	names := make([]string, 0, len(meta))
	for name := range meta {
		names = append(names, name)
	}
	if v, _ := GetOption(enc.Options(), Deterministic); v {
		slices.Sort(names)
	}
	for _, name := range names {
		if err := enc.WriteToken(fredtext.String(name)); err != nil {
			return err
		}
		val := meta[name]
		if err := MarshalEncode(enc, &val); err != nil {
			return err
		}
	}
	return enc.WriteToken(fredtext.EndMeta)
}

// unmarshalTagAny is equivalent to calling Tag.UnmarshalFREDFrom.
func unmarshalTagAny(dec *fredtext.Decoder, uo *jsonopts.Struct) (tag Tag, err error) {
	tok, err := dec.ReadToken()
	if err != nil {
		return tag, err
	}
	tag.Name = tok.String()
	if dec.PeekKind() == '(' {
		xd := export.Decoder(dec)
		metaObject := xd.MetaObject
		xd.MetaObject = xd.Tokens.Depth()
		meta, err := unmarshalObjectAny(dec, uo)
		xd.MetaObject = metaObject
		if len(meta) > 0 {
			tag.Meta = meta
		}
		if err != nil {
			return tag, err
		}
	}
	tag.Value, err = unmarshalValueAny(dec, uo)
	return tag, err
}

// seesTags reports whether unmarshaling into type t handles tags,
// instead of ignoring them.
func seesTags(t reflect.Type) bool {
	for t.Kind() == reflect.Pointer {
		t = t.Elem()
	}
	return t.Kind() == reflect.Interface || implementsAny(t, unmarshalerFromType, unmarshalerType)
}

// functionSeesTags is like seesTags for the functions of [WithUnmarshalers].
func functionSeesTags(uo *jsonopts.Struct, t reflect.Type) bool {
	if uo.Unmarshalers == nil {
		return false
	}
	for {
		_, ok := uo.Unmarshalers.(*Unmarshalers).lookup(lookupArshaler(t).unmarshal, t)
		if ok || t.Kind() != reflect.Pointer {
			return ok
		}
		t = t.Elem()
	}
}

// literalKind is the kind of a value with its own syntax in FRED,
// which must be a string as an object name.
func literalKind(isName bool, k fredtext.Kind) fredtext.Kind {
	if isName {
		return '"'
	}
	return k
}

// parseUint parses a number or a string with a JSON number.
func parseUint(val []byte, k fredtext.Kind) (n uint64, ok bool) {
	n, ok = jsonwire.ParseUint(val)
	if !ok && n == 0 && k == '0' {
		n, ok = jsonwire.ParseUint(jsonwire.NormalizeNumber(val))
	}
	return n, ok
}

// isLongInteger reports whether val is an integer with so many digits
// that a float64 may not be able to hold it.
func isLongInteger(val []byte) bool {
	if len(val) < len("9007199254740993") { // 1<<53 + 1, also in hexadecimal
		return false
	}
	if val[0] == '0' {
		return val[1] == 'x' || val[1] == 'o' || val[1] == 'b'
	}
	for _, c := range val {
		if c == '.' || c == 'e' || c == 'E' {
			return false
		}
	}
	return true
}

// parseNumberAny parses a number for an any value: a float64,
// or a *big.Int for an integer that a float64 cannot hold.
func parseNumberAny(val []byte) (any, error) {
	isLong := isLongInteger(val)
	val = jsonwire.NormalizeNumber(val)
	if isLong {
		if i, ok := new(big.Int).SetString(string(val), 10); ok {
			if f, acc := i.Float64(); acc != big.Exact {
				return i, nil
			} else {
				return f, nil
			}
		}
	}
	f, err := strconv.ParseFloat(string(val), 64)
	if err != nil {
		return 0.0, errors.Unwrap(err) // like v2, which leaves a float64
	}
	return f, nil
}

func unmarshalNumberAny(dec *fredtext.Decoder, val []byte) (any, error) {
	v, err := parseNumberAny(val)
	if err != nil {
		return v, newUnmarshalErrorAfterWithValue(dec, float64Type, err)
	}
	return v, nil
}

// scalarTypeAny returns the type for the next value in an any value,
// where k is its kind: a number, date or bytes.
func scalarTypeAny(dec *fredtext.Decoder, k fredtext.Kind) (reflect.Type, error) {
	if k == '#' {
		return bytesType, nil
	}
	val, err := export.Decoder(dec).PeekScalar()
	if err != nil {
		return nil, err
	}
	if k == '0' {
		if v, _ := parseNumberAny(val); reflect.TypeOf(v) == bigIntPointerType {
			return bigIntPointerType, nil
		}
		return float64Type, nil
	}
	switch dt, _, _ := jsonwire.ConsumeDateTime(val); {
	case dt.HasOffset:
		return timeTimeType, nil
	case !dt.HasTime:
		return localDateType, nil
	case !dt.HasDate:
		return localTimeType, nil
	default:
		return localDateTimeType, nil
	}
}

// LocalDate is a date without a time zone, such as 2026-12-17.
// The zero value is not a valid date.
type LocalDate struct {
	Year  int // from 0 to 9999
	Month time.Month
	Day   int
}

// LocalTime is a time of day without a date or time zone, such as 12:30:00.5.
// Second may be 60, for a leap second.
type LocalTime struct {
	Hour, Minute, Second, Nanosecond int
}

// LocalDateTime is a date and time without a time zone,
// such as 2026-12-17T12:30:00.
type LocalDateTime struct {
	Date LocalDate
	Time LocalTime
}

// LocalDateTimeOf returns the date and time of t in its location.
func LocalDateTimeOf(t time.Time) LocalDateTime {
	var v LocalDateTime
	v.Date.Year, v.Date.Month, v.Date.Day = t.Date()
	v.Time.Hour, v.Time.Minute, v.Time.Second = t.Clock()
	v.Time.Nanosecond = t.Nanosecond()
	return v
}

// In returns the instant of v in a location, by the rules of [time.Date].
// Those normalize a leap second to the next minute.
func (v LocalDateTime) In(loc *time.Location) time.Time {
	d, t := v.Date, v.Time
	return time.Date(d.Year, d.Month, d.Day, t.Hour, t.Minute, t.Second, t.Nanosecond, loc)
}

func (v LocalDate) append(b []byte) []byte {
	return fmt.Appendf(b, "%04d-%02d-%02d", v.Year, int(v.Month), v.Day)
}

func (v LocalTime) append(b []byte) []byte {
	b = fmt.Appendf(b, "%02d:%02d:%02d", v.Hour, v.Minute, v.Second)
	switch {
	case v.Nanosecond < 0 || v.Nanosecond >= 1e9:
		b = fmt.Appendf(b, "%+dns", v.Nanosecond) // not valid FRED
	case v.Nanosecond > 0:
		b = fmt.Appendf(b, ".%09d", v.Nanosecond)
		for b[len(b)-1] == '0' {
			b = b[:len(b)-1]
		}
	}
	return b
}

func (v LocalDateTime) append(b []byte) []byte {
	return v.Time.append(append(v.Date.append(b), 'T'))
}

// String returns the date as FRED writes it.
func (v LocalDate) String() string { return string(v.append(nil)) }

// String returns the time as FRED writes it.
func (v LocalTime) String() string { return string(v.append(nil)) }

// String returns the date and time as FRED writes it.
func (v LocalDateTime) String() string { return string(v.append(nil)) }

// AppendText implements [encoding.TextAppender].
// It fails if the date does not exist.
func (v LocalDate) AppendText(b []byte) ([]byte, error) { return appendLocal(b, v.append(nil)) }

// AppendText implements [encoding.TextAppender].
// It fails if the time does not exist.
func (v LocalTime) AppendText(b []byte) ([]byte, error) { return appendLocal(b, v.append(nil)) }

// AppendText implements [encoding.TextAppender].
// It fails if the date or time does not exist.
func (v LocalDateTime) AppendText(b []byte) ([]byte, error) { return appendLocal(b, v.append(nil)) }

// MarshalText implements [encoding.TextMarshaler].
func (v LocalDate) MarshalText() ([]byte, error) { return v.AppendText(nil) }

// MarshalText implements [encoding.TextMarshaler].
func (v LocalTime) MarshalText() ([]byte, error) { return v.AppendText(nil) }

// MarshalText implements [encoding.TextMarshaler].
func (v LocalDateTime) MarshalText() ([]byte, error) { return v.AppendText(nil) }

// UnmarshalText implements [encoding.TextUnmarshaler].
func (v *LocalDate) UnmarshalText(b []byte) error {
	dt, err := parseDateTime(b)
	if err != nil {
		return err
	}
	if !dt.HasDate || dt.HasTime {
		return fmt.Errorf("%q is not a date", b)
	}
	*v = LocalDate{dt.Year, time.Month(dt.Month), dt.Day}
	return nil
}

// UnmarshalText implements [encoding.TextUnmarshaler].
// More precision than nanoseconds is an error.
func (v *LocalTime) UnmarshalText(b []byte) error {
	dt, err := parseDateTime(b)
	if err != nil {
		return err
	}
	if dt.HasDate || !dt.HasTime {
		return fmt.Errorf("%q is not a time of day", b)
	}
	ns, err := parseNanoseconds(dt.Fraction)
	if err != nil {
		return err
	}
	*v = LocalTime{dt.Hour, dt.Minute, dt.Second, ns}
	return nil
}

// UnmarshalText implements [encoding.TextUnmarshaler].
// More precision than nanoseconds is an error.
func (v *LocalDateTime) UnmarshalText(b []byte) error {
	dt, err := parseDateTime(b)
	if err != nil {
		return err
	}
	if !dt.HasDate || !dt.HasTime || dt.HasOffset {
		return fmt.Errorf("%q is not a local date-time", b)
	}
	ns, err := parseNanoseconds(dt.Fraction)
	if err != nil {
		return err
	}
	*v = LocalDateTime{
		LocalDate{dt.Year, time.Month(dt.Month), dt.Day},
		LocalTime{dt.Hour, dt.Minute, dt.Second, ns},
	}
	return nil
}

// appendLocal appends a date or time if it is valid.
func appendLocal(b, text []byte) ([]byte, error) {
	if _, err := parseDateTime(text); err != nil {
		return b, fmt.Errorf("invalid date or time %s", text)
	}
	return append(b, text...), nil
}

func parseDateTime(b []byte) (jsonwire.DateTime, error) {
	dt, n, err := jsonwire.ConsumeDateTime(b)
	if err == nil && n != len(b) {
		err = jsonwire.NewInvalidCharacterError(b[n:], "after date or time")
	}
	return dt, toUnexpectedEOF(err)
}

// parseNanoseconds parses the digits of a fraction of a second.
func parseNanoseconds(digits []byte) (ns int, err error) {
	for i, c := range digits {
		switch {
		case i < len("123456789"):
			ns = 10*ns + int(c-'0')
		case c != '0':
			return 0, errPrecision
		}
	}
	for i := len(digits); i < len("123456789"); i++ {
		ns *= 10
	}
	return ns, nil
}

// parseOffsetDateTime parses a valid date literal as a [time.Time].
func parseOffsetDateTime(val []byte) (t time.Time, err error) {
	dt, err := parseDateTime(val)
	switch {
	case err != nil:
		return t, err
	case !dt.HasOffset:
		return t, errNoOffset
	case dt.Second == 60:
		return t, errLeapSecond
	}
	ns, err := parseNanoseconds(dt.Fraction)
	if err != nil {
		return t, err
	}
	loc := time.UTC
	if dt.Offset != 0 {
		loc = time.FixedZone("", dt.Offset*60)
	}
	return time.Date(dt.Year, time.Month(dt.Month), dt.Day, dt.Hour, dt.Minute, dt.Second, ns, loc), nil
}

// parseDateAny parses a date literal for an any value.
func parseDateAny(val []byte) (any, error) {
	dt, err := parseDateTime(val)
	switch {
	case err != nil:
		return nil, err
	case dt.HasOffset:
		return parseOffsetDateTime(val)
	case !dt.HasTime:
		var v LocalDate
		err = v.UnmarshalText(val)
		return v, err
	case !dt.HasDate:
		var v LocalTime
		err = v.UnmarshalText(val)
		return v, err
	default:
		var v LocalDateTime
		err = v.UnmarshalText(val)
		return v, err
	}
}

// makeFREDArshaler handles the types that stand for values that JSON lacks.
func makeFREDArshaler(fncs *arshaler, t reflect.Type) *arshaler {
	switch t {
	case localDateType, localTimeType, localDateTimeType:
		return makeLocalArshaler(t)
	case bigIntType:
		return makeBigIntArshaler(t)
	}
	return fncs
}

// checkTagFlags rejects the options of struct tags for a type without any.
func checkTagFlags(c coder, t reflect.Type, o *jsonopts.Struct) error {
	if o.Flags.Has(jsonflags.TagFlags) {
		if o.Flags.Get(jsonflags.StringTag) {
			if enc, ok := c.(*fredtext.Encoder); ok {
				return newMarshalErrorBefore(enc, t, errInvalidStringTag)
			}
			return newUnmarshalErrorBefore(c.(*fredtext.Decoder), t, errInvalidStringTag)
		}
		if o.Flags.Has(jsonflags.FormatTag) {
			return newInvalidFormatError(c, t)
		}
	}
	return nil
}

// makeLocalArshaler uses the text methods of the type, but writes a date
// literal instead of a string.
func makeLocalArshaler(t reflect.Type) *arshaler {
	var fncs arshaler
	fncs.nonDefault = true
	fncs.marshal = func(enc *fredtext.Encoder, va addressableValue, mo *jsonopts.Struct) error {
		if err := checkTagFlags(enc, t, mo); err != nil {
			return err
		}
		xe := export.Encoder(enc)
		appender, _ := reflect.TypeAssert[encoding.TextAppender](va.Addr())
		k := literalKind(xe.Tokens.Last.NeedObjectName(), 'd')
		if err := xe.AppendRaw(k, true, appender.AppendText); err != nil {
			if !isSyntacticError(err) && !export.IsIOError(err) {
				err = newMarshalErrorBefore(enc, t, err)
			}
			return err
		}
		return nil
	}
	fncs.unmarshal = func(dec *fredtext.Decoder, va addressableValue, uo *jsonopts.Struct) error {
		if err := checkTagFlags(dec, t, uo); err != nil {
			return err
		}
		var flags jsonwire.ValueFlags
		val, k, err := export.Decoder(dec).ReadUntagged(&flags)
		if err != nil {
			return err
		}
		switch k {
		case 'n':
			va.SetZero()
			return nil
		case '"', 'd':
			if k == '"' {
				val = jsonwire.UnquoteMayCopy(val, flags.IsVerbatim())
			}
			unmarshaler, _ := reflect.TypeAssert[encoding.TextUnmarshaler](va.Addr())
			if err := unmarshaler.UnmarshalText(val); err != nil {
				return newUnmarshalErrorAfter(dec, t, err)
			}
			return nil
		}
		return newUnmarshalErrorAfter(dec, t, nil)
	}
	return &fncs
}

// makeBigIntArshaler represents a [big.Int] as the other integers,
// instead of calling its text methods, which produce a string.
func makeBigIntArshaler(t reflect.Type) *arshaler {
	var fncs arshaler
	fncs.nonDefault = true
	fncs.marshal = func(enc *fredtext.Encoder, va addressableValue, mo *jsonopts.Struct) error {
		if mo.Flags.Has(jsonflags.FormatTag) {
			return newInvalidFormatError(enc, t)
		}
		xe := export.Encoder(enc)
		i, _ := reflect.TypeAssert[*big.Int](va.Addr())
		k := stringOrNumberKind(xe.Tokens.Last.NeedObjectName() || mo.Flags.Get(jsonflags.StringifyNumbers|jsonflags.StringTag))
		return xe.AppendRaw(k, true, func(b []byte) ([]byte, error) {
			return i.Append(b, 10), nil
		})
	}
	fncs.unmarshal = func(dec *fredtext.Decoder, va addressableValue, uo *jsonopts.Struct) error {
		if uo.Flags.Has(jsonflags.FormatTag) {
			return newInvalidFormatError(dec, t)
		}
		xd := export.Decoder(dec)
		stringify := xd.Tokens.Last.NeedObjectName() || uo.Flags.Get(jsonflags.StringifyNumbers|jsonflags.StringTag)
		i, _ := reflect.TypeAssert[*big.Int](va.Addr())
		var flags jsonwire.ValueFlags
		val, k, err := xd.ReadUntagged(&flags)
		if err != nil {
			return err
		}
		switch {
		case k == 'n':
			i.SetInt64(0)
			return nil
		case k == '"' && stringify:
			val = jsonwire.UnquoteMayCopy(val, flags.IsVerbatim())
			if n, err := jsonwire.ConsumeNumber(val); n != len(val) || err != nil {
				return newUnmarshalErrorAfterWithValue(dec, t, strconv.ErrSyntax)
			}
		case k == '0' && !stringify:
			val = jsonwire.NormalizeNumber(val)
		default:
			return newUnmarshalErrorAfter(dec, t, nil)
		}
		if i2, ok := new(big.Int).SetString(string(val), 10); ok {
			i.Set(i2)
			return nil
		}
		return newUnmarshalErrorAfterWithValue(dec, t, strconv.ErrSyntax)
	}
	return &fncs
}
