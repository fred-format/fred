import assert from 'node:assert/strict'
import { describe, it } from 'node:test'
import JSON5 from '../src/index.ts'

describe('JSON5', () => {
    describe('#parse()', () => {
        describe('errors', () => {
            it('throws on empty documents', () => assert.throws(
                () => { JSON5.parse('') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 1,
                }
            ))

            it('throws on documents with only comments', () => assert.throws(
                () => { JSON5.parse('//a') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on incomplete single line comments', () => assert.throws(
                () => { JSON5.parse('/a') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on unterminated multiline comments', () => assert.throws(
                () => { JSON5.parse('/*') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on unterminated multiline comment closings', () => assert.throws(
                () => { JSON5.parse('/**') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on invalid characters in values', () => assert.throws(
                () => { JSON5.parse('a') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 1,
                }
            ))

            it('throws on invalid characters in identifier start escapes', () => assert.throws(
                () => { JSON5.parse('{\\a:1}') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid identifier start characters', () => assert.throws(
                () => { JSON5.parse('{\\u0021:1}') },
                {
                    message: /^JSON5: invalid identifier character/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on invalid characters in identifier continue escapes', () => assert.throws(
                () => { JSON5.parse('{a\\a:1}') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on invalid identifier continue characters', () => assert.throws(
                () => { JSON5.parse('{a\\u0021:1}') },
                {
                    message: /^JSON5: invalid identifier character/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid characters following a sign', () => assert.throws(
                () => { JSON5.parse('-a') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on invalid characters following a leading decimal point', () => assert.throws(
                () => { JSON5.parse('.a') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on invalid characters following an exponent indicator', () => assert.throws(
                () => { JSON5.parse('1ea') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid characters following an exponent sign', () => assert.throws(
                () => { JSON5.parse('1e-a') },
                {
                    message: /^JSON5: invalid character 'a'/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on invalid characters following a hexadecimal indicator', () => assert.throws(
                () => { JSON5.parse('0xg') },
                {
                    message: /^JSON5: invalid character 'g'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid new lines in strings', () => assert.throws(
                () => { JSON5.parse('"\n"') },
                {
                    message: /^JSON5: invalid character '\\n'/,
                    lineNumber: 2,
                    columnNumber: 0,
                }
            ))

            it('throws on unterminated strings', () => assert.throws(
                () => { JSON5.parse('"') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on invalid identifier start characters in property names', () => assert.throws(
                () => { JSON5.parse('{!:1}') },
                {
                    message: /^JSON5: invalid character '!'/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on invalid characters following a property name', () => assert.throws(
                () => { JSON5.parse('{a!1}') },
                {
                    message: /^JSON5: invalid character '!'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid characters following a property value', () => assert.throws(
                () => { JSON5.parse('{a:1!}') },
                {
                    message: /^JSON5: invalid character '!'/,
                    lineNumber: 1,
                    columnNumber: 5,
                }
            ))

            it('throws on invalid characters following an array value', () => assert.throws(
                () => { JSON5.parse('[1!]') },
                {
                    message: /^JSON5: invalid character '!'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid characters in literals', () => assert.throws(
                () => { JSON5.parse('tru!') },
                {
                    message: /^JSON5: invalid character '!'/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on unterminated escapes', () => assert.throws(
                () => { JSON5.parse('"\\') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on invalid first digits in hexadecimal escapes', () => assert.throws(
                () => { JSON5.parse('"\\xg"') },
                {
                    message: /^JSON5: invalid character 'g'/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on invalid second digits in hexadecimal escapes', () => assert.throws(
                () => { JSON5.parse('"\\x0g"') },
                {
                    message: /^JSON5: invalid character 'g'/,
                    lineNumber: 1,
                    columnNumber: 5,
                }
            ))

            it('throws on invalid unicode escapes', () => assert.throws(
                () => { JSON5.parse('"\\u000g"') },
                {
                    message: /^JSON5: invalid character 'g'/,
                    lineNumber: 1,
                    columnNumber: 7,
                }
            ))

            for (let i = 1; i <= 9; i++) {
                it(`throws on escaped digit ${i}`, () => assert.throws(
                    () => { JSON5.parse(`'\\${i}'`) },
                    {
                        message: /^JSON5: invalid character '\d'/,
                        lineNumber: 1,
                        columnNumber: 3,
                    }
                ))
            }

            it('throws on octal escapes', () => assert.throws(
                () => { JSON5.parse("'\\01'") },
                {
                    message: /^JSON5: invalid character '1'/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on multiple values', () => assert.throws(
                () => { JSON5.parse('1 2') },
                {
                    message: /^JSON5: invalid character '2'/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws with control characters escaped in the message', () => assert.throws(
                () => { JSON5.parse('\x01') },
                {
                    message: /^JSON5: invalid character '\\x01'/,
                    lineNumber: 1,
                    columnNumber: 1,
                }
            ))

            it('throws on unclosed objects before property names', () => assert.throws(
                () => { JSON5.parse('{') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on unclosed objects after property names', () => assert.throws(
                () => { JSON5.parse('{a') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))

            it('throws on unclosed objects before property values', () => assert.throws(
                () => { JSON5.parse('{a:') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 4,
                }
            ))

            it('throws on unclosed objects after property values', () => assert.throws(
                () => { JSON5.parse('{a:1') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 5,
                }
            ))

            it('throws on unclosed arrays before values', () => assert.throws(
                () => { JSON5.parse('[') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 2,
                }
            ))

            it('throws on unclosed arrays after values', () => assert.throws(
                () => { JSON5.parse('[1') },
                {
                    message: /^JSON5: invalid end of input/,
                    lineNumber: 1,
                    columnNumber: 3,
                }
            ))
        })
    })
})
