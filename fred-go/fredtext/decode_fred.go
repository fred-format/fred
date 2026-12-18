// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package fredtext

import (
	"errors"
	"io"
	"strings"
	"unicode/utf8"

	"github.com/fred-format/fred/fred-go/internal/jsonflags"
	"github.com/fred-format/fred/fred-go/internal/jsonwire"
)

// The methods in decode.go read JSON directly. This file has the rest of the
// FRED grammar: comments, optional commas, the other kinds of scalars, tags
// and append streams.

// Kinds of tokens as the decoder sees them.
// They extend the public ones, which decoderState.public returns.
const (
	lexName    Kind = 'a' // identifier used as an object name
	lexRaw     Kind = '`' // raw string
	lexSpecial Kind = 'i' // inf, -inf or nan
	lexVoid    Kind = '.' // tag with an implicit null

	// Tokens with no text of their own.
	lexVoidNull  Kind = 1 // the value of a nullary tag
	lexEndAppend Kind = 2 // end of an array or object with appended items
)

var (
	errMetaValue  = errors.New("metadata is not a value (read it with ReadToken)")
	errAppendEnd  = errors.New("no value before the end of the append stream")
	errKeywordTag = errors.New("invalid tag name (null, true, false, inf and nan are reserved)")
)

// kindStrings has the value of [Token.str] for raw tokens
// whose kind is not evident from the first byte.
var kindStrings = [256]string{'"': `"`, '0': "0", '#': "#", 'd': "d", '@': "@", '(': "(", ')': ")"}

// public returns the kind that the API reports.
func (d *decoderState) public(k Kind) Kind {
	switch k {
	case lexName, lexRaw:
		return '"'
	case lexSpecial:
		return '0'
	case lexVoid:
		return '@'
	case lexVoidNull:
		return 'n'
	case lexEndAppend:
		if d.Tokens.Last.isObject() {
			return '}'
		}
		return ']'
	case '(':
		if d.MetaObject == len(d.Tokens.Stack)+1 {
			return '{'
		}
	case ')':
		if d.MetaObject == len(d.Tokens.Stack) {
			return '}'
		}
	}
	return k
}

// isNumberDelim reports whether the number that ends at offset n is complete.
// A ':' means that it is the hour of a time.
func isNumberDelim(b []byte, n int) bool {
	return jsonwire.DelimAt(b, n) && b[n] != ':'
}

// delimAt reports whether the literal that ends at pos is complete.
func (d *decoderState) delimAt(pos int) bool {
	return jsonwire.DelimAt(d.buf, pos) || d.rd == nil && pos == len(d.buf)
}

// numberDelimAt is like delimAt for a number.
func (d *decoderState) numberDelimAt(pos int) bool {
	return d.delimAt(pos) && (pos == len(d.buf) || d.buf[pos] != ':')
}

// mayBeDate reports whether a token that starts with a digit needs d.next
// to tell a number from a date or time.
func (d *decoderState) mayBeDate(b []byte) bool {
	if len(b) < len("2006-") {
		return d.rd != nil || len(b) > 2 && b[2] == ':'
	}
	return b[2] == ':' || b[4] == '-' && b[3] >= '0'
}

// isItemStart reports whether c may start a name or a value,
// and so follow another one without a comma.
func isItemStart(c byte) bool {
	return Kind(c).normalize() != invalidKind && c != '}' && c != ']' ||
		jsonwire.IsNameStart(c) || c == '`' || c == '#' || c == '.'
}

// isMemberStart is like isItemStart for a name.
func isMemberStart(c byte) bool {
	return c == '"' || c == '`' || jsonwire.IsNameStart(c)
}

// afterItem says where an invalid character is.
func afterItem(e stateEntry) string {
	switch {
	case e.isMeta():
		return "after metadata value (expecting ',' or ')')"
	case e.isObject():
		return "after object value (expecting ',' or '}')"
	default:
		return "after array element (expecting ',' or ']')"
	}
}

