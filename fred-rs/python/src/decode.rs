//! `loads`: the value `fred-py` gives in pure Python, or `ValueError` for
//! any document not handled here, valid or not; `fred-py` then decodes the
//! document itself.

use fred_format::fred::{Date, DateTime, Time};
use fred_format::{Buffers, INPUT_PADDING, Node, StaticNode, Tape};
use pyo3::exceptions::{PyTypeError, PyValueError};
use pyo3::prelude::*;
use pyo3::sync::PyOnceLock;
use pyo3::types::{
    PyByteArray, PyBytes, PyDate, PyDateTime, PyDelta, PyDict, PyFloat, PyInt, PyList, PyNone,
    PyString, PyTime, PyType, PyTzInfo,
};

/// Limit of nested containers and tags: building the values is recursive.
const MAX_DEPTH: usize = 1024;

/// Keys longer than this are not worth caching.
const MAX_CACHED_KEY: usize = 32;
/// Slots of the key cache, a power of two; small documents use fewer.
const KEY_CACHE_SIZE: usize = 256;

/// `fred.Tag`
pub static TAG: PyOnceLock<Py<PyType>> = PyOnceLock::new();

#[cold]
fn unsupported(what: &'static str) -> PyErr {
    PyValueError::new_err(what)
}

/// An integer beyond 64 bits. `int` reads every form of the literal when it
/// takes the base from the prefix, and raises `ValueError` for decimals longer
/// than `sys.get_int_max_str_digits()`.
#[cold]
fn big_int<'py>(py: Python<'py>, literal: &str) -> PyResult<Bound<'py, PyAny>> {
    py.get_type::<PyInt>().call1((literal, 0))
}

/// Builds Python values from the nodes of a tape.
struct Builder<'py, 'tape, 'input> {
    py: Python<'py>,
    nodes: std::slice::Iter<'tape, Node<'input>>,
    /// The last key seen in each slot, so that records share their keys (as
    /// the `memo` of `json` does) and hash them once.
    keys: Vec<Option<(&'input str, Bound<'py, PyString>)>>,
}

/// An item under construction, for `PyList::new`.
struct Item<'py>(PyResult<Bound<'py, PyAny>>);

impl<'py> IntoPyObject<'py> for Item<'py> {
    type Target = PyAny;
    type Output = Bound<'py, PyAny>;
    type Error = PyErr;
    fn into_pyobject(self, _: Python<'py>) -> PyResult<Self::Output> {
        self.0
    }
}

impl<'py, 'input> Builder<'py, '_, 'input> {
    fn next(&mut self) -> PyResult<Node<'input>> {
        self.nodes
            .next()
            .copied()
            .ok_or_else(|| unsupported("truncated tape"))
    }

    fn value(&mut self, depth: usize) -> PyResult<Bound<'py, PyAny>> {
        let py = self.py;
        Ok(match self.next()? {
            Node::String(s) => PyString::new(py, s).into_any(),
            Node::Static(StaticNode::I64(n)) => int(n.into_pyobject(py)),
            Node::Static(StaticNode::U64(n)) => int(n.into_pyobject(py)),
            Node::Static(StaticNode::F64(n)) => PyFloat::new(py, n).into_any(),
            Node::Static(StaticNode::Bool(b)) => b.into_pyobject(py)?.to_owned().into_any(),
            Node::Static(StaticNode::Null) => PyNone::get(py).to_owned().into_any(),
            Node::Array { len, .. } => {
                let depth = deeper(depth)?;
                PyList::new(py, (0..len).map(|_| Item(self.value(depth))))?.into_any()
            }
            Node::Object { len, .. } => self.dict(len, depth)?.into_any(),
            Node::Tag { name, meta, .. } => self.tag(name, meta, depth)?,
            Node::Bytes(b) => PyBytes::new(py, b).into_any(),
            Node::BigInt(n) => big_int(py, n.as_str())?,
            Node::Date(d) => date(py, d)?.into_any(),
            Node::Time(t) => time(py, t)?.into_any(),
            Node::DateTime(d) => datetime(py, d)?.into_any(),
        })
    }

    fn dict(&mut self, len: usize, depth: usize) -> PyResult<Bound<'py, PyDict>> {
        let depth = deeper(depth)?;
        let dict = PyDict::new(self.py);
        for _ in 0..len {
            let Node::String(key) = self.next()? else {
                return Err(unsupported("a key that is not a string"));
            };
            let key = self.key(key);
            dict.set_item(key, self.value(depth)?)?;
        }
        Ok(dict)
    }

    fn key(&mut self, key: &'input str) -> Bound<'py, PyString> {
        let bytes = key.as_bytes();
        let (Some(&first), Some(&last)) = (bytes.first(), bytes.last()) else {
            return PyString::new(self.py, key);
        };
        if bytes.len() > MAX_CACHED_KEY {
            return PyString::new(self.py, key);
        }
        let middle = bytes[bytes.len() / 2];
        let hash = bytes.len()
            ^ usize::from(first) << 2
            ^ usize::from(middle) << 1
            ^ usize::from(last) << 3;
        let slot = hash & (self.keys.len() - 1);
        let slot = &mut self.keys[slot];
        match slot {
            Some((cached, object)) if *cached == key => object.clone(),
            _ => {
                let object = PyString::new(self.py, key);
                *slot = Some((key, object.clone()));
                object
            }
        }
    }

    #[cold]
    fn tag(&mut self, name: &str, meta: bool, depth: usize) -> PyResult<Bound<'py, PyAny>> {
        let depth = deeper(depth)?;
        let meta = if meta {
            let Node::Object { len, .. } = self.next()? else {
                return Err(unsupported("metadata that is not an object"));
            };
            self.dict(len, depth)?
        } else {
            PyDict::new(self.py)
        };
        let value = self.value(depth)?;
        TAG.import(self.py, "fred.types", "Tag")?
            .call1((name, value, meta))
    }
}

