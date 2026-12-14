/**
 * LARecomp settings-UI condition language, expr_version 1.
 *
 * A small, dependency free evaluator. Values are JS null, boolean, number,
 * string and array-of-values (a list); a plain object is not a value and reads
 * as null. Both `!`, `&&`, `||` operands count as null when they are not a
 * bool, and both sides are always evaluated.
 *
 * Env:
 *   setting(name)           typed value of s.<name>; null when the catalog does not know it
 *   def(name)               value of d.<name>; the host resolves expression/case defs
 *                           and returns null past 32 levels of nesting
 *   fact(dottedPath)        machine fact; null when missing
 *   renderer                "native", "xenia" or null
 *   autoDescriptor(name)    optional: the setting's `auto` descriptor (defaults to none)
 *   presets()               optional: the settings-ui presets table (class_to_preset, items)
 *   typedSetting(name, raw) optional: applies the setting's type to a raw preset value
 *
 * Usage:
 *   var p = LarecompExpr.compile(text);
 *   if (p.ok) value = p.eval(env);
 *
 * p.paths is every dotted path the text names (sorted, unique) and
 * p.unguardedLive is every live.* path outside the left operand of a `??`.
 */
(function (root) {
  'use strict';

  var NAMESPACES = {
    gpu: true, api: true, features: true, os: true,
    display: true, cpu: true, build: true, install: true, live: true
  };
  var ARITY = { resolved: 1, auto_of: 1, known: 1, contains: 2, min: 2, max: 2 };
  var TWO_CHAR_OPS = ['||', '&&', '==', '!=', '<=', '>=', '??'];
  var ONE_CHAR_PUNCT = '!<>()[],';
  var WHITESPACE = ' \t\r\n';

  // ---- small value helpers -------------------------------------------------

  function hasOwn(object, key) {
    return Object.prototype.hasOwnProperty.call(object, key);
  }

  function isObject(value) {
    return value !== null && typeof value === 'object' && !Array.isArray(value);
  }

  // Anything that is not a language value (an object, undefined) becomes null;
  // a list is cleaned element by element.
  function toValue(value) {
    if (value === null || value === undefined) return null;
    if (Array.isArray(value)) {
      var list = [];
      for (var i = 0; i < value.length; i++) list.push(toValue(value[i]));
      return list;
    }
    var type = typeof value;
    if (type === 'boolean' || type === 'number' || type === 'string') return value;
    return null;
  }

  function kindOf(value) {
    if (value === null) return 'null';
    if (Array.isArray(value)) return 'list';
    if (typeof value === 'boolean') return 'bool';
    if (typeof value === 'number') return 'number';
    if (typeof value === 'string') return 'string';
    return 'null';
  }

  // Same kind and equal; lists and null are never equal.
  function sameScalar(a, b) {
    var kind = kindOf(a);
    if (kind !== kindOf(b)) return false;
    if (kind === 'bool' || kind === 'number' || kind === 'string') return a === b;
    return false;
  }

  function tri(value) {
    return typeof value === 'boolean' ? value : null;
  }

  function notValue(value) {
    var v = tri(value);
    return v === null ? null : !v;
  }

  function andValue(a, b) {
    var x = tri(a);
    var y = tri(b);
    if (x === false || y === false) return false;
    if (x === true && y === true) return true;
    return null;
  }

  function orValue(a, b) {
    var x = tri(a);
    var y = tri(b);
    if (x === true || y === true) return true;
    if (x === false && y === false) return false;
    return null;
  }

  function compare(op, a, b) {
    if (a === null || b === null) return null;
    var kind = kindOf(a);
    if (kind !== kindOf(b)) return null;
    if (op === '==' || op === '!=') {
      if (kind === 'list') return null;
      var equal = sameScalar(a, b);
      return op === '==' ? equal : !equal;
    }
    if (kind !== 'number') return null; // only numbers have an order
    if (op === '<') return a < b;
    if (op === '<=') return a <= b;
    if (op === '>') return a > b;
    if (op === '>=') return a >= b;
    return null;
  }

  // ---- result helpers (where a result is used) -----------------------------

  function matches(value) {
    return value === true;
  }

  function listedUnlessFalse(value) {
    return value !== false;
  }

  function enabledOr(value) {
    return value !== false;
  }

  // ---- tokenizer -----------------------------------------------------------

  function parseError(message) {
    var error = new Error(message);
    error.parseError = true;
    return error;
  }

  function isDigit(c) {
    return c >= '0' && c <= '9';
  }

  function isIdentStart(c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c === '_';
  }

  function isIdentChar(c) {
    return isIdentStart(c) || isDigit(c);
  }

  function isSpace(c) {
    return WHITESPACE.indexOf(c) >= 0;
  }

  function tokenize(source) {
    var s = source;
    var tokens = [];
    var i = 0;

    while (true) {
      while (i < s.length && isSpace(s[i])) i++;
      var start = i;
      if (i >= s.length) {
        tokens.push({ t: 'end', pos: i });
        return tokens;
      }

      var c = s[i];

      if (c === "'" || c === '"') {
        var quote = c;
        i++;
        var text = '';
        var closed = false;
        while (i < s.length) {
          var d = s[i++];
          if (d === quote) {
            closed = true;
            break;
          }
          if (d === '\\') {
            if (i >= s.length) throw parseError('unterminated text at column ' + (start + 1));
            var escaped = s[i++];
            if (escaped === '\\' || escaped === "'" || escaped === '"') text += escaped;
            else throw parseError('unknown escape at column ' + (i - 1));
          } else {
            text += d;
          }
        }
        if (!closed) throw parseError('unterminated text at column ' + (start + 1));
        tokens.push({ t: 'string', text: text, pos: start });
        continue;
      }

      if (isDigit(c) || (c === '-' && i + 1 < s.length && isDigit(s[i + 1]))) {
        if (c === '-') i++;
        while (i < s.length && isDigit(s[i])) i++;
        if (i + 1 < s.length && s[i] === '.' && isDigit(s[i + 1])) {
          i++;
          while (i < s.length && isDigit(s[i])) i++;
        }
        if (i < s.length && (s[i] === 'e' || s[i] === 'E')) {
          var save = i;
          i++;
          if (i < s.length && (s[i] === '+' || s[i] === '-')) i++;
          if (i < s.length && isDigit(s[i])) {
            while (i < s.length && isDigit(s[i])) i++;
          } else {
            i = save; // a lone `e` belongs to the next word
          }
        }
        if (i < s.length && isIdentChar(s[i])) {
          throw parseError('a number runs into a word at column ' + (start + 1));
        }
        tokens.push({ t: 'number', num: Number(s.slice(start, i)), pos: start });
        continue;
      }

      if (isIdentStart(c)) {
        var segs = [];
        while (true) {
          var segStart = i;
          while (i < s.length && isIdentChar(s[i])) i++;
          segs.push(s.slice(segStart, i));
          if (i + 1 < s.length && s[i] === '.' && isIdentStart(s[i + 1])) {
            i++;
            continue;
          }
          break;
        }
        tokens.push({ t: 'ident', text: segs[0], segs: segs, pos: start });
        continue;
      }

      var two = null;
      if (i + 1 < s.length) {
        for (var op = 0; op < TWO_CHAR_OPS.length; op++) {
          var candidate = TWO_CHAR_OPS[op];
          if (s[i] === candidate[0] && s[i + 1] === candidate[1]) {
            two = candidate;
            break;
          }
        }
      }
      if (two !== null) {
        i += 2;
        tokens.push({ t: 'punct', text: two, pos: start });
        continue;
      }
      if (ONE_CHAR_PUNCT.indexOf(c) >= 0) {
        i++;
        tokens.push({ t: 'punct', text: c, pos: start });
        continue;
      }
      throw parseError("unexpected character '" + c + "' at column " + (i + 1));
    }
  }

  // ---- parser --------------------------------------------------------------

  function describeToken(token) {
    if (token.t === 'end') return 'end of text';
    if (token.t === 'string') return 'text';
    if (token.t === 'number') return 'number';
    return token.text;
  }

  class Parser {
    constructor(tokens) {
      this.tokens = tokens;
      this.pos = 0;
      this.unsupported = false;
    }

    peek() {
      return this.tokens[this.pos];
    }

    take() {
      var token = this.tokens[this.pos];
      if (this.pos < this.tokens.length - 1) this.pos++;
      return token;
    }

    isPunct(text) {
      var token = this.peek();
      return token.t === 'punct' && token.text === text;
    }

    isWord(word) {
      var token = this.peek();
      return token.t === 'ident' && token.segs.length === 1 && token.text === word;
    }

    fail(message) {
      throw parseError(message + ' at column ' + (this.peek().pos + 1));
    }

    expect(text) {
      if (!this.isPunct(text)) this.fail("expected '" + text + "'");
      this.take();
    }

    parse() {
      var node = this.parseOr();
      if (this.peek().t !== 'end') this.fail("unexpected '" + describeToken(this.peek()) + "'");
      return node;
    }

    parseOr() {
      var node = this.parseAnd();
      while (this.isPunct('||')) {
        this.take();
        node = { k: 'or', a: node, b: this.parseAnd() };
      }
      return node;
    }

    parseAnd() {
      var node = this.parseNot();
      while (this.isPunct('&&')) {
        this.take();
        node = { k: 'and', a: node, b: this.parseNot() };
      }
      return node;
    }

    parseNot() {
      if (this.isPunct('!')) {
        this.take();
        return { k: 'not', a: this.parseNot() };
      }
      return this.parseCmp();
    }

    parseCmp() {
      var left = this.parseCoalesce();
      var token = this.peek();
      if (token.t === 'punct' &&
          (token.text === '==' || token.text === '!=' || token.text === '<' ||
           token.text === '<=' || token.text === '>' || token.text === '>=')) {
        this.take();
        return { k: 'cmp', op: token.text, a: left, b: this.parseCoalesce() };
      }
      if (this.isWord('in')) {
        this.take();
        return { k: 'in', a: left, list: this.parseInList() };
      }
      return left; // at most one comparison
    }

    parseCoalesce() {
      var node = this.parsePrimary();
      while (this.isPunct('??')) {
        this.take();
        node = { k: 'coalesce', a: node, b: this.parsePrimary() };
      }
      return node;
    }

    parsePrimary() {
      var token = this.peek();

      if (token.t === 'string') {
        this.take();
        return { k: 'lit', v: token.text };
      }
      if (token.t === 'number') {
        this.take();
        return { k: 'lit', v: token.num };
      }
      if (token.t === 'ident') {
        if (token.segs.length === 1) {
          if (token.text === 'true') {
            this.take();
            return { k: 'lit', v: true };
          }
          if (token.text === 'false') {
            this.take();
            return { k: 'lit', v: false };
          }
          if (token.text === 'null') {
            this.take();
            return { k: 'lit', v: null };
          }
          if (token.text === 'in') this.fail("'in' is not a value");
        }
        this.take();
        if (this.isPunct('(')) {
          if (token.segs.length !== 1) this.fail('a function name is one word');
          return this.parseCall(token.text);
        }
        return { k: 'path', segs: token.segs.slice() };
      }

      if (this.isPunct('(')) {
        this.take();
        var inner = this.parseOr();
        this.expect(')');
        return inner;
      }
      this.fail('expected a value');
    }

    parseCall(name) {
      this.expect('(');
      var args = [];
      if (!this.isPunct(')')) {
        args.push(this.parseOr());
        while (this.isPunct(',')) {
          this.take();
          args.push(this.parseOr());
        }
      }
      this.expect(')');

      var arity = hasOwn(ARITY, name) ? ARITY[name] : -1;
      if (arity < 0 || args.length !== arity) this.unsupported = true;
      return { k: 'call', name: name, args: args };
    }

    parseInList() {
      this.expect('[');
      var list = [this.parseLiteral()];
      while (this.isPunct(',')) {
        this.take();
        list.push(this.parseLiteral());
      }
      this.expect(']');
      return list;
    }

    parseLiteral() {
      var token = this.peek();
      if (token.t === 'string') {
        this.take();
        return token.text;
      }
      if (token.t === 'number') {
        this.take();
        return token.num;
      }
      if (token.t === 'ident' && token.segs.length === 1) {
        if (token.text === 'true') {
          this.take();
          return true;
        }
        if (token.text === 'false') {
          this.take();
          return false;
        }
        if (token.text === 'null') {
          this.take();
          return null;
        }
      }
      this.fail('expected a literal');
    }
  }

  // ---- path collection -----------------------------------------------------

  function walkPaths(node, guarded, paths, live) {
    if (!node) return;
    switch (node.k) {
      case 'path':
        var dotted = node.segs.join('.');
        paths[dotted] = true;
        if (!guarded && node.segs[0] === 'live' && node.segs.length >= 2) live[dotted] = true;
        return;
      case 'coalesce':
        // Only the left operand of `??` guards a live.* path.
        walkPaths(node.a, true, paths, live);
        walkPaths(node.b, guarded, paths, live);
        return;
      case 'not':
        walkPaths(node.a, guarded, paths, live);
        return;
      case 'in':
        walkPaths(node.a, guarded, paths, live);
        return;
      case 'and':
      case 'or':
      case 'cmp':
        walkPaths(node.a, guarded, paths, live);
        walkPaths(node.b, guarded, paths, live);
        return;
      case 'call':
        for (var i = 0; i < node.args.length; i++) walkPaths(node.args[i], guarded, paths, live);
        return;
      default:
        return; // literals
    }
  }

  function collectSorted(set) {
    return Object.keys(set).sort();
  }

  // ---- evaluation ----------------------------------------------------------

  function callEnv(env, name, arg) {
    if (!env || typeof env[name] !== 'function') return null;
    return env[name](arg);
  }

  function evalPath(segs, env) {
    var head = segs[0];

    if (head === 's') {
      if (segs.length !== 2) return null;
      return toValue(callEnv(env, 'setting', segs[1]));
    }
    if (head === 'd') {
      if (segs.length !== 2) return null;
      return toValue(callEnv(env, 'def', segs[1]));
    }
    if (head === 'renderer') {
      if (segs.length !== 1) return null;
      return toValue(env ? env.renderer : null);
    }
    if (hasOwn(NAMESPACES, head)) {
      if (segs.length < 2) return null; // a namespace alone is not a fact
      return toValue(callEnv(env, 'fact', segs.join('.')));
    }
    return null; // unknown namespace: not an error, just null
  }

  function autoDescriptor(env, name) {
    if (!env || typeof env.autoDescriptor !== 'function') return null;
    var descriptor = env.autoDescriptor(name);
    return isObject(descriptor) ? descriptor : null;
  }

  function isAutoValue(value, descriptor) {
    if (value === 'auto') return true;
    return typeof value === 'number' && descriptor !== null &&
      hasOwn(descriptor, 'auto_value') && value === descriptor.auto_value;
  }

  function cellOf(cells, key) {
    if (!isObject(cells) || !hasOwn(cells, key)) return null;
    return toValue(cells[key]);
  }

  function classCell(env, descriptor) {
    var gpuClass = toValue(callEnv(env, 'fact', 'gpu.class'));
    if (typeof gpuClass !== 'string') return null;
    var handheld = toValue(callEnv(env, 'fact', 'gpu.handheld'));
    if (handheld === true && isObject(descriptor.handheld) && hasOwn(descriptor.handheld, gpuClass)) {
      return toValue(descriptor.handheld[gpuClass]);
    }
    return cellOf(descriptor.cells, gpuClass);
  }

  function rungCell(env, descriptor) {
    var rung = toValue(callEnv(env, 'fact', 'gpu.rt_rung'));
    if (typeof rung !== 'string') return null;
    return cellOf(descriptor.cells, rung);
  }

  function ruleMatches(rule, env) {
    if (rule.when === undefined || rule.when === null) return true;
    if (typeof rule.when !== 'string') return false;
    var program = compile(rule.when);
    return program.ok && program.eval(env) === true;
  }

  function presetCell(env, name) {
    if (!env || typeof env.presets !== 'function') return null;
    var presets = env.presets();
    if (!isObject(presets)) return null;

    var rules = presets.class_to_preset;
    if (!Array.isArray(rules)) return null;
    var presetName = null;
    for (var i = 0; i < rules.length; i++) {
      var rule = rules[i];
      if (!isObject(rule)) continue;
      if (ruleMatches(rule, env)) {
        presetName = rule.preset;
        break;
      }
    }
    if (typeof presetName !== 'string') return null;

    if (!isObject(presets.items) || !hasOwn(presets.items, presetName)) return null;
    var item = presets.items[presetName];
    if (!isObject(item) || !isObject(item.values) || !hasOwn(item.values, name)) return null;

    var raw = item.values[name];
    if (typeof env.typedSetting === 'function') return toValue(env.typedSetting(name, raw));
    return toValue(raw);
  }

  // The cell a descriptor points at on this PC, or null.
  function autoCell(env, name) {
    var descriptor = autoDescriptor(env, name);
    if (descriptor === null) return null;
    if (descriptor.by === 'class') return classCell(env, descriptor);
    if (descriptor.by === 'rt_rung') return rungCell(env, descriptor);
    if (descriptor.by === 'preset') return presetCell(env, name);
    return null;
  }

  function evalResolved(arg, env) {
    if (!arg || arg.k !== 'path' || arg.segs.length !== 2 || arg.segs[0] !== 's') return null;
    var name = arg.segs[1];
    var value = toValue(callEnv(env, 'setting', name));
    if (value === null) return null;
    if (!isAutoValue(value, autoDescriptor(env, name))) return value;
    return autoCell(env, name);
  }

  function evalAutoOf(arg, env) {
    var name = evaluate(arg, env);
    if (typeof name !== 'string') return null;
    return autoCell(env, name);
  }

  function evalContains(list, item) {
    if (!Array.isArray(list)) return null;
    if (item === null) return null;
    if (Array.isArray(item)) return false; // lists are never equal
    for (var i = 0; i < list.length; i++) {
      if (sameScalar(list[i], item)) return true;
    }
    return false;
  }

  function evalMinMax(name, a, b) {
    if (typeof a !== 'number' || typeof b !== 'number') return null;
    if (name === 'min') return a < b ? a : b;
    return a > b ? a : b;
  }

  function evalCall(node, env) {
    if (node.name === 'known') return evaluate(node.args[0], env) !== null;
    if (node.name === 'contains') {
      return evalContains(evaluate(node.args[0], env), evaluate(node.args[1], env));
    }
    if (node.name === 'min' || node.name === 'max') {
      return evalMinMax(node.name, evaluate(node.args[0], env), evaluate(node.args[1], env));
    }
    if (node.name === 'resolved') return evalResolved(node.args[0], env);
    if (node.name === 'auto_of') return evalAutoOf(node.args[0], env);
    return null;
  }

  function evaluate(node, env) {
    switch (node.k) {
      case 'lit':
        return node.v;
      case 'path':
        return evalPath(node.segs, env);
      case 'not':
        return notValue(evaluate(node.a, env));
      case 'and':
        return andValue(evaluate(node.a, env), evaluate(node.b, env));
      case 'or':
        return orValue(evaluate(node.a, env), evaluate(node.b, env));
      case 'cmp':
        return compare(node.op, evaluate(node.a, env), evaluate(node.b, env));
      case 'in':
        var value = evaluate(node.a, env);
        var answer = compare('==', value, node.list[0]);
        for (var i = 1; i < node.list.length; i++) {
          answer = orValue(answer, compare('==', value, node.list[i]));
        }
        return answer;
      case 'coalesce':
        var first = evaluate(node.a, env);
        return first === null ? evaluate(node.b, env) : first;
      case 'call':
        return evalCall(node, env);
      default:
        return null;
    }
  }

  // ---- compile -------------------------------------------------------------

  function compile(text) {
    var program = {
      ok: false,
      error: null,
      unsupported: false,
      paths: [],
      unguardedLive: [],
      root: null
    };

    if (typeof text !== 'string') {
      program.error = 'the expression is not text';
      return program;
    }

    try {
      var parser = new Parser(tokenize(text));
      program.root = parser.parse();
      program.ok = true;
      program.unsupported = parser.unsupported;

      var paths = Object.create(null);
      var live = Object.create(null);
      walkPaths(program.root, false, paths, live);
      program.paths = collectSorted(paths);
      program.unguardedLive = collectSorted(live);
    } catch (error) {
      if (!error || !error.parseError) throw error;
      program.error = error.message;
    }

    program.eval = function (env) {
      if (!program.ok || program.unsupported || program.root === null) return null;
      return evaluate(program.root, env || {});
    };
    return program;
  }

  var api = {
    compile: compile,
    matches: matches,
    listedUnlessFalse: listedUnlessFalse,
    enabledOr: enabledOr
  };

  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.LarecompExpr = api;
})(typeof window !== 'undefined' ? window : typeof global !== 'undefined' ? global : this);
