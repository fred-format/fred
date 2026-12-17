package io.github.fredformat.fred;

import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * A tagged value: {@code name (key=value) value}. FRED gives no tag a
 * meaning. A nullary tag, {@code .Name}, has the value {@code null}.
 *
 * @param name  the name of the tag, a FRED identifier
 * @param meta  the metadata, in the order of the document; empty if there is none
 * @param value the value
 * @param <T>   the type of the value
 */
public record Tag<T>(String name, Map<String, Object> meta, T value)
{
    public Tag {
        if (!FredChars.isName(name)) {
            throw new IllegalArgumentException("Not a valid FRED tag name: '" + name + "'");
        }
        meta = (meta == null || meta.isEmpty()) ? Map.of()
                : Collections.unmodifiableMap(new LinkedHashMap<>(meta));
    }

    /** A tag without metadata. */
    public Tag(String name, T value) {
        this(name, null, value);
    }
}
