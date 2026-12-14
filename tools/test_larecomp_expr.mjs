/**
 * Reads the shared LARecomp condition test vectors and runs every case:
 * cases (expression), state_cases, decode_cases, listing_cases, label_cases.
 *
 * Usage:
 *   node tools/test_larecomp_expr.mjs <condition-tests.json>
 *
 * One line per failing case, then `PASS n/n` or `FAIL k/n`.
 */
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const LarecompExpr = require('../ui/larecomp-expr.js');

const vectorsPath = process.argv[2];
if (!vectorsPath) {
  console.error('usage: node tools/test_larecomp_expr.mjs <condition-tests.json>');
  process.exit(2);
}

let vectors;
try {
  vectors = JSON.parse(readFileSync(vectorsPath, 'utf8'));
} catch (error) {
  console.error('cannot read test vectors: ' + error.message);
  process.exit(2);
}

const baseDir = path.dirname(path.resolve(vectorsPath));
const contexts = isObject(vectors.contexts) ? vectors.contexts : {};
const shared = isObject(vectors.shared) ? vectors.shared : {};
const exampleCache = new Map();

let total = 0;
let failed = 0;

// ---- generic helpers -------------------------------------------------------

function hasOwn(object, key) {
  return Object.prototype.hasOwnProperty.call(object, key);
}

function isObject(value) {
  return value !== null && typeof value === 'object' && !Array.isArray(value);
}

function show(value) {
  try {
    const text = JSON.stringify(value);
    return text === undefined ? String(value) : text;
  } catch (error) {
    return String(value);
  }
}

function deepEqual(a, b) {
  if (a === b) return true;
  if (Array.isArray(a) || Array.isArray(b)) {
    if (!Array.isArray(a) || !Array.isArray(b) || a.length !== b.length) return false;
    for (let i = 0; i < a.length; i++) {
      if (!deepEqual(a[i], b[i])) return false;
    }
    return true;
  }
  if (isObject(a) && isObject(b)) {
    const keys = Object.keys(a);
    if (keys.length !== Object.keys(b).length) return false;
    for (const key of keys) {
      if (!hasOwn(b, key) || !deepEqual(a[key], b[key])) return false;
    }
    return true;
  }
  return false;
}

// Compare only the fields the expectation names.
function subsetEqual(expected, actual) {
  for (const key of Object.keys(expected)) {
    if (!deepEqual(expected[key], actual[key])) return false;
  }
  return true;
}

function fail(id, expected, got) {
  failed++;
  console.log('FAIL ' + id + ' expected=' + show(expected) + ' got=' + show(got));
}

function caseExpectation(testCase) {
  if (hasOwn(testCase, 'expect')) return testCase.expect;
  if (hasOwn(testCase, 'expect_value')) return testCase.expect_value;
  if (hasOwn(testCase, 'expect_listed')) return testCase.expect_listed;
  if (hasOwn(testCase, 'expect_label')) return testCase.expect_label;
  return null;
}

function runCase(testCase, run) {
  total++;
  try {
    run(testCase);
  } catch (error) {
    failed++;
    console.log('FAIL ' + testCase.id + ' expected=' + show(caseExpectation(testCase)) + ' got=' + show({ error: error.message }));
  }
}

// ---- contexts (RFC 7396 merge patch over a named base) ---------------------

function resolveContext(raw, seen) {
  seen = seen || [];
  if (typeof raw === 'string') {
    if (seen.indexOf(raw) >= 0) return {};
    return resolveContext(hasOwn(contexts, raw) ? contexts[raw] : {}, seen.concat([raw]));
  }
  if (!isObject(raw)) return {};

  let base = {};
  if (typeof raw.base === 'string' && seen.indexOf(raw.base) < 0) {
    base = resolveContext(hasOwn(contexts, raw.base) ? contexts[raw.base] : {}, seen.concat([raw.base]));
  }
  const merged = mergePatch(base, raw);
  delete merged.base;
  return merged;
}

