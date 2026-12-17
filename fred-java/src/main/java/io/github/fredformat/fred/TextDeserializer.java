package io.github.fredformat.fred;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.deser.jdk.StringDeserializer;

/**
 * Reads strings, and dates as they are in the document. It is not a
 * {@code JacksonStdImpl}: for those, the deserializers of collections read
 * the strings themselves.
 */
final class TextDeserializer extends StringDeserializer
{
    @Override
    public String deserialize(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        if (p.currentToken() == JsonToken.VALUE_EMBEDDED_OBJECT) {
            final Object value = p.getEmbeddedObject();
            if (value instanceof Tag<?> tag && Databind.isOfNull(tag)) {
                return null;
            }
            if (Temporals.isWritable(value)) {
                final String text = (p instanceof FredParser) ? p.getString() : null;
                return (text == null) ? Temporals.format(value) : text;
            }
        }
        return super.deserialize(p, ctxt);
    }
}
