// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fredtext

import (
	"errors"
	"io"
	"slices"

	"github.com/fred-format/fred/fred-go/internal/jsonflags"
	"github.com/fred-format/fred/fred-go/internal/jsonwire"
)

// This file has the parts of the encoder for the syntax that JSON lacks.

var errInvalidTag = errors.New("invalid tag name")

// classifyBuffer returns the kind of the token at the start of b, as
// decoderState.classify does. Here b has everything up to the end of the
// input.
func classifyBuffer(b []byte, isName bool) Kind {
	if len(b) == 0 {
		return invalidKind
	}
	c := b[0]
	switch {
	case jsonwire.IsNameStart(c):
		if isName {
			return lexName
		}
		switch string(b[:jsonwire.ScanBare(b, 0)]) {
		case "null", "true", "false":
			return Kind(c)
		case "inf", "nan":
			return lexSpecial
		}
		return '@'
	case c == '`' || c == '#' || c == '(' || c == ')' || c == '.':
		return Kind(c)
	case '0' <= c && c <= '9' && jsonwire.IsDateTime(b):
		return 'd'
	default:
		return Kind(c).normalize()
	}
}

// publicKind is like decoderState.public for the kinds of classifyBuffer.
func publicKind(k Kind) Kind {
	switch k {
	case lexName, lexRaw:
		return '"'
	case lexSpecial:
		return '0'
	case lexVoid:
		return '@'
	}
	return k
}

// bareName removes the quotes from the name at b[pos:]
// if the options ask for it and the name is an identifier.
func (e *encoderState) bareName(b []byte, pos int, isMeta bool) []byte {
	if !isMeta && !e.Flags.Get(jsonflags.BareKeys) {
		return b
	}
	if name := b[pos:]; len(name) > 2 && name[0] == '"' && jsonwire.IsName(name[1:len(name)-1]) {
		return b[:pos+copy(name, name[1:len(name)-1])]
	}
	return b
}

// insertName records the object name at b[pos:] after removing its quotes
// if the options ask for it.
func (e *encoderState) insertName(b []byte, pos int) ([]byte, error) {
	if !e.Flags.Get(jsonflags.AllowDuplicateNames) {
		if !e.Tokens.Last.isValidNamespace() {
			return b, errInvalidNamespace
		}
		if e.Tokens.Last.isActiveNamespace() && !e.Namespaces.Last().insertQuoted(b[pos:], false) {
			return b, wrapWithObjectName(ErrDuplicateName, b[pos:])
		}
	}
	if isMeta := e.Tokens.Last.isMeta(); isMeta || e.Flags.Get(jsonflags.BareKeys) {
		b = e.bareName(b, pos, isMeta)
	}
	e.Names.ReplaceLastQuotedOffset(pos) // only replace if insertQuoted succeeds
	return b, nil
}

// setTagOffset remembers where a tag starts, for appendVoid.
func (e *encoderState) setTagOffset(pos int) {
	e.tagOffsets = append(e.tagOffsets[:e.metaDepth], pos)
}

// appendVoid turns the tag before the next value into a nullary one,
// as in `.None`, instead of writing a null.
func (e *encoderState) appendVoid() {
	e.Buf = slices.Insert(e.Buf, e.tagOffsets[e.metaDepth], '.')
}

// writeMeta writes a BeginMeta or EndMeta token.
func (e *encoderState) writeMeta(k Kind) error {
	pos := len(e.Buf)
	if k == '(' {
		if err := e.Tokens.pushMeta(); err != nil {
			return wrapSyntacticError(e, err, pos, +1)
		}
		e.metaDepth++
		e.Names.push()
		if !e.Flags.Get(jsonflags.AllowDuplicateNames) {
			e.Namespaces.push()
		}
		e.Flags.Clear(jsonflags.TagFlags) // tags only apply to current depth
		e.Buf = append(e.Buf, '(')
		return nil
	}
	isEmpty := e.Tokens.Last.Length() == 0
	if err := e.Tokens.popMeta(); err != nil {
		return wrapSyntacticError(e, err, pos, +1)
	}
	e.metaDepth--
	e.Names.pop()
	if !e.Flags.Get(jsonflags.AllowDuplicateNames) {
		e.Namespaces.pop()
	}
	if isEmpty {
		e.Buf = jsonwire.TrimSuffixByte(e.Buf, '(') // same as no metadata
	} else {
		e.Buf = append(e.Buf, ')')
	}
	return nil
}