// next finds the next token, from the end of the previous one.
// It accepts all of FRED, and returns the offset and the kind of the token.
// The token itself may still be invalid.
func (d *decoderState) next() (pos int, k Kind, err error) {
	last := d.Tokens.Last
	nested := len(d.Tokens.Stack) > 0

	pos, err = d.consumeWhitespace(d.prevEnd)
	if err != nil {
		if err == io.ErrUnexpectedEOF {
			switch {
			case last.isNullary():
				return d.prevEnd, lexVoidNull, nil
			case last.IsAppend() && !last.HasTag() && !last.needObjectValue():
				return d.prevEnd, lexEndAppend, nil
			case !nested && !last.HasTag():
				err = io.EOF // EOF possibly if no Tokens present after top-level value
			}
		}
		return pos, invalidKind, wrapSyntacticError(d, err, pos, 0)
	}

	// Consume the delimiter.
	invalid := func(where string) error {
		return wrapSyntacticError(d, jsonwire.NewInvalidCharacterError(d.buf[pos:], where), pos, 0)
	}
	where := "at start of value"
	var isName bool
	switch c := d.buf[pos]; {
	case last.HasTag():
		switch {
		case c == '(' && last.mayMeta():
			return pos, '(', nil
		case last.isNullary():
			return d.prevEnd, lexVoidNull, nil
		case c == ']' || c == '}' || c == ')':
			return pos, invalidKind, wrapSyntacticError(d, errMissingTagged, pos, 0)
		}
		where = "after tag (expecting a value)"
	case last.needObjectValue():
		if last.isMeta() && c != '=' {
			return pos, invalidKind, invalid("after metadata name (expecting '=')")
		} else if !last.isMeta() && c != ':' {
			return pos, invalidKind, invalid("after object name (expecting ':')")
		}
		if pos, err = d.consumeWhitespace(pos + 1); err != nil {
			return pos, invalidKind, wrapSyntacticError(d, err, pos, 0)
		}
	case last.IsAppend():
		if c != '*' {
			return d.prevEnd, lexEndAppend, nil
		}
		if pos, err = d.consumeWhitespace(pos + 1); err != nil {
			return pos, invalidKind, wrapSyntacticError(d, err, pos, 0)
		}
		if c := d.buf[pos]; c == ']' || c == '}' || c == ')' {
			return pos, invalidKind, invalid("after '*'")
		}
		isName = last.isObject()
	case nested:
		isName = last.isObject()
		if last.Length() > 0 {
			if c == ',' {
				if pos, err = d.consumeWhitespace(pos + 1); err != nil {
					return pos, invalidKind, wrapSyntacticError(d, err, pos, 0)
				}
			} else {
				where = afterItem(last)
			}
		}
	}

	if isName {
		k = d.classifyName(pos)
	} else if pos, k, err = d.classify(pos); err != nil {
		return pos, invalidKind, wrapSyntacticError(d, err, pos, +1)
	}
	switch k {
	case ']', '}':
		// An append stream continues a top-level array or object. See whether
		// this is the end of it or only of its first part.
		if len(d.Tokens.Stack) == 1 && last&(stateSlow|stateTagged) == 0 &&
			last.isObject() == (k == '}') && !last.needObjectValue() && !d.Flags.Get(jsonflags.RejectAppends) {
			absPos := d.baseOffset + int64(pos)
			next, err := d.consumeWhitespace(pos + 1)
			pos = int(absPos - d.baseOffset)
			if err != nil && err != io.ErrUnexpectedEOF {
				return pos, invalidKind, wrapSyntacticError(d, err, next, 0)
			}
			if err == nil && d.buf[next] == '*' {
				d.Tokens.Last |= stateAppend
				d.prevStart, d.prevEnd = pos+1, pos+1
				return d.next()
			}
		}
	case '(', invalidKind:
		if c := d.buf[pos]; c == ',' || c == ':' || strings.HasPrefix(where, "after ") {
			return pos, invalidKind, invalid(where)
		}
		err = jsonwire.NewInvalidCharacterError(d.buf[pos:], where)
		return pos, invalidKind, wrapSyntacticError(d, err, pos, +1)
	}
	return pos, k, nil
}

