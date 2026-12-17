// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"bytes"
	"encoding/base64"
	"errors"
	"io"
	"math"
	"math/big"
	"reflect"
	"strconv"
	"strings"
	"testing"
	"time"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/fredtest"
)

// The suites have repeated keys, where the last one wins.
var suiteOptions = fredtext.AllowDuplicateNames(true)

// unrepresentable has the valid documents that Unmarshal rejects for an any
// value, because no Go type holds the value without a loss.
var unrepresentable = map[string]string{
	// A time.Time has no second 60.
	"fred/valid/dates-leap-second.fred": "leap second",
	// The range of a float64.
	"json/jsontestsuite/test_parsing/i_number_huge_exp.json":            "value out of range",
	"json/jsontestsuite/test_parsing/i_number_neg_int_huge_exp.json":    "value out of range",
	"json/jsontestsuite/test_parsing/i_number_pos_double_huge_exp.json": "value out of range",
	"json/jsontestsuite/test_parsing/i_number_real_neg_overflow.json":   "value out of range",
	"json/jsontestsuite/test_parsing/i_number_real_pos_overflow.json":   "value out of range",
}

// goValue converts a tree to what Unmarshal gives for an any value.
func goValue(t *testing.T, tree any) any {
	switch tree := tree.(type) {
	case fredtest.Number:
		if i, ok := new(big.Int).SetString(string(tree), 10); ok {
			if _, acc := i.Float64(); acc != big.Exact {
				return i
			}
		}
		f, err := strconv.ParseFloat(string(tree), 64)
		if err != nil {
			t.Fatal(err)
		}
		return f
	case []any:
		array := []any{}
		for _, v := range tree {
			array = append(array, goValue(t, v))
		}
		return array
	case fredtest.Object:
		object := map[string]any{}
		for _, m := range tree {
			object[m.Name] = goValue(t, m.Value)
		}
		if len(tree) == 0 || !strings.HasPrefix(tree[0].Name, "$") {
			return object
		}
		s, _ := tree[0].Value.(string)
		var v any
		var err error
		switch tree[0].Name {
		case "$float":
			v, err = strconv.ParseFloat(s, 64)
		case "$bytes":
			v, err = base64.StdEncoding.DecodeString(s)
		case "$date":
			var d fred.LocalDate
			err = d.UnmarshalText([]byte(s))
			v = d
		case "$time":
			var d fred.LocalTime
			err = d.UnmarshalText([]byte(s))
			v = d
		case "$datetime":
			var d fred.LocalDateTime
			if v, err = time.Parse(time.RFC3339, strings.ToUpper(s)); err != nil {
				err = d.UnmarshalText([]byte(s))
				v = d
			}
		case "$tag":
			meta, _ := object["$meta"].(map[string]any)
			v = fred.Tag{Name: s, Meta: meta, Value: object["$value"]}
		default:
			return object
		}
		if err != nil {
			t.Fatal(err)
		}
		return v
	}
	return tree
}

// equal is reflect.DeepEqual, except that a NaN is equal to itself
// and that times are equal if they have the same instant and offset.
func equal(x, y any) bool {
	switch x := x.(type) {
	case float64:
		y, ok := y.(float64)
		return ok && (x == y || math.IsNaN(x) && math.IsNaN(y))
	case time.Time:
		y, ok := y.(time.Time)
		_, offset1 := x.Zone()
		_, offset2 := y.Zone()
		return ok && x.Equal(y) && offset1 == offset2
	case *big.Int:
		y, ok := y.(*big.Int)
		return ok && x.Cmp(y) == 0
	case fred.Tag:
		y, ok := y.(fred.Tag)
		return ok && x.Name == y.Name && (x.Meta == nil) == (y.Meta == nil) && equal(x.Meta, y.Meta) && equal(x.Value, y.Value)
	case []any:
		y, ok := y.([]any)
		if !ok || len(x) != len(y) {
			return false
		}
		for i := range x {
			if !equal(x[i], y[i]) {
				return false
			}
		}
		return true
	case map[string]any:
		y, ok := y.(map[string]any)
		if !ok || len(x) != len(y) {
			return false
		}
		for k, v := range x {
			if v2, ok := y[k]; !ok || !equal(v, v2) {
				return false
			}
		}
		return true
	}
	return reflect.DeepEqual(x, y)
}

