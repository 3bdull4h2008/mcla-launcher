/**
 * Exercises the LARecomp settings-ui -> launcher schema adapter.
 *
 * Reads the contract examples (settings-ui.example.json, machine.example.json),
 * builds a state with an empty larecomp.toml, prints the tabs and options it
 * produced, flips one choice row and one bool row through setOption, prints the
 * toml the adapter writes, then rebuilds from that toml and checks the values
 * came back. Also checks that unrelated lines of an existing toml survive.
 *
 * Usage:
 *   node tools/test_larecomp_adapter.mjs
 *
 * Exits 0 on PASS, 1 on any failed check or exception.
 */
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const Adapter = require('../ui/larecomp-adapter.js');

const refRoot = process.env.LARECOMP_REF || 'C:/Users/abdullah/recomp-refs';
const exampleDir = path.join(refRoot, 'LARecomp', 'documentation', 'contract', 'examples');

function readJson(file) {
  return JSON.parse(readFileSync(file, 'utf8'));
}

let failures = 0;

function check(condition, message) {
  if (condition) return;
  failures++;
  console.log('FAIL ' + message);
}

function findOption(schema, key) {
  for (const tab of schema.tabs || []) {
    for (const option of tab.options || []) {
      if (option.key === key) return option;
    }
  }
  return null;
}

function labelForId(option, id) {
  for (const label of Object.keys(option.valueMap || {})) {
    if (String(option.valueMap[label]) === String(id)) return label;
  }
  return null;
}

const SUPPORTED_TYPES = new Set(['cycle', 'slider', 'text']);

