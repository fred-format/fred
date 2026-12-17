// Copyright 2026 The FRED Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package jsonwire

import (
	"bytes"
	"encoding/base64"
	"errors"
	"io"
	"math/big"
	"slices"
	"unicode/utf8"
)

// This file holds the parts of the grammar that FRED adds to JSON.
//
// The functions here are not resumable, unlike the ones for JSON strings and
// numbers. The caller first uses one of the Scan functions to find the end of
// the token, fetching more input as needed, and then a Consume function.
// A Consume function only returns io.ErrUnexpectedEOF for a token cut by the
// end of the buffer.

// Character classes of the FRED grammar (section 2.3 and 5 of the
// specification). Bytes of multi-byte characters have no class.
const (
	classDelim     = 1 << iota // ends a number, keyword, date or time
	classNameStart             // starts an identifier
	classNameCont              // continues an identifier
)

var classes = func() (t [256]uint8) {
	for _, c := range []byte(" \t\r\n,{}[]:/()=*") {
		t[c] |= classDelim
	}
	for c := byte('!'); c <= '~'; c++ {
		if !bytes.ContainsRune([]byte("{}[]:,\"'/()=;*\\`"), rune(c)) {
			t[c] |= classNameCont
		}
	}
	for c := byte('a'); c <= 'z'; c++ {
		t[c] |= classNameStart
		t[c-'a'+'A'] |= classNameStart
	}
	t['@'] |= classNameStart
	t['_'] |= classNameStart
	return t
}()

// IsDelim reports whether c ends a number, keyword, date or time.
func IsDelim(c byte) bool { return classes[c]&classDelim != 0 }

// IsNameStart reports whether c may be the first byte of an identifier.
func IsNameStart(c byte) bool { return classes[c]&classNameStart != 0 || c >= utf8.RuneSelf }

// DelimAt reports whether b has a delimiter at offset n.
// It is false at the end of b, where more input may follow.
func DelimAt(b []byte, n int) bool {
	return uint(n) < uint(len(b)) && classes[b[n]]&classDelim != 0
}

// isNameRune reports whether a character outside of ASCII
// may be part of an identifier.
func isNameRune(r rune) bool {
	switch {
	case r <= 0xa0, r == 0x1680, 0x2000 <= r && r <= 0x200b,
		r == 0x2028, r == 0x2029, r == 0x202f, r == 0x205f,
		r == 0x3000, r == 0xfeff:
		return false
	}
	return true
}

// ScanBare returns the end of the longest run that may be an unquoted token:
// an identifier, number, keyword, date or time.
// The run may continue after the end of b if n == len(b).
func ScanBare(b []byte, resumeOffset int) (n int) {
	n = resumeOffset
	// Only a time has a ':' after a digit, since a number is never a key.
	withColon := len(b) > 0 && '0' <= b[0] && b[0] <= '9'
	for len(b) > n && (classes[b[n]]&classNameCont != 0 || b[n] >= utf8.RuneSelf || (b[n] == ':' && withColon)) {
		n++
	}
	return n
}

// ConsumeSimpleName consumes the next identifier if it is ASCII and
// the buffer has the byte after it. It returns 0 otherwise.
func ConsumeSimpleName(b []byte) (n int) {
	// NOTE: The arguments and logic are kept simple to keep this inlinable.
	if len(b) > 0 && classes[b[0]]&classNameStart != 0 {
		for len(b) > n && classes[b[n]]&classNameCont != 0 {
			n++
		}
		if uint(len(b)) > uint(n) && classes[b[n]]&classDelim != 0 {
			return n
		}
	}
	return 0
}

