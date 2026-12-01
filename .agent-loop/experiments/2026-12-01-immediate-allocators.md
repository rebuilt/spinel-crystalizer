# n157 — the immediate classes' allocators and `Bool#!~`

Target: `test/bool_nil_immediate_edges` (BUILDFAIL at HEAD `484a7ba2f`, the one
program n155 turned into a build error).

## Oracle (CRuby 4.0.9, `test/bool_nil_immediate_edges.rb.expected`, never edited)

```
0
0
nil
0
NoMethodError
"undefined method 'new' for class TrueClass"
NoMethodError
"undefined method 'new' for class NilClass"
"can't unfreeze TrueClass"
"can't unfreeze Integer"
"can't unfreeze Symbol"
false
```

## Emitted at HEAD

`bin/spinel --target crystal test/bool_nil_immediate_edges.rb -S` (2,049 lines)
emits three allocators as the Crystal type's `.new`:

```
1893  Bool.new()     # TrueClass.new
1906  Bool.new()     # FalseClass.new
1919  Nil.new()      # NilClass.new
1890  true.!~(/x/)
```

`crystal build` fails: `Error: undefined method 'new' for Bool.class`.

## Probes (ruby -e)

| expression | CRuby 4.0.9 |
|---|---|
| `TrueClass.new` | `NoMethodError: undefined method 'new' for class TrueClass` |
| `FalseClass.new` | `NoMethodError: undefined method 'new' for class FalseClass` |
| `NilClass.new` | `NoMethodError: undefined method 'new' for class NilClass` |
| `TrueClass.new(1)` | same NoMethodError (the argument is evaluated first) |
| `true =~ /x/` | `NoMethodError: undefined method '=~' for true` |
| `true !~ /x/` | `NoMethodError: undefined method '=~' for true` (names `=~`) |
| `false =~ /x/`, `false !~ /x/` | `... for false` |
| `nil =~ /x/` / `nil !~ /x/` | `nil` / `true` (NilClass defines both — excluded) |
| `arg evaluated?` | yes: `true !~ f()` prints f's output before raising |

Crystal's `Object#=~` answers nil for any receiver, so the emitted
`true.!~(…)` answers `true` where CRuby raises.

## Hand-patched emitted program (discriminating experiment)

`/tmp/exp/n157/prog.full.cr` = the HEAD emission with

* the three allocator lines replaced by
  `raise NoMethodError.new("undefined method 'new' for class <Name>")`,
* `true.!~(/x/)` replaced by
  `raise NoMethodError.new("undefined method '=~' for true")`,
* `class NameError < Exception` / `class NoMethodError < NameError` appended
  (what `g->rb_exc_no_method` emits in the prelude).

`crystal build --release` OK, and `diff ref got` is **empty**: the whole program
is byte-identical to CRuby (12/12 lines).

## Design

* `cr_emit_call_special`, top of the function: `name == "new"` with a
  `ConstantReadNode` receiver named `TrueClass`/`FalseClass`/`NilClass` (and no
  program class of that name) evaluates every argument, then raises Ruby's
  exact text naming the CONSTANT (both boolean classes are spelled `Bool` in
  Crystal, so keying on the type would lose the name). `g->rb_exc_no_method`
  declares the exception classes.
* The same function: `=~`/`!~` on a receiver that is a `true`/`false` literal,
  or the analyzer's `TY_BOOL`, evaluates the receiver and the operand (Ruby's
  order) and raises `undefined method '=~' for true|false`. A program-defined
  method of the name, or a reopened TrueClass/FalseClass, stands it down.

Both arms are spelling arms: no new runtime helper, no value model.
