// Copyright 2020 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred

import (
	"archive/tar"
	"bytes"
	"errors"
	"io"
	"strings"
	"testing"

	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/jsonwire"
)

func TestSemanticError(t *testing.T) {
	tests := []struct {
		err  error
		want string
	}{{
		err:  &SemanticError{},
		want: `fred: cannot handle`,
	}, {
		err:  &SemanticError{FREDKind: 'n'},
		want: `fred: cannot handle FRED null`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: 't'},
		want: `fred: cannot unmarshal FRED boolean`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: 'x'},
		want: `fred: cannot unmarshal`, // invalid token kinds are ignored
	}, {
		err:  &SemanticError{action: "marshal", FREDKind: '"'},
		want: `fred: cannot marshal FRED string`,
	}, {
		err:  &SemanticError{GoType: T[bool]()},
		want: `fred: cannot handle Go bool`,
	}, {
		err:  &SemanticError{action: "marshal", GoType: T[int]()},
		want: `fred: cannot marshal from Go int`,
	}, {
		err:  &SemanticError{action: "unmarshal", GoType: T[uint]()},
		want: `fred: cannot unmarshal into Go uint`,
	}, {
		err:  &SemanticError{GoType: T[struct{ Alpha, Bravo, Charlie, Delta, Echo, Foxtrot, Golf, Hotel string }]()},
		want: `fred: cannot handle Go struct`,
	}, {
		err:  &SemanticError{GoType: T[struct{ Alpha, Bravo, Charlie, Delta, Echo, Foxtrot, Golf, Hotel, x string }]()},
		want: `fred: cannot handle Go fred-go.struct`,
	}, {
		err:  &SemanticError{FREDKind: '0', GoType: T[tar.Header]()},
		want: `fred: cannot handle FRED number with Go tar.Header`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: '0', FREDValue: fredtext.Value(`1e1000`), GoType: T[int]()},
		want: `fred: cannot unmarshal FRED number 1e1000 into Go int`,
	}, {
		err:  &SemanticError{action: "marshal", FREDKind: '{', GoType: T[bytes.Buffer]()},
		want: `fred: cannot marshal FRED object from Go bytes.Buffer`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: ']', GoType: T[strings.Reader]()},
		want: `fred: cannot unmarshal FRED array into Go strings.Reader`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: '{', GoType: T[float64](), ByteOffset: 123},
		want: `fred: cannot unmarshal FRED object into Go float64 after offset 123`,
	}, {
		err:  &SemanticError{action: "marshal", FREDKind: 'f', GoType: T[complex128](), ByteOffset: 123, JSONPointer: "/foo/2/bar/3"},
		want: `fred: cannot marshal FRED boolean from Go complex128 within "/foo/2/bar/3"`,
	}, {
		err:  &SemanticError{action: "unmarshal", FREDKind: '}', GoType: T[io.Reader](), ByteOffset: 123, JSONPointer: "/foo/2/bar/3", Err: errors.New("some underlying error")},
		want: `fred: cannot unmarshal FRED object into Go io.Reader within "/foo/2/bar/3": some underlying error`,
	}, {
		err:  &SemanticError{Err: errors.New("some underlying error")},
		want: `fred: cannot handle: some underlying error`,
	}, {
		err:  &SemanticError{ByteOffset: 123},
		want: `fred: cannot handle after offset 123`,
	}, {
		err:  &SemanticError{JSONPointer: "/foo/2/bar/3"},
		want: `fred: cannot handle within "/foo/2/bar/3"`,
	}, {
		err:  &SemanticError{action: "unmarshal", JSONPointer: "/3", GoType: T[struct{ Fizz, Buzz string }](), Err: ErrUnknownName},
		want: `fred: cannot unmarshal into Go struct { Fizz string; Buzz string }: unknown object member name "3"`,
	}, {
		err:  &SemanticError{action: "unmarshal", JSONPointer: "/foo/2/bar/3", GoType: T[struct{ Foo string }](), Err: ErrUnknownName},
		want: `fred: cannot unmarshal into Go struct { Foo string }: unknown object member name "3" within "/foo/2/bar"`,
	}, {
		err:  &SemanticError{JSONPointer: "/foo/bar", ByteOffset: 16, GoType: T[string](), Err: &fredtext.SyntacticError{JSONPointer: "/foo/bar/baz", ByteOffset: 53, Err: jsonwire.ErrInvalidUTF8}},
		want: `fred: cannot handle Go string: invalid UTF-8 within "/foo/bar/baz" after offset 53`,
	}, {
		err:  &SemanticError{JSONPointer: "/fizz/bar", ByteOffset: 16, GoType: T[string](), Err: &fredtext.SyntacticError{JSONPointer: "/foo/bar/baz", ByteOffset: 53, Err: jsonwire.ErrInvalidUTF8}},
		want: `fred: cannot handle Go string within "/fizz/bar": invalid UTF-8 within "/foo/bar/baz" after offset 53`,
	}, {
		err:  &SemanticError{ByteOffset: 16, GoType: T[string](), Err: &fredtext.SyntacticError{JSONPointer: "/foo/bar/baz", ByteOffset: 53, Err: jsonwire.ErrInvalidUTF8}},
		want: `fred: cannot handle Go string: invalid UTF-8 within "/foo/bar/baz" after offset 53`,
	}, {
		err:  &SemanticError{ByteOffset: 85, GoType: T[string](), Err: &fredtext.SyntacticError{JSONPointer: "/foo/bar/baz", ByteOffset: 53, Err: jsonwire.ErrInvalidUTF8}},
		want: `fred: cannot handle Go string after offset 85: invalid UTF-8 within "/foo/bar/baz" after offset 53`,
	}}

	for _, tt := range tests {
		got := tt.err.Error()
		// Cleanup the error of non-deterministic rendering effects.
		if strings.HasPrefix(got, errorPrefix+"unable to ") {
			got = errorPrefix + "cannot " + strings.TrimPrefix(got, errorPrefix+"unable to ")
		}
		if got != tt.want {
			t.Errorf("%#v.Error mismatch:\ngot  %v\nwant %v", tt.err, got, tt.want)
		}
	}
}
