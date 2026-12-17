package io.github.fredformat.fred;

/**
 * Character classes of {@code spec/grammar.lark}, over UTF-16 code units.
 * Surrogates need no special case: every character above U+FFFF may appear
 * in a name.
 */
final class FredChars
{
    private static final int START = 1;
    private static final int NAME = 2;
    private static final int DELIMITER = 4;
    /** Delimiters that end a number: not {@code :}, which may belong to a time. */
    private static final int NUMBER_END = 8;

    private static final byte[] ASCII = new byte[128];
    static {
        String letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        mark(letters + "@_", START | NAME);
        mark("0123456789+-.#$!?&|<>~%^", NAME);
        mark(" \t\n\r,{}[]/()=*", DELIMITER | NUMBER_END);
        mark(":", DELIMITER);
    }

    private FredChars() { }

    private static void mark(String chars, int flags) {
        for (int i = 0; i < chars.length(); ++i) {
            ASCII[chars.charAt(i)] |= (byte) flags;
        }
    }

    /** Unicode White_Space, C1 controls, U+200B and U+FEFF (ADR 0003). */
    private static boolean isExcluded(int c) {
        return c <= 0xA0 || (c >= 0x1680
            && (c == 0x1680 || (c >= 0x2000 && c <= 0x200B)
                || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F
                || c == 0x3000 || c == 0xFEFF));
    }

    static boolean isNameStart(int c) {
        return (c < 128) ? (c >= 0 && (ASCII[c] & START) != 0) : !isExcluded(c);
    }

    static boolean isNameChar(int c) {
        return (c < 128) ? (c >= 0 && (ASCII[c] & NAME) != 0) : !isExcluded(c);
    }

    /** Whether a keyword or a date may end before {@code c}, -1 at the end of the input. */
    static boolean isDelimiter(int c) {
        return (c < 128) && (c < 0 || (ASCII[c] & DELIMITER) != 0);
    }

    /** Like {@link #isDelimiter}, without the colon. */
    static boolean endsNumber(int c) {
        return (c < 128) && (c < 0 || (ASCII[c] & NUMBER_END) != 0);
    }

    static boolean isDigit(int c) {
        return c >= '0' && c <= '9';
    }

    static boolean isKeyword(String text) {
        return switch (text) {
        case "true", "false", "null", "inf", "nan" -> true;
        default -> false;
        };
    }

    /** Whether {@code text} can be written as an unquoted key or a tag name. */
    static boolean isName(String text) {
        final int len = text.length();
        if (len == 0 || !isNameStart(text.charAt(0)) || isKeyword(text)) {
            return false;
        }
        for (int i = 0; i < len; ++i) {
            final char c = text.charAt(i);
            if (!isNameChar(c)) {
                return false;
            }
            if (Character.isSurrogate(c)) {
                if (!Character.isHighSurrogate(c) || i + 1 == len
                        || !Character.isLowSurrogate(text.charAt(i + 1))) {
                    return false;
                }
                ++i;
            }
        }
        return true;
    }
}
