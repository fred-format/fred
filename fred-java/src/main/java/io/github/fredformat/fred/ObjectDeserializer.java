package io.github.fredformat.fred;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.databind.BeanProperty;
import tools.jackson.databind.DeserializationContext;
import tools.jackson.databind.KeyDeserializer;
import tools.jackson.databind.ValueDeserializer;
import tools.jackson.databind.deser.jdk.UntypedObjectDeserializer;
import tools.jackson.databind.util.ClassUtil;

/** Reads any value for an {@code Object} target; a tagged one as a {@link Tag}. */
final class ObjectDeserializer extends UntypedObjectDeserializer
{
    ObjectDeserializer(UntypedObjectDeserializer base) {
        super(base, false);
    }

    private ObjectDeserializer(UntypedObjectDeserializer base, boolean nonMerging) {
        super(base, nonMerging);
    }

    private ObjectDeserializer(UntypedObjectDeserializer base, KeyDeserializer keys) {
        super(base, keys);
    }

    /** As the base class, which would return an instance of itself. */
    @Override
    public ValueDeserializer<?> createContextual(DeserializationContext ctxt, BeanProperty property) {
        final boolean preventMerge = (property == null)
                && Boolean.FALSE.equals(ctxt.getConfig().getDefaultMergeable(Object.class));
        ObjectDeserializer result = (preventMerge == _nonMerging) ? this : new ObjectDeserializer(this, preventMerge);
        final KeyDeserializer keys = ctxt.findKeyDeserializer(ctxt.constructType(Object.class), property);
        if (keys != null && !ClassUtil.isJacksonStdImpl(keys)) {
            result = new ObjectDeserializer(result, keys);
        }
        return result;
    }

    // Called by the base class for each item and member
    @Override
    public Object deserialize(JsonParser p, DeserializationContext ctxt) throws JacksonException {
        final Object tags = p.getTypeId(); // lost when the parser moves
        final Object value = super.deserialize(p, ctxt);
        return (tags == null) ? value : wrap(tags, value);
    }

    static Object wrap(Object tags, Object value) {
        // A tagged null holds its tags
        return (tags instanceof TagHeader header && !header.isOfNull()) ? header.wrap(value) : value;
    }
}
