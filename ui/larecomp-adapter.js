/**
 * LARecomp settings-ui.json -> MCLA launcher schema adapter.
 *
 * Turns the game's own settings contract (settings-ui.json + machine.json +
 * larecomp.toml) into the schema shape ui/index.html renders, so the themed
 * launcher can show the LARecomp menu without its own copy of the rules.
 *
 * Every condition is evaluated by ui/larecomp-expr.js (window.LarecompExpr in
 * the browser, require() in Node). This file must never grow a second parser.
 *
 *   build({ ui, machine, toml })       -> state
 *   toSchema(state)                    -> { $schema, tabs: [...] }
 *   setOption(state, rowId, valueId)   -> state
 *   toToml(state)                      -> text
 *
 * state.settings  flat map: setting name -> text value as held in the file
 * state.skipped   rows toSchema could not draw: { tab, section, row, reason }
 * state.stats     { tabs, tabsSkipped, sections, rows, supported, skipped }
 * state.options   { headers: 'section' | 'prefix' | 'none' } from build()
 *
 * Rows are gated on debug, surfaces ('launcher'), renderers ('native'), os
 * ('windows') and hidden_unless. The first variant whose `when` is true merges
 * over the row. Values are `values` / `values_ref`, filtered by value.when;
 * a value's label comes from its first matching label_rules entry. A row's
 * first matching state applies, and enabled:false marks the option disabled
 * with the reason in `sub`. live_only states, cases and label rules are
 * ignored, as the contract asks of a launcher.
 *
 * Row kinds: choice -> cycle, bool -> cycle (ON/OFF), number -> slider when
 * the setting has a range, else text. text/color/action/link/carbon/unknown
 * kinds are skipped unless fallback_kind names one of the three supported
 * kinds. Only `headers: 'section'` uses the launcher's per-option
 * non-interactive section header; `prefix` folds the section into the first
 * row's label instead.
 *
 * Limitation: larecomp.toml is treated as flat, which is what the contract
 * declares (`config.style: "flat"`). Keys found under a [section] header are
 * not parsed into state.settings and new flat keys are appended at the end.
 */