// ConsumeName consumes an identifier, without checking for keywords.
func ConsumeName(b []byte) (n int, err error) {
	for n < len(b) {
		if c := b[n]; c < utf8.RuneSelf {
			if classes[c]&classNameCont == 0 || (n == 0 && classes[c]&classNameStart == 0) {
				break
			}
			n++
			continue
		}
		r, rn := utf8.DecodeRune(b[n:])
		if r == utf8.RuneError && rn == 1 {
			if !utf8.FullRune(b[n:]) {
				return n, io.ErrUnexpectedEOF
			}
			return n, ErrInvalidUTF8
		}
		if !isNameRune(r) {
			return n, NewInvalidCharacterError(b[n:], "in identifier")
		}
		n += rn
	}
	if n == 0 {
		if len(b) == 0 {
			return 0, io.ErrUnexpectedEOF
		}
		return 0, NewInvalidCharacterError(b, "at start of identifier")
	}
	return n, nil
}

// IsName reports whether s may be written as an identifier,
// which includes the keywords.
func IsName(s []byte) bool {
	n, err := ConsumeName(s)
	return err == nil && n == len(s)
}

// TrimSuffixName trims the object name at the end of b,
// which is a quoted string or an identifier.
func TrimSuffixName(b []byte) []byte {
	if HasSuffixByte(b, '"') {
		return TrimSuffixString(b)
	}
	for len(b) > 0 && (classes[b[len(b)-1]]&classNameCont != 0 || b[len(b)-1] >= utf8.RuneSelf) {
		b = b[:len(b)-1]
	}
	return b
}

// IsKeyword reports whether s is a keyword, which is not a tag name.
func IsKeyword(s []byte) bool {
	switch string(s) {
	case "null", "true", "false", "inf", "nan":
		return true
	}
	return false
}

// IsTagName reports whether s is a valid tag name.
func IsTagName(s []byte) bool { return IsName(s) && !IsKeyword(s) }

// IsDateTime reports whether a token that starts with a digit is a date or time.
func IsDateTime(b []byte) bool {
	if len(b) < len("15:") || !isDec(b[0]) || !isDec(b[1]) {
		return false
	}
	return b[2] == ':' || len(b) >= len("2006-") && isDec(b[2]) && isDec(b[3]) && b[4] == '-'
}

// checkDelim reports an error if a token that ends at b[n:]
// is not followed by a delimiter.
func checkDelim(b []byte, n int, what string) error {
	if n < len(b) && !IsDelim(b[n]) {
		return NewInvalidCharacterError(b[n:], "after "+what)
	}
	return nil
}

// ConsumeKeyword consumes a keyword and checks what follows it.
func ConsumeKeyword(b []byte, lit string) (n int, err error) {
	if n, err = ConsumeLiteral(b, lit); err != nil {
		return n, err
	}
	return n, checkDelim(b, n, "literal "+lit)
}

func consumeDigits(b []byte, n int, isDigit func(byte) bool) (int, error) {
	for {
		switch {
		case n >= len(b):
			return n, io.ErrUnexpectedEOF
		case !isDigit(b[n]):
			return n, NewInvalidCharacterError(b[n:], "in number (expecting digit)")
		}
		for n < len(b) && isDigit(b[n]) {
			n++
		}
		if n < len(b) && b[n] == '_' {
			n++ // another digit must follow
			continue
		}
		return n, nil
	}
}

func isDec(c byte) bool { return '0' <= c && c <= '9' }
func isOct(c byte) bool { return '0' <= c && c <= '7' }
func isBin(c byte) bool { return c == '0' || c == '1' }
func isHex(c byte) bool {
	return '0' <= c && c <= '9' || 'a' <= c && c <= 'f' || 'A' <= c && c <= 'F'
}

// ConsumeFREDNumber consumes any FRED number, including inf, -inf and nan,
// and checks that a delimiter follows it.
func ConsumeFREDNumber(b []byte) (n int, err error) {
	if n, err = consumeFREDNumber(b); err != nil {
		return n, err
	}
	return n, checkDelim(b, n, "number")
}

