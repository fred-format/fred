// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fredtext_test

import (
	"bytes"
	"errors"
	"io"
	"math"
	"strings"
	"testing"

	"github.com/fred-format/fred/fred-go/fredtext"
)

func writeTokens(t *testing.T, toks []fredtext.Token, opts ...fredtext.Options) string {
	t.Helper()
	var out strings.Builder
	enc := fredtext.NewEncoder(&out, opts...)
	for _, tok := range toks {
		if err := enc.WriteToken(tok); err != nil {
			t.Fatalf("WriteToken(%v) error: %v after %q", tok, err, out.String())
		}
	}
	return strings.TrimSuffix(out.String(), "\n")
}

func TestWriteTokens(t *testing.T) {
	tagged := []fredtext.Token{
		fredtext.BeginArray,
		fredtext.Tag("Some"), fredtext.BeginMeta, fredtext.String("k"), fredtext.Int(1),
		fredtext.String("a b"), fredtext.Tag("None"), fredtext.Null, fredtext.EndMeta, fredtext.Float(math.Inf(-1)),
		fredtext.Tag("None"), fredtext.Null,
		fredtext.Tag("a"), fredtext.Tag("b"), fredtext.BeginMeta, fredtext.EndMeta, fredtext.Null,
		fredtext.Null,
		fredtext.Tag("a"), fredtext.BeginObject, fredtext.String("x"), fredtext.Bytes([]byte("hi")),
		fredtext.String("y z"), fredtext.Date("12:00:00"), fredtext.EndObject,
		fredtext.EndArray,
	}
	for _, tt := range []struct {
		opts []fredtext.Options
		want string
	}{
		{nil, `[Some(k=1,"a b"=.None) -inf,.None,a .b,null,a {"x":#"aGk=","y z":12:00:00}]`},
		{[]fredtext.Options{fredtext.BareKeys(true), fredtext.SpaceAfterComma(true), fredtext.SpaceAfterColon(true)},
			`[Some(k=1, "a b"=.None) -inf, .None, a .b, null, a {x: #"aGk=", "y z": 12:00:00}]`},
		{[]fredtext.Options{fredtext.WithIndent("  ")}, `[
  Some(k=1, "a b"=.None) -inf,
  .None,
  a .b,
  null,
  a {
    "x": #"aGk=",
    "y z": 12:00:00
  }
]`},
	} {
		got := writeTokens(t, tagged, tt.opts...)
		if got != tt.want {
			t.Errorf("WriteToken:\ngot  %s\nwant %s", got, tt.want)
		}

		// The same text as a value.
		var out strings.Builder
		enc := fredtext.NewEncoder(&out, tt.opts...)
		if err := enc.WriteValue(fredtext.Value(tt.want)); err != nil {
			t.Error(err)
		} else if got := strings.TrimSuffix(out.String(), "\n"); got != tt.want {
			t.Errorf("WriteValue:\ngot  %s\nwant %s", got, tt.want)
		}
	}
}

func TestWriteTokenErrors(t *testing.T) {
	for _, tt := range []struct {
		before []fredtext.Token
		tok    fredtext.Token
		want   string
	}{
		{nil, fredtext.BeginMeta, "metadata"},
		{[]fredtext.Token{fredtext.Null}, fredtext.BeginMeta, "metadata"},
		{[]fredtext.Token{fredtext.Tag("a"), fredtext.BeginMeta, fredtext.EndMeta}, fredtext.BeginMeta, "metadata"},
		{[]fredtext.Token{fredtext.BeginArray}, fredtext.EndMeta, ""},
		{[]fredtext.Token{fredtext.BeginArray, fredtext.Tag("a")}, fredtext.EndArray, "missing value after tag"},
		{[]fredtext.Token{fredtext.Tag("a"), fredtext.BeginMeta}, fredtext.EndObject, ""},
		{[]fredtext.Token{fredtext.Tag("a"), fredtext.BeginMeta}, fredtext.Int(1), "name"},
		{[]fredtext.Token{fredtext.BeginObject}, fredtext.Tag("a"), "name"},
		{[]fredtext.Token{fredtext.BeginObject}, fredtext.Date("2026-12-11"), "name"},
		{nil, fredtext.Tag(""), "invalid tag name"},
		{nil, fredtext.Tag("a b"), "invalid tag name"},
		{nil, fredtext.Tag(".a"), "invalid tag name"},
		{nil, fredtext.Tag("nan"), "invalid tag name"},
		{nil, fredtext.Date("2026-02-29"), "day"},
		{nil, fredtext.Date("now"), ""},
		{nil, fredtext.Date(""), ""},
		{nil, fredtext.Date("12:00:00 1"), ""},
	} {
		enc := fredtext.NewEncoder(new(strings.Builder))
		for _, tok := range tt.before {
			if err := enc.WriteToken(tok); err != nil {
				t.Fatal(err)
			}
		}
		depth, offset := enc.StackDepth(), enc.OutputOffset()
		err := enc.WriteToken(tt.tok)
		if serr := new(fredtext.SyntacticError); !errors.As(err, &serr) || !strings.Contains(err.Error(), tt.want) {
			t.Errorf("%v: WriteToken(%v) = %v, want %q", tt.before, tt.tok, err, tt.want)
		}
		if enc.StackDepth() != depth || enc.OutputOffset() != offset {
			t.Errorf("%v: WriteToken(%v) changed the encoder", tt.before, tt.tok)
		}
	}
}

