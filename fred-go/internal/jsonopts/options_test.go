// Copyright 2023 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package jsonopts_test

import (
	"reflect"
	"testing"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
	"github.com/fred-format/fred/fred-go/internal/jsonflags"
	. "github.com/fred-format/fred/fred-go/internal/jsonopts"
)

func makeFlags(f ...jsonflags.Bools) (fs jsonflags.Flags) {
	for _, f := range f {
		fs.Set(f)
	}
	return fs
}

func TestJoin(t *testing.T) {
	tests := []struct {
		in   Options
		want *Struct
	}{{
		in:   jsonflags.AllowInvalidUTF8 | 1,
		want: &Struct{Flags: makeFlags(jsonflags.AllowInvalidUTF8 | 1)},
	}, {
		in: jsonflags.Multiline | 0,
		want: &Struct{
			Flags: makeFlags(jsonflags.AllowInvalidUTF8|1, jsonflags.Multiline|0)},
	}, {
		in: Indent("\t"), // implicitly sets Multiline=true
		want: &Struct{
			Flags:       makeFlags(jsonflags.AllowInvalidUTF8 | jsonflags.Multiline | jsonflags.Indent | 1),
			CoderValues: CoderValues{Indent: "\t"},
		},
	}, {
		in: &Struct{
			Flags: makeFlags(jsonflags.Multiline|jsonflags.EscapeForJS|0, jsonflags.AllowInvalidUTF8|1),
		},
		want: &Struct{
			Flags:       makeFlags(jsonflags.AllowInvalidUTF8|jsonflags.Indent|1, jsonflags.Multiline|jsonflags.EscapeForJS|0),
			CoderValues: CoderValues{Indent: "\t"},
		},
	}, {
		in: &DefaultOptions,
		want: func() *Struct {
			opts := DefaultOptions
			opts.Flags.Set(jsonflags.Indent | 1)
			opts.Flags.Set(jsonflags.Multiline | 0)
			opts.Indent = "\t"
			return &opts
		}(), // opts fully replaces before (except for whitespace related flags)
	}, {
		in: fredtext.WithIndentPrefix("    "),
		want: func() *Struct {
			opts := DefaultOptions
			opts.Flags.Set(jsonflags.Indent | 1)
			opts.Flags.Set(jsonflags.IndentPrefix | 1)
			opts.Flags.Set(jsonflags.Multiline | 1)
			opts.Indent = "\t"
			opts.IndentPrefix = "    "
			return &opts
		}(),
	}, {
		in: &Struct{
			Flags: jsonflags.Flags{
				Presence: uint64(jsonflags.Deterministic | jsonflags.Indent | jsonflags.IndentPrefix),
				Values:   uint64(jsonflags.Indent | jsonflags.IndentPrefix),
			},
			CoderValues: CoderValues{Indent: "  ", IndentPrefix: "  "},
		},
		want: func() *Struct {
			opts := DefaultOptions
			opts.Flags.Set(jsonflags.Indent | 1)
			opts.Flags.Set(jsonflags.IndentPrefix | 1)
			opts.Flags.Set(jsonflags.Multiline | 1)
			opts.Indent = "  "
			opts.IndentPrefix = "  "
			return &opts
		}(),
	}, {
		in: ExperimentalSupportFormatTag(true),
		want: func() *Struct {
			opts := DefaultOptions
			opts.Flags.Set(jsonflags.Indent | 1)
			opts.Flags.Set(jsonflags.IndentPrefix | 1)
			opts.Flags.Set(jsonflags.Multiline | 1)
			opts.Flags.Set(jsonflags.FormatTagSupported | 1)
			opts.Indent = "  "
			opts.IndentPrefix = "  "
			return &opts
		}(),
	}, {
		in: &Struct{Flags: jsonflags.Flags{Presence: uint64(jsonflags.FormatTagSupported)}},
		want: func() *Struct {
			opts := DefaultOptions
			opts.Flags.Set(jsonflags.Indent | 1)
			opts.Flags.Set(jsonflags.IndentPrefix | 1)
			opts.Flags.Set(jsonflags.Multiline | 1)
			opts.Flags.Set(jsonflags.FormatTagSupported | 0)
			opts.Indent = "  "
			opts.IndentPrefix = "  "
			return &opts
		}(),
	}}
	got := new(Struct)
	for i, tt := range tests {
		got.Join(tt.in)
		if !reflect.DeepEqual(got, tt.want) {
			t.Fatalf("%d: Join:\n\tgot:  %+v\n\twant: %+v", i, got, tt.want)
		}
	}
}

