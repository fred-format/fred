package io.github.fredformat.fred;

import java.math.BigInteger;
import java.time.DateTimeException;
import java.time.temporal.Temporal;
import java.util.ArrayList;
import java.util.Base64;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonToken;
import tools.jackson.core.ObjectReadContext;
import tools.jackson.core.exc.StreamReadException;
import tools.jackson.core.io.IOContext;
import tools.jackson.core.util.ByteArrayBuilder;

/**
 * The FRED additions to the JSON parsers: everything that does not depend on
 * whether the input is bytes or characters. The subclasses, forked from
 * jackson-core, call it when they find something that is not JSON.
 *<p>
 * Tokens beyond those of JSON:
 *<ul>
 * <li>A date, a time or bytes is a {@code VALUE_EMBEDDED_OBJECT}, with a
 *   {@code java.time} value or a {@code byte[]}.</li>
 * <li>A tag is the native type id of the value ({@link #getTypeId()}), a
 *   {@link TagHeader}.</li>
 * <li>A tagged null ({@code .None}, {@code Some null}) is a
 *   {@code VALUE_EMBEDDED_OBJECT} with the whole {@link Tag}, and also has
 *   the type id. Databind handles {@code VALUE_NULL} without looking at type
 *   ids, so the tag would be lost.</li>
 *</ul>
 */
public abstract class FredParser extends FredParserBase
{
    /**
     * Flag that indicates that the current token has not yet
     * been fully processed, and needs to be finished for
     * some access (or skipped to obtain the next token)
     */
    boolean _tokenIncomplete;

    /** Location of the last property name; the offset is absolute. */
    private long _nameStartTotal;
    private int _nameStartRow;
    private int _nameStartCol;

    /** The tags of the current token, or null. */
    TagHeader _tags;

    /** The tags of {@link #_nextToken}, or null. */
    private TagHeader _nextTags;

    /** The date, time or tagged null of the current or next token; bytes are in {@code _binaryValue}. */
    Object _embeddedValue;

    /** The container of the document has a tag, so it takes no appends. */
    private boolean _rootTagged;

    /** The container of the document is closed, and items after {@code *} are being added to it. */
    boolean _appending;

    FredParser(ObjectReadContext readCtxt, IOContext ctxt, int streamReadFeatures) {
        super(readCtxt, ctxt, streamReadFeatures);
    }

    /*
    /**********************************************************************
    /* What the parsers of bytes and of characters implement
    /**********************************************************************
     */

    /** Skips whitespace and comments, and reads the next character. The end of the input is an error. */
    abstract int _skipWS() throws JacksonException;

    /** As {@link #_skipWS}, but returns -1 at the end of the document. */
    abstract int _skipWSOrEnd() throws JacksonException;

    /** The next byte or char, not consumed; -1 at the end of the input. */
    abstract int _peek() throws JacksonException;

    /** Reads a code point, or half of a surrogate pair; -1 at the end of the input. */
    abstract int _nextChar() throws JacksonException;

    /** Reads an unquoted name that starts with {@code c}, already read. */
    abstract String _parseBareName(int c) throws JacksonException;

    /** Reads a key that starts with {@code c}, already read. */
    abstract String _parseKey(int c) throws JacksonException;

    /** Reads a value that starts with {@code c}, already read. Only the opening bracket of a container is read. */
    abstract JsonToken _valueToken(int c) throws JacksonException;

    /** Reports a byte or char, already read, that cannot be where it is. */
    abstract <T> T _reportUnexpected(int c, String expected) throws JacksonException;

    /*
    /**********************************************************************
    /* Public API
    /**********************************************************************
     */

    @Override
    public boolean canReadTypeId() { return true; }

    /** Removes the outermost tag of the current token. */
    final void _popTag() { _tags = _tags.inner(); }

    /** The tags of the current value, a {@link TagHeader}, or null. */
    @Override
    public Object getTypeId() { return _tags; }

    @Override
    public Object getEmbeddedObject() {
        if (_currToken != JsonToken.VALUE_EMBEDDED_OBJECT) {
            return null;
        }
        return (_embeddedValue == null) ? _binaryValue : _embeddedValue;
    }

