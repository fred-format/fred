package io.github.fredformat.fred;

import java.time.Instant;
import java.time.ZoneOffset;
import java.time.ZonedDateTime;
import java.util.Calendar;
import java.util.Date;

import com.fasterxml.jackson.annotation.JsonFormat;
import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonGenerator;
import tools.jackson.databind.BeanProperty;
import tools.jackson.databind.JavaType;
import tools.jackson.databind.SerializationContext;
import tools.jackson.databind.ValueSerializer;
import tools.jackson.databind.cfg.DateTimeFeature;
import tools.jackson.databind.jsonFormatVisitors.JsonFormatVisitorWrapper;
import tools.jackson.databind.jsontype.TypeSerializer;
import tools.jackson.databind.ser.std.StdSerializer;

/**
 * Writes dates as FRED dates. Jackson's serializer writes them, as a string
 * or a number, when the configuration asks for a format
 * ({@code @JsonFormat}, timestamps, zone ids).
 */
final class TemporalSerializer extends StdSerializer<Object>
{
    private final ValueSerializer<Object> original;

    @SuppressWarnings("unchecked")
    TemporalSerializer(ValueSerializer<?> original) {
        super((Class<Object>) original.handledType());
        this.original = (ValueSerializer<Object>) original;
    }

    static boolean handles(Class<?> type) {
        return Temporals.isWritableType(type) || type == Instant.class || type == ZonedDateTime.class
            || type == Date.class || Calendar.class.isAssignableFrom(type);
    }

    @Override
    public ValueSerializer<?> createContextual(SerializationContext ctxt, BeanProperty property) {
        final ValueSerializer<?> contextual = original.createContextual(ctxt, property);
        final JsonFormat.Value format = findFormatOverrides(ctxt, property, handledType());
        if ((format != null && (format.hasPattern() || format.hasTimeZone() || format.getShape() != JsonFormat.Shape.ANY))
                || ctxt.isEnabled(DateTimeFeature.WRITE_DATES_AS_TIMESTAMPS)
                || ctxt.isEnabled(DateTimeFeature.WRITE_DATES_WITH_ZONE_ID)) {
            return contextual;
        }
        return (contextual == original) ? this : new TemporalSerializer(contextual);
    }

    @Override
    public void serialize(Object value, JsonGenerator gen, SerializationContext ctxt) throws JacksonException {
        if (gen.streamWriteContext() instanceof FredWriteContext) {
            gen.writeEmbeddedObject(fredValue(value, ctxt));
        } else {
            original.serialize(value, gen, ctxt);
        }
    }

    private static Object fredValue(Object value, SerializationContext ctxt) {
        if (value instanceof Instant instant) {
            return instant.atOffset(ZoneOffset.UTC);
        }
        if (value instanceof ZonedDateTime dateTime) {
            return dateTime.toOffsetDateTime();
        }
        if (value instanceof Date date) {
            return date.toInstant().atZone(ctxt.getTimeZone().toZoneId()).toOffsetDateTime();
        }
        if (value instanceof Calendar calendar) {
            return calendar.toInstant().atZone(calendar.getTimeZone().toZoneId()).toOffsetDateTime();
        }
        return value;
    }

    @Override
    public void serializeWithType(Object value, JsonGenerator gen, SerializationContext ctxt, TypeSerializer types)
        throws JacksonException
    {
        original.serializeWithType(value, gen, ctxt, types);
    }

    @Override
    public boolean isEmpty(SerializationContext ctxt, Object value) {
        return original.isEmpty(ctxt, value);
    }

    @Override
    public void acceptJsonFormatVisitor(JsonFormatVisitorWrapper visitor, JavaType type) {
        original.acceptJsonFormatVisitor(visitor, type);
    }
}