func TestSuites(t *testing.T) {
	excluded := 0
	for _, c := range fredtest.Suites(t, "../test-suite") {
		t.Run(c.Name, func(t *testing.T) {
			wantErr, isExcluded := unrepresentable[c.Name]
			if isExcluded {
				excluded++
			}
			for _, reader := range fredtest.Readers {
				var v any
				var err error
				if reader.New == nil {
					err = fred.Unmarshal(c.Input, &v, suiteOptions)
				} else {
					err = fred.UnmarshalRead(reader.New(c.Input), &v, suiteOptions)
				}
				if isExcluded {
					if !c.Valid || err == nil || !strings.Contains(err.Error(), wantErr) {
						t.Errorf("%s: Unmarshal error = %v, want %q", reader.Name, err, wantErr)
					}
					continue
				}
				if (err == nil) != c.Valid {
					t.Fatalf("%s: Unmarshal error = %v, want valid = %v", reader.Name, err, c.Valid)
				}
				if !c.Valid {
					continue
				}
				tree, err := fredtest.ReadAll(bytes.NewReader(c.Input), suiteOptions)
				if err != nil {
					t.Fatal(err)
				}
				if want := goValue(t, tree); !equal(v, want) {
					t.Fatalf("%s: Unmarshal mismatch:\ngot  %#v\nwant %#v", reader.Name, v, want)
				}
				checkRoundTrip(t, v)
			}
		})
	}
	if excluded != len(unrepresentable) {
		t.Errorf("%d cases excluded, but the list has %d", excluded, len(unrepresentable))
	}
}

// checkRoundTrip checks that a value from Unmarshal survives a Marshal,
// and that the slower code paths for an any value agree with the fast ones.
func checkRoundTrip(t *testing.T, v any) {
	t.Helper()
	noFunc := []fred.Options{
		fred.WithMarshalers(fred.MarshalToFunc(func(*fredtext.Encoder, any) error { return errors.ErrUnsupported })),
		fred.WithUnmarshalers(fred.UnmarshalFromFunc(func(*fredtext.Decoder, any) error { return errors.ErrUnsupported })),
	}
	for _, opts := range [][]fred.Options{
		{suiteOptions},
		{suiteOptions, fredtext.BareKeys(true), fred.Deterministic(true)},
		{suiteOptions, fredtext.Multiline(true), fredtext.BareKeys(true)},
		append(noFunc, suiteOptions),
	} {
		// The options allow invalid UTF-8 in neither direction,
		// and Unmarshal replaced any lone surrogate.
		b, err := fred.Marshal(v, opts...)
		if err != nil {
			t.Fatalf("Marshal error: %v", err)
		}
		var v2 any
		if err := fred.Unmarshal(b, &v2, opts...); err != nil {
			t.Fatalf("Unmarshal of %s error: %v", b, err)
		}
		if !equal(v, v2) {
			t.Fatalf("round trip mismatch of %s:\ngot  %#v\nwant %#v", b, v2, v)
		}
		var buf bytes.Buffer
		if err := fred.MarshalWrite(&buf, v, append(opts, fred.Deterministic(true))...); err != nil {
			t.Fatalf("MarshalWrite error: %v", err)
		}
		var v3 any
		if err := fred.UnmarshalRead(io.Reader(&buf), &v3, opts...); err != nil || !equal(v, v3) {
			t.Fatalf("round trip with MarshalWrite: %v", err)
		}
	}
}