    /** The text of a date or time; null for the other embedded values. */
    final String _embeddedText() {
        return (_embeddedValue instanceof Temporal) ? _textBuffer.contentsAsString() : null;
    }

    /*
    /**********************************************************************
    /* Locations
    /**********************************************************************
     */

    final void _updateLocation() {
        final int ptr = _inputPtr;
        _tokenInputRow = _currInputRow;
        _tokenInputTotal = _currInputProcessed + ptr;
        _tokenInputCol = ptr - _currInputRowStart;
    }

    final void _updateNameLocation() {
        final int ptr = _inputPtr;
        _nameStartRow = _currInputRow;
        _nameStartTotal = _currInputProcessed + ptr;
        _nameStartCol = ptr - _currInputRowStart;
    }

    /** Offset of the current token in the input. */
    final long _tokenOffset() {
        return ((_currToken == JsonToken.PROPERTY_NAME) ? _nameStartTotal : _tokenInputTotal) - 1;
    }

    final int _tokenRow() {
        return (_currToken == JsonToken.PROPERTY_NAME) ? _nameStartRow : _tokenInputRow;
    }

    final int _tokenCol() {
        return (_currToken == JsonToken.PROPERTY_NAME) ? _nameStartCol : _tokenInputCol;
    }

    /*
    /**********************************************************************
    /* Documents, containers and appends
    /**********************************************************************
     */

    /** Moves to the value of a property, which was read with its name. */
    final JsonToken _nextAfterName() throws JacksonException {
        _nameCopied = false; // need to invalidate if it was copied
        final JsonToken t = _nextToken;
        _nextToken = null;
        return _startValue(t);
    }

    /** Makes a value token the current one. */
    final JsonToken _startValue(JsonToken t) throws JacksonException {
        if (_nextTags != null) {
            _tags = _nextTags;
            _nextTags = null;
        }
        if (t == JsonToken.START_ARRAY) {
            createChildArrayContext(_tokenInputRow, _tokenInputCol);
        } else if (t == JsonToken.START_OBJECT) {
            createChildObjectContext(_tokenInputRow, _tokenInputCol);
        }
        return _updateToken(t);
    }

    /**
     * Handles {@code ]} or {@code }}.
     *
     * @return the first character of the next item if an append follows;
     *   otherwise -1, and the current token is the end of the container
     */
    final int _closeScope(int c) throws JacksonException {
        _updateLocation();
        final FredReadContext ctxt = _streamReadContext;
        final JsonToken end;
        if (c == INT_RBRACKET) {
            if (!ctxt.inArray()) {
                _reportMismatchedEndMarker(c, '}');
            }
            end = JsonToken.END_ARRAY;
        } else {
            if (!ctxt.inObject()) {
                _reportMismatchedEndMarker(c, ']');
            }
            end = JsonToken.END_OBJECT;
        }
        final FredReadContext parent = ctxt.getParent();
        _streamReadContext = parent;
        if (parent.inRoot()) {
            // The container of the document: it only ends if no append follows
            final int next = _skipWSOrEnd();
            if (next >= 0) {
                if (next != INT_ASTERISK || _rootTagged) {
                    return _reportUnexpected(next, "expected the end of the document");
                }
                _streamReadContext = ctxt;
                _appending = true;
                ctxt.expectComma(); // counts the item
                return _skipWS();
            }
        }
        ctxt.clearAndGetParent();
        _updateToken(end);
        return -1;
    }

    /** What follows an appended item: another one, or the end; {@code c} and the result as in {@link #_closeScope}. */
    final int _nextAppend(int c) throws JacksonException {
        final FredReadContext ctxt = _streamReadContext;
        if (c == INT_ASTERISK) {
            ctxt.expectComma();
            return _skipWS();
        }
        if (c >= 0) {
            return _reportUnexpected(c, "expected '*' or the end of the document");
        }
        _updateLocation();
        _appending = false;
        _streamReadContext = ctxt.clearAndGetParent();
        _updateToken(ctxt.inArray() ? JsonToken.END_ARRAY : JsonToken.END_OBJECT);
        return -1;
    }

