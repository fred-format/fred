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
    /// A tagged value; `meta` is an object value, if any
    fn tagged(name: &'de str, meta: Option<Self>, value: Self) -> Self;
}

impl<O> Meta<O> {
    /// Converts the metadata object, keeping its absence.
    pub fn map<P>(self, f: impl FnOnce(O) -> P) -> Meta<P> {
        Meta(self.0.map(|o| Box::new(f(*o))))
    }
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
