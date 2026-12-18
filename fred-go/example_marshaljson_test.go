// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"fmt"
	"log"
	"maps"
	"slices"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
)

// IntSet is a simple set of numbers, implemented using a map.
type IntSet map[int]struct{}

// MarshalFREDTo encodes s as a FRED array into enc.
func (s *IntSet) MarshalFREDTo(enc *fredtext.Encoder) error {
	// Encode the set as a FRED array.
	if err := enc.WriteToken(fredtext.BeginArray); err != nil {
		return err
	}

	keys := maps.Keys(*s)

	// Go map iteration order is non-deterministic. If the caller has
	// requested deterministic output then we must sort the entries.
	deterministic, _ := fred.GetOption(enc.Options(), fred.Deterministic)
	if deterministic {
		keys = slices.Values(slices.Sorted(keys))
	}

	for k := range keys {
		// Call MarshalEncode instead of Write methods on Encoder so
		// that the "fred" package can automatically handle any options
		// that may be relevant to the representation of k.
		// In this case, StringifyNumbers may affect whether k is
		// quoted or not.
		if err := fred.MarshalEncode(enc, k); err != nil {
			return err
		}
	}

	if err := enc.WriteToken(fredtext.EndArray); err != nil {
		return err
	}
	return nil
}

// UnmarshalFREDFrom decodes a FRED array from dec into s.
func (s *IntSet) UnmarshalFREDFrom(dec *fredtext.Decoder) error {
	// The value may have a tag, such as `IntSet [1, 2]`. Ignore it.
	if _, err := fred.ReadTag(dec, nil); err != nil {
		return err
	}

	// Consume start of array.
	if k := dec.PeekKind(); k != '[' {
		// The [fred] package automatically populates relevant fields
		// in a [fred.SemanticError] to provide additional context.
		return &fred.SemanticError{FREDKind: k}
	}
	if _, err := dec.ReadToken(); err != nil {
		return err
	}

	for dec.PeekKind() != ']' {
		var v int
		// See comment in MarshalFREDTo.
		if err := fred.UnmarshalDecode(dec, &v); err != nil {
			return err
		}
		if *s == nil {
			*s = IntSet{}
		}
		(*s)[v] = struct{}{}
	}

	// Consume end of array.
	if _, err := dec.ReadToken(); err != nil {
		return err
	}
	return nil
}

// Custom types may define custom marshal behavior with [MarshalerTo].
func ExampleMarshalerTo() {
	set := IntSet{
		1: {},
		2: {},
		3: {},
	}

	b, err := fred.Marshal(&set, fred.Deterministic(true))
	if err != nil {
		log.Fatal(err)
	}

	// Indent output for readability.
	v := fredtext.Value(b)
	v.Indent()
	fmt.Println(string(v))

	// Output:
	// [
	// 	1,
	// 	2,
	// 	3
	// ]
}

// Custom types may define custom unmarshal behavior with [UnmarshalerFrom].
func ExampleUnmarshalerFrom() {
	s := "[1,2,3]"

	var set IntSet
	err := fred.Unmarshal([]byte(s), &set)
	if err != nil {
		log.Fatal(err)
	}

	fmt.Println(set)

	// Output:
	// map[1:{} 2:{} 3:{}]
}
