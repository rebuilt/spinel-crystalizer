# 2026-11-10 — `defined?`: the static classifications

Item: M3, iteration 848. Frontier item: the 15-program `defined?` sole-obstacle
bucket from the obstacle survey.

## Measured oracle (CRuby 4.0.9)

- The operand is never evaluated (except a method call's receiver), so
  `defined?($undefined_g && true)` is "expression".
- `x = 2` / `@iv = 3` are "assignment"; a literal, `&&`/`||`, a ternary, an
  interpolated regexp, `__FILE__` are "expression"; an ARRAY literal is
  "expression" only when no element is an undefined constant
  (`defined?([NonExistentZZZ, Array])` is nil).
- A local is "local-variable", an ivar "instance-variable", a cvar
  "class variable".
- `$!`/`$~` are always "global-variable"; `$&`/`$1`../`` $` ``/`$'` are
  "global-variable" only once the match registers hold them (nil before, and nil
  for a group that did not participate). A plain `$g` is "global-variable" only
  when the program ASSIGNS it.
- A bare call to an existing method is "method" (nil when no such method). A
  Module method (`name`, `new`, `superclass`, `attr_accessor`, `private`,
  `module_function`) is "method" only where `self` is a class — a class body or
  a class method — and its answer in an instance-method context depends on the
  receiver, so it stays refused.

## Change

- `NK_DefinedNode` emits the classification for those shapes (a String literal
  or `nil`): assignments, locals/ivars/cvars, `$!`/`$~`, `$&`/`$n` from the
  per-frame slot, written globals, builtin bare calls and program methods,
  Module methods in a class context, expression forms (with the array-literal
  constant check), and `__FILE__`-style source nodes. Everything else (a program
  constant, a receiver call, a Module method in an instance context) keeps the
  named refusal.

## Result

Five REFUSED→**PASS**, byte-identical to CRuby:
`test_defined_classification`, `test_defined_globals_methods`,
`test_value_obj_boxing_clamp`, `test_anon_superclass_reflection_unreached` and
`test_boxed_nil_string_identity`. Two recorded REFUSED→BUILDFAIL exposures, each
at its next seam: `test_class_eval_text_nested` (`class_eval` with a string) and
`test_regexp_named_capture_match` (`String | Nil`.upcase, the nil-flow model).
Manifest delta is 7 programs; no other program changed. No PASS regression, no
new DIFF.

Counts at HEAD: PASS **1,769**, DIFF 32, EXITDIFF 2, BUILDFAIL **199** (two are
this iteration's recorded exposures), REFUSED **7,157** (9,159 programs).
