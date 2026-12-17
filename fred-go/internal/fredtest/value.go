// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fredtest

import (
	"encoding/base64"
	"math"
	"math/big"
	"reflect"
	"strconv"
	"strings"
	"time"

	"github.com/fred-format/fred/fred-go"
)

// GoValue converts a tree to what Unmarshal gives for an any value.
// It panics if no Go type holds the value.
func GoValue(tree any) any {
	switch tree := tree.(type) {
	case Number:
		if i, ok := new(big.Int).SetString(string(tree), 10); ok {
			if _, acc := i.Float64(); acc != big.Exact {
				return i
			}
		}
		f, err := strconv.ParseFloat(string(tree), 64)
		if err != nil {
			panic(err)
		}
		return f
	case []any:
		array := []any{}
		for _, v := range tree {
			array = append(array, GoValue(v))
		}
		return array
	case Object:
		object := map[string]any{}
		for _, m := range tree {
			object[m.Name] = GoValue(m.Value)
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
			panic(err)
		}
		return v
	}
	return tree
}

// Equal is reflect.DeepEqual, except that a NaN is equal to itself
// and that times are equal if they have the same instant and offset.
func Equal(x, y any) bool {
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
		return ok && x.Name == y.Name && (x.Meta == nil) == (y.Meta == nil) && Equal(x.Meta, y.Meta) && Equal(x.Value, y.Value)
	case []any:
		y, ok := y.([]any)
		if !ok || len(x) != len(y) {
			return false
		}
		for i := range x {
			if !Equal(x[i], y[i]) {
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
			if v2, ok := y[k]; !ok || !Equal(v, v2) {
				return false
			}
		}
		return true
	}
	return reflect.DeepEqual(x, y)
}
