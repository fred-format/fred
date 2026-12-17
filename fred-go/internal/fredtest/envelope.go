// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package fredtest has the support for the tests that fred-go shares with the
// other implementations of FRED.
package fredtest

import (
	"encoding/base64"
	"encoding/json/jsontext"
	"encoding/json/v2"
	"fmt"
	"io"
	"math"
	"math/big"
	"os"
	"path/filepath"
	"slices"
	"strconv"
	"strings"
	"testing"
	"testing/iotest"

	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/jsonwire"
)

// A document is a tree of nil, bool, string, [Number], []any and [Object].
// What JSON does not have is an envelope: the JSON representation
// of the shared suite (Appendix B of the specification).
type (
	// Number is an integer in base 10, or a 64-bit float with a '.' or an 'e'.
	Number string
	// Object has the members in the order of the document, without duplicates.
	Object []Member
	Member struct {
		Name  string
		Value any
	}
)

func (o *Object) set(name string, value any) {
	if i := slices.IndexFunc(*o, func(m Member) bool { return m.Name == name }); i >= 0 {
		(*o)[i].Value = value
		return
	}
	*o = append(*o, Member{name, value})
}

// Float returns the representation of a float.
func Float(f float64) any {
	switch {
	case math.IsNaN(f):
		return Object{{"$float", "nan"}}
	case math.IsInf(f, +1):
		return Object{{"$float", "inf"}}
	case math.IsInf(f, -1):
		return Object{{"$float", "-inf"}}
	}
	s := strconv.FormatFloat(f, 'g', -1, 64)
	if !strings.ContainsAny(s, ".e") {
		s += ".0"
	}
	return Number(s)
}

// Tag returns the representation of a tag.
func Tag(name string, meta Object, value any) any {
	tag := Object{{"$tag", name}}
	if len(meta) > 0 {
		tag = append(tag, Member{"$meta", meta})
	}
	return append(tag, Member{"$value", value})
}

// Bytes returns the representation of bytes.
func Bytes(b []byte) any {
	return Object{{"$bytes", base64.StdEncoding.EncodeToString(b)}}
}

// Date returns the representation of the text of a date, time or date-time.
func Date(s string) any {
	dt, _, err := jsonwire.ConsumeDateTime([]byte(s))
	switch {
	case err != nil:
		panic(err)
	case !dt.HasTime:
		return Object{{"$date", s}}
	case !dt.HasDate:
		return Object{{"$time", s}}
	}
	return Object{{"$datetime", s}}
}

// Read reads one value as a tree, token by token.
func Read(dec *fredtext.Decoder) (any, error) {
	tok, err := dec.ReadToken()
	if err != nil {
		return nil, err
	}
	switch tok.Kind() {
	case fredtext.KindNull:
		return nil, nil
	case fredtext.KindTrue, fredtext.KindFalse:
		return tok.Bool(), nil
	case fredtext.KindString:
		return tok.String(), nil
	case fredtext.KindNumber:
		s := string(jsonwire.NormalizeNumber([]byte(tok.String())))
		if i, ok := new(big.Int).SetString(s, 10); ok {
			return Number(i.String()), nil
		}
		f, _ := tok.Float() // out of range is infinite
		return Float(f), nil
	case fredtext.KindBytes:
		return Bytes(tok.Bytes()), nil
	case fredtext.KindDate:
		return Date(tok.String()), nil
	case fredtext.KindTag:
		name := tok.String()
		var meta Object
		if dec.PeekKind() == fredtext.KindBeginMeta {
			if _, err = dec.ReadToken(); err != nil {
				return nil, err
			}
			if meta, err = readMembers(dec, fredtext.KindEndMeta); err != nil {
				return nil, err
			}
		}
		value, err := Read(dec)
		return Tag(name, meta, value), err
	case fredtext.KindBeginObject:
		return readMembers(dec, fredtext.KindEndObject)
	case fredtext.KindBeginArray:
		array := []any{}
		for dec.PeekKind() != fredtext.KindEndArray {
			value, err := Read(dec)
			if err != nil {
				return nil, err
			}
			array = append(array, value)
		}
		_, err := dec.ReadToken()
		return array, err
	}
	return nil, fmt.Errorf("unexpected token %v", tok)
}

func readMembers(dec *fredtext.Decoder, end fredtext.Kind) (Object, error) {
	object := Object{}
	for dec.PeekKind() != end {
		name, err := dec.ReadToken()
		if err != nil {
			return nil, err
		}
		s := name.String()
		value, err := Read(dec)
		if err != nil {
			return nil, err
		}
		object.set(s, value)
	}
	_, err := dec.ReadToken()
	return object, err
}