function mergePatch(base, patch) {
  if (!isObject(patch)) return patch;
  const out = isObject(base) ? Object.assign({}, base) : {};
  for (const key of Object.keys(patch)) {
    const value = patch[key];
    if (value === null) delete out[key];
    else if (isObject(value)) out[key] = mergePatch(isObject(out[key]) ? out[key] : {}, value);
    else out[key] = value;
  }
  return out;
}

// ---- example files ---------------------------------------------------------

function loadExample(file) {
  const full = path.resolve(baseDir, file);
  if (!exampleCache.has(full)) {
    exampleCache.set(full, JSON.parse(readFileSync(full, 'utf8')));
  }
  return exampleCache.get(full);
}

function findRow(example, id) {
  for (const tab of example.tabs || []) {
    for (const section of tab.sections || []) {
      for (const row of section.rows || []) {
        if (row.id === id) return row;
      }
    }
  }
  throw new Error('row not found: ' + id);
}

function valueSet(example, name) {
  const sets = example.value_sets || {};
  return Array.isArray(sets[name]) ? sets[name] : [];
}

function findValueSetEntry(example, setName, id) {
  const entry = valueSet(example, setName).find((item) => isObject(item) && item.id === id);
  if (!entry) throw new Error('value not found: ' + id + ' in value set ' + setName);
  return entry;
}

function rowValueLists(example, row) {
  const lists = [];
  if (Array.isArray(row.values)) lists.push(row.values);
  if (typeof row.values_ref === 'string') lists.push(valueSet(example, row.values_ref));
  for (const variant of row.variants || []) {
    if (!isObject(variant)) continue;
    if (Array.isArray(variant.values)) lists.push(variant.values);
    if (typeof variant.values_ref === 'string') lists.push(valueSet(example, variant.values_ref));
  }
  return lists;
}

function findRowValue(example, row, id) {
  for (const list of rowValueLists(example, row)) {
    const entry = list.find((item) => isObject(item) && item.id === id);
    if (entry) return entry;
  }
  throw new Error('value not found: ' + id + ' in row ' + row.id);
}

// ---- typed setting values --------------------------------------------------

function parseNumberText(text) {
  if (!/^-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?$/.test(text)) return null;
  return { value: Number(text) };
}

function typeValue(type, raw) {
  if (raw === null || raw === undefined) return null;

  if (type === 'bool') {
    if (typeof raw === 'boolean') return raw;
    if (raw === 'true') return true;
    if (raw === 'false') return false;
    return null;
  }
  if (type === 'int' || type === 'number') {
    let number;
    if (typeof raw === 'number') {
      number = raw;
    } else if (typeof raw === 'string') {
      const parsed = parseNumberText(raw);
      if (parsed === null) return null;
      number = parsed.value;
    } else {
      return null;
    }
    if (type === 'int' && number !== Math.floor(number)) return null;
    return number;
  }
  if (type === 'string' || type === 'path') {
    return typeof raw === 'string' ? raw : null;
  }
  return null;
}

// ---- env for one case ------------------------------------------------------