func TestGet(t *testing.T) {
	opts := &Struct{
		Flags:        makeFlags(jsonflags.Indent|jsonflags.Deterministic|jsonflags.Marshalers|jsonflags.FormatTagSupported|1, jsonflags.Multiline|0),
		CoderValues:  CoderValues{Indent: "\t"},
		ArshalValues: ArshalValues{Marshalers: new(fred.Marshalers)},
	}
	if v, ok := fred.GetOption(nil, fredtext.AllowDuplicateNames); v || ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (false, false)", v, ok)
	}
	if v, ok := fred.GetOption(jsonflags.AllowInvalidUTF8|0, fredtext.AllowDuplicateNames); v || ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (false, false)", v, ok)
	}
	if v, ok := fred.GetOption(jsonflags.AllowDuplicateNames|0, fredtext.AllowDuplicateNames); v || !ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (false, true)", v, ok)
	}
	if v, ok := fred.GetOption(jsonflags.AllowDuplicateNames|1, fredtext.AllowDuplicateNames); !v || !ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (true, true)", v, ok)
	}
	if v, ok := fred.GetOption(Indent(""), fredtext.AllowDuplicateNames); v || ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (false, false)", v, ok)
	}
	if v, ok := fred.GetOption(Indent(" "), fredtext.WithIndent); v != " " || !ok {
		t.Errorf(`GetOption(..., WithIndent) = (%q, %v), want (" ", true)`, v, ok)
	}
	if v, ok := fred.GetOption(jsonflags.AllowDuplicateNames|1, fredtext.WithIndent); v != "" || ok {
		t.Errorf(`GetOption(..., WithIndent) = (%q, %v), want ("", false)`, v, ok)
	}
	if v, ok := fred.GetOption(opts, fredtext.AllowDuplicateNames); v || ok {
		t.Errorf("GetOption(..., AllowDuplicateNames) = (%v, %v), want (false, false)", v, ok)
	}
	if v, ok := fred.GetOption(opts, fred.Deterministic); !v || !ok {
		t.Errorf("GetOption(..., Deterministic) = (%v, %v), want (true, true)", v, ok)
	}
	if v, ok := fred.GetOption(opts, fredtext.Multiline); v || !ok {
		t.Errorf("GetOption(..., Multiline) = (%v, %v), want (false, true)", v, ok)
	}
	if v, ok := fred.GetOption(opts, fredtext.AllowInvalidUTF8); v || ok {
		t.Errorf("GetOption(..., AllowInvalidUTF8) = (%v, %v), want (false, false)", v, ok)
	}
	if v, ok := fred.GetOption(opts, fredtext.WithIndent); v != "\t" || !ok {
		t.Errorf(`GetOption(..., WithIndent) = (%q, %v), want ("\t", true)`, v, ok)
	}
	if v, ok := fred.GetOption(opts, fredtext.WithIndentPrefix); v != "" || ok {
		t.Errorf(`GetOption(..., WithIndentPrefix) = (%q, %v), want ("", false)`, v, ok)
	}
	if v, ok := fred.GetOption(opts, fred.WithMarshalers); v == nil || !ok {
		t.Errorf(`GetOption(..., WithMarshalers) = (%v, %v), want (non-nil, true)`, v, ok)
	}
	if v, ok := fred.GetOption(opts, fred.WithUnmarshalers); v != nil || ok {
		t.Errorf(`GetOption(..., WithUnmarshalers) = (%v, %v), want (nil, false)`, v, ok)
	}
	if v, ok := fred.GetOption(fred.DefaultOptions(), fred.WithMarshalers); v != nil || ok {
		t.Errorf(`GetOption(..., WithMarshalers) = (%v, %v), want (nil, false)`, v, ok)
	}
	if v, ok := fred.GetOption(opts, ExperimentalSupportFormatTag); !v || !ok {
		t.Errorf(`GetOption(..., ExperimentalSupportFormatTag) = (%v, %v), want (true, true)`, v, ok)
	}
	if v, ok := fred.GetOption(fred.DefaultOptions(), ExperimentalSupportFormatTag); v || ok {
		t.Errorf(`GetOption(..., ExperimentalSupportFormatTag) = (%v, %v), want (false, false)`, v, ok)
	}
}

var sink struct {
	Bool       bool
	String     string
	Marshalers *fred.Marshalers
}

func BenchmarkGetBool(b *testing.B) {
	b.ReportAllocs()
	opts := fred.DefaultOptions()
	for range b.N {
		sink.Bool, sink.Bool = fred.GetOption(opts, fredtext.AllowDuplicateNames)
	}
}

func BenchmarkGetIndent(b *testing.B) {
	b.ReportAllocs()
	opts := fred.DefaultOptions()
	for range b.N {
		sink.String, sink.Bool = fred.GetOption(opts, fredtext.WithIndent)
	}
}

func BenchmarkGetMarshalers(b *testing.B) {
	b.ReportAllocs()
	opts := fred.JoinOptions(fred.DefaultOptions(), fred.WithMarshalers(nil))
	for range b.N {
		sink.Marshalers, sink.Bool = fred.GetOption(opts, fred.WithMarshalers)
	}
}
