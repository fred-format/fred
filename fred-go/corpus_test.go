// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"bytes"
	"cmp"
	"io"
	"os"
	"path/filepath"
	"testing"

	stdtext "encoding/json/jsontext"
	jsonv2 "encoding/json/v2"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
)

// BenchmarkCorpus compares this module with encoding/json/v2 on the documents
// that fred-rs/fetch-corpus.sh downloads, or on those of the folder in the
// environment variable FRED_CORPUS. The names of the results are
// Corpus/operation/document/version, where the version is:
//
//   - json: encoding/json/v2, for a document without whitespace
//   - fred: this module, for the same document
//   - bare: this module, for the same document with bare keys
func BenchmarkCorpus(b *testing.B) {
	root := cmp.Or(os.Getenv("FRED_CORPUS"), "../fred-rs/data")
	check := func(b *testing.B, err error) {
		if err != nil {
			b.Fatal(err)
		}
	}
	type version struct {
		name string
		text []byte
		run  func(b *testing.B, text []byte) error
	}
	run := func(name string, versions func(doc, bare []byte) []version) {
		for _, doc := range []string{"apache_builds", "canada", "citm_catalog", "github_events", "gsoc-2018", "mesh", "random", "twitter"} {
			text, err := os.ReadFile(filepath.Join(root, doc+".json"))
			if err != nil {
				b.Skip(err)
			}
			check(b, (*stdtext.Value)(&text).Compact())
			bare := bytes.Clone(text)
			check(b, (*fredtext.Value)(&bare).Format(fredtext.BareKeys(true), fredtext.PreserveRawStrings(true)))
			for _, v := range versions(text, bare) {
				b.Run(name+"/"+doc+"/"+v.name, func(b *testing.B) {
					b.SetBytes(int64(len(text))) // also for bare keys
					b.ReportAllocs()
					check(b, v.run(b, v.text))
				})
			}
		}
	}

	run("Tokens", func(text, bare []byte) []version {
		readJSON := func(b *testing.B, text []byte) error {
			for b.Loop() {
				dec := stdtext.NewDecoder(bytes.NewBuffer(text))
				for {
					if _, err := dec.ReadToken(); err == io.EOF {
						break
					} else if err != nil {
						return err
					}
				}
			}
			return nil
		}
		readFRED := func(b *testing.B, text []byte) error {
			for b.Loop() {
				dec := fredtext.NewDecoder(bytes.NewBuffer(text))
				for {
					if _, err := dec.ReadToken(); err == io.EOF {
						break
					} else if err != nil {
						return err
					}
				}
			}
			return nil
		}
		return []version{{"json", text, readJSON}, {"fred", text, readFRED}, {"bare", bare, readFRED}}
	})

	run("ReadValue", func(text, bare []byte) []version {
		readFRED := func(b *testing.B, text []byte) error {
			for b.Loop() {
				if _, err := fredtext.NewDecoder(bytes.NewBuffer(text)).ReadValue(); err != nil {
					return err
				}
			}
			return nil
		}
		return []version{{"json", text, func(b *testing.B, text []byte) error {
			for b.Loop() {
				if _, err := stdtext.NewDecoder(bytes.NewBuffer(text)).ReadValue(); err != nil {
					return err
				}
			}
			return nil
		}}, {"fred", text, readFRED}, {"bare", bare, readFRED}}
	})

	run("Unmarshal", func(text, bare []byte) []version {
		unmarshal := func(b *testing.B, text []byte) error {
			for b.Loop() {
				var v any
				if err := fred.Unmarshal(text, &v); err != nil {
					return err
				}
			}
			return nil
		}
		return []version{{"json", text, func(b *testing.B, text []byte) error {
			for b.Loop() {
				var v any
				if err := jsonv2.Unmarshal(text, &v); err != nil {
					return err
				}
			}
			return nil
		}}, {"fred", text, unmarshal}, {"bare", bare, unmarshal}}
	})

	run("Marshal", func(text, bare []byte) []version {
		var v any
		check(b, jsonv2.Unmarshal(text, &v)) // integers too, as float64
		marshal := func(opts ...fred.Options) func(b *testing.B, _ []byte) error {
			return func(b *testing.B, _ []byte) error {
				for b.Loop() {
					if _, err := fred.Marshal(v, opts...); err != nil {
						return err
					}
				}
				return nil
			}
		}
		return []version{{"json", nil, func(b *testing.B, _ []byte) error {
			for b.Loop() {
				if _, err := jsonv2.Marshal(v); err != nil {
					return err
				}
			}
			return nil
		}}, {"fred", nil, marshal()}, {"bare", nil, marshal(fredtext.BareKeys(true))}}
	})
}
