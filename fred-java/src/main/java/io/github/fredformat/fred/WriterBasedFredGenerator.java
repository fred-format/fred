package io.github.fredformat.fred;

import java.io.InputStream;
import java.io.Writer;

import tools.jackson.core.Base64Variant;
import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonGenerator;
import tools.jackson.core.JsonParser;
import tools.jackson.core.ObjectWriteContext;
import tools.jackson.core.PrettyPrinter;
import tools.jackson.core.SerializableString;
import tools.jackson.core.StreamWriteFeature;
import tools.jackson.core.Version;
import tools.jackson.core.io.CharacterEscapes;
import tools.jackson.core.io.IOContext;
import tools.jackson.core.json.DupDetector;
import tools.jackson.core.json.WriterBasedJsonGenerator;
import tools.jackson.core.type.WritableTypeId;

/** Writes FRED to a {@link Writer}. */
final class WriterBasedFredGenerator extends WriterBasedJsonGenerator
{
    private final boolean _bareKeys;

    WriterBasedFredGenerator(ObjectWriteContext writeCtxt, IOContext ioCtxt,
            int streamWriteFeatures, int formatWriteFeatures, Writer out,
            SerializableString rootValueSep, PrettyPrinter pp,
            CharacterEscapes charEsc, int maxNonEscaped)
    {
        super(writeCtxt, ioCtxt, streamWriteFeatures, FredOutput.JSON_FEATURES, out,
                rootValueSep, pp, charEsc, maxNonEscaped, '"');
        _bareKeys = FredWriteFeature.BARE_KEYS.enabledIn(formatWriteFeatures);
        _streamWriteContext = FredWriteContext.root(
                StreamWriteFeature.STRICT_DUPLICATE_DETECTION.enabledIn(streamWriteFeatures)
                        ? DupDetector.rootDetector(this) : null);
    }

    @Override
    public Version version() { return PackageVersion.VERSION; }

    @Override
    protected void _verifyPrettyValueWrite(String typeMsg, int status) throws JacksonException
    {
        if (status != FredWriteContext.STATUS_AFTER_TAG) {
            super._verifyPrettyValueWrite(typeMsg, status);
        }
    }

    @Override
    public JsonGenerator writeName(String name) throws JacksonException
    {
        if (_bareKeys && FredOutput.bareKey(this, name)) {
            return this;
        }
        return super.writeName(name);
    }

    @Override
    public JsonGenerator writeName(SerializableString name) throws JacksonException
    {
        if (_bareKeys && FredOutput.bareKey(this, name.getValue())) {
            return this;
        }
        return super.writeName(name);
    }

    @Override
    public JsonGenerator writeNumber(double d) throws JacksonException
    {
        if (Double.isFinite(d)) {
            return super.writeNumber(d);
        }
        FredOutput.nonFinite(this, d);
        return this;
    }

    @Override
    public JsonGenerator writeNumber(float f) throws JacksonException
    {
        if (Float.isFinite(f)) {
            return super.writeNumber(f);
        }
        FredOutput.nonFinite(this, f);
        return this;
    }

    /** @param variant Ignored: FRED has only one form of base64 */
    @Override
    public JsonGenerator writeBinary(Base64Variant variant, byte[] data, int offset, int len)
        throws JacksonException
    {
        FredOutput.startBinary(this);
        return super.writeBinary(FredOutput.BASE64, data, offset, len);
    }

    /** @param variant Ignored: FRED has only one form of base64 */
    @Override
    public int writeBinary(Base64Variant variant, InputStream data, int dataLength)
        throws JacksonException
    {
        FredOutput.startBinary(this);
        return super.writeBinary(FredOutput.BASE64, data, dataLength);
    }

    @Override
    public JsonGenerator writeEmbeddedObject(Object object) throws JacksonException
    {
        return FredOutput.embedded(this, object) ? this : super.writeEmbeddedObject(object);
    }

    @Override
    public boolean canWriteTypeId() { return true; }

    @Override
    public JsonGenerator writeTypeId(Object id) throws JacksonException
    {
        FredOutput.typeId(this, id);
        return this;
    }

    @Override
    protected boolean _writeTypePrefixUsingNative(WritableTypeId def) throws JacksonException
    {
        return FredOutput.isTag(def)
                ? super._writeTypePrefixUsingNative(def) : _writeTypePrefixUsingWrapper(def);
    }

    @Override
    public void copyCurrentEvent(JsonParser p) throws JacksonException
    {
        if (!FredOutput.copyEvent(this, p)) {
            super.copyCurrentEvent(p);
        }
    }

    @Override
    public void copyCurrentEventExact(JsonParser p) throws JacksonException
    {
        if (!FredOutput.copyEvent(this, p)) {
            super.copyCurrentEventExact(p);
        }
    }

    @Override
    public void copyCurrentStructure(JsonParser p) throws JacksonException
    {
        FredOutput.copyStructure(this, p, false);
    }

    @Override
    public void copyCurrentStructureExact(JsonParser p) throws JacksonException
    {
        FredOutput.copyStructure(this, p, true);
    }
}
