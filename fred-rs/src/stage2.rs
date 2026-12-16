#![allow(dead_code)]
use std::collections::HashMap;
use std::mem::MaybeUninit;

use crate::charutils::is_not_structural_or_whitespace;
#[allow(unused_imports)]
use crate::macros::unlikely;
use crate::safer_unchecked::GetSaferUnchecked;
use crate::value::tape::Node;
use crate::{Deserializer, Error, ErrorType, InputView, Result};
use value_trait::StaticNode;

#[cfg_attr(not(feature = "no-inline"), inline)]
pub fn is_valid_true_atom(loc: &[u8]) -> bool {
    debug_assert!(loc.len() >= 8, "loc too short for a u64 read");

    // TODO is this expensive?
    let mut error: u64;
    unsafe {
        //let tv: u64 = *(b"true    ".as_ptr() as *const u64);
        // this is the same:
        const TV: u64 = 0x00_00_00_00_65_75_72_74;
        const MASK4: u64 = 0x00_00_00_00_ff_ff_ff_ff;

        // The comparison constant is laid out in little-endian byte order, so we
        // must interpret the input bytes little-endian on every target (a no-op
        // on little-endian hosts, a byte swap on big-endian ones like s390x).
        let locval: u64 = u64::from_le(loc.as_ptr().cast::<u64>().read_unaligned());

        error = (locval & MASK4) ^ TV;
        error |= u64::from(is_not_structural_or_whitespace(*loc.get_kinda_unchecked(4)));
    }
    error == 0
}

// FRED (ADR 0003): identifiers, defined by exclusion. Byte classes:
// a byte that may continue an identifier, one that ends it (whitespace,
// `/` starting a comment, the structurals and `"`, all validated by stage 1),
// one that is never in an identifier and cannot end it either, and the lead
// bytes of the excluded non-ASCII code points, checked one by one.
const ID_CONTINUE: u8 = 0;
const ID_END: u8 = 1;
const ID_BAD: u8 = 2;
const ID_CHECK: u8 = 3;

const fn identifier_classes() -> [u8; 256] {
    let mut t = [ID_CONTINUE; 256];
    let mut b = 0;
    while b < 0x21 {
        t[b] = ID_BAD; // C0 controls and space
        b += 1;
    }
    t[b' ' as usize] = ID_END;
    t[b'\t' as usize] = ID_END;
    t[b'\n' as usize] = ID_END;
    t[b'\r' as usize] = ID_END;
    t[0x7f] = ID_BAD;
    // FRED: `(`, `)` and `=` (tags, ADR 0005), `*` (appends, ADR 0006) and
    // the backtick (raw strings, ADR 0009) are structural, so they end a name.
    let ends = b"{}[]:,\"/()=`*";
    let mut i = 0;
    while i < ends.len() {
        t[ends[i] as usize] = ID_END;
        i += 1;
    }
    let bad = b"';\\";
    let mut i = 0;
    while i < bad.len() {
        t[bad[i] as usize] = ID_BAD;
        i += 1;
    }
    // C2: U+0080..U+00A0; E1: U+1680; E2: U+2000..U+200B, U+2028, U+2029,
    // U+202F, U+205F; E3: U+3000; EF: U+FEFF
    t[0xc2] = ID_CHECK;
    t[0xe1] = ID_CHECK;
    t[0xe2] = ID_CHECK;
    t[0xe3] = ID_CHECK;
    t[0xef] = ID_CHECK;
    t
}

const IDENTIFIER_CLASSES: [u8; 256] = identifier_classes();

/// Whether `b` cannot be inside an identifier, so a token may start after it.
pub(crate) fn ends_identifier(b: u8) -> bool {
    IDENTIFIER_CLASSES[usize::from(b)] == ID_END
}

// Bytes that may continue an identifier but not start one: digits, `+ - .`
// and the reserved sigils (ADR 0003; `@` may start one). A table, not a
// `match`, which compiles to a jump table that mispredicts on every key.
const fn identifier_starts() -> [bool; 256] {
    let mut t = [false; 256];
    let mut b = 0;
    while b < 256 {
        t[b] = IDENTIFIER_CLASSES[b] != ID_END && IDENTIFIER_CLASSES[b] != ID_BAD;
        b += 1;
    }
    let not_first = b"0123456789+-.#$!?&|<>~%^";
    let mut i = 0;
    while i < not_first.len() {
        t[not_first[i] as usize] = false;
        i += 1;
    }
    t
}

static IDENTIFIER_STARTS: [bool; 256] = identifier_starts();

// Whether the UTF-8 sequence that starts with `b0` (an `ID_CHECK` byte) is
// one of the excluded code points. The input is valid UTF-8 (stage 1), so
// the continuation bytes exist.
#[cfg_attr(not(feature = "no-inline"), inline)]
fn is_excluded_non_ascii(b0: u8, b1: u8, b2: u8) -> bool {
    match b0 {
        0xc2 => b1 <= 0xa0,
        0xe1 => b1 == 0x9a && b2 == 0x80,
        0xe2 => {
            (b1 == 0x80 && (b2 <= 0x8b || matches!(b2, 0xa8 | 0xa9 | 0xaf)))
                || (b1 == 0x81 && b2 == 0x9f)
        }
        0xe3 => b1 == 0x80 && b2 == 0x80,
        0xef => b1 == 0xbb && b2 == 0xbf,
        _ => false,
    }
}

/// Length of the identifier that starts at `idx` (FRED, ADR 0003).
///
/// # Safety
///
/// `idx` is a structural index of `input`, which is padded with spaces, so
/// the scan stops inside the view.
#[inline(never)]
unsafe fn identifier_len(input: InputView, idx: usize) -> std::result::Result<usize, ErrorType> {
    let at = |i: usize| unsafe { input.get_kinda_unchecked(i) };
    if !IDENTIFIER_STARTS[at(idx) as usize] {
        return Err(ErrorType::ExpectedObjectKey);
    }
    let mut end = idx;
    loop {
        let b = at(end);
        match IDENTIFIER_CLASSES[b as usize] {
            ID_CONTINUE => end += 1,
            ID_END => return Ok(end - idx),
            ID_CHECK if !is_excluded_non_ascii(b, at(end + 1), at(end + 2)) => end += 1,
            _ => return Err(ErrorType::ExpectedObjectKey),
        }
    }
}

macro_rules! get {
    ($a:expr_2021, $i:expr_2021) => {{ unsafe { $a.get_kinda_unchecked($i) } }};
}

#[cfg_attr(not(feature = "no-inline"), inline)]
pub fn is_valid_false_atom(loc: &[u8]) -> bool {
    const FV: u64 = 0x00_00_00_65_73_6c_61_66;
    const MASK5: u64 = 0x00_00_00_ff_ff_ff_ff_ff;

    debug_assert!(loc.len() >= 8, "loc too short for a u64 read");

    // TODO: this is ugly and probably copies data every time
    let mut error: u64;
    //let fv: u64 = *(b"false   ".as_ptr() as *const u64);
    // this is the same:

    // Force little-endian interpretation so the little-endian `FV` constant
    // matches on big-endian targets (see `is_valid_true_atom`).
    let locval: u64 = u64::from_le(unsafe { loc.as_ptr().cast::<u64>().read_unaligned() });

    // FIXME the original code looks like this:
    // error = ((locval & mask5) ^ fv) as u32;
    // but that fails on falsy as the u32 conversion
    // will mask the error on the y so we re-write it
    // it would be interesting what the consequences are
    error = (locval & MASK5) ^ FV;
    error |= u64::from(is_not_structural_or_whitespace(*get!(loc, 5)));

    error == 0
}

#[cfg_attr(not(feature = "no-inline"), inline)]
pub fn is_valid_null_atom(loc: &[u8]) -> bool {
    //let nv: u64 = *(b"null   ".as_ptr() as *const u64);
    // this is the same:
    const NV: u64 = 0x00_00_00_00_6c_6c_75_6e;
    const MASK4: u64 = 0x00_00_00_00_ff_ff_ff_ff;

    debug_assert!(loc.len() >= 8, "loc too short for a u64 read");

    // TODO is this expensive?
    let mut error: u64;

    // Force little-endian interpretation so the little-endian `NV` constant
    // matches on big-endian targets (see `is_valid_true_atom`).
    let locval: u64 = u64::from_le(unsafe { loc.as_ptr().cast::<u64>().read_unaligned() });

    error = (locval & MASK4) ^ NV;
    error |= u64::from(is_not_structural_or_whitespace(*get!(loc, 4)));

    error == 0
}

