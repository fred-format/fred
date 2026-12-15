// The decoder as a filter, for `differential.py`. Each input line is a FRED
// document as a JSON string. Each output line is a JSON object: `value`, the
// decoded value as an envelope, and `texts`, the value written back by
// `stringify`; or `error`.

import { createInterface } from 'node:readline'
import { stringify } from '../src/index.ts'
import { parseFred } from '../src/parse.ts'
import { toEnvelope } from './envelope.ts'

for await (const line of createInterface({ input: process.stdin, crlfDelay: Infinity })) {
    let output
    try {
        const value = parseFred(JSON.parse(line), true)
        const texts = [stringify(value), stringify(value, null, 2)]
        output = `{"value":${JSON.stringify(toEnvelope(value))},"texts":${JSON.stringify(texts)}}`
    } catch (error) {
        if (!(error instanceof SyntaxError)) {
            throw error
        }
        output = JSON.stringify({ error: error.message })
    }
    console.log(output)
}
