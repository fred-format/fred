package io.github.fredformat.fred;

import java.io.DataInput;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.Reader;
import java.io.Writer;
import java.util.List;
import java.util.Locale;

import tools.jackson.core.ErrorReportConfiguration;
import tools.jackson.core.FormatFeature;
import tools.jackson.core.FormatSchema;
import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonEncoding;
import tools.jackson.core.JsonGenerator;
import tools.jackson.core.JsonParser;
import tools.jackson.core.ObjectReadContext;
import tools.jackson.core.ObjectWriteContext;
import tools.jackson.core.SerializableString;
import tools.jackson.core.StreamReadConstraints;
import tools.jackson.core.StreamWriteConstraints;
import tools.jackson.core.TokenStreamFactory;
import tools.jackson.core.Version;
import tools.jackson.core.base.TextualTSFactory;
import tools.jackson.core.exc.JacksonIOException;
import tools.jackson.core.io.IOContext;
import tools.jackson.core.io.SerializedString;
import tools.jackson.core.sym.BinaryNameMatcher;
import tools.jackson.core.sym.ByteQuadsCanonicalizer;
import tools.jackson.core.sym.CharsToNameCanonicalizer;
import tools.jackson.core.sym.PropertyNameMatcher;
import tools.jackson.core.util.Named;

/**
 * Creates the streaming parsers and generators of FRED. Byte input is always
 * UTF-8. A byte order mark at the start of the input is ignored.
 *<p>
 * To read and write Java objects, use {@link FredMapper}.
 */
public final class FredFactory extends TextualTSFactory
{
    private static final long serialVersionUID = 1L;

    public static final String FORMAT_NAME = "FRED";

    /** Between documents written by one generator. */
    private static final SerializableString ROOT_SEPARATOR = new SerializedString("\n");

    private static final char BOM = 0xFEFF;

    private final transient CharsToNameCanonicalizer charSymbols
            = CharsToNameCanonicalizer.createRoot(this);

    private final transient ByteQuadsCanonicalizer byteSymbols
            = ByteQuadsCanonicalizer.createRoot();

    public FredFactory() {
        super(StreamReadConstraints.defaults(), StreamWriteConstraints.defaults(),
                ErrorReportConfiguration.defaults(),
                0, FredWriteFeature.collectDefaults());
    }

    private FredFactory(FredFactory src) {
        super(src);
    }

    FredFactory(FredFactoryBuilder builder) {
        super(builder);
    }

    public static FredFactoryBuilder builder() {
        return new FredFactoryBuilder();
    }

    @Override
    public FredFactoryBuilder rebuild() {
        return new FredFactoryBuilder(this);
    }

    @Override
    public FredFactory copy() {
        return new FredFactory(this);
    }

    @Override
    public TokenStreamFactory snapshot() { return this; }

    /** Creates the symbol tables, which are not serialized. */
    private Object readResolve() {
        return new FredFactory(this);
    }

    @Override
    public Version version() { return PackageVersion.VERSION; }

    @Override
    public String getFormatName() { return FORMAT_NAME; }

    @Override
    public boolean canHandleBinaryNatively() { return true; }

    @Override
    public boolean canParseAsync() { return false; }

    @Override
    public boolean canUseSchema(FormatSchema schema) { return false; }

    @Override
    public Class<? extends FormatFeature> getFormatWriteFeatureType() {
        return FredWriteFeature.class;
    }

    public boolean isEnabled(FredWriteFeature feature) {
        return feature.enabledIn(_formatWriteFeatures);
    }

    /*
    /**********************************************************************
    /* Parsers
    /**********************************************************************
     */

    @Override
    protected JsonParser _createParser(ObjectReadContext readCtxt, IOContext ioCtxt, InputStream in)
        throws JacksonException
    {
        final byte[] buffer = ioCtxt.allocReadIOBuffer();
        int end = 0;
        try {
            while (end < 3) { // enough to see a byte order mark
                int count = in.read(buffer, end, buffer.length - end);
                if (count < 0) {
                    break;
                }
                end += count;
            }
        } catch (IOException e) {
            throw JacksonIOException.construct(e);
        }
        _streamReadConstraints.validateDocumentLength(end);
        return utf8Parser(readCtxt, ioCtxt, in, buffer, 0, end, true);
    }

