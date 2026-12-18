// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Conform is a filter for the test differential.py.
//
// Each input line is a FRED document as a JSON string. Each output line is an
// array of two JSON objects, the results with the default options and with
// those that allow duplicate names and invalid UTF-8. A result has an error, or:
//
//   - value: the value in the representation of the shared suite
//   - texts: the value written back in several ways
//   - anyError: the error of Unmarshal for an any value
//
// The line is a JSON string with a message instead
// if the ways to read the document do not agree.
package main

import (
	"bufio"
	"bytes"
	"encoding/json/jsontext"
	"encoding/json/v2"
	"errors"
	"fmt"
	"io"
	"os"
	"runtime/debug"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/fredtest"
)

type result struct {
	Error    string         `json:"error,omitempty"`
	Value    jsontext.Value `json:"value,omitzero"`
	Texts    []string       `json:"texts"`
	AnyError string         `json:"anyError,omitempty"`
}

func main() {
	in := bufio.NewReader(os.Stdin)
	for {
		line, err := in.ReadBytes('\n')
		if err == io.EOF {
			return
		}
		var text string
		check(err)
		check(json.Unmarshal(line, &text))
		b, err := json.Marshal(decodeBoth([]byte(text)))
		check(err)
		_, err = os.Stdout.Write(append(b, '\n'))
		check(err)
	}
}

func decodeBoth(text []byte) (v any) {
	defer func() {
		if e := recover(); e != nil {
			v = fmt.Sprintf("%v\n%s", e, debug.Stack())
		}
	}()
	return []result{
		decode(text),
		decode(text, fredtext.AllowDuplicateNames(true), fredtext.AllowInvalidUTF8(true)),
	}
}

func check(err error) {
	if err != nil {
		panic(err)
	}
}

func decode(text []byte, opts ...fred.Options) (r result) {
	fail := func(what string, args ...any) {
		panic(fmt.Sprintf("%s for %q: %v", what, text, args))
	}

	// The tokens.
	var tree any
	var offset int64 // of the error
	for i, reader := range fredtest.Readers {
		newReader := reader.New
		if newReader == nil {
			newReader = func(b []byte) io.Reader { return bytes.NewBuffer(b) }
		}
		v, err := fredtest.ReadAll(newReader(text), opts...)
		value := jsontext.Value(fredtest.AppendJSON(nil, v))
		var o int64
		if err != nil {
			value, o = nil, -1
			if err, ok := errors.AsType[*fredtext.SyntacticError](err); ok {
				o = err.ByteOffset
			}
		}
		if i == 0 {
			tree, r.Value, offset = v, value, o
			if err != nil {
				r.Error = err.Error()
			}
		} else if o != offset || !bytes.Equal(value, r.Value) {
			fail("the readers disagree", err, r.Error, value, r.Value)
		}
	}

	// A typed value that ignores everything must accept the same documents.
	var empty struct{}
	if err := fred.Unmarshal(text, &empty, opts...); r.Error != "" && err == nil {
		fail("Unmarshal of a struct accepts an invalid document", r.Error)
	}
	var raw fredtext.Value
	if err := fred.Unmarshal(text, &raw, opts...); (err == nil) != (r.Error == "") {
		fail("Unmarshal of a Value disagrees", err, r.Error)
	}

	// Any value.
	var v any
	err := fred.Unmarshal(text, &v, opts...)
	for _, reader := range fredtest.Readers[1:] {
		var v2 any
		if err2 := fred.UnmarshalRead(reader.New(text), &v2, opts...); (err == nil) != (err2 == nil) || !fredtest.Equal(v, v2) {
			fail("Unmarshal and UnmarshalRead disagree", err, err2, v, v2)
		}
	}
	if r.Error != "" {
		if err == nil {
			fail("Unmarshal accepts an invalid document", r.Error)
		}
		return r
	}
	if err != nil {
		r.AnyError = err.Error()
	} else {
		if want := fredtest.GoValue(tree); !fredtest.Equal(v, want) {
			fail("Unmarshal disagrees with the tokens", v, want)
		}
		for _, o := range [][]fred.Options{
			{fredtext.AllowInvalidUTF8(true)},
			{fredtext.BareKeys(true), fred.Deterministic(true)},
			{fredtext.BareKeys(true), fredtext.Multiline(true)},
		} {
			b, err := fred.Marshal(v, o...)
			check(err)
			r.Texts = append(r.Texts, string(b))
		}
	}

	// Reformat the text.
	for _, o := range [][]fred.Options{
		{fredtext.Multiline(true)},
		{fredtext.BareKeys(true), fredtext.PreserveRawStrings(false)},
	} {
		value := fredtext.Value(text).Clone()
		check(value.Format(append(o, opts...)...))
		r.Texts = append(r.Texts, string(value))
	}
	return r
}
