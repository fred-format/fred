package io.github.fredformat.fred;

import java.io.*;

import tools.jackson.core.*;
import tools.jackson.core.exc.JacksonIOException;
import tools.jackson.core.exc.StreamReadException;
import tools.jackson.core.io.CharTypes;
import tools.jackson.core.io.IOContext;
import tools.jackson.core.sym.CharsToNameCanonicalizer;
import tools.jackson.core.sym.PropertyNameMatcher;
import tools.jackson.core.util.*;

import static tools.jackson.core.JsonTokenId.*;

/**
 * This is a concrete implementation of {@link JsonParser}, which is
 * based on a {@link java.io.Reader} to handle low-level character
 * conversion tasks.
 */
final class ReaderBasedFredParser
    extends FredParser
{

    // Latin1 encoding is not supported, but we do use 8-bit subset for
    // pre-processing task, to simplify first pass, keep it fast.
    protected final static int[] _icLatin1 = CharTypes.getInputCodeLatin1();

    /*
    /**********************************************************************
    /* Input configuration
    /**********************************************************************
     */

    /**
     * Reader that can be used for reading more content, if one
     * buffer from input source, but in some cases pre-loaded buffer
     * is handed to the parser.
     */
    protected Reader _reader;

    /**
     * Current buffer from which data is read; generally data is read into
     * buffer from input source.
     */
    protected char[] _inputBuffer;

    /**
     * Flag that indicates whether the input buffer is recyclable (and
     * needs to be returned to recycler once we are done) or not.
     *<p>
     * If it is not, it also means that parser CANNOT modify underlying
     * buffer.
     */
    protected boolean _bufferRecyclable;

    /*
    /**********************************************************************
    /* Configuration
    /**********************************************************************
     */

    protected final CharsToNameCanonicalizer _symbols;

    protected final int _hashSeed;

    /*


    /*
    /**********************************************************************
    /* Life-cycle
    /**********************************************************************
     */

    /**
     * Constructor called when caller wants to provide input buffer directly
     * (or needs to, in case of bootstrapping having read some of contents)
     * and it may or may not be recyclable use standard recycle context.
     *
     * @param readCtxt Object read context to use
     * @param ctxt I/O context to use
     * @param stdFeatures Standard stream read features enabled
     * @param r Reader used for reading actual content, if any; {@code null} if none
     * @param st Name canonicalizer to use
     * @param inputBuffer Input buffer to read initial content from (before Reader)
     * @param start Pointer in {@code inputBuffer} that has the first content character to decode
     * @param end Pointer past the last content character in {@code inputBuffer}
     * @param bufferRecyclable Whether {@code inputBuffer} passed is managed by Jackson core
     *    (and thereby needs recycling)
     */
    public ReaderBasedFredParser(ObjectReadContext readCtxt, IOContext ctxt,
            int stdFeatures, Reader r,
            CharsToNameCanonicalizer st,
            char[] inputBuffer, int start, int end,
            boolean bufferRecyclable)
    {
        super(readCtxt, ctxt, stdFeatures);
        _reader = r;
        _inputBuffer = inputBuffer;
        _inputPtr = start;
        _inputEnd = end;
        _currInputRowStart = start;
        // If we have offset, need to omit that from byte offset, so:
        _currInputProcessed = -start;
        _symbols = st;
        _hashSeed = st.hashSeed();
        _bufferRecyclable = bufferRecyclable;
    }

    /**
     * Constructor called when input comes as a {@link java.io.Reader}, and buffer allocation
     * can be done using default mechanism.
     *
     * @param readCtxt Object read context to use
     * @param ctxt I/O context to use
     * @param stdFeatures Standard stream read features enabled
     * @param r Reader used for reading actual content, if any; {@code null} if none
     * @param st Name canonicalizer to use
     */
    public ReaderBasedFredParser(ObjectReadContext readCtxt, IOContext ctxt,
            int stdFeatures, Reader r,
            CharsToNameCanonicalizer st)
    {
        super(readCtxt, ctxt, stdFeatures);
        _reader = r;
        _inputBuffer = ctxt.allocTokenBuffer();
        _inputPtr = 0;
        _inputEnd = 0;
        _symbols = st;
        _hashSeed = st.hashSeed();
        _bufferRecyclable = true;
    }

    /*
    /**********************************************************************
    /* Base method defs, overrides
    /**********************************************************************
     */

    @Override
    public int releaseBuffered(Writer w) throws JacksonException {
        int count = _inputEnd - _inputPtr;
        if (count < 1) { return 0; }
        // let's just advance ptr to end
        int origPtr = _inputPtr;
        _inputPtr += count;
        try {
            w.write(_inputBuffer, origPtr, count);
        } catch (IOException e) {
            throw _wrapIOFailure(e);
        }
        return count;
    }

    @Override public Object streamReadInputSource() { return _reader; }

    @Override
    public boolean willInternPropertyNames() {
        return _symbols.willInternStrings();
    }

    protected char getNextChar(String eofMsg, JsonToken forToken) throws JacksonException {
        if (_inputPtr >= _inputEnd) {
            if (!_loadMore()) {
                _reportInvalidEOF(eofMsg, forToken);
            }
        }
        return _inputBuffer[_inputPtr++];
    }

    @Override
    protected void _closeInput() {
        /* 25-Nov-2008, tatus: As per [JACKSON-16] we are not to call close()
         *   on the underlying Reader, unless we "own" it, or auto-closing
         *   feature is enabled.
         *   One downside is that when using our optimized
         *   Reader (granted, we only do that for UTF-32...) this
         *   means that buffer recycling won't work correctly.
         */
        if (_reader != null) {
            if (_ioContext.isResourceManaged() || isEnabled(StreamReadFeature.AUTO_CLOSE_SOURCE)) {
                try {
                    _reader.close();
                } catch (IOException e) {
                    throw _wrapIOFailure(e);
                }
            }
            _reader = null;
        }
    }

    /**
     * Method called to release internal buffers owned by the base
     * reader. This may be called along with {@link #_closeInput} (for
     * example, when explicitly closing this reader instance), or
     * separately (if need be).
     */
    @Override
    protected void _releaseBuffers()
    {
        super._releaseBuffers();
        // merge new symbols, if any
        _symbols.release();
        // and release buffers, if they are recyclable ones
        if (_bufferRecyclable) {
            char[] buf = _inputBuffer;
            if (buf != null) {
                _inputBuffer = null;
                _ioContext.releaseTokenBuffer(buf);
            }
        }
    }

    /*
    /**********************************************************************
    /* Low-level access, supporting
    /**********************************************************************
     */

    protected void _loadMoreGuaranteed() throws JacksonException {
        if (!_loadMore()) { _reportInvalidEOF(); }
    }

    protected boolean _loadMore() throws JacksonException
    {
        if (_reader != null) {
            final int count;
            try {
                count = _reader.read(_inputBuffer, 0, _inputBuffer.length);
            } catch (IOException e) {
                throw _wrapIOFailure(e);
            }

            final int bufSize = _inputEnd;
            _currInputProcessed += bufSize;
            _currInputRowStart -= bufSize;
            // 06-Sep-2023, tatu: [core#1046] Enforce max doc length limit
            _streamReadConstraints.validateDocumentLength(_currInputProcessed);

            if (count > 0) {
                // 26-Nov-2015, tatu: Since name-offset requires it too, must offset
                //   this increase to avoid "moving" name-offset, resulting most likely
                //   in negative value, which is fine as combine value remains unchanged.
                _inputPtr = 0;
                _inputEnd = count;
                return true;
            }
            _inputPtr = _inputEnd = 0;
            // End of input
            _closeInput();
            // Should never return 0, so let's fail
            if (count == 0) {
                _reportBadReader(_inputBuffer.length);
            }
        }
        return false;
    }

    /*
    /**********************************************************************
    /* Public API, data access
    /**********************************************************************
     */

    /**
     * Method for accessing textual representation of the current event;
     * if no current event (before first call to {@link #nextToken}, or
     * after encountering end-of-input), returns null.
     * Method can be called for any event.
     *
     * @throws JacksonException if there are general I/O or parse issues, including if the text is too large,
     * see {@link tools.jackson.core.StreamReadConstraints.Builder#maxStringLength(int)}
     */
    @Override
    public final String getString() throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                _finishString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        return _getText2(_currToken);
    }

    @Override
    public int getString(Writer writer) throws JacksonException
    {
        final JsonToken t = _currToken;

        try {
            if (t == JsonToken.VALUE_STRING) {
                if (_tokenIncomplete) {
                    _tokenIncomplete = false;
                    _finishString(); // only strings can be incomplete
                }
                return _textBuffer.contentsToWriter(writer);
            }
            if (t == JsonToken.PROPERTY_NAME) {
                String n = _streamReadContext.currentName();
                writer.write(n);
                return n.length();
            }
            if (t != null) {
                if (t.isNumeric() || t == JsonToken.VALUE_EMBEDDED_OBJECT) {
                    return _textBuffer.contentsToWriter(writer);
                }
                char[] ch = t.asCharArray();
                writer.write(ch);
                return ch.length;
            }
        } catch (IOException e) {
            throw _wrapIOFailure(e);
        }
        return 0;
    }

    @Override
    public long readString(Writer writer) throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            try {
                if (_tokenIncomplete) {
                    return _streamString(writer);
                }
                long len = _textBuffer.contentsToWriter(writer);
                _textBuffer.resetWithEmpty();
                return len;
            } catch (IOException e) {
                throw _wrapIOFailure(e);
            }
        }
        return getString(writer);
    }

    // // // Let's override default impls for improved performance

    @Override
    public final String getValueAsString() throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                _finishString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        if (_currToken == JsonToken.PROPERTY_NAME) {
            return currentName();
        }
        return super.getValueAsString(null);
    }

    @Override
    public final String getValueAsString(String defValue) throws JacksonException {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                _finishString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        if (_currToken == JsonToken.PROPERTY_NAME) {
            return currentName();
        }
        return super.getValueAsString(defValue);
    }

    protected final String _getText2(JsonToken t) throws JacksonException {
        if (t == null) {
            return null;
        }
        switch (t.id()) {
        case ID_PROPERTY_NAME:
            return _streamReadContext.currentName();

        case ID_STRING:
            // fall through
        case ID_NUMBER_INT:
        case ID_NUMBER_FLOAT:
            return _textBuffer.contentsAsString();
        case ID_EMBEDDED_OBJECT:
            return _embeddedText();
        default:
            return t.asString();
        }
    }

    @Override
    public final char[] getStringCharacters() throws JacksonException
    {
        if (_currToken != null) { // null only before/after document
            switch (_currToken.id()) {
            case ID_PROPERTY_NAME:
                return currentNameInBuffer();
            case ID_STRING:
                if (_tokenIncomplete) {
                    _tokenIncomplete = false;
                    _finishString(); // only strings can be incomplete
                }
                // fall through
            case ID_NUMBER_INT:
            case ID_NUMBER_FLOAT:
            case ID_EMBEDDED_OBJECT:
                return _textBuffer.getTextBuffer();
            default:
                return _currToken.asCharArray();
            }
        }
        return null;
    }

    @Override
    public final int getStringLength() throws JacksonException
    {
        if (_currToken != null) { // null only before/after document
            switch (_currToken.id()) {
            case ID_PROPERTY_NAME:
                return _streamReadContext.currentName().length();
            case ID_STRING:
                if (_tokenIncomplete) {
                    _tokenIncomplete = false;
                    _finishString(); // only strings can be incomplete
                }
                // fall through
            case ID_NUMBER_INT:
            case ID_NUMBER_FLOAT:
            case ID_EMBEDDED_OBJECT:
                return _textBuffer.size();
            default:
                return _currToken.asCharArray().length;
            }
        }
        return 0;
    }

    @Override
    public final int getStringOffset() throws JacksonException
    {
        // Most have offset of 0, only some may have other values:
        if (_currToken != null) {
            switch (_currToken.id()) {
            case ID_PROPERTY_NAME:
                return 0;
            case ID_STRING:
                if (_tokenIncomplete) {
                    _tokenIncomplete = false;
                    _finishString(); // only strings can be incomplete
                }
                // fall through
            case ID_NUMBER_INT:
            case ID_NUMBER_FLOAT:
            case ID_EMBEDDED_OBJECT:
                return _textBuffer.getTextOffset();
            default:
            }
        }
        return 0;
    }

    @Override
    public byte[] getBinaryValue(Base64Variant b64variant) throws JacksonException
    {
        if ((_currToken == JsonToken.VALUE_EMBEDDED_OBJECT) && (_binaryValue != null)) {
            return _binaryValue;
        }
        if (_currToken != JsonToken.VALUE_STRING) {
            _reportError("Current token ("+_currToken+") not VALUE_STRING or VALUE_EMBEDDED_OBJECT, cannot access as binary");
        }
        // To ensure that we won't see inconsistent data, better clear up state
        if (_tokenIncomplete) {
            try {
                _binaryValue = _decodeBase64(b64variant);
            } catch (IllegalArgumentException iae) {
                throw _constructReadException("Failed to decode VALUE_STRING as base64 (%s): %s",
                        b64variant, iae.getMessage());
            }
            // Incomplete cleared by `_decodeBase64()` only when reaching end of value;
            // allows for accessing other textual content in error cases
        } else { // may actually require conversion...
            if (_binaryValue == null) {
                @SuppressWarnings("resource")
                ByteArrayBuilder builder = _getByteArrayBuilder();
                _decodeBase64(getString(), builder, b64variant);
                _binaryValue = builder.toByteArray();
            }
        }
        return _binaryValue;
    }

    @Override
    public int readBinaryValue(Base64Variant b64variant, OutputStream out) throws JacksonException
    {
        // if we have already read the token, just use whatever we may have
        if (!_tokenIncomplete || _currToken != JsonToken.VALUE_STRING) {
            byte[] b = getBinaryValue(b64variant);
            try {
                out.write(b);
            } catch (IOException e) {
                throw _wrapIOFailure(e);
            }
            return b.length;
        }
        // otherwise do "real" incremental parsing...
        byte[] buf = _ioContext.allocBase64Buffer();
        try {
            return _readBinary(b64variant, out, buf);
        } finally {
            _ioContext.releaseBase64Buffer(buf);
        }
    }

    protected int _readBinary(Base64Variant b64variant, OutputStream out, byte[] buffer) throws JacksonException
    {
        int outputPtr = 0;
        final int outputEnd = buffer.length - 3;
        int outputCount = 0;

        while (true) {
            // first, we'll skip preceding white space, if any
            char ch;
            do {
                if (_inputPtr >= _inputEnd) {
                    _loadMoreGuaranteed();
                }
                ch = _inputBuffer[_inputPtr++];
            } while (ch <= INT_SPACE);
            int bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) { // reached the end, fair and square?
                if (ch == '"') {
                    break;
                }
                bits = _decodeBase64Escape(b64variant, ch, 0);
                if (bits < 0) { // white space to skip
                    continue;
                }
            }

            // enough room? If not, flush
            if (outputPtr > outputEnd) {
                outputCount += outputPtr;
                try {
                    out.write(buffer, 0, outputPtr);
                } catch (IOException e) {
                    throw _wrapIOFailure(e);
                }
                outputPtr = 0;
            }

            int decodedData = bits;

            // then second base64 char; can't get padding yet, nor ws

            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                bits = _decodeBase64Escape(b64variant, ch, 1);
            }
            decodedData = (decodedData << 6) | bits;

            // third base64 char; can be padding, but not ws
            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);

            // First branch: can get padding (-> 1 byte)
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // could also just be missing padding
                    if (ch == '"') {
                        decodedData >>= 4;
                        buffer[outputPtr++] = (byte) decodedData;
                        if (b64variant.requiresPaddingOnRead()) {
                            --_inputPtr; // to keep parser state bit more consistent
                            _handleBase64MissingPadding(b64variant);
                        }
                        break;
                    }
                    bits = _decodeBase64Escape(b64variant, ch, 2);
                }
                if (bits == Base64Variant.BASE64_VALUE_PADDING) {
                    // Ok, must get padding
                    if (_inputPtr >= _inputEnd) {
                        _loadMoreGuaranteed();
                    }
                    ch = _inputBuffer[_inputPtr++];
                    if (!b64variant.usesPaddingChar(ch)) {
                        if (_decodeBase64Escape(b64variant, ch, 3) != Base64Variant.BASE64_VALUE_PADDING) {
                            _reportInvalidBase64Char(b64variant, ch, 3, "expected padding character '"+b64variant.getPaddingChar()+"'");
                        }
                    }
                    // Got 12 bits, only need 8, need to shift
                    decodedData >>= 4;
                    buffer[outputPtr++] = (byte) decodedData;
                    continue;
                }
            }
            // Nope, 2 or 3 bytes
            decodedData = (decodedData << 6) | bits;
            // fourth and last base64 char; can be padding, but not ws
            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // as per could also just be missing padding
                    if (ch == '"') {
                        decodedData >>= 2;
                        buffer[outputPtr++] = (byte) (decodedData >> 8);
                        buffer[outputPtr++] = (byte) decodedData;
                        if (b64variant.requiresPaddingOnRead()) {
                            --_inputPtr; // to keep parser state bit more consistent
                            _handleBase64MissingPadding(b64variant);
                        }
                        break;
                    }
                    bits = _decodeBase64Escape(b64variant, ch, 3);
                }
                if (bits == Base64Variant.BASE64_VALUE_PADDING) {
                    /* With padding we only get 2 bytes; but we have
                     * to shift it a bit so it is identical to triplet
                     * case with partial output.
                     * 3 chars gives 3x6 == 18 bits, of which 2 are
                     * dummies, need to discard:
                     */
                    decodedData >>= 2;
                    buffer[outputPtr++] = (byte) (decodedData >> 8);
                    buffer[outputPtr++] = (byte) decodedData;
                    continue;
                }
            }
            // otherwise, our triplet is now complete
            decodedData = (decodedData << 6) | bits;
            buffer[outputPtr++] = (byte) (decodedData >> 16);
            buffer[outputPtr++] = (byte) (decodedData >> 8);
            buffer[outputPtr++] = (byte) decodedData;
        }
        _tokenIncomplete = false;
        if (outputPtr > 0) {
            outputCount += outputPtr;
            try {
                out.write(buffer, 0, outputPtr);
            } catch (IOException e) {
                throw _wrapIOFailure(e);
            }
        }
        return outputCount;
    }

    /*
    /**********************************************************************
    /* Public API, traversal
    /**********************************************************************
     */

    @Override
    public final JsonToken nextToken() throws JacksonException
    {
        if (_currToken == JsonToken.PROPERTY_NAME) {
            return _nextAfterName();
        }
        final int i = _nextItem();
        if (i < 0) {
            return _currToken;
        }
        if (_streamReadContext.inObject()) {
            _nextProperty(i);
            return _currToken;
        }
        _updateLocation();
        return _startValue(_valueToken(i));
    }

    /**
     * Moves to the next item of the current container: skips the optional
     * comma, and handles the end of the container and of the document.
     *
     * @return First character of the item (already read), or -1 if there is
     *   none: then the current token has been updated
     */
    private final int _nextItem() throws JacksonException
    {
        _numTypesValid = NR_UNKNOWN;
        if (_tokenIncomplete) {
            _skipString(); // only strings can be partial
        }
        _tags = null;
        int i = _skipWSOrEnd();
        _binaryValue = null;
        _embeddedValue = null;

        final FredReadContext ctxt = _streamReadContext;
        if (_appending && ctxt.getNestingDepth() == 1) {
            return _nextAppend(i);
        }
        if (i == INT_RBRACKET || i == INT_RCURLY) {
            return _closeScope(i);
        }
        if (ctxt.expectComma()) {
            if (i == INT_COMMA) {
                i = _skipWS();
                if (i == INT_RBRACKET || i == INT_RCURLY) {
                    return _closeScope(i);
                }
            }
            return i;
        }
        return ctxt.inRoot() ? _rootItem(i) : i;
    }

    /** Reads a property name, the colon and the start of the value. */
    private final String _nextProperty(int i) throws JacksonException
    {
        _updateNameLocation();
        final String name = _parseKey(i);
        _streamReadContext.setCurrentName(name);
        _updateToken(JsonToken.PROPERTY_NAME);
        i = _skipColon();
        _updateLocation();
        _nextToken = _valueToken(i);
        return name;
    }

    @Override
    final JsonToken _valueToken(int i) throws JacksonException
    {
        switch (i) {
        case '"':
            _tokenIncomplete = true;
            return JsonToken.VALUE_STRING;
        case '[':
            return JsonToken.START_ARRAY;
        case '{':
            return JsonToken.START_OBJECT;
        case '-':
            return _parseNegativeNumber();
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            return _parseUnsignedNumber(i);
        case 't':
            if (_matchTrue()) {
                return JsonToken.VALUE_TRUE;
            }
            break;
        case 'f':
            if (_matchFalse()) {
                return JsonToken.VALUE_FALSE;
            }
            break;
        case 'n':
            if (_matchNull()) {
                return JsonToken.VALUE_NULL;
            }
            break;
        default:
        }
        return _oddValue(i);
    }

    @Override
    public void finishToken() throws JacksonException {
        // No current token if Base64 decoding failed on `maxStringLength`: may be in the
        // middle of value, to be skipped by `nextToken()`
        if (_tokenIncomplete && (_currToken != null)) {
            _tokenIncomplete = false;
            _finishString(); // only strings can be incomplete
        }
    }

    /*
    /**********************************************************************
    /* Public API, nextXxx() overrides
    /**********************************************************************
     */

    @Override
    public boolean nextName(SerializableString sstr) throws JacksonException
    {
        // // // Note: most of code below is copied from nextToken()

        if (_currToken == JsonToken.PROPERTY_NAME) {
            _nextAfterName();
            return false;
        }
        final int i = _nextItem();
        if (i < 0) {
            return false;
        }
        if (!_streamReadContext.inObject()) {
            _updateLocation();
            _startValue(_valueToken(i));
            return false;
        }

        if (i == INT_QUOTE) {
            // when doing literal match, must consider escaping:
            char[] nameChars = sstr.asQuotedChars();
            final int len = nameChars.length;

            // Require 4 more bytes for faster skipping of colon that follows name
            if ((_inputPtr + len + 4) < _inputEnd) { // maybe...
                // first check length match by
                final int end = _inputPtr+len;
                if (_inputBuffer[end] == '"') {
                    int offset = 0;
                    int ptr = _inputPtr;
                    while (true) {
                        if (ptr == end) { // yes, match!
                            _updateNameLocation();
                            _streamReadContext.setCurrentName(sstr.getValue());
                            _updateToken(JsonToken.PROPERTY_NAME);
                            final int next = _skipColonFast(ptr+1);
                            _updateLocation();
                            _nextToken = _valueToken(next);
                            return true;
                        }
                        if (nameChars[offset] != _inputBuffer[ptr]) {
                            break;
                        }
                        ++offset;
                        ++ptr;
                    }
                }
            }
        }
        return _nextProperty(i).equals(sstr.getValue());
    }

    @Override
    public String nextName() throws JacksonException
    {
        if (_currToken == JsonToken.PROPERTY_NAME) {
            _nextAfterName();
            return null;
        }
        final int i = _nextItem();
        if (i < 0) {
            return null;
        }
        if (!_streamReadContext.inObject()) {
            _updateLocation();
            _startValue(_valueToken(i));
            return null;
        }
        return _nextProperty(i);
    }

    // 07-Sep-2026, tatu: [core#1688] On a match, commit the value token that
    //    `nextName()` already classified into `_nextToken`, instead of paying
    //    for a separate `nextToken()` call
    @Override
    public int nextNameMatchAndToken(PropertyNameMatcher matcher) throws JacksonException
    {
        String name = nextName();
        if (name != null) {
            int match = matcher.matchName(name);
            if (match >= 0) {
                _nextAfterName();
            }
            return match;
        }
        if (_currToken == JsonToken.END_OBJECT) {
            return PropertyNameMatcher.MATCH_END_OBJECT;
        }
        return PropertyNameMatcher.MATCH_ODD_TOKEN;
    }

    /*
    /**********************************************************************
    /* Internal methods, number parsing
    /**********************************************************************
     */

    /**
     * Initial parsing method for number values. It needs to be able
     * to parse enough input to be able to determine whether the
     * value is to be considered a simple integer value, or a more
     * generic decimal value: latter of which needs to be expressed
     * as a floating point number. The basic rule is that if the number
     * has no fractional or exponential part, it is an integer; otherwise
     * a floating point number.
     *<p>
     * Because much of input has to be processed in any case, no partial
     * parsing is done: all input text will be stored for further
     * processing. However, actual numeric value conversion will be
     * deferred, since it is usually the most complicated and costliest
     * part of processing.
     *
     * @param ch The first non-null digit character of the number to parse
     *
     * @return Type of token decoded, usually {@link JsonToken#VALUE_NUMBER_INT}
     *    or {@link JsonToken#VALUE_NUMBER_FLOAT}
     *
     * @throws JacksonIOException for low-level read issues
     * @throws StreamReadException for decoding problems
     */
    protected final JsonToken _parseUnsignedNumber(int ch) throws JacksonException
    {
        /* Although we will always be complete with respect to textual
         * representation (that is, all characters will be parsed),
         * actual conversion to a number is deferred. Thus, need to
         * note that no representations are valid yet
         */
        int ptr = _inputPtr;
        int startPtr = ptr-1; // to include digit already read
        final int inputLen = _inputEnd;

        // One special case, leading zero(es):
        if (ch == INT_0) {
            return _parseNumber2(false, startPtr);
        }

        /* First, let's see if the whole number is contained within
         * the input buffer unsplit. This should be the common case;
         * and to simplify processing, we will just reparse contents
         * in the alternative case (number split on buffer boundary)
         */

        int intLen = 1; // already got one

        // First let's get the obligatory integer part:
        int_loop:
        while (true) {
            if (ptr >= inputLen) {
                _inputPtr = startPtr;
                return _parseNumber2(false, startPtr);
            }
            ch = _inputBuffer[ptr++];
            if (ch < INT_0 || ch > INT_9) {
                break int_loop;
            }
            ++intLen;
        }
        if (ch == INT_PERIOD || (ch | 0x20) == INT_e) { // ~ '.eE'
            _inputPtr = ptr;
            return _parseFloat(ch, startPtr, ptr, false, intLen);
        }
        // Got it all: let's add to text buffer for parsing, access
        --ptr; // need to push back following separator
        _inputPtr = ptr;
        _textBuffer.resetWithShared(_inputBuffer, startPtr, ptr-startPtr);
        if (!FredChars.endsNumber(ch)) {
            return _oddNumber();
        }
        return resetInt(false, intLen);
    }

    private final JsonToken _parseFloat(int ch, int startPtr, int ptr, boolean neg, int intLen)
        throws JacksonException
    {
        final int inputEnd = _inputEnd;
        int fractLen = 0;

        // And then see if we get other parts
        if (ch == '.') { // yes, fraction
            fract_loop:
            while (true) {
                if (ptr >= inputEnd) {
                    return _parseNumber2(neg, startPtr);
                }
                ch = _inputBuffer[ptr++];
                if (ch < INT_0 || ch > INT_9) {
                    break fract_loop;
                }
                ++fractLen;
            }
            if (fractLen == 0) {
                _inputPtr = ptr - 1; // the last character read is not part of the number
                _textBuffer.resetWithShared(_inputBuffer, startPtr, _inputPtr - startPtr);
                return _oddNumber();
            }
        }
        int expLen = 0;
        if ((ch | 0x20) == INT_e) { // ~ 'eE' and/or exponent
            if (ptr >= inputEnd) {
                _inputPtr = startPtr;
                return _parseNumber2(neg, startPtr);
            }
            // Sign indicator?
            ch = _inputBuffer[ptr++];
            if (ch == INT_MINUS || ch == INT_PLUS) { // yup, skip for now
                if (ptr >= inputEnd) {
                    _inputPtr = startPtr;
                    return _parseNumber2(neg, startPtr);
                }
                ch = _inputBuffer[ptr++];
            }
            while (ch <= INT_9 && ch >= INT_0) {
                ++expLen;
                if (ptr >= inputEnd) {
                    _inputPtr = startPtr;
                    return _parseNumber2(neg, startPtr);
                }
                ch = _inputBuffer[ptr++];
            }
            // must be followed by sequence of ints, one minimum
            if (expLen == 0) {
                _inputPtr = ptr - 1; // the last character read is not part of the number
                _textBuffer.resetWithShared(_inputBuffer, startPtr, _inputPtr - startPtr);
                return _oddNumber();
            }
        }
        --ptr; // need to push back following separator
        _inputPtr = ptr;
        _textBuffer.resetWithShared(_inputBuffer, startPtr, ptr-startPtr);
        if (!FredChars.endsNumber(ch)) {
            return _oddNumber();
        }
        // And there we have it!
        return resetFloat(neg, intLen, fractLen, expLen);
    }

    private final JsonToken _parseNegativeNumber() throws JacksonException
    {
        int ptr = _inputPtr;
        // [core#784]: Include sign character ('+' or '-') in textual representation
        int startPtr = ptr - 1; // to include sign already read
        final int inputEnd = _inputEnd;

        if (ptr >= inputEnd) {
            return _parseNumber2(true, startPtr);
        }
        int ch = _inputBuffer[ptr++];
        // First check: must have a digit to follow minus sign
        if (ch > INT_9 || ch < INT_0) { // -inf, or an error
            _textBuffer.resetWithShared(_inputBuffer, startPtr, 1);
            return _oddNumber();
        }
        if (ch == INT_0) {
            return _parseNumber2(true, startPtr);
        }
        int intLen = 1; // already got one

        // First let's get the obligatory integer part:
        int_loop:
        while (true) {
            if (ptr >= inputEnd) {
                return _parseNumber2(true, startPtr);
            }
            ch = _inputBuffer[ptr++];
            if (ch < INT_0 || ch > INT_9) {
                break int_loop;
            }
            ++intLen;
        }

        if (ch == INT_PERIOD || (ch | 0x20) == INT_e) { // ~ '.eE'
            _inputPtr = ptr;
            return _parseFloat(ch, startPtr, ptr, true, intLen);
        }
        --ptr;
        _inputPtr = ptr;
        _textBuffer.resetWithShared(_inputBuffer, startPtr, ptr-startPtr);
        if (!FredChars.endsNumber(ch)) {
            return _oddNumber();
        }
        return resetInt(true, intLen);
    }

    /**
     * Method called to parse a number, when the primary parse
     * method has failed to parse it, due to it being split on
     * buffer boundary. As a result code is very similar, except
     * that it has to explicitly copy contents to the text buffer
     * instead of just sharing the main input buffer.
     *
     * @param neg Whether number being decoded is negative or not
     * @param startPtr Offset in input buffer for the next character of content
     *
     * @return Type of token decoded, usually {@link JsonToken#VALUE_NUMBER_INT}
     *    or {@link JsonToken#VALUE_NUMBER_FLOAT}
     *
     * @throws JacksonIOException for low-level read issues
     * @throws StreamReadException for decoding problems
     */
    private final JsonToken _parseNumber2(boolean neg, int startPtr) throws JacksonException
    {
        // Check if there's a sign character at startPtr
        _inputPtr = neg ? (startPtr + 1) : startPtr;
        char[] outBuf = _textBuffer.emptyAndGetCurrentSegment();
        int outPtr = 0;
        if (neg) {
            outBuf[outPtr++] = '-';
        }

        // This is the place to do leading-zero check(s) too:
        int intLen = 0;
        final int first = _peek();
        if (first < INT_0 || first > INT_9) { // only after a sign
            _textBuffer.setCurrentLength(outPtr);
            return _oddNumber();
        }
        char c = _inputBuffer[_inputPtr++];
        boolean eof = false;

        // Ok, first the obligatory integer part:
        int_loop:
        while (c >= '0' && c <= '9') {
            ++intLen;
            if (outPtr >= outBuf.length) {
                _streamReadConstraints.validateIntegerLength(intLen);
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = c;
            if (_inputPtr >= _inputEnd && !_loadMore()) {
                // EOF is legal for main level int values
                c = CHAR_NULL;
                eof = true;
                break int_loop;
            }
            c = _inputBuffer[_inputPtr++];
        }
        if (first == INT_0 && intLen > 1) {
            return _oddNumber2(outPtr, eof);
        }

        boolean isFloat = false;
        int fractLen = 0;
        // And then see if we get other parts
        if (c == '.') { // yes, fraction
            isFloat = true;
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = c;

            fract_loop:
            while (true) {
                if (_inputPtr >= _inputEnd && !_loadMore()) {
                    eof = true;
                    break fract_loop;
                }
                c = _inputBuffer[_inputPtr++];
                if (c < INT_0 || c > INT_9) {
                    break fract_loop;
                }
                ++fractLen;
                if (outPtr >= outBuf.length) {
                    // 07-Sep-2026, tatu: [core#1686] Check length before growing buffer
                    _streamReadConstraints.validateFPLength(intLen + fractLen);
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = c;
            }
            if (fractLen == 0) {
                return _oddNumber2(outPtr, eof);
            }
        }

        int expLen = 0;
        if ((c | 0x20) == INT_e) { // ~ 'eE' exponent?
            isFloat = true;
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = c;
            // Not optional, can require that we get one more char
            c = (_inputPtr < _inputEnd) ? _inputBuffer[_inputPtr++]
                : getNextChar("expected a digit for number exponent", JsonToken.VALUE_NUMBER_FLOAT);
            // Sign indicator?
            if (c == '-' || c == '+') {
                if (outPtr >= outBuf.length) {
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = c;
                // Likewise, non optional:
                c = (_inputPtr < _inputEnd) ? _inputBuffer[_inputPtr++]
                    : getNextChar("expected a digit for number exponent", JsonToken.VALUE_NUMBER_FLOAT);
            }

            exp_loop:
            while (c <= INT_9 && c >= INT_0) {
                ++expLen;
                if (outPtr >= outBuf.length) {
                    _streamReadConstraints.validateFPLength(intLen + fractLen + expLen);
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = c;
                if (_inputPtr >= _inputEnd && !_loadMore()) {
                    eof = true;
                    break exp_loop;
                }
                c = _inputBuffer[_inputPtr++];
            }
            // must be followed by sequence of ints, one minimum
            if (expLen == 0) {
                return _oddNumber2(outPtr, false);
            }
        }

        if (!eof) {
            if (!FredChars.endsNumber(c)) {
                return _oddNumber2(outPtr, false);
            }
            --_inputPtr; // to push back trailing char (comma etc)
        }
        _textBuffer.setCurrentLength(outPtr);

        // And there we have it!
        if (!isFloat) {
            return resetInt(neg, intLen);
        }
        return resetFloat(neg, intLen, fractLen, expLen);
    }

    /** Not a JSON number; unless at the end of the input, the last character read is not in the buffer. */
    private final JsonToken _oddNumber2(int outPtr, boolean eof) throws JacksonException
    {
        if (!eof) {
            --_inputPtr;
        }
        _textBuffer.setCurrentLength(outPtr);
        return _oddNumber();
    }

    /*
    /**********************************************************************
    /* Internal methods, secondary parsing
    /**********************************************************************
     */

    protected final String _parseName() throws JacksonException
    {
        // First: let's try to see if we have a simple name: one that does
        // not cross input buffer boundary, and does not contain escape sequences.
        int ptr = _inputPtr;
        int hash = _hashSeed;
        final int[] codes = _icLatin1;

        while (ptr < _inputEnd) {
            int ch = _inputBuffer[ptr];
            if (ch < codes.length && codes[ch] != 0) {
                if (ch == '"') {
                    final int start = _inputPtr;
                    _inputPtr = ptr+1; // to skip the quote
                    return _symbols.findSymbol(_inputBuffer, start, ptr - start, hash);
                }
                break;
            }
            hash = (hash * CharsToNameCanonicalizer.HASH_MULT) + ch;
            ++ptr;
        }
        int start = _inputPtr;
        _inputPtr = ptr;
        return _parseName2(start, hash, INT_QUOTE);
    }

    private String _parseName2(int startPtr, int hash, int endChar) throws JacksonException
    {
        _textBuffer.resetWithShared(_inputBuffer, startPtr, _inputPtr - startPtr);

        /* Output pointers; calls will also ensure that the buffer is
         * not shared and has room for at least one more char.
         */
        char[] outBuf = _textBuffer.getCurrentSegment();
        int outPtr = _textBuffer.getCurrentSegmentSize();
        // 28-Jul-2026, tinyb0y: [core#1643] Track total length accumulated so far so we
        //   can validate against `maxNameLength` incrementally, same as byte-based
        //   parsers already do via `ParserBase._growNameDecodeBuffer()`. Without this,
        //   only the much larger `maxStringLength` bound (enforced inside
        //   `TextBuffer.finishCurrentSegment()`) applies until the whole name has
        //   already been buffered.
        //   Note: only updated when segment gets full (at which point `outPtr` is
        //   always exactly `outBuf.length`), to keep the per-character loop tight.
        int totalLen = 0;

        while (true) {
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) {
                    _reportInvalidEOF(" in property name", JsonToken.PROPERTY_NAME);
                }
            }
            char c = _inputBuffer[_inputPtr++];
            int i = c;
            if (i <= INT_BACKSLASH) {
                if (i == INT_BACKSLASH) {
                    /* Although chars outside of BMP are to be escaped as
                     * an UTF-16 surrogate pair, does that affect decoding?
                     * For now let's assume it does not.
                     */
                    c = _decodeEscaped();
                    // 05-Sep-2026, elang2: [core#1683] Validate JSON-escaped surrogates
                    //   in property name; mirror of [core#1541] fix in UTF8StreamJsonParser.
                    if (c >= 0xD800 && c <= 0xDFFF) {
                        if (c < 0xDC00) { // high surrogate: must be followed by low surrogate escape
                            char hi = c;
                            if (_inputPtr >= _inputEnd) {
                                if (!_loadMore()) {
                                    _reportInvalidEOF(" in property name", JsonToken.PROPERTY_NAME);
                                }
                            }
                            if (_inputBuffer[_inputPtr] != INT_BACKSLASH) {
                                _reportUnexpectedCharAfterHighSurrogate(_inputBuffer[_inputPtr], "property name");
                            }
                            ++_inputPtr;
                            char lo = _decodeEscaped();
                            if (lo < 0xDC00 || lo > 0xDFFF) {
                                _reportBrokenSurrogatePair(lo, "property name");
                            }
                            // Store as two UTF-16 code units. Hash includes the low
                            // surrogate below; add high surrogate here.
                            hash = (hash * CharsToNameCanonicalizer.HASH_MULT) + hi;
                            // Room for one char is guaranteed at loop start.
                            outBuf[outPtr++] = hi;
                            if (outPtr >= outBuf.length) {
                                totalLen += outBuf.length;
                                _streamReadConstraints.validateNameLength(totalLen);
                                outBuf = _textBuffer.finishCurrentSegment();
                                outPtr = 0;
                            }
                            c = lo;
                        } else { // lone low surrogate
                            _reportUnexpectedLowSurrogate(c, "property name");
                        }
                    }
                } else if (i <= endChar) {
                    if (i == endChar) {
                        break;
                    }
                    if (i < INT_SPACE) {
                        _throwUnquotedSpace(i, "name");
                    }
                }
            }
            hash = (hash * CharsToNameCanonicalizer.HASH_MULT) + c;
            // Ok, let's add char to output:
            outBuf[outPtr++] = c;

            // Need more room?
            if (outPtr >= outBuf.length) {
                totalLen += outBuf.length;
                _streamReadConstraints.validateNameLength(totalLen);
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
        }
        _textBuffer.setCurrentLength(outPtr);
        {
            final TextBuffer tb = _textBuffer;
            final char[] buf = tb.getTextBuffer();
            final int start = tb.getTextOffset();
            return _symbols.findSymbol(buf, start, tb.size(), hash);
        }
    }

    @Override
    String _parseKey(int i) throws JacksonException
    {
        if (i == INT_QUOTE) {
            return _parseName();
        }
        if (i == '`') {
            return _rawString();
        }
        if (!FredChars.isNameStart(i)) {
            return _reportUnexpected(i, "expected a property name");
        }
        return _parseBareName(i);
    }

    @Override
    String _parseBareName(int i) throws JacksonException
    {
        int ptr = _inputPtr;
        // The hash covers all the characters, as in `_parseName()`
        int hash = (_hashSeed * CharsToNameCanonicalizer.HASH_MULT) + i;
        final int start = ptr - 1; // -1 to bring back first char
        boolean surrogates = Character.isSurrogate((char) i);

        for (final int inputLen = _inputEnd; ptr < inputLen; ++ptr) {
            final char ch = _inputBuffer[ptr];
            if (!FredChars.isNameChar(ch)) {
                _inputPtr = ptr;
                return _verifySurrogates(
                        _symbols.findSymbol(_inputBuffer, start, ptr - start, hash), surrogates);
            }
            surrogates |= Character.isSurrogate(ch);
            hash = (hash * CharsToNameCanonicalizer.HASH_MULT) + ch;
        }
        _inputPtr = ptr;
        return _parseBareName2(start, hash);
    }

    private String _verifySurrogates(String name, boolean check) throws JacksonException
    {
        if (check) {
            for (int i = 0; i < name.length(); ++i) {
                final int c = name.codePointAt(i);
                if (c > 0xFFFF) {
                    ++i;
                } else if (Character.isSurrogate((char) c)) {
                    _reportError("Unpaired surrogate in an unquoted name");
                }
            }
        }
        return name;
    }

    @Override
    <T> T _reportUnexpected(int c, String expected) throws JacksonException
    {
        if (Character.isHighSurrogate((char) c)) {
            final int low = _peek();
            if (low >= 0 && Character.isLowSurrogate((char) low)) {
                ++_inputPtr;
                c = Character.toCodePoint((char) c, (char) low);
            }
        }
        return _reportUnexpectedChar(c, expected);
    }

    @Override
    int _ascii(int c) {
        return c;
    }

    @Override
    int _peek() throws JacksonException
    {
        return (_inputPtr < _inputEnd || _loadMore()) ? _inputBuffer[_inputPtr] : -1;
    }

    @Override
    int _nextChar() throws JacksonException
    {
        return (_inputPtr < _inputEnd || _loadMore()) ? _inputBuffer[_inputPtr++] : -1;
    }

    private String _parseBareName2(int startPtr, int hash) throws JacksonException
    {
        _textBuffer.resetWithShared(_inputBuffer, startPtr, _inputPtr - startPtr);
        char[] outBuf = _textBuffer.getCurrentSegment();
        int outPtr = _textBuffer.getCurrentSegmentSize();
        // 28-Jul-2026, tinyb0y: [core#1643] Same incremental `maxNameLength` check as
        //   `_parseName2()` needs to apply to unquoted ("odd") names as well
        int totalLen = 0;

        while (true) {
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) { // the name of a nullary tag may end the document
                    break;
                }
            }
            char c = _inputBuffer[_inputPtr];
            int i = c;
            if (!FredChars.isNameChar(c)) {
                break;
            }
            ++_inputPtr;
            hash = (hash * CharsToNameCanonicalizer.HASH_MULT) + i;
            // Ok, let's add char to output:
            outBuf[outPtr++] = c;

            // Need more room?
            if (outPtr >= outBuf.length) {
                totalLen += outBuf.length;
                _streamReadConstraints.validateNameLength(totalLen);
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
        }
        _textBuffer.setCurrentLength(outPtr);
        {
            final TextBuffer tb = _textBuffer;
            final char[] buf = tb.getTextBuffer();
            final int start = tb.getTextOffset();
            return _verifySurrogates(_symbols.findSymbol(buf, start, tb.size(), hash), true);
        }
    }

    protected final void _finishString() throws JacksonException
    {
        /* First: let's try to see if we have simple String value: one
         * that does not cross input buffer boundary, and does not
         * contain escape sequences.
         */
        int ptr = _inputPtr;
        final int inputLen = _inputEnd;

        if (ptr < inputLen) {
            final int[] codes = _icLatin1;
            final int maxCode = codes.length;

            do {
                int ch = _inputBuffer[ptr];
                if (ch < maxCode && codes[ch] != 0) {
                    if (ch == '"') {
                        _textBuffer.resetWithShared(_inputBuffer, _inputPtr, (ptr-_inputPtr));
                        _inputPtr = ptr+1;
                        // Yes, we got it all
                        return;
                    }
                    break;
                }
                ++ptr;
            } while (ptr < inputLen);
        }

        // Either ran out of input, or bumped into an escape sequence...
        _textBuffer.resetWithCopy(_inputBuffer, _inputPtr, (ptr-_inputPtr));
        _inputPtr = ptr;
        _finishString2();
    }

    protected void _finishString2() throws JacksonException
    {
        char[] outBuf = _textBuffer.getCurrentSegment();
        int outPtr = _textBuffer.getCurrentSegmentSize();
        final int[] codes = _icLatin1;
        final int maxCode = codes.length;

        while (true) {
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) {
                    _reportInvalidEOF(": was expecting closing quote for a string value",
                            JsonToken.VALUE_STRING);
                }
            }
            char c = _inputBuffer[_inputPtr++];
            int i = c;
            if (i < maxCode && codes[i] != 0) {
                if (i == INT_QUOTE) {
                    break;
                } else if (i == INT_BACKSLASH) {
                    /* Although chars outside of BMP are to be escaped as
                     * an UTF-16 surrogate pair, does that affect decoding?
                     * For now let's assume it does not.
                     */
                    c = _decodeEscaped();
                } else if (i < INT_SPACE) {
                    _handleInvalidStringChar(i);
                } // anything else?
            }
            // Need more room?
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            // Ok, let's add char to output:
            outBuf[outPtr++] = c;
        }
        _textBuffer.setCurrentLength(outPtr);
    }

    /**
     * Method called to skim through rest of unparsed String value,
     * if it is not needed. This can be done bit faster if contents
     * need not be stored for future access.
     *
     * @throws JacksonIOException for low-level read issues
     * @throws StreamReadException for decoding problems
     */
    protected final void _skipString() throws JacksonException
    {
        _tokenIncomplete = false;

        int inPtr = _inputPtr;
        int inLen = _inputEnd;
        char[] inBuf = _inputBuffer;

        while (true) {
            if (inPtr >= inLen) {
                _inputPtr = inPtr;
                if (!_loadMore()) {
                    _reportInvalidEOF(": was expecting closing quote for a string value",
                            JsonToken.VALUE_STRING);
                }
                inPtr = _inputPtr;
                inLen = _inputEnd;
            }
            char c = inBuf[inPtr++];
            int i = c;
            if (i <= INT_BACKSLASH) {
                if (i == INT_BACKSLASH) {
                    // Although chars outside of BMP are to be escaped as an UTF-16 surrogate pair,
                    // does that affect decoding? For now let's assume it does not.
                    _inputPtr = inPtr;
                    /*c = */ _decodeEscaped();
                    inPtr = _inputPtr;
                    inLen = _inputEnd;
                } else if (i <= INT_QUOTE) {
                    if (i == INT_QUOTE) {
                        _inputPtr = inPtr;
                        break;
                    }
                    if (i < INT_SPACE) {
                        _inputPtr = inPtr;
                        _handleInvalidStringChar(i);
                        inPtr = _inputPtr;
                        inLen = _inputEnd;
                    }
                }
            }
        }
    }

    // @since 3.1
    private long _streamString(Writer writer)
        throws IOException, JacksonException
    {
        _tokenIncomplete = false;

        long totalLen = 0;
        int inPtr = _inputPtr;
        int inLen = _inputEnd;
        char[] inBuf = _inputBuffer;
        final long maxStringLen = _streamReadConstraints.getMaxStringLength();

        // Intermediate buffer for bulk writes to improve performance (reused across calls)
        char[] outBuf = _bufferForStringStreaming();
        int outPtr = 0;

        while (true) {
            // Flush intermediate buffer when full
            if (outPtr >= outBuf.length) {
                writer.write(outBuf, 0, outPtr);
                totalLen += outPtr;
                outPtr = 0;
                // Check constraints only at flush boundaries
                if (totalLen > maxStringLen) {
                    _streamReadConstraints.validateStringLengthLong(totalLen);
                }
            }

            if (inPtr >= inLen) {
                // Flush intermediate buffer before loading more
                if (outPtr > 0) {
                    writer.write(outBuf, 0, outPtr);
                    totalLen += outPtr;
                    outPtr = 0;
                    // Check constraints at input buffer boundary
                    if (totalLen > maxStringLen) {
                        _streamReadConstraints.validateStringLengthLong(totalLen);
                    }
                }
                _inputPtr = inPtr;
                if (!_loadMore()) {
                    _reportInvalidEOF(": was expecting closing quote for a string value",
                            JsonToken.VALUE_STRING);
                }
                inPtr = _inputPtr;
                inLen = _inputEnd;
            }
            char c = inBuf[inPtr++];
            int i = c;
            if (i <= INT_BACKSLASH) {
                if (i == INT_BACKSLASH) {
                    _inputPtr = inPtr;
                    c = _decodeEscaped();
                    inPtr = _inputPtr;
                    inLen = _inputEnd;
                } else if (i <= INT_QUOTE) {
                    if (i == INT_QUOTE) {
                        _inputPtr = inPtr;
                        break;
                    }
                    if (i < INT_SPACE) {
                        _inputPtr = inPtr;
                        _handleInvalidStringChar(i);
                        inPtr = _inputPtr;
                        inLen = _inputEnd;
                    }
                }
            }
            // Accumulate character in intermediate buffer
            outBuf[outPtr++] = c;
        }

        // Final flush of remaining characters
        if (outPtr > 0) {
            writer.write(outBuf, 0, outPtr);
            totalLen += outPtr;
            // Validate final string length
            if (totalLen > maxStringLen) {
                _streamReadConstraints.validateStringLengthLong(totalLen);
            }
        }
        _textBuffer.resetWithEmpty();
        return totalLen;
    }

    /*
    /**********************************************************************
    /* Internal methods, other parsing
    /**********************************************************************
     */

    // We actually need to check the character value here
    // (to see if we have \n following \r).
    protected final void _skipCR() throws JacksonException {
        if (_inputPtr < _inputEnd || _loadMore()) {
            if (_inputBuffer[_inputPtr] == '\n') {
                ++_inputPtr;
            }
        }
        ++_currInputRow;
        _currInputRowStart = _inputPtr;
    }

    private final int _skipColon() throws JacksonException
    {
        if ((_inputPtr + 4) >= _inputEnd) {
            return _skipColon2(false);
        }
        char c = _inputBuffer[_inputPtr];
        if (c == ':') { // common case, no leading space
            int i = _inputBuffer[++_inputPtr];
            if (i > INT_SPACE) { // nor trailing
                if (i == INT_SLASH) {
                    return _skipColon2(true);
                }
                ++_inputPtr;
                return i;
            }
            if (i == INT_SPACE || i == INT_TAB) {
                i = _inputBuffer[++_inputPtr];
                if (i > INT_SPACE) {
                    if (i == INT_SLASH) {
                        return _skipColon2(true);
                    }
                    ++_inputPtr;
                    return i;
                }
            }
            return _skipColon2(true); // true -> skipped colon
        }
        if (c == ' ' || c == '\t') {
            c = _inputBuffer[++_inputPtr];
        }
        if (c == ':') {
            int i = _inputBuffer[++_inputPtr];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    return _skipColon2(true);
                }
                ++_inputPtr;
                return i;
            }
            if (i == INT_SPACE || i == INT_TAB) {
                i = _inputBuffer[++_inputPtr];
                if (i > INT_SPACE) {
                    if (i == INT_SLASH) {
                        return _skipColon2(true);
                    }
                    ++_inputPtr;
                    return i;
                }
            }
            return _skipColon2(true);
        }
        return _skipColon2(false);
    }

    private final int _skipColon2(boolean gotColon) throws JacksonException
    {
        while (_inputPtr < _inputEnd || _loadMore()) {
            int i = _inputBuffer[_inputPtr++];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    _skipComment();
                    continue;
                }
                if (gotColon) {
                    return i;
                }
                if (i != INT_COLON) {
                    _reportUnexpectedChar(i, "was expecting a colon to separate property name and value");
                }
                gotColon = true;
                continue;
            }
            if (i < INT_SPACE) {
                if (i == INT_LF) {
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (i == INT_CR) {
                    _skipCR();
                } else if (i != INT_TAB) {
                    _reportInvalidSpace(i);
                }
            }
        }
        _reportInvalidEOF(" within/between "+_streamReadContext.typeDesc()+" entries",
                null);
        return -1;
    }

    // Variant called when we know there's at least 4 more bytes available
    private final int _skipColonFast(int ptr) throws JacksonException
    {
        int i = _inputBuffer[ptr++];
        if (i == INT_COLON) { // common case, no leading space
            i = _inputBuffer[ptr++];
            if (i > INT_SPACE) { // nor trailing
                if (i != INT_SLASH) {
                    _inputPtr = ptr;
                    return i;
                }
            } else if (i == INT_SPACE || i == INT_TAB) {
                i = _inputBuffer[ptr++];
                if (i > INT_SPACE) {
                    if (i != INT_SLASH) {
                        _inputPtr = ptr;
                        return i;
                    }
                }
            }
            _inputPtr = ptr-1;
            return _skipColon2(true); // true -> skipped colon
        }
        if (i == INT_SPACE || i == INT_TAB) {
            i = _inputBuffer[ptr++];
        }
        boolean gotColon = (i == INT_COLON);
        if (gotColon) {
            i = _inputBuffer[ptr++];
            if (i > INT_SPACE) {
                if (i != INT_SLASH) {
                    _inputPtr = ptr;
                    return i;
                }
            } else if (i == INT_SPACE || i == INT_TAB) {
                i = _inputBuffer[ptr++];
                if (i > INT_SPACE) {
                    if (i != INT_SLASH) {
                        _inputPtr = ptr;
                        return i;
                    }
                }
            }
        }
        _inputPtr = ptr-1;
        return _skipColon2(gotColon);
    }

    @Override
    final int _skipWS() throws JacksonException
    {
        int i;
        while (_inputPtr < _inputEnd) {
            i = _inputBuffer[_inputPtr++];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    --_inputPtr;
                    return _skipWS2();
                }
                return i;
            }
            if (i < INT_SPACE) {
                if (i == INT_LF) {
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (i == INT_CR) {
                    _skipCR();
                } else if (i != INT_TAB) {
                    _reportInvalidSpace(i);
                }
            }
        }
        return _skipWS2();
    }

    private final int _skipWS2() throws JacksonException
    {
        while (_inputPtr < _inputEnd || _loadMore()) {
            int i = _inputBuffer[_inputPtr++];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    _skipComment();
                    continue;
                }
                return i;
            }
            if (i < INT_SPACE) {
                if (i == INT_LF) {
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (i == INT_CR) {
                    _skipCR();
                } else if (i != INT_TAB) {
                    _reportInvalidSpace(i);
                }
            }
        }
        throw _constructReadException("Unexpected end-of-input within/between "+_streamReadContext.typeDesc()+" entries");
    }

    @Override
    final int _skipWSOrEnd() throws JacksonException
    {
        // Let's handle first character separately since it is likely that
        // it is either non-whitespace; or we have longer run of white space
        if (_inputPtr >= _inputEnd) {
            if (!_loadMore()) {
                return _eofAsNextChar();
            }
        }
        int i = _inputBuffer[_inputPtr++];
        if (i > INT_SPACE) {
            if (i == INT_SLASH) {
                --_inputPtr;
                return _skipWSOrEnd2();
            }
            return i;
        }
        if (i != INT_SPACE) {
            if (i == INT_LF) {
                ++_currInputRow;
                _currInputRowStart = _inputPtr;
            } else if (i == INT_CR) {
                _skipCR();
            } else if (i != INT_TAB) {
                _reportInvalidSpace(i);
            }
        }

        while (_inputPtr < _inputEnd) {
            i = _inputBuffer[_inputPtr++];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    --_inputPtr;
                    return _skipWSOrEnd2();
                }
                return i;
            }
            if (i != INT_SPACE) {
                if (i == INT_LF) {
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (i == INT_CR) {
                    _skipCR();
                } else if (i != INT_TAB) {
                    _reportInvalidSpace(i);
                }
            }
        }
        return _skipWSOrEnd2();
    }

    private int _skipWSOrEnd2() throws JacksonException
    {
        while (true) {
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) { // We ran out of input...
                    return _eofAsNextChar();
                }
            }
            int i = _inputBuffer[_inputPtr++];
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    _skipComment();
                    continue;
                }
                return i;
            } else if (i != INT_SPACE) {
                if (i == INT_LF) {
                    ++_currInputRow;
                    _currInputRowStart = _inputPtr;
                } else if (i == INT_CR) {
                    _skipCR();
                } else if (i != INT_TAB) {
                    _reportInvalidSpace(i);
                }
            }
        }
    }

    private void _skipComment() throws JacksonException
    {
        if (_inputPtr >= _inputEnd && !_loadMore()) {
            _reportInvalidEOF(" in a comment", null);
        }
        char c = _inputBuffer[_inputPtr++];
        if (c != '/') {
            _reportUnexpected(c, "expected '/' to start a comment");
        }
        _skipLine();
    }

    /** Only a line feed ends a comment; control characters are allowed in it. */
    private void _skipLine() throws JacksonException
    {
        while ((_inputPtr < _inputEnd) || _loadMore()) {
            if (_inputBuffer[_inputPtr++] == INT_LF) {
                ++_currInputRow;
                _currInputRowStart = _inputPtr;
                return;
            }
        }
    }

    @Override
    protected char _decodeEscaped() throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            if (!_loadMore()) {
                _reportInvalidEOF(" in character escape sequence", JsonToken.VALUE_STRING);
            }
        }
        char c = _inputBuffer[_inputPtr++];

        switch (c) {
            // First, ones that are mapped
        case 'b':
            return '\b';
        case 't':
            return '\t';
        case 'n':
            return '\n';
        case 'f':
            return '\f';
        case 'r':
            return '\r';

            // And these are to be returned as they are
        case '"':
        case '/':
        case '\\':
            return c;

        case 'u': // and finally hex-escaped
            break;

        default:
            // 09-Oct-2026, tatu: [core#1744] Backslash-escaped raw surrogate (half of
            //   supplementary character) not allowed, same as with byte-based parsers
            if (Character.isSurrogate(c)) {
                throw _constructReadException("Unrecognized character escape "+_getCharDesc(c),
                        _currentLocationMinusOne());
            }
            return _handleUnrecognizedCharacterEscape(c);
        }

        // Ok, a hex escape. Need 4 characters
        int value = 0;
        for (int i = 0; i < 4; ++i) {
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) {
                    _reportInvalidEOF(" in character escape sequence", JsonToken.VALUE_STRING);
                }
            }
            int ch = _inputBuffer[_inputPtr++];
            int digit = CharTypes.charToHex(ch);
            if (digit < 0) {
                _reportUnexpectedChar(ch, "expected a hex-digit for character escape sequence");
            }
            value = (value << 4) | digit;
        }
        return (char) value;
    }

    /** Whether the keyword and a delimiter are in the buffer; if not, nothing is read. */
    private final boolean _matchTrue()
    {
        final int ptr = _inputPtr;
        final char[] buf = _inputBuffer;
        if ((ptr + 3) < _inputEnd && buf[ptr] == 'r' && buf[ptr + 1] == 'u' && buf[ptr + 2] == 'e'
                && FredChars.isDelimiter(buf[ptr + 3])) {
            _inputPtr = ptr + 3;
            return true;
        }
        return false;
    }

    private final boolean _matchFalse()
    {
        final int ptr = _inputPtr;
        final char[] buf = _inputBuffer;
        if ((ptr + 4) < _inputEnd && buf[ptr] == 'a' && buf[ptr + 1] == 'l' && buf[ptr + 2] == 's' && buf[ptr + 3] == 'e'
                && FredChars.isDelimiter(buf[ptr + 4])) {
            _inputPtr = ptr + 4;
            return true;
        }
        return false;
    }

    private final boolean _matchNull()
    {
        final int ptr = _inputPtr;
        final char[] buf = _inputBuffer;
        if ((ptr + 3) < _inputEnd && buf[ptr] == 'u' && buf[ptr + 1] == 'l' && buf[ptr + 2] == 'l'
                && FredChars.isDelimiter(buf[ptr + 3])) {
            _inputPtr = ptr + 3;
            return true;
        }
        return false;
    }

    /*
    /**********************************************************************
    /* Binary access
    /**********************************************************************
     */

    /**
     * Efficient handling for incremental parsing of base64-encoded
     * textual content.
     *
     * @param b64variant Type of base64 encoding expected in context
     *
     * @return Fully decoded value of base64 content
     *
     * @throws JacksonIOException for low-level read issues
     * @throws StreamReadException for decoding problems
     */
    @SuppressWarnings("resource")
    protected byte[] _decodeBase64(Base64Variant b64variant) throws JacksonException
    {
        ByteArrayBuilder builder = _getByteArrayBuilder();
        // 04-Nov-2026: `maxStringLength` verified periodically and at end, not for every
        //   quartet: `checkEnd` takes the place of `_inputEnd` for the end-of-input check.
        //   Decoding of escapes may reload input, so must force a check after it
        final int maxDecodedLen = _base64MaxDecodedLength();
        int checkEnd = _inputPtr;

        //main_loop:
        while (true) {
            // first, we'll skip preceding white space, if any
            char ch;
            do {
                if (_inputPtr >= checkEnd) {
                    checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
                }
                ch = _inputBuffer[_inputPtr++];
            } while (ch <= INT_SPACE);
            int bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                if (ch == '"') { // reached the end, fair and square?
                    return _finishBase64(builder, maxDecodedLen);
                }
                bits = _decodeBase64Escape(b64variant, ch, 0);
                checkEnd = _inputPtr;
                if (bits < 0) { // white space to skip
                    continue;
                }
            }
            int decodedData = bits;

            // then second base64 char; can't get padding yet, nor ws

            if (_inputPtr >= checkEnd) {
                checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                bits = _decodeBase64Escape(b64variant, ch, 1);
                checkEnd = _inputPtr;
            }
            decodedData = (decodedData << 6) | bits;

            // third base64 char; can be padding, but not ws
            if (_inputPtr >= checkEnd) {
                checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);

            // First branch: can get padding (-> 1 byte)
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // as per [JACKSON-631], could also just be 'missing'  padding
                    if (ch == '"') {
                        decodedData >>= 4;
                        builder.append(decodedData);
                        if (b64variant.requiresPaddingOnRead()) {
                            --_inputPtr; // to keep parser state bit more consistent
                            _handleBase64MissingPadding(b64variant);
                        }
                        return _finishBase64(builder, maxDecodedLen);
                    }
                    bits = _decodeBase64Escape(b64variant, ch, 2);
                    checkEnd = _inputPtr;
                }
                if (bits == Base64Variant.BASE64_VALUE_PADDING) {
                    // Ok, must get more padding chars, then
                    if (_inputPtr >= checkEnd) {
                        checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
                    }
                    ch = _inputBuffer[_inputPtr++];
                    if (!b64variant.usesPaddingChar(ch)) {
                        if (_decodeBase64Escape(b64variant, ch, 3) != Base64Variant.BASE64_VALUE_PADDING) {
                            _reportInvalidBase64Char(b64variant, ch, 3, "expected padding character '"+b64variant.getPaddingChar()+"'");
                        }
                        checkEnd = _inputPtr;
                    }
                    // Got 12 bits, only need 8, need to shift
                    decodedData >>= 4;
                    builder.append(decodedData);
                    continue;
                }
                // otherwise we got escaped other char, to be processed below
            }
            // Nope, 2 or 3 bytes
            decodedData = (decodedData << 6) | bits;
            // fourth and last base64 char; can be padding, but not ws
            if (_inputPtr >= checkEnd) {
                checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
            }
            ch = _inputBuffer[_inputPtr++];
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // as per [JACKSON-631], could also just be 'missing'  padding
                    if (ch == '"') {
                        decodedData >>= 2;
                        builder.appendTwoBytes(decodedData);
                        if (b64variant.requiresPaddingOnRead()) {
                            --_inputPtr; // to keep parser state bit more consistent
                            _handleBase64MissingPadding(b64variant);
                        }
                        return _finishBase64(builder, maxDecodedLen);
                    }
                    bits = _decodeBase64Escape(b64variant, ch, 3);
                    checkEnd = _inputPtr;
                }
                if (bits == Base64Variant.BASE64_VALUE_PADDING) {
                    // With padding we only get 2 bytes; but we have
                    // to shift it a bit so it is identical to triplet
                    // case with partial output.
                    // 3 chars gives 3x6 == 18 bits, of which 2 are
                    // dummies, need to discard:
                    decodedData >>= 2;
                    builder.appendTwoBytes(decodedData);
                    continue;
                }
                // otherwise we got escaped other char, to be processed below
            }
            // otherwise, our triplet is now complete
            decodedData = (decodedData << 6) | bits;
            builder.appendThreeBytes(decodedData);
        }
    }

    // Closing quote consumed: nothing left to skip even if verification fails
    private byte[] _finishBase64(ByteArrayBuilder builder, int maxDecodedLen) throws JacksonException {
        _tokenIncomplete = false;
        if (builder.size() > maxDecodedLen) {
            _reportBase64LengthExceeded(builder);
        }
        return builder.toByteArray();
    }

    // Called when reaching `checkEnd`: input buffer end, or `BASE64_CHECK_INTERVAL` from
    // previous check, so that in-memory input (no reloads) is covered as well
    private int _loadMoreForBase64(ByteArrayBuilder builder, int maxDecodedLen) throws JacksonException {
        if (builder.size() > maxDecodedLen) {
            _reportBase64LengthExceeded(builder);
        }
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        return _inputPtr + Math.min(_inputEnd - _inputPtr, BASE64_CHECK_INTERVAL);
    }

    /*
    /**********************************************************************
    /* Internal methods, location updating
    /**********************************************************************
     */

    @Override
    public TokenStreamLocation currentTokenLocation()
    {
        return new TokenStreamLocation(_contentReference(),
                -1L, _tokenOffset(), _tokenRow(), _tokenCol());
    }

    @Override
    public TokenStreamLocation currentLocation() {
        final int col = _inputPtr - _currInputRowStart + 1; // 1-based
        return new TokenStreamLocation(_contentReference(),
                -1L, _currInputProcessed + _inputPtr,
                _currInputRow, col);
    }

    @Override // @since 2.17
    protected TokenStreamLocation _currentLocationMinusOne() {
        final int prevInputPtr = _inputPtr - 1;
        final int col = prevInputPtr - _currInputRowStart + 1; // 1-based
        return new TokenStreamLocation(_contentReference(),
                -1L, _currInputProcessed + prevInputPtr,
                _currInputRow, col);
    }

    /*
    /**********************************************************************
    /* Error reporting
    /**********************************************************************
     */

    // 05-Sep-2026, elang2: [core#1683] Helpers for reporting malformed JSON-escaped
    //   surrogates; wording mirrors UTF8StreamJsonParser ([core#1541]), plus context.
    private void _reportUnexpectedLowSurrogate(int lo, String ctx) throws JacksonException {
        _reportError("Unexpected low surrogate in " + ctx + ": 0x" + Integer.toHexString(lo));
    }

    private void _reportUnexpectedCharAfterHighSurrogate(int next, String ctx)
            throws JacksonException {
        _reportError("Broken surrogate pair in " + ctx
                + ": expected '\\' to start low surrogate, got 0x" + Integer.toHexString(next));
    }

    private void _reportBrokenSurrogatePair(int lo, String ctx) throws JacksonException {
        _reportError(String.format(
                "Broken surrogate pair in %s: expected low surrogate, got 0x%04X", ctx, lo));
    }

    /*
    /**********************************************************************
    /* Internal methods, other
    /**********************************************************************
     */

}
