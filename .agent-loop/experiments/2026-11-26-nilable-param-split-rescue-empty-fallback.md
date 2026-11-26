# 2026-11-26 — a nilable-parameter `split` receiver, and an empty `[]` rescue fallback (iteration 89, phase n116)

Target: `test/rescue_modifier_empty_container.rb`, a live BUILDFAIL row
(re-emitted and `crystal build`-ed at HEAD, per the standing rule). Its first
error, before any change:

```
In test_rescue_modifier_empty_container.cr:1867:15
 1867 | sp_ruby_split(domain, ".")
Error: expected argument #1 to 'sp_ruby_split' to be String, not Nil
```

## Screening (the frontier list, re-measured)

Rebuilt the live BUILDFAIL list from `.agent-loop/corpus/20261125-221854/results.txt`
(92 rows) and re-emitted + built all of them through the corpus harness
(`/tmp/screen`, 16 jobs): **91 are still build errors**; the one that is not is
`test_hash_boxed_with_nullable_user_hash`, iteration 88's step (PASS). The
first-error survey over that run (`scripts/crystal_buildfail_survey.sh /tmp/screen`)
gives one 2-program cluster (`Hash(…)#[]=` key/value kind — the parked
mutable-String-identity/hash-widening family) and 89 singletons.

Of the handoff's UNKNOWN candidates, these are the first errors, all measured here:

| program | first error | verdict |
| --- | --- | --- |
| test_anon_superclass_user_reflection_method | `undefined method 'ancestors' for String (compile-time type is (…))` | union over a USER class + builtin — the 649 wall (member list) |
| test_array_concat_boxed_symbol | `Array(Int64 | String)#concat` takes `Array(Symbol) | Int64` | union operand + the `to_ary` rung |
| test_array_const_aset_reaches_no_user_aset | `Array(String)#[]=` value is SpStr | mutable-String identity through a container store (714) |
| test_array_ops_boxed_to_ary | `Array(Int64)#+` takes `W` | the `#to_ary` conversion value model |
| test_array_push_value_poly_elem | `Array(Int64)#<<` takes SpValue | typed-array boxed-nil store in VALUE position |
| test_combination_each_spread_value | `combinations` for Int64 | union member list |
| test_rescue_modifier_empty_container | `sp_ruby_split` takes Nil | **spelling** ← taken |

## Rung 1 — the parameter the emitter spells `String?`

`cr_split_recv_unionish()` decides between the definite-String arm
(`sp_ruby_split(domain, ".")`) and the runtime `case` arm. It asks
`comp_ntype()`, which calls `domain` **TY_STRING**, so the definite arm fired and
Crystal saw the annotation `parts(domain : String?)` — `cr_scan_nilable_params`
marks every parameter a call site hands a **literal nil** (`parts(nil)`), and the
annotation is `(lv && lv->nullable_int) || cr_param_is_nilable(...)` (the same
pair the `&&` arm already reads at line ~20255).

Probe: add the second fact to the predicate —

```c
if (t == TY_STRING && nt_kind(g->nt, recv) == NK_LocalVariableReadNode) {
  const char *pn = nt_str(g->nt, recv, "name");
  Scope *ps = pn ? comp_scope_of(g->c, recv) : NULL;
  if (pn && ps && cr_param_is_nilable(g, ps, pn)) return 1;
}
```

— and the call takes the existing `case`, whose `else` arm raises Ruby's
`NoMethodError` through `SpNamedError`. Two facts make that the right answer:
CRuby raises `NoMethodError: undefined method 'split' for nil` (a StandardError,
so the program's modifier `rescue` catches it and answers `[]`), and Crystal's
bare `rescue` catches `Exception`, while `sp_std_error?` returns true for
anything that is not a program class outside StandardError — so the emitted
clause catches it exactly where Ruby does. The nilable-parameter split sites are
BUILDFAILs today (a `String?` can never reach the `String` overload), so no
baselined PASS can lose the definite arm.

Measured: the emission manifest changes for **exactly one program** — and that
program still does not build:

```
 1895 | @labels = (begin
Error: instance variable '@labels' of Host must be Array(String), not (Array(SpValue) | Array(String))
```

So rung 1 alone is not a PASS anywhere in the corpus; the target needs rung 2.

## Rung 2 — an empty `[]`/`{}` rescue-modifier fallback

The test's own header names the same shape on the C side. `(begin body rescue
Array(SpValue).new end)` is a UNION in Crystal, and the empty literal's boxed
spelling is what makes it one: `@labels = name.split(".") rescue []` writes that
union into a slot the first arm typed `Array(String)`. A ternary does not hit it
because Crystal takes the empty literal's type from the sibling arm there.

Fix: in `NK_RescueModifierNode`, when the fallback is an EMPTY `ArrayNode` /
`HashNode` (looking through parentheses and a one-statement body) and
`cr_map_type()` spells the protected expression's analyzer type as `Array(...)`
or `Hash(...)`, emit `<that>.new` — Ruby's empty container of the kind the other
arm answers. An empty literal has no side effects, so pre-rendering the
spelling changes no evaluation order; a body the analyzer leaves poly spells
nothing and keeps today's boxed spelling (`arr.first(1) rescue []` and both
`Hash` fallbacks in this very program keep `Array(SpValue).new` /
`Hash(SpValue, SpValue).new`, which is fine where the value flows to `p`, not to
a slot).

## Result

```
bin/spinel --target crystal test/rescue_modifier_empty_container.rb -S > /tmp/exp2.cr
crystal build -o /tmp/exp2.bin /tmp/exp2.cr        # ok
ruby test/rescue_modifier_empty_container.rb       # vs ./exp2.bin: IDENTICAL
```

Manifest delta: exactly `test_rescue_modifier_empty_container` (1 line). The
corpus harness on that one program reports PASS. Nothing else re-emits, so no
other status can move. 0 PASS regressions, 0 new DIFF, 0 exposures.

Residual, for the next turn: a Hash fallback in a SLOT still needs the K/V
spelling this program never exercises (its hash results only reach `p`), and the
`arr = arr.first(1) rescue []` row answers Ruby's `[]` through Crystal's
local-union inference rather than a typed constructor.
