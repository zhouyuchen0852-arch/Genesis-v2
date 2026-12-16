import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import {randomUUID} from 'node:crypto'
import {existsSync, readFileSync, unlinkSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {fileURLToPath} from 'node:url'

import {run} from '../nodejs/src/engine.mjs'

// This optional check is the only test that needs both projects.
const checker = fileURLToPath(new URL('../cpp/bin/genesis-check.exe', import.meta.url))
if (!existsSync(checker)) throw Error('请先在 cpp 目录执行 mingw32-make all')
const reference = project => JSON.parse(readFileSync(
  new URL(`../${project}/test/reference.json`, import.meta.url), 'utf8'))
const ref = reference('nodejs')
assert.deepEqual(reference('cpp'), ref, '两份校准样本不同，无法按同一基准对照')

function checkCpp(world) {
  const sample = join(tmpdir(), `genesis-compare-${randomUUID()}.json`)
  writeFileSync(sample, JSON.stringify(world), {flag: 'wx'})
  try {
    const proc = spawnSync(checker, [sample, '--json'], {encoding: 'utf8'})
    if (proc.error) throw proc.error
    if (proc.status !== 0 && proc.status !== 1)
      throw Error(proc.stderr || proc.stdout || 'C++ 检查程序执行失败')
    const report = JSON.parse(proc.stdout)
    assert.equal(proc.status, report.ok ? 0 : 1)
    return report
  } finally {
    unlinkSync(sample)
  }
}

let seed = 123456789
const rand = () =>
    ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296)
let seen = 0, maxRel = 0, valid = 0, cases = 0
function check(change = {}, laws = {}) {
  const world = structuredClone(ref)
  Object.assign(world.parameters, change)
  Object.assign(world.laws, laws)
  const js = run(world, ref)
  const cpp = checkCpp(world)
  assert.equal(cpp.ok, js.ok)
  assert.deepEqual(cpp.deps, js.deps)
  assert.deepEqual(Object.keys(cpp.values).sort(), Object.keys(js.values).sort())
  assert.deepEqual(
      cpp.issues.map(i => [i.key, i.level]).sort(),
      js.issues.map(i => [i.key, i.level]).sort())
  cases++
  if (js.ok) valid++
  for (const [key, val] of Object.entries(js.values)) {
    const rel =
        val === cpp.values[key] ? 0 : Math.abs((val - cpp.values[key]) / val)
    assert(rel < 1e-10, key + ' ' + val + ' ' + cpp.values[key])
    seen++
    maxRel = Math.max(maxRel, rel)
  }
}
for (let i = 0; i < 80; i++) {
  check({
    M: ref.parameters.M * (.1 + rand() * 5),
    R: ref.parameters.R * (.2 + rand() * 4),
    a: ref.parameters.a * (.1 + rand() * 10),
    v: ref.parameters.c * rand(),
    dt: rand() * 100,
    dx: rand() * 1e10,
    scale: .04 + rand() * 3,
    Z: Math.ceil(rand() * 99),
    Nn: Math.floor(rand() * 100),
    Ne: Math.floor(rand() * 100),
    t: rand() * 1e4,
    T1: 100 + rand() * 500,
    T2: 100 + rand() * 400,
    C1: 100 + rand() * 500,
    C2: 100 + rand() * 400
  })
}
const inputs = [
  {R: 0}, {v: 299792458}, {T1: -2}, {Z: 2.2}, {Ol: .6},
  {mHe: 1e-25}, {yO: 2}, {xH: 1}, {scale: .001}, {a: 1e200}
]
const formulas = [
  {g: 'G*M/R'}, {g: 'M*G/(R*R)'}, {g: '2*G*M/R^2'}, {g: 'sqrt(-1)'},
  {g: 'vesc', vesc: 'g'}, {tau: 'dt/0'}, {entropy: '-C1'},
  {survival: '1.5'}, {g: 'R+M'}, {g: 'grav*M/R^2'}
]
for (const p of inputs) check(p)
for (const laws of formulas) check({}, laws)
console.log({cases, valid, seen, maxRel})