// space consumes whitespace and comments from a [Value].
func (e *encoderState) space(src []byte, n int) (int, error) {
	n += jsonwire.ConsumeWhitespace(src[n:])
	if n == len(src) || src[n] != '/' {
		return n, nil
	}
	m, err := jsonwire.ConsumeSpace(src[n:], !e.Flags.Get(jsonflags.AllowInvalidUTF8))
	return n + m, err
}

// nextByte is like space, but fails at the end of src.
func (e *encoderState) nextByte(src []byte, n int) (int, error) {
	n, err := e.space(src, n)
	if err == nil && n == len(src) {
		err = io.ErrUnexpectedEOF
	}
	return n, err
}

// reformatName parses an object name from the start of src and appends it to
// the end of dst.
func (e *encoderState) reformatName(dst, src []byte, isMeta bool) ([]byte, int, error) {
	pos := len(dst)
	n := jsonwire.ConsumeSimpleString(src)
	var err error
	switch k := classifyBuffer(src, true); {
	case n > 0:
		dst = append(dst, src[:n]...)
	case k == lexName || k == lexRaw:
		if k == lexName {
			n, err = jsonwire.ConsumeName(src)
		} else {
			n, err = jsonwire.ConsumeRaw(src, !e.Flags.Get(jsonflags.AllowInvalidUTF8))
		}
		if err != nil {
			return dst, n, err
		}
		dst, _ = jsonwire.AppendQuote(dst, jsonwire.UnquoteMayCopy(src[:n], false), &e.Flags)
	default:
		if dst, n, err = jsonwire.ReformatString(dst, src, &e.Flags); err != nil {
			return dst, n, err
		}
	}
	return e.bareName(dst, pos, isMeta), n, nil
}

// reformatOther is the part of reformatValue for what is not JSON.
func (e *encoderState) reformatOther(dst []byte, src Value, depth int) ([]byte, int, error) {
	var n int
	var err error
	switch k := classifyBuffer(src, false); k {
	case 'n':
		n, err = jsonwire.ConsumeKeyword(src, "null")
	case 'f':
		n, err = jsonwire.ConsumeKeyword(src, "false")
	case 't':
		n, err = jsonwire.ConsumeKeyword(src, "true")
	case 'd':
		_, n, err = jsonwire.ConsumeDateTime(src)
	case '0', lexSpecial:
		return jsonwire.ReformatNumber(dst, src, &e.Flags)
	case lexRaw:
		return jsonwire.ReformatString(dst, src, &e.Flags)
	case '#':
		if n, err = jsonwire.ConsumeBytes(src); err != nil {
			return dst, n, err
		}
		b, err := jsonwire.AppendDecodedBytes(nil, src[:n])
		return jsonwire.AppendBytes(dst, b), n, err
	case '@', lexVoid:
		return e.reformatTag(dst, src, depth, k == lexVoid)
	default:
		return dst, 0, jsonwire.NewInvalidCharacterError(src, "at start of value")
	}
	if err != nil {
		return dst, n, err
	}
	return append(dst, src[:n]...), n, nil // copy the token verbatim
}

