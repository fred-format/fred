//! FRED types that JSON lacks: dates and times (ADR 0007), bytes (ADR 0007)
//! and the metadata of tagged values (ADR 0005). The tape and the value
//! types hold them as their own variants, never as JSON objects.

/// A calendar date, proleptic Gregorian, `0000-01-01` to `9999-12-31`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Date {
    /// 0 to 9999
    pub year: u16,
    /// 1 to 12
    pub month: u8,
    /// 1 to the last day of the month
    pub day: u8,
}

/// A time of day without offset. Fractions beyond nanoseconds are truncated.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Time {
    /// 0 to 23
    pub hour: u8,
    /// 0 to 59
    pub minute: u8,
    /// 0 to 60 (60 is a leap second)
    pub second: u8,
    /// 0 to 999 999 999
    pub nanosecond: u32,
}

/// A date and a time, local or with an offset from UTC.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct DateTime {
    /// The date
    pub date: Date,
    /// The time of day
    pub time: Time,
    /// Offset in minutes; `None` for a local date-time. `Z` and `-00:00`
    /// are `Some(0)`.
    pub offset: Option<i16>,
}

/// The metadata of a tagged value: an object that is usually absent, so it
/// takes one pointer and allocates nothing when empty.
#[derive(Debug, Clone, PartialEq, Default)]
pub struct Meta<O>(Option<Box<O>>);

impl<O> Meta<O> {
    /// No metadata.
    #[must_use]
    pub const fn empty() -> Self {
        Self(None)
    }
    /// Metadata from an object; an empty object gives no metadata.
    #[must_use]
    pub fn new(object: O) -> Self
    where
        O: MetaObject,
    {
        if object.is_empty_object() {
            Self(None)
        } else {
            Self(Some(Box::new(object)))
        }
    }
    /// Whether there is no metadata.
    #[must_use]
    pub const fn is_empty(&self) -> bool {
        self.0.is_none()
    }
    /// The metadata object, if any.
    #[must_use]
    pub fn as_object(&self) -> Option<&O> {
        self.0.as_deref()
    }
}

/// An object that can be the metadata of a tag.
pub trait MetaObject {
    /// Whether the object has no members.
    fn is_empty_object(&self) -> bool;
}

/// A tagged value: a name, metadata and a value (ADR 0005).
#[derive(Debug, Clone, PartialEq)]
pub struct Tagged<S, O, V> {
    /// The tag name
    pub name: S,
    /// The metadata
    pub meta: Meta<O>,
    /// The tagged value
    pub value: V,
}

impl<K, V, S> MetaObject for halfbrown::HashMap<K, V, S> {
    fn is_empty_object(&self) -> bool {
        self.is_empty()
    }
}

/// An integer beyond 64 bits (128 with the `128bit` feature), as written in
/// the document: decimal, or with a base prefix, and maybe with digit
/// separators (ADR 0014). `S` is the text: borrowed in the tape, owned in
/// `OwnedValue`.
///
/// Two of them are equal when they are the same number, however written.
#[derive(Debug, Clone, Copy)]
pub struct BigInt<S>(S);

impl<S: AsRef<str>> BigInt<S> {
    /// An integer from its FRED literal (`-1_000`, `0xff`), or `None` when
    /// `literal` is not one. Its size is not checked: a small integer is
    /// better held as a static node, which is never equal to a `BigInt`.
    #[must_use]
    pub fn new(literal: S) -> Option<Self> {
        is_integer_literal(literal.as_ref()).then_some(Self(literal))
    }

    /// The literal, as written.
    #[must_use]
    pub fn as_str(&self) -> &str {
        self.0.as_ref()
    }

    /// The number.
    #[cfg(feature = "num-bigint")]
    #[must_use]
    pub fn to_num(&self) -> num_bigint::BigInt {
        let (negative, radix, digits) = integer_parts(self.as_str());
        let digits: Vec<u8> = digits.bytes().filter(|&b| b != b'_').collect();
        let n = num_bigint::BigInt::parse_bytes(&digits, radix).unwrap_or_default();
        if negative { -n } else { n }
    }

    /// The same integer over another kind of text.
    pub(crate) fn map<T>(self, f: impl FnOnce(S) -> T) -> BigInt<T> {
        BigInt(f(self.0))
    }