function makeEnv(rawCtx, example) {
  const ctx = resolveContext(rawCtx);

  const catalog = isObject(ctx.settings) ? ctx.settings
    : (example && isObject(example.settings) ? example.settings
      : (isObject(shared.settings) ? shared.settings : {}));
  const defs = isObject(ctx.defs) ? ctx.defs
    : (example && isObject(example.defs) ? example.defs
      : (isObject(shared.defs) ? shared.defs : {}));

  let presets = null;
  if (hasOwn(ctx, 'presets')) presets = ctx.presets;
  else if (example && hasOwn(example, 'presets')) presets = example.presets;
  else if (hasOwn(shared, 'presets')) presets = shared.presets;

  const facts = isObject(ctx.facts) ? ctx.facts : {};
  const config = isObject(ctx.config) ? ctx.config : {};
  const renderer = ctx.renderer === undefined ? null : ctx.renderer;

  let defDepth = 0;

  function setting(name) {
    if (!hasOwn(catalog, name)) return null;
    const meta = catalog[name];
    const raw = hasOwn(config, name) ? config[name] : meta.default;
    return typeValue(meta.type, raw);
  }

  function fact(dotted) {
    let current = facts;
    for (const segment of String(dotted).split('.')) {
      if (current === null || typeof current !== 'object' || Array.isArray(current)) return null;
      if (!hasOwn(current, segment)) return null;
      current = current[segment];
    }
    return current;
  }

  function def(name) {
    if (!hasOwn(defs, name)) return null;
    defDepth++;
    try {
      if (defDepth > 32) return null;
      return evalDefValue(defs[name], env);
    } finally {
      defDepth--;
    }
  }

  function autoDescriptor(name) {
    if (!hasOwn(catalog, name)) return null;
    return isObject(catalog[name].auto) ? catalog[name].auto : null;
  }

  function typedSetting(name, raw) {
    if (!hasOwn(catalog, name)) return null;
    return typeValue(catalog[name].type, raw);
  }

  const env = {
    setting: setting,
    def: def,
    fact: fact,
    renderer: renderer,
    autoDescriptor: autoDescriptor,
    presets: () => presets,
    typedSetting: typedSetting
  };
  return env;
}

// ---- defs, cases lists, decode --------------------------------------------

function evalText(text, env) {
  const program = LarecompExpr.compile(text);
  return program.ok ? program.eval(env) : null;
}

function whenIsTrue(when, env) {
  if (when === undefined || when === null) return true;
  if (typeof when !== 'string') return false;
  return evalText(when, env) === true;
}

function evalCasesWith(cases, env) {
  for (const item of cases) {
    if (!isObject(item)) continue;
    if (!whenIsTrue(item.when, env)) continue;
    const value = item.value;
    if (isObject(value)) {
      return typeof value.expr === 'string' ? evalText(value.expr, env) : null;
    }
    return value === undefined ? null : value;
  }
  return null;
}

function evalDefValue(definition, env) {
  if (typeof definition === 'string') return evalText(definition, env);
  if (isObject(definition) && Array.isArray(definition.cases)) return evalCasesWith(definition.cases, env);
  return null;
}

function evalDecode(decode, env) {
  if (typeof decode === 'string') return evalText(decode, env);
  if (isObject(decode) && Array.isArray(decode.cases)) return evalCasesWith(decode.cases, env);
  return null;
}

// ---- the five lists --------------------------------------------------------

function runExpressionCase(testCase) {
  const program = LarecompExpr.compile(testCase.expr);
  const env = makeEnv(testCase.ctx, null);
  const value = program.eval(env);

  const expected = { ok: !testCase.syntax_error };
  const actual = { ok: program.ok };

  if (testCase.unsupported_call) {
    expected.unsupported = true;
    actual.unsupported = program.unsupported === true;
  }
  if (hasOwn(testCase, 'expect')) {
    expected.value = testCase.expect;
    actual.value = value;
  }
  if (hasOwn(testCase, 'cond')) {
    expected.cond = testCase.cond;
    actual.cond = {
      matches: LarecompExpr.matches(value),
      listed: LarecompExpr.listedUnlessFalse(value)
    };
  }
  if (hasOwn(testCase, 'paths')) {
    expected.paths = testCase.paths;
    actual.paths = program.paths;
  }
  if (hasOwn(testCase, 'unguarded_live')) {
    expected.unguarded_live = testCase.unguarded_live;
    actual.unguarded_live = program.unguardedLive;
  }
  if (!deepEqual(expected, actual)) fail(testCase.id, expected, actual);
}

function findMatchingIndex(items, env) {
  for (let i = 0; i < items.length; i++) {
    const item = items[i];
    if (!isObject(item)) continue;
    if (whenIsTrue(item.when, env)) return i;
  }
  return -1;
}

