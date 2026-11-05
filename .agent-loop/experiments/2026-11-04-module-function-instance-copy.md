# `module_function` methods get their instance copy (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 662)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's singleton
`undefined method 'short_label' for Registry`
(`test_module_function_through_nested_include`).

## First measurement

```sh
bin/spinel --target crystal test/module_function_through_nested_include.rb -S > p.cr
crystal build --release -o p.bin p.cr
# Error: undefined method 'short_label' for Registry
```

The emitted `module Labels` contained only `def self.prefix`,
`def self.strip_prefix`, `def self.short_label`. Ruby's `module_function` makes
each of those BOTH a module method and a (private) instance method, so
`module Formatting; include Labels; end` + `class Registry; include Formatting;
end` gets `short_label` through the mixin chain — but Crystal's `def self.x`
gives only the module-function half, so the include contributed nothing.

## Change

In `cr_emit_class`'s class/module body loop, a `module_function` scope of a
MODULE is emitted twice: the existing `def self.x`, and an instance copy
(`s->is_cmethod` cleared for the duration of the second `cr_emit_method`, then
restored). The instance body's bare calls then resolve to the module's own
instance methods, exactly as Ruby's resolved them.

## Validation

* `test_module_function_through_nested_include` is byte-identical to CRuby
  (`"alpha" / "beta" / "GAMMA" / "delta" / "epsilon"`).
* Manifest delta is exactly 9 programs; all were emitted and run: the target
  **BUILDFAIL→PASS**, and the eight other `module_function`/`define_method`
  programs hold their status (8 PASS, 1 BUILDFAIL — unchanged) — **0
  regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,572 expected / DIFF 32 / BUILDFAIL 281 expected /
REFUSED 7,272**. No inventory row (the target was a BUILDFAIL).