    @Override
    protected JsonParser _createParser(ObjectReadContext readCtxt, IOContext ioCtxt,
            byte[] data, int offset, int len) throws JacksonException
    {
        _checkRangeBoundsForByteArray(data, offset, len);
        _streamReadConstraints.validateDocumentLength(len);
        return utf8Parser(readCtxt, ioCtxt, null, data, offset, offset + len, false);
    }

    private JsonParser utf8Parser(ObjectReadContext readCtxt, IOContext ioCtxt, InputStream in,
            byte[] data, int start, int end, boolean recyclable)
    {
        final boolean bom = end - start >= 3 && data[start] == (byte) 0xEF
                && data[start + 1] == (byte) 0xBB && data[start + 2] == (byte) 0xBF;
        ioCtxt.setEncoding(JsonEncoding.UTF8);
        return new UTF8StreamFredParser(readCtxt, ioCtxt,
                readCtxt.getStreamReadFeatures(_streamReadFeatures),
                in, byteSymbols.makeChildOrPlaceholder(_factoryFeatures),
                data, bom ? start + 3 : start, end, bom ? 3 : 0, recyclable);
    }

    @Override
    protected JsonParser _createParser(ObjectReadContext readCtxt, IOContext ioCtxt, Reader r)
        throws JacksonException
    {
        return new ReaderBasedFredParser(readCtxt, ioCtxt,
                readCtxt.getStreamReadFeatures(_streamReadFeatures),
                r, charSymbols.makeChild());
    }

    @Override
    protected JsonParser _createParser(ObjectReadContext readCtxt, IOContext ioCtxt,
            char[] data, int offset, int len, boolean recyclable) throws JacksonException
    {
        _checkRangeBoundsForCharArray(data, offset, len);
        _streamReadConstraints.validateDocumentLength(len);
        final int start = (len > 0 && data[offset] == BOM) ? offset + 1 : offset;
        return new ReaderBasedFredParser(readCtxt, ioCtxt,
                readCtxt.getStreamReadFeatures(_streamReadFeatures),
                null, charSymbols.makeChild(),
                data, start, offset + len, recyclable);
    }

    /** A FRED document ends with its input, so the input is read to the end. */
    @Override
    protected JsonParser _createParser(ObjectReadContext readCtxt, IOContext ioCtxt, DataInput input)
        throws JacksonException
    {
        return _createParser(readCtxt, ioCtxt, new DataInputStream(input));
    }

    private static final class DataInputStream extends InputStream
    {
        private final DataInput input;

        DataInputStream(DataInput input) { this.input = input; }

        @Override
        public int read() throws IOException {
            try {
                return input.readUnsignedByte();
            } catch (EOFException e) {
                return -1;
            }
        }
    }

    /*
    /**********************************************************************
    /* Generators
    /**********************************************************************
     */

    @Override
    protected JsonGenerator _createGenerator(ObjectWriteContext writeCtxt, IOContext ioCtxt, Writer out)
        throws JacksonException
    {
        return new WriterBasedFredGenerator(writeCtxt, ioCtxt,
                writeCtxt.getStreamWriteFeatures(_streamWriteFeatures),
                writeCtxt.getFormatWriteFeatures(_formatWriteFeatures),
                out, writeCtxt.getRootValueSeparator(ROOT_SEPARATOR),
                writeCtxt.getPrettyPrinter(), writeCtxt.getCharacterEscapes(), 0);
    }

    @Override
    protected JsonGenerator _createUTF8Generator(ObjectWriteContext writeCtxt, IOContext ioCtxt,
            OutputStream out) throws JacksonException
    {
        return new UTF8FredGenerator(writeCtxt, ioCtxt,
                writeCtxt.getStreamWriteFeatures(_streamWriteFeatures),
                writeCtxt.getFormatWriteFeatures(_formatWriteFeatures),
                out, writeCtxt.getRootValueSeparator(ROOT_SEPARATOR),
                writeCtxt.getPrettyPrinter(), writeCtxt.getCharacterEscapes(), 0);
    }

    /*
    /**********************************************************************
    /* Property names
    /**********************************************************************
     */

    @Override
    public PropertyNameMatcher constructNameMatcher(List<Named> matches, boolean alreadyInterned) {
        return BinaryNameMatcher.constructFrom(matches, alreadyInterned, false);
    }

    @Override
    public PropertyNameMatcher constructCINameMatcher(List<Named> matches, boolean alreadyInterned,
            Locale locale) {
        return BinaryNameMatcher.constructCaseInsensitive(locale, matches, alreadyInterned, false);
    }
}
