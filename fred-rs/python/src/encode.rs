//! `dumps`: the text `fred-py` writes in pure Python, for every option.
//!
//! There is no fallback as in `loads`: encoding twice would call the
//! `default` function of the user twice. Values that are rare or have
//! special rules go through the functions of `fred.encoder`.

use pyo3::exceptions::{PyRecursionError, PyTypeError, PyValueError};
use pyo3::sync::PyOnceLock;
use pyo3::types::{
    PyBool, PyBytes, PyDate, PyDateAccess, PyDateTime, PyDict, PyFloat, PyInt, PyList, PyString,
    PyTime, PyTimeAccess, PyTuple, PyTzInfo, PyTzInfoAccess,
};
use pyo3::{PyTypeInfo, ffi, intern, prelude::*};

use fred_format::fred::base64_encode;

use crate::decode::TAG;

/// Limit of nested containers, tags and `default` calls: the encoder is
/// recursive, and must not overflow the stack of a small thread.
const MAX_DEPTH: usize = 1024;

/// Functions of `fred.encoder`.
static SCALARSTR: PyOnceLock<Py<PyAny>> = PyOnceLock::new();
static IS_NAME: PyOnceLock<Py<PyAny>> = PyOnceLock::new();
static ENCODE: PyOnceLock<Py<PyAny>> = PyOnceLock::new();
static ENCODE_ASCII: PyOnceLock<Py<PyAny>> = PyOnceLock::new();

fn helper<'py>(
    cell: &'static PyOnceLock<Py<PyAny>>,
    py: Python<'py>,
    name: &str,
) -> PyResult<Bound<'py, PyAny>> {
    let f = cell.get_or_try_init(py, || {
        Ok::<_, PyErr>(py.import("fred.encoder")?.getattr(name)?.unbind())
    })?;
    Ok(f.bind(py).clone())
}

const ESCAPE: u8 = 1;
const ESCAPE_ASCII: u8 = 2;
const NOT_NAME: u8 = 4;
const NOT_NAME_START: u8 = 8;

/// What each byte needs: an escape in a string, without or with
/// `ensure_ascii`, and whether it can be in an identifier (ADR 0003; only
/// for ASCII, see `is_name`).
const CLASS: [u8; 256] = {
    let mut t = [0; 256];
    let mut i = 0;
    while i < 256 {
        let c = i as u8;
        if c < 0x20 || c == b'"' || c == b'\\' {
            t[i] |= ESCAPE | ESCAPE_ASCII;
        }
        if c >= 0x7f {
            t[i] |= ESCAPE_ASCII;
        }
        if c <= 0x20 || c == 0x7f {
            t[i] |= NOT_NAME;
        }
        if c.is_ascii_digit() {
            t[i] |= NOT_NAME_START;
        }
        i += 1;
    }
    let excluded = b"{}[]:,\"'/()=;*\\`";
    i = 0;
    while i < excluded.len() {
        t[excluded[i] as usize] |= NOT_NAME;
        i += 1;
    }
    let excluded = b"+-.#$!?&|<>~%^";
    i = 0;
    while i < excluded.len() {
        t[excluded[i] as usize] |= NOT_NAME_START;
        i += 1;
    }
    t
};

/// The UTF-8 of a string, with lone surrogates as `surrogatepass` writes.
fn utf8(s: &Bound<'_, PyString>) -> PyResult<Vec<u8>> {
    if let Ok(s) = s.to_str() {
        return Ok(s.as_bytes().to_vec());
    }
    s.call_method1("encode", ("utf-8", "surrogatepass"))?
        .extract()
}

struct Indent {
    unit: Vec<u8>,
    level: usize,
}

struct Encoder<'py> {
    py: Python<'py>,
    out: Vec<u8>,
    default: Bound<'py, PyAny>,
    indent: Option<Indent>,
    item_separator: Vec<u8>,
    key_separator: Vec<u8>,
    /// The containers being written, to detect circular references.
    parents: Option<Vec<*mut ffi::PyObject>>,
    depth: usize,
    ensure_ascii: bool,
    allow_nan: bool,
    sort_keys: bool,
    skipkeys: bool,
    bare_keys: bool,
}

type Pairs<'py> = Vec<(Bound<'py, PyAny>, Bound<'py, PyAny>)>;