function resolveState(row, listName, env) {
  let baseLabel = row.label;
  let index = null;
  let picked = null;

  if (listName === 'variants') {
    const variants = Array.isArray(row.variants) ? row.variants : [];
    const variantIndex = findMatchingIndex(variants, env);
    if (variantIndex >= 0) {
      const variant = variants[variantIndex];
      index = variantIndex;
      if (variant.label !== undefined) baseLabel = variant.label;
      const states = Array.isArray(variant.states) ? variant.states : [];
      const stateIndex = findMatchingIndex(states, env);
      if (stateIndex >= 0) picked = states[stateIndex];
    }
  } else {
    const states = Array.isArray(row.states) ? row.states : [];
    const stateIndex = findMatchingIndex(states, env);
    if (stateIndex >= 0) {
      index = stateIndex;
      picked = states[stateIndex];
    }
  }

  if (index === null) {
    return { state: null, enabled: true, label: row.label, suffix: '', tag: null, needs_restart: false };
  }
  if (picked === null) {
    return { state: index, enabled: true, label: baseLabel, suffix: '', tag: null, needs_restart: false };
  }
  return {
    state: index,
    enabled: LarecompExpr.enabledOr(picked.enabled),
    label: picked.label === undefined ? baseLabel : picked.label,
    suffix: picked.suffix === undefined ? '' : picked.suffix,
    tag: picked.tag === undefined ? null : picked.tag,
    needs_restart: picked.needs_restart === true
  };
}

function runStateCase(testCase) {
  const example = loadExample(testCase.file);
  const env = makeEnv(testCase.ctx, example);
  const row = findRow(example, testCase.row);
  const actual = resolveState(row, testCase.list === 'variants' ? 'variants' : 'states', env);
  if (!subsetEqual(testCase.expect, actual)) fail(testCase.id, testCase.expect, actual);
}

function runDecodeCase(testCase) {
  const example = loadExample(testCase.file);
  const env = makeEnv(testCase.ctx, example);
  const row = findRow(example, testCase.row);
  const actual = evalDecode(row.decode, env);
  if (!deepEqual(actual, testCase.expect_value)) fail(testCase.id, testCase.expect_value, actual);
}

function runListingCase(testCase) {
  const example = loadExample(testCase.file);
  const env = makeEnv(testCase.ctx, example);

  let condition = null;
  if (hasOwn(testCase, 'value_set')) {
    condition = findValueSetEntry(example, testCase.value_set, testCase.value).when;
  } else if (hasOwn(testCase, 'row')) {
    const row = findRow(example, testCase.row);
    condition = hasOwn(testCase, 'value')
      ? findRowValue(example, row, testCase.value).when
      : row.hidden_unless;
  }

  const value = condition === undefined || condition === null ? null : evalText(condition, env);
  const actual = LarecompExpr.listedUnlessFalse(value);
  if (actual !== testCase.expect_listed) fail(testCase.id, testCase.expect_listed, actual);
}

function runLabelCase(testCase) {
  const example = loadExample(testCase.file);
  const env = makeEnv(testCase.ctx, example);

  const entry = hasOwn(testCase, 'value_set')
    ? findValueSetEntry(example, testCase.value_set, testCase.value)
    : findRowValue(example, findRow(example, testCase.row), testCase.value);

  let label = entry.label;
  for (const rule of entry.label_rules || []) {
    if (!isObject(rule)) continue;
    if (whenIsTrue(rule.when, env)) {
      label = rule.label;
      break;
    }
  }
  if (label !== testCase.expect_label) fail(testCase.id, testCase.expect_label, label);
}

// ---- run every list --------------------------------------------------------

for (const testCase of vectors.cases || []) runCase(testCase, runExpressionCase);
for (const testCase of vectors.state_cases || []) runCase(testCase, runStateCase);
for (const testCase of vectors.decode_cases || []) runCase(testCase, runDecodeCase);
for (const testCase of vectors.listing_cases || []) runCase(testCase, runListingCase);
for (const testCase of vectors.label_cases || []) runCase(testCase, runLabelCase);

if (failed === 0) console.log('PASS ' + total + '/' + total);
else console.log('FAIL ' + failed + '/' + total);
process.exit(failed === 0 ? 0 : 1);
