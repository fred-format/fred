package io.github.fredformat.fred;

import java.io.Serializable;

import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonParser;
import tools.jackson.core.Version;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.JavaType;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.ObjectMapper;
import tools.jackson.databind.SerializationFeature;
import tools.jackson.databind.cfg.MapperBuilder;
import tools.jackson.databind.cfg.MapperBuilderState;
import tools.jackson.databind.node.POJONode;
import tools.jackson.databind.util.TokenBuffer;

/**
 * Reads and writes Java objects as FRED, with the API of Jackson's
 * {@link ObjectMapper}:
 *<pre>
 *   FredMapper mapper = FredMapper.shared();
 *   Dog dog = mapper.readValue("dog {name: \"Rex\" born: 2020-05-01}", Dog.class);
 *   String text = mapper.writeValueAsString(dog);
 *</pre>
 * Beyond {@code ObjectMapper}:
 *<ul>
 * <li>Dates are FRED dates, without quotes, unless {@code @JsonFormat} or a
 *   feature asks for another form. Read as {@code Object}, they are
 *   {@code java.time} values.</li>
 * <li>{@code byte[]} is written as {@code #"base64"}.</li>
 * <li>A tag is the type id of a polymorphic type: with
 *   {@code @JsonTypeInfo(use = NAME)}, {@code dog {...}} is the subtype
 *   {@code dog}. Read as {@code Object} or {@code JsonNode}, a tagged value
 *   is a {@link Tag}. Any other type ignores the tag.</li>
 *</ul>
 */
public final class FredMapper extends ObjectMapper
{
    private static final long serialVersionUID = 1L;

    public static final class Builder extends MapperBuilder<FredMapper, Builder>
    {
        Builder(FredFactory factory) {
            super(factory);
            addModule(new Databind());
        }

        Builder(StateImpl state) {
            super(state);
        }

        @Override
        public FredMapper build() { return new FredMapper(this); }

        @Override
        protected MapperBuilderState _saveState() { return new StateImpl(this); }

        public Builder enable(FredWriteFeature... features) {
            for (FredWriteFeature feature : features) {
                _formatWriteFeatures |= feature.getMask();
            }
            return this;
        }

        public Builder disable(FredWriteFeature... features) {
            for (FredWriteFeature feature : features) {
                _formatWriteFeatures &= ~feature.getMask();
            }
            return this;
        }

        public Builder configure(FredWriteFeature feature, boolean state) {
            return state ? enable(feature) : disable(feature);
        }

        private static final class StateImpl extends MapperBuilderState implements Serializable
        {
            private static final long serialVersionUID = 1L;

            StateImpl(Builder builder) { super(builder); }

            @Override
            protected Object readResolve() { return new Builder(this).build(); }
        }
    }

    public FredMapper() { this(new FredFactory()); }

    public FredMapper(FredFactory factory) { this(new Builder(factory)); }

    FredMapper(Builder builder) { super(builder); }

    public static Builder builder() { return new Builder(new FredFactory()); }

    public static Builder builder(FredFactory factory) { return new Builder(factory); }

    @SuppressWarnings("unchecked")
    @Override
    public Builder rebuild() { return new Builder((Builder.StateImpl) _savedBuilderState); }

    /** A mapper with the default configuration. */
    public static FredMapper shared() { return Shared.MAPPER; }

    @Override
    protected Object writeReplace() { return _savedBuilderState; }

    @Override
    protected Object readResolve() {
        throw new IllegalStateException("Should never deserialize `FredMapper` directly");
    }

    @Override
    public Version version() { return PackageVersion.VERSION; }

    @Override
    public FredFactory tokenStreamFactory() { return (FredFactory) _streamFactory; }

    public boolean isEnabled(FredWriteFeature feature) {
        return _serializationConfig.hasFormatFeature(feature);
    }

    /*
    /**********************************************************************
    /* Conversions: those of Jackson lose the tags
    /**********************************************************************
     */

    /**
     * The tokens of a tree; the tags in it are type ids again, as in a
     * document. {@code ObjectReader} does not have this, and gives each
     * {@link Tag} as one embedded value.
     */
    @Override
    public JsonParser treeAsTokens(JsonNode n) {
        return hasTags(n) ? createParser(document(n)) : super.treeAsTokens(n);
    }

    private static boolean hasTags(JsonNode n) {
        if (n instanceof POJONode pojo) {
            return pojo.getPojo() instanceof Tag;
        }
        if (n != null && n.isContainer()) {
            for (JsonNode item : n) {
                if (hasTags(item)) {
                    return true;
                }
            }
        }
        return false;
    }

    @SuppressWarnings("unchecked")
    @Override
    public <T extends JsonNode> T valueToTree(Object value) throws JacksonException {
        return (T) convertValue(value, JsonNode.class);
    }

    /** Writes a document and reads it: a {@code TokenBuffer} does not hold tags well. */
    @Override
    protected Object _convert(Object value, JavaType type) throws JacksonException {
        return (value instanceof TokenBuffer) ? super._convert(value, type)
                : readerFor(type).without(DeserializationFeature.UNWRAP_ROOT_VALUE).readValue(document(value));
    }

    private String document(Object value) throws JacksonException {
        return writer().without(SerializationFeature.WRAP_ROOT_VALUE).writeValueAsString(value);
    }

    private static final class Shared
    {
        static final FredMapper MAPPER = new FredMapper();
    }
}