// classifyName returns the kind of the token at pos, which may be a name.
func (d *decoderState) classifyName(pos int) Kind {
	c := d.buf[pos]
	switch {
	case jsonwire.IsNameStart(c):
		return lexName
	case c == '`' || c == '#' || c == '(' || c == ')' || c == '.':
		return Kind(c)
	}
	return Kind(c).normalize()
}

// classify returns the kind of the token at pos, which may be a value.
// It may fetch more input, so it also returns the new value of pos.
func (d *decoderState) classify(pos int) (newPos int, k Kind, err error) {
	c := d.buf[pos]
	switch {
	case jsonwire.IsNameStart(c):
		pos, n, err := d.scanBare(pos)
		if err != nil {
			return pos, invalidKind, err
		}
		switch string(d.buf[pos : pos+n]) {
		case "null", "true", "false":
			return pos, Kind(c), nil
		case "inf", "nan":
			return pos, lexSpecial, nil
		}
		return pos, '@', nil
	case '0' <= c && c <= '9':
		for len(d.buf)-pos < len("2006-") {
			absPos := d.baseOffset + int64(pos)
			err = d.fetch() // will mutate d.buf and invalidate pos
			pos = int(absPos - d.baseOffset)
			if err == io.ErrUnexpectedEOF {
				break
			} else if err != nil {
				return pos, invalidKind, err
			}
		}
		if jsonwire.IsDateTime(d.buf[pos:]) {
			return pos, 'd', nil
		}
		return pos, '0', nil
	default:
		return pos, d.classifyName(pos), nil
	}
}

// scanBare finds the length of an unquoted token.
func (d *decoderState) scanBare(pos int) (newPos, n int, err error) {
	for {
		n = jsonwire.ScanBare(d.buf[pos:], n)
		if !d.needMore(pos + n) {
			return pos, n, nil
		}
		absPos := d.baseOffset + int64(pos)
		err = d.fetch() // will mutate d.buf and invalidate pos
		pos = int(absPos - d.baseOffset)
		if err != nil {
			if err == io.ErrUnexpectedEOF {
				err = nil
			}
			return pos, n, err
		}
	}
}

// consumeComment consumes the comment at pos, up to the line feed or the end
// of the input.
func (d *decoderState) consumeComment(pos int) (newPos int, err error) {
	var n int
	for {
		n, err = jsonwire.ScanComment(d.buf[pos:], n)
		if err == io.ErrUnexpectedEOF {
			absPos := d.baseOffset + int64(pos)
			err = d.fetch() // will mutate d.buf and invalidate pos
			pos = int(absPos - d.baseOffset)
			if err == nil {
				continue
			}
			if err != io.ErrUnexpectedEOF {
				return pos, err
			}
			err = nil
			if n == 0 { // only one '/'
				err = jsonwire.NewInvalidCharacterError(d.buf[pos:], "(expecting a comment, '//')")
			}
		}
		if err != nil {
			return pos, err
		}
		if !d.Flags.Get(jsonflags.AllowInvalidUTF8) && !utf8.Valid(d.buf[pos:pos+n]) {
			return pos, jsonwire.ErrInvalidUTF8
		}
		return pos + n, nil
	}
}

