// JavaScript to FRED. Forked from json5 2.2.3 (see LICENSE.md): the API and
// the layout (unquoted keys, trailing commas when indented) come from there.

import { isName } from './chars.ts'
import { LocalDate, LocalDateTime, LocalTime, OffsetDateTime, Tag } from './types.ts'

export type Replacer = ((this: any, key: string, value: any) => any) | (string | number)[] | null
export type Space = string | number | null

export interface StringifyOptions {
    /** A function that alters each value before it is written, or the list of
     * object keys to write, as in `JSON.stringify`. */
    replacer?: Replacer
    /** The indentation, as in `JSON.stringify`: a number of spaces or a
     * string, up to 10 characters. Indented objects and arrays end with a
     * trailing comma. */
    space?: Space
}

/**
 * Converts a JavaScript value to a FRED document.
 *
 * Besides what `JSON.stringify` writes: `Infinity` and `NaN`, `bigint`,
 * `Uint8Array`, `Date` and `Temporal` values, `Tag` and the date classes of
 * this package. An object may define `toFRED(key)`, used before `toJSON`.
 * @param replacer A replacer, as in `JSON.stringify`, or an object with
 * options.
 * @returns The document, or undefined for a value with no FRED form, such as
 * a function.
 */
export default function stringify (value: any, replacer?: Replacer | StringifyOptions, space?: Space): string {
    if (replacer != null && typeof replacer === 'object' && !Array.isArray(replacer)) {
        space = replacer.space
        replacer = replacer.replacer
    }
    const replacerFunc = typeof replacer === 'function' ? replacer : undefined
    const propertyList = Array.isArray(replacer) ? allowedKeys(replacer) : undefined
    const stack: any[] = []
    let gap = indentation(space)
    let indent = ''

    return serializeProperty('', { '': value }) as string

    function serializeProperty (key: string, holder: any): string | undefined {
        let value = holder[key]
        if (value != null && scalar(value) === undefined) {
            if (typeof value.toFRED === 'function') {
                value = value.toFRED(key)
            } else if (typeof value.toJSON === 'function') {
                value = value.toJSON(key)
            }
        }
        if (replacerFunc) {
            value = replacerFunc.call(holder, key, value)
        }
        if (value === null) {
            return 'null'
        }
        if (value instanceof Number || value instanceof String || value instanceof Boolean || value instanceof BigInt) {
            value = value.valueOf()
        }

        switch (typeof value) {
        case 'string': return quoteString(value)
        case 'number': return numberText(value)
        case 'bigint':
        case 'boolean': return String(value)
        case 'object': return scalar(value) ?? nested(value)
        default: return undefined
        }
    }

    function nested (value: any): string {
        if (stack.includes(value)) {
            throw new TypeError('Converting circular structure to FRED')
        }
        stack.push(value)
        const text = value instanceof Tag
            ? serializeTag(value)
            : Array.isArray(value) ? serializeArray(value) : serializeObject(value)
        stack.pop()
        return text
    }

    function serializeObject (value: any): string {
        return brackets('{', '}', () => members(value, propertyList ?? Object.keys(value), gap === '' ? ':' : ': '))
    }

    function serializeArray (value: any[]): string {
        return brackets('[', ']', () => Array.from(value, (_, i) => serializeProperty(String(i), value) ?? 'null'))
    }

    function serializeTag (tag: Tag): string {
        if (typeof tag.name !== 'string' || !isName(tag.name)) {
            throw new TypeError(`FRED: invalid tag name: ${String(tag.name)}`)
        }
        // Metadata is always written on one line.
        const outerGap = gap
        gap = ''
        const attributes = members(tag.meta, Object.keys(tag.meta), '=')
        gap = outerGap
        const meta = attributes.length === 0 ? '' : ` (${attributes.join(outerGap === '' ? ',' : ', ')})`

        const value = serializeProperty('value', tag) ?? 'null'
        return value === 'null' ? `.${tag.name}${meta}` : `${tag.name}${meta} ${value}`
    }

    function members (value: any, keys: string[], delimiter: string): string[] {
        const partial: string[] = []
        for (const key of keys) {
            const text = serializeProperty(key, value)
            if (text !== undefined) {
                partial.push((isName(key) ? key : quoteString(key)) + delimiter + text)
            }
        }
        return partial
    }

    function brackets (open: string, close: string, serializeItems: () => string[]): string {
        const stepback = indent
        indent += gap
        const items = serializeItems()
        const separator = ',\n' + indent
        const text = items.length === 0
            ? open + close
            : gap === ''
                ? open + items.join(',') + close
                : `${open}\n${indent}${items.join(separator)},\n${stepback}${close}`
        indent = stepback
        return text
    }
}

function indentation (space: unknown): string {
    if (space instanceof Number || space instanceof String) {
        space = space.valueOf()
    }
    if (typeof space === 'number') {
        return ' '.repeat(Math.max(0, Math.min(10, Math.floor(space) || 0)))
    }
    return typeof space === 'string' ? space.slice(0, 10) : ''
}

function allowedKeys (replacer: unknown[]): string[] {
    const keys = replacer
        .filter(v => typeof v === 'string' || typeof v === 'number' || v instanceof String || v instanceof Number)
        .map(String)
    return [...new Set(keys)]
}

/** A FRED string, which is a JSON string. Lone surrogates are escaped. */
function quoteString (value: string): string {
    return JSON.stringify(value)
}

function numberText (value: number): string {
    if (Number.isFinite(value)) {
        return String(value)
    }
    return value !== value ? 'nan' : value > 0 ? 'inf' : '-inf'
}

/** The text of an object that is one FRED value (a date or bytes), or
 * undefined for any other object. */
function scalar (value: any): string | undefined {
    if (typeof value !== 'object') {
        return undefined
    }
    if (value instanceof LocalDate || value instanceof LocalTime ||
        value instanceof LocalDateTime || value instanceof OffsetDateTime) {
        return value.toString()
    }
    if (value instanceof Uint8Array) {
        return bytesText(value)
    }
    if (value instanceof Date) {
        // As `toJSON`, an invalid date is null.
        return Number.isNaN(value.getTime()) ? 'null' : checkYear(value.toISOString())
    }
    switch (Object.prototype.toString.call(value)) {
    case '[object Temporal.PlainTime]':
        return value.toString()
    case '[object Temporal.Instant]':
        return checkYear(value.toString())
    case '[object Temporal.PlainDate]':
    case '[object Temporal.PlainDateTime]':
        return checkYear(value.toString({ calendarName: 'never' }))
    case '[object Temporal.ZonedDateTime]':
        return checkYear(value.toString({ calendarName: 'never', timeZoneName: 'never' }))
    }
    return undefined
}

/** FRED years go from 0000 to 9999; ISO 8601 writes others with a sign. */
function checkYear (text: string): string {
    if (text[0] === '+' || text[0] === '-') {
        throw new RangeError(`FRED: year out of range: ${text}`)
    }
    return text
}

function bytesText (bytes: Uint8Array): string {
    let binary = ''
    for (let i = 0; i < bytes.length; i += 0x8000) {
        binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000))
    }
    return `#"${btoa(binary)}"`
}