// reformatTag parses a tagged value from the start of src and appends it to
// the end of dst.
func (e *encoderState) reformatTag(dst []byte, src Value, depth int, isVoid bool) ([]byte, int, error) {
	if depth == maxNestingDepth+1 {
		return dst, 0, errMaxDepth
	}
	e.tagDepth++
	defer func() { e.tagDepth-- }()
	pos := len(dst)
	n := 0
	if isVoid {
		n++
	}
	m, err := jsonwire.ConsumeName(src[n:])
	if err == nil && jsonwire.IsKeyword(src[n:][:m]) {
		return dst, n, errKeywordTag
	} else if err != nil {
		return dst, n + m, err
	}
	dst = append(dst, src[n:][:m]...)
	n += m

	next, err := e.space(src, n)
	if err == nil && next < len(src) && src[next] == '(' {
		if dst, m, err = e.reformatObject(dst, src[next:], depth+1); err != nil {
			if serr, ok := err.(*pointerSuffixError); ok {
				err = serr.error // point to the tagged value
			}
			return dst, next + m, err
		}
		n = next + m
		next, err = e.space(src, n)
	}
	if err != nil {
		return dst, next, err
	}
	if isVoid {
		return slices.Insert(dst, pos, '.'), n, nil
	}
	if next == len(src) {
		return dst, next, io.ErrUnexpectedEOF
	}
	switch src[next] {
	case ']', '}', ')':
		return dst, next, errMissingTagged
	case 'n':
		if classifyBuffer(src[next:], false) == 'n' {
			m, err := jsonwire.ConsumeKeyword(src[next:], "null")
			if err != nil {
				return dst, next + m, err
			}
			return slices.Insert(dst, pos, '.'), next + m, nil
		}
	}
	dst = append(dst, ' ')
	dst, m, err = e.reformatValue(dst, src[next:], depth+1)
	return dst, next + m, err
}

// reformatAppends parses the rest of an append stream from src[n:]
// and adds its items to the object or array at dst[pos:].
func (e *encoderState) reformatAppends(dst []byte, pos int, src Value, n, depth int, isObject bool) ([]byte, int, error) {
	next, err := e.space(src, n)
	if err != nil {
		return dst, next, err
	}
	if next == len(src) || src[next] != '*' || e.Flags.Get(jsonflags.RejectAppends) {
		return dst, n, nil
	}

	// Split what was already written.
	type item struct{ name, value []byte }
	var items []item
	byName := make(map[string]int)
	add := func(name, value []byte) {
		if isObject {
			// The last member with a name wins, at the position of the first.
			key := string(jsonwire.UnquoteMayCopy(name, false))
			if i, ok := byName[key]; ok {
				items[i].value = value
				return
			}
			byName[key] = len(items)
		}
		items = append(items, item{name, value})
	}
	d := getBufferedDecoder(slices.Clone(dst[pos:]), AllowDuplicateNames(true), AllowInvalidUTF8(true))
	defer putBufferedDecoder(d)
	d.ReadToken()
	for k := d.PeekKind(); k != ']' && k != '}'; k = d.PeekKind() {
		var flags jsonwire.ValueFlags
		var name []byte
		if isObject {
			name, _ = d.s.ReadValue(&flags)
		}
		value, err := d.s.ReadValue(&flags)
		if err != nil {
			panic("BUG: invalid output: " + err.Error())
		}
		add(name, value)
	}

	// Parse the new items.
	for next < len(src) && src[next] == '*' {
		if n, err = e.nextByte(src, next+1); err != nil {
			return dst, n, err
		}
		var name, value []byte
		var m int
		if isObject {
			if name, m, err = e.reformatName(nil, src[n:], false); err != nil {
				return dst, n + m, err
			}
			if n, err = e.nextByte(src, n+m); err != nil {
				return dst, n, err
			}
			if src[n] != ':' {
				return dst, n, jsonwire.NewInvalidCharacterError(src[n:], "after object name (expecting ':')")
			}
			if n, err = e.nextByte(src, n+1); err != nil {
				return dst, n, err
			}
		}
		if value, m, err = e.reformatValue(nil, src[n:], depth+1); err != nil {
			if isObject {
				err = wrapWithObjectName(err, name)
			} else {
				err = wrapWithArrayIndex(err, int64(len(items)))
			}
			return dst, n + m, err
		}
		n += m
		add(name, value)
		if next, err = e.space(src, n); err != nil {
			return dst, next, err
		}
	}

	// Write everything.
	start, end := byte('['), byte(']')
	if isObject {
		start, end = '{', '}'
	}
	dst = append(dst[:pos], start)
	for i, item := range items {
		if i > 0 {
			dst = append(dst, ',')
			if e.Flags.Get(jsonflags.SpaceAfterComma) {
				dst = append(dst, ' ')
			}
		}
		if e.Flags.Get(jsonflags.Multiline) {
			dst = e.AppendIndent(dst, depth-e.tagDepth+1)
		}
		if isObject {
			dst = append(append(dst, item.name...), ':')
			if e.Flags.Get(jsonflags.SpaceAfterColon) {
				dst = append(dst, ' ')
			}
		}
		dst = append(dst, item.value...)
	}
	if e.Flags.Get(jsonflags.Multiline) {
		dst = e.AppendIndent(dst, depth-e.tagDepth)
	}
	return append(dst, end), n, nil
}

