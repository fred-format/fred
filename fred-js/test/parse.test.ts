import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
import FRED, { LocalDate, LocalDateTime, LocalTime, OffsetDateTime, parse, Tag } from '../src/index.ts'
import { parseFred } from '../src/parse.ts'

describe('parse', () => {
    it('reads every FRED type', () => {
        assert.deepStrictEqual(parse('{level: .Warn, at: 2026-12-11T03:00:00Z, data: #"aGk=" n: [1_000 0xFF inf]} * z: `a\\b`'), {
            level: new Tag('Warn'),
            at: new OffsetDateTime(new LocalDate(2026, 12, 11), new LocalTime(3, 0, 0), 'Z'),
            data: new Uint8Array([104, 105]),
            n: [1000, 255, Infinity],
            z: 'a\\b',
        })
        assert.deepStrictEqual(parse('1989-10-14T14:35:54.830'),
            new LocalDateTime(new LocalDate(1989, 10, 14), new LocalTime(14, 35, 54, '830')))
        assert.equal(FRED.parse, parse)
    })

    it('reads tags with metadata and nested tags', () => {
        assert.deepStrictEqual(parse('[a (k=1 l=[2]) b () 3, .c (m=.d) {}]'), [
            new Tag('a', new Tag('b', 3), { k: 1, l: [2] }),
            new Tag('c', null, { m: new Tag('d') }),
            {},
        ])
    })

    it('behaves as JSON.parse for JSON documents, with either parser', () => {
        for (const text of ['[1e400, -1e400, 1e-400, -0]', '{"a": 1, "b": 2, "a": 3}', '"\\ud800"', '12345678901234567890',
            '{"__proto__": {"x": 1}, "2": 0, "1": 0}']) {
            assert.deepStrictEqual(parse(text), JSON.parse(text))
            assert.deepStrictEqual(parseFred(text), JSON.parse(text))
        }
        const value = parse('{__proto__: {x: 1}}')
        assert.equal(Object.getPrototypeOf(value), Object.prototype)
        assert.deepStrictEqual(Object.keys(value), ['__proto__'])
    })

    it('reads integers as bigint on request', () => {
        const integers = 'bigint'
        assert.deepStrictEqual(parse('[1, -0, 0xFFFF_FFFF_FFFF_FFFF, 12345678901234567890, 1.0, 1e3, inf]', { integers }),
            [1n, 0n, 0xFFFFFFFFFFFFFFFFn, 12345678901234567890n, 1, 1000, Infinity])
        assert.equal(parse('9007199254740993'), 9007199254740992)
        assert.throws(() => parse('1', { integers: 'int' as any }), TypeError)
    })

    it('is not limited by the call stack', () => {
        for (const [open, close] of ['[]', '{}'].map(s => [s[0] === '{' ? '{a:' : '[', s[1]])) {
            parse(open.repeat(100_000) + '.x' + close.repeat(100_000))
        }
        parse('a '.repeat(100_000) + '1')
    })
})

describe('parse reviver', () => {
    it('is called as in JSON.parse', () => {
        const calls: any[] = []
        const value = parse('{a: [1 2], b: 3}', function (key, value) {
            calls.push([key, Array.isArray(this)])
            return key === 'b' || value === 1 ? undefined : value
        })
        assert.deepStrictEqual(calls, [['0', true], ['1', true], ['a', false], ['b', false], ['', false]])
        // eslint-disable-next-line no-sparse-arrays
        assert.deepStrictEqual(value, { a: [, 2] })
    })

    it('replaces tags, innermost first', () => {
        const reviver = (_: string, value: any) => value instanceof Tag ? [value.name, value.meta, value.value] : value
        assert.deepStrictEqual(parse('Some (k=.None) Some 3', reviver), ['Some', { k: ['None', {}, null] }, ['Some', {}, 3]])
        assert.deepStrictEqual(parse('.None', { reviver, integers: 'bigint' }), ['None', {}, null])
    })

    it('does not enter dates and bytes', () => {
        const keys: string[] = []
        parse('[1989-10-14, 14:35:54, #"aGk="]', (key, value) => { keys.push(key); return value })
        assert.deepStrictEqual(keys, ['0', '1', '2', ''])
    })
})

describe('parse errors', () => {
    const cases: [string, string, number, number][] = [
        ['', 'invalid end of input', 1, 1],
        ['// a', 'invalid end of input', 1, 5],
        ['{\n  a: 1,\n  b: ;\n}', "invalid character ';'", 3, 6],
        ['[1,,2]', "invalid character ','", 1, 4],
        ['[None]', "invalid character ']'", 1, 6],
        ['"a\nb"', "invalid character '\\u000a'", 1, 3],
        ['"\\x"', "invalid character 'x'", 1, 3],
        ["['a']", "invalid character '\\''", 1, 2],
        ['﻿{}', "invalid character '\\ufeff'", 1, 1],
        ['{a: .true}', "invalid character 't'", 1, 6],
        ['[1] 2', "invalid character '2'", 1, 5],
        ['1 * 2', "invalid character '*'", 1, 3],
        ['[2023-02-29]', 'invalid date or time: day out of range', 1, 2],
        ['[24:00:00]', 'invalid date or time: hour out of range', 1, 2],
        ['2023-02-28T00:00:00+24:00', 'invalid date or time: offset out of range', 1, 1],
        ['[#"YQ="]', 'invalid base64 padding', 1, 2],
        ['#"Y"', 'invalid base64 length', 1, 1],
        ['`a', 'invalid end of input', 1, 3],
        ['```\n  a\n b\n  ```', 'raw string line not indented like the closing fence', 1, 1],
    ]
    for (const [text, message, lineNumber, columnNumber] of cases) {
        it(JSON.stringify(text), () => assert.throws(() => parse(text), {
            name: 'SyntaxError',
            message: `FRED: ${message} at ${lineNumber}:${columnNumber}`,
            lineNumber,
            columnNumber,
        }))
    }
})