func consumeFREDNumber(b []byte) (n int, err error) {
	if len(b) > 0 && b[0] == '-' {
		n++
		if len(b) > n && b[n] == 'i' {
			m, err := ConsumeLiteral(b[n:], "inf")
			return n + m, err
		}
	}
	switch {
	case len(b) <= n:
		return n, io.ErrUnexpectedEOF
	case b[n] == 'i':
		return ConsumeLiteral(b, "inf")
	case b[n] == 'n' && n == 0:
		return ConsumeLiteral(b, "nan")
	case b[n] == '0':
		n++
		if n == 1 && len(b) > n {
			switch b[n] {
			case 'x':
				return consumeDigits(b, n+1, isHex)
			case 'o':
				return consumeDigits(b, n+1, isOct)
			case 'b':
				return consumeDigits(b, n+1, isBin)
			}
		}
	default:
		if n, err = consumeDigits(b, n, isDec); err != nil {
			return n, err
		}
	}
	if len(b) > n && b[n] == '.' {
		if n, err = consumeDigits(b, n+1, isDec); err != nil {
			return n, err
		}
	}
	if len(b) > n && (b[n] == 'e' || b[n] == 'E') {
		n++
		if len(b) > n && (b[n] == '-' || b[n] == '+') {
			n++
		}
		if n, err = consumeDigits(b, n, isDec); err != nil {
			return n, err
		}
	}
	return n, nil
}

// maxIntegerLen limits the integers converted by math/big, which takes
// quadratic time: one of a few megabytes would take minutes.
const maxIntegerLen = 10000

// IsLongInteger reports whether a FRED number is an integer
// with more than 10000 bytes, which is not converted.
func IsLongInteger(b []byte) bool {
	return len(b) > maxIntegerLen && (hasBase(b) || IsInteger(b))
}

func hasBase(b []byte) bool {
	return len(b) > 2 && b[0] == '0' && (b[1] == 'x' || b[1] == 'o' || b[1] == 'b')
}

// NormalizeNumber returns a FRED number in a form that strconv and JSON
// accept: in decimal, without '_'. The specials (inf, -inf, nan), JSON
// numbers and long integers (see IsLongInteger) are returned unchanged.
func NormalizeNumber(b []byte) []byte {
	base := 0
	if hasBase(b) {
		switch b[1] {
		case 'x':
			base = 16
		case 'o':
			base = 8
		case 'b':
			base = 2
		}
	}
	if base == 0 && bytes.IndexByte(b, '_') < 0 || base != 0 && IsLongInteger(b) {
		return b
	}
	b2 := make([]byte, 0, len(b))
	for _, c := range b {
		if c != '_' {
			b2 = append(b2, c)
		}
	}
	if base != 0 {
		i, ok := new(big.Int).SetString(string(b2[2:]), base)
		if !ok {
			return b
		}
		b2 = i.Append(b2[:0], 10)
	}
	return b2
}

// IsInteger reports whether a JSON number is an integer.
func IsInteger(b []byte) bool { return bytes.IndexAny(b, ".eEin") < 0 }

// IsSpecialNumber reports whether a number is inf, -inf or nan.
func IsSpecialNumber(b []byte) bool {
	switch string(b) {
	case "inf", "-inf", "nan":
		return true
	}
	return false
}

// DateTime is the content of a date or time literal.
type DateTime struct {
	HasDate, HasTime, HasOffset bool

	Year, Month, Day     int
	Hour, Minute, Second int

	Fraction []byte // digits of the second, without the '.'
	Offset   int    // in minutes
	Unknown  bool   // whether the offset is -00:00
}

var daysInMonth = [...]int{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}

// dateTimeParser keeps the position and the first error of ConsumeDateTime.
type dateTimeParser struct {
	b   []byte
	n   int
	err error
}

func (p *dateTimeParser) digits(width, lo, hi int, what string) (v int) {
	start := p.n
	for range width {
		switch {
		case p.err != nil:
			return 0
		case p.n >= len(p.b):
			p.err = io.ErrUnexpectedEOF
			return 0
		case !isDec(p.b[p.n]):
			p.err = NewInvalidCharacterError(p.b[p.n:], "in "+what+" (expecting digit)")
			return 0
		}
		v = 10*v + int(p.b[p.n]-'0')
		p.n++
	}
	if v < lo || v > hi {
		p.err = &InvalidTextError{Label: what, What: string(p.b[start:p.n]), Where: "(out of range)"}
		p.n = start
	}
	return v
}

