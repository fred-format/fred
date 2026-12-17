package io.github.fredformat.fred;

import java.io.Serializable;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.core.Version;
import tools.jackson.databind.BeanDescription;
import tools.jackson.databind.DeserializationConfig;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.JacksonModule;
import tools.jackson.databind.JavaType;
import tools.jackson.databind.SerializationConfig;
import tools.jackson.databind.ValueDeserializer;
import tools.jackson.databind.ValueSerializer;
import tools.jackson.databind.deser.DeserializationProblemHandler;
import tools.jackson.databind.deser.Deserializers;
import tools.jackson.databind.deser.ValueDeserializerModifier;
import tools.jackson.databind.deser.jackson.JsonNodeDeserializer;
import tools.jackson.databind.deser.jdk.StringDeserializer;
import tools.jackson.databind.deser.jdk.UntypedObjectDeserializer;
import tools.jackson.databind.module.SimpleSerializers;
import tools.jackson.databind.ser.ValueSerializerModifier;
import tools.jackson.databind.type.LogicalType;
import tools.jackson.databind.util.ClassUtil;
import tools.jackson.databind.util.TokenBuffer;

/** What {@link FredMapper} adds to databind: tags, and dates with their own syntax. */
final class Databind extends JacksonModule implements Serializable
{
    private static final long serialVersionUID = 1L;

    @Override
    public String getModuleName() { return "fred"; }

    @Override
    public Version version() { return PackageVersion.VERSION; }

    @Override
    public void setupModule(SetupContext context) {
        context.addDeserializers(new OwnDeserializers());
        context.addDeserializerModifier(new DeserializerModifier());
        final SimpleSerializers serializers = new SimpleSerializers();
        serializers.addSerializer(new TagSerializer());
        context.addSerializers(serializers);
        context.addSerializerModifier(new SerializerModifier());
        context.addHandler(new TaggedNulls());
    }

    /** Whether there is no value but null under the tags. */
    static boolean isOfNull(Tag<?> tag) {
        Object value = tag.value();
        while (value instanceof Tag<?> inner) {
            value = inner.value();
        }
        return value == null;
    }

    private static final class OwnDeserializers extends Deserializers.Base implements Serializable
    {
        private static final long serialVersionUID = 1L;

        @Override
        public ValueDeserializer<?> findBeanDeserializer(JavaType type, DeserializationConfig config,
                BeanDescription.Supplier beanDesc)
        {
            return type.hasRawClass(Tag.class) ? new TagDeserializer() : null;
        }

        @Override
        public ValueDeserializer<?> findTreeNodeDeserializer(JavaType type, DeserializationConfig config,
                BeanDescription.Supplier beanDesc)
        {
            return new NodeDeserializer(JsonNodeDeserializer.getDeserializer(type.getRawClass()));
        }

        @Override
        public boolean hasDeserializerFor(DeserializationConfig config, Class<?> type) {
            return type == Tag.class;
        }
    }

    private static final class DeserializerModifier extends ValueDeserializerModifier
    {
        private static final long serialVersionUID = 1L;

        @Override
        public ValueDeserializer<?> modifyDeserializer(DeserializationConfig config,
                BeanDescription.Supplier beanDesc, ValueDeserializer<?> deserializer)
        {
            final Class<?> type = beanDesc.getBeanClass();
            if (deserializer instanceof UntypedObjectDeserializer untyped) {
                return new ObjectDeserializer(untyped);
            }
            if (deserializer.getClass() == StringDeserializer.class) {
                return new TextDeserializer();
            }
            if (deserializer.logicalType() == LogicalType.DateTime) {
                return new TemporalDeserializer(deserializer);
            }
            return deserializer;
        }
    }

    private static final class SerializerModifier extends ValueSerializerModifier
    {
        private static final long serialVersionUID = 1L;

        @Override
        public ValueSerializer<?> modifySerializer(SerializationConfig config,
                BeanDescription.Supplier beanDesc, ValueSerializer<?> serializer)
        {
            return (TemporalSerializer.handles(beanDesc.getBeanClass())
                    && serializer.getClass().getName().startsWith("tools.jackson."))
                    ? new TemporalSerializer(serializer) : serializer;
        }
    }

    /**
     * A tagged null ({@code .None}) is an embedded {@link Tag}, which most
     * deserializers do not expect. For a polymorphic type the tag is a
     * subtype without properties; for the others the tag means nothing and
     * the value is null.
     */
    private static final class TaggedNulls extends DeserializationProblemHandler implements Serializable
    {
        private static final long serialVersionUID = 1L;

        private static boolean isTaggedNull(JsonParser p) throws JacksonException {
            return p.currentToken() == JsonToken.VALUE_EMBEDDED_OBJECT
                && p.getEmbeddedObject() instanceof Tag<?> tag && isOfNull(tag);
        }

        @Override
        public Object handleUnexpectedToken(DeserializationContext ctxt, JavaType type, JsonToken t,
                JsonParser p, String message) throws JacksonException
        {
            if (!isTaggedNull(p)) {
                return NOT_HANDLED;
            }
            if (!type.isPrimitive()) {
                return null;
            }
            return ctxt.isEnabled(DeserializationFeature.FAIL_ON_NULL_FOR_PRIMITIVES)
                    ? NOT_HANDLED : ClassUtil.defaultValue(type.getRawClass());
        }

        @Override
        public Object handleWeirdNativeValue(DeserializationContext ctxt, JavaType type, Object value,
                JsonParser p) throws JacksonException
        {
            if (!isTaggedNull(p)) {
                return NOT_HANDLED;
            }
            if (ctxt.findTypeDeserializer(type) == null) {
                return null;
            }
            final TokenBuffer buffer = ctxt.bufferForInputBuffering(p);
            buffer.writeStartObject();
            buffer.writeEndObject();
            final JsonParser empty = buffer.asParser(ctxt, p);
            empty.nextToken();
            return ctxt.findContextualValueDeserializer(type, null).deserialize(empty, ctxt);
        }
    }
}