/// FRED (ADR 0008): `inf`, `-inf` or `nan` at the start of `loc`, ended
/// like any scalar. Reached only where plain JSON has already failed.
#[cold]
#[inline(never)]
fn float_keyword(loc: &[u8]) -> Option<f64> {
    let (value, len) = match loc {
        [b'n', b'a', b'n', ..] => (f64::NAN, 3),
        [b'i', b'n', b'f', ..] => (f64::INFINITY, 3),
        [b'-', b'i', b'n', b'f', ..] => (f64::NEG_INFINITY, 4),
        _ => return None,
    };
    let end = *loc.get(len)?;
    (is_not_structural_or_whitespace(end) == 0).then_some(value)
}

/// FRED (ADR 0011): digits of an integer in `radix`, with `_` allowed
/// between two digits. `None` when there is no digit, a misplaced `_`, a
/// digit out of the base or a value too large for a static node.
fn radix_integer(digits: &[u8], radix: u32) -> Option<StaticNode> {
    let is_digit = |b: u8| char::from(b).is_digit(radix);
    let mut value: u128 = 0;
    let mut after_digit = false;
    for (i, &b) in digits.iter().enumerate() {
        if b == b'_' {
            if !after_digit || !digits.get(i + 1).is_some_and(|&d| is_digit(d)) {
                return None;
            }
            after_digit = false;
            continue;
        }
        let d = char::from(b).to_digit(radix)?;
        value = value
            .checked_mul(u128::from(radix))?
            .checked_add(u128::from(d))?;
        after_digit = true;
    }
    if !after_digit {
        return None;
    }
    if let Ok(value) = u64::try_from(value) {
        return Some(StaticNode::U64(value));
    }
    #[cfg(feature = "128bit")]
    return Some(StaticNode::U128(value));
    #[cfg(not(feature = "128bit"))]
    None
}

#[derive(Debug)]
enum State {
    ObjectKey,
    ScopeEnd,
    MainArraySwitch,
}
#[derive(Debug, Clone, Copy)]
pub(crate) enum StackState {
    Start,
    Object {
        last_start: usize,
        cnt: usize,
    },
    Array {
        last_start: usize,
        cnt: usize,
    },
    /// FRED (ADR 0005): a tag whose value is not complete yet. `start` is
    /// the position of its node; `parent` tells what follows the tag.
    Tag {
        start: usize,
        parent: Parent,
        nullary: bool,
    },
    /// FRED (ADR 0005): the metadata of a tag, read like an object; holds
    /// the state of the enclosing container, as `Object` and `Array` do.
    Meta {
        last_start: usize,
        cnt: usize,
    },
}

/// FRED (ADR 0005): where a tag sits, which decides what follows it.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Parent {
    Array,
    Object,
    Start,
}

/// FRED: the state where the JSON instance of `build_tape` stopped, at the
/// first tag, raw string key or append, for the FRED instance to go on.
#[derive(Debug, Default, Clone, Copy)]
pub(crate) struct Resume {
    kind: u8,
    i: usize,
    depth: usize,
    last_start: usize,
    cnt: usize,
    r_i: usize,
}

impl Resume {
    /// Nothing to resume.
    const NONE: u8 = 0;
    /// A value in an array, the structural before `i`.
    const ARRAY_VALUE: u8 = 1;
    /// A value in an object, the structural before `i`.
    const OBJECT_VALUE: u8 = 2;
    /// An object key, the structural before `i`.
    const KEY: u8 = 3;
    /// More input after the root array or object, closed by the structural
    /// before `i`.
    const APPEND: u8 = 4;
}

/// FRED (ADR 0005): the placeholder `count` of the node of tag metadata
/// until its `)`, so the object machinery knows it reads metadata.
const META: usize = usize::MAX;

impl<'de> Deserializer<'de> {
    /// FRED: a number token that the JSON number parser rejected. Tries the
    /// float keyword `-inf` (ADR 0008), the `0x`, `0o` and `0b` integers and
    /// digit separators (ADR 0011). Separators are removed and the plain
    /// number goes back to `parse_number`, so the node is the one JSON gives.
    #[cold]
    #[inline(never)]
    pub(crate) fn fred_number(idx: usize, buf: &[u8], negative: bool) -> Option<StaticNode> {
        let tail = buf.get(idx..)?;
        if negative && let Some(f) = float_keyword(tail) {
            return Some(StaticNode::F64(f));
        }
        let len = tail
            .iter()
            .position(|&b| is_not_structural_or_whitespace(b) == 0)?;
        let token = &tail[..len];
        if !negative {
            let radix = match token {
                [b'0', b'x', ..] => 16,
                [b'0', b'o', ..] => 8,
                [b'0', b'b', ..] => 2,
                _ => 0,
            };
            if radix != 0 {
                return radix_integer(&token[2..], radix);
            }
        }
        let mut plain = Vec::with_capacity(len + crate::SIMDJSON_PADDING);
        for (i, &b) in token.iter().enumerate() {
            if b == b'_' {
                let digit_before = i > 0 && token[i - 1].is_ascii_digit();
                let digit_after = token.get(i + 1).is_some_and(u8::is_ascii_digit);
                if !(digit_before && digit_after) {
                    return None;
                }
            } else {
                plain.push(b);
            }
        }
        if plain.len() == len {
            return None; // no separator: the JSON error stands
        }
        plain.resize(plain.len() + crate::SIMDJSON_PADDING, b' ');
        Self::parse_number(0, &plain, negative).ok()
    }

    /// FRED: [`Deserializer::fred_number`] written to `out`, or the error of
    /// the JSON number parser at the byte `at`.
    #[cfg(not(feature = "approx-number-parsing"))]
    #[cold]
    #[inline(never)]
    pub(crate) fn fred_number_or_error(
        idx: usize,
        buf: &[u8],
        negative: bool,
        out: &mut StaticNode,
        at: usize,
    ) -> Result<()> {
        let error = || Error::new_c(at, buf[at] as char, ErrorType::InvalidNumber);
        *out = Self::fred_number(idx, buf, negative).ok_or_else(error)?;
        Ok(())
    }

    /// FRED (ADR 0007): the bytes literal `#"..."` at `idx`, decoded in
    /// place over its own text, and the index of the first structural
    /// character after it (stage 1 marks the opening quote).
    #[cold]
    #[inline(never)]
    unsafe fn bytes(
        input: *mut u8,
        input2: InputView,
        idx: usize,
        structural_indexes: &[u32],
        i: usize,
    ) -> Result<(Node<'de>, usize)> {
        let error = || Err(Error::new_c(idx, '#', ErrorType::Syntax));
        let text = unsafe { input2.tail(idx + 1) };
        if text.first() != Some(&b'"')
            || structural_indexes.get(i).map(|&s| s as usize) != Some(idx + 1)
        {
            return error();
        }
        // Stage 1 checked the string is closed; base64 has no escapes.
        let Some(len) = text[1..].iter().position(|&c| c == b'"') else {
            return error();
        };
        let Some(n) =
            (unsafe { crate::fred::base64_decode(text.as_ptr().add(1), len, input.add(idx)) })
        else {
            return error();
        };
        let decoded = unsafe { std::slice::from_raw_parts(input.add(idx), n) };
        Ok((Node::Bytes(decoded), i + 1))
    }

    /// [`Deserializer::build_tape`] in its JSON instance, which reads JSON
    /// and the FRED forms that fit in one structural (identifier keys,
    /// numbers, dates, bytes, raw string values), and leaves tags, raw
    /// string keys, appends and a non-JSON root to the FRED instance
    /// (`fred_tape`).
    /// Code for FRED forms on the error paths of the JSON machine costs
    /// 1-2% instructions on every document, even when it never runs, so
    /// the JSON instance only bails out there.
    ///
    /// # Safety
    ///
    /// As for [`Deserializer::build_tape`].
    #[cfg_attr(not(feature = "no-inline"), inline)]
    pub(crate) unsafe fn stage2(
        input: *mut u8,
        input2: InputView,
        buffer: &mut [MaybeUninit<u8>],
        structural_indexes: &[u32],
        stack: &mut Vec<StackState>,
        max_depth: usize,
        res: &mut Vec<Node<'de>>,
    ) -> Result<()> {
        let mut resume = Resume::default();
        unsafe {
            Self::build_tape::<false>(
                input,
                input2,
                buffer,
                structural_indexes,
                stack,
                max_depth,
                res,
                &mut resume,
            )
            .or_else(|e| {
                Self::fred_tape(
                    e,
                    input,
                    input2,
                    buffer,
                    structural_indexes,
                    stack,
                    max_depth,
                    res,
                    &mut resume,
                )
            })
        }
    }