func (p *dateTimeParser) byte(c byte, what string) {
	switch {
	case p.err != nil:
	case p.n >= len(p.b):
		p.err = io.ErrUnexpectedEOF
	case p.b[p.n] != c:
		p.err = NewInvalidCharacterError(p.b[p.n:], "in "+what+" (expecting '"+string(c)+"')")
	default:
		p.n++
	}
}

func (p *dateTimeParser) time(v *DateTime) {
	v.HasTime = true
	v.Hour = p.digits(2, 0, 23, "hour")
	p.byte(':', "time")
	v.Minute = p.digits(2, 0, 59, "minute")
	p.byte(':', "time")
	v.Second = p.digits(2, 0, 60, "second")
	if p.err == nil && p.n < len(p.b) && p.b[p.n] == '.' {
		p.n++
		start := p.n
		p.digits(1, 0, 9, "fraction of second")
		for p.err == nil && p.n < len(p.b) && isDec(p.b[p.n]) {
			p.n++
		}
		v.Fraction = p.b[start:p.n]
	}
}

// ConsumeDateTime consumes a date, time or date-time (section 9 of the
// specification), checking ranges and that a delimiter follows it.
func ConsumeDateTime(b []byte) (v DateTime, n int, err error) {
	p := dateTimeParser{b: b}
	if len(b) > 2 && b[2] == ':' {
		p.time(&v)
	} else {
		v.HasDate = true
		v.Year = p.digits(4, 0, 9999, "year")
		p.byte('-', "date")
		v.Month = p.digits(2, 1, 12, "month")
		p.byte('-', "date")
		days := 31
		if p.err == nil {
			days = daysInMonth[v.Month-1]
			if v.Month == 2 && v.Year%4 == 0 && (v.Year%100 != 0 || v.Year%400 == 0) {
				days = 29
			}
		}
		v.Day = p.digits(2, 1, days, "day")
		if p.err == nil && p.n < len(b) && (b[p.n] == 'T' || b[p.n] == 't') {
			p.n++
			p.time(&v)
			if p.err == nil && p.n < len(b) {
				switch c := b[p.n]; c {
				case 'Z', 'z':
					v.HasOffset = true
					p.n++
				case '+', '-':
					v.HasOffset = true
					p.n++
					h := p.digits(2, 0, 23, "offset hour")
					p.byte(':', "offset")
					v.Offset = h*60 + p.digits(2, 0, 59, "offset minute")
					if c == '-' {
						v.Unknown = v.Offset == 0
						v.Offset = -v.Offset
					}
				}
			}
		}
	}
	if p.err == nil {
		p.err = checkDelim(b, p.n, "date or time")
	}
	return v, p.n, p.err
}

// ScanBytes returns the end of a bytes literal, after the closing quote.
// It returns io.ErrUnexpectedEOF if b does not have it,
// with the offset where to resume.
func ScanBytes(b []byte, resumeOffset int) (n int, err error) {
	n = max(resumeOffset, len(`#"`))
	if n > len(b) {
		if len(b) == 2 && b[1] != '"' {
			return 0, nil // ConsumeBytes reports the error
		}
		return 0, io.ErrUnexpectedEOF
	}
	if b[1] != '"' {
		return len(`#"`), nil // ConsumeBytes reports the error
	}
	if i := bytes.IndexByte(b[n:], '"'); i >= 0 {
		return n + i + 1, nil
	}
	return len(b), io.ErrUnexpectedEOF
}

var errInvalidBase64 = errors.New("invalid base64 data in bytes")

// ConsumeBytes consumes a bytes literal.
func ConsumeBytes(b []byte) (n int, err error) {
	if len(b) < 2 {
		return len(b), io.ErrUnexpectedEOF
	}
	if b[1] != '"' {
		return 1, NewInvalidCharacterError(b[1:], "in bytes (expecting '\"')")
	}
	var digits, pads int
	for n = 2; n < len(b); n++ {
		switch c := b[n]; {
		case c == '"':
			n++
			if pads > 0 && (pads > 2 || (digits+pads)%4 != 0) || digits%4 == 1 {
				return 0, errInvalidBase64
			}
			return n, nil
		case c == ' ' || c == '\t' || c == '\r' || c == '\n':
		case c == '=':
			pads++
		case (isHex(c) || 'g' <= c && c <= 'z' || 'G' <= c && c <= 'Z' || c == '+' || c == '/') && pads == 0:
			digits++
		default:
			return n, NewInvalidCharacterError(b[n:], "in bytes (expecting base64)")
		}
	}
	return n, io.ErrUnexpectedEOF
}