// consumeScalar consumes a token of a kind that classify returned,
// except for those that nest.
func (d *decoderState) consumeScalar(flags *jsonwire.ValueFlags, pos int, k Kind) (newPos int, err error) {
	var n int
	switch k {
	case '"':
		return d.consumeString(flags, pos)

	case lexName:
		flags.Join(jsonwire.NonVerbatim)
		if n = jsonwire.ConsumeSimpleName(d.buf[pos:]); n > 0 {
			return pos + n, nil
		}

	case '#':
		for {
			if n, err = jsonwire.ScanBytes(d.buf[pos:], n); err != io.ErrUnexpectedEOF {
				break
			}
			absPos := d.baseOffset + int64(pos)
			err = d.fetch() // will mutate d.buf and invalidate pos
			pos = int(absPos - d.baseOffset)
			if err == io.ErrUnexpectedEOF {
				break // ConsumeBytes reports the error
			} else if err != nil {
				return pos, err
			}
		}
		n, err = jsonwire.ConsumeBytes(d.buf[pos:])
		return pos + n, err

	case lexRaw:
		flags.Join(jsonwire.NonVerbatim)
		var state jsonwire.RawScanState
		for {
			if n, _, err = jsonwire.ScanRaw(d.buf[pos:], n, &state); err != io.ErrUnexpectedEOF {
				break
			}
			absPos := d.baseOffset + int64(pos)
			err = d.fetch() // will mutate d.buf and invalidate pos
			pos = int(absPos - d.baseOffset)
			if err == io.ErrUnexpectedEOF {
				break // ConsumeRaw reports the error, if any
			} else if err != nil {
				return pos, err
			}
		}
		n, err = jsonwire.ConsumeRaw(d.buf[pos:pos+n], !d.Flags.Get(jsonflags.AllowInvalidUTF8))
		return pos + n, err
	}

	// The rest has no quotes.
	if pos, _, err = d.scanBare(pos); err != nil {
		return pos, err
	}
	b := d.buf[pos:]
	switch k {
	case 'n':
		n, err = jsonwire.ConsumeKeyword(b, "null")
	case 'f':
		n, err = jsonwire.ConsumeKeyword(b, "false")
	case 't':
		n, err = jsonwire.ConsumeKeyword(b, "true")
	case '0', lexSpecial:
		n, err = jsonwire.ConsumeFREDNumber(b)
	case 'd':
		_, n, err = jsonwire.ConsumeDateTime(b)
	case '@', lexName:
		n, err = jsonwire.ConsumeName(b)
	case lexVoid:
		// The scan stopped at the '.' only if a name cannot follow it.
		n, err = jsonwire.ConsumeName(b[len("."):])
		if err == nil && jsonwire.IsKeyword(b[len("."):][:n]) {
			n, err = 0, errKeywordTag
		}
		n += len(".")
	default:
		panic("BUG: invalid kind: " + k.String())
	}
	return pos + n, err
}

// insertRaw is like insertQuoted for a name that may also be
// a raw string or an identifier.
func (ns *objectNamespace) insertRaw(name []byte, isVerbatim bool) bool {
	if name[0] != '"' && name[0] != '`' {
		return ns.insert(name, false)
	}
	return ns.insertQuoted(name, isVerbatim)
}

// insertName checks and records an object name, found at d.buf[pos-n:pos].
func (d *decoderState) insertName(pos, n int, flags jsonwire.ValueFlags) error {
	name := d.buf[pos-n : pos]
	if !d.Flags.Get(jsonflags.AllowDuplicateNames) {
		if !d.Tokens.Last.isValidNamespace() {
			return errInvalidNamespace
		}
		if d.Tokens.Last.isActiveNamespace() && !d.Namespaces.Last().insertRaw(name, flags.IsVerbatim()) &&
			!d.Tokens.Last.IsAppend() { // an appended member replaces the earlier one
			return wrapWithObjectName(ErrDuplicateName, name)
		}
	}
	// Only replace if insertQuoted succeeds.
	if name[0] != '`' {
		d.Names.ReplaceLastQuotedOffset(pos - n)
	} else {
		d.Names.copyQuotedBuffer(d.buf)
		d.Names.replaceLastUnquotedName(string(jsonwire.UnquoteMayCopy(name, false)))
	}
	return nil
}