    /// FRED: the FRED instance of [`Deserializer::build_tape`], after the
    /// JSON instance failed with `error`: from where it bailed out, or from
    /// the start when the root value is not JSON (it fails before writing
    /// anything then). Otherwise `error` stands.
    #[cold]
    #[inline(never)]
    #[allow(clippy::too_many_arguments)]
    unsafe fn fred_tape(
        error: Error,
        input: *mut u8,
        input2: InputView,
        buffer: &mut [MaybeUninit<u8>],
        structural_indexes: &[u32],
        stack: &mut Vec<StackState>,
        max_depth: usize,
        res: &mut Vec<Node<'de>>,
        resume: &mut Resume,
    ) -> Result<()> {
        if resume.kind == Resume::NONE {
            let Some(&idx) = structural_indexes.first() else {
                return Err(error);
            };
            if !Self::fred_root(input2, idx as usize) {
                return Err(error);
            }
        }
        if resume.kind == Resume::APPEND {
            // only a `*` goes on after the root (ADR 0006)
            let next = structural_indexes[resume.i] as usize;
            if unsafe { input2.get_kinda_unchecked(next) } != b'*' {
                return Err(error);
            }
        }
        unsafe {
            Self::build_tape::<true>(
                input,
                input2,
                buffer,
                structural_indexes,
                stack,
                max_depth,
                res,
                resume,
            )?;
        }
        if !cfg!(feature = "keep-overridden")
            && resume.kind == Resume::APPEND
            && matches!(res.first(), Some(Node::Object { .. }))
        {
            Self::override_members(res, resume.cnt);
        }
        Ok(())
    }

