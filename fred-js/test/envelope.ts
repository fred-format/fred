// The expected `.json` files of `test-suite/fred/` write FRED-only values as
// envelopes (`{"$tag": ...}`, `{"$date": ...}`; spec/fred.md, appendix B).

import { LocalDate, LocalDateTime, LocalTime, OffsetDateTime, Tag } from '../src/index.ts'

/** The envelope form of a decoded value, as JSON text. */
export function toEnvelope (value: any): string {
    if (Array.isArray(value)) {
        return `[${value.map(toEnvelope).join(',')}]`
    }
    if (value instanceof Tag) {
        const meta = Object.keys(value.meta).length === 0 ? '' : `"$meta":${toEnvelope(value.meta)},`
        return `{"$tag":${JSON.stringify(value.name)},${meta}"$value":${toEnvelope(value.value)}}`
    }
    if (value instanceof LocalDate) {
        return `{"$date":"${value}"}`
    }
    if (value instanceof LocalTime) {
        return `{"$time":"${value}"}`
    }
    if (value instanceof LocalDateTime || value instanceof OffsetDateTime) {
        return `{"$datetime":"${value}"}`
    }
    if (value instanceof Uint8Array) {
        return `{"$bytes":"${Buffer.from(value).toString('base64')}"}`
    }
    if (typeof value === 'bigint') {
        return String(value)
    }
    if (typeof value === 'number') {
        if (!Number.isFinite(value)) {
            return `{"$float":"${value !== value ? 'nan' : value > 0 ? 'inf' : '-inf'}"}`
        }
        // With integers as bigint, a number was written with a fraction or exponent.
        const text = Object.is(value, -0) ? '-0' : String(value)
        return /[.e]/.test(text) ? text : `${text}.0`
    }
    if (value !== null && typeof value === 'object') {
        return `{${Object.keys(value).map(key => `${JSON.stringify(key)}:${toEnvelope(value[key])}`).join(',')}}`
    }
    return JSON.stringify(value)
}