// ReadAll reads a document, which must have exactly one value.
func ReadAll(r io.Reader, opts ...fredtext.Options) (any, error) {
	dec := fredtext.NewDecoder(r, opts...)
	value, err := Read(dec)
	if err == io.EOF {
		err = io.ErrUnexpectedEOF
	}
	if err != nil {
		return nil, err
	}
	if tok, err := dec.ReadToken(); err != io.EOF {
		return nil, fmt.Errorf("%v after the value: %w", tok, err)
	}
	return value, nil
}

// AppendJSON appends a tree to dst as JSON.
func AppendJSON(dst []byte, value any) []byte {
	switch value := value.(type) {
	case nil:
		return append(dst, "null"...)
	case bool:
		return strconv.AppendBool(dst, value)
	case string:
		dst, _ = fredtext.AppendQuote(dst, value)
		return dst
	case Number:
		return append(dst, value...)
	case []any:
		dst = append(dst, '[')
		for i, item := range value {
			if i > 0 {
				dst = append(dst, ',')
			}
			dst = AppendJSON(dst, item)
		}
		return append(dst, ']')
	case Object:
		dst = append(dst, '{')
		for i, member := range value {
			if i > 0 {
				dst = append(dst, ',')
			}
			dst = AppendJSON(dst, member.Name)
			dst = append(dst, ':')
			dst = AppendJSON(dst, member.Value)
		}
		return append(dst, '}')
	default:
		panic(fmt.Sprintf("invalid type in a tree: %T", value))
	}
}

// Case is a document of the shared suites.
type Case struct {
	Name  string
	Input []byte
	Valid bool
	// Want is the representation of the value in JSON.
	// It is nil if only Valid is known.
	Want []byte
}

// Suites reads the cases shared by every implementation of FRED.
// The path of the folder test-suite depends on the package that runs the test.
func Suites(t testing.TB, root string) (cases []Case) {
	read := func(name string) []byte {
		b, err := os.ReadFile(filepath.Join(root, name))
		if err != nil {
			t.Fatal(err)
		}
		return b
	}
	glob := func(pattern string) []string {
		names, err := filepath.Glob(filepath.Join(root, pattern))
		if err != nil || len(names) == 0 {
			t.Fatalf("no cases in %s: %v", pattern, err)
		}
		for i := range names {
			names[i], _ = filepath.Rel(root, names[i])
		}
		return names
	}
	add := func(name string, valid bool, want []byte) {
		cases = append(cases, Case{filepath.ToSlash(name), read(name), valid, want})
	}
	addJSON := func(name string) {
		// The value is the one that the JSON package of Go gives. That includes
		// the cases where RFC 8259 leaves the result to the implementation.
		input := read(name)
		valid := jsontext.Value(input).IsValid(jsontext.AllowDuplicateNames(true))
		want := input
		if err := json.Unmarshal(input, new(any), jsontext.AllowDuplicateNames(true)); err != nil {
			want = nil // not valid, or has a number out of range
		}
		add(name, valid, want)
	}

	for _, name := range glob("fred/valid/*.fred") {
		add(name, true, read(strings.TrimSuffix(name, ".fred")+".json"))
	}
	for _, name := range glob("fred/invalid/*.fred") {
		add(name, false, nil)
	}

	validFRED := make(map[string]bool)
	for line := range strings.Lines(string(read("json/valid-fred.txt"))) {
		if f := strings.Fields(line); len(f) > 0 && !strings.HasPrefix(f[0], "#") {
			validFRED[f[0]] = true
		}
	}
	for _, name := range glob("json/jsontestsuite/test_parsing/*.json") {
		base := filepath.Base(name)
		switch {
		case validFRED[base]:
			add(name, true, nil)
		default:
			addJSON(name)
		}
	}
	for _, name := range glob("json/simd-json/pass/*.json") {
		addJSON(name)
	}
	return cases
}

// Readers has the ways to give a document to a decoder.
var Readers = []struct {
	Name string
	New  func(b []byte) io.Reader
}{
	{"Bytes", nil},
	{"OneByte", func(b []byte) io.Reader { return iotest.OneByteReader(strings.NewReader(string(b))) }},
	{"SevenBytes", func(b []byte) io.Reader { return &chunkReader{strings.NewReader(string(b)), 7} }},
}

// chunkReader reads at most n bytes at a time.
type chunkReader struct {
	r io.Reader
	n int
}

func (r *chunkReader) Read(p []byte) (int, error) {
	return r.r.Read(p[:min(len(p), r.n)])
}
