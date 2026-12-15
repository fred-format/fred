// Classes for the FRED values JavaScript has no type for. They hold any
// valid FRED value, including those `Date` and `Temporal` cannot: second 60
// and fractions of any length.

/** A type of the global `Temporal`, or `unknown` when the `lib` of the
 * project does not declare it. */
type TemporalType<Name extends string> =
    typeof globalThis extends { Temporal: Record<Name, { from (item: any): infer T }> } ? T : unknown

/** A tagged value: `name (meta) value`. FRED gives tags no meaning. A nullary
 * tag (`.Warn`) is the same value as `Warn null`: `new Tag('Warn')`. */
export class Tag<T = any> {
    name: string
    value: T
    meta: Record<string, any>

    constructor (name: string, value: T = null as T, meta: Record<string, any> = {}) {
        this.name = name
        this.value = value
        this.meta = meta
    }
}

/** A date with no time or offset: `1989-10-14`. */
export class LocalDate {
    readonly year: number
    readonly month: number
    readonly day: number

    constructor (year: number, month: number, day: number) {
        check('year', year, 0, 9999)
        check('month', month, 1, 12)
        check('day', day, 1, daysInMonth(year, month))
        this.year = year
        this.month = month
        this.day = day
    }

    toString (): string {
        return `${pad(this.year, 4)}-${pad(this.month, 2)}-${pad(this.day, 2)}`
    }

    toJSON (): string {
        return this.toString()
    }

    toTemporal (): TemporalType<'PlainDate'> {
        return temporal().PlainDate.from(this.toString())
    }
}

/** A time of day with no date or offset: `14:35:54.83`. */
export class LocalTime {
    readonly hour: number
    readonly minute: number
    /** 0 to 60; 60 is a leap second. */
    readonly second: number
    /** The digits after the decimal point, as written; `''` if none. */
    readonly fraction: string

    constructor (hour: number, minute: number, second: number, fraction = '') {
        check('hour', hour, 0, 23)
        check('minute', minute, 0, 59)
        check('second', second, 0, 60)
        if (!/^[0-9]*$/.test(fraction)) {
            throw new RangeError(`invalid fraction of a second: '${fraction}'`)
        }
        this.hour = hour
        this.minute = minute
        this.second = second
        this.fraction = fraction
    }

    toString (): string {
        const time = `${pad(this.hour, 2)}:${pad(this.minute, 2)}:${pad(this.second, 2)}`
        return this.fraction === '' ? time : `${time}.${this.fraction}`
    }

    toJSON (): string {
        return this.toString()
    }

    /** Throws a RangeError for second 60 or more than nanoseconds. */
    toTemporal (): TemporalType<'PlainTime'> {
        return temporal().PlainTime.from(temporalTime(this))
    }
}

/** A date and a time with no offset: `1989-10-14T14:35:54`. */
export class LocalDateTime {
    readonly date: LocalDate
    readonly time: LocalTime

    constructor (date: LocalDate, time: LocalTime) {
        this.date = date
        this.time = time
    }

    toString (): string {
        return `${this.date}T${this.time}`
    }

    toJSON (): string {
        return this.toString()
    }

    /** Throws a RangeError for second 60 or more than nanoseconds. */
    toTemporal (): TemporalType<'PlainDateTime'> {
        return temporal().PlainDateTime.from(`${this.date}T${temporalTime(this.time)}`)
    }
}

/** A date and a time with an offset: `1989-10-14T14:35:54-03:00`. */
export class OffsetDateTime {
    readonly date: LocalDate
    readonly time: LocalTime
    /** `Z` or `+hh:mm`, `-hh:mm`. */
    readonly offset: string

    constructor (date: LocalDate, time: LocalTime, offset: string) {
        if (!/^(?:Z|[+-](?:[01][0-9]|2[0-3]):[0-5][0-9])$/.test(offset)) {
            throw new RangeError('offset out of range')
        }
        this.date = date
        this.time = time
        this.offset = offset
    }

    toString (): string {
        return `${this.date}T${this.time}${this.offset}`
    }

    toJSON (): string {
        return this.toString()
    }

    /** The instant, truncated to milliseconds. Throws a RangeError for
     * second 60. */
    toDate (): Date {
        rejectLeapSecond(this.time)
        const { hour, minute, second, fraction } = this.time
        const time = new LocalTime(hour, minute, second, (fraction + '000').slice(0, 3))
        return new Date(`${this.date}T${time}${this.offset.replace('-00:00', 'Z')}`)
    }

    /** A `ZonedDateTime` whose time zone is the offset (UTC for `Z`). Throws
     * a RangeError for second 60 or more than nanoseconds. */
    toTemporal (): TemporalType<'ZonedDateTime'> {
        const offset = this.offset === '-00:00' ? 'Z' : this.offset
        const zone = offset === 'Z' ? 'UTC' : offset
        return temporal().ZonedDateTime.from(`${this.date}T${temporalTime(this.time)}${offset}[${zone}]`)
    }
}

function check (field: string, value: number, min: number, max: number) {
    if (!Number.isInteger(value) || value < min || value > max) {
        throw new RangeError(`${field} out of range`)
    }
}

/** Proleptic Gregorian. */
function daysInMonth (year: number, month: number): number {
    if (month === 2) {
        return year % 4 === 0 && (year % 100 !== 0 || year % 400 === 0) ? 29 : 28
    }
    return month === 4 || month === 6 || month === 9 || month === 11 ? 30 : 31
}

function pad (value: number, width: number): string {
    return String(value).padStart(width, '0')
}

function temporal (): any {
    const api = (globalThis as any).Temporal
    if (api === undefined) {
        throw new TypeError('This JavaScript runtime has no Temporal')
    }
    return api
}

function rejectLeapSecond (time: LocalTime) {
    // Temporal would read it as second 59 without a warning.
    if (time.second === 60) {
        throw new RangeError('second 60 cannot be converted')
    }
}

function temporalTime (time: LocalTime): string {
    rejectLeapSecond(time)
    return new LocalTime(time.hour, time.minute, time.second, time.fraction.replace(/0+$/, '')).toString()
}