func TestFormatValue(t *testing.T) {
	compact := func(v *fredtext.Value) error { return v.Compact() }
	canonical := func(v *fredtext.Value) error { return v.Canonicalize() }
	format := func(opts ...fredtext.Options) func(v *fredtext.Value) error {
		return func(v *fredtext.Value) error { return v.Format(opts...) }
	}
	for _, tt := range []struct {
		format   func(*fredtext.Value) error
		in, want string
	}{
		{compact, "// a\n[1 2, // b\n 3,] // c", `[1,2,3]`},
		{compact, "{a: 1 null: 2 `b\"`: 3 \"c\\u0064\" : 4}", `{"a":1,"null":2,"b\"":3,"c\u0064":4}`},
		{compact, "[1_000 0xF_f `raw\\` #\" aG k\" 1989-10-14 nan]", "[1_000,0xF_f,`raw\\`,#\"aGk=\",1989-10-14,nan]"},
		{format(), "[1_000 0xF_f `raw\\`]", `[1_000,0xF_f,"raw\\"]`},
		{compact, "[]", "[]"},
		{compact, "[] * 1 * [2]", "[1,[2]]"},
		{compact, "[1 2]\n* a 3\n* .b", "[1,2,a 3,.b]"},
		{compact, "{a: 1, b: 2}\n* \"\\u0061\": 3 * c: {}", `{"a":3,"b":2,"c":{}}`},
		{format(fredtext.WithIndent(" ")), "[1] * {a: 1} * []", "[\n 1,\n {\n  \"a\": 1\n },\n []\n]"},
		{compact, "a ( ) b(x=1 y = [c 1],)null", `a .b(x=1,y=[c 1])`},
		{compact, ". a", ""},
		{compact, "a // c\n .b", "a .b"},
		{format(fredtext.BareKeys(true)), `{"a":1,"":2,"a b":3,"é":4,"1":5,"true":6}`, `{a:1,"":2,"a b":3,é:4,"1":5,true:6}`},
		{canonical, "{b: 0x10, a: t(z=1_0 y=1.50) 1e2, c: [inf]}", `{"a":t(y=1.5,z=10) 100,"b":16,"c":[inf]}`},
	} {
		v := fredtext.Value(tt.in)
		err := tt.format(&v)
		if tt.want == "" {
			if err == nil {
				t.Errorf("%q gives %q, want an error", tt.in, v)
			}
		} else if err != nil || string(v) != tt.want {
			t.Errorf("%q gives %q (error %v), want %q", tt.in, v, err, tt.want)
		}
	}
}

func TestValueKind(t *testing.T) {
	for in, want := range map[string]fredtext.Kind{
		"":              fredtext.KindInvalid,
		" // c":         fredtext.KindInvalid,
		" // c\n null":  fredtext.KindNull,
		"nullable 1":    fredtext.KindTag,
		".None":         fredtext.KindTag,
		"inf":           fredtext.KindNumber,
		"-inf":          fredtext.KindNumber,
		"0x1":           fredtext.KindNumber,
		"12:00:00":      fredtext.KindDate,
		"`raw`":         fredtext.KindString,
		`#""`:           fredtext.KindBytes,
		"true":          fredtext.KindTrue,
		"// c\n{a: 1}":  fredtext.KindBeginObject,
		"[1] * 2":       fredtext.KindBeginArray,
		"; not a value": fredtext.KindInvalid,
	} {
		if got := fredtext.Value(in).Kind(); got != want {
			t.Errorf("Value(%q).Kind() = %v, want %v", in, got, want)
		}
	}
}