// reformatObject parses a FRED object, or the metadata of a tag, from the
// start of src and appends it to the end of dst,
// reformatting whitespace and strings as needed.
// It returns the extended dst buffer and the number of consumed input bytes.
func (e *encoderState) reformatObject(dst []byte, src Value, depth int) ([]byte, int, error) {
	// Append object begin.
	sep, end := byte(':'), byte('}')
	isMeta := src[0] == '('
	if isMeta {
		sep, end = '=', ')'
	}
	if depth == maxNestingDepth+1 {
		return dst, 0, errMaxDepth
	}
	multiline := e.Flags.Get(jsonflags.Multiline) && !isMeta
	spaceAfterComma := e.Flags.Get(jsonflags.SpaceAfterComma) ||
		isMeta && e.Flags.Get(jsonflags.Multiline)

	spaceAfterColon := e.Flags.Get(jsonflags.SpaceAfterColon) && !isMeta
	bareKeys := e.Flags.Get(jsonflags.BareKeys)

	// Append (possible) object end.
	n, err := e.nextByte(src, 1)
	if err != nil {
		return dst, n, err
	}
	if src[n] == end {
		if !isMeta {
			dst = append(dst, '{', '}')
		}
		return dst, n + 1, nil
	}
	dst = append(dst, src[0])

	var names *objectNamespace
	if !e.Flags.Get(jsonflags.AllowDuplicateNames) {
		e.Namespaces.push()
		defer e.Namespaces.pop()
		names = e.Namespaces.Last()
	}
	depth++
	for {
		// Append optional newline and indentation.
		if multiline {
			dst = e.AppendIndent(dst, depth-e.tagDepth)
		}

		// Append object name.
		m := jsonwire.ConsumeSimpleString(src[n:])
		isVerbatim := m > 0
		if isVerbatim && !isMeta && !bareKeys {
			dst = append(dst, src[n:n+m]...) // copy simple names verbatim
		} else if dst, m, err = e.reformatName(dst, src[n:], isMeta); err != nil {
			return dst, n + m, err
		}
		quotedName := src[n : n+m]
		if names != nil && !names.insertRaw(quotedName, isVerbatim) {
			return dst, n, wrapWithObjectName(ErrDuplicateName, quotedName)
		}
		n += m

		// Append colon.
		n += jsonwire.ConsumeWhitespace(src[n:])
		if uint(len(src)) <= uint(n) || src[n] == '/' {
			if n, err = e.nextByte(src, n); err != nil {
				return dst, n, wrapWithObjectName(err, quotedName)
			}
		}
		if src[n] != sep {
			where := "after object name (expecting ':')"
			if isMeta {
				where = "after metadata name (expecting '=')"
			}
			err = jsonwire.NewInvalidCharacterError(src[n:], where)
			return dst, n, wrapWithObjectName(err, quotedName)
		}
		dst = append(dst, sep)
		if spaceAfterColon {
			dst = append(dst, ' ')
		}

		// Append object value.
		n++
		n += jsonwire.ConsumeWhitespace(src[n:])
		if uint(len(src)) <= uint(n) || src[n] == '/' {
			if n, err = e.nextByte(src, n); err != nil {
				return dst, n, wrapWithObjectName(err, quotedName)
			}
		}
		dst, m, err = e.reformatValue(dst, src[n:], depth)
		if err != nil {
			return dst, n + m, wrapWithObjectName(err, quotedName)
		}
		n += m

		// Append comma or object end.
		n += jsonwire.ConsumeWhitespace(src[n:])
		if uint(len(src)) <= uint(n) || src[n] == '/' {
			if n, err = e.nextByte(src, n); err != nil {
				return dst, n, err
			}
		}
		if src[n] == ',' {
			n++
			n += jsonwire.ConsumeWhitespace(src[n:])
			if uint(len(src)) <= uint(n) || src[n] == '/' {
				if n, err = e.nextByte(src, n); err != nil {
					return dst, n, err
				}
			}
		} else if c := src[n]; c != end && !isMemberStart(c) {
			what := stateTypeObject
			if isMeta {
				what |= stateMeta
			}
			return dst, n, jsonwire.NewInvalidCharacterError(src[n:], afterItem(what))
		}
		if src[n] == end {
			if multiline {
				dst = e.AppendIndent(dst, depth-e.tagDepth-1)
			}
			return append(dst, end), n + 1, nil
		}
		dst = append(dst, ',')
		if spaceAfterComma {
			dst = append(dst, ' ')
		}
	}
}

