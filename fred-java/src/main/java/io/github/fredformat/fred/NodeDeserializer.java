package io.github.fredformat.fred;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.ValueDeserializer;
import tools.jackson.databind.cfg.JsonNodeFeature;
import tools.jackson.databind.deser.jackson.JsonNodeDeserializer;
import tools.jackson.databind.deser.std.DelegatingDeserializer;
import tools.jackson.databind.jsontype.TypeDeserializer;
import tools.jackson.databind.node.ArrayNode;
import tools.jackson.databind.node.ObjectNode;

/**
 * Reads trees. A tagged value is a {@code POJONode} with a {@link Tag}, whose
 * value is a {@code JsonNode}. Jackson's own deserializer builds the scalars.
 */
final class NodeDeserializer extends DelegatingDeserializer
{
    private static final ValueDeserializer<?> SCALARS = JsonNodeDeserializer.getDeserializer(JsonNode.class);

    NodeDeserializer(ValueDeserializer<?> delegatee) {
        super(delegatee);
    }

    @Override
    protected ValueDeserializer<?> newDelegatingInstance(ValueDeserializer<?> delegatee) {
        return new NodeDeserializer(delegatee);
    }

    @Override
    public Object deserialize(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final JsonToken t = p.currentToken();
        final Class<?> type = handledType();
        if (type == JsonNode.class) {
            return tagged(p, ctxt);
        }
        if (t == JsonToken.START_OBJECT && type == ObjectNode.class) {
            return object(p, ctxt);
        }
        if (t == JsonToken.START_ARRAY && type == ArrayNode.class) {
            return array(p, ctxt);
        }
        return super.deserialize(p, ctxt);
    }

    @Override
    public Object deserializeWithType(JsonParser p, DeserializationContext ctxt, TypeDeserializer types)
        throws JacksonException
    {
        return deserialize(p, ctxt);
    }

    private JsonNode tagged(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final Object tags = p.getTypeId();
        final JsonNode node = node(p, ctxt);
        final Object value = (tags == null) ? node : ObjectDeserializer.wrap(tags, node);
        return (value == node) ? node : ctxt.getNodeFactory().pojoNode(value);
    }

    private JsonNode node(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final JsonToken t = p.currentToken();
        if (t == JsonToken.START_OBJECT) {
            return object(p, ctxt);
        }
        if (t == JsonToken.START_ARRAY) {
            return array(p, ctxt);
        }
        if (t == JsonToken.VALUE_NULL) {
            return ctxt.getNodeFactory().nullNode();
        }
        return (JsonNode) SCALARS.deserialize(p, ctxt);
    }

    private ObjectNode object(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final ObjectNode result = ctxt.getNodeFactory().objectNode();
        final boolean skipNulls = !ctxt.isEnabled(JsonNodeFeature.READ_NULL_PROPERTIES);
        for (String name; (name = p.nextName()) != null; ) {
            p.nextToken();
            final JsonNode value = tagged(p, ctxt);
            if (skipNulls && value.isNull()) {
                continue;
            }
            if (result.replace(name, value) != null
                    && ctxt.isEnabled(DeserializationFeature.FAIL_ON_READING_DUP_TREE_KEY)) {
                ctxt.reportInputMismatch(this, "Duplicate property \"%s\" for `ObjectNode`", name);
            }
        }
        return result;
    }

    private ArrayNode array(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final ArrayNode result = ctxt.getNodeFactory().arrayNode();
        while (p.nextToken() != JsonToken.END_ARRAY) {
            result.add(tagged(p, ctxt));
        }
        return result;
    }
}
