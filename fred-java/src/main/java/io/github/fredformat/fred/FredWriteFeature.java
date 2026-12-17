package io.github.fredformat.fred;

import tools.jackson.core.FormatFeature;

/** Options of the FRED generators. */
public enum FredWriteFeature implements FormatFeature
{
    /**
     * Writes object keys without quotes when they are FRED identifiers:
     * {@code {name: "Rex"}}. Disabled by default, so a document without
     * FRED values is also JSON.
     */
    BARE_KEYS(false);

    private final boolean defaultState;

    FredWriteFeature(boolean defaultState) {
        this.defaultState = defaultState;
    }

    static int collectDefaults() {
        int flags = 0;
        for (FredWriteFeature feature : values()) {
            if (feature.defaultState) {
                flags |= feature.getMask();
            }
        }
        return flags;
    }

    @Override
    public boolean enabledByDefault() { return defaultState; }

    @Override
    public boolean enabledIn(int flags) { return (flags & getMask()) != 0; }

    @Override
    public int getMask() { return 1 << ordinal(); }
}
