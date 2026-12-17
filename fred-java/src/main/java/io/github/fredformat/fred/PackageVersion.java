package io.github.fredformat.fred;

import tools.jackson.core.Version;
import tools.jackson.core.Versioned;
import tools.jackson.core.util.VersionUtil;

/** The version of this library, as Jackson components report it. */
public final class PackageVersion implements Versioned
{
    public static final Version VERSION = VersionUtil.parseVersion(
            "0.1.0", "io.github.fred-format", "fred-format");

    @Override
    public Version version() { return VERSION; }
}