func TestNumberTokens(t *testing.T) {
	dec := fredtext.NewDecoder(strings.NewReader("0xFFFF_FFFF_FFFF_FFFF -1_0 0b101 0o17 1_0.5_0 inf -inf 0x1_0000_0000_0000_0000"))
	next := func() fredtext.Token {
		tok, err := dec.ReadToken()
		if err != nil || tok.Kind() != fredtext.KindNumber {
			t.Fatalf("ReadToken = %v, %v", tok, err)
		}
		return tok
	}
	if v, err := next().Uint(); v != math.MaxUint64 || err != nil {
		t.Errorf("Uint = %v, %v", v, err)
	}
	if v, err := next().Int(); v != -10 || err != nil {
		t.Errorf("Int = %v, %v", v, err)
	}
	if v, err := next().Int(); v != 5 || err != nil {
		t.Errorf("Int = %v, %v", v, err)
	}
	if v, err := next().Float(); v != 15 || err != nil {
		t.Errorf("Float = %v, %v", v, err)
	}
	if v, err := next().Float(); v != 10.5 || err != nil {
		t.Errorf("Float = %v, %v", v, err)
	}
	if v, err := next().Float(); !math.IsInf(v, 1) || err != nil {
		t.Errorf("Float = %v, %v", v, err)
	}
	if v, err := next().Float32(); !math.IsInf(float64(v), -1) || err != nil {
		t.Errorf("Float32 = %v, %v", v, err)
	}
	tok := next()
	if v, err := tok.Uint(); err == nil {
		t.Errorf("Uint = %v, want an error", v)
	}
	if v, err := tok.Float(); v != 1<<64 || err != nil {
		t.Errorf("Float = %v, %v", v, err)
	}
}

// TestTokensOutliveTheBuffer checks that Clone keeps the kind of every token.
func TestCloneTokens(t *testing.T) {
	in := `[a(k=1)` + " `x` " + `{b: 12:00:00} #"aGk=" inf 0x1 .c]`
	dec := fredtext.NewDecoder(strings.NewReader(in))
	var toks []fredtext.Token
	for {
		tok, err := dec.ReadToken()
		if err == io.EOF {
			break
		} else if err != nil {
			t.Fatal(err)
		}
		clone := tok.Clone()
		if clone.Kind() != tok.Kind() || clone.String() != tok.String() {
			t.Errorf("Clone of %v (%v) is %v (%v)", tok, tok.Kind(), clone, clone.Kind())
		}
		toks = append(toks, clone)
	}
	want := `[a(k=1) "x",{"b":12:00:00},#"aGk=",inf,0x1,.c]`
	if got := writeTokens(t, toks); got != want {
		t.Errorf("got  %s\nwant %s", got, want)
	}
}

func TestDepthLimit(t *testing.T) {
	const limit = 10000
	for _, tt := range []struct{ open, close string }{
		{"[", "]"},
		{"{a:", "}"},
		{"a ", ""},
		{"a(b=", ") 1"}, // two levels: the tag and its metadata
		{"[a ", "]"},
	} {
		for _, levels := range []int{limit, limit + 1} {
			n := levels / min(len(tt.open), 2)
			switch tt.open {
			case "{a:", "a ":
				n = levels
			case "a(b=", "[a ":
				n = (levels + 1) / 2
			}
			in := strings.Repeat(tt.open, n) + "1" + strings.Repeat(tt.close, n)
			if tt.open == "[" {
				n = levels
				in = strings.Repeat(tt.open, n) + strings.Repeat(tt.close, n)
			}
			wantErr := levels > limit

			dec := fredtext.NewDecoder(strings.NewReader(in))
			_, errValue := dec.ReadValue()
			dec = fredtext.NewDecoder(strings.NewReader(in))
			enc := fredtext.NewEncoder(new(bytes.Buffer))
			var errToken, errEncoder error
			for errToken == nil && errEncoder == nil {
				var tok fredtext.Token
				if tok, errToken = dec.ReadToken(); errToken == nil {
					errEncoder = enc.WriteToken(tok)
				}
			}
			if errToken == io.EOF {
				errToken = nil
			}
			v := fredtext.Value(in)
			for name, err := range map[string]error{
				"ReadValue": errValue, "ReadToken": errToken, "WriteToken": errEncoder,
				"WriteValue": fredtext.NewEncoder(new(bytes.Buffer)).WriteValue(v), "Format": v.Format(),
			} {
				if (err != nil) != wantErr && !(name == "WriteToken" && errToken != nil) {
					t.Errorf("%s with %d levels of %q: error = %v", name, levels, tt.open, err)
				}
			}
		}
	}
}

