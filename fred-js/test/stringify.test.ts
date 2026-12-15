import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
import { LocalDate, parse, stringify, Tag } from '../src/index.ts'

function withMethods (methods: object): any {
    return Object.create(methods)
}

describe('stringify', () => {
    describe('(value)', () => {
        describe('objects', () => {
            it('stringifies empty objects', () => assert.deepStrictEqual(
                stringify({}),
                '{}'
            ))

            it('stringifies unquoted property names', () => assert.deepStrictEqual(
                stringify({a: 1}),
                '{a:1}'
            ))

            it('stringifies property names that need quotes', () => assert.deepStrictEqual(
                stringify({'a-b': 1, 'b c': 2, inf: 3}),
                '{a-b:1,"b c":2,"inf":3}'
            ))

            it('stringifies property names with an apostrophe', () => assert.deepStrictEqual(
                stringify({"a'": 1}),
                `{"a'":1}`
            ))

            it('stringifies empty string property names', () => assert.deepStrictEqual(
                stringify({'': 1}),
                '{"":1}'
            ))

            it('stringifies special character property names', () => assert.deepStrictEqual(
                stringify({$_: 1, _$: 2, 'a\u200C': 3}),
                '{"$_":1,_$:2,a\u200C:3}'
            ))

            it('stringifies unicode property names', () => assert.deepStrictEqual(
                stringify({'ùńîċõďë': 9}),
                '{ùńîċõďë:9}'
            ))

            it('stringifies escaped property names', () => assert.deepStrictEqual(
                stringify({'\\\b\f\n\r\t\v\0\x01': 1}),
                '{"\\\\\\b\\f\\n\\r\\t\\u000b\\u0000\\u0001":1}'
            ))

            it('stringifies multiple properties', () => assert.deepStrictEqual(
                stringify({abc: 1, def: 2}),
                '{abc:1,def:2}'
            ))

            it('stringifies nested objects', () => assert.deepStrictEqual(
                stringify({a: {b: 2}}),
                '{a:{b:2}}'
            ))
        })

        describe('arrays', () => {
            it('stringifies empty arrays', () => assert.deepStrictEqual(
                stringify([]),
                '[]'
            ))

            it('stringifies array values', () => assert.deepStrictEqual(
                stringify([1]),
                '[1]'
            ))

            it('stringifies multiple array values', () => assert.deepStrictEqual(
                stringify([1, 2]),
                '[1,2]'
            ))

            it('stringifies nested arrays', () => assert.deepStrictEqual(
                stringify([1, [2, 3]]),
                '[1,[2,3]]'
            ))
        })

        it('stringifies nulls', () => assert.deepStrictEqual(
            stringify(null),
            'null'
        ))

        it('returns undefined for functions', () => assert.deepStrictEqual(
            stringify(() => {}),
            undefined
        ))

        it('ignores function properties', () => assert.deepStrictEqual(
            stringify({a () {}}),
            '{}'
        ))

        it('returns null for functions in arrays', () => assert.deepStrictEqual(
            stringify([() => {}]),
            '[null]'
        ))

        describe('Booleans', () => {
            it('stringifies true', () => assert.deepStrictEqual(
                stringify(true),
                'true'
            ))

            it('stringifies false', () => assert.deepStrictEqual(
                stringify(false),
                'false'
            ))

            it('stringifies true Boolean objects', () => assert.deepStrictEqual(
                stringify(new Boolean(true)),
                'true'
            ))

            it('stringifies false Boolean objects', () => assert.deepStrictEqual(
                stringify(new Boolean(false)),
                'false'
            ))
        })

        describe('numbers', () => {
            it('stringifies numbers', () => assert.deepStrictEqual(
                stringify(-1.2),
                '-1.2'
            ))

            it('stringifies non-finite numbers', () => assert.deepStrictEqual(
                stringify([Infinity, -Infinity, NaN]),
                '[inf,-inf,nan]'
            ))

            it('stringifies Number objects', () => assert.deepStrictEqual(
                stringify(new Number(-1.2)),
                '-1.2'
            ))
        })

        describe('strings', () => {
            it('stringifies strings', () => assert.deepStrictEqual(
                stringify('abc'),
                '"abc"'
            ))

            it('stringifies quotes', () => assert.deepStrictEqual(
                stringify(`a'b"c`),
                `"a'b\\"c"`
            ))

            it('stringifies escaped characters', () => assert.deepStrictEqual(
                stringify('\\\b\f\n\r\t\v\0\x0f'),
                '"\\\\\\b\\f\\n\\r\\t\\u000b\\u0000\\u000f"'
            ))

            it('stringifies String objects', () => assert.deepStrictEqual(
                stringify(new String('abc')),
                '"abc"'
            ))
        })

        it('stringifies using user defined toJSON methods', () => {
            const value = withMethods({toJSON () { return {a: 1, b: 2} }})
            assert.strictEqual(stringify(value), '{a:1,b:2}')
        })

        it('stringifies using user defined toJSON(key) methods', () => {
            const value = withMethods({toJSON (key: string) { return (key === 'a') ? 1 : 2 }})
            assert.strictEqual(stringify({a: value, b: value}), '{a:1,b:2}')
        })

        it('stringifies using toFRED methods', () => {
            const value = withMethods({toFRED () { return {a: 1, b: 2} }})
            assert.strictEqual(stringify(value), '{a:1,b:2}')
        })

        it('stringifies using toFRED(key) methods', () => {
            const value = withMethods({toFRED (key: string) { return (key === 'a') ? 1 : 2 }})
            assert.strictEqual(stringify({a: value, b: value}), '{a:1,b:2}')
        })

        it('calls toFRED instead of toJSON if both are defined', () => {
            const value = withMethods({
                toJSON () { return {a: 1, b: 2} },
                toFRED () { return {a: 2, b: 2} },
            })
            assert.strictEqual(stringify(value), '{a:2,b:2}')
        })

        it('throws on circular objects', () => {
            const a: any = {}
            a.a = a
            assert.throws(() => { stringify(a) }, /circular structure to FRED/)
        })

        it('throws on circular arrays', () => {
            const a: any[] = []
            a[0] = a
            assert.throws(() => { stringify(a) }, /circular structure to FRED/)
        })
    })

    describe('(value, null, space)', () => {
        it('does not indent when no value is provided', () => assert.deepStrictEqual(
            stringify([1]),
            '[1]'
        ))

        it('does not indent when 0 is provided', () => assert.deepStrictEqual(
            stringify([1], null, 0),
            '[1]'
        ))

        it('does not indent when an empty string is provided', () => assert.deepStrictEqual(
            stringify([1], null, ''),
            '[1]'
        ))

        it('indents n spaces when a number is provided', () => assert.deepStrictEqual(
            stringify([1], null, 2),
            '[\n  1,\n]'
        ))

        it('does not indent more than 10 spaces when a number is provided', () => assert.deepStrictEqual(
            stringify([1], null, 11),
            '[\n          1,\n]'
        ))

        it('indents with the string provided', () => assert.deepStrictEqual(
            stringify([1], null, '\t'),
            '[\n\t1,\n]'
        ))

        it('does not indent more than 10 characters of the string provided', () => assert.deepStrictEqual(
            stringify([1], null, '           '),
            '[\n          1,\n]'
        ))

        it('indents in arrays', () => assert.deepStrictEqual(
            stringify([1], null, 2),
            '[\n  1,\n]'
        ))

        it('indents in nested arrays', () => assert.deepStrictEqual(
            stringify([1, [2], 3], null, 2),
            '[\n  1,\n  [\n    2,\n  ],\n  3,\n]'
        ))

        it('indents in objects', () => assert.deepStrictEqual(
            stringify({a: 1}, null, 2),
            '{\n  a: 1,\n}'
        ))

        it('indents in nested objects', () => assert.deepStrictEqual(
            stringify({a: {b: 2}}, null, 2),
            '{\n  a: {\n    b: 2,\n  },\n}'
        ))

        it('accepts Number objects', () => assert.deepStrictEqual(
            stringify([1], null, new Number(2) as any),
            '[\n  1,\n]'
        ))

        it('accepts String objects', () => assert.deepStrictEqual(
            stringify([1], null, new String('\t') as any),
            '[\n\t1,\n]'
        ))
    })

    describe('(value, replacer)', () => {
        it('filters keys when an array is provided', () => assert.deepStrictEqual(
            stringify({a: 1, b: 2, 3: 3}, ['a', 3]),
            '{a:1,"3":3}'
        ))

        it('only filters string and number keys when an array is provided', () => assert.deepStrictEqual(
            stringify({a: 1, b: 2, 3: 3, false: 4}, ['a', 3, false] as any),
            '{a:1,"3":3}'
        ))

        it('accepts String and Number objects when an array is provided', () => assert.deepStrictEqual(
            stringify({a: 1, b: 2, 3: 3}, [new String('a'), new Number(3)] as any),
            '{a:1,"3":3}'
        ))

        it('replaces values when a function is provided', () => assert.deepStrictEqual(
            stringify({a: 1, b: 2}, (key, value) => (key === 'a') ? 2 : value),
            '{a:2,b:2}'
        ))

        it('sets `this` to the parent value', () => assert.deepStrictEqual(
            stringify({a: {b: 1}}, function (k, v) { return (k === 'b' && this.b) ? 2 : v }),
            '{a:{b:2}}'
        ))

        it('is called after toJSON', () => {
            const value = withMethods({toJSON () { return {a: 1, b: 2} }})
            assert.strictEqual(
                stringify(value, (key, value) => (key === 'a') ? 2 : value),
                '{a:2,b:2}'
            )
        })

        it('is called after toFRED', () => {
            const value = withMethods({toFRED () { return {a: 1, b: 2} }})
            assert.strictEqual(
                stringify(value, (key, value) => (key === 'a') ? 2 : value),
                '{a:2,b:2}'
            )
        })

        it('does not affect space when calls are nested', () => assert.deepStrictEqual(
            stringify(
                {a: 1},
                (key, value) => {
                    stringify({}, null, 4)
                    return value
                },
                2
            ),
            '{\n  a: 1,\n}'
        ))
    })

    describe('(value, options)', () => {
        it('accepts replacer as an option', () => assert.deepStrictEqual(
            stringify({a: 1, b: 2, 3: 3}, {replacer: ['a', 3]}),
            '{a:1,"3":3}'
        ))

        it('accepts space as an option', () => assert.deepStrictEqual(
            stringify([1], {space: 2}),
            '[\n  1,\n]'
        ))
    })

    describe('FRED values', () => {
        it('stringifies tags', () => {
            assert.equal(stringify([new Tag('Some', 2), new Tag('None'), new Tag('a', new Tag('b', [1]), { 'k k': 1, l: [2] })]),
                '[Some 2,.None,a ("k k"=1,l=[2]) b [1]]')
            assert.equal(stringify(new Tag('img', undefined, { src: 'a.png' })), '.img (src="a.png")')
            for (const name of ['', 'a b', 'null', '1a']) {
                assert.throws(() => stringify(new Tag(name)), TypeError)
            }
        })

        it('writes metadata on one line', () => assert.equal(
            stringify(new Tag('a', { b: 1 }, { k: [1, 2], l: 3 }), null, 2),
            'a (k=[1,2], l=3) {\n  b: 1,\n}'
        ))

        it('does not filter metadata with a list of keys', () => assert.equal(
            stringify({ a: new Tag('x', { a: 1, b: 2 }, { b: 3 }), b: 4 }, ['a']),
            '{a:x (b=3) {a:1}}'
        ))

        it('calls the replacer for metadata, then the value of a tag', () => {
            const keys: string[] = []
            const text = stringify(new Tag('a', 1, { k: 2 }), (key, value) => {
                keys.push(key)
                return value === 1 ? undefined : value
            })
            assert.deepStrictEqual(keys, ['', 'k', 'value'])
            assert.equal(text, '.a (k=2)')
        })

        it('finds circular tags', () => {
            const tag = new Tag('a')
            tag.value = [tag]
            assert.throws(() => stringify(tag), /circular/)
        })

        it('stringifies bytes', () => {
            assert.equal(stringify([new Uint8Array([104, 105]), Buffer.from('a'), new Uint8Array()]), '[#"aGk=",#"YQ==",#""]')
            const bytes = new Uint8Array(100_000).map((_, i) => i)
            assert.deepStrictEqual(parse(stringify(bytes)), bytes)
        })

        it('stringifies dates and bigints', () => {
            assert.equal(stringify([new LocalDate(1989, 10, 14), 2n ** 64n]), '[1989-10-14,18446744073709551616]')
            assert.equal(stringify([new Date('2016-01-01'), new Date(NaN)]), '[2016-01-01T00:00:00.000Z,null]')
            assert.throws(() => stringify(new Date(8e15)), RangeError)
        })

        it('stringifies Temporal values', { skip: !('Temporal' in globalThis) }, () => {
            const { Temporal } = globalThis as any
            const zoned = Temporal.ZonedDateTime.from('1989-10-14T14:35:54-03:00[America/Sao_Paulo]')
            assert.equal(
                stringify([zoned, zoned.toInstant(), zoned.toPlainDateTime(), zoned.toPlainDate().withCalendar('hebrew'), zoned.toPlainTime()]),
                '[1989-10-14T14:35:54-03:00,1989-10-14T17:35:54Z,1989-10-14T14:35:54,1989-10-14,14:35:54]'
            )
        })

        it('escapes lone surrogates', () => assert.equal(stringify('\ud800'), '"\\ud800"'))
    })
})