impl<'py> Encoder<'py> {
    fn value(&mut self, o: &Bound<'py, PyAny>) -> PyResult<()> {
        if let Ok(s) = o.cast::<PyString>() {
            self.string(s)
        } else if o.is_none() {
            self.put(b"null")
        } else if let Ok(b) = o.cast::<PyBool>() {
            self.put(if b.is_true() { b"true" } else { b"false" })
        } else if let Ok(n) = o.cast::<PyInt>() {
            self.int(n)
        } else if let Ok(x) = o.cast::<PyFloat>() {
            self.float(x)
        } else if let Ok(list) = o.cast_exact::<PyList>() {
            self.nested(o, |e| e.array(list.iter().map(Ok), list.is_empty()))
        } else if let Ok(tuple) = o.cast_exact::<PyTuple>() {
            self.nested(o, |e| e.array(tuple.iter().map(Ok), tuple.is_empty()))
        } else if o.is_instance_of::<PyList>() || o.is_instance_of::<PyTuple>() {
            self.nested(o, |e| e.array(o.try_iter()?, !o.is_truthy()?))
        } else if o.is_instance_of::<PyDict>() {
            self.nested(o, |e| {
                let pairs = e.pairs(o, "keys", e.sort_keys)?;
                e.object(b"{", b"}", pairs, None)
            })
        } else {
            self.other(o)
        }
    }

    /// Tags, the scalars `fred.encoder` writes, and unknown types.
    #[inline(never)]
    fn other(&mut self, o: &Bound<'py, PyAny>) -> PyResult<()> {
        if o.is_instance(TAG.import(self.py, "fred.types", "Tag")?)? {
            return self.nested(o, |e| e.tag(o));
        }
        if let Some(text) = self.common_scalar(o)? {
            return self.put(text.as_bytes());
        }
        let text = helper(&SCALARSTR, self.py, "_scalarstr")?.call1((o, self.allow_nan))?;
        if !text.is_none() {
            return self.put(text.cast::<PyString>()?.to_str()?.as_bytes());
        }
        self.nested(o, |e| {
            let value = e.default.call1((o,))?;
            e.value(&value)
        })
    }

    /// What `_scalarstr` writes, for the cases that need no checks.
    fn common_scalar(&self, o: &Bound<'py, PyAny>) -> PyResult<Option<String>> {
        if let Ok(b) = o.cast_exact::<PyBytes>() {
            return Ok(Some(format!("#\"{}\"", base64_encode(b.as_bytes()))));
        }
        if let Ok(d) = o.cast_exact::<PyDateTime>() {
            let offset = match d.get_tzinfo() {
                None => "",
                Some(tz) if tz.is(PyTzInfo::utc(self.py)?) => "+00:00",
                Some(_) => return Ok(None),
            };
            return Ok(Some(format!("{}T{}{offset}", date(d), time(d))));
        }
        if let Ok(d) = o.cast_exact::<PyDate>() {
            return Ok(Some(date(d)));
        }
        match o.cast_exact::<PyTime>() {
            Ok(t) if t.get_tzinfo().is_none() => Ok(Some(time(t))),
            _ => Ok(None),
        }
    }

    fn put(&mut self, text: &[u8]) -> PyResult<()> {
        self.out.extend_from_slice(text);
        Ok(())
    }

    /// Writes `o` with `write`, one level deeper.
    fn nested(
        &mut self,
        o: &Bound<'py, PyAny>,
        write: impl FnOnce(&mut Self) -> PyResult<()>,
    ) -> PyResult<()> {
        if let Some(parents) = &mut self.parents {
            if parents.contains(&o.as_ptr()) {
                return Err(PyValueError::new_err("Circular reference detected"));
            }
            parents.push(o.as_ptr());
        }
        if self.depth == MAX_DEPTH {
            return Err(PyRecursionError::new_err(
                "maximum nesting depth exceeded while encoding a FRED value",
            ));
        }
        self.depth += 1;
        write(self)?;
        self.depth -= 1;
        if let Some(parents) = &mut self.parents {
            parents.pop();
        }
        Ok(())
    }

    /// Starts a container that has items.
    fn open(&mut self, bracket: &[u8]) {
        self.out.extend_from_slice(bracket);
        if let Some(indent) = &mut self.indent {
            indent.level += 1;
        }
        self.newline();
    }

    fn separate(&mut self) {
        self.out.extend_from_slice(&self.item_separator);
        self.newline();
    }

    fn close(&mut self, bracket: &[u8]) {
        if let Some(indent) = &mut self.indent {
            indent.level -= 1;
        }
        self.newline();
        self.out.extend_from_slice(bracket);
    }

    /// A new line at the current level, with `indent`.
    fn newline(&mut self) {
        if let Some(indent) = &self.indent {
            self.out.push(b'\n');
            for _ in 0..indent.level {
                self.out.extend_from_slice(&indent.unit);
            }
        }
    }

