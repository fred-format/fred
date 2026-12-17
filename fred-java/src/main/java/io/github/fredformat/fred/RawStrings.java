package io.github.fredformat.fred;

/** The multiline form of raw strings (ADR 0009). */
final class RawStrings
{
    private RawStrings() { }

    /**
     * Removes the first line break and the indentation of the closing fence.
     *
     * @param body the content between the fences, with at least one line
     *   break; CRLF already replaced with LF
     */
    static String dedent(String body) {
        if (body.charAt(0) != '\n') {
            throw new IllegalArgumentException(
                    "a raw string with line breaks must start with one after the fence");
        }
        final int last = body.lastIndexOf('\n');
        final String indent = body.substring(last + 1);
        if (!isBlank(body, last + 1, body.length())) {
            throw new IllegalArgumentException(
                    "the closing fence of a multiline raw string must be on its own line");
        }
        final StringBuilder sb = new StringBuilder(body.length());
        // With a single line break, there are no lines between the fences
        for (int start = 1; start <= last; ) {
            final int end = body.indexOf('\n', start);
            if (start > 1) {
                sb.append('\n');
            }
            if (body.startsWith(indent, start)) {
                sb.append(body, start + indent.length(), end);
            } else if (!isBlank(body, start, end)) {
                throw new IllegalArgumentException(
                        "raw string line not indented like the closing fence");
            }
            start = end + 1;
        }
        return sb.toString();
    }

    private static boolean isBlank(String text, int start, int end) {
        for (int i = start; i < end; ++i) {
            final char c = text.charAt(i);
            if (c != ' ' && c != '\t') {
                return false;
            }
        }
        return true;
    }
}