    /// The sign and the magnitude, in base 2^32 from the lowest digit and
    /// without leading zeros. Zero is never negative.
    fn value(&self) -> (bool, Vec<u32>) {
        let (negative, radix, digits) = integer_parts(self.as_str());
        let mut magnitude: Vec<u32> = Vec::new();
        for digit in digits.chars().filter_map(|c| c.to_digit(radix)) {
            let mut carry = u64::from(digit);
            for limb in &mut magnitude {
                carry += u64::from(*limb) * u64::from(radix);
                #[allow(clippy::cast_possible_truncation)]
                {
                    *limb = carry as u32;
                }
                carry >>= 32;
            }
            if let Ok(carry @ 1..) = u32::try_from(carry) {
                magnitude.push(carry);
            }
        }
        (negative && !magnitude.is_empty(), magnitude)
    }
}

impl<S: AsRef<str>, T: AsRef<str>> PartialEq<BigInt<T>> for BigInt<S> {
    fn eq(&self, other: &BigInt<T>) -> bool {
        self.as_str() == other.as_str() || self.value() == other.value()
    }
}

impl<S: AsRef<str>> Eq for BigInt<S> {}

impl<S: AsRef<str>> std::fmt::Display for BigInt<S> {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(self.as_str())
    }
}

#[cfg(feature = "num-bigint")]
impl From<&num_bigint::BigInt> for BigInt<Box<str>> {
    fn from(n: &num_bigint::BigInt) -> Self {
        Self(n.to_string().into())
    }
}

/// The sign, the base and the digits (with separators) of an integer literal.
fn integer_parts(literal: &str) -> (bool, u32, &str) {
    if let Some(digits) = literal.strip_prefix('-') {
        return (true, 10, digits);
    }
    for (prefix, radix) in [("0x", 16), ("0o", 8), ("0b", 2)] {
        if let Some(digits) = literal.strip_prefix(prefix) {
            return (false, radix, digits);
        }
    }
    (false, 10, literal)
}

/// Whether `literal` is an integer of ADR 0011, of any size.
fn is_integer_literal(literal: &str) -> bool {
    let (_, radix, digits) = integer_parts(literal);
    let leading_zero = radix == 10 && digits.len() > 1 && digits.starts_with('0');
    !leading_zero
        && digits
            .split('_')
            .all(|group| !group.is_empty() && group.chars().all(|c| c.is_digit(radix)))
}

impl std::fmt::Display for Date {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "{:04}-{:02}-{:02}", self.year, self.month, self.day)
    }
}

impl std::fmt::Display for Time {
    /// RFC 3339, with the fraction only when it is not zero and without
    /// trailing zeros.
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "{:02}:{:02}:{:02}", self.hour, self.minute, self.second)?;
        if self.nanosecond != 0 {
            let digits = format!("{:09}", self.nanosecond);
            write!(f, ".{}", digits.trim_end_matches('0'))?;
        }
        Ok(())
    }
}

impl std::fmt::Display for DateTime {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "{}T{}", self.date, self.time)?;
        match self.offset {
            None => Ok(()),
            Some(0) => write!(f, "Z"),
            Some(minutes) => {
                let sign = if minutes < 0 { '-' } else { '+' };
                let minutes = minutes.unsigned_abs();
                write!(f, "{sign}{:02}:{:02}", minutes / 60, minutes % 60)
            }
        }
    }
}

const BASE64: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/// Base64 (RFC 4648, standard alphabet, with padding) of `bytes`.
#[must_use]
pub fn base64_encode(bytes: &[u8]) -> String {
    let mut out = String::with_capacity(bytes.len().div_ceil(3) * 4);
    for chunk in bytes.chunks(3) {
        let b = [
            chunk[0],
            *chunk.get(1).unwrap_or(&0),
            *chunk.get(2).unwrap_or(&0),
        ];
        let n = (u32::from(b[0]) << 16) | (u32::from(b[1]) << 8) | u32::from(b[2]);
        for i in 0..4 {
            if i <= chunk.len() {
                out.push(char::from(BASE64[(n >> (18 - 6 * i)) as usize & 63]));
            } else {
                out.push('=');
            }
        }
    }
    out
}

impl<O> Meta<O> {
    /// Metadata from a boxed object; an empty object gives no metadata.
    #[must_use]
    pub fn from_box(object: Box<O>) -> Self
    where
        O: MetaObject,
    {
        if object.is_empty_object() {
            Self(None)
        } else {
            Self(Some(object))
        }
    }
}