// readSpecial reads a token that next found.
func (d *decoderState) readSpecial(pos int, k Kind) (Token, error) {
	var err error
	switch k {
	case lexVoidNull:
		if err = d.Tokens.appendLiteral(); err != nil {
			return Token{}, wrapSyntacticError(d, err, pos, +1)
		}
		d.prevStart, d.prevEnd = pos, pos
		return Null, nil

	case lexEndAppend:
		tok := EndArray
		if d.Tokens.Last.isObject() {
			tok = EndObject
			err = d.Tokens.popObject()
		} else {
			err = d.Tokens.popArray()
		}
		if err != nil {
			return Token{}, wrapSyntacticError(d, err, pos, +1)
		}
		if tok.raw == EndObject.raw {
			d.popNames()
		}
		d.prevStart, d.prevEnd = pos, pos
		return tok, nil

	case '(':
		tok := BeginMeta
		if d.public(k) == '{' {
			tok = BeginObject
		}
		if err = d.Tokens.pushMeta(); err != nil {
			return Token{}, wrapSyntacticError(d, err, pos, +1)
		}
		d.Names.push()
		if !d.Flags.Get(jsonflags.AllowDuplicateNames) {
			d.Namespaces.push()
		}
		d.Flags.Clear(jsonflags.TagFlags) // tags only apply to current depth
		pos++
		d.prevStart, d.prevEnd = pos, pos
		return tok, nil

	case ')':
		tok := EndMeta
		if d.public(k) == '}' {
			tok = EndObject
		}
		if err = d.Tokens.popMeta(); err != nil {
			return Token{}, wrapSyntacticError(d, err, pos, +1)
		}
		d.popNames()
		pos++
		d.prevStart, d.prevEnd = pos, pos
		return tok, nil
	}

	var flags jsonwire.ValueFlags
	oldAbsPos := d.baseOffset + int64(pos)
	pos, err = d.consumeScalar(&flags, pos, k)
	n := int(d.baseOffset + int64(pos) - oldAbsPos)
	if err != nil {
		return Token{}, wrapSyntacticError(d, err, pos, +1)
	}

	switch k {
	case '"', lexRaw, lexName:
		if d.Tokens.Last.NeedObjectName() {
			if err = d.insertName(pos, n, flags); err != nil {
				break
			}
		}
		err = d.Tokens.appendString()
	case '@':
		err = d.Tokens.pushTag(false)
	case lexVoid:
		if err = d.Tokens.pushTag(true); err == nil {
			n-- // without the '.'
		}
	default:
		err = d.Tokens.appendLiteral()
	}
	if err != nil {
		return Token{}, wrapSyntacticError(d, err, pos-n, +1) // report position at start of token
	}

	switch k {
	case 'n', 'f', 't':
		d.prevStart, d.prevEnd = pos, pos
		switch k {
		case 'n':
			return Null, nil
		case 'f':
			return False, nil
		default:
			return True, nil
		}
	}
	d.prevStart, d.prevEnd = pos-n, pos
	return Token{raw: &d.decodeBuffer, str: kindStrings[d.public(k)], num: uint64(d.previousOffsetStart())}, nil
}

func (d *decoderState) popNames() {
	d.Names.pop()
	if !d.Flags.Get(jsonflags.AllowDuplicateNames) {
		d.Namespaces.pop()
	}
}

// consumeOther consumes a single FRED value starting at d.buf[pos:]
// that is not valid as JSON.
func (d *decoderState) consumeOther(flags *jsonwire.ValueFlags, pos, depth int) (newPos int, err error) {
	pos, k, err := d.classify(pos)
	if err != nil {
		return pos, err
	}
	switch k {
	case invalidKind, '(', ')', '}', ']':
		if (d.Tokens.Last.isObject() && k == ']') || (d.Tokens.Last.isArray() && k == '}') {
			return pos, errMismatchDelim
		}
		return pos, jsonwire.NewInvalidCharacterError(d.buf[pos:], "at start of value")
	case '@', lexVoid:
		return d.consumeTag(flags, pos, depth, k)
	default:
		return d.consumeScalar(flags, pos, k)
	}
}

// consumeTag consumes a tagged value starting at d.buf[pos:].
func (d *decoderState) consumeTag(flags *jsonwire.ValueFlags, pos, depth int, k Kind) (newPos int, err error) {
	if depth == maxNestingDepth+1 {
		return pos, errMaxDepth
	}
	var nameFlags jsonwire.ValueFlags
	if pos, err = d.consumeScalar(&nameFlags, pos, k); err != nil {
		return pos, err
	}
	endAbsPos := d.baseOffset + int64(pos)
	pos, err = d.consumeWhitespace(pos)
	if err == nil && d.buf[pos] == '(' {
		if pos, err = d.consumeObject(flags, pos, depth+1); err != nil {
			if serr, ok := err.(*pointerSuffixError); ok {
				err = serr.error // point to the tagged value
			}
			return pos, err
		}
		endAbsPos = d.baseOffset + int64(pos)
		pos, err = d.consumeWhitespace(pos)
	}
	if k == lexVoid && (err == nil || err == io.ErrUnexpectedEOF) {
		return int(endAbsPos - d.baseOffset), nil
	}
	if err != nil {
		return pos, err
	}
	switch d.buf[pos] {
	case ']', '}', ')':
		return pos, errMissingTagged
	}
	return d.consumeValue(flags, pos, depth+1)
}

