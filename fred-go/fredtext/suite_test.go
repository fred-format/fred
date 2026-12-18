// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fredtext_test

import (
	"bytes"
	"encoding/json/jsontext"
	"encoding/json/v2"
	"io"
	"reflect"
	"strings"
	"testing"

	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/fredtest"
)

// The suites have repeated keys, where the last one wins.
var suiteOptions = fredtext.AllowDuplicateNames(true)

// equalJSON compares texts where a float may have more than one representation.
func equalJSON(t *testing.T, x, y []byte) bool {
	t.Helper()
	parse := func(b []byte) (v any) {
		if err := json.Unmarshal(b, &v, jsontext.AllowDuplicateNames(true)); err != nil {
			t.Fatalf("invalid JSON %s: %v", b, err)
		}
		return v
	}
	return reflect.DeepEqual(parse(x), parse(y))
}

func readBytes(b []byte) (any, error) { return fredtest.ReadAll(bytes.NewBuffer(b), suiteOptions) }

func TestSuites(t *testing.T) {
	for _, c := range fredtest.Suites(t, "../../test-suite") {
		t.Run(c.Name, func(t *testing.T) { checkDocument(t, c) })
	}
}

// FuzzDocument checks that every way to read and write a document agrees.
func FuzzDocument(f *testing.F) {
	for _, c := range fredtest.Suites(f, "../../test-suite") {
		if len(c.Input) < 1000 {
			f.Add(c.Input)
		}
	}
	f.Fuzz(func(t *testing.T, b []byte) {
		_, err := readBytes(b)
		checkDocument(t, fredtest.Case{Input: b, Valid: err == nil})
	})
}

func checkDocument(t *testing.T, c fredtest.Case) {
	for _, reader := range fredtest.Readers {
		newReader := reader.New
		if newReader == nil {
			newReader = func(b []byte) io.Reader { return bytes.NewBuffer(b) }
		}

		// Read tokens.
		value, err := fredtest.ReadAll(newReader(c.Input), suiteOptions)
		if (err == nil) != c.Valid {
			t.Fatalf("%s: error = %v, want valid = %v", reader.Name, err, c.Valid)
		}
		var tree []byte
		if c.Valid {
			tree = fredtest.AppendJSON(nil, value)
			if c.Want != nil && !equalJSON(t, tree, c.Want) {
				t.Fatalf("%s: value mismatch:\ngot  %s\nwant %s", reader.Name, tree, c.Want)
			}
		}

		// Read the whole value.
		dec := fredtext.NewDecoder(newReader(c.Input), suiteOptions)
		raw, err := dec.ReadValue()
		if err == nil {
			raw = raw.Clone()
			_, err = dec.ReadToken()
			if err == io.EOF {
				err = nil
			} else if err == nil {
				err = io.ErrNoProgress // more than one value
			}
		}
		if (err == nil) != c.Valid {
			t.Fatalf("%s: ReadValue error = %v, want valid = %v", reader.Name, err, c.Valid)
		}
		if !c.Valid {
			continue
		}
		if value, err = readBytes(raw); err != nil {
			t.Fatalf("%s: error in ReadValue %s: %v", reader.Name, raw, err)
		} else if got := fredtest.AppendJSON(nil, value); !bytes.Equal(got, tree) {
			t.Fatalf("%s: ReadValue mismatch:\ngot  %s\nwant %s", reader.Name, got, tree)
		}

		// Copy the tokens to an encoder.
		for _, opts := range [][]fredtext.Options{
			{suiteOptions},
			{suiteOptions, fredtext.BareKeys(true), fredtext.Multiline(true)},
		} {
			var out bytes.Buffer
			dec := fredtext.NewDecoder(newReader(c.Input), suiteOptions)
			enc := fredtext.NewEncoder(&out, opts...)
			for {
				tok, err := dec.ReadToken()
				if err == io.EOF {
					break
				} else if err != nil {
					t.Fatal(err)
				}
				if err = enc.WriteToken(tok); err != nil {
					t.Fatalf("%s: WriteToken(%v) error: %v", reader.Name, tok, err)
				}
			}
			if value, err = readBytes(out.Bytes()); err != nil {
				t.Fatalf("%s: error in the copy %s: %v", reader.Name, out.Bytes(), err)
			} else if got := fredtest.AppendJSON(nil, value); !bytes.Equal(got, tree) {
				t.Fatalf("%s: copy mismatch:\ngot  %s\nwant %s", reader.Name, got, tree)
			}
		}
	}

	// The functions of Value.
	v := fredtext.Value(c.Input)
	if v.IsValid(suiteOptions) != c.Valid {
		t.Errorf("IsValid = %v", !c.Valid)
	}
	valid := v.IsValid(suiteOptions, fredtext.AllowInvalidUTF8(true)) // as Compact does
	want, _ := readBytes(c.Input)
	for name, format := range map[string]func(*fredtext.Value) error{
		"Compact": func(v *fredtext.Value) error { return v.Compact(suiteOptions) },
		"Indent":  func(v *fredtext.Value) error { return v.Indent(suiteOptions) },
		"BareKeys": func(v *fredtext.Value) error {
			return v.Format(suiteOptions, fredtext.BareKeys(true), fredtext.PreserveRawStrings(false), fredtext.SpaceAfterComma(true))
		},
	} {
		v := v.Clone()
		if err := format(&v); (err == nil) != valid && (err == nil) != c.Valid {
			t.Errorf("%s error = %v, want valid = %v", name, err, c.Valid)
		} else if !c.Valid {
			continue
		}
		got, err := readBytes(v)
		if err != nil {
			t.Errorf("error in %s %s: %v", name, v, err)
		} else if !reflect.DeepEqual(got, want) {
			t.Errorf("%s mismatch:\ngot  %s\nwant %s", name, v, fredtest.AppendJSON(nil, want))
		}
		if name == "Compact" && strings.Contains(c.Name, "comments-") && bytes.Contains(v, []byte("\n")) {
			t.Errorf("Compact kept a line feed: %s", v)
		}
	}
}