// AppendDecodedBytes appends the content of a valid bytes literal.
func AppendDecodedBytes(dst, src []byte) ([]byte, error) {
	if len(src) < len(`#""`) {
		return dst, errInvalidBase64
	}
	src = src[len(`#"`) : len(src)-len(`"`)]
	if bytes.ContainsAny(src, " \t\r\n=") {
		clean := make([]byte, 0, len(src))
		for _, c := range src {
			if c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '=' {
				clean = append(clean, c)
			}
		}
		src = clean
	}
	dst, err := base64.RawStdEncoding.AppendDecode(dst, src)
	if err != nil {
		err = errInvalidBase64
	}
	return dst, err
}

// AppendBytes appends a bytes literal.
func AppendBytes(dst, src []byte) []byte {
	dst = append(dst, `#"`...)
	dst = base64.StdEncoding.AppendEncode(dst, src)
	return append(dst, '"')
}

// RawScanState is the state of ScanRaw when resuming.
type RawScanState struct {
	fence int // length of the opening fence, once known
	run   int // length of the run of backticks before the offset
}

// ScanRaw returns the end of a raw string, after the closing fence.
// It returns io.ErrUnexpectedEOF if b does not have it or if b ends with the
// closing fence, since more backticks may follow. In the second case ok is
// true, and at the end of the input the string is complete.
func ScanRaw(b []byte, n int, st *RawScanState) (_ int, ok bool, err error) {
	for ; n < len(b); n++ {
		switch {
		case b[n] == '`':
			st.run++
		case st.fence == 0:
			st.fence, st.run = st.run, 0
		case st.run == st.fence:
			return n, true, nil
		default:
			st.run = 0
			if i := bytes.IndexByte(b[n:], '`'); i > 0 {
				n += i - 1
			} else if i < 0 {
				n = len(b) - 1
			}
		}
	}
	return n, st.fence > 0 && st.run == st.fence, io.ErrUnexpectedEOF
}

var (
	errEmptyRaw       = errors.New("empty raw string")
	errRawNewline     = errors.New("invalid line break in raw string (a multiline raw string starts with a line break)")
	errRawClosing     = errors.New("invalid multiline raw string (the closing fence must be on its own line)")
	errRawIndentation = errors.New("invalid multiline raw string (line with less indentation than the closing fence)")
	errRawCR          = errors.New("invalid carriage return in raw string (expecting a line feed after it)")
)

// ConsumeRaw consumes a raw string.
func ConsumeRaw(b []byte, validateUTF8 bool) (n int, err error) {
	var st RawScanState
	n, ok, err := ScanRaw(b, 0, &st)
	if err != nil && !ok {
		if st.fence == 0 {
			return 0, errEmptyRaw
		}
		return n, io.ErrUnexpectedEOF
	}
	_, pos, err := appendRaw(nil, b[:n], st.fence, true, validateUTF8)
	if err != nil {
		return pos, err
	}
	return n, nil
}

