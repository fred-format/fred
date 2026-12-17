package io.github.fredformat.fred;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonGenerator;
import tools.jackson.databind.SerializationContext;
import tools.jackson.databind.jsontype.TypeSerializer;
import tools.jackson.databind.ser.std.StdSerializer;

final class TagSerializer extends StdSerializer<Tag<?>>
{
    TagSerializer() {
        super(Tag.class);
    }

    @Override
    public void serialize(Tag<?> tag, JsonGenerator gen, SerializationContext ctxt) throws JacksonException {
        if (!(gen.streamWriteContext() instanceof FredWriteContext)) {
            gen.writeEmbeddedObject(tag); // an error, except in a TokenBuffer
        } else if (tag.value() == null) {
            FredOutput.nullary(gen, tag);
        } else {
            gen.writeTypeId(TagHeader.of(tag));
            ctxt.writeValue(gen, tag.value());
        }
    }

    @Override
    public void serializeWithType(Tag<?> tag, JsonGenerator gen, SerializationContext ctxt, TypeSerializer types)
        throws JacksonException
    {
        serialize(tag, gen, ctxt);
    }
}