fn deeper(depth: usize) -> PyResult<usize> {
    if depth == MAX_DEPTH {
        return Err(unsupported("maximum nesting depth exceeded"));
    }
    Ok(depth + 1)
}

fn int<'py>(n: Result<Bound<'py, PyInt>, std::convert::Infallible>) -> Bound<'py, PyAny> {
    let Ok(n) = n;
    n.into_any()
}

/// `datetime` has no year 0.
fn year(d: Date) -> PyResult<i32> {
    if d.year == 0 {
        return Err(unsupported("year 0"));
    }
    Ok(i32::from(d.year))
}

/// `datetime` has no leap seconds and stops at microseconds.
fn microsecond(t: Time) -> PyResult<u32> {
    if t.second == 60 || !t.nanosecond.is_multiple_of(1000) {
        return Err(unsupported("a time that Python cannot hold"));
    }
    Ok(t.nanosecond / 1000)
}

fn date(py: Python<'_>, d: Date) -> PyResult<Bound<'_, PyDate>> {
    PyDate::new(py, year(d)?, d.month, d.day)
}

fn time(py: Python<'_>, t: Time) -> PyResult<Bound<'_, PyTime>> {
    PyTime::new(py, t.hour, t.minute, t.second, microsecond(t)?, None)
}

fn datetime(py: Python<'_>, d: DateTime) -> PyResult<Bound<'_, PyDateTime>> {
    let DateTime { date, time, offset } = d;
    let tz = match offset {
        None => None,
        Some(0) => Some(PyTzInfo::utc(py)?.to_owned()),
        Some(minutes) => {
            let delta = PyDelta::new(py, 0, i32::from(minutes) * 60, 0, true)?;
            Some(PyTzInfo::fixed_offset(py, delta)?)
        }
    };
    PyDateTime::new(
        py,
        year(date)?,
        date.month,
        date.day,
        time.hour,
        time.minute,
        time.second,
        microsecond(time)?,
        tz.as_ref(),
    )
}

/// A copy of `text` followed by the padding the parser needs.
fn padded(text: &[u8]) -> Vec<u8> {
    let mut input = Vec::with_capacity(text.len() + INPUT_PADDING);
    input.extend_from_slice(text);
    input.resize(text.len() + INPUT_PADDING, 0);
    input
}

/// Decode `s`, a FRED document (`str`, or `bytes` in UTF-8). Raises
/// `ValueError` if it is invalid or not handled here.
#[pyfunction]
pub fn loads<'py>(s: &Bound<'py, PyAny>) -> PyResult<Bound<'py, PyAny>> {
    let py = s.py();
    let mut input = if let Ok(s) = s.cast::<PyString>() {
        padded(s.to_str()?.as_bytes()) // UnicodeEncodeError is a ValueError
    } else if let Ok(s) = s.cast::<PyBytes>() {
        padded(s.as_bytes())
    } else if let Ok(s) = s.cast::<PyByteArray>() {
        let mut input = s.to_vec();
        input.resize(input.len() + INPUT_PADDING, 0);
        input
    } else {
        return Err(PyTypeError::new_err("expected str, bytes or bytearray"));
    };
    let len = input.len() - INPUT_PADDING;
    let mut tape = Tape::null();
    py.detach(|| {
        let mut buffers = Buffers::with_max_depth(len, MAX_DEPTH);
        fred_format::fill_tape_padded(&mut input, len, &mut buffers, &mut tape)
    })
    .map_err(|_| unsupported("invalid or unsupported document"))?;
    let mut builder = Builder {
        py,
        nodes: tape.0.iter(),
        keys: vec![None; tape.0.len().clamp(1, KEY_CACHE_SIZE).next_power_of_two()],
    };
    builder.value(0)
}
