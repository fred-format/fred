// The shared suites: JSON conformance and the FRED corpus.

import assert from 'node:assert/strict'
import { readdirSync, readFileSync } from 'node:fs'
import { describe, it } from 'node:test'
import { parse } from '../src/index.ts'
import { parseFred } from '../src/parse.ts'
import { toEnvelope } from './envelope.ts'

const ROOT = new URL('../../test-suite/', import.meta.url)
const JSON_SUITE = new URL('json/jsontestsuite/test_parsing/', ROOT)
const SIMD_JSON = new URL('json/simd-json/', ROOT)
const FRED_SUITE = new URL('fred/', ROOT)

function files (directory: URL, suffix: string): string[] {
    const names = readdirSync(directory).filter(name => name.endsWith(suffix)).sort()
    assert.notEqual(names.length, 0)
    return names
}

/** The file as text; invalid UTF-8 throws, as invalid FRED (spec 8.1). */
function read (directory: URL, name: string): string {
    return new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(readFileSync(new URL(name, directory)))
}

const validFred = new Set(read(ROOT, 'json/valid-fred.txt').split('\n').map(line => line.split(/[ #]/)[0]).filter(Boolean))

/** `parse` gives JSON documents to the native parser, so each case also runs
 * on the FRED parser alone. */
function rejects (directory: URL, name: string) {
    assert.throws(() => parse(read(directory, name)))
    assert.throws(() => parseFred(read(directory, name)))
}

describe('JSONTestSuite', () => {
    for (const name of files(JSON_SUITE, '.json')) {
        it(name, () => {
            if (name.startsWith('y_')) {
                const text = read(JSON_SUITE, name)
                assert.deepStrictEqual(parse(text), JSON.parse(text))
                assert.deepStrictEqual(parseFred(text), JSON.parse(text))
            } else if (validFred.has(name)) {
                parse(read(JSON_SUITE, name))
            } else if (name.startsWith('n_')) {
                rejects(JSON_SUITE, name)
            } else {
                // Implementation-defined: the same as `JSON.parse`.
                const outcome = (parser: (text: string) => any) => {
                    try {
                        return parser(read(JSON_SUITE, name))
                    } catch {
                        return 'error'
                    }
                }
                assert.deepStrictEqual(outcome(parseFred), outcome(JSON.parse))
            }
        })
    }
})

describe('simd-json', () => {
    for (const name of files(new URL('pass/', SIMD_JSON), '.json')) {
        it(`pass/${name}`, () => {
            const text = read(new URL('pass/', SIMD_JSON), name)
            assert.deepStrictEqual(parseFred(text), JSON.parse(text))
        })
    }
})

describe('FRED suite', () => {
    const valid = new URL('valid/', FRED_SUITE)
    const invalid = new URL('invalid/', FRED_SUITE)
    for (const name of files(valid, '.fred')) {
        it(`valid/${name}`, () => {
            const text = read(valid, name)
            const expected = normalize(parse(read(valid, name.replace(/\.fred$/, '.json')), { integers: 'bigint' }))
            assert.deepStrictEqual(normalize(parse(toEnvelope(parse(text, { integers: 'bigint' })), { integers: 'bigint' })), expected)
        })
    }
    for (const name of files(invalid, '.fred')) {
        it(`invalid/${name}`, () => rejects(invalid, name))
    }
})

/** Numbers as `number`, and `t` and `z` in date-times in upper case. */
function normalize (value: any): any {
    if (typeof value === 'bigint') {
        return Number.isSafeInteger(Number(value)) ? Number(value) : value
    }
    if (Array.isArray(value)) {
        return value.map(normalize)
    }
    if (value !== null && typeof value === 'object') {
        return Object.fromEntries(Object.entries(value).map(([key, item]) =>
            [key, key === '$datetime' ? String(item).toUpperCase() : normalize(item)]))
    }
    return value
}