try {
  const ui = readJson(path.join(exampleDir, 'settings-ui.example.json'));
  const machine = readJson(path.join(exampleDir, 'machine.example.json'));

  // ---- build + toSchema ---------------------------------------------------
  const state = Adapter.build({ ui, machine, toml: '' });
  check(state && typeof state.settings === 'object' && Object.keys(state.settings).length === 0,
    'build with an empty toml starts with no settings');

  const schema = Adapter.toSchema(state);
  check(Array.isArray(schema.tabs) && schema.tabs.length > 0, 'schema has at least one tab');

  console.log('tabs and options');
  for (const tab of schema.tabs) {
    console.log(`TAB ${tab.id} — ${tab.title} (${tab.options.length} options)`);
    for (const option of tab.options) {
      check(typeof option.key === 'string' && option.key.length > 0, `${tab.id}: option key is text`);
      check(SUPPORTED_TYPES.has(option.type), `${tab.id}/${option.key}: supported type (${option.type})`);
      check(typeof option.label === 'string' && option.label.length > 0, `${tab.id}/${option.key}: label is text`);
      check(typeof option.section === 'string' && option.section.length > 0,
        `${tab.id}/${option.key}: has a non-interactive section header`);
      check(!option.disabled || typeof option.sub === 'string',
        `${tab.id}/${option.key}: disabled option carries a reason in sub`);

      if (option.type === 'cycle') {
        check(Array.isArray(option.values) && option.values.length > 0, `${option.key}: cycle has values`);
        check(option.values.includes(option.default), `${option.key}: default '${option.default}' is one of its values`);
        check(option.valueMap && Object.keys(option.valueMap).length === option.values.length,
          `${option.key}: every value has an id in valueMap`);
      } else if (option.type === 'slider') {
        check(Number.isFinite(option.min) && Number.isFinite(option.max) && option.min < option.max,
          `${option.key}: slider range is sane`);
        check(Number.isFinite(option.default) && option.default >= option.min && option.default <= option.max,
          `${option.key}: slider default is inside its range`);
      } else {
        check(option.default !== undefined, `${option.key}: text option has a default`);
      }

      const shown = option.default === undefined ? '' : ' default=' + String(option.default);
      const disabled = option.disabled ? ' DISABLED(' + String(option.sub) + ')' : '';
      console.log(`  <${option.section}> ${option.key} [${option.type}]${shown}${disabled}`);
    }
  }

  const stats = state.stats;
  check(stats && stats.supported + stats.skipped === stats.rows,
    `supported + skipped equals rows (${stats ? stats.supported : '?'} + ${stats ? stats.skipped : '?'} vs ${stats ? stats.rows : '?'})`);
  check(stats && stats.supported > 0, 'at least one example row is supported');
  const fraction = stats && stats.rows ? (stats.supported / stats.rows) * 100 : 0;
  console.log(`\ncoverage: ${stats.supported}/${stats.rows} example rows supported (${fraction.toFixed(1)}%), ` +
    `${stats.skipped} skipped`);
  for (const skip of state.skipped) {
    console.log(`  SKIP ${skip.tab}/${skip.section}/${skip.row}: ${skip.reason}`);
  }

  // ---- flip one choice row and one bool row -------------------------------
  const choice = findOption(schema, 'PM_RxGpuShadowDetail');
  check(choice !== null, 'example has the PM_RxGpuShadowDetail choice row');
  if (choice) {
    const highLabel = labelForId(choice, 'high');
    check(highLabel !== null, 'SHADOW DETAIL offers the "high" value');
    check(choice.default === 'AUTO', `SHADOW DETAIL starts on AUTO (got '${choice.default}')`);
    Adapter.setOption(state, choice.key, 'high');
    check(state.settings.mcla_gpu_shadow_resolution === 'high',
      `setOption writes mcla_gpu_shadow_resolution = high (got '${state.settings.mcla_gpu_shadow_resolution}')`);
  }

  const bool = findOption(schema, 'PM_RxNoShadows');
  check(bool !== null, 'example has the PM_RxNoShadows bool row');
  if (bool) {
    check(bool.default === 'ON', `inverted SHADOWS row starts ON (got '${bool.default}')`);
    check(bool.valueMap.OFF === 'true', 'inverted bool valueMap maps OFF to the file text true');
    Adapter.setOption(state, bool.key, 'OFF');
    check(state.settings.perf_no_shadows === 'true',
      `setOption writes perf_no_shadows = true for inverted OFF (got '${state.settings.perf_no_shadows}')`);

    const boolByText = Adapter.build({ ui, machine, toml: '' });
    Adapter.setOption(boolByText, bool.key, bool.valueMap.OFF);
    check(boolByText.settings.perf_no_shadows === 'true',
      'passing the valueMap text writes the same bool result');
  }

  const afterFlips = Adapter.toSchema(state);
  check(findOption(afterFlips, 'PM_RxGpuShadowDetail')?.default === 'HIGH', 'choice default follows the write');
  check(findOption(afterFlips, 'PM_RxNoShadows')?.default === 'OFF', 'bool default follows the write');

  // ---- toToml -------------------------------------------------------------
  const toml = Adapter.toToml(state);
  console.log('\nlarecomp.toml written by toToml:');
  console.log(toml.replace(/\n$/, '').split('\n').map((line) => '  ' + line).join('\n'));

  check(/^perf_no_shadows = true$/m.test(toml), 'toml has perf_no_shadows = true (bare bool)');
  check(/^mcla_gpu_shadow_resolution = "high"$/m.test(toml), 'toml has mcla_gpu_shadow_resolution = "high" (quoted string)');

  // ---- rebuild from the written toml --------------------------------------
  const rebuilt = Adapter.build({ ui, machine, toml });
  check(rebuilt.settings.perf_no_shadows === 'true', 'rebuild reads perf_no_shadows = true');
  check(rebuilt.settings.mcla_gpu_shadow_resolution === 'high', 'rebuild reads mcla_gpu_shadow_resolution = high');
  const rebuiltSchema = Adapter.toSchema(rebuilt);
  check(findOption(rebuiltSchema, 'PM_RxNoShadows')?.default === 'OFF', 'rebuilt bool row shows OFF');
  check(findOption(rebuiltSchema, 'PM_RxGpuShadowDetail')?.default === 'HIGH', 'rebuilt choice row shows HIGH');

  // ---- unrelated toml lines survive ---------------------------------------
  const baseToml = [
    '# kept header comment',
    'fps_limit = 30  # authored',
    'unrelated_setting = "leave me"',
    '',
    '[mystery]',
    'foo = "bar"'
  ].join('\n') + '\n';
  const preserved = Adapter.build({ ui, machine, toml: baseToml });
  Adapter.setOption(preserved, 'PM_RxFpsCap', '120');
  const preservedToml = Adapter.toToml(preserved);
  console.log('\nlarecomp.toml with an existing file:');
  console.log(preservedToml.replace(/\n$/, '').split('\n').map((line) => '  ' + line).join('\n'));

  check(preservedToml.includes('# kept header comment'), 'header comment is kept');
  check(/^fps_limit = 120 # authored$/m.test(preservedToml), 'changed key updated in place, comment kept');
  check(preservedToml.includes('unrelated_setting = "leave me"'), 'unrelated key is untouched');
  check(preservedToml.includes('[mystery]') && preservedToml.includes('foo = "bar"'),
    'a section and its rows are untouched');

  // ---- gating, fallback kinds, value filters, disabled states -------------
  const syntheticUi = {
    settings: {
      dbg: { type: 'bool', default: 'false', life: 'live' },
      num: { type: 'number', default: '2', life: 'live', range: [0, 4] },
      str: { type: 'string', default: 'b', life: 'live' },
      flag: { type: 'bool', default: 'true', life: 'live' }
    },
    tabs: [{
      id: 't', label: 'TEST', sections: [{
        id: 's', label: 'GATED', rows: [
          { id: 'dbgRow', label: 'DEBUG ROW', kind: 'bool', setting: 'dbg', debug: true },
          { id: 'surfRow', label: 'SURFACE ROW', kind: 'bool', setting: 'flag', surfaces: ['game'] },
          { id: 'renRow', label: 'RENDERER ROW', kind: 'bool', setting: 'flag', renderers: ['xenia'] },
          { id: 'osRow', label: 'OS ROW', kind: 'bool', setting: 'flag', os: ['linux'] },
          { id: 'hidRow', label: 'HIDDEN ROW', kind: 'bool', setting: 'flag', hidden_unless: 'false' },
          { id: 'txtRow', label: 'TEXT ROW', kind: 'text', setting: 'str' },
          { id: 'fallRow', label: 'FALLBACK ROW', kind: 'hologram', fallback_kind: 'number', setting: 'num' },
          { id: 'disRow', label: 'DISABLED ROW', kind: 'bool', setting: 'flag',
            states: [{ when: 'true', enabled: false, reason: 'Not now' }] },
          { id: 'choiceRow', label: 'CHOICE ROW', kind: 'choice', setting: 'str',
            values: [{ id: 'a', label: 'A', when: 'false' }, { id: 'b', label: 'B', when: 'true' }] },
          { id: 'decRow', label: 'DECODED ROW', kind: 'choice', setting: 'str',
            decode: { cases: [{ when: 's.flag', value: 'b' }, { value: 'a' }] },
            values: [{ id: 'a', label: 'A' }, { id: 'b', label: 'B' }] }
        ]
      }]
    }]
  };
  const synthetic = Adapter.build({ ui: syntheticUi, machine: null, toml: '' });
  const syntheticSchema = Adapter.toSchema(synthetic);
  const syntheticStats = synthetic.stats;
  console.log(`\nsynthetic gating: ${syntheticStats.supported}/${syntheticStats.rows} supported, ` +
    `${syntheticStats.skipped} skipped`);
  for (const skip of synthetic.skipped) console.log(`  SKIP ${skip.row}: ${skip.reason}`);

  check(syntheticStats.rows === 10, `synthetic counts 10 rows (got ${syntheticStats.rows})`);
  check(syntheticStats.supported === 4, `synthetic supports 4 rows (got ${syntheticStats.supported})`);
  check(syntheticStats.skipped === 6, `synthetic skips 6 rows (got ${syntheticStats.skipped})`);
  check(synthetic.skipped.some((s) => s.row === 'dbgRow' && s.reason === 'debug'), 'debug row is skipped');
  check(synthetic.skipped.some((s) => s.row === 'surfRow' && /surfaces exclude 'launcher'/.test(s.reason)),
    'surface row is skipped');
  check(synthetic.skipped.some((s) => s.row === 'renRow' && /renderers exclude 'native'/.test(s.reason)),
    'renderer row is skipped');
  check(synthetic.skipped.some((s) => s.row === 'osRow' && /os excludes 'windows'/.test(s.reason)),
    'os row is skipped');
  check(synthetic.skipped.some((s) => s.row === 'hidRow' && s.reason === 'hidden_unless is false'),
    'hidden_unless false row is skipped');
  check(synthetic.skipped.some((s) => s.row === 'txtRow' && /kind 'text'/.test(s.reason)),
    'unsupported text row is skipped');

  const fallRow = findOption(syntheticSchema, 'fallRow');
  check(fallRow?.type === 'slider' && fallRow.min === 0 && fallRow.max === 4 && fallRow.default === 2,
    'fallback_kind number becomes a slider with the setting range');

  const disRow = findOption(syntheticSchema, 'disRow');
  check(disRow?.disabled === true && disRow.sub === 'Not now', 'enabled:false state disables the row with its reason');

  const choiceRow = findOption(syntheticSchema, 'choiceRow');
  check(choiceRow?.values.length === 1 && choiceRow.values[0] === 'B' && choiceRow.default === 'B',
    'value.when false filters the value out');

  const decRow = findOption(syntheticSchema, 'decRow');
  check(decRow?.default === 'B', 'decode case value picks the current label');

  const manifest = readJson(path.join(exampleDir, 'install-manifest.example.json'));
  const machineRt = readJson(path.join(exampleDir, 'machine.example.json'));
  const machineNoRt = readJson(path.join(exampleDir, 'machine.probe-no-rt.example.json'));
  const uiForPlan = readJson(path.join(exampleDir, 'settings-ui.example.json'));
  const planIds = m => Adapter.setupPlan(Adapter.build({ ui: uiForPlan, machine: m, toml: '' }), manifest).map(s => s.id);
  const rtPlan = planIds(machineRt), noRtPlan = planIds(machineNoRt);
  console.log('setup plan (rt): ' + rtPlan.join(', '));
  console.log('setup plan (no rt): ' + noRtPlan.join(', '));
  check(!rtPlan.includes('dump_settings_ui') && !rtPlan.includes('probe_machine'), 'setup plan skips the probes the launcher already ran');
  check(rtPlan[0] === 'build_shader_packs', 'setup plan starts with the shader packs');
  check(machineNoRt.gpu?.rt_tier !== 'none' || !noRtPlan.some(id => id.startsWith('build_city')), 'setup plan drops RT city actions without RT');
  check(Adapter.setupPlan(Adapter.build({ ui: uiForPlan, machine: machineRt, toml: '' }), null).length === 0, 'no manifest gives an empty plan');

  const tplState = Adapter.build({ ui: uiForPlan, machine: machineRt, toml: '' });
  check(Adapter.expandTemplate('{value} ({value*2} SHOWN)', tplState, 60) === '60 (120 SHOWN)', 'template expands {value} and {value*expr}');
  check(Adapter.expandTemplate('VRAM {gpu.vram_mb}', tplState) === 'VRAM ' + machineRt.gpu.vram_mb, 'template expands a fact');
  check(Adapter.expandTemplate('X {no.such.fact}', tplState) === null, 'a missing substitution leaves the template unapplied');
  check(Adapter.expandTemplate('PLAIN', tplState) === 'PLAIN', 'text without braces is unchanged');
} catch (error) {
  failures++;
  console.log('FAIL exception: ' + (error && error.stack ? error.stack : String(error)));
}

console.log(failures === 0 ? '\nPASS' : `\nFAIL (${failures})`);
process.exit(failures === 0 ? 0 : 1);