// appendRaw appends the content of the raw string src to dst.
// On error it returns the offset of the error.
func appendRaw(dst, src []byte, fence int, checkOnly, validateUTF8 bool) (_ []byte, pos int, err error) {
	body := src[fence : len(src)-fence]
	for i := 0; i < len(body); {
		c := body[i]
		switch {
		case c == '\r':
			if i+1 == len(body) || body[i+1] != '\n' {
				return dst, fence + i, errRawCR
			}
		case c < ' ' && c != '\t' && c != '\n':
			return dst, fence + i, NewInvalidCharacterError(body[i:], "in raw string (expecting non-control character)")
		case c >= utf8.RuneSelf && validateUTF8:
			r, rn := utf8.DecodeRune(body[i:])
			if r == utf8.RuneError && rn == 1 {
				return dst, fence + i, ErrInvalidUTF8
			}
			i += rn
			continue
		}
		i++
	}
	appendText := func(dst, s []byte) []byte {
		switch {
		case checkOnly:
			return dst
		case utf8.Valid(s):
			return append(dst, s...)
		default:
			return append(dst, bytes.ToValidUTF8(s, []byte(string(utf8.RuneError)))...)
		}
	}

	first := bytes.IndexByte(body, '\n')
	if first < 0 {
		return appendText(dst, body), 0, nil
	}
	if first > 1 || (first == 1 && body[0] != '\r') {
		return dst, fence + first, errRawNewline
	}

	// The text after the last line break is the indentation.
	lines := body[first+1:]
	last := bytes.LastIndexByte(lines, '\n')
	indent := lines[last+1:]
	if len(bytes.Trim(indent, " \t")) > 0 {
		return dst, len(src) - fence, errRawClosing
	}
	if last < 0 {
		return dst, 0, nil // no line of content
	}
	lines = lines[:last]
	for i := 0; ; i++ {
		line, rest, more := bytes.Cut(lines, []byte("\n"))
		offset := len(src) - fence - len(indent) - 1 - len(lines)
		line = bytes.TrimSuffix(line, []byte("\r"))
		switch {
		case bytes.HasPrefix(line, indent):
			line = line[len(indent):]
			if i > 0 && !checkOnly {
				dst = append(dst, '\n')
			}
			dst = appendText(dst, line)
		case len(bytes.Trim(line, " \t")) == 0:
			if i > 0 && !checkOnly {
				dst = append(dst, '\n')
			}
		default:
			return dst, offset, errRawIndentation
		}
		if !more {
			return dst, 0, nil
		}
		lines = rest
	}
}

// appendUnquoteFRED appends the content of a raw string or an identifier,
// the strings and keys that JSON does not have.
// As in AppendUnquote, src may have more text after it.
func appendUnquoteFRED(dst, src []byte) ([]byte, error) {
	if src[0] == '`' {
		var st RawScanState
		n, ok, err := ScanRaw(src, 0, &st)
		if err != nil && !ok {
			return dst, io.ErrUnexpectedEOF
		}
		dst, _, err = appendRaw(dst, src[:n], st.fence, false, false)
		return dst, err
	}
	if !IsNameStart(src[0]) {
		return dst, NewInvalidCharacterError(src, `at start of string (expecting '"')`)
	}
	n, err := ConsumeName(src)
	return append(slices.Grow(dst, n), src[:n]...), err
}

// ScanComment returns the end of the comment at the start of b, which is the
// offset of the line feed. It returns io.ErrUnexpectedEOF if b does not have
// it, with the offset where to resume.
func ScanComment(b []byte, resumeOffset int) (n int, err error) {
	if len(b) < 2 {
		return 0, io.ErrUnexpectedEOF
	}
	if b[1] != '/' {
		return 0, NewInvalidCharacterError(b, "(expecting a comment, '//')")
	}
	n = max(resumeOffset, 2)
	if i := bytes.IndexByte(b[n:], '\n'); i >= 0 {
		return n + i, nil
	}
	return len(b), io.ErrUnexpectedEOF
}

// ConsumeSpace consumes whitespace and comments from a complete buffer.
func ConsumeSpace(b []byte, validateUTF8 bool) (n int, err error) {
	for {
		n += ConsumeWhitespace(b[n:])
		if n == len(b) || b[n] != '/' {
			return n, nil
		}
		m, err := ScanComment(b[n:], 0)
		if err != nil && (err != io.ErrUnexpectedEOF || m == 0) {
			return n, NewInvalidCharacterError(b[n:], "(expecting a comment, '//')")
		}
		if validateUTF8 && !utf8.Valid(b[n:n+m]) {
			return n, ErrInvalidUTF8
		}
		n += m
	}
}
