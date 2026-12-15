// Character classes of `spec/grammar.lark`, over UTF-16 code units.
// Surrogates need no special case: every character above U+FFFF may appear
// in an identifier.

const START = 1
const NAME = 2
const DELIMITER = 4

const ASCII = new Uint8Array(128)

function mark (chars: string, flag: number) {
    for (let i = 0; i < chars.length; i++) {
        ASCII[chars.charCodeAt(i)] |= flag
    }
}

const LETTERS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz'
mark(LETTERS + '@_', START | NAME)
mark('0123456789+-.#$!?&|<>~%^', NAME)
mark(' \t\n\r,{}[]:/()=*', DELIMITER)

/** Unicode White_Space, C1 controls, U+200B and U+FEFF (ADR 0003). */
function isExcluded (c: number): boolean {
    return c <= 0xA0 || c === 0x1680 || (c >= 0x2000 && c <= 0x200B) ||
        c === 0x2028 || c === 0x2029 || c === 0x202F || c === 0x205F ||
        c === 0x3000 || c === 0xFEFF
}

export function isNameStart (c: number): boolean {
    return c < 128 ? (ASCII[c] & START) !== 0 : c >= 128 && !isExcluded(c)
}

export function isNameChar (c: number): boolean {
    return c < 128 ? (ASCII[c] & NAME) !== 0 : c >= 128 && !isExcluded(c)
}

/** Whether a number, keyword or date may end before `c`, the result of
 * `charCodeAt` (NaN at the end of the text). */
export function isDelimiter (c: number): boolean {
    return c < 128 ? (ASCII[c] & DELIMITER) !== 0 : c !== c
}

export function isDigit (c: number): boolean {
    return c >= 0x30 && c <= 0x39
}

const KEYWORDS = new Set(['true', 'false', 'null', 'inf', 'nan'])

export function isKeyword (text: string): boolean {
    return KEYWORDS.has(text)
}

/** Whether `text` can be written as an unquoted key or a tag name. */
export function isName (text: string): boolean {
    if (!isNameStart(text.charCodeAt(0)) || KEYWORDS.has(text)) {
        return false
    }
    for (let i = 1; i < text.length; i++) {
        if (!isNameChar(text.charCodeAt(i))) {
            return false
        }
    }
    return true
}