    /** Checks what is at the top level: one value, then the end. */
    final int _rootItem(int c) throws JacksonException {
        final boolean first = _streamReadContext.getEntryCount() == 1;
        if (c == 0xFEFF && first && _currInputProcessed + _inputPtr == 1L) {
            c = _skipWSOrEnd(); // a byte order mark, from a Reader
        }
        if (c >= 0) {
            return first ? c : _reportUnexpected(c, "expected the end of the document");
        }
        if (first) {
            _reportInvalidEOF(": the document is empty", null);
        }
        close();
        _updateTokenToNull();
        return -1;
    }

    @Override
    protected void createChildArrayContext(int lineNr, int colNr) throws JacksonException {
        if (_streamReadContext.inRoot()) {
            _rootTagged = (_tags != null);
        }
        super.createChildArrayContext(lineNr, colNr);
    }

    @Override
    protected void createChildObjectContext(int lineNr, int colNr) throws JacksonException {
        if (_streamReadContext.inRoot()) {
            _rootTagged = (_tags != null);
        }
        super.createChildObjectContext(lineNr, colNr);
    }

    @Override
    protected void _handleEOF() throws JacksonException {
        if (!_appending || _streamReadContext.getNestingDepth() != 1) {
            super._handleEOF();
        }
    }

    /*
    /**********************************************************************
    /* Tags, and the values that JSON does not have
    /**********************************************************************
     */

    /**
     * Reads a value that does not start as one of JSON, or a keyword that is
     * not followed by a delimiter in the buffer.
     */
    final JsonToken _oddValue(int c) throws JacksonException {
        TagHeader first = null;
        TagHeader last = null;
        int depth = 0;
        JsonToken t;

        while (true) {
            if (c == '`') {
                _textBuffer.resetWithString(_rawString());
                t = JsonToken.VALUE_STRING;
                break;
            }
            if (c == INT_HASH) {
                t = _bytes();
                break;
            }
            final boolean nullary = (c == INT_PERIOD);
            if (nullary) {
                if (_peek() < 0) {
                    _reportInvalidEOF(" in a tag", null);
                }
                c = _readUnit();
                if (!FredChars.isNameStart(_ascii(c))) {
                    return _reportUnexpected(c, "expected the name of a tag");
                }
            } else if (!FredChars.isNameStart(_ascii(c))) {
                if (first == null) {
                    return _reportUnexpected(c, "expected a value");
                }
                t = _valueToken(c);
                break;
            }
            final String name = _parseBareName(c);
            if (FredChars.isKeyword(name)) {
                if (nullary) {
                    return _reportError("The keyword '" + name + "' is not a tag name");
                }
                t = _keyword(name);
                break;
            }
            _streamReadConstraints.validateNestingDepth(_streamReadContext.getNestingDepth() + ++depth);

            // Not after a nullary tag: it may be the last thing in the document
            c = nullary ? _skipWSOrEnd() : _skipWS();
            Map<String, Object> meta = null;
            if (c == '(') {
                meta = _metadata();
                if (!nullary) {
                    c = _skipWS();
                }
            } else if (nullary && c >= 0) {
                --_inputPtr;
            }
            final TagHeader tag = new TagHeader(name, meta);
            if (first == null) {
                first = tag;
            } else {
                last.setInner(tag);
            }
            last = tag;
            if (nullary) {
                t = JsonToken.VALUE_NULL;
                break;
            }
        }

        if (first != null) {
            _nextTags = first;
            if (t == JsonToken.VALUE_NULL) {
                first.setOfNull();
                _textBuffer.resetWithEmpty();
                _embeddedValue = first.wrap(null);
                t = JsonToken.VALUE_EMBEDDED_OBJECT;
            }
        }
        return t;
    }

    /** Consumes what {@link #_peek} returned. */
    private int _readUnit() throws JacksonException {
        final int c = _peek();
        ++_inputPtr;
        return c;
    }

    /** A byte or char, with the bytes of UTF-8 sequences seen as a letter: they are checked with the whole name. */
    abstract int _ascii(int c);

