package io.github.fredformat.fred;

import java.math.BigDecimal;
import java.math.BigInteger;
import java.time.DateTimeException;
import java.util.Map;

import tools.jackson.core.Base64Variant;
import tools.jackson.core.Base64Variants;
import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonGenerator;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.core.PrettyPrinter;
import tools.jackson.core.exc.StreamWriteException;
import tools.jackson.core.io.SerializedString;
import tools.jackson.core.json.JsonWriteContext;
import tools.jackson.core.json.JsonWriteFeature;
import tools.jackson.core.type.WritableTypeId;
import tools.jackson.core.type.WritableTypeId.Inclusion;

/** What the two generators write that JSON does not have. */
final class FredOutput
{
    private FredOutput() { }

    /** The features of the JSON generators that the FRED ones extend. */
    static final int JSON_FEATURES = JsonWriteFeature.collectDefaults();

    /** Base64 in FRED has the standard alphabet, padding and no line breaks. */
    static final Base64Variant BASE64 = Base64Variants.MIME_NO_LINEFEEDS;

    private static FredWriteContext context(JsonGenerator gen) {
        return (FredWriteContext) gen.streamWriteContext();
    }

    /** Writes the start of a value; the next value written continues it. */
    private static void prefix(JsonGenerator gen, String text) throws JacksonException {
        gen.writeRawValue(text);
        context(gen).expectTagged();
    }

    /** {@code #}; the JSON generator writes the quoted base64 after it. */
    static void startBinary(JsonGenerator gen) throws JacksonException {
        prefix(gen, "#");
    }

    static void nonFinite(JsonGenerator gen, double value) throws JacksonException {
        gen.writeRawValue(Double.isNaN(value) ? "nan" : (value > 0) ? "inf" : "-inf");
    }

    /**
     * Writes the key without quotes.
     *
     * @return false if it is not an identifier: then nothing was written
     */
    static boolean bareKey(JsonGenerator gen, String name) throws JacksonException {
        if (!FredChars.isName(name)) {
            return false;
        }
        final int status = context(gen).writeName(name);
        if (status == JsonWriteContext.STATUS_EXPECT_VALUE) {
            throw new StreamWriteException(gen, "Cannot write a property name, expecting a value");
        }
        final PrettyPrinter printer = gen.getPrettyPrinter();
        if (status == JsonWriteContext.STATUS_OK_AFTER_COMMA) {
            if (printer == null) {
                gen.writeRaw(',');
            } else {
                printer.writeObjectEntrySeparator(gen);
            }
        } else if (printer != null) {
            printer.beforeObjectEntries(gen);
        }
        gen.writeRaw(name);
        return true;
    }

    /*
    /**********************************************************************
    /* Tags
    /**********************************************************************
     */

    /** Whether the type id of a polymorphic value becomes a tag. */
    static boolean isTag(WritableTypeId def) {
        // With these two the reader looks for the id in a property
        return def.include != Inclusion.PARENT_PROPERTY && def.include != Inclusion.PAYLOAD_PROPERTY
            && (def.id == null || FredChars.isName(def.id.toString()));
    }

    static void typeId(JsonGenerator gen, Object id) throws JacksonException {
        if (id == null) {
            return;
        }
        if (id instanceof TagHeader header) {
            if (header.isOfNull()) {
                return; // the value is a Tag, written with its tags
            }
            for (; header != null; header = header.inner()) {
                tag(gen, header.name(), header.meta(), "", " ");
            }
            return;
        }
        tag(gen, id.toString(), Map.of(), "", " ");
    }

    private static void tag(JsonGenerator gen, String name, Map<String, Object> meta,
            String before, String after) throws JacksonException
    {
        if (!FredChars.isName(name)) {
            throw new StreamWriteException(gen, "Not a valid FRED tag name: '" + name + "'");
        }
        if (meta.isEmpty()) {
            prefix(gen, before + name + after);
            return;
        }
        prefix(gen, before + name + " (");
        String separator = "";
        for (Map.Entry<String, Object> item : meta.entrySet()) {
            gen.writeRaw(separator);
            String key = item.getKey();
            if (FredChars.isName(key)) {
                gen.writeRaw(key);
            } else {
                gen.writeRaw('"');
                gen.writeRaw(new SerializedString(key).asQuotedChars(), 0,
                        new SerializedString(key).asQuotedChars().length);
                gen.writeRaw('"');
            }
            gen.writeRaw('=');
            any(gen, item.getValue());
            context(gen).expectTagged();
            separator = ", ";
        }
        gen.writeRaw(")" + after);
    }

