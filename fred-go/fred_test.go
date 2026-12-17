// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"errors"
	"fmt"
	"math"
	"math/big"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
)

type (
	shape  interface{ area() float64 }
	circle struct {
		R float64 `fred:"r"`
	}
	square struct {
		Side float64 `fred:"side"`
	}
	unit struct {
		Unit string `fred:"unit,omitempty"`
	}
	// length reads its unit from the tag.
	length struct {
		cm float64
	}
	withAny struct {
		X any
	}
	withRest struct {
		A    int
		Rest fredtext.Value `fred:",embed"`
	}
	withRestMap struct {
		A    int
		Rest map[string]int `fred:",embed"`
	}
)

func (c circle) area() float64 { return math.Pi * c.R * c.R }
func (s square) area() float64 { return s.Side * s.Side }

func (l length) MarshalFREDTo(enc *fredtext.Encoder) error {
	if err := fred.WriteTag(enc, "Length", unit{"cm"}); err != nil {
		return err
	}
	return fred.MarshalEncode(enc, l.cm)
}

func (l *length) UnmarshalFREDFrom(dec *fredtext.Decoder) error {
	u := unit{"cm"}
	if _, err := fred.ReadTag(dec, &u); err != nil {
		return err
	}
	if err := fred.UnmarshalDecode(dec, &l.cm); err != nil {
		return err
	}
	if u.Unit == "m" {
		l.cm *= 100
	}
	return nil
}

func unmarshalShape(dec *fredtext.Decoder, s *shape) error {
	name, err := fred.ReadTag(dec, nil)
	if err != nil {
		return err
	}
	switch name {
	case "Circle":
		var c circle
		err = fred.UnmarshalDecode(dec, &c)
		*s = c
	case "Square":
		var q square
		err = fred.UnmarshalDecode(dec, &q)
		*s = q
	default:
		return fmt.Errorf("unknown shape %q", name)
	}
	return err
}

func ptr[T any](v T) *T { return &v }

func bigInt(s string) *big.Int {
	i, ok := new(big.Int).SetString(s, 0)
	if !ok {
		panic(s)
	}
	return i
}

