package io.github.fredformat.fred;

import java.time.DateTimeException;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.OffsetDateTime;
import java.time.ZoneOffset;
import java.time.temporal.Temporal;

/**
 * FRED dates and times (ADR 0007) as {@code java.time} values. A valid FRED
 * date that {@code java.time} cannot hold is an error, never rounded: second
 * 60, more than nine fraction digits, offsets beyond 18 hours.
 */
final class Temporals
{
    private Temporals() { }

    /** Whether the text can only be a date or a time, not a number. */
    static boolean isTemporal(String text) {
        return (text.length() > 4 && text.charAt(4) == '-' && digits(text, 0, 4))
            || (text.length() > 2 && text.charAt(2) == ':' && digits(text, 0, 2));
    }

    /** @throws DateTimeException if the text is not a date or time, or cannot be held. */
    static Temporal parse(String text) {
        if (text.charAt(2) == ':') {
            return time(text, 0, text.length());
        }
        if (text.length() < 10 || text.charAt(7) != '-'
                || !digits(text, 5, 7) || !digits(text, 8, 10)) {
            throw new DateTimeException("expected YYYY-MM-DD");
        }
        LocalDate date = LocalDate.of(number(text, 0, 4), number(text, 5, 7), number(text, 8, 10));
        if (text.length() == 10) {
            return date;
        }
        if ((text.charAt(10) | 0x20) != 't') {
            throw new DateTimeException("expected 'T' between the date and the time");
        }
        int end = text.length();
        ZoneOffset offset = null;
        if ((text.charAt(end - 1) | 0x20) == 'z') {
            --end;
            offset = ZoneOffset.UTC;
        } else if (end >= 17 && (text.charAt(end - 6) == '+' || text.charAt(end - 6) == '-')) {
            end -= 6;
            offset = offset(text, end);
        }
        LocalTime time = time(text, 11, end);
        return (offset == null) ? LocalDateTime.of(date, time) : OffsetDateTime.of(date, time, offset);
    }

    private static LocalTime time(String text, int start, int end) {
        if (end - start < 8 || text.charAt(start + 2) != ':' || text.charAt(start + 5) != ':'
                || !digits(text, start, start + 2) || !digits(text, start + 3, start + 5)
                || !digits(text, start + 6, start + 8)) {
            throw new DateTimeException("expected HH:MM:SS");
        }
        int nanos = 0;
        if (end > start + 8) {
            int digits = end - (start + 9);
            if (text.charAt(start + 8) != '.' || digits == 0 || !digits(text, start + 9, end)) {
                throw new DateTimeException("invalid fraction of a second");
            }
            for (; digits > 9; --digits) { // zeros change nothing
                if (text.charAt(start + 8 + digits) != '0') {
                    throw new DateTimeException("java.time holds at most 9 digits in the fraction of a second");
                }
            }
            nanos = number(text, start + 9, start + 9 + digits);
            for (; digits < 9; ++digits) {
                nanos *= 10;
            }
        }
        int hour = number(text, start, start + 2);
        int minute = number(text, start + 3, start + 5);
        int second = number(text, start + 6, start + 8);
        if (second == 60) {
            throw new DateTimeException("java.time cannot hold the leap second 60");
        }
        return LocalTime.of(hour, minute, second, nanos);
    }

    private static ZoneOffset offset(String text, int start) {
        if (text.charAt(start + 3) != ':' || !digits(text, start + 1, start + 3)
                || !digits(text, start + 4, start + 6)) {
            throw new DateTimeException("invalid offset");
        }
        int hours = number(text, start + 1, start + 3);
        int minutes = number(text, start + 4, start + 6);
        if (hours > 23 || minutes > 59) {
            throw new DateTimeException("invalid offset");
        }
        int seconds = (hours * 60 + minutes) * 60;
        if (seconds > 18 * 3600) {
            throw new DateTimeException("java.time cannot hold an offset beyond 18 hours");
        }
        return ZoneOffset.ofTotalSeconds(text.charAt(start) == '-' ? -seconds : seconds);
    }

    private static boolean digits(String text, int start, int end) {
        for (int i = start; i < end; ++i) {
            if (!FredChars.isDigit(text.charAt(i))) {
                return false;
            }
        }
        return true;
    }

    private static int number(String text, int start, int end) {
        int n = 0;
        for (int i = start; i < end; ++i) {
            n = n * 10 + (text.charAt(i) - '0');
        }
        return n;
    }

    /**
     * The FRED literal of a date or time.
     *
     * @throws DateTimeException if FRED cannot write it
     */
    static String format(Object value) {
        if (value instanceof LocalDate date) {
            if (date.getYear() < 0 || date.getYear() > 9999) {
                throw new DateTimeException("FRED dates have years 0000 to 9999: " + date);
            }
            return date.toString();
        }
        if (value instanceof LocalTime time) {
            return time(time);
        }
        if (value instanceof LocalDateTime dateTime) {
            return format(dateTime.toLocalDate()) + 'T' + time(dateTime.toLocalTime());
        }
        OffsetDateTime dateTime = (OffsetDateTime) value;
        if (dateTime.getOffset().getTotalSeconds() % 60 != 0) {
            throw new DateTimeException("FRED has no offset with seconds: " + dateTime);
        }
        return format(dateTime.toLocalDateTime()) + dateTime.getOffset().getId();
    }

    static boolean isWritable(Object value) {
        return value != null && isWritableType(value.getClass());
    }

    static boolean isWritableType(Class<?> type) {
        return type == LocalDate.class || type == LocalTime.class
            || type == LocalDateTime.class || type == OffsetDateTime.class;
    }

    /** {@code LocalTime.toString()} omits the seconds when they are zero. */
    private static String time(LocalTime time) {
        String text = time.toString();
        return (text.length() == 5) ? text + ":00" : text;
    }
}
