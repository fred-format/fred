package io.github.fredformat.fred;

import java.io.*;

import tools.jackson.core.*;
import tools.jackson.core.exc.JacksonIOException;
import tools.jackson.core.exc.StreamReadException;
import tools.jackson.core.exc.UnexpectedEndOfInputException;
import tools.jackson.core.io.CharTypes;
import tools.jackson.core.io.IOContext;
import tools.jackson.core.sym.ByteQuadsCanonicalizer;
import tools.jackson.core.sym.PropertyNameMatcher;
import tools.jackson.core.util.*;

import static tools.jackson.core.JsonTokenId.*;

/**
 * This is a concrete implementation of {@link JsonParser}, which is
 * based on a {@link java.io.InputStream} as the input source.
 */
final class UTF8StreamFredParser
    extends FredParser
{
    final static byte BYTE_LF = (byte) '\n';


    // This is the main input-code lookup table, fetched eagerly
    private final static int[] _icUTF8 = CharTypes.getInputCodeUtf8();

    // Latin1 encoding is not supported, but we do use 8-bit subset for
    // pre-processing task, to simplify first pass, keep it fast.
    protected final static int[] _icLatin1 = CharTypes.getInputCodeLatin1();

    // Bytes that end an unquoted name. Multi-byte characters are checked
    // when the name is decoded.
    private final static int[] _icNames = new int[256];
    static {
        for (int i = 0; i < 128; ++i) {
            _icNames[i] = FredChars.isNameChar(i) ? 0 : 1;
        }
    }

    /*
    /**********************************************************************
    /* Configuration
    /**********************************************************************
     */

    /**
     * Symbol table that contains property names encountered so far
     */
    protected final ByteQuadsCanonicalizer _symbols;

    /*
    /**********************************************************************
    /* Parsing state
    /**********************************************************************
     */

    /**
     * Temporary buffer used for name parsing.
     */
    protected int[] _quadBuffer = new int[16];


    /**
     * Temporary storage for partially parsed name bytes.
     */
    private int _quad1;

    /**
     * Temporary input pointer
     */
    private int _quadPtr;




    /*
    /**********************************************************************
    /* Input buffering (from former 'StreamBasedParserBase')
    /**********************************************************************
     */

    protected InputStream _inputStream;

    /*
    /**********************************************************************
    /* Current input data
    /**********************************************************************
     */

    /**
     * Current buffer from which data is read; generally data is read into
     * buffer from input source, but in some cases pre-loaded buffer
     * is handed to the parser.
     */
    protected byte[] _inputBuffer;

    /**
     * Flag that indicates whether the input buffer is recycable (and
     * needs to be returned to recycler once we are done) or not.
     *<p>
     * If it is not, it also means that parser CANNOT modify underlying
     * buffer.
     */
    protected boolean _bufferRecyclable;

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
     * @param in InputStream used for reading actual content, if any; {@code null} if none
     * @param sym Name canonicalizer to use
     * @param inputBuffer Input buffer to read initial content from (before Reader)
     * @param start Pointer in {@code inputBuffer} that has the first content character to decode
     * @param end Pointer past the last content character in {@code inputBuffer}
     * @param bytesPreProcessed Number of bytes that have been consumed already (by bootstrapping)
     * @param bufferRecyclable Whether {@code inputBuffer} passed is managed by Jackson core
     *    (and thereby needs recycling)
     */
    public UTF8StreamFredParser(ObjectReadContext readCtxt, IOContext ctxt,
            int stdFeatures,
            InputStream in,
            ByteQuadsCanonicalizer sym,
            byte[] inputBuffer, int start, int end, int bytesPreProcessed,
            boolean bufferRecyclable)
    {
        super(readCtxt, ctxt, stdFeatures);
        _inputStream = in;
        _symbols = sym;
        _inputBuffer = inputBuffer;
        _inputPtr = start;
        _inputEnd = end;
        _currInputRowStart = start - bytesPreProcessed;
        // If we have offset, need to omit that from byte offset, so:
        _currInputProcessed = -start + bytesPreProcessed;
        _bufferRecyclable = bufferRecyclable;
    }

    /*
    /**********************************************************************
    /* Overrides for life-cycle
    /**********************************************************************
     */

    @Override
    public int releaseBuffered(OutputStream out) throws JacksonException
    {
        int count = _inputEnd - _inputPtr;
        if (count < 1) {
            return 0;
        }
        // let's just advance ptr to end
        int origPtr = _inputPtr;
        _inputPtr += count;
        try {
            out.write(_inputBuffer, origPtr, count);
        } catch (IOException e) {
            throw _wrapIOFailure(e);
        }
        return count;
    }

    @Override
    public Object streamReadInputSource() {
        return _inputStream;
    }

    @Override
    public boolean willInternPropertyNames() {
        return _symbols.willInternStrings();
    }

    /*
    /**********************************************************************
    /* Overrides, low-level reading
    /**********************************************************************
     */

    protected final boolean _loadMore() throws JacksonException
    {
        if (_inputStream != null) {
            int space = _inputBuffer.length;
            if (space == 0) { // only occurs when we've been closed
                return false;
            }
            final int count;
            try {
                count = _inputStream.read(_inputBuffer, 0, space);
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
                return _reportBadInputStream(_inputBuffer.length);
            }
        }
        return false;
    }

    @Override
    protected void _closeInput()
    {
        // We are not to call close() on the underlying InputStream
        // unless we "own" it, or auto-closing feature is enabled.
        if (_inputStream != null) {
            if (_ioContext.isResourceManaged() || isEnabled(StreamReadFeature.AUTO_CLOSE_SOURCE)) {
                try {
                    _inputStream.close();
                } catch (IOException e) {
                    throw _wrapIOFailure(e);
                }
            }
            _inputStream = null;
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
        // Merge found symbols, if any:
        _symbols.release();
        if (_bufferRecyclable) {
            byte[] buf = _inputBuffer;
            if (buf != null) {
                // Let's not set it to null; this way should get slightly more meaningful
                // error messages in case someone closes parser indirectly, without realizing.
                if (buf != NO_BYTES) {
                    _inputBuffer = NO_BYTES;
                    _ioContext.releaseReadIOBuffer(buf);
                }
            }
        }
    }

    /*
    /**********************************************************************
    /* Public API, data access
    /**********************************************************************
     */

    @Override
    public String getString() throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                return _finishAndReturnString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        return _getText2(_currToken);
    }

    @Override
    public int getString(Writer writer) throws JacksonException
    {
        try {
            JsonToken t = _currToken;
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
    public String getValueAsString() throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                return _finishAndReturnString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        if (_currToken == JsonToken.PROPERTY_NAME) {
            return currentName();
        }
        return super.getValueAsString(null);
    }

    @Override
    public String getValueAsString(String defValue) throws JacksonException
    {
        if (_currToken == JsonToken.VALUE_STRING) {
            if (_tokenIncomplete) {
                _tokenIncomplete = false;
                return _finishAndReturnString(); // only strings can be incomplete
            }
            return _textBuffer.contentsAsString();
        }
        if (_currToken == JsonToken.PROPERTY_NAME) {
            return currentName();
        }
        return super.getValueAsString(defValue);
    }

    // since 2.6
    @Override
    public int getValueAsInt() throws JacksonException
    {
        JsonToken t = _currToken;
        if ((t == JsonToken.VALUE_NUMBER_INT) || (t == JsonToken.VALUE_NUMBER_FLOAT)) {
            // inlined 'getIntValue()'
            if ((_numTypesValid & NR_INT) == 0) {
                if (_numTypesValid == NR_UNKNOWN) {
                    return _parseIntValue();
                }
                if ((_numTypesValid & NR_INT) == 0) {
                    convertNumberToInt();
                }
            }
            return _numberInt;
        }
        return super.getValueAsInt(0);
    }

    // since 2.6
    @Override
    public int getValueAsInt(int defValue) throws JacksonException
    {
        JsonToken t = _currToken;
        if ((t == JsonToken.VALUE_NUMBER_INT) || (t == JsonToken.VALUE_NUMBER_FLOAT)) {
            // inlined 'getIntValue()'
            if ((_numTypesValid & NR_INT) == 0) {
                if (_numTypesValid == NR_UNKNOWN) {
                    return _parseIntValue();
                }
                if ((_numTypesValid & NR_INT) == 0) {
                    convertNumberToInt();
                }
            }
            return _numberInt;
        }
        return super.getValueAsInt(defValue);
    }

    protected final String _getText2(JsonToken t) throws JacksonException
    {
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
    public char[] getStringCharacters() throws JacksonException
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
    public int getStringLength() throws JacksonException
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
    public int getStringOffset() throws JacksonException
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
        if (_currToken != JsonToken.VALUE_STRING &&
                (_currToken != JsonToken.VALUE_EMBEDDED_OBJECT || _binaryValue == null)) {
            return _reportError("Current token ("+_currToken+") not VALUE_STRING or VALUE_EMBEDDED_OBJECT, cannot access as binary");
        }
        // To ensure that we won't see inconsistent data, better clear up state...
        if (_tokenIncomplete) {
            try {
                _binaryValue = _decodeBase64(b64variant);
            } catch (IllegalArgumentException iae) {
                throw _constructReadException("Failed to decode VALUE_STRING as base64 ("+b64variant+"): "+iae.getMessage());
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
        } catch (IOException e) {
            throw _wrapIOFailure(e);
        } finally {
            _ioContext.releaseBase64Buffer(buf);
        }
    }

    protected int _readBinary(Base64Variant b64variant, OutputStream out,
            byte[] buffer) throws IOException
    {
        int outputPtr = 0;
        final int outputEnd = buffer.length - 3;
        int outputCount = 0;

        while (true) {
            // first, we'll skip preceding white space, if any
            int ch;
            do {
                if (_inputPtr >= _inputEnd) {
                    _loadMoreGuaranteed();
                }
                ch = _inputBuffer[_inputPtr++] & 0xFF;
            } while (ch <= INT_SPACE);
            int bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) { // reached the end, fair and square?
                if (ch == INT_QUOTE) {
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
                out.write(buffer, 0, outputPtr);
                outputPtr = 0;
            }

            int decodedData = bits;

            // then second base64 char; can't get padding yet, nor ws

            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            ch = _inputBuffer[_inputPtr++] & 0xFF;
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                bits = _decodeBase64Escape(b64variant, ch, 1);
            }
            decodedData = (decodedData << 6) | bits;

            // third base64 char; can be padding, but not ws
            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            ch = _inputBuffer[_inputPtr++] & 0xFF;
            bits = b64variant.decodeBase64Char(ch);

            // First branch: can get padding (-> 1 byte)
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // as per [JACKSON-631], could also just be 'missing'  padding
                    if (ch == INT_QUOTE) {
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
                    ch = _inputBuffer[_inputPtr++] & 0xFF;
                    if (!b64variant.usesPaddingChar(ch)) {
                        if (_decodeBase64Escape(b64variant, ch, 3) != Base64Variant.BASE64_VALUE_PADDING) {
                            return _reportInvalidBase64Char(b64variant, ch, 3, "expected padding character '"+b64variant.getPaddingChar()+"'");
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
            ch = _inputBuffer[_inputPtr++] & 0xFF;
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // as per [JACKSON-631], could also just be 'missing'  padding
                    if (ch == INT_QUOTE) {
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
            out.write(buffer, 0, outputPtr);
        }
        return outputCount;
    }

    /*
    /**********************************************************************
    /* Public API, traversal, basic
    /**********************************************************************
     */

    @Override
    public JsonToken nextToken() throws JacksonException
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
    /* Public API, traversal, nextName() variants
    /**********************************************************************
     */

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

    @Override
    public boolean nextName(SerializableString str) throws JacksonException
    {
        // // // Note: most of code below is copied from nextToken()
        if (_currToken == JsonToken.PROPERTY_NAME) { // can't have name right after name
            _nextAfterName();
            return false;
        }
        int i = _nextItem();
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
            byte[] nameBytes = str.asQuotedUTF8();
            final int len = nameBytes.length;
            // 22-May-2014, tatu: Actually, let's require 4 more bytes for faster skipping
            //    of colon that follows name
            if ((_inputPtr + len + 4) < _inputEnd) { // maybe...
                // first check length match by
                final int end = _inputPtr+len;
                if (_inputBuffer[end] == INT_QUOTE) {
                    int offset = 0;
                    int ptr = _inputPtr;
                    while (true) {
                        if (ptr == end) { // yes, match!
                            _updateNameLocation();
                            _streamReadContext.setCurrentName(str.getValue());
                            _updateToken(JsonToken.PROPERTY_NAME);
                            i = _skipColonFast(ptr+1);
                            _updateLocation();
                            _nextToken = _valueToken(i);
                            return true;
                        }
                        if (nameBytes[offset] != _inputBuffer[ptr]) {
                            break;
                        }
                        ++offset;
                        ++ptr;
                    }
                }
            }
        }
        return _nextProperty(i).equals(str.getValue());
    }

    @Override
    public int nextNameMatch(PropertyNameMatcher matcher) throws JacksonException
    {
        return _nextNameMatch(matcher, false);
    }

    @Override
    public int nextNameMatchAndToken(PropertyNameMatcher matcher) throws JacksonException
    {
        return _nextNameMatch(matcher, true);
    }

    // On a non-negative match with `fused`, commits the value token directly
    // (the work _nextAfterName() would otherwise do on the following
    // nextToken() call); everything else is nextNameMatch() unchanged.
    private int _nextNameMatch(PropertyNameMatcher matcher, boolean fused) throws JacksonException
    {
        // // // Note: this is almost a verbatim copy of nextToken()
        if (_currToken == JsonToken.PROPERTY_NAME) {
            _nextAfterName();
            return PropertyNameMatcher.MATCH_ODD_TOKEN;
        }
        int i = _nextItem();
        if (i < 0) {
            return (_currToken == JsonToken.END_OBJECT)
                    ? PropertyNameMatcher.MATCH_END_OBJECT : PropertyNameMatcher.MATCH_ODD_TOKEN;
        }
        if (!_streamReadContext.inObject()) {
            _updateLocation();
            _startValue(_valueToken(i));
            return PropertyNameMatcher.MATCH_ODD_TOKEN;
        }

        _updateNameLocation();

        String name;
        int match = _matchName(matcher, i);
        if (match >= 0) { // gotcha! (expected case)
            _inputPtr = _quadPtr;
            name = matcher.nameLookup()[match];
        } else {
            // !!! TODO 12-Dec-2017, tatu: Should probably try to use symbol table
            //   for cases where quads were decoded ok, but no match?
            /*
            if (match == PropertyNameMatcher.MATCH_UNKNOWN_NAME) {
                throw new RuntimeException("No name match!");
            }
            */
            name = _parseKey(i);
            match = matcher.matchName(name);
        }

        _streamReadContext.setCurrentName(name);
        _updateToken(JsonToken.PROPERTY_NAME);
        // Otherwise, try again...

        i = _skipColon();
        _updateLocation();
        if (i == INT_QUOTE) { // optimize commonest case, String value
            _tokenIncomplete = true;
            if (fused && match >= 0) {
                _nameCopied = false;
                _updateToken(JsonToken.VALUE_STRING);
            } else {
                _nextToken = JsonToken.VALUE_STRING;
            }
            return match;
        }
        final JsonToken t = _valueToken(i);
        if (fused && match >= 0) {
            _nameCopied = false;
            _startValue(t);
        } else {
            _nextToken = t;
        }
        return match;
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
        if (i == INT_COLON) {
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
            _inputPtr = ptr-1;
            return _skipColon2(true);
        }
        _inputPtr = ptr-1;
        return _skipColon2(false);
    }

    protected final int _matchName(PropertyNameMatcher matcher, int i) throws JacksonException
    {
        if (i != INT_QUOTE) {
            return -1;
        }
        // First: can we optimize out bounds checks for first rounds of processing?
        int qptr = _inputPtr;
        if ((qptr + 13) > _inputEnd) { // Need up to 12 chars, plus one trailing (quote)
            return -1;
        }

        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        int q = input[qptr++] & 0xFF;

        if (codes[q] != 0) {
            if (q == INT_QUOTE) { // special case, ""
                return matcher.matchName("");
            }
            return -1;
        }

        i = input[qptr++] & 0xFF;
        if (codes[i] != 0) {
            if (i != INT_QUOTE) {
                return -1;
            }
// 12-Dec-2017, tatu: we would need something like this for "null masking", to handle
//   special case of trailing "null chars": but for now it does not seem necessary.
//  So cross that bridge if we ever get there
//            q = _padLastQuadNoCheck(q, (-1 << 8));
        } else {
            q = (q << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
//                q = _padLastQuadNoCheck(q, (-1 << 16));
            } else {
                q = (q << 8) | i;
                i = input[qptr++] & 0xFF;
                if (codes[i] != 0) {
                    if (i != INT_QUOTE) {
                        return -1;
                    }
//                    q = _padLastQuadNoCheck(q, (-1 << 24));
                } else {
                    q = (q << 8) | i;
                    i = input[qptr++] & 0xFF;
                    if (codes[i] == 0) {
                        _quad1 = q;
                        return _matchMediumName(matcher, qptr, i);
                    }
                    if (i != INT_QUOTE) {
                        return -1;
                    }
                }
            }
        }
        _quadPtr = qptr;
//System.err.printf("_matchName(0x%08x): %d\n", q, matcher.matchByQuad(q));
        return matcher.matchByQuad(q);
    }

    protected final int _matchMediumName(PropertyNameMatcher matcher, int qptr, int q2) throws JacksonException
    {
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        // Ok, got 5 name bytes so far, with `q2` last one we got
        int i = input[qptr++] & 0xFF;
        if (codes[i] != 0) {
            if (i != INT_QUOTE) {
                return -1;
            }
//            q2 = _padLastQuadNoCheck(q2, (-1 << 8));
        } else {
            q2 = (q2 << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
//                q2 = _padLastQuadNoCheck(q2, (-1 << 16));
            } else {
                q2 = (q2 << 8) | i;
                i = input[qptr++] & 0xFF;
                if (codes[i] != 0) {
                    if (i != INT_QUOTE) {
                        return -1;
                    }
//                    q2 = _padLastQuadNoCheck(q2, (-1 << 24));
                } else {
                    q2 = (q2 << 8) | i;
                    i = input[qptr++] & 0xFF;
                    if (codes[i] == 0) {
                        return _matchMediumName2(matcher, qptr, i, q2);
                    }
                    if (i != INT_QUOTE) {
                        return -1;
                    }
                }
            }
        }
        _quadPtr = qptr;
//System.err.printf("_matchMediumName(0x%08x,0x%08x): %d\n", _quad1, q2, matcher.matchByQuad(_quad1, q2));
        return matcher.matchByQuad(_quad1, q2);
    }

    protected final int _matchMediumName2(PropertyNameMatcher matcher, int qptr,
            int q3, final int q2) throws JacksonException
    {
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        // Got 9 name bytes so far, q3 being the last
        int i = input[qptr++] & 0xFF;
        if (codes[i] != 0) {
            if (i != INT_QUOTE) {
                return -1;
            }
//            q3 = _padLastQuadNoCheck(q3, (-1 << 8));
        } else {
            q3 = (q3 << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
//                q3 = _padLastQuadNoCheck(q3, (-1 << 16));
            } else {
                q3 = (q3 << 8) | i;
                i = input[qptr++] & 0xFF;
                if (codes[i] != 0) {
                    if (i != INT_QUOTE) {
                        return -1;
                    }
//                    q3 = _padLastQuadNoCheck(q3, (-1 << 24));
                } else {
                    q3 = (q3 << 8) | i;
                    i = input[qptr++] & 0xFF;
                    if (codes[i] == 0) {
                        _quadBuffer[0] = _quad1;
                        _quadBuffer[1] = q2;
                        _quadBuffer[2] = q3;
                        return _matchLongName(matcher, qptr, i);
                    }
                    if (i != INT_QUOTE) {
                        return -1;
                    }
                }
            }
        }
        _quadPtr = qptr;
        return matcher.matchByQuad(_quad1, q2, q3);
    }

    protected final int _matchLongName(PropertyNameMatcher matcher, int qptr,
            int q) throws JacksonException
    {
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;
        int qlen = 3;

        while ((qptr + 4) <= _inputEnd) {
            // [core#1516]: Need to check buffer space BEFORE any writes in this iteration
            if (qlen >= _quadBuffer.length) {
                _quadBuffer = _growNameDecodeBuffer(_quadBuffer, qlen);
            }
            int i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
                // [core#1491]: Need to include partial quad in matching
                _quadBuffer[qlen++] = q;
                _quadPtr = qptr;
                return matcher.matchByQuad(_quadBuffer, qlen);
            }
            q = (q << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
                // [core#1491]: Need to include partial quad in matching
                _quadBuffer[qlen++] = q;
                _quadPtr = qptr;
                return matcher.matchByQuad(_quadBuffer, qlen);
            }
            q = (q << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
                // [core#1491]: Need to include partial quad in matching
                _quadBuffer[qlen++] = q;
                _quadPtr = qptr;
                return matcher.matchByQuad(_quadBuffer, qlen);
            }
            q = (q << 8) | i;
            i = input[qptr++] & 0xFF;
            if (codes[i] != 0) {
                if (i != INT_QUOTE) {
                    return -1;
                }
                // [core#1491]: Need to include partial quad in matching
                _quadBuffer[qlen++] = q;
                _quadPtr = qptr;
                return matcher.matchByQuad(_quadBuffer, qlen);
            }
            // Nope, no end in sight.
            _quadBuffer[qlen++] = q;
            q = i;
        }
        // Let's offline if we hit buffer boundary (otherwise would need to [try to]
        // align input, which is bit complicated and may not always be possible)
        return -1;
    }

    // 12-Dec-2017, tatu: Might need this to cover case of trailing "null chars"
    //    (Unicode character point 0); but since we have fallback lookup, does not
    //    actually look like this is necessary for our fast patch.
    /*
    private final static int _padLastQuadNoCheck(int q, int mask) {
        return q;
    }
    */

    /*
    /**********************************************************************
    /* Public API, traversal, nextXxxValue() variants
    /**********************************************************************
     */

    /*
    /**********************************************************************
    /* Internal methods, number parsing
    /**********************************************************************
     */

    protected JsonToken _parseUnsignedNumber(int c) throws JacksonException
    {
        final char[] outBuf = _textBuffer.emptyAndGetCurrentSegment();
        outBuf[0] = (char) c;
        return _parseInteger(outBuf, 1, false, c == INT_0);
    }

    /**
     * Reads the digits after the first one.
     *
     * @param zero Whether the first digit is zero, so there can be no others
     */
    private final JsonToken _parseInteger(char[] outBuf, int outPtr, boolean negative, boolean zero)
        throws JacksonException
    {
        int intLen = 1;
        int c;
        // First: handle the part contained in both the input and output buffers
        final int end = Math.min(_inputEnd, _inputPtr + outBuf.length - outPtr);
        while (true) {
            if (_inputPtr >= end) { // split across boundary, offline
                return _parseNumber2(outBuf, outPtr, negative, intLen, zero);
            }
            c = _inputBuffer[_inputPtr++] & 0xFF;
            if (c < INT_0 || c > INT_9) {
                break;
            }
            ++intLen;
            outBuf[outPtr++] = (char) c;
        }
        return _finishInteger(outBuf, outPtr, c, negative, intLen, zero);
    }

    /** The character {@code c} after the digits has been read. */
    private final JsonToken _finishInteger(char[] outBuf, int outPtr, int c,
            boolean negative, int intLen, boolean zero) throws JacksonException
    {
        final boolean leadingZero = zero && intLen > 1;
        if ((c == INT_PERIOD || (c | 0x20) == INT_e) && !leadingZero) { // ~ '.eE'
            return _parseFloat(outBuf, outPtr, c, negative, intLen);
        }
        --_inputPtr; // to push back trailing char (comma etc)
        _textBuffer.setCurrentLength(outPtr);
        if (leadingZero || !FredChars.endsNumber(c)) {
            return _oddNumber();
        }
        return resetInt(negative, intLen);
    }

    private final JsonToken _parseNegativeNumber() throws JacksonException
    {
        final char[] outBuf = _textBuffer.emptyAndGetCurrentSegment();
        outBuf[0] = '-';
        final int c = _peek();
        if (c < INT_0 || c > INT_9) { // -inf, or an error
            _textBuffer.setCurrentLength(1);
            return _oddNumber();
        }
        ++_inputPtr;
        outBuf[1] = (char) c;
        return _parseInteger(outBuf, 2, true, c == INT_0);
    }

    /**
     * Method called to handle parsing when input is split across buffer boundary
     * (or output is longer than segment used to store it)
     */
    private final JsonToken _parseNumber2(char[] outBuf, int outPtr, boolean negative,
            int intPartLength, boolean zero) throws JacksonException
    {
        while (true) {
            if (_inputPtr >= _inputEnd && !_loadMore()) {
                _textBuffer.setCurrentLength(outPtr);
                return (zero && intPartLength > 1) ? _oddNumber() : resetInt(negative, intPartLength);
            }
            final int c = _inputBuffer[_inputPtr++] & 0xFF;
            if (c > INT_9 || c < INT_0) {
                return _finishInteger(outBuf, outPtr, c, negative, intPartLength, zero);
            }
            ++intPartLength;
            if (outPtr >= outBuf.length) {
                _streamReadConstraints.validateIntegerLength(intPartLength);
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = (char) c;
        }
    }

    private final JsonToken _parseFloat(char[] outBuf, int outPtr, int c,
            boolean negative, int integerPartLength) throws JacksonException
    {
        int fractLen = 0;
        boolean eof = false;

        // And then see if we get other parts
        if (c == INT_PERIOD) { // yes, fraction
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = (char) c;

            fract_loop:
            while (true) {
                if (_inputPtr >= _inputEnd && !_loadMore()) {
                    eof = true;
                    break fract_loop;
                }
                // Keeps `_inputPtr` (see _parseUnsignedNumber()): a local pointer made
                // typical 1-2 digit fractions slower
                c = _inputBuffer[_inputPtr++] & 0xFF;
                if (c < INT_0 || c > INT_9) {
                    break fract_loop;
                }
                ++fractLen;
                if (outPtr >= outBuf.length) {
                    // 07-Sep-2026, tatu: [core#1686] Check length before growing buffer
                    _streamReadConstraints.validateFPLength(integerPartLength + fractLen);
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = (char) c;
            }
            if (fractLen == 0) {
                return _oddFloat(outPtr, eof);
            }
        }

        int expLen = 0;
        if ((c | 0x20) == INT_e) { // ~ 'eE' exponent?
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            outBuf[outPtr++] = (char) c;
            // Not optional, can require that we get one more char
            if (_inputPtr >= _inputEnd) {
                _loadMoreGuaranteed();
            }
            c = _inputBuffer[_inputPtr++] & 0xFF;
            // Sign indicator?
            if (c == '-' || c == '+') {
                if (outPtr >= outBuf.length) {
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = (char) c;
                // Likewise, non optional:
                if (_inputPtr >= _inputEnd) {
                    _loadMoreGuaranteed();
                }
                c = _inputBuffer[_inputPtr++] & 0xFF;
            }

            exp_loop:
            while (c >= INT_0 && c <= INT_9) {
                ++expLen;
                if (outPtr >= outBuf.length) {
                    _streamReadConstraints.validateFPLength(integerPartLength + fractLen + expLen);
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                outBuf[outPtr++] = (char) c;
                if (_inputPtr >= _inputEnd && !_loadMore()) {
                    eof = true;
                    break exp_loop;
                }
                c = _inputBuffer[_inputPtr++] & 0xFF;
            }
            // must be followed by sequence of ints, one minimum
            if (expLen == 0) {
                return _oddFloat(outPtr, false);
            }
        }

        if (!eof) {
            if (!FredChars.endsNumber(c)) {
                return _oddFloat(outPtr, false);
            }
            --_inputPtr; // to push back trailing char (comma etc)
        }
        _textBuffer.setCurrentLength(outPtr);

        // And there we have it!
        return resetFloat(negative, integerPartLength, fractLen, expLen);
    }

    /** A number with separators, or an error; unless at the end of the input, the last character read is not in the buffer. */
    private final JsonToken _oddFloat(int outPtr, boolean eof) throws JacksonException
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

    @Override
    final String _parseKey(int i) throws JacksonException
    {
        if (i != INT_QUOTE) {
            return _handleOddName(i);
        }
        // First: can we optimize out bounds checks?
        if ((_inputPtr + 13) > _inputEnd) { // Need up to 12 chars, plus one trailing (quote)
            return slowParseName();
        }

        // If so, can also unroll loops nicely
        /* 25-Nov-2008, tatu: This may seem weird, but here we do
         *   NOT want to worry about UTF-8 decoding. Rather, we'll
         *   assume that part is ok (if not it will get caught
         *   later on), and just handle quotes and backslashes here.
         */
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        int q = input[_inputPtr++] & 0xFF;

        if (codes[q] == 0) {
            i = input[_inputPtr++] & 0xFF;
            if (codes[i] == 0) {
                q = (q << 8) | i;
                i = input[_inputPtr++] & 0xFF;
                if (codes[i] == 0) {
                    q = (q << 8) | i;
                    i = input[_inputPtr++] & 0xFF;
                    if (codes[i] == 0) {
                        q = (q << 8) | i;
                        i = input[_inputPtr++] & 0xFF;
                        if (codes[i] == 0) {
                            _quad1 = q;
                            return parseMediumName(i);
                        }
                        if (i == INT_QUOTE) { // 4 byte/char case or broken
                            return findName(q, 4);
                        }
                        return parseName(q, i, 4);
                    }
                    if (i == INT_QUOTE) { // 3 byte/char case or broken
                        return findName(q, 3);
                    }
                    return parseName(q, i, 3);
                }
                if (i == INT_QUOTE) { // 2 byte/char case or broken
                    return findName(q, 2);
                }
                return parseName(q, i, 2);
            }
            if (i == INT_QUOTE) { // one byte/char case or broken
                return findName(q, 1);
            }
            return parseName(q, i, 1);
        }
        if (q == INT_QUOTE) { // special case, ""
            return "";
        }
        return parseName(0, q, 0); // quoting or invalid char
    }

    protected final String parseMediumName(int q2) throws JacksonException
    {
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        // Ok, got 5 name bytes so far
        int i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 5 bytes
                return findName(_quad1, q2, 1);
            }
            return parseName(_quad1, q2, i, 1); // quoting or invalid char
        }
        q2 = (q2 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 6 bytes
                return findName(_quad1, q2, 2);
            }
            return parseName(_quad1, q2, i, 2);
        }
        q2 = (q2 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 7 bytes
                return findName(_quad1, q2, 3);
            }
            return parseName(_quad1, q2, i, 3);
        }
        q2 = (q2 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 8 bytes
                return findName(_quad1, q2, 4);
            }
            return parseName(_quad1, q2, i, 4);
        }
        return parseMediumName2(i, q2);
    }

    protected final String parseMediumName2(int q3, final int q2) throws JacksonException
    {
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;

        // Got 9 name bytes so far
        int i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 9 bytes
                return findName(_quad1, q2, q3, 1);
            }
            return parseName(_quad1, q2, q3, i, 1);
        }
        q3 = (q3 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 10 bytes
                return findName(_quad1, q2, q3, 2);
            }
            return parseName(_quad1, q2, q3, i, 2);
        }
        q3 = (q3 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 11 bytes
                return findName(_quad1, q2, q3, 3);
            }
            return parseName(_quad1, q2, q3, i, 3);
        }
        q3 = (q3 << 8) | i;
        i = input[_inputPtr++] & 0xFF;
        if (codes[i] != 0) {
            if (i == INT_QUOTE) { // 12 bytes
                return findName(_quad1, q2, q3, 4);
            }
            return parseName(_quad1, q2, q3, i, 4);
        }
        return parseLongName(i, q2, q3);
    }

    protected final String parseLongName(int q, final int q2, int q3) throws JacksonException
    {
        int[] quads = _quadBuffer;
        quads[0] = _quad1;
        quads[1] = q2;
        quads[2] = q3;

        // As explained above, will ignore UTF-8 encoding at this point
        final byte[] input = _inputBuffer;
        final int[] codes = _icLatin1;
        // Local pointer and quad buffer: C2 would otherwise store `_inputPtr` on
        // every byte and reload `_quadBuffer` on every quad.
        final int end = _inputEnd - 4;
        int ptr = _inputPtr;
        int qlen = 3;

        while (ptr <= end) {
            int i = input[ptr++] & 0xFF;
            if (codes[i] != 0) {
                _inputPtr = ptr;
                if (i == INT_QUOTE) {
                    return findName(quads, qlen, q, 1);
                }
                return parseEscapedName(quads, qlen, q, i, 1);
            }

            q = (q << 8) | i;
            i = input[ptr++] & 0xFF;
            if (codes[i] != 0) {
                _inputPtr = ptr;
                if (i == INT_QUOTE) {
                    return findName(quads, qlen, q, 2);
                }
                return parseEscapedName(quads, qlen, q, i, 2);
            }

            q = (q << 8) | i;
            i = input[ptr++] & 0xFF;
            if (codes[i] != 0) {
                _inputPtr = ptr;
                if (i == INT_QUOTE) {
                    return findName(quads, qlen, q, 3);
                }
                return parseEscapedName(quads, qlen, q, i, 3);
            }

            q = (q << 8) | i;
            i = input[ptr++] & 0xFF;
            if (codes[i] != 0) {
                _inputPtr = ptr;
                if (i == INT_QUOTE) {
                    return findName(quads, qlen, q, 4);
                }
                return parseEscapedName(quads, qlen, q, i, 4);
            }

            // Nope, no end in sight. Need to grow quad array etc
            if (qlen >= quads.length) {
                _inputPtr = ptr; // grow may throw; keep location accurate
                _quadBuffer = quads = _growNameDecodeBuffer(quads, qlen);
            }
            quads[qlen++] = q;
            q = i;
        }
        _inputPtr = ptr;

        /* Let's offline if we hit buffer boundary (otherwise would
         * need to [try to] align input, which is bit complicated
         * and may not always be possible)
         */
        return parseEscapedName(quads, qlen, 0, q, 0);
    }

    // Method called when not even first 8 bytes are guaranteed
    // to come consecutively. Happens rarely, so this is offlined;
    // plus we'll also do full checks for escaping etc.
    protected String slowParseName() throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            if (!_loadMore()) {
                return _reportInvalidEOF(": was expecting closing '\"' for name", JsonToken.PROPERTY_NAME);
            }
        }
        int i = _inputBuffer[_inputPtr++] & 0xFF;
        if (i == INT_QUOTE) { // special case, ""
            return "";
        }
        return parseEscapedName(_quadBuffer, 0, 0, i, 0);
    }

    private final String parseName(int q1, int ch, int lastQuadBytes) throws JacksonException {
        return parseEscapedName(_quadBuffer, 0, q1, ch, lastQuadBytes);
    }

    private final String parseName(int q1, int q2, int ch, int lastQuadBytes) throws JacksonException {
        _quadBuffer[0] = q1;
        return parseEscapedName(_quadBuffer, 1, q2, ch, lastQuadBytes);
    }

    private final String parseName(int q1, int q2, int q3, int ch, int lastQuadBytes) throws JacksonException {
        _quadBuffer[0] = q1;
        _quadBuffer[1] = q2;
        return parseEscapedName(_quadBuffer, 2, q3, ch, lastQuadBytes);
    }

    // Slower parsing method which is generally branched to when an escape
    // sequence is detected (or alternatively for long names, one crossing
    // input buffer boundary). Needs to be able to handle more exceptional
    // cases, gets slower, and hence is offlined to a separate method.
    protected final String parseEscapedName(int[] quads, int qlen, int currQuad, int ch,
            int currQuadBytes) throws JacksonException
    {
        // This may seem weird, but here we do not want to worry about
        // UTF-8 decoding yet. Rather, we'll assume that part is ok (if not it will get
        // caught later on), and just handle quotes and backslashes here.
        final int[] codes = _icLatin1;

        while (true) {
            if (codes[ch] != 0) {
                if (ch == INT_QUOTE) { // we are done
                    break;
                }
                // Unquoted white space?
                if (ch != INT_BACKSLASH) {
                    // As per [JACKSON-208], call can now return:
                    _throwUnquotedSpace(ch, "name");
                } else {
                    // Nope, escape sequence
                    ch = _decodeEscaped();
                }
                // [jackson-core#1541]: Handle JSON-escaped surrogate pairs in field names
                if (ch >= 0xD800 && ch <= 0xDBFF) { // high surrogate
                    // Must be followed by \\uXXXX low surrogate
                    if (_inputPtr >= _inputEnd) {
                        if (!_loadMore()) {
                            return _reportInvalidEOF(" in property name", JsonToken.PROPERTY_NAME);
                        }
                    }
                    if (_inputBuffer[_inputPtr] != INT_BACKSLASH) {
                        _reportError("Broken surrogate pair in property name: expected '\\' to start low surrogate, got 0x"
                                + Integer.toHexString(_inputBuffer[_inputPtr] & 0xFF));
                    }
                    ++_inputPtr;
                    int lo = _decodeEscaped();
                    ch = _decodeSurrogate(ch, lo);
                } else if (ch >= 0xDC00 && ch <= 0xDFFF) { // lone low surrogate
                    _reportUnexpectedLowSurrogate(ch);
                }
                // Oh crap. May need to UTF-8 (re-)encode it, if it's beyond
                // 7-bit ASCII. Gets pretty messy. If this happens often, may
                // want to use different name canonicalization to avoid these hits.
                if (ch > 127) {
                    // 09-Oct-2026, tatu: [core#1744] UTF-8 encode all but the last byte here
                    //   (last byte gets output below)
                    int b, shift;
                    if (ch < 0x800) { // 2 bytes
                        b = 0xc0 | (ch >> 6);
                        shift = 0;
                    } else if (ch < 0x10000) { // 3 bytes
                        b = 0xe0 | (ch >> 12);
                        shift = 6;
                    } else { // 4 bytes (supplementary character)
                        b = 0xf0 | (ch >> 18);
                        shift = 12;
                    }
                    while (true) {
                        if (currQuadBytes >= 4) {
                            if (qlen >= quads.length) {
                                _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
                            }
                            quads[qlen++] = currQuad;
                            currQuad = 0;
                            currQuadBytes = 0;
                        }
                        currQuad = (currQuad << 8) | b;
                        ++currQuadBytes;
                        if (shift == 0) {
                            break;
                        }
                        b = 0x80 | ((ch >> shift) & 0x3f);
                        shift -= 6;
                    }
                    ch = 0x80 | (ch & 0x3f);
                }
            }
            // Ok, we have one more byte to add at any rate:
            if (currQuadBytes < 4) {
                ++currQuadBytes;
                currQuad = (currQuad << 8) | ch;
            } else {
                if (qlen >= quads.length) {
                    _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
                }
                quads[qlen++] = currQuad;
                currQuad = ch;
                currQuadBytes = 1;
            }
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) {
                    return _reportInvalidEOF(" in property name", JsonToken.PROPERTY_NAME);
                }
            }
            ch = _inputBuffer[_inputPtr++] & 0xFF;
        }

        if (currQuadBytes > 0) {
            if (qlen >= quads.length) {
                _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
            }
            quads[qlen++] = _padLastQuad(currQuad, currQuadBytes);
        }
        String name = _symbols.findName(quads, qlen);
        if (name == null) {
            name = _decodeAndAddUTF8Name(_symbols, quads, qlen, currQuadBytes);
        }
        return name;
    }

    /** Reads a key that is not a JSON string. */
    private String _handleOddName(int ch) throws JacksonException
    {
        if (ch == '`') {
            return _rawString();
        }
        if (!FredChars.isNameStart(_ascii(ch))) {
            return _reportUnexpected(ch, "expected a property name");
        }
        return _parseBareName(ch);
    }

    @Override
    String _parseBareName(int ch) throws JacksonException
    {
        final int[] codes = _icNames;
        int[] quads = _quadBuffer;
        int qlen = 0;
        int currQuad = 0;
        int currQuadBytes = 0;

        while (true) {
            // Ok, we have one more byte to add at any rate:
            if (currQuadBytes < 4) {
                ++currQuadBytes;
                currQuad = (currQuad << 8) | ch;
            } else {
                if (qlen >= quads.length) {
                    _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
                }
                quads[qlen++] = currQuad;
                currQuad = ch;
                currQuadBytes = 1;
            }
            if (_inputPtr >= _inputEnd) {
                if (!_loadMore()) {
                    break; // the name of a nullary tag may end the document
                }
            }
            ch = _inputBuffer[_inputPtr] & 0xFF;
            if (codes[ch] != 0) {
                break;
            }
            ++_inputPtr;
        }

        if (currQuadBytes > 0) {
            if (qlen >= quads.length) {
                _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
            }
            // 09-Oct-2026, tatu: [core#1748] must pad, as with quoted names, to avoid
            //   [core#148] collisions
            quads[qlen++] = _padLastQuad(currQuad, currQuadBytes);
        }
        return _findOrAddUnquotedUTF8Name(_symbols, quads, qlen, currQuadBytes);
    }

    /*
    /**********************************************************************
    /* Internal methods, symbol (name) handling
    /**********************************************************************
     */

    private final String findName(int q1, int lastQuadBytes) throws StreamReadException
    {
        q1 = _padLastQuad(q1, lastQuadBytes);
        // Usually we'll find it from the canonical symbol table already
        String name = _symbols.findName(q1);
        if (name != null) {
            return name;
        }
        // If not, more work. We'll need add stuff to buffer
        _quadBuffer[0] = q1;
        return _decodeAndAddUTF8Name(_symbols, _quadBuffer, 1, lastQuadBytes);
    }

    private final String findName(int q1, int q2, int lastQuadBytes) throws StreamReadException
    {
        q2 = _padLastQuad(q2, lastQuadBytes);
        // Usually we'll find it from the canonical symbol table already
        String name = _symbols.findName(q1, q2);
        if (name != null) {
            return name;
        }
        // If not, more work. We'll need add stuff to buffer
        _quadBuffer[0] = q1;
        _quadBuffer[1] = q2;
        return _decodeAndAddUTF8Name(_symbols, _quadBuffer, 2, lastQuadBytes);
    }

    private final String findName(int q1, int q2, int q3, int lastQuadBytes) throws StreamReadException
    {
        q3 = _padLastQuad(q3, lastQuadBytes);
        String name = _symbols.findName(q1, q2, q3);
        if (name != null) {
            return name;
        }
        int[] quads = _quadBuffer;
        quads[0] = q1;
        quads[1] = q2;
        quads[2] = q3; // already padded
        return _decodeAndAddUTF8Name(_symbols, quads, 3, lastQuadBytes);
    }

    private final String findName(int[] quads, int qlen, int lastQuad, int lastQuadBytes)
        throws StreamReadException
    {
        if (qlen >= quads.length) {
            _quadBuffer = quads = _growNameDecodeBuffer(quads, quads.length);
        }
        quads[qlen++] = _padLastQuad(lastQuad, lastQuadBytes);
        String name = _symbols.findName(quads, qlen);
        if (name == null) {
            return _decodeAndAddUTF8Name(_symbols, quads, qlen, lastQuadBytes);
        }
        return name;
    }

    /*
    /**********************************************************************
    /* Internal methods, String value parsing
    /**********************************************************************
     */

    protected void _loadMoreGuaranteed() throws JacksonException {
        if (!_loadMore()) { _reportInvalidEOF(); }
    }

    protected void _finishString() throws JacksonException
    {
        // First, single tight loop for ASCII content, not split across input buffer boundary:
        int ptr = _inputPtr;
        if (ptr >= _inputEnd) {
            _loadMoreGuaranteed();
            ptr = _inputPtr;
        }
        int outPtr = 0;
        char[] outBuf = _textBuffer.emptyAndGetCurrentSegment();
        final int[] codes = _icUTF8;

        final int max = Math.min(_inputEnd, (ptr + outBuf.length));
        final byte[] inputBuffer = _inputBuffer;
        while (ptr < max) {
            int c = inputBuffer[ptr] & 0xFF;
            if (codes[c] != 0) {
                if (c == INT_QUOTE) {
                    _inputPtr = ptr+1;
                    _textBuffer.setCurrentLength(outPtr);
                    return;
                }
                break;
            }
            ++ptr;
            outBuf[outPtr++] = (char) c;
        }
        _inputPtr = ptr;
        _finishString2(outBuf, outPtr);
    }

    protected String _finishAndReturnString() throws JacksonException
    {
        // First, single tight loop for ASCII content, not split across input buffer boundary:
        int ptr = _inputPtr;
        if (ptr >= _inputEnd) {
            _loadMoreGuaranteed();
            ptr = _inputPtr;
        }
        int outPtr = 0;
        char[] outBuf = _textBuffer.emptyAndGetCurrentSegment();
        final int[] codes = _icUTF8;

        final int max = Math.min(_inputEnd, (ptr + outBuf.length));
        final byte[] inputBuffer = _inputBuffer;
        while (ptr < max) {
            int c = inputBuffer[ptr] & 0xFF;
            if (codes[c] != 0) {
                if (c == INT_QUOTE) {
                    _inputPtr = ptr+1;
                    return _textBuffer.setCurrentAndReturn(outPtr);
                }
                break;
            }
            ++ptr;
            outBuf[outPtr++] = (char) c;
        }
        _inputPtr = ptr;
        _finishString2(outBuf, outPtr);
        return _textBuffer.contentsAsString();
    }

    private final void _finishString2(char[] outBuf, int outPtr)
        throws JacksonException
    {
        int c;

        // Here we do want to do full decoding, hence:
        final int[] codes = _icUTF8;
        final byte[] inputBuffer = _inputBuffer;

        main_loop:
        while (true) {
            // Then the tight ASCII non-funny-char loop:
            ascii_loop:
            while (true) {
                int ptr = _inputPtr;
                if (ptr >= _inputEnd) {
                    _loadMoreGuaranteed();
                    ptr = _inputPtr;
                }
                if (outPtr >= outBuf.length) {
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                final int max = Math.min(
                    _inputEnd,
                    InternalJacksonUtil.addOverflowSafe(ptr, outBuf.length - outPtr));
                while (ptr < max) {
                    c = inputBuffer[ptr++] & 0xFF;
                    if (codes[c] != 0) {
                        _inputPtr = ptr;
                        break ascii_loop;
                    }
                    outBuf[outPtr++] = (char) c;
                }
                _inputPtr = ptr;
            }
            // Ok: end marker, escape or multi-byte?
            if (c == INT_QUOTE) {
                break main_loop;
            }

            switch (codes[c]) {
            case 1: // backslash
                c = _decodeEscaped();
                break;
            case 2: // 2-byte UTF
                c = _decodeUtf8_2(c);
                break;
            case 3: // 3-byte UTF
                if ((_inputEnd - _inputPtr) >= 2) {
                    c = _decodeUtf8_3fast(c);
                } else {
                    c = _decodeUtf8_3(c);
                }
                break;
            case 4: // 4-byte UTF
                c = _decodeUtf8_4(c);
                // Let's add first part right away:
                outBuf[outPtr++] = (char) (0xD800 | (c >> 10));
                if (outPtr >= outBuf.length) {
                    outBuf = _textBuffer.finishCurrentSegment();
                    outPtr = 0;
                }
                c = 0xDC00 | (c & 0x3FF);
                // And let the other char output down below
                break;
            default:
                _handleInvalidStringChar(c);
            }
            // Need more room?
            if (outPtr >= outBuf.length) {
                outBuf = _textBuffer.finishCurrentSegment();
                outPtr = 0;
            }
            // Ok, let's add char to output:
            outBuf[outPtr++] = (char) c;
        }
        _textBuffer.setCurrentLength(outPtr);
    }

    /**
     * Method called to skim through rest of unparsed String value,
     * if it is not needed. This can be done bit faster if contents
     * need not be stored for future access.
     *
     * @throws JacksonIOException for low-level read issues
     * @throws StreamReadException for decoding problems (invalid String value)
     */
    protected void _skipString() throws JacksonException
    {
        _tokenIncomplete = false;

        // Need to be fully UTF-8 aware here:
        final int[] codes = _icUTF8;
        final byte[] inputBuffer = _inputBuffer;

        main_loop:
        while (true) {
            int c;

            ascii_loop:
            while (true) {
                int ptr = _inputPtr;
                int max = _inputEnd;
                if (ptr >= max) {
                    _loadMoreGuaranteed();
                    ptr = _inputPtr;
                    max = _inputEnd;
                }
                while (ptr < max) {
                    c = inputBuffer[ptr++] & 0xFF;
                    if (codes[c] != 0) {
                        _inputPtr = ptr;
                        break ascii_loop;
                    }
                }
                _inputPtr = ptr;
            }
            // Ok: end marker, escape or multi-byte?
            if (c == INT_QUOTE) {
                break main_loop;
            }

            switch (codes[c]) {
            case 1: // backslash
                _decodeEscaped();
                break;
            case 2: // 2-byte UTF
                _skipUtf8_2();
                break;
            case 3: // 3-byte UTF
                _skipUtf8_3(c);
                break;
            case 4: // 4-byte UTF
                _skipUtf8_4(c);
                break;
            default:
                _handleInvalidStringChar(c);
            }
        }
    }

    // @since 3.1
    private long _streamString(Writer writer) throws IOException, JacksonException
    {
        _tokenIncomplete = false;

        long totalLen = 0;
        final int[] codes = _icUTF8;
        final byte[] inputBuffer = _inputBuffer;
        final long maxStringLen = _streamReadConstraints.getMaxStringLength();

        // Intermediate buffer for bulk writes to improve performance (reused across calls)
        char[] outBuf = _bufferForStringStreaming();
        int outPtr = 0;

        main_loop:
        while (true) {
            int c;

            ascii_loop:
            while (true) {
                int ptr = _inputPtr;
                int max = _inputEnd;
                if (ptr >= max) {
                    // Flush intermediate buffer before loading more
                    if (outPtr > 0) {
                        writer.write(outBuf, 0, outPtr);
                        totalLen += outPtr;
                        outPtr = 0;
                    }
                    // Check constraints at input buffer boundary
                    if (totalLen > maxStringLen) {
                        _streamReadConstraints.validateStringLengthLong(totalLen);
                    }
                    _loadMoreGuaranteed();
                    ptr = _inputPtr;
                    max = _inputEnd;
                }
                while (ptr < max) {
                    // 30-Aug-2026, pjfanning: Flush before decoding, not before
                    //   appending: guarantees room is left when we exit the loop
                    //   for an escape or multi-byte char, which append unchecked
                    if (outPtr >= outBuf.length) {
                        writer.write(outBuf, 0, outPtr);
                        totalLen += outPtr;
                        // Check constraints only at flush boundaries
                        if (totalLen > maxStringLen) {
                            _streamReadConstraints.validateStringLengthLong(totalLen);
                        }
                        outPtr = 0;
                    }
                    c = inputBuffer[ptr++] & 0xFF;
                    if (codes[c] != 0) {
                        _inputPtr = ptr;
                        break ascii_loop;
                    }
                    // Accumulate character in intermediate buffer
                    outBuf[outPtr++] = (char) c;
                }
                _inputPtr = ptr;
            }

            if (c == INT_QUOTE) {
                break main_loop;
            }

            switch (codes[c]) {
            case 1:
                outBuf[outPtr++] = _decodeEscaped();
                break;
            case 2:
                outBuf[outPtr++] = (char) _decodeUtf8_2(c);
                break;
            case 3:
                outBuf[outPtr++] = (char) _decodeUtf8_3(c);
                break;
            case 4: {
                int ch = _decodeUtf8_4(c);
                outBuf[outPtr++] = (char) (0xD800 | (ch >> 10));
                // Flush intermediate buffer when full before writing multi-byte chars
                if (outPtr >= outBuf.length) {
                    writer.write(outBuf, 0, outPtr);
                    totalLen += outPtr;
                    if (totalLen > maxStringLen) {
                        _streamReadConstraints.validateStringLengthLong(totalLen);
                    }
                    outPtr = 0;
                }
                outBuf[outPtr++] = (char) (0xDC00 | (ch & 0x3FF));
                break;
            }
            default:
                _handleInvalidStringChar(c);
                // 09-Oct-2026, tatu: [core#1750] allowed control char must be retained
                outBuf[outPtr++] = (char) c;
            }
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

    @Override
    <T> T _reportUnexpected(int c, String expected) throws JacksonException
    {
        return _reportUnexpectedChar((c > 0x7F) ? _decodeCharForError(c) : c, expected);
    }

    @Override
    int _ascii(int c) {
        return (c > 0x7F) ? 0x100 : c;
    }

    @Override
    int _peek() throws JacksonException
    {
        return (_inputPtr < _inputEnd || _loadMore()) ? _inputBuffer[_inputPtr] & 0xFF : -1;
    }

    @Override
    int _nextChar() throws JacksonException
    {
        if (_inputPtr >= _inputEnd && !_loadMore()) {
            return -1;
        }
        final int c = _inputBuffer[_inputPtr++] & 0xFF;
        if (c < 0x80) {
            return c;
        }
        final int needed = _utf8ContinuationCount(c);
        if (needed < 0) {
            return _reportInvalidInitial(c);
        }
        final int ch = _decodeMultiByteChar(c, needed);
        if (needed == 2) {
            _verifyUTF8CodePoint3(ch, _inputPtr);
        } else if (needed == 3) {
            _verifyUTF8CodePoint4(ch, _inputPtr);
        }
        return ch;
    }

    /*
    /**********************************************************************
    /* Internal methods, well-known token decoding
    /**********************************************************************
     */

    /** Whether the keyword and a delimiter are in the buffer; if not, nothing is read. */
    private final boolean _matchTrue()
    {
        final int ptr = _inputPtr;
        final byte[] buf = _inputBuffer;
        if ((ptr + 3) < _inputEnd && buf[ptr] == 'r' && buf[ptr + 1] == 'u' && buf[ptr + 2] == 'e'
                && FredChars.isDelimiter(buf[ptr + 3] & 0xFF)) {
            _inputPtr = ptr + 3;
            return true;
        }
        return false;
    }

    private final boolean _matchFalse()
    {
        final int ptr = _inputPtr;
        final byte[] buf = _inputBuffer;
        if ((ptr + 4) < _inputEnd && buf[ptr] == 'a' && buf[ptr + 1] == 'l' && buf[ptr + 2] == 's' && buf[ptr + 3] == 'e'
                && FredChars.isDelimiter(buf[ptr + 4] & 0xFF)) {
            _inputPtr = ptr + 4;
            return true;
        }
        return false;
    }

    private final boolean _matchNull()
    {
        final int ptr = _inputPtr;
        final byte[] buf = _inputBuffer;
        if ((ptr + 3) < _inputEnd && buf[ptr] == 'u' && buf[ptr + 1] == 'l' && buf[ptr + 2] == 'l'
                && FredChars.isDelimiter(buf[ptr + 3] & 0xFF)) {
            _inputPtr = ptr + 3;
            return true;
        }
        return false;
    }

    /*
    /**********************************************************************
    /* Internal methods, ws skipping, escape/unescape
    /**********************************************************************
     */

    @Override
    final int _skipWS() throws JacksonException
    {
        while (_inputPtr < _inputEnd) {
            int i = _inputBuffer[_inputPtr++] & 0xFF;
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    --_inputPtr;
                    return _skipWS2();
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
        return _skipWS2();
    }

    private final int _skipWS2() throws JacksonException
    {
        while (_inputPtr < _inputEnd || _loadMore()) {
            int i = _inputBuffer[_inputPtr++] & 0xFF;
            if (i > INT_SPACE) {
                if (i == INT_SLASH) {
                    _skipComment();
                    continue;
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
        int i = _inputBuffer[_inputPtr++] & 0xFF;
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
            i = _inputBuffer[_inputPtr++] & 0xFF;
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

    private final int _skipWSOrEnd2() throws JacksonException
    {
        while ((_inputPtr < _inputEnd) || _loadMore()) {
            int i = _inputBuffer[_inputPtr++] & 0xFF;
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
        // We ran out of input...
        return _eofAsNextChar();
    }

    private final int _skipColon() throws JacksonException
    {
        if ((_inputPtr + 4) >= _inputEnd) {
            return _skipColon2(false);
        }
        // Fast path: colon with optional single-space/tab before and/or after:
        int i = _inputBuffer[_inputPtr];
        if (i == INT_COLON) { // common case, no leading space
            i = _inputBuffer[++_inputPtr];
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
        if (i == INT_SPACE || i == INT_TAB) {
            i = _inputBuffer[++_inputPtr];
        }
        if (i == INT_COLON) {
            i = _inputBuffer[++_inputPtr];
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
            int i = _inputBuffer[_inputPtr++] & 0xFF;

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
        _reportInvalidEOF(" within/between "+_streamReadContext.typeDesc()+" entries",
                null);
        return -1;
    }

    private final void _skipComment() throws JacksonException
    {
        if (_inputPtr >= _inputEnd && !_loadMore()) {
            _reportInvalidEOF(" in a comment", null);
        }
        int c = _inputBuffer[_inputPtr++] & 0xFF;
        if (c != INT_SLASH) {
            _reportUnexpected(c, "expected '/' to start a comment");
        }
        _skipLine();
    }

    /** Only a line feed ends a comment; control characters are allowed in it. */
    private final void _skipLine() throws JacksonException
    {
        final int[] codes = _icUTF8;
        while ((_inputPtr < _inputEnd) || _loadMore()) {
            int i = _inputBuffer[_inputPtr++] & 0xFF;
            if (i == INT_LF) {
                ++_currInputRow;
                _currInputRowStart = _inputPtr;
                return;
            }
            if (i >= 0x80) {
                switch (codes[i]) {
                case 2: // 2-byte UTF
                    _skipUtf8_2();
                    break;
                case 3: // 3-byte UTF
                    _skipUtf8_3(i);
                    break;
                case 4: // 4-byte UTF
                    _skipUtf8_4(i);
                    break;
                default:
                    _reportInvalidChar(i);
                }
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
        int c = _inputBuffer[_inputPtr++];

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
            return (char) c;

        case 'u': // and finally hex-escaped
            break;

        default:
            return _decodeEscapedRawChar(c);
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
                _reportUnexpectedChar(_decodeUTF8ForError(_inputBuffer, _inputPtr - 1, _inputEnd), "expected a hex-digit for character escape sequence");
            }
            value = (value << 4) | digit;
        }
        return (char) value;
    }

    // 09-Oct-2026, tatu: [core#1744] Decodes (possibly multi-byte) raw character after
    //   backslash: supplementary characters (cannot be returned as `char`) and
    //   surrogates (invalid in UTF-8) are rejected, instead of being truncated
    private char _decodeEscapedRawChar(int firstByte) throws JacksonException
    {
        final int lead = firstByte & 0xFF;
        if (lead < 0x80) {
            return _handleUnrecognizedCharacterEscape((char) lead);
        }
        // 10-Oct-2026, tatu: [core#1756] also reject invalid lead bytes, overlong encodings
        final int needed = _utf8ContinuationCount(lead);
        if (needed < 0) {
            _reportInvalidInitial(lead);
            return 0; // never gets here
        }
        return _handleEscapedUTF8Char(_decodeMultiByteChar(lead, needed));
    }

    protected int _decodeCharForError(int firstByte) throws JacksonException
    {
        int c = firstByte & 0xFF;
        if (c > 0x7F) { // if >= 0, is ascii and fine as is
            int needed;

            // Ok; if we end here, we got multi-byte combination
            if ((c & 0xE0) == 0xC0) { // 2 bytes (0x0080 - 0x07FF)
                c &= 0x1F;
                needed = 1;
            } else if ((c & 0xF0) == 0xE0) { // 3 bytes (0x0800 - 0xFFFF)
                c &= 0x0F;
                needed = 2;
            } else if ((c & 0xF8) == 0xF0) {
                // 4 bytes; double-char with surrogates and all...
                c &= 0x07;
                needed = 3;
            } else {
                _reportInvalidInitial(c & 0xFF);
                needed = 1; // never gets here
            }

            int d = nextByte();
            if ((d & 0xC0) != 0x080) {
                _reportInvalidOther(d & 0xFF);
            }
            c = (c << 6) | (d & 0x3F);
            if (needed > 2) {
                _verifyUtf8_4Range(c);
            }

            if (needed > 1) { // needed == 1 means 2 bytes total
                d = nextByte(); // 3rd byte
                if ((d & 0xC0) != 0x080) {
                    _reportInvalidOther(d & 0xFF);
                }
                c = (c << 6) | (d & 0x3F);
                if (needed > 2) { // 4 bytes? (need surrogates)
                    d = nextByte();
                    if ((d & 0xC0) != 0x080) {
                        _reportInvalidOther(d & 0xFF);
                    }
                    c = (c << 6) | (d & 0x3F);
                }
            }
        }
        return c;
    }

    // Decodes rest of multi-byte character after backslash, given its lead byte and
    // number of continuation bytes
    private int _decodeMultiByteChar(int lead, int needed) throws JacksonException
    {
        int d = nextByte();
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d);
        }
        _verifyUTF8NotOverlong(lead, d);
        int c = ((lead & (0x3F >> needed)) << 6) | (d & 0x3F);
        while (--needed > 0) {
            d = nextByte();
            if ((d & 0xC0) != 0x080) {
                _reportInvalidOther(d);
            }
            c = (c << 6) | (d & 0x3F);
        }
        return c;
    }

    /*
    /**********************************************************************
    /* Internal methods,UTF8 decoding
    /**********************************************************************
     */

    private final int _decodeUtf8_2(int c) throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        return ((c & 0x1F) << 6) | (d & 0x3F);
    }

    private final int _decodeUtf8_3(int c1) throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        c1 &= 0x0F;
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        int c = (c1 << 6) | (d & 0x3F);
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        c = (c << 6) | (d & 0x3F);
        _verifyUTF8CodePoint3(c, _inputPtr);
        return c;
    }

    private final int _decodeUtf8_3fast(int c1) throws JacksonException
    {
        c1 &= 0x0F;
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        int c = (c1 << 6) | (d & 0x3F);
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        c = (c << 6) | (d & 0x3F);
        _verifyUTF8CodePoint3(c, _inputPtr);
        return c;
    }

    // @return Character value <b>minus 0x10000</c>; this so that caller
    //    can readily expand it to actual surrogates
    private final int _decodeUtf8_4(int c) throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        c = ((c & 0x07) << 6) | (d & 0x3F);
        _verifyUtf8_4Range(c);

        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        c = (c << 6) | (d & 0x3F);
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        c = (c << 6) | (d & 0x3F);
        _verifyUTF8CodePoint4(c, _inputPtr);
        return c - 0x10000;
    }

    private final void _skipUtf8_2() throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        int c = _inputBuffer[_inputPtr++];
        if ((c & 0xC0) != 0x080) {
            _reportInvalidOther(c & 0xFF, _inputPtr);
        }
    }

    /* Alas, can't heavily optimize skipping, since we still have to
     * do validity checks...
     */
    private final void _skipUtf8_3(int c) throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        _verifyUTF8SecondByte(c, d & 0xFF);
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
    }

    private final void _skipUtf8_4(int c) throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        int d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        _verifyUTF8SecondByte(c, d & 0xFF);
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        d = _inputBuffer[_inputPtr++];
        if ((d & 0xC0) != 0x080) {
            _reportInvalidOther(d & 0xFF, _inputPtr);
        }
    }

    /*
    /**********************************************************************
    /* Internal methods, input loading
    /**********************************************************************
     */

    // We actually need to check the character value here
    // (to see if we have \n following \r).
    protected final void _skipCR() throws JacksonException
    {
        if (_inputPtr < _inputEnd || _loadMore()) {
            if (_inputBuffer[_inputPtr] == BYTE_LF) {
                ++_inputPtr;
            }
        }
        ++_currInputRow;
        _currInputRowStart = _inputPtr;
    }

    private int nextByte() throws JacksonException
    {
        if (_inputPtr >= _inputEnd) {
            _loadMoreGuaranteed();
        }
        return _inputBuffer[_inputPtr++] & 0xFF;
    }

    /*
    /**********************************************************************
    /* Internal methods, error reporting
    /**********************************************************************
     */

    /*
    /**********************************************************************
    /* Internal methods, binary access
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
     * @throws StreamReadException for decoding problems (invalid content)
     */
    @SuppressWarnings("resource")
    protected final byte[] _decodeBase64(Base64Variant b64variant) throws JacksonException
    {
        ByteArrayBuilder builder = _getByteArrayBuilder();
        // 04-Nov-2026: `maxStringLength` verified periodically and at end, not for every
        //   quartet: `checkEnd` takes the place of `_inputEnd` for the end-of-input check.
        //   Decoding of escapes may reload input, so must force a check after it
        final int maxDecodedLen = _base64MaxDecodedLength();
        int checkEnd = _inputPtr;

        while (true) {
            // first, we'll skip preceding white space, if any
            int ch;
            do {
                if (_inputPtr >= checkEnd) {
                    checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
                }
                ch = _inputBuffer[_inputPtr++] & 0xFF;
            } while (ch <= INT_SPACE);
            int bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) { // reached the end, fair and square?
                if (ch == INT_QUOTE) {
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
            ch = _inputBuffer[_inputPtr++] & 0xFF;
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
            ch = _inputBuffer[_inputPtr++] & 0xFF;
            bits = b64variant.decodeBase64Char(ch);

            // First branch: can get padding (-> 1 byte)
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // could also just be 'missing'  padding
                    if (ch == INT_QUOTE) {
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
                    // Ok, must get padding
                    if (_inputPtr >= checkEnd) {
                        checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
                    }
                    ch = _inputBuffer[_inputPtr++] & 0xFF;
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
            }
            // Nope, 2 or 3 bytes
            decodedData = (decodedData << 6) | bits;
            // fourth and last base64 char; can be padding, but not ws
            if (_inputPtr >= checkEnd) {
                checkEnd = _loadMoreForBase64(builder, maxDecodedLen);
            }
            ch = _inputBuffer[_inputPtr++] & 0xFF;
            bits = b64variant.decodeBase64Char(ch);
            if (bits < 0) {
                if (bits != Base64Variant.BASE64_VALUE_PADDING) {
                    // could also just be 'missing'  padding
                    if (ch == INT_QUOTE) {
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
                    // With padding we only get 2 bytes; but we have to shift it
                    // a bit so it is identical to triplet case with partial output.
                    // 3 chars gives 3x6 == 18 bits, of which 2 are dummies, need to discard:
                    decodedData >>= 2;
                    builder.appendTwoBytes(decodedData);
                    continue;
                }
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
    /* Improved location updating
    /**********************************************************************
     */

    @Override
    public TokenStreamLocation currentTokenLocation()
    {
        return new TokenStreamLocation(_contentReference(),
                _tokenOffset(), -1L, _tokenRow(), _tokenCol());
    }

    @Override
    public TokenStreamLocation currentLocation()
    {
        int col = _inputPtr - _currInputRowStart + 1; // 1-based
        return new TokenStreamLocation(_contentReference(),
                _currInputProcessed + _inputPtr, -1L, // bytes, chars
                _currInputRow, col);
    }

    @Override // @since 2.17
    protected TokenStreamLocation _currentLocationMinusOne() {
        final int prevInputPtr = _inputPtr - 1;
        final int col = prevInputPtr - _currInputRowStart + 1; // 1-based
        return new TokenStreamLocation(_contentReference(),
                _currInputProcessed + prevInputPtr, -1L, // bytes, chars
                _currInputRow, col);
    }

    /*
    /**********************************************************************
    /* Internal methods, other
    /**********************************************************************
     */

}