func TestUnmarshalFRED(t *testing.T) {
	duplicates := []fred.Options{fredtext.AllowDuplicateNames(true)}
	shapes := []fred.Options{fred.WithUnmarshalers(fred.UnmarshalFromFunc(unmarshalShape))}
	utc := time.Date(2026, 12, 17, 12, 30, 0, 0, time.UTC)
	tests := []struct {
		name    string
		in      string
		opts    []fred.Options
		into    any // pointer to the initial value
		want    any
		wantErr string
	}{
		// Tags.
		{name: "Tag/Any", in: `Some 3`, into: new(any), want: fred.Tag{Name: "Some", Value: 3.0}},
		{name: "Tag/AnyMeta", in: `Some (a=1, b=.None) [3]`, into: new(any), want: fred.Tag{
			Name: "Some", Meta: map[string]any{"a": 1.0, "b": fred.Tag{Name: "None"}}, Value: []any{3.0}}},
		{name: "Tag/AnyEmptyMeta", in: `Some () 3`, into: new(any), want: fred.Tag{Name: "Some", Value: 3.0}},
		{name: "Tag/AnyNested", in: `A B 3`, into: new(any), want: fred.Tag{Name: "A", Value: fred.Tag{Name: "B", Value: 3.0}}},
		{name: "Tag/AnyNullary", in: `[.None .Some(a=1)]`, into: new(any), want: []any{
			fred.Tag{Name: "None"}, fred.Tag{Name: "Some", Meta: map[string]any{"a": 1.0}}}},
		{name: "Tag/Tag", in: `Some (a=1) 3`, into: &fred.Tag{Name: "Old", Meta: map[string]any{"b": 2}},
			want: fred.Tag{Name: "Some", Meta: map[string]any{"a": 1.0}, Value: 3.0}},
		{name: "Tag/TagTypedValue", in: `Some {"r":3}`, into: &fred.Tag{Value: new(circle)},
			want: fred.Tag{Name: "Some", Value: &circle{3}}},
		{name: "Tag/TagNull", in: `null`, into: &fred.Tag{Name: "Old"}, want: fred.Tag{}},
		{name: "Tag/TagUntagged", in: ` {"a":1}`, into: new(fred.Tag), want: fred.Tag{}, wantErr: "value has no tag"},
		{name: "Tag/Int", in: `Some 3`, into: new(int), want: 3},
		{name: "Tag/IntMeta", in: `A (x={"y":[1 2]}) B (x=1) 3`, into: new(int), want: 3},
		{name: "Tag/IntNullary", in: `.None`, into: ptr(3), want: 0},
		{name: "Tag/Bool", in: `Some true`, into: new(bool), want: true},
		{name: "Tag/String", in: `Some "x"`, into: new(string), want: "x"},
		{name: "Tag/Slice", in: `Some [A 1 B 2]`, into: new([]int), want: []int{1, 2}},
		{name: "Tag/Array", in: `Some [A 1 B 2]`, into: new([2]int), want: [2]int{1, 2}},
		{name: "Tag/Map", in: `Some {a: A 1}`, into: new(map[string]int), want: map[string]int{"a": 1}},
		{name: "Tag/Struct", in: `Some {r: A 1}`, into: new(circle), want: circle{1}},
		{name: "Tag/Time", in: `At (x=1) 2026-12-17T12:30:00Z`, into: new(time.Time), want: utc},
		{name: "Tag/StringOption", in: `{N: Some (a=1) "3"}`, into: new(struct {
			N int `fred:",string"`
		}), want: struct {
			N int `fred:",string"`
		}{3}},
		{name: "Tag/Pointer", in: `Some 3`, into: new(*int), want: ptr(3)},
		{name: "Tag/PointerNullary", in: `.None`, into: ptr(ptr(3)), want: (*int)(nil)},
		{name: "Tag/PointerNullaryMeta", in: `.None(a=1)`, into: ptr(ptr(3)), want: (*int)(nil)},
		{name: "Tag/PointerTag", in: `.None`, into: new(*fred.Tag), want: &fred.Tag{Name: "None"}},
		{name: "Tag/PointerAny", in: `.None`, into: new(*any), want: ptr(any(fred.Tag{Name: "None"}))},
		{name: "Tag/Value", in: `[Some (a=1)  3]`, into: new([]fredtext.Value), want: []fredtext.Value{fredtext.Value("Some (a=1)  3")}},
		{name: "Tag/Method", in: `[Length (unit="m") 2, 5, Length 7]`, into: new([]length), want: []length{{200}, {5}, {7}}},
		{name: "Tag/MethodPointer", in: `[Length (unit="m") 2, null]`, into: new([]*length), want: []*length{{200}, nil}},
		{name: "Tag/Function", in: `[Circle {r: 1}, Square {side: 2}]`, opts: shapes, into: new([]shape), want: []shape{circle{1}, square{2}}},
		{name: "Tag/FunctionError", in: `[Circle {r: 1}, Line {side: 2}]`, opts: shapes, into: new([]shape), want: []shape{circle{1}, nil},
			wantErr: `cannot unmarshal into Go *fred_test.shape within "/1": unknown shape "Line"`},
		{name: "Tag/WrongType", in: `{"a": Some (b=1) "x"}`, into: new(map[string]int), want: map[string]int{"a": 0},
			wantErr: `cannot unmarshal FRED string into Go int within "/a"`},

		// Dates.
		{name: "Date/Any", in: `[2026-12-17 12:30:00.5 2026-12-17T23:59:60 2026-12-17T12:30:00Z]`, into: new(any), want: []any{
			fred.LocalDate{2026, 12, 17}, fred.LocalTime{12, 30, 0, 5e8},
			fred.LocalDateTime{fred.LocalDate{2026, 12, 17}, fred.LocalTime{23, 59, 60, 0}}, utc}},
		{name: "Date/Types", in: `{"D":2026-12-17 "T":12:30:00 "L":2026-12-17T12:30:00 "Z":2026-12-17T12:30:00Z}`,
			into: new(struct {
				D fred.LocalDate
				T fred.LocalTime
				L fred.LocalDateTime
				Z time.Time
			}), want: struct {
				D fred.LocalDate
				T fred.LocalTime
				L fred.LocalDateTime
				Z time.Time
			}{fred.LocalDate{2026, 12, 17}, fred.LocalTime{12, 30, 0, 0}, fred.LocalDateTimeOf(utc), utc}},
		{name: "Date/String", in: `"2026-12-17"`, into: new(fred.LocalDate), want: fred.LocalDate{2026, 12, 17}},
		{name: "Date/Key", in: `{"2026-12-17": 1}`, into: new(map[fred.LocalDate]int), want: map[fred.LocalDate]int{{2026, 12, 17}: 1}},
		{name: "Date/Null", in: `null`, into: &fred.LocalDate{2026, 12, 17}, want: fred.LocalDate{}},
		{name: "Date/Pointer", in: `12:30:00`, into: new(*fred.LocalTime), want: &fred.LocalTime{12, 30, 0, 0}},
		{name: "Date/TrailingZeros", in: `12:30:00.000000001000`, into: new(fred.LocalTime), want: fred.LocalTime{12, 30, 0, 1}},
		{name: "Date/Precision", in: `12:30:00.0000000001`, into: new(fred.LocalTime), want: fred.LocalTime{}, wantErr: "more precision than nanoseconds"},
		{name: "Date/TimePrecision", in: `2026-12-17T12:30:00.0000000001Z`, into: new(time.Time), want: time.Time{}, wantErr: "more precision than nanoseconds"},
		{name: "Date/TimeStringPrecision", in: `"2026-12-17T12:30:00.0000000001Z"`, into: new(time.Time), want: time.Time{}, wantErr: "more precision than nanoseconds"},
		{name: "Date/AnyPrecision", in: `[12:30:00.0000000001]`, into: new(any), want: []any{nil}, wantErr: "more precision than nanoseconds"},
		{name: "Date/LeapSecond", in: `2026-12-17T23:59:60Z`, into: new(time.Time), want: time.Time{}, wantErr: "leap second"},
		{name: "Date/LocalIntoTime", in: `2026-12-17T23:59:00`, into: new(time.Time), want: time.Time{}, wantErr: "not a date-time with a UTC offset"},
		{name: "Date/OffsetIntoLocal", in: `2026-12-17T23:59:00Z`, into: new(fred.LocalDateTime), want: fred.LocalDateTime{}, wantErr: "is not a local date-time"},
		{name: "Date/TimeIntoDate", in: `23:59:00`, into: new(fred.LocalDate), want: fred.LocalDate{}, wantErr: "is not a date"},
		{name: "Date/DateIntoTime", in: `2026-12-17`, into: new(fred.LocalTime), want: fred.LocalTime{}, wantErr: "is not a time of day"},
		{name: "Date/Number", in: `1`, into: new(fred.LocalTime), want: fred.LocalTime{}, wantErr: "cannot unmarshal FRED number into Go fred.LocalTime"},
		{name: "Date/IntoString", in: `2026-12-17`, into: new(string), want: "", wantErr: "cannot unmarshal FRED date into Go string"},

		// Bytes.
		{name: "Bytes/Any", in: `#"AQI="`, into: new(any), want: []byte{1, 2}},
		{name: "Bytes/AnyEmpty", in: `#""`, into: new(any), want: []byte{}},
		{name: "Bytes/Slice", in: `#"AQI"`, into: new([]byte), want: []byte{1, 2}},
		{name: "Bytes/String", in: `"AQI="`, into: new([]byte), want: []byte{1, 2}},
		{name: "Bytes/Array", in: `#"AQI="`, into: new([2]byte), want: [2]byte{1, 2}},
		{name: "Bytes/ArrayLength", in: `#"AQI="`, into: new([3]byte), want: [3]byte{1, 2, 0}, wantErr: "decoded length of 2 mismatches array length of 3"},
		{name: "Bytes/IntoString", in: `#"AQI="`, into: new(string), want: "", wantErr: "cannot unmarshal FRED bytes into Go string"},

		// Numbers.
		{name: "Number/Any", in: `[1_000 0xff 0o17 0b101 1_0.5e1 inf -inf]`, into: new(any), want: []any{1000.0, 255.0, 15.0, 5.0, 105.0, math.Inf(1), math.Inf(-1)}},
		{name: "Number/AnyBig", in: `[9007199254740992 9007199254740993 -9007199254740993 0xffff_ffff_ffff_ffff 1e20 100000000000000000000]`, into: new(any), want: []any{
			9007199254740992.0, bigInt("9007199254740993"), bigInt("-9007199254740993"), bigInt("0xffffffffffffffff"), 1e20, 1e20}},
		{name: "Number/AnyRange", in: `1e400`, into: new(any), want: 0.0, wantErr: "value out of range"},
		{name: "Number/Int", in: `[1_000 0xff 0o17 0b101 -1_0]`, into: new([]int), want: []int{1000, 255, 15, 5, -10}},
		{name: "Number/Uint", in: `[1_000 0xffff_ffff_ffff_ffff]`, into: new([]uint64), want: []uint64{1000, math.MaxUint64}},
		{name: "Number/IntRange", in: `0x80`, into: new(int8), want: int8(0), wantErr: "value out of range"},
		{name: "Number/IntInf", in: `inf`, into: new(int), want: 0, wantErr: "cannot unmarshal FRED number inf into Go int: invalid syntax"},
		{name: "Number/IntNegInf", in: `-inf`, into: new(int), want: 0, wantErr: "invalid syntax"},
		{name: "Number/Float", in: `[1_000.5 0xff inf -inf]`, into: new([]float32), want: []float32{1000.5, 255, float32(math.Inf(1)), float32(math.Inf(-1))}},
		{name: "Number/FloatKey", in: `{"inf":1}`, into: new(map[float64]int), want: map[float64]int{math.Inf(1): 1}},
		{name: "Number/IntKey", in: `{"0x1":1}`, into: new(map[int]int), want: map[int]int{}, wantErr: "invalid syntax"},
		{name: "Number/Big", in: `0xffff_ffff_ffff_ffff_ff`, into: new(*big.Int), want: bigInt("0xffffffffffffffffff")},
		{name: "Number/BigNull", in: `[null .None]`, into: new([]*big.Int), want: []*big.Int{nil, nil}},
		{name: "Number/BigFraction", in: `1.5`, into: new(*big.Int), want: new(big.Int), wantErr: "invalid syntax"},

		// Names.
		{name: "Name/Struct", in: "{r: 1}", into: new(circle), want: circle{1}},
		{name: "Name/StructRaw", in: "{`r`: 1}", into: new(circle), want: circle{1}},
		{name: "Name/Keywords", in: "{null: 1 true: 2 inf: 3}", into: new(map[string]int), want: map[string]int{"null": 1, "true": 2, "inf": 3}},
		{name: "Name/IntKey", in: "{a: 1}", into: new(map[int]int), want: map[int]int{}, wantErr: "cannot unmarshal FRED string a into Go int"},
		{name: "Name/BoolKey", in: "{true: 1}", into: new(map[bool]int), want: map[bool]int{}, wantErr: "cannot unmarshal FRED string into Go bool"},
		{name: "Name/Text", in: "{fizz: 1}", into: new(map[upperText]int), want: map[upperText]int{"FIZZ": 1}},

		// Append streams.
		{name: "Append/Array", in: "[1] * 2 * 3", into: new([]int), want: []int{1, 2, 3}},
		{name: "Append/Any", in: "[1] * 2 * 3", into: new(any), want: []any{1.0, 2.0, 3.0}},
		{name: "Append/Map", in: "{a: 1} * b: 2 * a: 3", into: new(map[string]int), want: map[string]int{"a": 3, "b": 2}},
		{name: "Append/MapAny", in: "{a: {x: 1}} * b: 2 * a: {y: 2}", into: new(any), want: map[string]any{"a": map[string]any{"y": 2.0}, "b": 2.0}},
		{name: "Append/MapReplaces", in: "{a: {x: 1}} * a: {y: 2}", into: &map[string]map[string]int{"a": {"z": 0}}, want: map[string]map[string]int{"a": {"y": 2}}},
		{name: "Append/Struct", in: "{X: {a: 1}} * X: {b: 2}", into: new(withAny), want: withAny{map[string]any{"b": 2.0}}},
		{name: "Append/StructUnknown", in: "{Y: 1} * Y: 2 * X: 3", into: new(withAny), want: withAny{3.0}},
		{name: "Append/NotDuplicate", in: "{a: 1, a: 2}", into: new(map[string]int), want: map[string]int{"a": 1}, wantErr: `duplicate object member name "a"`},
		{name: "Append/NotDuplicateAny", in: "{a: 1, a: 2}", into: new(any), want: map[string]any{"a": 1.0}, wantErr: `duplicate object member name "a"`},
		{name: "Append/Rest", in: "{A: 1, a: 2, b: 3} * a: `4` * A: 5", into: new(withRest), want: withRest{5, fredtext.Value("{b:3,a:`4`}")}},
		{name: "Append/RestOnly", in: "{A: 1, a: 2} * a: 4", into: new(withRest), want: withRest{1, fredtext.Value("{a:4}")}},
		{name: "Append/RestLast", in: "{a: 1, b: 2} * b: 3", into: new(withRest), want: withRest{0, fredtext.Value("{a:1,b:3}")}},
		{name: "Append/RestMap", in: "{A: 1, a: 2} * a: 4", into: new(withRestMap), want: withRestMap{1, map[string]int{"a": 4}}},
		{name: "Append/RestComment", in: "{b: 1}", into: &withRest{0, fredtext.Value("{a:1 // }\n} // }")}, want: withRest{0, fredtext.Value(`{"a":1,b:1}`)}},
		{name: "Append/RestAppend", in: "{b: 1}", into: &withRest{0, fredtext.Value("{a:1} * a: {}")}, want: withRest{0, fredtext.Value(`{"a":{},b:1}`)}},

		// Repeated names.
		{name: "Duplicate/Map", in: `{"a":{"x":1},"a":{"y":2}}`, opts: duplicates, into: new(map[string]map[string]int), want: map[string]map[string]int{"a": {"y": 2}}},
		{name: "Duplicate/Any", in: `{"a":{"x":1},"a":{"y":2}}`, opts: duplicates, into: new(any), want: map[string]any{"a": map[string]any{"y": 2.0}}},
		{name: "Duplicate/Struct", in: `{"X":{"x":1},"X":{"y":2}}`, opts: duplicates, into: new(withAny), want: withAny{map[string]any{"y": 2.0}}},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			initial := reflect.ValueOf(tt.into).Elem()
			saved := reflect.New(initial.Type()).Elem()
			saved.Set(initial)
			err := fred.Unmarshal([]byte(tt.in), tt.into, tt.opts...)
			if tt.wantErr == "" && err != nil || tt.wantErr != "" && (err == nil || !strings.Contains(strings.ReplaceAll(err.Error(), "unable to", "cannot"), tt.wantErr)) {
				t.Errorf("Unmarshal error:\ngot  %v\nwant %s", err, tt.wantErr)
			}
			got := initial.Interface()
			if !reflect.DeepEqual(got, tt.want) {
				t.Errorf("Unmarshal mismatch:\ngot  %#v\nwant %#v", got, tt.want)
			}
		})
	}
}

