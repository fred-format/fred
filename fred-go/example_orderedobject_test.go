// Copyright 2022 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"fmt"
	"log"
	"reflect"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
)

// OrderedObject is an ordered sequence of name/value members in a FRED object.
//
// RFC 8259 defines an object as an "unordered collection".
// FRED implementations need not make "ordering of object members visible"
// to applications nor will they agree on the semantic meaning of an object if
// "the names within an object are not unique". For maximum compatibility,
// applications should avoid relying on ordering or duplicity of object names.
type OrderedObject[V any] []ObjectMember[V]

// ObjectMember is a FRED object member.
type ObjectMember[V any] struct {
	Name  string
	Value V
}

// MarshalFREDTo encodes obj as a FRED object into enc.
func (obj *OrderedObject[V]) MarshalFREDTo(enc *fredtext.Encoder) error {
	if err := enc.WriteToken(fredtext.BeginObject); err != nil {
		return err
	}
	for i := range *obj {
		member := &(*obj)[i]
		if err := fred.MarshalEncode(enc, &member.Name); err != nil {
			return err
		}
		if err := fred.MarshalEncode(enc, &member.Value); err != nil {
			return err
		}
	}
	if err := enc.WriteToken(fredtext.EndObject); err != nil {
		return err
	}
	return nil
}

// UnmarshalFREDFrom decodes a FRED object from dec into obj.
func (obj *OrderedObject[V]) UnmarshalFREDFrom(dec *fredtext.Decoder) error {
	if k := dec.PeekKind(); k != '{' {
		// The [fred] package automatically populates relevant fields
		// in a [fred.SemanticError] to provide additional context.
		return &fred.SemanticError{FREDKind: k}
	}
	if _, err := dec.ReadToken(); err != nil {
		return err
	}
	for dec.PeekKind() != '}' {
		*obj = append(*obj, ObjectMember[V]{})
		member := &(*obj)[len(*obj)-1]
		if err := fred.UnmarshalDecode(dec, &member.Name); err != nil {
			return err
		}
		if err := fred.UnmarshalDecode(dec, &member.Value); err != nil {
			return err
		}
	}
	if _, err := dec.ReadToken(); err != nil {
		return err
	}
	return nil
}

// The exact order of FRED object can be preserved through the use of a
// specialized type that implements [MarshalerTo] and [UnmarshalerFrom].
func Example_orderedObject() {
	// Round-trip marshal and unmarshal an ordered object.
	// We expect the order and duplicity of FRED object members to be preserved.
	// Specify fredtext.AllowDuplicateNames since this object contains "fizz" twice.
	want := OrderedObject[string]{
		{"fizz", "buzz"},
		{"hello", "world"},
		{"fizz", "wuzz"},
	}
	b, err := fred.Marshal(&want, fredtext.AllowDuplicateNames(true))
	if err != nil {
		log.Fatal(err)
	}
	var got OrderedObject[string]
	err = fred.Unmarshal(b, &got, fredtext.AllowDuplicateNames(true))
	if err != nil {
		log.Fatal(err)
	}

	// Sanity check.
	if !reflect.DeepEqual(got, want) {
		log.Fatalf("roundtrip mismatch: got %v, want %v", got, want)
	}

	// Indent output for readability.
	v := fredtext.Value(b)
	v.Indent()
	fmt.Println(string(v))

	// Output:
	// {
	// 	"fizz": "buzz",
	// 	"hello": "world",
	// 	"fizz": "wuzz"
	// }
}
