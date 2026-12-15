import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
import { LocalDate, LocalTime, OffsetDateTime, parse } from '../src/index.ts'

describe('date and time classes', () => {
    it('check their ranges', () => {
        for (const make of [
            () => new LocalDate(2023, 2, 29), () => new LocalDate(1900, 2, 29), () => new LocalDate(10000, 1, 1),
            () => new LocalDate(2023, 1.5, 1), () => new LocalTime(0, 0, 61), () => new LocalTime(0, 0, 0, '.5'),
            () => new OffsetDateTime(new LocalDate(2023, 1, 1), new LocalTime(0, 0, 0), 'z'),
        ]) {
            assert.throws(make, RangeError)
        }
        assert.equal(String(new LocalDate(2000, 2, 29)), '2000-02-29')
        assert.equal(String(new LocalDate(0, 1, 1)), '0000-01-01')
    })

    it('convert to Date', () => {
        assert.equal(parse('1989-10-14T14:35:54.8399-03:00').toDate().toISOString(), '1989-10-14T17:35:54.839Z')
        assert.equal(parse('0000-01-01T00:00:00-00:00').toDate().toISOString(), '0000-01-01T00:00:00.000Z')
        assert.equal(parse('0050-01-01T00:00:00.5z').toDate().toISOString(), '0050-01-01T00:00:00.500Z')
        assert.throws(() => parse('2016-12-31T23:59:60Z').toDate(), RangeError)
    })

    it('are strings in JSON', () => {
        const texts = ['1989-10-14', '14:35:60.123456789012', '1989-10-14T14:35:54', '1989-10-14T14:35:54-00:00']
        assert.deepStrictEqual(JSON.parse(JSON.stringify(parse(`[${texts}]`))), texts)
    })

    it('convert to Temporal', { skip: !('Temporal' in globalThis) }, () => {
        const convert = (text: string) => String(parse(text).toTemporal())
        assert.equal(convert('1989-10-14'), '1989-10-14')
        assert.equal(convert('14:35:54.1234567890'), '14:35:54.123456789')
        assert.equal(convert('1989-10-14T14:35:54'), '1989-10-14T14:35:54')
        assert.equal(convert('1989-10-14T14:35:54Z'), '1989-10-14T14:35:54+00:00[UTC]')
        assert.equal(convert('1989-10-14T14:35:54-03:00'), '1989-10-14T14:35:54-03:00[-03:00]')
        for (const text of ['23:59:60', '00:00:00.1234567891']) {
            assert.throws(() => parse(text).toTemporal(), RangeError)
        }
    })

    it('reject the conversion when there is no Temporal', { skip: 'Temporal' in globalThis }, () => {
        assert.throws(() => parse('1989-10-14').toTemporal(), TypeError)
    })
})