// upperText has text methods.
type upperText string

func (u *upperText) UnmarshalText(b []byte) error {
	*u = upperText(strings.ToUpper(string(b)))
	return nil
}

func TestMarshalFRED(t *testing.T) {
	deterministic := []fred.Options{fred.Deterministic(true)}
	bare := []fred.Options{fred.Deterministic(true), fredtext.BareKeys(true)}
	at := time.Date(2026, 12, 17, 12, 30, 0, 5e8, time.FixedZone("", -3*3600))
	type unnamed struct {
		A int `fred:"a"`
		B any `fred:"b c,omitempty"`
		C int `fred:"ç,omitzero"`
	}
	tests := []struct {
		name    string
		in      any
		opts    []fred.Options
		want    string
		wantErr string
	}{
		{name: "Tag", in: fred.Tag{Name: "Some", Value: 3}, want: `Some 3`},
		{name: "Tag/Nullary", in: []any{fred.Tag{Name: "None"}, &fred.Tag{Name: "None", Meta: map[string]any{"a": 1}}}, want: `[.None,.None(a=1)]`},
		{name: "Tag/Meta", in: fred.Tag{Name: "Some", Meta: map[string]any{"b": 1, "a b": []int{1}}, Value: []int{2}}, opts: deterministic, want: `Some("a b"=[1],b=1) [2]`},
		{name: "Tag/EmptyMeta", in: fred.Tag{Name: "Some", Meta: map[string]any{}, Value: ""}, want: `Some ""`},
		{name: "Tag/Nested", in: fred.Tag{Name: "A", Value: fred.Tag{Name: "B"}}, want: `A .B`},
		{name: "Tag/Zero", in: fred.Tag{}, want: `null`},
		{name: "Tag/NoName", in: fred.Tag{Value: 1}, wantErr: "tag without a name"},
		{name: "Tag/BadName", in: fred.Tag{Name: "a b"}, wantErr: "invalid tag name"},
		{name: "Tag/Keyword", in: fred.Tag{Name: "null"}, wantErr: "invalid tag name"},
		{name: "Tag/OmitEmpty", in: unnamed{A: 1, B: fred.Tag{Name: "Some", Value: []int{}}}, want: `{"a":1,"b c":Some []}`},
		{name: "Tag/Multiline", in: map[string]any{"a": fred.Tag{Name: "Some", Meta: map[string]any{"b": 1, "c": 2}, Value: []int{1}}},
			opts: []fred.Options{fred.Deterministic(true), fredtext.Multiline(true)},
			want: "{\n\t\"a\": Some(b=1, c=2) [\n\t\t1\n\t]\n}"},
		{name: "Tag/Method", in: []length{{5}}, want: `[Length(unit="cm") 5]`},
		{name: "Date/Time", in: at, want: `2026-12-17T12:30:00.5-03:00`},
		{name: "Date/TimeKey", in: map[time.Time]int{at: 1}, want: `{"2026-12-17T12:30:00.5-03:00":1}`},
		{name: "Date/Local", in: []any{fred.LocalDateTimeOf(at), fred.LocalDate{1, 2, 3}, fred.LocalTime{1, 2, 60, 10}}, want: `[2026-12-17T12:30:00.5,0001-02-03,01:02:60.00000001]`},
		{name: "Date/LocalKey", in: map[fred.LocalDate]int{{2026, 12, 17}: 1}, want: `{"2026-12-17":1}`},
		{name: "Date/Invalid", in: fred.LocalDate{2026, 2, 29}, wantErr: "invalid date or time 2026-02-29"},
		{name: "Date/InvalidZero", in: fred.LocalDate{}, wantErr: "invalid date or time 0000-00-00"},
		{name: "Date/InvalidNanosecond", in: fred.LocalTime{Nanosecond: 1e9}, wantErr: "invalid date or time 00:00:00+1000000000ns"},
		{name: "Date/OffsetSeconds", in: at.In(time.FixedZone("", 90)), wantErr: "UTC offset has seconds"},
		{name: "Bytes", in: []any{[]byte{1, 2}, [2]byte{1, 2}, []byte{}}, want: `[#"AQI=",#"AQI=",#""]`},
		{name: "Bytes/Key", in: map[[2]byte]int{{1, 2}: 1}, want: `{"AQI=":1}`},
		{name: "Number/NonFinite", in: []float64{math.NaN(), math.Inf(1), math.Inf(-1)}, want: `[nan,inf,-inf]`},
		{name: "Number/Any", in: []any{math.NaN(), math.Inf(1), float32(math.Inf(-1))}, want: `[nan,inf,-inf]`},
		{name: "Number/NotInteger", in: []any{math.Exp2(53), math.Exp2(64), -math.Exp2(64)}, want: `[9007199254740992,1.8446744073709552e+19,-1.8446744073709552e+19]`},
		{name: "Number/Big", in: []any{*bigInt("0xffffffffffffffffff"), bigInt("-1"), (*big.Int)(nil)}, want: `[4722366482869645213695,-1,null]`},
		{name: "Number/BigKey", in: map[string]any{"x": map[int]*big.Int{1: bigInt("2")}}, opts: []fred.Options{fred.StringifyNumbers(true)}, want: `{"x":{"1":"2"}}`},
		{name: "Names/Quoted", in: unnamed{A: 1, C: 1}, want: `{"a":1,"ç":1}`},
		{name: "Names/BareStruct", in: unnamed{A: 1, B: 1, C: 1}, opts: bare, want: `{a:1,"b c":1,ç:1}`},
		{name: "Names/BareMap", in: map[string]int{"a": 1, "": 2, "null": 3, "1": 4}, opts: bare, want: `{"":2,"1":4,a:1,null:3}`},
		{name: "Names/BareAny", in: map[string]any{"a": map[string]any{"b": nil}}, opts: bare, want: `{a:{b:null}}`},
		{name: "Names/BareRest", in: withRest{1, fredtext.Value(`{"a": 1} * a: 2 * "b c": 3`)}, opts: bare, want: `{A:1,a:2,"b c":3}`},
		{name: "Names/RestMap", in: withRestMap{1, map[string]int{"a": 1}}, opts: bare, want: `{A:1,a:1}`},
		{name: "JSON", in: map[string]any{"a": []any{1.5, "x", nil, true, map[string]any{}}}, want: `{"a":[1.5,"x",null,true,{}]}`},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			got, err := fred.Marshal(tt.in, tt.opts...)
			if tt.wantErr == "" && err != nil || tt.wantErr != "" && (err == nil || !strings.Contains(err.Error(), tt.wantErr)) {
				t.Errorf("Marshal error:\ngot  %v\nwant %s", err, tt.wantErr)
			}
			if string(got) != tt.want && err == nil {
				t.Errorf("Marshal mismatch:\ngot  %s\nwant %s", got, tt.want)
			}
		})
	}
}

