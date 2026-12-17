package io.github.fredformat.fred;

import java.time.Instant;
import java.time.OffsetDateTime;
import java.util.Date;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.ValueDeserializer;
import tools.jackson.databind.deser.std.DelegatingDeserializer;
import tools.jackson.databind.util.TokenBuffer;

/**
 * Reads FRED dates into the date types of Java. A value that already has the
 * target type is kept as it is, with its offset; for the others, Jackson's
 * deserializer reads the text.
 */
final class TemporalDeserializer extends DelegatingDeserializer
{
    TemporalDeserializer(ValueDeserializer<?> delegatee) {
        super(delegatee);
    }

    @Override
    protected ValueDeserializer<?> newDelegatingInstance(ValueDeserializer<?> delegatee) {
        return new TemporalDeserializer(delegatee);
    }

    @Override
    public Object deserialize(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        if (p.currentToken() != JsonToken.VALUE_EMBEDDED_OBJECT) {
            return super.deserialize(p, ctxt);
        }
        final Object value = p.getEmbeddedObject();
        if (value instanceof Tag<?> tag && Databind.isOfNull(tag)) {
            return getNullValue(ctxt);
        }
        final Class<?> type = handledType();
        if (type.isInstance(value)) {
            return value;
        }
        if (value instanceof OffsetDateTime dateTime) {
            if (type == Instant.class) {
                return dateTime.toInstant();
            }
            if (type == Date.class) {
                return Date.from(dateTime.toInstant());
            }
        }
        if (!Temporals.isWritable(value)) {
            return super.deserialize(p, ctxt);
        }
        final TokenBuffer buffer = ctxt.bufferForInputBuffering(p);
        buffer.writeString(Temporals.format(value));
        final JsonParser text = buffer.asParser(ctxt, p);
        text.nextToken();
        return super.deserialize(text, ctxt);
    }
}
