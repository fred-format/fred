package io.github.fredformat.fred;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.core.util.JsonParserDelegate;
import tools.jackson.databind.BeanProperty;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.JavaType;
import tools.jackson.databind.ValueDeserializer;
import tools.jackson.databind.deser.std.StdDeserializer;
import tools.jackson.databind.jsontype.TypeDeserializer;
import tools.jackson.databind.util.TokenBuffer;

/** Reads a {@link Tag}: the outermost tag, and the value as the type parameter. */
final class TagDeserializer extends StdDeserializer<Tag<?>>
{
    private final JavaType valueType;
    private final ValueDeserializer<Object> valueDeserializer;
    private final TypeDeserializer typeDeserializer;

    TagDeserializer() {
        this(null, null, null);
    }

    private TagDeserializer(JavaType valueType, ValueDeserializer<Object> valueDeserializer,
            TypeDeserializer typeDeserializer)
    {
        super(Tag.class);
        this.valueType = valueType;
        this.valueDeserializer = valueDeserializer;
        this.typeDeserializer = typeDeserializer;
    }

    @Override
    public ValueDeserializer<?> createContextual(DeserializationContext ctxt, BeanProperty property) {
        final JavaType type = ctxt.getContextualType();
        final JavaType valueType = (type != null && type.hasRawClass(Tag.class))
                ? type.containedTypeOrUnknown(0) : ctxt.constructType(Object.class);
        final TypeDeserializer types = ctxt.findTypeDeserializer(valueType);
        return new TagDeserializer(valueType, ctxt.findContextualValueDeserializer(valueType, property),
                (types == null) ? null : types.forProperty(property));
    }

    @Override
    public Tag<?> deserialize(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        if (p.currentToken() == JsonToken.VALUE_EMBEDDED_OBJECT && p.getEmbeddedObject() instanceof Tag<?> tag) {
            return wholeTag(tag, p, ctxt);
        }
        if (!(p.getTypeId() instanceof TagHeader header)) {
            return (Tag<?>) ctxt.handleUnexpectedToken(getValueType(ctxt), p.currentToken(), p,
                    "Expected a tagged value, as `name value`");
        }
        final JsonParser rest;
        if (p instanceof FredParser fred) {
            fred._popTag();
            rest = p;
        } else {
            rest = new InnerTags(p, header.inner());
        }
        return new Tag<>(header.name(), header.meta(), value(rest, ctxt));
    }

    /** A tagged null, or a tag that went whole into a {@code TokenBuffer}. */
    private Tag<?> wholeTag(Tag<?> tag, JsonParser p, DeserializationContext ctxt) throws JacksonException {
        if (tag.value() == null) {
            return new Tag<>(tag.name(), tag.meta(), valueDeserializer.getNullValue(ctxt));
        }
        if (tag.value() instanceof Tag<?> inner) {
            final TokenBuffer buffer = ctxt.bufferForInputBuffering(p);
            if (Databind.isOfNull(inner)) {
                final TagHeader header = TagHeader.of(inner);
                header.setOfNull();
                buffer.writeTypeId(header);
            }
            buffer.writeEmbeddedObject(inner);
            final JsonParser rest = buffer.asParser(ctxt, p);
            rest.nextToken();
            return new Tag<>(tag.name(), tag.meta(), value(rest, ctxt));
        }
        if (!valueType.isTypeOrSuperTypeOf(tag.value().getClass())) {
            ctxt.reportInputMismatch(valueType, "Cannot convert the value of the tag `%s`, of type %s",
                    tag.name(), tag.value().getClass().getName());
        }
        return tag;
    }

    private Object value(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        return (typeDeserializer == null) ? valueDeserializer.deserialize(p, ctxt)
                : valueDeserializer.deserializeWithType(p, ctxt, typeDeserializer);
    }

    /** The tags say which one it is; there is no other type id to look for. */
    @Override
    public Object deserializeWithType(JsonParser p, DeserializationContext ctxt, TypeDeserializer types)
        throws JacksonException
    {
        return deserialize(p, ctxt);
    }

    /** Replaces the type id of the first token, in a {@link TokenBuffer}. */
    private static final class InnerTags extends JsonParserDelegate
    {
        private final TagHeader tags;
        private boolean first = true;

        InnerTags(JsonParser p, TagHeader tags) {
            super(p);
            this.tags = tags;
        }

        @Override
        public Object getTypeId() { return first ? tags : super.getTypeId(); }

        @Override
        public JsonToken nextToken() throws JacksonException {
            first = false;
            return super.nextToken();
        }

        @Override
        public String nextName() throws JacksonException {
            first = false;
            return super.nextName();
        }
    }
}