// reformatArray parses a FRED array from the start of src and
// appends it to the end of dst, reformatting whitespace and strings as needed.
// It returns the extended dst buffer and the number of consumed input bytes.
func (e *encoderState) reformatArray(dst []byte, src Value, depth int) ([]byte, int, error) {
	// Append array begin.
	if depth == maxNestingDepth+1 {
		return dst, 0, errMaxDepth
	}
	dst = append(dst, '[')

	// Append (possible) array end.
	n, err := e.nextByte(src, 1)
	if err != nil {
		return dst, n, err
	}
	if src[n] == ']' {
		return append(dst, ']'), n + 1, nil
	}

	depth++
	for idx := int64(0); ; idx++ {
		// Append optional newline and indentation.
		if e.Flags.Get(jsonflags.Multiline) {
			dst = e.AppendIndent(dst, depth-e.tagDepth)
		}

		// Append array value.
		var m int
		dst, m, err = e.reformatValue(dst, src[n:], depth)
		if err != nil {
			return dst, n + m, wrapWithArrayIndex(err, idx)
		}
		n += m

		// Append comma or array end.
		n += jsonwire.ConsumeWhitespace(src[n:])
		if uint(len(src)) <= uint(n) || src[n] == '/' {
			if n, err = e.nextByte(src, n); err != nil {
				return dst, n, err
			}
		}
		if src[n] == ',' {
			n++
			n += jsonwire.ConsumeWhitespace(src[n:])
			if uint(len(src)) <= uint(n) || src[n] == '/' {
				if n, err = e.nextByte(src, n); err != nil {
					return dst, n, err
				}
			}
		} else if c := src[n]; c != ']' && !isItemStart(c) {
			return dst, n, jsonwire.NewInvalidCharacterError(src[n:], afterItem(stateTypeArray))
		}
		if src[n] == ']' {
			if e.Flags.Get(jsonflags.Multiline) {
				dst = e.AppendIndent(dst, depth-e.tagDepth-1)
			}
			return append(dst, ']'), n + 1, nil
		}
		dst = append(dst, ',')
		if e.Flags.Get(jsonflags.SpaceAfterComma) {
			dst = append(dst, ' ')
		}
	}
}
