// FRED to JavaScript. Forked from json5 2.2.3 (see LICENSE.md): the API, the
// explicit stack instead of recursion and the error format come from there.
// The lexer is a loop over char codes that allocates no tokens.

import { isDelimiter, isDigit, isKeyword, isNameChar, isNameStart } from './chars.ts'
import { LocalDate, LocalDateTime, LocalTime, OffsetDateTime, Tag } from './types.ts'

export type Reviver = (this: any, key: string, value: any) => any

export interface ParseOptions {
    /** Called with every value, innermost first, as in `JSON.parse`; its
     * result replaces the value. It also receives each `Tag`, after the
     * values of its metadata and its value. */
    reviver?: Reviver | null
    /** The type of integers, the numbers written with no fraction or
     * exponent. `'number'` (the default) rounds those beyond 2^53, as
     * `JSON.parse` does; `'bigint'` reads every integer as a `bigint`. Other
     * numbers are always a `number`. */
    integers?: 'number' | 'bigint'
}

/**
 * Parses a FRED document.
 * @param text The FRED document. Every JSON document is one.
 * @param options A reviver, as in `JSON.parse`, or an object with options.
 * @throws {SyntaxError} With `lineNumber` and `columnNumber`, both from 1.
 */
export default function parse<T = any> (text: string, options?: Reviver | ParseOptions | null): T {
    const source = String(text)
    const { reviver, integers = 'number' }: ParseOptions =
        typeof options === 'function' ? { reviver: options } : options ?? {}
    if (integers !== 'number' && integers !== 'bigint') {
        throw new TypeError(`FRED: invalid 'integers' option: ${String(integers)}`)
    }

    const root = parseDocument(source, integers === 'bigint')
    return typeof reviver === 'function' ? internalize({ '': root }, '', reviver) : root
}

/** The start of a document that cannot be JSON: a comment, or an object
 * whose first key is not a string. It saves the cost of the exception of
 * `JSON.parse`, which is most of the time spent on a small document. */