(function (root) {
  'use strict';

  var Expr = root ? root.LarecompExpr : null;
  if (!Expr && typeof module !== 'undefined' && module.exports) {
    Expr = require('./larecomp-expr.js');
  }
  if (!Expr) {
    throw new Error('LarecompAdapter needs window.LarecompExpr (load ui/larecomp-expr.js first)');
  }

  // ---- small helpers -------------------------------------------------------

  function hasOwn(object, key) {
    return Object.prototype.hasOwnProperty.call(object, key);
  }

  function isObject(value) {
    return value !== null && typeof value === 'object' && !Array.isArray(value);
  }

  function numericText(text) {
    return /^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(String(text).trim());
  }

  function boolFrom(value) {
    if (value === true || value === false) return value;
    if (value === null || value === undefined) return null;
    var text = String(value).trim().toLowerCase();
    if (text === 'true' || text === 'on' || text === '1' || text === 'yes') return true;
    if (text === 'false' || text === 'off' || text === '0' || text === 'no') return false;
    return null;
  }

  function settingDef(state, name) {
    var ui = isObject(state.ui) ? state.ui : null;
    if (!ui || !isObject(ui.settings) || typeof name !== 'string' || !hasOwn(ui.settings, name)) return null;
    return isObject(ui.settings[name]) ? ui.settings[name] : null;
  }

  function typedText(type, raw) {
    if (raw === null || raw === undefined) return null;
    if (type === 'bool') return boolFrom(raw);
    if (type === 'int' || type === 'number') {
      var number = Number(raw);
      return isFinite(number) && String(raw).trim() !== '' ? number : null;
    }
    if (type === 'string' || type === 'path') return String(raw);
    if (typeof raw === 'boolean' || typeof raw === 'number') return raw;
    return String(raw);
  }

  // ---- expression programs -------------------------------------------------

  var programs = new Map();

  function program(text) {
    var cached = programs.get(text);
    if (cached) return cached;
    var compiled = Expr.compile(text);
    programs.set(text, compiled);
    return compiled;
  }

  function evalText(text, engine) {
    if (typeof text !== 'string' || text === '') return null;
    var compiled = program(text);
    if (!compiled.ok) return null;
    try {
      return compiled.eval(engine.env);
    } catch (error) {
      return null;
    }
  }

  function whenTrue(when, engine) {
    if (when === undefined || when === null) return true;
    return evalText(when, engine) === true;
  }

  function listedUnlessFalse(when, engine) {
    if (when === undefined || when === null) return true;
    return Expr.listedUnlessFalse(evalText(when, engine));
  }

  // ---- machine facts -------------------------------------------------------

  function flattenFacts(value, prefix, out) {
    if (value === null || value === undefined) return;
    if (Array.isArray(value)) {
      if (prefix) out[prefix] = value;
      return;
    }
    if (typeof value !== 'object') {
      if (prefix) out[prefix] = value;
      return;
    }
    var keys = Object.keys(value);
    for (var i = 0; i < keys.length; i++) {
      flattenFacts(value[keys[i]], prefix ? prefix + '.' + keys[i] : keys[i], out);
    }
  }

  // ---- evaluation environment ---------------------------------------------

  function caseValue(value, engine) {
    if (isObject(value)) {
      return typeof value.expr === 'string' ? evalText(value.expr, engine) : null;
    }
    return value;
  }

  function makeEngine(state) {
    var ui = isObject(state.ui) ? state.ui : {};
    var defs = isObject(ui.defs) ? ui.defs : {};
    var stored = isObject(state.settings) ? state.settings : null;
    var facts = Object.create(null);
    flattenFacts(state.machine, '', facts);

    var depth = 0;
    var engine = { env: null };

    function setting(name) {
      var def = settingDef(state, name);
      if (!def) return null; // the catalog does not know it
      var raw = stored && hasOwn(stored, name) ? stored[name] : def.default;
      return typedText(def.type, raw);
    }

    function define(name) {
      if (typeof name !== 'string' || !hasOwn(defs, name) || depth >= 32) return null;
      depth++;
      try {
        var def = defs[name];
        if (typeof def === 'string') return evalText(def, engine);
        if (isObject(def) && Array.isArray(def.cases)) {
          for (var i = 0; i < def.cases.length; i++) {
            var item = def.cases[i];
            if (!isObject(item) || item.live_only === true) continue;
            if (!whenTrue(item.when, engine)) continue;
            return caseValue(item.value, engine);
          }
        }
        return null;
      } finally {
        depth--;
      }
    }

    function fact(path) {
      // A launcher never has the running game, so every live.* fact is null.
      if (typeof path !== 'string' || path.indexOf('live.') === 0) return null;
      return hasOwn(facts, path) ? facts[path] : null;
    }

    engine.env = {
      setting: setting,
      def: define,
      fact: fact,
      renderer: 'native',
      autoDescriptor: function (name) {
        var def = settingDef(state, name);
        return def && isObject(def.auto) ? def.auto : null;
      },
      presets: function () {
        return isObject(ui.presets) ? ui.presets : null;
      },
      typedSetting: function (name, raw) {
        var def = settingDef(state, name);
        if (def) return typedText(def.type, raw);
        return isObject(raw) || Array.isArray(raw) ? null : raw;
      }
    };
    return engine;
  }

  // ---- row gating and variants ---------------------------------------------

  function excludes(list, item) {
    return Array.isArray(list) && list.length > 0 && list.indexOf(item) < 0;
  }

  function gateReason(holder, hasSurfaces, engine) {
    if (!isObject(holder)) return 'not an object';
    if (holder.debug === true) return 'debug';
    if (hasSurfaces && Array.isArray(holder.surfaces) && holder.surfaces.length > 0 &&
        holder.surfaces.indexOf('launcher') < 0) {
      return "surfaces exclude 'launcher'";
    }
    if (excludes(holder.renderers, 'native')) return "renderers exclude 'native'";
    if (excludes(holder.os, 'windows')) return "os excludes 'windows'";
    if (holder.hidden_unless !== undefined && holder.hidden_unless !== null &&
        evalText(holder.hidden_unless, engine) === false) {
      return 'hidden_unless is false';
    }
    return null;
  }

  function effectiveRow(row, engine) {
    if (!isObject(row) || !Array.isArray(row.variants)) return row;
    for (var i = 0; i < row.variants.length; i++) {
      var variant = row.variants[i];
      if (!isObject(variant) || !whenTrue(variant.when, engine)) continue;
      var merged = {};
      var key;
      for (key in row) if (hasOwn(row, key)) merged[key] = row[key];
      for (key in variant) {
        if (hasOwn(variant, key) && key !== 'when' && key !== 'id') merged[key] = variant[key];
      }
      merged.id = row.id;
      return merged;
    }
    return row;
  }

  function supportedKind(row) {
    if (row.kind === 'choice' || row.kind === 'bool' || row.kind === 'number') return row.kind;
    if (row.fallback_kind === 'choice' || row.fallback_kind === 'bool' || row.fallback_kind === 'number') {
      return row.fallback_kind;
    }
    return null;
  }

  // ---- values, decode, current value ---------------------------------------

  function valueList(state, row) {
    var ui = isObject(state.ui) ? state.ui : {};
    if (Array.isArray(row.values)) return { values: row.values };
    if (typeof row.values_ref === 'string' && isObject(ui.value_sets) &&
        Array.isArray(ui.value_sets[row.values_ref])) {
      return { values: ui.value_sets[row.values_ref] };
    }
    if (isObject(row.values_from)) {
      if (Array.isArray(row.fallback_values)) return { values: row.fallback_values };
      return { error: "values generator '" + String(row.values_from.generator) + "' is not supported by the launcher" };
    }
    if (Array.isArray(row.fallback_values)) return { values: row.fallback_values };
    return { values: [] };
  }

  // The contract's label templates (ExpandTemplate in LARecomp's ui_expr.h):
  // {value}, {value*<expr>}, {id} and {<expr>}. A substitution that cannot be
  // made leaves the whole template unapplied (null).
  function gText(n) { return String(Number(Number(n).toPrecision(6))); }

  function expandTemplate(text, engine, number, valueId) {
    if (typeof text !== 'string' || text.indexOf('{') < 0) return text;
    var out = '';
    var start = 0;
    while (start < text.length) {
      var open = text.indexOf('{', start);
      if (open < 0) { out += text.slice(start); break; }
      out += text.slice(start, open);
      var close = text.indexOf('}', open + 1);
      if (close < 0) return null;
      var key = text.slice(open + 1, close);
      var hasNumber = typeof number === 'number' && isFinite(number);
      if (key === 'value') {
        if (!hasNumber) return null;
        out += Math.round(number).toString();
      } else if (key === 'id') {
        out += valueId === undefined ? '' : String(valueId);
      } else if (key.indexOf('value*') === 0) {
        var factor = evalText(key.slice(6), engine);
        if (!hasNumber || typeof factor !== 'number') return null;
        out += Math.round(number * factor).toString();
      } else {
        var v = evalText(key, engine);
        if (v === null || v === undefined) return null;
        out += typeof v === 'number' ? gText(v) : typeof v === 'boolean' ? (v ? 'true' : 'false') : String(v);
      }
      start = close + 1;
    }
    return out;
  }

  function valueLabel(value, engine) {
    var label = rawValueLabel(value, engine);
    var expanded = expandTemplate(label, engine, Number(value.id), value.id);
    return expanded === null ? String(value.id) : expanded;
  }

  function rawValueLabel(value, engine) {
    if (Array.isArray(value.label_rules)) {
      for (var i = 0; i < value.label_rules.length; i++) {
        var rule = value.label_rules[i];
        if (!isObject(rule) || rule.live_only === true) continue;
        if (!whenTrue(rule.when, engine)) continue;
        if (typeof rule.label === 'string') return rule.label;
        break;
      }
    }
    if (typeof value.label === 'string') return value.label;
    return String(value.id);
  }

  function decodeValue(decode, engine) {
    if (typeof decode === 'string') return evalText(decode, engine);
    if (isObject(decode) && Array.isArray(decode.cases)) {
      for (var i = 0; i < decode.cases.length; i++) {
        var item = decode.cases[i];
        if (!isObject(item) || item.live_only === true) continue;
        if (!whenTrue(item.when, engine)) continue;
        return caseValue(item.value, engine);
      }
    }
    return null;
  }

  function currentValue(state, engine, row) {
    if (row.decode !== undefined && row.decode !== null) {
      var decoded = decodeValue(row.decode, engine);
      if (decoded !== null && decoded !== undefined) return decoded;
    }
    if (typeof row.setting === 'string' && row.setting) {
      if (isObject(state.settings) && hasOwn(state.settings, row.setting)) return state.settings[row.setting];
      var def = settingDef(state, row.setting);
      if (def && def.default !== undefined) return def.default;
    }
    return null;
  }

  function disambiguate(picked) {
    var used = Object.create(null);
    picked.forEach(function (item) {
      if (used[item.label]) {
        var label = item.label + ' (' + item.id + ')';
        if (used[label]) label = item.label + ' [' + item.id + ']';
        item.label = label;
      }
      used[item.label] = true;
    });
  }

  // ---- option builders -----------------------------------------------------

  function rowLabel(row) {
    if (typeof row.label === 'string' && row.label) return row.label;
    if (typeof row.title === 'string' && row.title) return row.title;
    return String(row.id);
  }

  function baseOption(row, type) {
    var option = { key: row.id, label: rowLabel(row), type: type, visible: true };
    if (typeof row.title === 'string' && row.title) option.title = row.title;
    if (typeof row.help === 'string' && row.help) option.help = row.help;
    return option;
  }

  function buildChoice(state, engine, row) {
    var list = valueList(state, row);
    if (list.error) return { error: list.error };
    var picked = [];
    list.values.forEach(function (value) {
      if (!isObject(value) || typeof value.id !== 'string') return;
      if (value.live_only !== true && !listedUnlessFalse(value.when, engine)) return;
      picked.push({ id: value.id, label: valueLabel(value, engine) });
    });
    if (!picked.length) return { error: 'no selectable values' };
    disambiguate(picked);

    var current = currentValue(state, engine, row);
    var currentText = current === null || current === undefined ? null : String(current);
    var currentLabel = null;
    for (var i = 0; i < picked.length; i++) {
      if (currentText !== null && picked[i].id === currentText) {
        currentLabel = picked[i].label;
        break;
      }
    }
    if (currentLabel === null && currentText !== null && row.keep_unlisted === true) {
      picked.push({ id: currentText, label: currentText });
      currentLabel = currentText;
    }
    if (currentLabel === null) currentLabel = picked[0].label;

    var valueMap = {};
    picked.forEach(function (item) { valueMap[item.label] = item.id; });

    var option = baseOption(row, 'cycle');
    option.values = picked.map(function (item) { return item.label; });
    option.valueMap = valueMap;
    option.default = currentLabel;
    return option;
  }

  function buildBool(state, engine, row) {
    var on = boolFrom(currentValue(state, engine, row));
    if (on === null && typeof row.setting === 'string') {
      var def = settingDef(state, row.setting);
      if (def && def.default !== undefined) on = boolFrom(def.default);
    }
    if (row.inverted === true) on = on === null ? null : !on;

    var option = baseOption(row, 'cycle');
    option.values = ['ON', 'OFF'];
    // valueMap holds the text the setting takes, which inverted rows swap.
    option.valueMap = row.inverted === true ? { ON: 'false', OFF: 'true' } : { ON: 'true', OFF: 'false' };
    option.default = on === false ? 'OFF' : 'ON';
    return option;
  }

  function stepFor(span) {
    if (span <= 1) return 0.01;
    if (span <= 10) return 0.05;
    if (span <= 100) return 0.5;
    return 1;
  }

  function buildNumber(state, engine, row) {
    var def = typeof row.setting === 'string' ? settingDef(state, row.setting) : null;
    var number = Number(currentValue(state, engine, row));
    if (!isFinite(number) && def && def.default !== undefined) number = Number(def.default);

    var range = def && Array.isArray(def.range) && def.range.length === 2 ? def.range : null;
    if (range && isFinite(range[0]) && isFinite(range[1]) && range[0] < range[1]) {
      var min = Number(range[0]);
      var max = Number(range[1]);
      var slider = baseOption(row, 'slider');
      slider.min = min;
      slider.max = max;
      slider.step = def.type === 'int' ? 1 : stepFor(max - min);
      slider.default = isFinite(number) ? Math.min(max, Math.max(min, number)) : min;
      slider.format = typeof row.format === 'string' && row.format ? row.format : (def.type === 'int' ? '%d' : '%g');
      return slider;
    }

    var text = baseOption(row, 'text');
    text.maxLength = 24;
    text.numericType = def && def.type === 'int' ? 'int' : 'number';
    text.default = isFinite(number) ? number : 0;
    return text;
  }

  function buildOption(state, engine, row, kind) {
    if (kind === 'bool') return buildBool(state, engine, row);
    if (kind === 'number') return buildNumber(state, engine, row);
    return buildChoice(state, engine, row);
  }

  function applyStates(option, row, engine) {
    if (!Array.isArray(row.states)) return;
    for (var i = 0; i < row.states.length; i++) {
      var rule = row.states[i];
      if (!isObject(rule) || rule.live_only === true) continue;
      if (!whenTrue(rule.when, engine)) continue;

      var ruleLabel = typeof rule.label === 'string' && rule.label ? expandTemplate(rule.label, engine) : null;
      var ruleSuffix = typeof rule.suffix === 'string' && rule.suffix ? expandTemplate(rule.suffix, engine) : null;
      if (ruleLabel) option.label = ruleLabel;
      if (ruleSuffix) option.label += ruleSuffix;
      if (typeof rule.help_append === 'string' && rule.help_append) {
        option.help = option.help ? option.help + ' ' + rule.help_append : rule.help_append;
      }
      if (rule.enabled === false) {
        var reason = typeof rule.reason === 'string' ? rule.reason : '';
        option.disabled = true;
        option.disabledReason = reason;
        if (typeof rule.tag === 'string' && rule.tag) option.disabledTag = rule.tag;
        option.sub = reason || (typeof rule.tag === 'string' && rule.tag ? rule.tag : 'DISABLED');
      } else if (typeof rule.tag === 'string' && rule.tag && !option.sub) {
        option.sub = rule.tag;
      }
      if (rule.needs_restart === true) option.needsRestart = true;
      break;
    }
  }

  // ---- build / toSchema ----------------------------------------------------

  function build(input) {
    var source = isObject(input) ? input : {};
    var toml = typeof source.toml === 'string' ? source.toml : '';
    var headers = source.headers === 'prefix' || source.headers === 'none' ? source.headers : 'section';
    return {
      ui: isObject(source.ui) ? source.ui : { tabs: [], settings: {}, defs: {}, value_sets: {} },
      machine: isObject(source.machine) ? source.machine : null,
      toml: toml,
      settings: parseToml(toml).settings,
      skipped: [],
      stats: null,
      options: { headers: headers }
    };
  }

  function recordSkip(state, tab, section, row, reason) {
    state.skipped.push({
      tab: tab === null || tab === undefined ? null : tab,
      section: section === null || section === undefined ? null : section,
      row: row === null || row === undefined ? null : row,
      reason: reason
    });
  }

  function tabTitle(tab) {
    if (typeof tab.label === 'string' && tab.label) return tab.label;
    if (typeof tab.title === 'string' && tab.title) return tab.title;
    return String(tab.id || '');
  }

  function sectionLabel(section) {
    if (typeof section.label === 'string' && section.label) return section.label;
    if (typeof section.title === 'string' && section.title) return section.title;
    return String(section.id || '');
  }

  function toSchema(state) {
    var ui = isObject(state.ui) ? state.ui : {};
    var engine = makeEngine(state);
    var headers = state.options && state.options.headers ? state.options.headers : 'section';

    state.skipped = [];
    state.stats = { tabs: 0, tabsSkipped: 0, sections: 0, rows: 0, supported: 0, skipped: 0 };
    var schema = { $schema: 'mcla-launcher-schema-v1', tabs: [] };
    var tabs = Array.isArray(ui.tabs) ? ui.tabs : [];

    tabs.forEach(function (tab) {
      if (!isObject(tab)) return;
      var tabId = typeof tab.id === 'string' ? tab.id : '';
      var sections = Array.isArray(tab.sections) ? tab.sections : [];
      var tabReason = gateReason(tab, false, engine);

      function skipWholeSection(section, reason) {
        var rows = isObject(section) && Array.isArray(section.rows) ? section.rows : [];
        rows.forEach(function (row) {
          state.stats.rows++;
          state.stats.skipped++;
          recordSkip(state, tabId, section.id, isObject(row) ? row.id : null, reason);
        });
      }

      if (tabReason) {
        state.stats.tabsSkipped++;
        sections.forEach(function (section) { skipWholeSection(section, 'tab ' + tabReason); });
        return;
      }

      var options = [];
      sections.forEach(function (section) {
        if (!isObject(section)) return;
        var sectionReason = gateReason(section, false, engine);
        if (sectionReason) {
          skipWholeSection(section, 'section ' + sectionReason);
          return;
        }
        state.stats.sections++;
        var firstInSection = true;
        var rows = Array.isArray(section.rows) ? section.rows : [];
        rows.forEach(function (row) {
          state.stats.rows++;
          var label = isObject(row) ? row.id : null;
          var reason = gateReason(row, true, engine);
          if (reason) {
            state.stats.skipped++;
            recordSkip(state, tabId, section.id, label, reason);
            return;
          }
          var effective = effectiveRow(row, engine);
          reason = gateReason(effective, true, engine);
          if (reason) {
            state.stats.skipped++;
            recordSkip(state, tabId, section.id, label, reason);
            return;
          }
          var kind = supportedKind(effective);
          if (!kind) {
            state.stats.skipped++;
            recordSkip(state, tabId, section.id, label, "kind '" + String(effective.kind) + "' is not supported");
            return;
          }
          var option = buildOption(state, engine, effective, kind);
          if (option.error) {
            state.stats.skipped++;
            recordSkip(state, tabId, section.id, label, option.error);
            return;
          }

          var header = sectionLabel(section);
          if (headers === 'section' && header) option.section = header;
          else if (headers === 'prefix' && header && firstInSection) option.label = header + ' // ' + option.label;

          applyStates(option, effective, engine);
          options.push(option);
          firstInSection = false;
          state.stats.supported++;
        });
      });

      if (!options.length) {
        state.stats.tabsSkipped++;
        return;
      }
      state.stats.tabs++;
      schema.tabs.push({
        id: 'lr_' + tabId,
        title: tabTitle(tab),
        visible: true,
        subHeaderLeft: '< LARECOMP // ' + tabTitle(tab) + ' >',
        subHeaderRight: 'LARECOMP.TOML',
        options: options
      });
    });

    return schema;
  }

  // ---- setOption -----------------------------------------------------------

  function findRow(ui, rowId, engine) {
    var tabs = isObject(ui) && Array.isArray(ui.tabs) ? ui.tabs : [];
    for (var t = 0; t < tabs.length; t++) {
      var sections = isObject(tabs[t]) && Array.isArray(tabs[t].sections) ? tabs[t].sections : [];
      for (var s = 0; s < sections.length; s++) {
        var rows = isObject(sections[s]) && Array.isArray(sections[s].rows) ? sections[s].rows : [];
        for (var r = 0; r < rows.length; r++) {
          if (!isObject(rows[r]) || rows[r].id !== rowId) continue;
          return { tab: tabs[t], section: sections[s], row: effectiveRow(rows[r], engine) };
        }
      }
    }
    return null;
  }

  function writeSetting(state, name, value) {
    var def = settingDef(state, name);
    if (def && def.type === 'bool') {
      var on = boolFrom(value);
      if (on !== null) {
        state.settings[name] = on ? 'true' : 'false';
        return;
      }
    }
    if (def && (def.type === 'int' || def.type === 'number')) {
      var number = Number(value);
      if (isFinite(number) && String(value).trim() !== '') {
        state.settings[name] = String(number);
        return;
      }
    }
    state.settings[name] = value === null || value === undefined ? '' : String(value);
  }

  function boolWriteText(row, valueId) {
    var inverted = row.inverted === true;
    // ON/OFF are the option's display labels; true/false are the setting's text.
    if (valueId === 'ON') return inverted ? 'false' : 'true';
    if (valueId === 'OFF') return inverted ? 'true' : 'false';
    var on = boolFrom(valueId);
    return on === null ? valueId : (on ? 'true' : 'false');
  }

  function setOption(state, rowId, valueId) {
    if (!isObject(state) || typeof rowId !== 'string') return state;
    var engine = makeEngine(state);
    var found = findRow(state.ui, rowId, engine);
    if (!found) return state;
    var row = found.row;
    var id = valueId === null || valueId === undefined ? '' : String(valueId);

    var list = valueList(state, row);
    var chosen = null;
    if (!list.error) {
      for (var i = 0; i < list.values.length; i++) {
        if (isObject(list.values[i]) && String(list.values[i].id) === id) {
          chosen = list.values[i];
          break;
        }
      }
    }

    if (chosen && Array.isArray(chosen.writes) && chosen.writes.length) {
      chosen.writes.forEach(function (write) {
        if (!isObject(write) || typeof write.setting !== 'string') return;
        if (write.value === '$previous') return; // keep what the file holds
        writeSetting(state, write.setting, write.value === '$id' ? chosen.id : write.value);
      });
    } else if (typeof row.setting === 'string' && row.setting) {
      var kind = supportedKind(row);
      writeSetting(state, row.setting, kind === 'bool' ? boolWriteText(row, id) : id);
    }
    return state;
  }

  // ---- TOML ----------------------------------------------------------------

  function readBasicString(text) {
    var out = '';
    var escaped = false;
    for (var i = 1; i < text.length; i++) {
      var c = text[i];
      if (escaped) {
        escaped = false;
        if (c === 'b') out += '\b';
        else if (c === 't') out += '\t';
        else if (c === 'n') out += '\n';
        else if (c === 'f') out += '\f';
        else if (c === 'r') out += '\r';
        else if (c === '"') out += '"';
        else if (c === '\\') out += '\\';
        else if (c === 'u' && /^[0-9a-fA-F]{4}$/.test(text.slice(i + 1, i + 5))) {
          out += String.fromCharCode(parseInt(text.slice(i + 1, i + 5), 16));
          i += 4;
        } else if (c === 'U' && /^[0-9a-fA-F]{8}$/.test(text.slice(i + 1, i + 9))) {
          out += String.fromCodePoint(parseInt(text.slice(i + 1, i + 9), 16));
          i += 8;
        } else {
          out += c;
        }
        continue;
      }
      if (c === '\\') { escaped = true; continue; }
      if (c === '"') return out;
      out += c;
    }
    return out;
  }

  function parseScalar(raw) {
    var text = String(raw).replace(/^\s+/, '');
    if (text === '') return '';
    if (text[0] === '"') return readBasicString(text);
    if (text[0] === "'") {
      var end = text.indexOf("'", 1);
      return end < 0 ? text.slice(1) : text.slice(1, end);
    }
    var hash = text.indexOf('#');
    if (hash >= 0) text = text.slice(0, hash);
    return text.trim();
  }

  function parseToml(text) {
    var settings = {};
    if (typeof text !== 'string') return { settings: settings };
    var source = text.charCodeAt(0) === 0xFEFF ? text.slice(1) : text;
    var section = '';
    source.split(/\r?\n/).forEach(function (line) {
      var header = /^\s*\[([^\]]+)\]\s*(?:#.*)?$/.exec(line);
      if (header) {
        section = header[1].trim();
        return;
      }
      if (section !== '') return; // flat style is the contract; sections are left alone
      var match = /^\s*([A-Za-z0-9_.-]+)\s*=(.*)$/.exec(line);
      if (!match) return;
      settings[match[1]] = parseScalar(match[2]);
    });
    return { settings: settings };
  }

  function splitTrailingComment(raw) {
    var text = String(raw);
    var quote = null;
    var escaped = false;
    for (var i = 0; i < text.length; i++) {
      var c = text[i];
      if (quote === '"') {
        if (escaped) { escaped = false; continue; }
        if (c === '\\') { escaped = true; continue; }
        if (c === '"') quote = null;
        continue;
      }
      if (quote === "'") {
        if (c === "'") quote = null;
        continue;
      }
      if (c === '"' || c === "'") { quote = c; continue; }
      if (c === '#') return text.slice(i).trim();
    }
    return null;
  }

  function quoteToml(text) {
    var out = '"';
    for (var i = 0; i < text.length; i++) {
      var c = text[i];
      var code = text.charCodeAt(i);
      if (c === '"') out += '\\"';
      else if (c === '\\') out += '\\\\';
      else if (c === '\b') out += '\\b';
      else if (c === '\t') out += '\\t';
      else if (c === '\n') out += '\\n';
      else if (c === '\f') out += '\\f';
      else if (c === '\r') out += '\\r';
      else if (code < 0x20 || code === 0x7f) out += '\\u' + ('0000' + code.toString(16)).slice(-4);
      else out += c;
    }
    return out + '"';
  }

  function formatTomlValue(state, name, value) {
    var text = value === null || value === undefined ? '' : String(value);
    var def = settingDef(state, name);
    var type = def ? def.type : null;
    if (type === 'bool') {
      var on = boolFrom(text);
      return on === null ? quoteToml(text) : (on ? 'true' : 'false');
    }
    if (type === 'int' || type === 'number') {
      return numericText(text) ? String(Number(text)) : quoteToml(text);
    }
    if (type === 'string' || type === 'path') return quoteToml(text);
    // An unknown setting (removed from the catalog): infer from the text.
    if (text === 'true' || text === 'false') return text;
    if (numericText(text)) return text;
    return quoteToml(text);
  }

  function toToml(state) {
    var source = isObject(state) && typeof state.toml === 'string' ? state.toml : '';
    var settings = isObject(state) && isObject(state.settings) ? state.settings : {};
    var original = parseToml(source).settings;
    var eol = source.indexOf('\r\n') >= 0 ? '\r\n' : '\n';
    var lines = source === '' ? [] : source.split(/\r?\n/);
    if (lines.length && lines[lines.length - 1] === '') lines.pop();

    var out = [];
    var section = '';
    var seen = Object.create(null);

    lines.forEach(function (line) {
      var header = /^\s*\[([^\]]+)\]\s*(?:#.*)?$/.exec(line);
      if (header) {
        section = header[1].trim();
        out.push(line);
        return;
      }
      var match = /^(\s*)([A-Za-z0-9_.-]+)(\s*)=(.*)$/.exec(line);
      if (!match || section !== '') {
        out.push(line);
        return;
      }
      var name = match[2];
      seen[name] = true;
      if (!hasOwn(settings, name)) {
        out.push(line);
        return;
      }
      var value = String(settings[name]);
      if (hasOwn(original, name) && original[name] === value) {
        out.push(line);
        return;
      }
      var comment = splitTrailingComment(match[4]);
      out.push(match[1] + name + ' = ' + formatTomlValue(state, name, value) +
        (comment ? ' ' + comment : ''));
    });

    Object.keys(settings).forEach(function (name) {
      if (seen[name]) return;
      out.push(name + ' = ' + formatTomlValue(state, name, String(settings[name])));
    });

    return out.length ? out.join(eol) + eol : '';
  }

  // The install manifest's batch actions the launcher runs before a start, in
  // manifest order (it lists an action after the ones it needs), minus the two
  // probes the launcher already ran and any whose `when` is not true here.
  var SETUP_SKIP = { dump_settings_ui: true, probe_machine: true };

  function setupPlan(state, manifest) {
    var actions = isObject(manifest) && Array.isArray(manifest.actions) ? manifest.actions : [];
    var engine = makeEngine(state);
    var chosen = {};
    var steps = [];
    actions.forEach(function (action) {
      if (!isObject(action) || typeof action.id !== 'string' || typeof action.flag !== 'string') return;
      if (SETUP_SKIP[action.id] || !whenTrue(action.when, engine)) return;
      var after = Array.isArray(action.after) ? action.after : [];
      var blocked = after.some(function (id) {
        return !SETUP_SKIP[id] && !chosen[id] && actions.some(function (a) { return a && a.id === id; });
      });
      if (blocked) return;
      chosen[action.id] = true;
      var stdout = isObject(action.stdout) ? action.stdout : {};
      steps.push({
        id: action.id,
        flag: action.flag,
        args: Array.isArray(action.args) ? action.args.filter(function (a) { return typeof a === 'string'; }) : [],
        prefix: typeof stdout.prefix === 'string' ? stdout.prefix : '',
        ok: Array.isArray(stdout.ok_results) ? stdout.ok_results.slice() : [],
        timeout_min: typeof action.timeout_min === 'number' ? action.timeout_min : 25
      });
    });
    return steps;
  }

  var api = {
    build: build,
    toSchema: toSchema,
    setOption: setOption,
    toToml: toToml,
    setupPlan: setupPlan,
    expandTemplate: function (text, state, number, valueId) { return expandTemplate(text, makeEngine(state), number, valueId); }
  };

  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.LarecompAdapter = api;
})(typeof window !== 'undefined' ? window : typeof global !== 'undefined' ? global : this);
