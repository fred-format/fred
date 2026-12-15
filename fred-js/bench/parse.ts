// Parse speed of fred-js against `JSON.parse` and json5, in MB/s.
//
//     npm run bench [-- CORPUS_FOLDER]
//
// The corpus is the one of fred-rs (`fred-rs/fetch-corpus.sh`). Each file is
// read as it is and with its keys unquoted, which json5 reads but
// `JSON.parse` does not. The small document measures the cost of a call.
//
// The result is the best of many short samples, which other processes
// disturb less than a mean or a median. Run it on an idle machine anyway:
// the load average is printed with the results.

import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { availableParallelism, loadavg } from 'node:os'
import { join } from 'node:path'
import JSON5 from 'json5'
import { parse } from '../src/index.ts'
import { parseFred } from '../src/parse.ts'

const CORPUS = process.argv[2] ?? new URL('../../fred-rs/data', import.meta.url).pathname
const FILES = ['apache_builds', 'canada', 'citm_catalog', 'github_events', 'twitter']
const SAMPLE_MS = 1
const BUDGET_MS = 1000 // for each parser and document
const MIN_SAMPLES = 8

const SMALL = JSON.stringify({
    name: 'api', port: 8080, debug: false, timeout: 2.5, hosts: ['10.0.0.1', '10.0.0.2'], log: { level: 'warn', file: null },
}, null, 2)

type Parser = (text: string) => unknown
const PARSERS: Record<string, Parser> = {
    'JSON.parse': text => JSON.parse(text),
    'fred-js': text => parse(text),
    'fred-js, no native': text => parseFred(text),
    json5: text => JSON5.parse(text),
}

function unquoteKeys (json: string): string {
    return json.replace(/(?<!\\)"(?!(?:true|false|null|inf|nan)")([A-Za-z_][A-Za-z0-9_]*)"(?=\s*:)/g, '$1')
}

let sink: unknown

/** Milliseconds per call, in one sample. */
function sample (parser: Parser, text: string, calls: number): number {
    const start = performance.now()
    for (let i = 0; i < calls; i++) {
        sink = parser(text)
    }
    return (performance.now() - start) / calls
}

/** Best time of each parser, with the samples interleaved. */
function measure (text: string, names: string[]): Map<string, number> {
    const states = names.map(name => ({ name, parser: PARSERS[name], best: Infinity, calls: 1, spent: 0, samples: 0 }))
    let pending = states
    while (pending.length > 0) {
        for (const state of pending) {
            const time = sample(state.parser, text, state.calls)
            state.spent += time * state.calls
            state.samples++
            state.best = Math.min(state.best, time)
            state.calls = Math.max(1, Math.round(SAMPLE_MS / state.best))
        }
        pending = pending.filter(state => state.spent < BUDGET_MS || state.samples < MIN_SAMPLES)
    }
    return new Map(states.map(state => [state.name, state.best]))
}

const names = Object.keys(PARSERS)
const load = () => `load ${loadavg()[0].toFixed(1)} on ${availableParallelism()} CPUs`
console.log(`Node ${process.version}, best time, MB/s, ${load()}`)
console.log(['document'.padEnd(26), 'KB'.padStart(6), ...names.map(name => name.padStart(20))].join(''))

const documents: [string, string][] = [['small config', SMALL],
    ...FILES.map(name => [name, readFileSync(join(CORPUS, `${name}.json`), 'utf8')] as [string, string])]
for (const [suffix, convert] of [['', (text: string) => text], [', bare keys', unquoteKeys]] as const) {
    for (const [name, json] of documents) {
        const text = convert(json)
        const readers = names.filter(parser => suffix === '' || parser !== 'JSON.parse')
        for (const parser of readers) {
            assert.deepStrictEqual(PARSERS[parser](text), JSON.parse(json))
        }
        const bytes = Buffer.byteLength(text)
        const times = measure(text, readers)
        const cells = names.map(parser => {
            const time = times.get(parser)
            return (time === undefined ? '-' : (bytes / 1e3 / time).toFixed(1)).padStart(20)
        })
        console.log([(name + suffix).padEnd(26), (bytes / 1e3).toFixed(1).padStart(6), ...cells].join(''))
    }
}
assert.notEqual(sink, undefined)
console.log(`finished with ${load()}`)