/// A value type that can hold the FRED types, for the generic
/// [`crate::value::deserialize`].
pub trait FredValue<'de>: Sized {
    /// A date
    fn from_date(date: Date) -> Self;
    /// A time of day
    fn from_time(time: Time) -> Self;
    /// A date-time
    fn from_datetime(datetime: DateTime) -> Self;
    /// A byte string
    fn from_bytes(bytes: &'de [u8]) -> Self;
    /// An integer beyond 64 bits
    fn from_big_int(n: BigInt<&'de str>) -> Self;
    /// A tagged value; `meta` is an object value, if any
    fn tagged(name: &'de str, meta: Option<Self>, value: Self) -> Self;
}

impl<O> Meta<O> {
    /// Converts the metadata object, keeping its absence.
    pub fn map<P>(self, f: impl FnOnce(O) -> P) -> Meta<P> {
        Meta(self.0.map(|o| Box::new(f(*o))))
    }
}

/// Two ASCII digits at `s[at..at + 2]`.
fn two_digits(s: &[u8], at: usize) -> Option<u8> {
    match s.get(at..at + 2)? {
        [a @ b'0'..=b'9', b @ b'0'..=b'9'] => Some((a - b'0') * 10 + (b - b'0')),
        _ => None,
    }
}

fn is_leap_year(year: u16) -> bool {
    year.is_multiple_of(4) && (!year.is_multiple_of(100) || year.is_multiple_of(400))
}

/// `YYYY-MM-DD`, checked against the calendar.
fn parse_date(s: &[u8]) -> Option<Date> {
    let year = u16::from(two_digits(s, 0)?) * 100 + u16::from(two_digits(s, 2)?);
    if s.get(4) != Some(&b'-') || s.get(7) != Some(&b'-') {
        return None;
    }
    let month = two_digits(s, 5)?;
    let day = two_digits(s, 8)?;
    let days = match month {
        1 | 3 | 5 | 7 | 8 | 10 | 12 => 31,
        4 | 6 | 9 | 11 => 30,
        2 if is_leap_year(year) => 29,
        2 => 28,
        _ => return None,
    };
    (1..=days)
        .contains(&day)
        .then_some(Date { year, month, day })
}

/// `HH:MM:SS` with an optional fraction; returns the time and its length.
/// Fraction digits past the ninth are truncated, or an error with the
/// feature `exact-time` unless they are zeros.
fn parse_time(s: &[u8]) -> Option<(Time, usize)> {
    let hour = two_digits(s, 0)?;
    let minute = two_digits(s, 3)?;
    let second = two_digits(s, 6)?;
    if s.get(2) != Some(&b':') || s.get(5) != Some(&b':') {
        return None;
    }
    // Second 60 is a leap second (ADR 0007).
    if hour > 23 || minute > 59 || second > 60 {
        return None;
    }
    let mut len = 8;
    let mut nanosecond = 0;
    if s.get(len) == Some(&b'.') {
        len += 1;
        let digits = s[len..].iter().take_while(|c| c.is_ascii_digit()).count();
        if digits == 0 {
            return None;
        }
        for i in 0..9 {
            let digit = if i < digits { s[len + i] - b'0' } else { 0 };
            nanosecond = nanosecond * 10 + u32::from(digit);
        }
        if cfg!(feature = "exact-time") && s[len..len + digits].iter().skip(9).any(|&c| c != b'0') {
            return None;
        }
        len += digits;
    }
    let time = Time {
        hour,
        minute,
        second,
        nanosecond,
    };
    Some((time, len))
}

/// `Z` or `±HH:MM`, in minutes; returns the offset and its length.
fn parse_offset(s: &[u8]) -> Option<(Option<i16>, usize)> {
    let sign = match s.first() {
        Some(b'Z' | b'z') => return Some((Some(0), 1)),
        Some(b'+') => 1,
        Some(b'-') => -1,
        _ => return Some((None, 0)),
    };
    let hour = two_digits(s, 1)?;
    let minute = two_digits(s, 4)?;
    if s.get(3) != Some(&b':') || hour > 23 || minute > 59 {
        return None;
    }
    Some((Some(sign * (i16::from(hour) * 60 + i16::from(minute))), 6))
}

/// A FRED temporal literal (ADR 0007) at the start of `s`: a date, a local
/// time, a local date-time or an offset date-time. Returns the node and the
/// length of the literal, which must be followed by whitespace, a structural
/// character, a comment or the end of `s`.
#[cold]
#[inline(never)]
pub(crate) fn parse_temporal(s: &[u8]) -> Option<(crate::Node<'static>, usize)> {
    use crate::Node;
    let (node, len) = if s.get(2) == Some(&b':') {
        let (time, len) = parse_time(s)?;
        (Node::Time(time), len)
    } else {
        let date = parse_date(s)?;
        if let Some(b'T' | b't') = s.get(10) {
            let (time, time_len) = parse_time(&s[11..])?;
            let (offset, offset_len) = parse_offset(&s[11 + time_len..])?;
            let datetime = DateTime { date, time, offset };
            (Node::DateTime(datetime), 11 + time_len + offset_len)
        } else {
            (Node::Date(date), 10)
        }
    };
    match s.get(len) {
        Some(&c) if crate::charutils::is_structural_or_whitespace(c) == 0 => None,
        _ => Some((node, len)),
    }
}

/// The value of a base64 character (RFC 4648 standard alphabet), or one of
/// the markers below.
const B64_SPACE: u8 = 64;
const B64_PAD: u8 = 65;
const B64_BAD: u8 = 66;
#[allow(clippy::cast_possible_truncation)] // i < 64
const BASE64_VALUES: [u8; 256] = {
    let mut t = [B64_BAD; 256];
    let mut i = 0;
    while i < 64 {
        t[BASE64[i] as usize] = i as u8;
        i += 1;
    }
    t[b' ' as usize] = B64_SPACE;
    t[b'\t' as usize] = B64_SPACE;
    t[b'\n' as usize] = B64_SPACE;
    t[b'\r' as usize] = B64_SPACE;
    t[b'=' as usize] = B64_PAD;
    t
};

/// Decodes the base64 text of `len` bytes at `src` into `dst` (ADR 0007):
/// JSON whitespace is ignored, padding is optional but must complete the
/// last group when present, and unused low bits are ignored. Returns the
/// number of bytes written.
///
/// # Safety
///
/// `src` must be valid for `len` reads and `dst` for `len` writes. They may
/// overlap if `dst <= src`: each byte is written after the input bytes it
/// comes from were read.
#[allow(clippy::cast_possible_truncation)] // takes the low byte on purpose
pub(crate) unsafe fn base64_decode(src: *const u8, len: usize, dst: *mut u8) -> Option<usize> {
    let mut out = 0;
    let mut acc: u32 = 0;
    let mut chars = 0usize;
    let mut padding = 0usize;
    for r in 0..len {
        match BASE64_VALUES[unsafe { src.add(r).read() } as usize] {
            B64_SPACE => {}
            B64_PAD => padding += 1,
            B64_BAD => return None,
            v => {
                if padding > 0 {
                    return None;
                }
                acc = (acc << 6) | u32::from(v);
                chars += 1;
                if chars.is_multiple_of(4) {
                    unsafe {
                        dst.add(out).write((acc >> 16) as u8);
                        dst.add(out + 1).write((acc >> 8) as u8);
                        dst.add(out + 2).write(acc as u8);
                    }
                    out += 3;
                    acc = 0;
                }
            }
        }
    }
    match (chars % 4, padding) {
        (0, 0) => {}
        (2, 0 | 2) => {
            unsafe { dst.add(out).write((acc >> 4) as u8) };
            out += 1;
        }
        (3, 0 | 1) => {
            unsafe {
                dst.add(out).write((acc >> 10) as u8);
                dst.add(out + 1).write((acc >> 2) as u8);
            }
            out += 2;
        }
        _ => return None,
    }
    Some(out)
}

/// Whether every control character inside a string of `input` is JSON
/// whitespace inside a bytes literal (`#"..."`, ADR 0007). Stage 1 rejects
/// any control character inside a string; this scalar pass runs only then.
/// It skips comments and raw strings like stage 1 does.
#[cold]
#[inline(never)]
pub(crate) fn control_chars_only_in_bytes(input: &[u8]) -> bool {
    let mut i = 0;
    while i < input.len() {
        match input[i] {
            b'"' => {
                // the `#` may also end a tag name: `x#"..."` is a string
                let bytes = i > 0
                    && input[i - 1] == b'#'
                    && (i == 1 || crate::stage2::ends_identifier(input[i - 2]));
                i += 1;
                while i < input.len() && input[i] != b'"' {
                    match input[i] {
                        b'\\' => i += 1,
                        b'\t' | b'\n' | b'\r' if bytes => {}
                        0..=0x1f => return false,
                        _ => {}
                    }
                    i += 1;
                }
            }
            b'/' if input.get(i + 1) == Some(&b'/') => {
                while i < input.len() && input[i] != b'\n' {
                    i += 1;
                }
            }
            // a lone `/`: stage 1 reports it with the same error
            b'/' => return false,
            // a raw string (ADR 0009): skip to its closing fence; stage 2
            // checks its content
            b'`' => {
                let fence = input[i..].iter().take_while(|&&c| c == b'`').count();
                i += fence;
                loop {
                    while i < input.len() && input[i] != b'`' {
                        i += 1;
                    }
                    let run = input[i..].iter().take_while(|&&c| c == b'`').count();
                    i += run;
                    if run == fence || i >= input.len() {
                        break;
                    }
                }
                continue;
            }
            _ => {}
        }
        i += 1;
    }
    true
}

/// The content lines of a multiline raw string (ADR 0009) whose `body`
/// follows the newline after the opening fence and ends before the closing
/// fence: `(start, len)` in `body`, without the indentation (the spaces and
/// tabs before the closing fence) and without the `\r` of a CRLF. `None`
/// when the closing fence is not alone on its line, a line does not start
/// with the indentation, or a line holds a control character other than tab.
pub(crate) fn dedent_raw(body: &[u8]) -> Option<Vec<(usize, usize)>> {
    let is_blank = |line: &[u8]| line.iter().all(|&c| c == b' ' || c == b'\t');
    let (lines, indent) = match body.iter().rposition(|&c| c == b'\n') {
        None => (None, body),
        Some(k) => (Some(&body[..k]), &body[k + 1..]),
    };
    if !is_blank(indent) {
        return None;
    }
    let mut out = Vec::new();
    let mut start = 0;
    for line in lines.into_iter().flat_map(|l| l.split(|&c| c == b'\n')) {
        let at = start;
        start += line.len() + 1;
        let line = line.strip_suffix(b"\r").unwrap_or(line);
        if line.iter().any(|&c| c < 0x20 && c != b'\t') {
            return None;
        }
        if line.starts_with(indent) {
            out.push((at + indent.len(), line.len() - indent.len()));
        } else if is_blank(line) {
            out.push((at, 0));
        } else {
            return None;
        }
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    // 128-bit integers make every node and value larger.
    #[cfg(not(feature = "128bit"))]
    #[test]
    fn sizes() {
        // The FRED variants must not grow the nodes and values.
        assert_eq!(std::mem::size_of::<crate::Node>(), 24);
        assert_eq!(std::mem::size_of::<crate::OwnedValue>(), 24);
        assert_eq!(std::mem::size_of::<crate::BorrowedValue>(), 24);
        assert_eq!(std::mem::size_of::<Meta<crate::owned::Object>>(), 8);
    }

    #[test]
    fn display() {
        let date = Date {
            year: 2024,
            month: 1,
            day: 5,
        };
        let time = Time {
            hour: 9,
            minute: 3,
            second: 7,
            nanosecond: 120_000_000,
        };
        assert_eq!(date.to_string(), "2024-01-05");
        assert_eq!(time.to_string(), "09:03:07.12");
        let whole = Time {
            nanosecond: 0,
            ..time
        };
        assert_eq!(whole.to_string(), "09:03:07");
        let dt = |offset| {
            DateTime {
                date,
                time: whole,
                offset,
            }
            .to_string()
        };
        assert_eq!(dt(None), "2024-01-05T09:03:07");
        assert_eq!(dt(Some(0)), "2024-01-05T09:03:07Z");
        assert_eq!(dt(Some(-210)), "2024-01-05T09:03:07-03:30");
        assert_eq!(dt(Some(330)), "2024-01-05T09:03:07+05:30");
    }

    #[test]
    fn base64() {
        for (bytes, text) in [
            (&b""[..], ""),
            (b"f", "Zg=="),
            (b"fo", "Zm8="),
            (b"foo", "Zm9v"),
            (b"foob", "Zm9vYg=="),
            (b"\xff\xfe", "//4="),
        ] {
            assert_eq!(base64_encode(bytes), text);
        }
    }

    #[test]
    fn empty_meta_is_none() {
        let meta = Meta::new(crate::owned::Object::default());
        assert!(meta.is_empty());
    }
}
