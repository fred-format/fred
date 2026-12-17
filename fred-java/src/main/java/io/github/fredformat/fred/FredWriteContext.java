package io.github.fredformat.fred;

import tools.jackson.core.json.DupDetector;
import tools.jackson.core.json.JsonWriteContext;

/**
 * The write context of Jackson's JSON generators, with one more state: after
 * a tag. The tag is written before the value, with the comma or colon that
 * the value needs, so the value itself must come without one.
 */
final class FredWriteContext extends JsonWriteContext
{
    /** The generators write no separator for a status they do not know. */
    static final int STATUS_AFTER_TAG = 6;

    private boolean afterTag;

    private FredWriteContext(int type, FredWriteContext parent, DupDetector dups, Object value) {
        super(type, parent, dups, value);
    }

    static FredWriteContext root(DupDetector dups) {
        return new FredWriteContext(TYPE_ROOT, null, dups, null);
    }

    /** The next value completes the one whose prefix has been written. */
    void expectTagged() { afterTag = true; }

    @Override
    public int writeValue() {
        if (afterTag) {
            afterTag = false;
            return STATUS_AFTER_TAG;
        }
        return super.writeValue();
    }

    @Override
    public JsonWriteContext createChildArrayContext(Object value) {
        return child(TYPE_ARRAY, value);
    }

    @Override
    public JsonWriteContext createChildObjectContext(Object value) {
        return child(TYPE_OBJECT, value);
    }

    private JsonWriteContext child(int type, Object value) {
        if (_child == null) {
            return _child = new FredWriteContext(type, this,
                    (_dups == null) ? null : _dups.child(), value);
        }
        FredWriteContext child = (FredWriteContext) _child;
        child.afterTag = false;
        return child.reset(type, value);
    }
}