    private JsonToken _keyword(String name) throws JacksonException {
        if (!FredChars.isDelimiter(_peek())) {
            return _reportUnexpected(_readUnit(), "expected a delimiter after '" + name + "'");
        }
        return switch (name) {
        case "true" -> JsonToken.VALUE_TRUE;
        case "false" -> JsonToken.VALUE_FALSE;
        case "null" -> JsonToken.VALUE_NULL;
        case "inf" -> resetAsNaN("inf", Double.POSITIVE_INFINITY);
        default -> resetAsNaN("nan", Double.NaN);
        };
    }

    /**
     * Reads the metadata of a tag, after {@code (}. Type ids have no place
     * for a stream of tokens, so the values are built here, with the types
     * that {@code Object} has in databind.
     */
    private Map<String, Object> _metadata() throws JacksonException {
        // The tokens of the metadata overwrite the state of the current one
        final FredReadContext parent = _streamReadContext;
        final JsonToken token = _currToken;
        final TagHeader tags = _tags;
        final long tokenTotal = _tokenInputTotal;
        final int tokenRow = _tokenInputRow;
        final int tokenCol = _tokenInputCol;
        final long nameTotal = _nameStartTotal;
        final int nameRow = _nameStartRow;
        final int nameCol = _nameStartCol;

        final FredReadContext ctxt = parent.createChildMetaContext(_currInputRow, _inputPtr - _currInputRowStart);
        _streamReadContext = ctxt;
        _streamReadConstraints.validateNestingDepth(ctxt.getNestingDepth());

        final Map<String, Object> meta = new LinkedHashMap<>();
        int c = _skipWS();
        while (c != ')') {
            final String key = _parseKey(c);
            ctxt.setCurrentName(key);
            c = _skipWS();
            if (c != '=') {
                return _reportUnexpected(c, "expected '=' after a metadata key");
            }
            c = _skipWS();
            _updateLocation();
            _numTypesValid = NR_UNKNOWN;
            _tags = null;
            _clearValue();
            _startValue(_valueToken(c));
            meta.put(key, _readValue());
            c = _skipWS();
            if (c == INT_COMMA) {
                c = _skipWS();
            }
        }

        _streamReadContext = parent;
        _currToken = token;
        _tags = tags;
        _tokenInputTotal = tokenTotal;
        _tokenInputRow = tokenRow;
        _tokenInputCol = tokenCol;
        _nameStartTotal = nameTotal;
        _nameStartRow = nameRow;
        _nameStartCol = nameCol;
        _numTypesValid = NR_UNKNOWN;
        _nextToken = null;
        _clearValue();
        return meta;
    }

    private void _clearValue() {
        _binaryValue = null;
        _embeddedValue = null;
    }

    /** The current value, read until its last token. */
    private Object _readValue() throws JacksonException {
        final TagHeader tags = _tags;
        final Object value;
        switch (_currToken) {
        case START_ARRAY: {
            final List<Object> list = new ArrayList<>();
            while (nextToken() != JsonToken.END_ARRAY) {
                list.add(_readValue());
            }
            value = list;
            break;
        }
        case START_OBJECT: {
            final Map<String, Object> map = new LinkedHashMap<>();
            for (String name; (name = nextName()) != null; ) {
                nextToken();
                map.put(name, _readValue());
            }
            value = map;
            break;
        }
        case VALUE_STRING:
            value = getString();
            break;
        case VALUE_NUMBER_INT:
            value = getNumberValue();
            break;
        case VALUE_NUMBER_FLOAT:
            value = getDoubleValue();
            break;
        case VALUE_TRUE:
            value = Boolean.TRUE;
            break;
        case VALUE_FALSE:
            value = Boolean.FALSE;
            break;
        case VALUE_EMBEDDED_OBJECT:
            if (tags != null && tags.isOfNull()) {
                return _embeddedValue;
            }
            value = getEmbeddedObject();
            break;
        default:
            value = null;
        }
        return (tags == null) ? value : tags.wrap(value);
    }