    /// FRED (ADR 0006): the root object on the tape `res` has `written`
    /// members and then the appended ones. An appended member takes the place
    /// of the earlier ones with its key, so a consumer that rejects repeated
    /// keys, as a serde struct does, still reads the stream. Keys repeated
    /// among the `written` members only are left alone.
    fn override_members(res: &mut Vec<Node<'de>>, written: usize) {
        fn key<'de>(res: &[Node<'de>], at: usize) -> &'de str {
            match res[at] {
                Node::String(s) => s,
                _ => unreachable!("object keys are strings"),
            }
        }

        let mut members = Vec::new(); // the nodes of each member
        let mut at = 1;
        while at < res.len() {
            let end = at + 1 + res[at + 1].count();
            members.push(at..end);
            at = end;
        }
        // the last appended member of each key, `None` once it is written
        let mut last = HashMap::with_capacity(members.len() - written);
        let mut repeated = false;
        for member in &members[written..] {
            repeated |= last
                .insert(key(res, member.start), Some(member.clone()))
                .is_some();
        }
        repeated |= members[..written]
            .iter()
            .any(|member| last.contains_key(key(res, member.start)));
        if !repeated {
            return;
        }

        let mut merged = Vec::with_capacity(res.len());
        merged.push(res[0]);
        let mut len = 0;
        for member in members {
            let member = match last.get_mut(key(res, member.start)) {
                None => member,
                Some(appended) => match appended.take() {
                    Some(appended) => appended,
                    None => continue,
                },
            };
            merged.extend_from_slice(&res[member]);
            len += 1;
        }
        let count = merged.len() - 1;
        merged[0] = Node::Object { len, count };
        *res = merged;
    }

    /// FRED: the value at `idx` that starts with `#` (bytes, ADR 0007) or a
    /// backtick (raw string, ADR 0009), and the index of the first
    /// structural character after it.
    #[cold]
    #[inline(never)]
    unsafe fn fred_value(
        input: *mut u8,
        input2: InputView,
        idx: usize,
        structural_indexes: &[u32],
        i: usize,
    ) -> Result<(Node<'de>, usize)> {
        match unsafe { input2.get_kinda_unchecked(idx) } {
            b'#' => unsafe { Self::bytes(input, input2, idx, structural_indexes, i) },
            b'`' => Ok((Node::String(unsafe { Self::raw(input, input2, idx) }?), i)),
            c => Err(Error::new_c(idx, c as char, ErrorType::InternalError)),
        }
    }

    /// FRED: whether the root value at `idx` is not JSON: bytes, a raw
    /// string or a tag (a name that is not a valid keyword).
    #[cold]
    #[inline(never)]
    fn fred_root(input2: InputView, idx: usize) -> bool {
        let tail = unsafe { input2.tail(idx) };
        match tail[0] {
            b'#' | b'`' | b'.' => true,
            b't' => !is_valid_true_atom(tail),
            b'f' => !is_valid_false_atom(tail),
            b'n' => !is_valid_null_atom(tail) && float_keyword(tail).is_none(),
            b'i' => float_keyword(tail).is_none(),
            c => IDENTIFIER_STARTS[c as usize],
        }
    }

    /// FRED (ADR 0005): the name of the tag at `idx` and whether it is
    /// nullary (`.None`). `None` when it is not a name or is a keyword.
    #[cold]
    #[inline(never)]
    unsafe fn tag_name(input: *mut u8, input2: InputView, idx: usize) -> Option<(&'de str, bool)> {
        let nullary = unsafe { input2.get_kinda_unchecked(idx) } == b'.';
        let start = idx + usize::from(nullary);
        let len = unsafe { identifier_len(input2, start) }.ok()?;
        let name = unsafe { std::slice::from_raw_parts(input2.ptr.add(start), len) };
        if matches!(name, b"true" | b"false" | b"null" | b"inf" | b"nan") {
            return None;
        }
        Some((
            unsafe {
                std::str::from_utf8_unchecked(std::slice::from_raw_parts(input.add(start), len))
            },
            nullary,
        ))
    }

    /// FRED (ADR 0009): the raw string key at `idx`, or the error of the
    /// identifier parser there.
    #[cold]
    #[inline(never)]
    unsafe fn raw_key(input: *mut u8, input2: InputView, idx: usize) -> Result<&'de str> {
        let c = unsafe { input2.get_kinda_unchecked(idx) };
        if c == b'`' {
            return unsafe { Self::raw(input, input2, idx) };
        }
        let error = unsafe { identifier_len(input2, idx) }.err();
        Err(Error::new_c(
            idx,
            c as char,
            error.unwrap_or(ErrorType::InternalError),
        ))
    }

    /// FRED (ADR 0009): the raw string at `idx`. An inline one borrows its
    /// content; a multiline one is rewritten in place over its own text
    /// without the indentation and with `\n` newlines.
    #[cold]
    #[inline(never)]
    unsafe fn raw(input: *mut u8, input2: InputView, idx: usize) -> Result<&'de str> {
        let error = || Err(Error::new_c(idx, '`', ErrorType::Syntax));
        let text = unsafe { input2.tail(idx) };
        let fence = text.iter().take_while(|&&c| c == b'`').count();
        // Stage 1 found the closing fence: the next run of the same length.
        let mut at = fence;
        let close = loop {
            let Some(start) = text[at..].iter().position(|&c| c == b'`') else {
                return error();
            };
            let start = at + start;
            let run = text[start..].iter().take_while(|&&c| c == b'`').count();
            if run == fence {
                break start;
            }
            at = start + run;
        };
        let content = &text[fence..close];
        let ([b'\n', body @ ..] | [b'\r', b'\n', body @ ..]) = content else {
            // inline: tabs are the only control characters
            if content.iter().any(|&c| c < 0x20 && c != b'\t') {
                return error();
            }
            let start = unsafe { input.add(idx + fence) };
            return Ok(unsafe {
                std::str::from_utf8_unchecked(std::slice::from_raw_parts(start, content.len()))
            });
        };
        let body_at = idx + (content.len() - body.len()) + fence;
        let Some(lines) = crate::fred::dedent_raw(body) else {
            return error();
        };
        // The output is shorter than the text it comes from, so writing it
        // over the text never overwrites a byte not yet read. No reference
        // into the input is used from here on: `input` and `input2` may be
        // the same buffer.
        let dst = unsafe { input.add(idx) };
        let mut out = 0;
        for (n, &(start, len)) in lines.iter().enumerate() {
            if n > 0 {
                unsafe { dst.add(out).write(b'\n') };
                out += 1;
            }
            unsafe { std::ptr::copy(input2.ptr.add(body_at + start), dst.add(out), len) };
            out += len;
        }
        Ok(unsafe { std::str::from_utf8_unchecked(std::slice::from_raw_parts(dst, out)) })
    }

    /// FRED (ADR 0007): the temporal literal at `idx`, and the index of the
    /// first structural character after it (stage 1 marks the `:` and the
    /// digits after it as structural). When it is not a temporal literal,
    /// the error of the number parser, if it fails, or a syntax error.
    #[cold]
    #[inline(never)]
    unsafe fn temporal(
        source: *mut u8,
        input: InputView,
        idx: usize,
        structural_indexes: &[u32],
        mut i: usize,
    ) -> Result<(Node<'de>, usize)> {
        let Some((node, len)) = crate::fred::parse_temporal(unsafe { input.tail(idx) }) else {
            let node = unsafe { Self::big_int(source, input, idx, structural_indexes, i) }?;
            return Ok((node, i));
        };
        let end = idx + len;
        while structural_indexes
            .get(i)
            .is_some_and(|&s| (s as usize) < end)
        {
            i += 1;
        }
        Ok((node, i))
    }

    /// FRED (ADR 0014): the integer at `idx` that `write_number` rejected for
    /// its size. Anything else gives the error of the number parser, if it
    /// fails, or a syntax error.
    ///
    /// # Safety
    ///
    /// `source` is the document of lifetime `'de`, and `input` its padded
    /// view, as in [`Deserializer::build_tape`].
    #[cold]
    #[inline(never)]
    unsafe fn big_int(
        source: *const u8,
        input: InputView,
        idx: usize,
        structural_indexes: &[u32],
        i: usize,
    ) -> Result<Node<'de>> {
        let buf = unsafe { input.tail(0) };
        let Err(error) = Self::parse_number(idx, buf, buf[idx] == b'-') else {
            return Err(Error::new_c(idx, buf[idx] as char, ErrorType::Syntax));
        };
        // A number before a `:` is a time that did not parse.
        let before_colon = structural_indexes
            .get(i)
            .is_some_and(|&s| buf[s as usize] == b':');
        // These integers are floats with that feature.
        if before_colon || cfg!(feature = "big-int-as-float") {
            return Err(error);
        }
        let len = buf[idx..]
            .iter()
            .position(|&b| is_not_structural_or_whitespace(b) == 0)
            .unwrap_or(0);
        std::str::from_utf8(unsafe { std::slice::from_raw_parts(source.add(idx), len) })
            .ok()
            .and_then(crate::fred::BigInt::new)
            .map(Node::BigInt)
            .ok_or(error)
    }

    /// A number, JSON or FRED, written to `out`, which holds a `null` on
    /// error.
    ///
    /// Returning the number instead makes the caller copy it with loads wider
    /// than the stores that wrote it, which stalls on store forwarding: half
    /// the cycles of stage 2 in documents full of numbers.
    ///
    /// # Safety
    ///
    /// `out` must be valid for writes.
    #[inline(never)]
    unsafe fn write_number(
        idx: usize,
        buf: &[u8],
        negative: bool,
        out: *mut Node<'de>,
    ) -> Result<()> {
        unsafe { out.write(Node::Static(StaticNode::Null)) };
        let Node::Static(n) = (unsafe { &mut *out }) else {
            unreachable!("just written");
        };
        Self::parse_number_to(idx, buf, negative, n)
    }

    /// [`Deserializer::write_number`], returning the number.
    #[cold]
    #[inline(never)]
    fn parse_number(idx: usize, buf: &[u8], negative: bool) -> Result<StaticNode> {
        let mut node = Node::Static(StaticNode::Null);
        unsafe { Self::write_number(idx, buf, negative, &raw mut node) }?;
        match node {
            Node::Static(n) => Ok(n),
            _ => unreachable!("a number is a static node"),
        }
    }

    #[cfg_attr(not(feature = "no-inline"), inline)]
    #[allow(
        clippy::cognitive_complexity,
        clippy::too_many_lines,
        unused_unsafe,
        clippy::needless_continue
    )]
    /// # Safety
    ///
    /// `input` must be valid for writes over the parsed document (string unescaping
    /// writes through it in place) and must not be aliased by a live `&mut`; reads go
    /// only through `input2`, which either views a disjoint padded copy of the input
    /// ([`Deserializer::fill_tape`]) or aliases `input` itself
    /// ([`Deserializer::fill_tape_padded`]).
    #[allow(clippy::too_many_arguments)]
    pub(crate) unsafe fn build_tape<const FRED: bool>(
        input: *mut u8,
        input2: InputView,
        buffer: &mut [MaybeUninit<u8>],
        structural_indexes: &[u32],
        stack: &mut Vec<StackState>,
        max_depth: usize,
        res: &mut Vec<Node<'de>>,
        resume: &mut Resume,
    ) -> Result<()> {
        if !FRED || resume.kind == Resume::NONE {
            res.clear();
            // While a valid json can have at max len/2 (`[[[]]]`)elements that are relevant
            // a invalid json might exceed this `[[[[[[` and we need to protect against that.
            //
            // Use the minimul of the length and `max_depth` to avoid under-reserving.
            stack.clear();
            stack.reserve(structural_indexes.len().min(max_depth));
        }
        // FRED: a nullary tag (`.None`) is one structural and two nodes. On a
        // resume `res` holds the nodes so far and `stack` the open scopes,
        // written past its length, so it must not move.
        res.reserve(structural_indexes.len() * (1 + usize::from(FRED)));

        // Safety: Must NOT advance input pointer as part of logic, since we only get the pointer once.
        // Use idx in order to advance through the input.
        let input_ptr = input;
        // Resolve the per-ISA `parse_str` implementation once per document
        // instead of once per string (T6).
        #[cfg(all(
            feature = "runtime-detection",
            any(target_arch = "x86_64", target_arch = "x86"),
        ))]
        let parse_str_fn = Self::parse_str_fn();
        let res_ptr = res.as_mut_ptr();
        let stack_ptr = stack.as_mut_ptr();

        let mut depth: usize = 0;
        let mut last_start: usize = 0;
        let mut cnt: usize = 0;
        let mut r_i = 0;

        // let mut i: usize = 0; // index of the structural character (0,1,2,3...)
        // location of the structural character in the input (buf)
        let mut idx: usize = 0;
        // used to track the (structural) character we are looking at, updated
        // by UPDATE_CHAR macro
        let mut c: u8 = 0;
        // skip the zero index
        let mut i: usize = 0;
        let mut state;
        // FRED (ADR 0006): the depth of the items of the document: 0 for a
        // root value, 1 for the items appended to a root container, whose
        // `Start` frame stays on the stack.
        let mut root_depth: usize = 0;

        macro_rules! s2try {
            ($e:expr_2021) => {
                match $e {
                    ::std::result::Result::Ok(val) => val,
                    ::std::result::Result::Err(err) => {
                        // We need to ensure that rust doesn't
                        // try to free strings that we never
                        // allocated
                        unsafe {
                            res.set_len(r_i);
                        };
                        return ::std::result::Result::Err(err);
                    }
                }
            };
        }

        macro_rules! insert_res {
            ($t:expr_2021) => {
                unsafe {
                    res_ptr.add(r_i).write($t);
                    r_i += 1;
                }
            };
        }
        macro_rules! success {
            () => {
                unsafe {
                    res.set_len(r_i);
                }
                return Ok(());
            };
        }
        macro_rules! update_char {
            () => {
                if i < structural_indexes.len() {
                    idx = *get!(structural_indexes, i) as usize;
                    i += 1;
                    c = unsafe { input2.get_kinda_unchecked(idx) };
                } else {
                    fail!(ErrorType::Syntax);
                }
            };
        }

        macro_rules! goto {
            ($state:expr_2021) => {{
                state = $state;
                #[allow(clippy::needless_continue)]
                continue;
            }};
        }

        // FRED (ADR 0007): a time is a number followed by a `:` that stage 1
        // marks as structural, so it shows up where a value or a key was
        // expected. Drop the number and parse the literal from its start.
        macro_rules! time {
            () => {{
                cnt -= 1;
                r_i -= 1;
                idx = *get!(structural_indexes, i - 2) as usize;
                temporal!();
            }};
        }
        // FRED (ADR 0007): the temporal literal at `idx`, skipping the
        // structural characters inside it. On failure, report the number
        // error if it is not a number either.
        // FRED: a value that starts with `#` (bytes, ADR 0007) or a backtick
        // (raw string, ADR 0009); anything else is an error.
        macro_rules! fred_value {
            () => {{
                let (node, next) = s2try!(unsafe {
                    Self::fred_value(input_ptr, input2, idx, structural_indexes, i)
                });
                insert_res!(node);
                i = next;
            }};
        }
        macro_rules! temporal {
            () => {{
                let (node, next) = s2try!(unsafe {
                    Self::temporal(input_ptr, input2, idx, structural_indexes, i)
                });
                insert_res!(node);
                i = next;
            }};
        }

        // FRED (ADR 0003): an identifier key is a slice of the input, with
        // nothing to unescape.
        // FRED (ADR 0009): a key that is not an identifier may be a raw
        // string.
        // FRED (ADR 0009): a key that is not an identifier may be a raw
        // string; the JSON instance leaves it to the FRED instance.
        macro_rules! insert_identifier {
            () => {{
                if FRED {
                    let s: &'de str = match unsafe { identifier_len(input2, idx) }.ok() {
                        Some(len) => unsafe {
                            std::str::from_utf8_unchecked(std::slice::from_raw_parts(
                                input_ptr.add(idx),
                                len,
                            ))
                        },
                        None => s2try!(unsafe { Self::raw_key(input_ptr, input2, idx) }),
                    };
                    insert_res!(Node::String(s));
                } else {
                    let Some(len) = (unsafe { identifier_len(input2, idx) }).ok() else {
                        bail!(Resume::KEY, 0);
                    };
                    insert_identifier!(len);
                }
            }};
            (or_time) => {{
                if FRED {
                    let s: &'de str = match unsafe { identifier_len(input2, idx) }.ok() {
                        Some(len) => unsafe {
                            std::str::from_utf8_unchecked(std::slice::from_raw_parts(
                                input_ptr.add(idx),
                                len,
                            ))
                        },
                        None => {
                            if c == b':' {
                                time!();
                                object_continue!();
                            }
                            s2try!(unsafe { Self::raw_key(input_ptr, input2, idx) })
                        }
                    };
                    insert_res!(Node::String(s));
                } else {
                    let Some(len) = (unsafe { identifier_len(input2, idx) }).ok() else {
                        if c == b':' {
                            time!();
                            object_continue!();
                        }
                        bail!(Resume::KEY, 0);
                    };
                    insert_identifier!(len);
                }
            }};
            ($len:ident) => {{
                let len = $len;
                let s: &'de str = unsafe {
                    std::str::from_utf8_unchecked(std::slice::from_raw_parts(
                        input_ptr.add(idx),
                        len,
                    ))
                };
                insert_res!(Node::String(s));
            }};
        }

        macro_rules! insert_str {
            () => {{
                #[cfg(all(
                    feature = "runtime-detection",
                    any(target_arch = "x86_64", target_arch = "x86"),
                ))]
                let s = s2try!(unsafe {
                    parse_str_fn(crate::SillyWrapper::from(input_ptr), input2, buffer, idx)
                });
                #[cfg(not(all(
                    feature = "runtime-detection",
                    any(target_arch = "x86_64", target_arch = "x86"),
                )))]
                let s = s2try!(unsafe { Self::parse_str_(input_ptr, input2, buffer, idx) });
                insert_res!(Node::String(s));
            }};
        }

        // The continue cases are the most frequently called onces it's
        // worth pulling them out into a macro (aka inlining them)
        // Since we don't have a 'gogo' in rust.
        // FRED (ADR 0005): whether the current object is tag metadata.
        macro_rules! in_meta {
            () => {
                matches!(
                    unsafe { *res_ptr.add(last_start) },
                    Node::Object { count: META, .. }
                )
            };
        }
        // FRED (ADR 0005): in the FRED instance, `}` closes an object and
        // `)` tag metadata; `$cnt` is what a trailing comma added to `cnt`.
        macro_rules! closer {
            ($cnt:expr_2021) => {
                if FRED && (c == b'}' || c == b')') {
                    if c == if in_meta!() { b')' } else { b'}' } {
                        cnt -= $cnt;
                        goto!(ScopeEnd);
                    }
                    fail!();
                }
            };
        }
        // FRED: hands the document to the FRED instance at a value or key
        // that is not JSON, dropping the `$drop` nodes written for it. It
        // only leaves, like `fail!`: code that comes back into the loop on
        // these paths costs 1-2% instructions on every document.
        macro_rules! bail {
            ($kind:expr_2021, $drop:expr_2021) => {{
                r_i -= $drop;
                *resume = Resume {
                    kind: $kind,
                    i,
                    depth,
                    last_start,
                    cnt,
                    r_i,
                };
                unsafe {
                    res.set_len(r_i);
                };
                return Err(Error::new_c(idx, c as char, ErrorType::InternalError));
            }};
        }
        // FRED: a value that is not JSON. The FRED instance reads a tag
        // (after dropping the `$drop` nodes written for the value), and
        // fails with `$err` when it is none; the JSON instance bails.
        macro_rules! not_value {
            ($kind:expr_2021, $parent:expr_2021, $drop:expr_2021, $err:expr_2021) => {{
                if FRED {
                    r_i -= $drop;
                    tag!($parent, $err);
                }
                bail!($kind, $drop);
            }};
        }
        // FRED (ADR 0005): what follows a value read by `MainArraySwitch`:
        // the array, or the end of the document for a root value.
        macro_rules! array_parent {
            () => {
                if depth == root_depth {
                    Parent::Start
                } else {
                    Parent::Array
                }
            };
        }
        // FRED (ADR 0005): the tag at `idx`, in a place given by `$parent`.
        // Its frame stays on the stack until its value is complete, when
        // `close_tags!` sets its node count. The value goes through
        // `MainArraySwitch`, so `array_continue!` follows it everywhere.
        macro_rules! tag {
            ($parent:expr_2021, $err:expr_2021) => {{
                let Some((name, nullary)) = (unsafe { Self::tag_name(input_ptr, input2, idx) })
                else {
                    fail!($err);
                };
                let next = if i < structural_indexes.len() {
                    unsafe { input2.get_kinda_unchecked(*get!(structural_indexes, i) as usize) }
                } else {
                    0
                };
                if !nullary && matches!(next, 0 | b']' | b',' | b'}' | b')' | b'=' | b':') {
                    fail!($err);
                }
                check_depth!();
                unsafe {
                    stack_ptr.add(depth).write(StackState::Tag {
                        start: r_i,
                        parent: $parent,
                        nullary,
                    });
                }
                depth += 1;
                insert_res!(Node::Tag {
                    name,
                    count: 0,
                    meta: false
                });
                if next == b'(' {
                    update_char!();
                    meta_begin!();
                }
                if nullary {
                    insert_res!(Node::Static(StaticNode::Null));
                    array_continue!();
                }
                tag_value!();
            }};
        }
        // FRED (ADR 0005): the value of a tag, after its name or metadata.
        macro_rules! tag_value {
            () => {{
                update_char!();
                if matches!(c, b']' | b',' | b'}' | b')' | b'=' | b':' | b'(') {
                    fail!(ErrorType::Syntax);
                }
                goto!(MainArraySwitch);
            }};
        }
        // FRED (ADR 0005): tag metadata, read as an object closed by `)`
        // with `=` between keys and values.
        macro_rules! meta_begin {
            () => {{
                check_depth!();
                unsafe {
                    stack_ptr
                        .add(depth)
                        .write(StackState::Meta { last_start, cnt });
                }
                last_start = r_i;
                insert_res!(Node::Object {
                    len: 0,
                    count: META
                });
                depth += 1;
                cnt = 1;
                object_begin!();
            }};
        }
        // FRED (ADR 0005): after a value, closes the tags it completes and
        // goes on where the outermost of them sits.
        macro_rules! close_tags {
            () => {{
                let mut parent = array_parent!();
                while depth > 0 {
                    let StackState::Tag {
                        start, parent: p, ..
                    } = (unsafe { *stack_ptr.add(depth - 1) })
                    else {
                        break;
                    };
                    depth -= 1;
                    if let Node::Tag { name, meta, .. } = unsafe { *res_ptr.add(start) } {
                        // A tag spans fewer nodes than input bytes, and inputs
                        // are below `u32::MAX` bytes.
                        #[allow(clippy::cast_possible_truncation)]
                        let count = (r_i - start - 1) as u32;
                        unsafe { res_ptr.add(start).write(Node::Tag { name, count, meta }) };
                    }
                    parent = p;
                }
                if parent == Parent::Object {
                    object_continue!();
                }
                if parent == Parent::Start {
                    item_end!();
                }
            }};
        }
        // FRED (ADR 0006): after a root value or an appended item: the end
        // of the document, or another append.
        macro_rules! item_end {
            () => {{
                if root_depth == 0 {
                    if i == structural_indexes.len() {
                        success!();
                    }
                    fail!(ErrorType::TrailingData);
                }
                if i == structural_indexes.len() {
                    // the root was closed without the appended items
                    let (len, count) = (cnt, r_i - 1);
                    let node = if root_is_array!() {
                        Node::Array { len, count }
                    } else {
                        Node::Object { len, count }
                    };
                    unsafe { res_ptr.write(node) };
                    success!();
                }
                append!();
            }};
        }
        macro_rules! root_is_array {
            () => {
                matches!(unsafe { *res_ptr }, Node::Array { .. })
            };
        }
        // FRED (ADR 0006): `*` and the start of the item it appends to the
        // root, a value or a member. `last_start` is 0 here, the root node,
        // and `cnt` the number of its items.
        macro_rules! append {
            () => {{
                update_char!();
                if c != b'*' {
                    fail!(ErrorType::TrailingData);
                }
                cnt += 1;
                update_char!();
                if root_is_array!() {
                    // `MainArraySwitch` takes `]` as after a trailing comma
                    if c == b']' {
                        fail!();
                    }
                    goto!(MainArraySwitch);
                }
                if c == b'"' {
                    insert_str!();
                } else {
                    insert_identifier!();
                }
                goto!(ObjectKey);
            }};
        }
        macro_rules! array_continue {
            () => {{
                if FRED {
                    close_tags!();
                }
                update_char!();
                match c {
                    b',' => {
                        cnt += 1;
                        update_char!();
                        goto!(MainArraySwitch);
                    }
                    b']' => {
                        goto!(ScopeEnd);
                    }
                    // FRED (ADR 0004): commas are optional, so another value
                    // may follow directly; MainArraySwitch rejects anything
                    // that cannot start a value.
                    _c => {
                        cnt += 1;
                        goto!(MainArraySwitch);
                    }
                }
            }};
        }

        macro_rules! object_continue {
            // FRED (ADR 0007): after a number, a `:` where a key should be
            // starts a time.
            (number) => {{
                if FRED && depth == root_depth {
                    item_end!();
                }
                update_char!();
                closer!(0);
                match c {
                    b',' => {
                        cnt += 1;
                        update_char!();
                        closer!(1);
                        if c == b'"' {
                            insert_str!();
                            goto!(ObjectKey);
                        }
                        // FRED (ADR 0004): trailing comma
                        if c == b'}' {
                            cnt -= 1;
                            goto!(ScopeEnd);
                        }
                        insert_identifier!();
                        goto!(ObjectKey);
                    }
                    b'}' => {
                        goto!(ScopeEnd);
                    }
                    // FRED (ADR 0004): commas are optional
                    b'"' => {
                        cnt += 1;
                        insert_str!();
                        goto!(ObjectKey);
                    }
                    _ => {
                        cnt += 1;
                        insert_identifier!(or_time);
                        goto!(ObjectKey);
                    }
                }
            }};
            () => {{
                if FRED && depth == root_depth {
                    item_end!();
                }
                update_char!();
                closer!(0);
                match c {
                    b',' => {
                        cnt += 1;
                        update_char!();
                        closer!(1);
                        if c == b'"' {
                            insert_str!();
                            goto!(ObjectKey);
                        }
                        // FRED (ADR 0004): trailing comma
                        if c == b'}' {
                            cnt -= 1;
                            goto!(ScopeEnd);
                        }
                        insert_identifier!();
                        goto!(ObjectKey);
                    }
                    b'}' => {
                        goto!(ScopeEnd);
                    }
                    // FRED (ADR 0004): commas are optional
                    b'"' => {
                        cnt += 1;
                        insert_str!();
                        goto!(ObjectKey);
                    }
                    _ => {
                        cnt += 1;
                        insert_identifier!();
                        goto!(ObjectKey);
                    }
                }
            }};
        }

        macro_rules! array_begin {
            () => {
                update_char!();
                if c == b']' {
                    cnt = 0;
                    goto!(ScopeEnd);
                }
                goto!(MainArraySwitch);
            };
        }

        macro_rules! object_begin {
            () => {{
                update_char!();
                if FRED && (c == b'}' || c == b')') {
                    if c == if in_meta!() { b')' } else { b'}' } {
                        cnt = 0;
                        goto!(ScopeEnd);
                    }
                    fail!();
                }
                match c {
                    b'"' => {
                        insert_str!();
                        goto!(ObjectKey)
                    }
                    b'}' => {
                        cnt = 0;
                        goto!(ScopeEnd);
                    }
                    _c => {
                        insert_identifier!();
                        goto!(ObjectKey)
                    }
                }
            }};
        }

        macro_rules! fail {
            () => {
                // We need to ensure that rust doesn't
                // try to free strings that we never
                // allocated
                unsafe {
                    res.set_len(r_i);
                };
                return Err(Error::new_c(idx, c as char, ErrorType::InternalError));
            };
            ($t:expr_2021) => {
                // We need to ensure that rust doesn't
                // try to free strings that we never
                // allocated
                unsafe {
                    res.set_len(r_i);
                };
                return Err(Error::new_c(idx, c as char, $t));
            };
        }
        // FRED (ADR 0008): the float keywords, on the error paths of `null`
        // and of numbers, and for a value starting with `i`.
        macro_rules! float_or_fail {
            ($err:expr_2021) => {{
                match float_keyword(unsafe { input2.tail(idx) }) {
                    Some(f) => Node::Static(StaticNode::F64(f)),
                    None => {
                        fail!($err);
                    }
                }
            }};
        }
        // Writes the number at `idx` to the tape.
        macro_rules! write_number {
            ($negative:expr_2021) => {{
                let out = unsafe { res_ptr.add(r_i) };
                unsafe { Self::write_number(idx, input2.tail(0), $negative, out) }
            }};
        }
        macro_rules! negative_number {
            () => {{
                if write_number!(true).is_ok() {
                    r_i += 1;
                } else {
                    temporal!();
                }
            }};
        }
        // FRED: whether the next structural is a `:`.
        macro_rules! next_is_colon {
            () => {
                i < structural_indexes.len()
                    && unsafe { input2.get_kinda_unchecked(*get!(structural_indexes, i) as usize) }
                        == b':'
            };
        }
        macro_rules! check_depth {
            () => {
                if unlikely!(depth >= max_depth) {
                    fail!(ErrorType::DepthLimitExceeded);
                }
            };
        }
        if FRED && resume.kind != Resume::NONE {
            // FRED: go on where the JSON instance stopped.
            let r = *resume;
            i = r.i;
            depth = r.depth;
            last_start = r.last_start;
            cnt = r.cnt;
            r_i = r.r_i;
            if r.kind == Resume::APPEND {
                // close the root again, now with appends
                depth = 1;
                i -= 1;
                update_char!();
                state = State::ScopeEnd;
            } else if r.kind == Resume::OBJECT_VALUE {
                // back to the `:` before the value
                i -= 2;
                state = State::ObjectKey;
            } else {
                i -= 1;
                update_char!();
                if r.kind == Resume::KEY {
                    insert_identifier!();
                    state = State::ObjectKey;
                } else {
                    state = State::MainArraySwitch;
                }
            }
        } else {
            // State start, we pull this outside of the
            // loop to reduce the number of required checks
            update_char!();
            if FRED && Self::fred_root(input2, idx) {
                // FRED: a root value that is not JSON goes through
                // `MainArraySwitch`, where `depth == 0` tells it is the root.
                state = State::MainArraySwitch;
            } else {
                match c {
                    b'{' => {
                        check_depth!();
                        unsafe {
                            stack_ptr.add(depth).write(StackState::Start);
                        }

                        last_start = r_i;
                        insert_res!(Node::Object { len: 0, count: 0 });

                        depth += 1;
                        cnt = 1;

                        update_char!();
                        match c {
                            b'"' => {
                                insert_str!();
                                state = State::ObjectKey;
                            }
                            b'}' => {
                                cnt = 0;
                                state = State::ScopeEnd;
                            }
                            _c => {
                                insert_identifier!();
                                state = State::ObjectKey;
                            }
                        }
                    }
                    b'[' => {
                        check_depth!();
                        unsafe {
                            stack_ptr.add(depth).write(StackState::Start);
                        }

                        last_start = r_i;
                        insert_res!(Node::Array { len: 0, count: 0 });

                        depth += 1;
                        cnt = 1;

                        update_char!();
                        if c == b']' {
                            cnt = 0;
                            state = State::ScopeEnd;
                        } else {
                            state = State::MainArraySwitch;
                        }
                    }
                    b't' => {
                        unsafe {
                            if !is_valid_true_atom(unsafe { input2.tail(idx) }) {
                                fail!(ErrorType::ExpectedTrue);
                            }
                        };
                        insert_res!(Node::Static(StaticNode::Bool(true)));
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'f' => {
                        unsafe {
                            if !is_valid_false_atom(unsafe { input2.tail(idx) }) {
                                fail!(ErrorType::ExpectedFalse);
                            }
                        };
                        insert_res!(Node::Static(StaticNode::Bool(false)));
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'n' => {
                        if is_valid_null_atom(unsafe { input2.tail(idx) }) {
                            insert_res!(Node::Static(StaticNode::Null));
                        } else {
                            insert_res!(float_or_fail!(ErrorType::ExpectedNull));
                        }
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'i' => {
                        insert_res!(float_or_fail!(ErrorType::UnexpectedCharacter));
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'"' => {
                        insert_str!();
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'-' => {
                        negative_number!();

                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    b'0'..=b'9' => {
                        if write_number!(false).is_ok() && i == structural_indexes.len() {
                            r_i += 1;
                            success!();
                        }
                        // FRED (ADR 0007): a date or a time
                        temporal!();
                        if i == structural_indexes.len() {
                            success!();
                        }
                        fail!(ErrorType::TrailingData);
                    }
                    // FRED: a root value that is not JSON fails here in the JSON
                    // instance, and `fred_tape` runs the FRED instance from the
                    // start (nothing was written yet). Code here in the JSON
                    // instance moved the branches of the whole function by up to 3%.
                    _ => {
                        fail!();
                    }
                }
            }
        }

        loop {
            use self::State::{MainArraySwitch, ObjectKey, ScopeEnd};
            match state {
                ////////////////////////////// OBJECT STATES /////////////////////////////
                ObjectKey => {
                    update_char!();
                    if FRED {
                        // FRED (ADR 0005): `=` in tag metadata
                        if c != if in_meta!() { b'=' } else { b':' } {
                            fail!(ErrorType::ExpectedObjectColon);
                        }
                    } else if unlikely!(c != b':') {
                        fail!(ErrorType::ExpectedObjectColon);
                    }
                    update_char!();
                    match c {
                        b'"' => {
                            insert_str!();
                            object_continue!();
                        }
                        b't' => {
                            insert_res!(Node::Static(StaticNode::Bool(true)));
                            if !is_valid_true_atom(unsafe { input2.tail(idx) }) {
                                not_value!(
                                    Resume::OBJECT_VALUE,
                                    Parent::Object,
                                    1,
                                    ErrorType::ExpectedTrue
                                );
                            }
                            object_continue!();
                        }
                        b'f' => {
                            insert_res!(Node::Static(StaticNode::Bool(false)));
                            if !is_valid_false_atom(unsafe { input2.tail(idx) }) {
                                not_value!(
                                    Resume::OBJECT_VALUE,
                                    Parent::Object,
                                    1,
                                    ErrorType::ExpectedFalse
                                );
                            }
                            object_continue!();
                        }
                        b'n' => {
                            insert_res!(Node::Static(StaticNode::Null));
                            if !is_valid_null_atom(unsafe { input2.tail(idx) }) {
                                let node = match float_keyword(unsafe { input2.tail(idx) }) {
                                    Some(f) => Node::Static(StaticNode::F64(f)),
                                    None => {
                                        not_value!(
                                            Resume::OBJECT_VALUE,
                                            Parent::Object,
                                            1,
                                            ErrorType::ExpectedNull
                                        );
                                    }
                                };
                                unsafe { res_ptr.add(r_i - 1).write(node) };
                            }
                            object_continue!();
                        }
                        b'i' => {
                            let node = match float_keyword(unsafe { input2.tail(idx) }) {
                                Some(f) => Node::Static(StaticNode::F64(f)),
                                None => {
                                    not_value!(
                                        Resume::OBJECT_VALUE,
                                        Parent::Object,
                                        0,
                                        ErrorType::UnexpectedCharacter
                                    );
                                }
                            };
                            insert_res!(node);
                            object_continue!();
                        }
                        b'-' => {
                            negative_number!();
                            object_continue!();
                        }
                        b'0'..=b'9' => {
                            // FRED: a time, read whole here, as an appended
                            // member ends before the `:` could be seen
                            if FRED && next_is_colon!() {
                                temporal!();
                                object_continue!();
                            }
                            if write_number!(false).is_ok() {
                                r_i += 1;
                                object_continue!(number);
                            }
                            temporal!();
                            object_continue!();
                        }
                        b'{' => {
                            check_depth!();
                            unsafe {
                                stack_ptr
                                    .add(depth)
                                    .write(StackState::Object { last_start, cnt });
                            }
                            last_start = r_i;
                            insert_res!(Node::Object { len: 0, count: 0 });
                            depth += 1;
                            cnt = 1;
                            object_begin!();
                        }
                        b'[' => {
                            check_depth!();
                            unsafe {
                                stack_ptr
                                    .add(depth)
                                    .write(StackState::Object { last_start, cnt });
                            }
                            last_start = r_i;
                            insert_res!(Node::Array { len: 0, count: 0 });
                            depth += 1;
                            cnt = 1;
                            array_begin!();
                        }
                        // FRED: bytes (ADR 0007), raw strings (ADR 0009) and,
                        // in the FRED instance, tags (ADR 0005)
                        _c => {
                            if c == b'#' || c == b'`' {
                                fred_value!();
                                object_continue!();
                            }
                            not_value!(
                                Resume::OBJECT_VALUE,
                                Parent::Object,
                                0,
                                ErrorType::InternalError
                            );
                        }
                    }
                }
                ////////////////////////////// COMMON STATE /////////////////////////////
                ScopeEnd => {
                    if depth == 0 {
                        fail!(ErrorType::Syntax);
                    }
                    depth -= 1;
                    // Every `goto!(ScopeEnd)` sets `c` to the closing byte:
                    // `}` for objects, `]` for arrays. That provably matches the
                    // container header written at `last_start`, so write the whole
                    // node blindly (lowers to a csel) instead of reloading the tag,
                    // matching it, and keeping a branch-to-panic in the hot loop.
                    let len = cnt;
                    let count = r_i - last_start - 1;
                    debug_assert!(
                        matches!(
                            (c, unsafe { *res_ptr.add(last_start) }),
                            (b'}', Node::Object { .. }) | (b']', Node::Array { .. })
                        ),
                        "scope end needs to be an array or object matching `c`"
                    );
                    let node = if c == b'}' || (FRED && c == b')') {
                        Node::Object { len, count }
                    } else {
                        Node::Array { len, count }
                    };
                    unsafe {
                        res_ptr.add(last_start).write(node);
                    }
                    unsafe {
                        match *stack_ptr.add(depth) {
                            StackState::Object {
                                last_start: l,
                                cnt: c,
                            } => {
                                last_start = l;
                                cnt = c;
                                object_continue!();
                            }
                            StackState::Array {
                                last_start: l,
                                cnt: c,
                            } => {
                                last_start = l;
                                cnt = c;
                                array_continue!();
                            }
                            StackState::Start => {
                                if i == structural_indexes.len() {
                                    success!();
                                }
                                if FRED {
                                    // for `override_members`
                                    resume.kind = Resume::APPEND;
                                    resume.cnt = cnt;
                                    depth = 1;
                                    root_depth = 1;
                                    append!();
                                }
                                bail!(Resume::APPEND, 0);
                            }
                            // FRED (ADR 0005): after tag metadata, the value
                            StackState::Meta {
                                last_start: l,
                                cnt: n,
                            } => {
                                if FRED {
                                    // the tag node is right before its metadata
                                    let tag = last_start - 1;
                                    if let Node::Tag { name, count, .. } = *res_ptr.add(tag) {
                                        res_ptr.add(tag).write(Node::Tag {
                                            name,
                                            count,
                                            meta: true,
                                        });
                                    }
                                    let nullary = matches!(
                                        *stack_ptr.add(depth - 1),
                                        StackState::Tag { nullary: true, .. }
                                    );
                                    last_start = l;
                                    cnt = n;
                                    if nullary {
                                        insert_res!(Node::Static(StaticNode::Null));
                                        array_continue!();
                                    }
                                    tag_value!();
                                }
                                // only the FRED instance pushes these frames
                                std::hint::unreachable_unchecked();
                            }
                            // tags close in `array_continue!`, never here
                            StackState::Tag { .. } => {
                                if FRED {
                                    fail!();
                                }
                                std::hint::unreachable_unchecked();
                            }
                        };
                    }
                }

                ////////////////////////////// ARRAY STATES /////////////////////////////
                MainArraySwitch => {
                    // we call update char on all paths in, so we can peek at c on the
                    // on paths that can accept a close square brace (post-, and at start)
                    match c {
                        b'"' => {
                            insert_str!();
                            array_continue!();
                        }
                        b't' => {
                            insert_res!(Node::Static(StaticNode::Bool(true)));
                            if !is_valid_true_atom(unsafe { input2.tail(idx) }) {
                                not_value!(
                                    Resume::ARRAY_VALUE,
                                    array_parent!(),
                                    1,
                                    ErrorType::ExpectedTrue
                                );
                            }
                            array_continue!();
                        }
                        b'f' => {
                            insert_res!(Node::Static(StaticNode::Bool(false)));
                            if !is_valid_false_atom(unsafe { input2.tail(idx) }) {
                                not_value!(
                                    Resume::ARRAY_VALUE,
                                    array_parent!(),
                                    1,
                                    ErrorType::ExpectedFalse
                                );
                            }
                            array_continue!();
                        }
                        b'n' => {
                            insert_res!(Node::Static(StaticNode::Null));
                            if !is_valid_null_atom(unsafe { input2.tail(idx) }) {
                                let node = match float_keyword(unsafe { input2.tail(idx) }) {
                                    Some(f) => Node::Static(StaticNode::F64(f)),
                                    None => {
                                        not_value!(
                                            Resume::ARRAY_VALUE,
                                            array_parent!(),
                                            1,
                                            ErrorType::ExpectedNull
                                        );
                                    }
                                };
                                unsafe { res_ptr.add(r_i - 1).write(node) };
                            }
                            array_continue!();
                        }
                        b'i' => {
                            let node = match float_keyword(unsafe { input2.tail(idx) }) {
                                Some(f) => Node::Static(StaticNode::F64(f)),
                                None => {
                                    not_value!(
                                        Resume::ARRAY_VALUE,
                                        array_parent!(),
                                        0,
                                        ErrorType::UnexpectedCharacter
                                    );
                                }
                            };
                            insert_res!(node);
                            array_continue!();
                        }
                        b'-' => {
                            negative_number!();
                            array_continue!();
                        }
                        b'0'..=b'9' => {
                            // FRED: a time, read whole here, as the value of a
                            // tag closes before the `:` arm could see it
                            if FRED && next_is_colon!() {
                                temporal!();
                                array_continue!();
                            }
                            if write_number!(false).is_ok() {
                                r_i += 1;
                            } else {
                                temporal!();
                            }
                            array_continue!();
                        }
                        b'{' => {
                            check_depth!();
                            unsafe {
                                stack_ptr
                                    .add(depth)
                                    .write(StackState::Array { last_start, cnt });
                            }
                            last_start = r_i;
                            insert_res!(Node::Object { len: 0, count: 0 });
                            depth += 1;
                            cnt = 1;
                            object_begin!();
                        }
                        b'[' => {
                            check_depth!();
                            unsafe {
                                stack_ptr
                                    .add(depth)
                                    .write(StackState::Array { last_start, cnt });
                            }
                            last_start = r_i;
                            insert_res!(Node::Array { len: 0, count: 0 });
                            depth += 1;
                            cnt = 1;
                            array_begin!();
                        }
                        // FRED (ADR 0004): trailing comma. `]` only reaches
                        // this state right after a comma: array_begin and
                        // array_continue handle it everywhere else.
                        b']' => {
                            cnt -= 1;
                            goto!(ScopeEnd);
                        }
                        b':' => {
                            time!();
                            array_continue!();
                        }
                        // FRED: bytes (ADR 0007), raw strings (ADR 0009) and,
                        // in the FRED instance, tags (ADR 0005)
                        _c => {
                            if c == b'#' || c == b'`' {
                                fred_value!();
                                array_continue!();
                            }
                            not_value!(
                                Resume::ARRAY_VALUE,
                                array_parent!(),
                                0,
                                ErrorType::InternalError
                            );
                        }
                    }
                }
            }
        }
    }
}

#[cfg(test)]
mod test {
    use crate::SIMDJSON_PADDING;

    use super::*;

    #[test]
    fn true_atom() {
        assert!(is_valid_true_atom(b"true    "));
        assert!(!is_valid_true_atom(b"tru     "));
        assert!(!is_valid_true_atom(b" rue    "));
    }
    #[test]
    fn false_atom() {
        assert!(is_valid_false_atom(b"false   "));
        assert!(!is_valid_false_atom(b"falze   "));
        assert!(!is_valid_false_atom(b"falsy   "));
        assert!(!is_valid_false_atom(b"fals    "));
        assert!(!is_valid_false_atom(b" alse   "));

        //unsafe { assert!(!is_valid_false_atom(b"fals    " as *const u8)) }
        //        unsafe { assert!(!is_valid_false_atom(b"false   " as *const u8)) }
    }
    #[test]
    fn null_atom() {
        assert!(is_valid_null_atom(b"null    "));
        assert!(!is_valid_null_atom(b"nul     "));
        assert!(!is_valid_null_atom(b" ull    "));
    }

    #[cfg(feature = "serde_impl")]
    #[test]
    fn parsing_errors() {
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"time".to_vec()),
            Err(Error::new_c(0, 't', ErrorType::ExpectedTrue))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"falsy".to_vec()),
            Err(Error::new_c(0, 'f', ErrorType::ExpectedFalse))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"new".to_vec()),
            Err(Error::new_c(0, 'n', ErrorType::ExpectedNull))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"[true, time]".to_vec()),
            Err(Error::new_c(7, 't', ErrorType::ExpectedTrue))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"[true, falsy]".to_vec()),
            Err(Error::new_c(7, 'f', ErrorType::ExpectedFalse))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut b"[null, new]".to_vec()),
            Err(Error::new_c(7, 'n', ErrorType::ExpectedNull))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut br#"{"1":time}"#.to_vec()),
            Err(Error::new_c(5, 't', ErrorType::ExpectedTrue))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut br#"{"0":falsy}"#.to_vec()),
            Err(Error::new_c(5, 'f', ErrorType::ExpectedFalse))
        );
        assert_eq!(
            crate::serde::from_slice::<bool>(&mut br#"{"0":new}"#.to_vec()),
            Err(Error::new_c(5, 'n', ErrorType::ExpectedNull))
        );
    }

    #[test]
    fn parse_string() -> Result<()> {
        let mut input = Vec::from(&br#""{\"arg\":\"test\"}""#[..]);
        let mut input2 = input.clone();
        input2.append(vec![0; SIMDJSON_PADDING * 2].as_mut());
        let mut buffer = Vec::with_capacity(1024);

        let s = unsafe {
            Deserializer::parse_str_(
                input.as_mut_ptr(),
                InputView::from_slice(&input2),
                buffer.spare_capacity_mut(),
                0,
            )?
        };
        assert_eq!(r#"{"arg":"test"}"#, s);
        Ok(())
    }
}
