// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"bytes"
	"errors"
	"io"
	"strings"
	"testing"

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
				if want := fredtest.GoValue(tree); !fredtest.Equal(v, want) {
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
		if !fredtest.Equal(v, v2) {
			t.Fatalf("round trip mismatch of %s:\ngot  %#v\nwant %#v", b, v2, v)
		}
		var buf bytes.Buffer
		if err := fred.MarshalWrite(&buf, v, append(opts, fred.Deterministic(true))...); err != nil {
			t.Fatalf("MarshalWrite error: %v", err)
		}
		var v3 any
		if err := fred.UnmarshalRead(io.Reader(&buf), &v3, opts...); err != nil || !fredtest.Equal(v, v3) {
			t.Fatalf("round trip with MarshalWrite: %v", err)
		}
	}
}