    /*
    /**********************************************************************
    /* Raw strings and bytes
    /**********************************************************************
     */

    /** A raw string (ADR 0009), after its first backtick. */
    final String _rawString() throws JacksonException {
        final int fence = 1 + _skipBackticks();
        final StringBuilder sb = new StringBuilder();
        boolean multiline = false;
        while (true) {
            final int c = _nextChar();
            if (c == '`') {
                final int run = 1 + _skipBackticks();
                if (run == fence) {
                    break;
                }
                sb.append("`".repeat(run));
                continue;
            }
            if (c < INT_SPACE) {
                if (c < 0) {
                    _reportInvalidEOF(": expected the closing fence of a raw string", JsonToken.VALUE_STRING);
                } else if (c == INT_LF) {
                    multiline = true;
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (c == INT_CR && _peek() == INT_LF) {
                    continue;
                } else if (c != INT_TAB) {
                    _reportUnexpectedChar(c, "not allowed in a raw string");
                }
            }
            sb.appendCodePoint(c);
            if ((sb.length() & 0xFFFF) == 0) {
                _streamReadConstraints.validateStringLength(sb.length());
            }
        }
        _streamReadConstraints.validateStringLength(sb.length());
        if (!multiline) {
            return sb.toString();
        }
        try {
            return RawStrings.dedent(sb.toString());
        } catch (IllegalArgumentException e) {
            return _reportError("Invalid raw string: " + e.getMessage());
        }
    }

    private int _skipBackticks() throws JacksonException {
        int count = 0;
        while (_peek() == '`') {
            ++_inputPtr;
            ++count;
        }
        return count;
    }

    /** Bytes (ADR 0007), after {@code #}. */
    private JsonToken _bytes() throws JacksonException {
        if (_peek() != INT_QUOTE) {
            if (_peek() < 0) {
                _reportInvalidEOF(" after '#'", null);
            }
            return _reportUnexpected(_readUnit(), "expected '\"' after '#'");
        }
        ++_inputPtr;
        final ByteArrayBuilder text = _getByteArrayBuilder();
        int length = 0;
        int padding = 0;
        while (true) {
            if (_peek() < 0) {
                _reportInvalidEOF(": expected closing '\"' of bytes", JsonToken.VALUE_EMBEDDED_OBJECT);
            }
            final int c = _readUnit();
            if (c == INT_QUOTE) {
                break;
            }
            if (c == '=') {
                ++padding;
            } else if (FredChars.isDigit(c) || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') || c == '+' || c == '/') {
                if (padding > 0) {
                    return _reportError("Invalid base64: data after the padding");
                }
                text.append(c);
                if ((++length & 0xFFFF) == 0) {
                    _streamReadConstraints.validateStringLength(length);
                }
            } else if (c == INT_LF) {
                ++_currInputRow;
                _currInputRowStart = _inputPtr;
            } else if (c != INT_SPACE && c != INT_TAB && c != INT_CR) {
                return _reportUnexpected(c, "not allowed in base64");
            }
        }
        _streamReadConstraints.validateStringLength(length);
        if (padding > 2 || (padding > 0 && (length + padding) % 4 != 0)) {
            return _reportError("Invalid base64 padding");
        }
        if (length % 4 == 1) {
            return _reportError("Invalid base64 length");
        }
        _binaryValue = Base64.getDecoder().decode(text.toByteArray());
        _textBuffer.resetWithEmpty();
        return JsonToken.VALUE_EMBEDDED_OBJECT;
    }

    /*
    /**********************************************************************
    /* Numbers with the syntax of ADR 0011, dates and times
    /**********************************************************************
     */

    /**
     * Reads the rest of a literal that starts with a digit or {@code -} and
     * is not a JSON number. What was read is in the text buffer.
     */
    final JsonToken _oddNumber() throws JacksonException {
        final StringBuilder sb = new StringBuilder(_textBuffer.contentsAsString());
        // Twice: digits may have separators
        final long maxLength = 2L * _streamReadConstraints.getMaxNumberLength() + 40;
        for (int c; (c = _peek()) == INT_COLON || !FredChars.isDelimiter(c); ) {
            ++_inputPtr;
            if (c <= INT_SPACE || c >= 0x7F) {
                return _reportUnexpected(c, "not allowed in a number or date");
            }
            sb.append((char) c);
            if (sb.length() > maxLength) {
                _streamReadConstraints.validateFPLength(sb.length());
            }
        }
        final String text = sb.toString();
        if (Temporals.isTemporal(text)) {
            try {
                _embeddedValue = Temporals.parse(text);
            } catch (DateTimeException e) {
                return _reportError("Invalid date or time '" + text + "': " + e.getMessage());
            }
            _textBuffer.resetWithString(text);
            return JsonToken.VALUE_EMBEDDED_OBJECT;
        }
        if (text.equals("-inf")) {
            return resetAsNaN(text, Double.NEGATIVE_INFINITY);
        }
        if (text.length() > 2 && text.charAt(0) == '0') {
            final int radix = switch (text.charAt(1)) {
            case 'x' -> 16;
            case 'o' -> 8;
            case 'b' -> 2;
            default -> 0;
            };
            if (radix != 0) {
                return _radixNumber(text, radix);
            }
        }
        return _separatedNumber(text);
    }

    /** {@code 0xff}: the text buffer gets the number in decimal. */
    private JsonToken _radixNumber(String text, int radix) throws JacksonException {
        if (_digits(text, 2, radix) != text.length()) {
            return _reportInvalidNumberText(text);
        }
        final String digits = text.substring(2).replace("_", "");
        _streamReadConstraints.validateIntegerLength(digits.length());
        final String decimal = new BigInteger(digits, radix).toString();
        _resetText(decimal);
        return resetInt(false, decimal.length());
    }

    /** {@code 1_000.5e1_0}: the text buffer gets the number without separators. */
    private JsonToken _separatedNumber(String text) throws JacksonException {
        final int length = text.length();
        final boolean negative = text.charAt(0) == '-';
        final int start = negative ? 1 : 0;
        int end = _digits(text, start, 10);
        if (end < 0 || (text.charAt(start) == '0' && end != start + 1)) {
            return _reportInvalidNumberText(text);
        }
        final int intLength = end - start;
        int fractLength = 0;
        int expLength = 0;
        if (end < length && text.charAt(end) == '.') {
            final int fract = end + 1;
            end = _digits(text, fract, 10);
            if (end < 0) {
                return _reportInvalidNumberText(text);
            }
            fractLength = end - fract;
        }
        if (end < length && (text.charAt(end) | 0x20) == 'e') {
            int exp = end + 1;
            if (exp < length && (text.charAt(exp) == '+' || text.charAt(exp) == '-')) {
                ++exp;
            }
            end = _digits(text, exp, 10);
            if (end < 0) {
                return _reportInvalidNumberText(text);
            }
            expLength = end - exp;
        }
        if (end != length) {
            return _reportInvalidNumberText(text);
        }
        final String plain = text.replace("_", "");
        _resetText(plain);
        if (fractLength == 0 && expLength == 0) {
            return resetInt(negative, plain.length() - start);
        }
        return resetFloat(negative, intLength, fractLength, expLength);
    }

    /** The numeric accessors read the char array of the text buffer. */
    private void _resetText(String text) throws JacksonException {
        _textBuffer.resetWithCopy(text, 0, text.length());
    }

    /**
     * The end of the digits at {@code start}, where {@code _} may separate
     * two of them, or -1 if there are none.
     */
    private static int _digits(String text, int start, int radix) {
        int i = start;
        while (i < text.length()) {
            final char c = text.charAt(i);
            if (c >= 0x80 || Character.digit(c, radix) < 0) {
                break;
            }
            ++i;
            if (i + 1 < text.length() && text.charAt(i) == '_'
                    && Character.digit(text.charAt(i + 1), radix) >= 0) {
                ++i;
            }
        }
        return (i == start) ? -1 : i;
    }

    private <T> T _reportInvalidNumberText(String text) throws StreamReadException {
        return _reportError("Invalid number '" + text + "'");
    }
}