// TestTagErrors checks that a function cannot leave a tag without its value.
func TestTagErrors(t *testing.T) {
	marshal := func(fn func(enc *fredtext.Encoder, n int) error) string {
		_, err := fred.Marshal([]int{1}, fred.WithMarshalers(fred.MarshalToFunc(fn)))
		return fmt.Sprint(err)
	}
	unmarshal := func(fn func(dec *fredtext.Decoder, n *int) error) string {
		return fmt.Sprint(fred.Unmarshal([]byte(`[Some 1]`), new([]int), fred.WithUnmarshalers(fred.UnmarshalFromFunc(fn))))
	}
	for _, tt := range []struct{ got, want string }{
		{marshal(func(enc *fredtext.Encoder, n int) error { return fred.WriteTag(enc, "Some", nil) }), "must read or write exactly one value"},
		{marshal(func(enc *fredtext.Encoder, n int) error {
			return errors.Join(enc.WriteToken(fredtext.Int(1)), fred.WriteTag(enc, "Some", nil))
		}), "must read or write exactly one value"},
		{marshal(func(enc *fredtext.Encoder, n int) error {
			return errors.Join(fred.WriteTag(enc, "Some", nil), errors.ErrUnsupported)
		}), "must not read or write any tokens"},
		{marshal(func(enc *fredtext.Encoder, n int) error { return fred.WriteTag(enc, "Some", "x") }), "metadata must be a FRED object"},
		{marshal(func(enc *fredtext.Encoder, n int) error {
			return fred.WriteTag(enc, "Some", struct{ F func() }{})
		}), "func()"},
		{unmarshal(func(dec *fredtext.Decoder, n *int) error { _, err := fred.ReadTag(dec, nil); return err }), "must read or write exactly one value"},
		{unmarshal(func(dec *fredtext.Decoder, n *int) error {
			_, err := fred.ReadTag(dec, nil)
			return errors.Join(err, errors.ErrUnsupported)
		}), "must not read or write any tokens"},
	} {
		if !strings.Contains(tt.got, tt.want) {
			t.Errorf("got  %v\nwant %v", tt.got, tt.want)
		}
	}
}