    fn array(
        &mut self,
        items: impl Iterator<Item = PyResult<Bound<'py, PyAny>>>,
        empty: bool,
    ) -> PyResult<()> {
        if empty {
            return self.put(b"[]");
        }
        self.open(b"[");
        for (i, item) in items.enumerate() {
            if i > 0 {
                self.separate();
            }
            self.value(&item?)?;
        }
        self.close(b"]");
        Ok(())
    }

    /// The members of a dict, or of the metadata of a tag. The keys are
    /// checked before any value is written, and the copy keeps `default`
    /// from changing the dict while it is read.
    fn pairs(&self, o: &Bound<'py, PyAny>, what: &str, sort: bool) -> PyResult<Pairs<'py>> {
        let mut pairs: Pairs<'py> = match o.cast_exact::<PyDict>() {
            Ok(dict) if !sort => dict.iter().collect(),
            _ => {
                let items = o.call_method0(intern!(self.py, "items"))?;
                let items = PyList::type_object(self.py).call1((items,))?;
                let items = items.cast::<PyList>()?;
                if sort {
                    items.sort()?;
                }
                items.iter().map(|i| i.extract()).collect::<PyResult<_>>()?
            }
        };
        let mut error = None;
        pairs.retain(|(key, _)| {
            if error.is_some() || key.is_instance_of::<PyString>() {
                return true;
            }
            if let Ok(x) = key.cast::<PyFloat>() {
                error = self.check_finite(x).err();
                return true;
            }
            // `bool` is an int
            let valid = key.is_instance_of::<PyInt>() || key.is_none();
            if !valid && !self.skipkeys {
                error = Some(key_error(what, key));
            }
            valid
        });
        error.map_or(Ok(pairs), Err)
    }

    /// An object, or the metadata of a tag, with its own `delimiter`.
    fn object(
        &mut self,
        open: &[u8],
        close: &[u8],
        pairs: Pairs<'py>,
        delimiter: Option<&[u8]>,
    ) -> PyResult<()> {
        if pairs.is_empty() {
            self.put(open)?;
            return self.put(close);
        }
        self.open(open);
        for (i, (key, value)) in pairs.iter().enumerate() {
            if i > 0 {
                self.separate();
            }
            self.key(key)?;
            match delimiter {
                Some(text) => self.out.extend_from_slice(text),
                None => self.out.extend_from_slice(&self.key_separator),
            }
            self.value(value)?;
        }
        self.close(close);
        Ok(())
    }

    fn key(&mut self, key: &Bound<'py, PyAny>) -> PyResult<()> {
        if let Ok(key) = key.cast::<PyString>() {
            if self.bare_keys && is_name(key)? {
                return self.name(key);
            }
            return self.string(key);
        }
        // Numbers and keywords: never identifiers, and nothing to escape.
        self.out.push(b'"');
        self.value(key)?;
        self.out.push(b'"');
        Ok(())
    }

    fn tag(&mut self, tag: &Bound<'py, PyAny>) -> PyResult<()> {
        let py = self.py;
        let name = tag.getattr(intern!(py, "name"))?;
        let valid = match name.cast::<PyString>() {
            Ok(name) => is_name(name)?,
            Err(_) => helper(&IS_NAME, py, "is_name")?
                .call1((&name,))?
                .is_truthy()?,
        };
        if !valid {
            let message = format!("invalid tag name: {}", name.repr()?);
            return Err(PyValueError::new_err(message));
        }
        let value = tag.getattr(intern!(py, "value"))?;
        if value.is_none() {
            self.out.push(b'.');
        }
        self.name(name.cast::<PyString>()?)?;
        let meta = tag.getattr(intern!(py, "meta"))?;
        if meta.is_truthy()? {
            self.out.push(b' ');
            let pairs = self.pairs(&meta, "metadata names", false)?;
            self.object(b"(", b")", pairs, Some(b"="))?;
        }
        if !value.is_none() {
            self.out.push(b' ');
            self.value(&value)?;
        }
        Ok(())
    }

    /// A text that needs no quotes; it may have lone surrogates.
    fn name(&mut self, name: &Bound<'py, PyString>) -> PyResult<()> {
        match name.to_str() {
            Ok(name) => self.put(name.as_bytes()),
            Err(_) => self.put(&utf8(name)?),
        }
    }

