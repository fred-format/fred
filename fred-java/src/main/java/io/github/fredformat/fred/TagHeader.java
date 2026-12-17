package io.github.fredformat.fred;

import java.util.Map;

/**
 * The tags of a value, without the value. It is the native type id of
 * {@link FredParser} and of the FRED generators: {@code toString()} is the
 * name of the outermost tag, which is what databind compares with the names
 * of {@code @JsonSubTypes}.
 */
public final class TagHeader
{
    private final String name;
    private final Map<String, Object> meta;
    /** The next tag, in {@code a b 1}; set while the tags are read. */
    private TagHeader inner;
    /** The value is null, and the token holds the whole {@link Tag}. */
    private boolean ofNull;

    TagHeader(String name, Map<String, Object> meta) {
        this.name = name;
        this.meta = (meta == null) ? Map.of() : meta;
    }

    public String name() { return name; }

    public Map<String, Object> meta() { return meta; }

    /** The tag of the tagged value, as {@code b} in {@code a b 1}, or null. */
    public TagHeader inner() { return inner; }

    void setInner(TagHeader tag) { inner = tag; }

    boolean isOfNull() { return ofNull; }

    void setOfNull() { ofNull = true; }

    /**
     * The tag {@code tag}, without its value. Given to
     * {@code JsonGenerator.writeTypeId()}, it tags the next value written.
     */
    public static TagHeader of(Tag<?> tag) {
        return new TagHeader(tag.name(), tag.meta());
    }

    /** Puts these tags on a value. */
    Tag<Object> wrap(Object value) {
        return new Tag<>(name, meta, (inner == null) ? value : inner.wrap(value));
    }

    @Override
    public String toString() { return name; }
}