// selfTag has itself in the metadata.
type selfTag struct{}

func (selfTag) MarshalFREDTo(enc *fredtext.Encoder) error {
	if err := fred.WriteTag(enc, "Self", struct{ S selfTag }{}); err != nil {
		return err
	}
	return enc.WriteToken(fredtext.Null)
}

// TestDepth checks that the nesting of tags and metadata has a limit.
func TestDepth(t *testing.T) {
	tag := &fred.Tag{Name: "A"}
	tag.Value = tag
	meta := map[string]any{}
	meta["m"] = fred.Tag{Name: "A", Meta: meta}
	for _, v := range []any{tag, meta, selfTag{}} {
		if _, err := fred.Marshal(v); err == nil || !strings.Contains(err.Error(), "exceeded max depth") && !strings.Contains(err.Error(), "cycle") {
			t.Errorf("Marshal error = %.200v", err)
		}
	}
	for _, s := range []string{"A ", "A (a=", "[", "{a:"} {
		for _, v := range []any{new(any), new(fred.Tag), new(int), new(*int), new(fredtext.Value)} {
			if err := fred.Unmarshal([]byte(strings.Repeat(s, 20000)), v); err == nil {
				t.Errorf("Unmarshal of %q into %T: no error", s, v)
			}
		}
	}
}