const NOT_JSON = /^[ \t\n\r]*(?:\{[ \t\n\r]*[^"} \t\n\r]|\/)/

function parseDocument (source: string, bigint: boolean): any {
    if (!bigint && !NOT_JSON.test(source)) {
        // A JSON document has the same value in FRED, and the native parser
        // is far faster. It stops at the first character that is not JSON.
        try {
            return JSON.parse(source)
        } catch {
            // FRED, or invalid.
        }
    }
    return parseFred(source, bigint)
}

function internalize (holder: any, name: string, reviver: Reviver): any {
    const value = holder[name]
    if (value instanceof Tag) {
        for (const key of Object.keys(value.meta)) {
            replace(value.meta, key, internalize(value.meta, key, reviver))
        }
        value.value = internalize(value, 'value', reviver)
    } else if (isContainer(value)) {
        for (const key of Object.keys(value)) {
            replace(value, key, internalize(value, key, reviver))
        }
    }
    return reviver.call(holder, name, value)
}

function replace (container: any, key: string, value: any) {
    if (value === undefined) {
        delete container[key]
    } else {
        setMember(container, key, value)
    }
}

/** An array or an object of the document, not a date or bytes. */
function isContainer (value: unknown): boolean {
    return Array.isArray(value) ||
        (value !== null && typeof value === 'object' && Object.getPrototypeOf(value) === Object.prototype)
}

function setMember (object: any, key: string, value: any) {
    if (key === '__proto__') {
        Object.defineProperty(object, key, { value, writable: true, enumerable: true, configurable: true })
    } else {
        object[key] = value
    }
}

// What the value being read belongs to.
const TOP = 0
const ARRAY = 1
const OBJECT = 2
const META = 3 // the metadata of a tag
const TAG = 4 // a tag that needs a value
const NULLARY = 5 // a nullary tag, while its metadata is read

const DATE = '([0-9]{4})-([0-9]{2})-([0-9]{2})'
const TIME = '([0-9]{2}):([0-9]{2}):([0-9]{2})(?:\\.([0-9]+))?'
const DATE_TIME = new RegExp(`${DATE}(?:[Tt]${TIME}([Zz]|[+-][0-9]{2}:[0-9]{2})?)?`, 'y')
const LOCAL_TIME = new RegExp(TIME, 'y')

// The document being parsed. `pos` is the index of the next character.
let source = ''
let pos = 0
let bigint = false

/** `parse` without the shortcut for JSON documents. Exported for the tests. */
export function parseFred (text: string, integersAsBigint = false): any {
    source = text
    pos = 0
    bigint = integersAsBigint
    try {
        return readDocument()
    } finally {
        source = ''
    }
}

function readDocument (): any {
    // The container being read; its parents are in the stacks.
    let kind = TOP
    let container: any
    let key = ''
    const kinds: number[] = []
    const containers: any[] = []
    const keys: string[] = []

    skip()
    const first = source.charCodeAt(pos)
    let started = false

    for (;;) {
        // Read a value, or open a container and read its first value.
        let value: any
        const c = source.charCodeAt(pos)
        if (c === 0x22) { // "
            value = readString()
        } else if (c === 0x7B || c === 0x5B) { // { [
            pos++
            skip()
            const close = c + 2
            value = c === 0x7B ? {} : []
            if (source.charCodeAt(pos) === close) {
                pos++
            } else {
                kinds.push(kind)
                containers.push(container)
                keys.push(key)
                container = value
                if (c === 0x7B) {
                    kind = OBJECT
                    key = readKey(0x3A)
                } else {
                    kind = ARRAY
                }
                continue
            }
        } else if (isDigit(c) || c === 0x2D) { // -
            value = readNumber(c)
        } else if (c === 0x60) { // `
            value = readRaw()
        } else if (c === 0x23) { // #
            value = readBytes()
        } else if (c === 0x2E || isNameStart(c)) { // .
            const start = pos
            const nullary = c === 0x2E
            if (nullary && !isNameStart(source.charCodeAt(++pos))) {
                throw invalidChar(pos)
            }
            const name = readName()
            if (isKeyword(name)) {
                if (nullary) {
                    throw invalidChar(start + 1)
                }
                value = keyword(name)
            } else {
                value = new Tag(name)
                const end = pos
                skip()
                const hasMeta = source.charCodeAt(pos) === 0x28 // (
                if (nullary && !hasMeta) {
                    pos = end
                } else {
                    kinds.push(kind)
                    containers.push(container)
                    keys.push(key)
                    kind = nullary ? NULLARY : TAG
                    container = value
                    if (!hasMeta) {
                        continue
                    }
                    pos++
                    skip()
                    if (source.charCodeAt(pos) !== 0x29) { // )
                        kinds.push(kind)
                        containers.push(container)
                        keys.push(key)
                        kind = META
                        container = value.meta
                        key = readKey(0x3D)
                        continue
                    }
                    pos++
                    if (!nullary) {
                        skip()
                        continue
                    }
                    kind = kinds.pop()!
                    container = containers.pop()
                    key = keys.pop()!
                }
            }
        } else {
            throw invalidChar(pos)
        }

        // Add the value to its container, and close the ones that end here.
        for (;;) {
            if (kind === ARRAY) {
                container.push(value)
                if (!endOfItem(0x5D)) {
                    break
                }
            } else if (kind === OBJECT) {
                setMember(container, key, value)
                if (!endOfItem(0x7D)) {
                    key = readKey(0x3A)
                    break
                }
            } else if (kind === META) {
                setMember(container, key, value)
                if (!endOfItem(0x29)) {
                    key = readKey(0x3D)
                    break
                }
            } else if (kind === TAG) {
                container.value = value
            } else { // TOP
                if (!started) {
                    started = true
                    container = value
                } else if (first === 0x5B) {
                    container.push(value)
                } else {
                    setMember(container, key, value)
                }
                skip()
                if (pos === source.length) {
                    return container
                }
                // Appends: `* value` or `* key: value` (ADR 0006).
                if (source.charCodeAt(pos) !== 0x2A || (first !== 0x5B && first !== 0x7B)) {
                    throw invalidChar(pos)
                }
                pos++
                skip()
                if (first === 0x7B) {
                    key = readKey(0x3A)
                }
                break
            }

            // `container` ended: it is the next value of its parent.
            value = container
            const ended = kind
            kind = kinds.pop()!
            container = containers.pop()
            key = keys.pop()!
            if (ended === META) {
                if (kind === TAG) {
                    skip()
                    break
                }
                // NULLARY: the tag is complete.
                value = container
                kind = kinds.pop()!
                container = containers.pop()
                key = keys.pop()!
            }
        }
    }
}

/** Skip whitespace and comments (ADR 0002). */
function skip () {
    for (;;) {
        const c = source.charCodeAt(pos)
        if (c === 0x20 || c === 0x0A || c === 0x0D || c === 0x09) {
            pos++
        } else if (c === 0x2F && source.charCodeAt(pos + 1) === 0x2F) {
            const end = source.indexOf('\n', pos)
            pos = end === -1 ? source.length : end + 1
        } else {
            return
        }
    }
}

/** Skip the separator after an item, an optional comma (ADR 0004), and the
 * closing bracket if it comes next. Whether the container ended. */
function endOfItem (close: number): boolean {
    skip()
    if (source.charCodeAt(pos) === 0x2C) { // ,
        pos++
        skip()
    }
    if (source.charCodeAt(pos) === close) {
        pos++
        return true
    }
    return false
}

/** A key and the delimiter after it, `:` or `=`. */
function readKey (delimiter: number): string {
    const c = source.charCodeAt(pos)
    let key
    if (c === 0x22) {
        key = readString()
    } else if (isNameStart(c)) {
        key = readName()
    } else if (c === 0x60) {
        key = readRaw()
    } else {
        throw invalidChar(pos)
    }
    skip()
    if (source.charCodeAt(pos) !== delimiter) {
        throw invalidChar(pos)
    }
    pos++
    skip()
    return key
}

function readName (): string {
    const start = pos++
    while (isNameChar(source.charCodeAt(pos))) {
        pos++
    }
    return source.slice(start, pos)
}

function keyword (name: string): any {
    expectDelimiter()
    switch (name) {
    case 'true': return true
    case 'false': return false
    case 'null': return null
    case 'inf': return Infinity
    default: return NaN
    }
}

function expectDelimiter () {
    if (!isDelimiter(source.charCodeAt(pos))) {
        throw invalidChar(pos)
    }
}

function readString (): string {
    let start = ++pos
    let text = ''
    for (;;) {
        const c = source.charCodeAt(pos)
        if (c === 0x22) {
            text += source.slice(start, pos++)
            return text
        }
        if (c === 0x5C) { // \
            text += source.slice(start, pos++) + readEscape()
            start = pos
        } else if (c >= 0x20) {
            pos++
        } else { // a control character, or the end
            throw invalidChar(pos)
        }
    }
}

function readEscape (): string {
    switch (source.charCodeAt(pos++)) {
    case 0x22: return '"'
    case 0x5C: return '\\'
    case 0x2F: return '/'
    case 0x62: return '\b'
    case 0x66: return '\f'
    case 0x6E: return '\n'
    case 0x72: return '\r'
    case 0x74: return '\t'
    case 0x75: { // u
        let code = 0
        for (let i = 0; i < 4; i++, pos++) {
            const digit = hexDigit(source.charCodeAt(pos))
            if (digit < 0) {
                throw invalidChar(pos)
            }
            code = code * 16 + digit
        }
        // A surrogate pair is two escapes; a lone surrogate is kept.
        return String.fromCharCode(code)
    }
    }
    throw invalidChar(pos - 1)
}

function hexDigit (c: number): number {
    if (isDigit(c)) {
        return c - 0x30
    }
    const lower = c | 0x20
    return lower >= 0x61 && lower <= 0x66 ? lower - 0x57 : -1
}

/** A number, `-inf`, or a date or time, which start like a number. */
function readNumber (first: number): any {
    const start = pos
    if (first === 0x2D) {
        pos++
        if (source.startsWith('inf', pos)) {
            pos += 3
            expectDelimiter()
            return -Infinity
        }
        if (!isDigit(source.charCodeAt(pos))) {
            throw invalidChar(pos)
        }
    } else if (source.charCodeAt(start + 4) === 0x2D || source.charCodeAt(start + 2) === 0x3A) {
        const value = readTemporal()
        if (value !== undefined) {
            return value
        }
    }

    let integer = true
    let based = false
    if (source.charCodeAt(pos) === 0x30) { // 0
        pos++
        const prefix = first === 0x2D ? 0 : source.charCodeAt(pos)
        if (prefix === 0x78 || prefix === 0x6F || prefix === 0x62) { // x o b
            based = true
            pos++
            readDigits(prefix === 0x78 ? 16 : prefix === 0x6F ? 8 : 2)
        }
    } else {
        readDigits(10)
    }
    if (!based && source.charCodeAt(pos) === 0x2E) { // .
        integer = false
        pos++
        readDigits(10)
    }
    if (!based && (source.charCodeAt(pos) | 0x20) === 0x65) { // e
        integer = false
        pos++
        const sign = source.charCodeAt(pos)
        if (sign === 0x2B || sign === 0x2D) {
            pos++
        }
        readDigits(10)
    }
    expectDelimiter()

    let text = source.slice(start, pos)
    if (text.includes('_')) {
        text = text.replaceAll('_', '')
    }
    return integer && bigint ? BigInt(text) : Number(text)
}

/** One or more digits; `_` may separate two of them (ADR 0011). */
function readDigits (base: number) {
    for (;;) {
        const digit = hexDigit(source.charCodeAt(pos))
        if (digit < 0 || digit >= base) {
            throw invalidChar(pos)
        }
        do {
            pos++
        } while (isBaseDigit(source.charCodeAt(pos), base))
        if (source.charCodeAt(pos) !== 0x5F) { // _
            return
        }
        pos++
    }
}

function isBaseDigit (c: number, base: number): boolean {
    const digit = hexDigit(c)
    return digit >= 0 && digit < base
}

/** A date, time or date-time at `pos` (ADR 0007), or undefined. */
function readTemporal (): any {
    const pattern = source.charCodeAt(pos + 4) === 0x2D ? DATE_TIME : LOCAL_TIME
    pattern.lastIndex = pos
    const match = pattern.exec(source)
    if (match === null) {
        return undefined
    }
    const start = pos
    pos += match[0].length
    expectDelimiter()
    try {
        if (pattern === LOCAL_TIME) {
            return localTime(match, 1)
        }
        const date = new LocalDate(Number(match[1]), Number(match[2]), Number(match[3]))
        if (match[4] === undefined) {
            return date
        }
        const time = localTime(match, 4)
        return match[8] === undefined
            ? new LocalDateTime(date, time)
            : new OffsetDateTime(date, time, match[8].toUpperCase())
    } catch (error) {
        throw syntaxError(`invalid date or time: ${(error as Error).message}`, start)
    }
}

function localTime (match: RegExpExecArray, i: number): LocalTime {
    return new LocalTime(Number(match[i]), Number(match[i + 1]), Number(match[i + 2]), match[i + 3])
}

/** `#"..."`: base64, padding optional (ADR 0007). */
function readBytes (): Uint8Array {
    const start = pos++
    if (source.charCodeAt(pos) !== 0x22) {
        throw invalidChar(pos)
    }
    const end = source.indexOf('"', ++pos)
    const body = source.slice(pos, end === -1 ? undefined : end)
    const invalid = body.search(/[^A-Za-z0-9+/= \t\n\r]/)
    if (invalid !== -1) {
        throw invalidChar(pos + invalid)
    }
    if (end === -1) {
        throw invalidChar(source.length)
    }
    const text = body.replace(/[ \t\n\r]+/g, '')
    const data = text.replace(/={1,2}$/, '')
    if (data.includes('=') || (data !== text && text.length % 4 !== 0)) {
        throw syntaxError('invalid base64 padding', start)
    }
    if (data.length % 4 === 1) {
        throw syntaxError('invalid base64 length', start)
    }
    pos = end + 1
    const binary = atob(data)
    const bytes = new Uint8Array(binary.length)
    for (let i = 0; i < binary.length; i++) {
        bytes[i] = binary.charCodeAt(i)
    }
    return bytes
}

/** A raw string in backtick fences (ADR 0009). */
function readRaw (): string {
    const start = pos
    const fence = fenceLength(start)
    const bodyStart = start + fence
    let bodyEnd = bodyStart
    for (;;) {
        bodyEnd = source.indexOf('`', bodyEnd)
        if (bodyEnd === -1) {
            throw invalidChar(source.length)
        }
        const length = fenceLength(bodyEnd)
        if (length === fence) {
            break
        }
        bodyEnd += length
    }
    const body = source.slice(bodyStart, bodyEnd)
    const invalid = body.search(/[\x00-\x08\x0B\x0C\x0E-\x1F]|\r(?!\n)/)
    if (invalid !== -1) {
        throw invalidChar(bodyStart + invalid)
    }
    pos = bodyEnd + fence
    return body.includes('\n') ? multiline(body.replaceAll('\r\n', '\n'), start) : body
}

function fenceLength (start: number): number {
    let end = start
    while (source.charCodeAt(end) === 0x60) {
        end++
    }
    return end - start
}

function multiline (body: string, start: number): string {
    if (body[0] !== '\n') {
        throw syntaxError('a raw string with line breaks must start with one after the fence', start)
    }
    const lines = body.slice(1).split('\n')
    const indent = lines.pop()!
    if (!isBlank(indent)) {
        throw syntaxError('the closing fence of a multiline raw string must be on its own line', start)
    }
    return lines.map(line => {
        if (line.startsWith(indent)) {
            return line.slice(indent.length)
        }
        if (!isBlank(line)) {
            throw syntaxError('raw string line not indented like the closing fence', start)
        }
        return ''
    }).join('\n')
}

function isBlank (line: string): boolean {
    return /^[ \t]*$/.test(line)
}

function invalidChar (index: number): SyntaxError {
    if (index >= source.length) {
        return syntaxError('invalid end of input', source.length)
    }
    const char = String.fromCodePoint(source.codePointAt(index)!)
    return syntaxError(`invalid character '${formatChar(char)}'`, index)
}

/** Escape quotes, and the characters that would be invisible. */
function formatChar (char: string): string {
    if (char === "'" || char === '\\') {
        return '\\' + char
    }
    return /[\p{C}\p{Z}]/u.test(char) && char !== ' '
        ? '\\u' + char.charCodeAt(0).toString(16).padStart(4, '0')
        : char
}

function syntaxError (message: string, index: number): SyntaxError {
    const before = source.slice(0, index)
    const lineNumber = before.split('\n').length
    const columnNumber = index - before.lastIndexOf('\n')
    const error = new SyntaxError(`FRED: ${message} at ${lineNumber}:${columnNumber}`)
    return Object.assign(error, { lineNumber, columnNumber })
}
