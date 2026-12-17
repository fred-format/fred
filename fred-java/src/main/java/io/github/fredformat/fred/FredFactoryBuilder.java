package io.github.fredformat.fred;

import tools.jackson.core.ErrorReportConfiguration;
import tools.jackson.core.StreamReadConstraints;
import tools.jackson.core.StreamWriteConstraints;
import tools.jackson.core.base.DecorableTSFactory.DecorableTSFBuilder;

/** Builder of {@link FredFactory}; see {@link FredFactory#builder()}. */
public final class FredFactoryBuilder extends DecorableTSFBuilder<FredFactory, FredFactoryBuilder>
{
    FredFactoryBuilder() {
        super(StreamReadConstraints.defaults(), StreamWriteConstraints.defaults(),
                ErrorReportConfiguration.defaults(),
                0, FredWriteFeature.collectDefaults());
    }

    FredFactoryBuilder(FredFactory base) {
        super(base);
    }

    public FredFactoryBuilder enable(FredWriteFeature feature) {
        _formatWriteFeatures |= feature.getMask();
        return this;
    }

    public FredFactoryBuilder disable(FredWriteFeature feature) {
        _formatWriteFeatures &= ~feature.getMask();
        return this;
    }

    public FredFactoryBuilder configure(FredWriteFeature feature, boolean state) {
        return state ? enable(feature) : disable(feature);
    }

    @Override
    public FredFactory build() {
        return new FredFactory(this);
    }
}