// consumeAppends consumes the items appended to a top-level array or object
// that starts at startAbsPos and ends at pos.
func (d *decoderState) consumeAppends(flags *jsonwire.ValueFlags, startAbsPos int64, pos, depth int, isObject bool) (newPos int, err error) {
	for {
		endAbsPos := d.baseOffset + int64(pos)
		pos, err = d.consumeWhitespace(pos)
		if err == io.ErrUnexpectedEOF || (err == nil && d.buf[pos] != '*') {
			return int(endAbsPos - d.baseOffset), nil
		}
		if err == nil {
			pos, err = d.consumeWhitespace(pos + 1)
		}
		if err != nil {
			return pos, err
		}
		if isObject {
			pos, err = d.consumeMember(flags, pos, depth+1, nil, ':')
		} else {
			if pos, err = d.consumeValue(flags, pos, depth+1); err != nil {
				err = wrapWithArrayIndex(err, countElements(d.buf[startAbsPos-d.baseOffset:pos]))
			}
		}
		if err != nil {
			return pos, err
		}
	}
}

// countElements counts the elements of an array, up to the first error.
func countElements(b []byte) (n int64) {
	d := getBufferedDecoder(b, AllowDuplicateNames(true), AllowInvalidUTF8(true))
	defer putBufferedDecoder(d)
	if _, err := d.ReadToken(); err != nil {
		return 0
	}
	for d.SkipValue() == nil {
		n++
	}
	return n
}

// SkipTags skips the tags of the next value, with their metadata.
func (d *decoderState) SkipTags() error {
	flags := d.Flags // reading metadata clears the options of the struct tag
	defer func() { d.Flags = flags }()
	for d.PeekKind() == '@' {
		if _, err := d.ReadToken(); err != nil {
			return err
		}
		if err := d.SkipMeta(); err != nil {
			return err
		}
	}
	return nil
}

// ReadUntaggedToken is like ReadToken, but skips the tags of the next value.
func (d *decoderState) ReadUntaggedToken() (Token, error) {
	tok, err := d.ReadToken()
	if err == nil && tok.Kind() == '@' {
		if err = d.SkipMeta(); err == nil {
			err = d.SkipTags()
		}
		if err == nil {
			tok, err = d.ReadToken()
		}
	}
	return tok, err
}

// ReadUntagged is like ReadValue, but skips the tags of the next value.
// It also returns the kind of the value, since that of an unquoted
// object name does not follow from its text.
func (d *decoderState) ReadUntagged(flags *jsonwire.ValueFlags) (Value, Kind, error) {
	k := d.PeekKind()
	if k == '@' {
		if err := d.SkipTags(); err != nil {
			return nil, invalidKind, err
		}
		k = d.PeekKind()
	}
	val, err := d.ReadValue(flags)
	return val, k, err
}

// PeekScalar returns the text of the next value without advancing.
// The value must not be an object, an array or a tag.
func (d *decoderState) PeekScalar() (Value, error) {
	last, absPos := d.Tokens.Last, d.previousOffsetEnd()
	var flags jsonwire.ValueFlags
	val, err := d.ReadValue(&flags)
	if err != nil {
		return nil, err
	}
	d.Tokens.Last = last
	d.prevEnd = int(absPos - d.baseOffset)
	d.prevStart = d.prevEnd
	return val, nil
}

// PreviousKind returns the kind of the previously read token or value,
// with the same limits as PreviousTokenOrValue.
func (d *decoderState) PreviousKind() Kind {
	b := d.PreviousTokenOrValue()
	if len(b) > 0 && d.Tokens.Last.needObjectValue() && !d.Tokens.Last.HasTag() {
		return '"' // an object name, perhaps without quotes
	}
	return Value(b).Kind()
}
