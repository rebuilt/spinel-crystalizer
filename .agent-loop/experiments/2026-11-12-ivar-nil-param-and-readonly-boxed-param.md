# Iteration 946 — an ivar fed a nilable parameter, and a read-only boxed array parameter

Test: `test/attr_reader_level_through_boxed_element`.

## Hypothesis 1 (the ivar declaration)

The emitted `Tok#initialize` is `def initialize(kind : String, level : Int64?)`
(the analyzer's nil bit, because one call site passes
`line == "?" ? nil : 0`) but the declaration is `@level : Int64`, so Crystal
refuses the store: `instance variable '@level' of Tok must be Int64, not
(Int64 | Nil)`.

`cr_ivar_nilable_write` already consults the emitter's nilable-parameter pin set
(`cr_param_is_nilable`) and a literal nil / nil-branch value
(`cr_value_may_nil_static`), but NOT the analyzer's own `LocalVar.nullable_int`
marker — which is exactly what made the parameter `Int64?`.

Change: the local-read arm of `cr_ivar_nilable_write` also accepts
`scope_local(s, pn)->nullable_int`.

Command: `bin/spinel --target crystal prog.rb -S; crystal build prog.cr`.
Result: the class now declares `@level : Int64?` and the build moves on to the
next seam (`undefined method 'kind' for SpValue`), so hypothesis 1 is confirmed.

## Hypothesis 2 (the boxed-element reader)

`t = tokens[i]` where `tokens` is a PARAMETER of `render` monomorphized to
`Array(SpValue)` (the one call site passes the `Parser#tokens` getter's
`Array(SpValue)` ivar). The parameter is not annotated (read-only parameters are
not pinned by `cr_scan_poly_array_params`, which requires an element WRITE), so
`cr_recv_pin_kind` answered 0 and `cr_recv_boxed(tokens[i])` was false: the local
`t` never joined `poly_elems`, so `t.kind` emitted the raw `t.kind()`.

Hand patch of the emitted `.cr` (measured first): `def render(tokens :
Array(SpValue))` alone does NOT help (the pin is a pre-pass fact, not the
annotation); routing both reads through `sp_send_any(t, "kind")` /
`sp_send_any(t, "level").to_s` is byte-identical to CRuby (`<h2><h><h1>`). So the
whole remaining chain works once `tokens[i]` is known boxed.

Change: a new `cr_param_sites_boxed(g, sc, pn)` — every visible call site of the
parameter hands an argument that IS an emitted boxed carrier
(`cr_recv_pin_kind(arg) == 1`), guarded by `pin_depth` against mutual recursion —
consulted from `cr_recv_boxed`'s one-index-read arm only.

## Two measured false starts (reverted, recorded)

1. The first version accepted `cr_boxed_array_src(arg)` too. That predicate calls
   a MIXED array literal boxable, but the emitter only boxes such a literal when
   the callee WRITES an element (which is why `cr_scan_poly_array_params` also
   asks `cr_param_element_written`), so the pin claimed a concrete Crystal union
   array. Over the 10 changed programs it regressed five:
   `test_array_eql_strict` PASS→DIFF (`sp_uniq_eql` instead of `uniq`),
   `test_uniq_block` PASS→BUILDFAIL, `test_poly_each_struct_reaches`
   PASS→REFUSED, and the parked `===` programs
   `test_rb_equal_identity_first` / `test_case_when_typed_eq_identity`
   REFUSED→DIFF. Restricting to `cr_recv_pin_kind(arg) == 1` fixed those, leaving
   only the target in the manifest delta.
2. That second version returned the pin from `cr_recv_pin_kind` itself, which made
   `@log = log` (a constructor parameter every call site hands a pinned empty
   literal) satisfy `cr_ivar_reads_safe` and lifted the "instance variable with a
   poly/unknown type" refusal off those same two `===` programs — REFUSED→DIFF
   again. The pin is therefore asked ONLY at the index-read site, so a
   parameter-fed ivar keeps its own declaration path.

## Result

`test/attr_reader_level_through_boxed_element` BUILDFAIL→PASS, byte-identical to
CRuby. Manifest delta is exactly that one program (2,023 emitted / 7,136 refused,
unchanged totals). Gate green.