    fn int(&mut self, n: &Bound<'py, PyInt>) -> PyResult<()> {
        let mut overflow = 0;
        // SAFETY: `n` is an int, so this runs no Python code and cannot fail.
        let small = unsafe { ffi::PyLong_AsLongLongAndOverflow(n.as_ptr(), &raw mut overflow) };
        if overflow == 0 {
            let mut digits = [0; 20];
            let mut at = digits.len();
            let mut rest = small.unsigned_abs();
            loop {
                at -= 1;
                digits[at] = b'0' + (rest % 10) as u8;
                rest /= 10;
                if rest == 0 {
                    break;
                }
            }
            if small < 0 {
                self.out.push(b'-');
            }
            return self.put(&digits[at..]);
        }
        self.repr_of::<PyInt>(n) // an error over sys.set_int_max_str_digits
    }

    fn check_finite(&self, x: &Bound<'py, PyFloat>) -> PyResult<()> {
        if self.allow_nan || x.value().is_finite() {
            return Ok(());
        }
        Err(PyValueError::new_err(format!(
            "Out of range float values are not JSON compliant: {}",
            x.repr()?
        )))
    }

    fn float(&mut self, x: &Bound<'py, PyFloat>) -> PyResult<()> {
        let v = x.value();
        if v == 0.0 || (1e-4..1e16).contains(&v.abs()) {
            // The range where `repr` uses no exponent, and ryu writes the same.
            return self.put(ryu::Buffer::new().format_finite(v).as_bytes());
        }
        if v.is_finite() {
            return self.repr_of::<PyFloat>(x);
        }
        self.check_finite(x)?;
        self.put(if v.is_nan() {
            b"nan"
        } else if v > 0.0 {
            b"inf"
        } else {
            b"-inf"
        })
    }

    /// The `repr` of a number, as its base type `T` writes it.
    fn repr_of<T: PyTypeInfo>(&mut self, o: &Bound<'py, T>) -> PyResult<()> {
        let repr = T::type_object(self.py).getattr(intern!(self.py, "__repr__"))?;
        let text = repr.call1((o,))?;
        self.put(text.cast::<PyString>()?.to_str()?.as_bytes())
    }

    fn string(&mut self, s: &Bound<'py, PyString>) -> PyResult<()> {
        let Ok(text) = s.to_str() else {
            // Lone surrogates.
            let encode = if self.ensure_ascii {
                helper(&ENCODE_ASCII, self.py, "encode_basestring_ascii")?
            } else {
                helper(&ENCODE, self.py, "encode_basestring")?
            };
            let text = utf8(encode.call1((s,))?.cast::<PyString>()?)?;
            return self.put(&text);
        };
        self.out.reserve(text.len() + 2);
        self.out.push(b'"');
        let mut rest = text;
        loop {
            let safe = plain_len(rest.as_bytes(), self.ensure_ascii);
            let (plain, special) = rest.split_at(safe);
            self.out.extend_from_slice(plain.as_bytes());
            let mut chars = special.chars();
            let Some(c) = chars.next() else { break };
            self.escape(c);
            rest = chars.as_str();
        }
        self.out.push(b'"');
        Ok(())
    }

    fn escape(&mut self, c: char) {
        let short = match c {
            '"' => b'"',
            '\\' => b'\\',
            '\n' => b'n',
            '\r' => b'r',
            '\t' => b't',
            '\x08' => b'b',
            '\x0c' => b'f',
            _ => {
                for unit in c.encode_utf16(&mut [0; 2]) {
                    self.out.extend_from_slice(b"\\u");
                    for shift in [12, 8, 4, 0] {
                        let digit = usize::from(*unit >> shift) & 15;
                        self.out.push(b"0123456789abcdef"[digit]);
                    }
                }
                return;
            }
        };
        self.out.extend_from_slice(&[b'\\', short]);
    }
}

fn date(d: &impl PyDateAccess) -> String {
    let (year, month, day) = (d.get_year(), d.get_month(), d.get_day());
    format!("{year:04}-{month:02}-{day:02}")
}

/// As `isoformat`: no fraction, or six digits.
fn time(t: &impl PyTimeAccess) -> String {
    let (hour, minute, second) = (t.get_hour(), t.get_minute(), t.get_second());
    match t.get_microsecond() {
        0 => format!("{hour:02}:{minute:02}:{second:02}"),
        fraction => format!("{hour:02}:{minute:02}:{second:02}.{fraction:06}"),
    }
}

#[cold]
fn key_error(what: &str, key: &Bound<'_, PyAny>) -> PyErr {
    match key.get_type().getattr("__name__") {
        Err(e) => e,
        Ok(kind) => PyTypeError::new_err(format!(
            "{what} must be str, int, float, bool or None, not {kind}"
        )),
    }
}

