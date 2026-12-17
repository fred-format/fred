// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fred_test

import (
	"fmt"
	"log"
	"os"
	"strings"
	"testing"
	"time"

	"github.com/fred-format/fred/fred-go"
	"github.com/fred-format/fred/fred-go/fredtext"
)

type Service struct {
	Name    string    `fred:"name"`
	Started time.Time `fred:"started"`
	Key     []byte    `fred:"key"`
	Ports   []int     `fred:"ports"`
}

func Example() {
	input := `
{
  name: "api"
  started: 2026-12-11T03:00:00Z   // a date, without quotes
  key: #"aGVsbG8="
  ports: [80, 0x1F90]
}`

	var service Service
	if err := fred.Unmarshal([]byte(input), &service); err != nil {
		log.Fatal(err)
	}
	fmt.Println(service.Started.Year(), string(service.Key), service.Ports)

	output, err := fred.Marshal(service, fredtext.BareKeys(true))
	if err != nil {
		log.Fatal(err)
	}
	fmt.Println(string(output))

	// Output:
	// 2026 hello [80 8080]
	// {name:"api",started:2026-12-11T03:00:00Z,key:#"aGVsbG8=",ports:[80,8080]}
}

type Event interface{}

type Started struct{}

type Failed struct {
	Code int `fred:"code"`
}

func (Started) MarshalFREDTo(enc *fredtext.Encoder) error {
	if err := fred.WriteTag(enc, "started", nil); err != nil {
		return err
	}
	return enc.WriteToken(fredtext.Null)
}

func (f Failed) MarshalFREDTo(enc *fredtext.Encoder) error {
	if err := fred.WriteTag(enc, "failed", nil); err != nil {
		return err
	}
	type fields Failed // without this method
	return fred.MarshalEncode(enc, fields(f))
}

func unmarshalEvent(dec *fredtext.Decoder, event *Event) error {
	name, err := fred.ReadTag(dec, nil)
	if err != nil {
		return err
	}
	switch name {
	case "started":
		*event = Started{}
		return dec.SkipValue() // the null of .started
	case "failed":
		var failed Failed
		err := fred.UnmarshalDecode(dec, &failed)
		*event = failed
		return err
	default:
		return fmt.Errorf("unknown event %q", name)
	}
}

// The tag of a value can select the concrete type of an interface.
func ExampleReadTag() {
	unmarshalers := fred.WithUnmarshalers(fred.UnmarshalFromFunc(unmarshalEvent))

	var events []Event
	if err := fred.Unmarshal([]byte(`[.started, failed {code: 0xFF}]`), &events, unmarshalers); err != nil {
		log.Fatal(err)
	}
	fmt.Printf("%#v\n", events)

	output, err := fred.Marshal(events)
	if err != nil {
		log.Fatal(err)
	}
	fmt.Println(string(output))

	// Output:
	// []fred_test.Event{fred_test.Started{}, fred_test.Failed{Code:255}}
	// [.started,failed {"code":255}]
}

// The metadata of a tag is a struct or a map.
func ExampleReadTag_metadata() {
	dec := fredtext.NewDecoder(strings.NewReader(`Length (unit="cm") 12.5`))

	var meta struct {
		Unit string `fred:"unit"`
	}
	name, err := fred.ReadTag(dec, &meta)
	if err != nil {
		log.Fatal(err)
	}
	var value float64
	if err := fred.UnmarshalDecode(dec, &value); err != nil {
		log.Fatal(err)
	}
	fmt.Println(name, meta.Unit, value)

	// Output:
	// Length cm 12.5
}

// A value of any type keeps the tags.
func ExampleTag() {
	var v any
	if err := fred.Unmarshal([]byte(`Some (a=1) [2, .None]`), &v); err != nil {
		log.Fatal(err)
	}
	tag := v.(fred.Tag)
	fmt.Println(tag.Name, tag.Meta, tag.Value)

	// Output:
	// Some map[a:1] [2 {None map[] <nil>}]
}

// TestReadme checks that the lines of code in the README are in the examples.
func TestReadme(t *testing.T) {
	read := func(name string) string {
		b, err := os.ReadFile(name)
		if err != nil {
			t.Fatal(err)
		}
		return string(b)
	}
	source := make(map[string]bool)
	for line := range strings.Lines(read("example_readme_test.go")) {
		source[strings.TrimPrefix(strings.TrimSpace(line), "// ")] = true
	}
	blocks := strings.Split(read("README.md"), "```go\n")[1:]
	if len(blocks) == 0 {
		t.Error("the README has no code")
	}
	for _, block := range blocks {
		block, _, _ = strings.Cut(block, "```")
		for line := range strings.Lines(block) {
			if !source[strings.TrimPrefix(strings.TrimSpace(line), "// ")] {
				t.Errorf("not in the examples: %s", line)
			}
		}
	}
}