// TestDecodeStream reads several values and checks the position of errors.
func TestDecodeStream(t *testing.T) {
	dec := fredtext.NewDecoder(strings.NewReader("Some 1 .None // comment\n [1] * 2 {a: 1} * a: 2 \"x\""))
	want := []any{fred.Tag{Name: "Some", Value: 1.0}, fred.Tag{Name: "None"}, []any{1.0, 2.0}, map[string]any{"a": 2.0}, "x"}
	for _, want := range want {
		var got any
		if err := fred.UnmarshalDecode(dec, &got); err != nil || !reflect.DeepEqual(got, want) {
			t.Fatalf("got %#v, %v; want %#v", got, err, want)
		}
	}
	err := fred.Unmarshal([]byte(`{"a": Some (b=1) [1, "x"]}`), new(map[string][]int))
	var serr *fred.SemanticError
	if !errors.As(err, &serr) || serr.JSONPointer != "/a/1" || serr.ByteOffset != 21 {
		t.Errorf("error = %#v", err)
	}
}

// Regression (fred-go, 2026-12-17): an integer of 4 MB took 23 seconds, since
// math/big converts it in quadratic time.
func TestLongInteger(t *testing.T) {
	for _, prefix := range []string{"", "-", "0x", "0o", "0b", "1_"} {
		short := []byte(prefix + strings.Repeat("1", 9990))
		long := []byte(prefix + strings.Repeat("1", 4_000_000))
		start := time.Now()
		for _, target := range []any{new(any), new(big.Int), new(int), new(uint8), new(float64), new(fred.Tag)} {
			if err := fred.Unmarshal(long, target); err == nil {
				t.Errorf("%q: no error for a long integer into %T", prefix, target)
			}
		}
		if d := time.Since(start); d > 5*time.Second {
			t.Errorf("%q: took %v", prefix, d)
		}
		for _, target := range []any{new(any), new(big.Int)} {
			if err := fred.Unmarshal(short, target); err != nil {
				t.Errorf("%q: %v", prefix, err)
			}
		}
	}
}