/// The number of bytes at the start of `s` that are in no class of `mask`.
fn safe_len(s: &[u8], mask: u8) -> usize {
    s.iter()
        .position(|&c| CLASS[usize::from(c)] & mask != 0)
        .unwrap_or(s.len())
}

/// The length of the start of `s` that needs no escape, as `safe_len` with
/// `ESCAPE` or `ESCAPE_ASCII`, eight bytes at a time.
fn plain_len(s: &[u8], ensure_ascii: bool) -> usize {
    const ONES: u64 = 0x0101_0101_0101_0101;
    const HIGH: u64 = ONES << 7;
    // Not zero if, and only if, some byte of `w` is less than `n` (<= 128).
    let has_less = |w: u64, n: u64| w.wrapping_sub(ONES * n) & !w & HIGH;
    let has = |w: u64, c: u8| has_less(w ^ (ONES * u64::from(c)), 1);

    let (words, _) = s.as_chunks::<8>();
    let special = words.iter().position(|word| {
        let w = u64::from_ne_bytes(*word);
        let mut found = has_less(w, 0x20) | has(w, b'"') | has(w, b'\\');
        if ensure_ascii {
            found |= (w & HIGH) | has(w, 0x7f);
        }
        found != 0
    });
    let start = special.unwrap_or(words.len()) * 8;
    let mask = if ensure_ascii { ESCAPE_ASCII } else { ESCAPE };
    start + safe_len(&s[start..], mask)
}

/// Whether `s` can be written without quotes: `fred.is_name`.
fn is_name(s: &Bound<'_, PyString>) -> PyResult<bool> {
    let Ok(text) = s.to_str() else {
        return call_is_name(s);
    };
    let Some(&first) = text.as_bytes().first() else {
        return Ok(false);
    };
    if !text.is_ascii() {
        return call_is_name(s);
    }
    Ok(CLASS[usize::from(first)] & NOT_NAME_START == 0
        && safe_len(text.as_bytes(), NOT_NAME) == text.len()
        && !matches!(text, "true" | "false" | "null" | "inf" | "nan"))
}

#[cold]
fn call_is_name(s: &Bound<'_, PyString>) -> PyResult<bool> {
    helper(&IS_NAME, s.py(), "is_name")?
        .call1((s,))?
        .is_truthy()
}

/// Encode `o` with the options of `fred.FredEncoder`; `indent` is the text
/// of one level, or None.
#[pyfunction]
#[pyo3(signature = (o, default, indent, item_separator, key_separator, ensure_ascii,
                    check_circular, allow_nan, sort_keys, skipkeys, bare_keys, /))]
#[allow(clippy::too_many_arguments)]
pub fn dumps<'py>(
    o: &Bound<'py, PyAny>,
    default: Bound<'py, PyAny>,
    indent: Option<&Bound<'py, PyString>>,
    item_separator: &Bound<'py, PyString>,
    key_separator: &Bound<'py, PyString>,
    ensure_ascii: &Bound<'py, PyAny>,
    check_circular: &Bound<'py, PyAny>,
    allow_nan: &Bound<'py, PyAny>,
    sort_keys: &Bound<'py, PyAny>,
    skipkeys: &Bound<'py, PyAny>,
    bare_keys: &Bound<'py, PyAny>,
) -> PyResult<Bound<'py, PyAny>> {
    let py = o.py();
    let mut encoder = Encoder {
        py,
        out: Vec::with_capacity(256),
        default,
        indent: match indent {
            Some(unit) => Some(Indent {
                unit: utf8(unit)?,
                level: 0,
            }),
            None => None,
        },
        item_separator: utf8(item_separator)?,
        key_separator: utf8(key_separator)?,
        parents: check_circular.is_truthy()?.then(Vec::new),
        depth: 0,
        ensure_ascii: ensure_ascii.is_truthy()?,
        allow_nan: allow_nan.is_truthy()?,
        sort_keys: sort_keys.is_truthy()?,
        skipkeys: skipkeys.is_truthy()?,
        bare_keys: bare_keys.is_truthy()?,
    };
    encoder.value(o)?;
    let out = encoder.out;
    // SAFETY: the pointer and the length are those of `out`, which is copied.
    unsafe {
        Bound::from_owned_ptr_or_err(
            py,
            ffi::PyUnicode_DecodeUTF8(
                out.as_ptr().cast(),
                out.len() as ffi::Py_ssize_t,
                c"surrogatepass".as_ptr(),
            ),
        )
    }
}