func TestPointers(t *testing.T) {
	for _, tt := range []struct{ in, want string }{
		{`{a: [1 ;]}`, "/a"},
		{`{a: [1 b ;]}`, "/a/1"},
		{`{a: b(c=;) 1}`, "/a"}, // JSON pointers cannot point to metadata
		{`{a: b(c=1) [0 ;]}`, "/a"},
		{"{a: 1} * a: 2 * b: ;", "/b"},
		{"[1] * 2 * ;", "/2"},
		{"{`x\"y`: ;}", `/x"y`},
		{"{a: 2026-02-29}", "/a"},
	} {
		_, errValue := fredtext.NewDecoder(strings.NewReader(tt.in)).ReadValue()
		dec := fredtext.NewDecoder(strings.NewReader(tt.in))
		var errToken error
		for errToken == nil {
			_, errToken = dec.ReadToken()
		}
		for name, err := range map[string]error{
			"ReadValue": errValue, "ReadToken": errToken,
			"WriteValue": fredtext.NewEncoder(new(bytes.Buffer)).WriteValue(fredtext.Value(tt.in)),
		} {
			if serr := new(fredtext.SyntacticError); !errors.As(err, &serr) {
				t.Errorf("%s(%s) error = %v", name, tt.in, err)
			} else if string(serr.JSONPointer) != tt.want {
				t.Errorf("%s(%s) error = %v, want pointer %q", name, tt.in, err, tt.want)
			}
		}
	}
}

func TestAppendStream(t *testing.T) {
	in := "{a: 1}\n* b: 2\n* a: 3\n"
	// A member that is appended twice is not a duplicate, but these are.
	for in, valid := range map[string]bool{
		in: true, "{a: 1, a: 2}": false, "{a: 1} * b: {c: 1, c: 2}": false,
		"[1] * 2": true, "[1] * {a: 1, a: 1}": false, "x(a=1 a=2) 1": false,
	} {
		if err := readAllTokens(in); (err == nil) != valid {
			t.Errorf("ReadToken(%s): error = %v, want valid = %v", in, err, valid)
		}
		if fredtext.Value(in).IsValid() != valid {
			t.Errorf("IsValid(%s) = %v", in, !valid)
		}
		v := fredtext.Value(in)
		if err := v.Format(); (err == nil) != valid {
			t.Errorf("Format(%s): error = %v, want valid = %v", in, err, valid)
		}
	}
	if err := readAllTokens(in, fredtext.RejectAppends(true)); err == nil {
		t.Errorf("RejectAppends: no error")
	}
	if fredtext.Value(in).IsValid(fredtext.RejectAppends(true)) {
		t.Errorf("RejectAppends: IsValid = true")
	}
}

func readAllTokens(in string, opts ...fredtext.Options) error {
	dec := fredtext.NewDecoder(strings.NewReader(in), opts...)
	for {
		if _, err := dec.ReadToken(); err == io.EOF {
			return nil
		} else if err != nil {
			return err
		}
	}
}

// TestSkip checks that SkipValue skips a tag with its metadata and value.
func TestSkip(t *testing.T) {
	dec := fredtext.NewDecoder(strings.NewReader("[a(b=[1]) c {d: .e} .f 2]"))
	dec.ReadToken()
	for range 2 {
		if err := dec.SkipValue(); err != nil {
			t.Fatal(err)
		}
	}
	if tok, err := dec.ReadToken(); err != nil || tok.String() != "2" {
		t.Errorf("ReadToken = %v, %v", tok, err)
	}
}