    static void tagged(JsonGenerator gen, Tag<?> tag) throws JacksonException {
        if (tag.value() == null) {
            nullary(gen, tag);
            return;
        }
        tag(gen, tag.name(), tag.meta(), "", " ");
        any(gen, tag.value());
    }

    /** {@code .Name}, the short form of {@code Name null}. */
    static void nullary(JsonGenerator gen, Tag<?> tag) throws JacksonException {
        tag(gen, tag.name(), tag.meta(), ".", "");
        gen.writeRawValue("");
    }

    /*
    /**********************************************************************
    /* Values
    /**********************************************************************
     */

    /** @return false if the object has no FRED form of its own */
    static boolean embedded(JsonGenerator gen, Object value) throws JacksonException {
        if (value instanceof byte[] bytes) {
            gen.writeBinary(bytes);
        } else if (value instanceof Tag<?> tag) {
            tagged(gen, tag);
        } else if (Temporals.isWritable(value)) {
            String text;
            try {
                text = Temporals.format(value);
            } catch (DateTimeException e) {
                throw new StreamWriteException(gen, e.getMessage(), e);
            }
            gen.writeRawValue(text);
        } else {
            return false;
        }
        return true;
    }

    /** Writes the values that {@link FredParser} creates, without databind. */
    private static void any(JsonGenerator gen, Object value) throws JacksonException {
        if (value == null) {
            gen.writeNull();
        } else if (value instanceof String text) {
            gen.writeString(text);
        } else if (value instanceof Boolean bool) {
            gen.writeBoolean(bool);
        } else if (value instanceof Integer number) {
            gen.writeNumber(number);
        } else if (value instanceof Long number) {
            gen.writeNumber(number);
        } else if (value instanceof BigInteger number) {
            gen.writeNumber(number);
        } else if (value instanceof Double number) {
            gen.writeNumber(number);
        } else if (value instanceof Float number) {
            gen.writeNumber(number);
        } else if (value instanceof BigDecimal number) {
            gen.writeNumber(number);
        } else if (value instanceof Map<?, ?> map) {
            gen.writeStartObject();
            for (Map.Entry<?, ?> item : map.entrySet()) {
                gen.writeName(item.getKey().toString());
                any(gen, item.getValue());
            }
            gen.writeEndObject();
        } else if (value instanceof Iterable<?> list && !(value instanceof tools.jackson.core.TreeNode)) {
            gen.writeStartArray();
            for (Object item : list) {
                any(gen, item);
            }
            gen.writeEndArray();
        } else if (!embedded(gen, value)) {
            gen.writePOJO(value);
        }
    }

    /*
    /**********************************************************************
    /* Copies: those of Jackson drop the type ids
    /**********************************************************************
     */

    /** @return false if Jackson's own method can copy the rest of the event */
    static boolean copyEvent(JsonGenerator gen, JsonParser p) throws JacksonException {
        final JsonToken t = p.currentToken();
        if (t == null || t == JsonToken.PROPERTY_NAME || t.isStructEnd()) {
            return false;
        }
        if (p.canReadTypeId()) {
            typeId(gen, p.getTypeId());
        }
        return t == JsonToken.VALUE_EMBEDDED_OBJECT && embedded(gen, p.getEmbeddedObject());
    }

    static void copyStructure(JsonGenerator gen, JsonParser p, boolean exact) throws JacksonException {
        if (p.currentToken() == JsonToken.PROPERTY_NAME) {
            gen.writeName(p.currentName());
            p.nextToken();
        }
        int depth = 0;
        do {
            if (exact) {
                gen.copyCurrentEventExact(p);
            } else {
                gen.copyCurrentEvent(p);
            }
            final JsonToken t = p.currentToken();
            if (t.isStructStart()) {
                ++depth;
            } else if (t.isStructEnd()) {
                --depth;
            }
        } while (depth > 0 && p.nextToken() != null);
    }
}
