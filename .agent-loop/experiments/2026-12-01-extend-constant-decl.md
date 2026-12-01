# 2026-12-01 — class-body `extend <Constant>` as a declaration-only statement (phase n165)

Hypothesis (handoff, iteration 22): a bare class/module-body `extend M` whose
argument is a single plain constant names a program module the ANALYZER has
already mixed into the receiving type's singleton (M's methods are cmethods of
the class). The emitter's `cr_visibility_decl` accepts only a Symbol list or
`self`, so the statement falls into the generic class-body branch, whose
`risky` scan finds a call named `extend` in the body and refuses the whole body
with `a side-effecting statement in a class/module body`.

Seven sole-obstacle programs: `class_macro_never_called`,
`class_macro_called_from_another_macro`,
`class_macro_keyword_param_attr_reader`,
`class_macro_named_only_where_it_goes`, `class_macro_through_superclass`,
`class_body_macro_reverse`, `extend_module_local_to_sibling`.

## Commands

    SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/<f>.rb -S

All seven refuse with exactly one reason (the body statement) at the `extend`
line.

## Planned change

1. `cr_visibility_decl`: for `extend`, accept an argument that is a
   `ConstantReadNode`/`ConstantPathNode` naming a PROGRAM class/module (a
   builtin mixin such as `Forwardable`/`Enumerable` keeps the old refusal).
2. The `risky` scan in `cr_emit_class`'s else branch: a consumable `extend
   <program constant>` no longer counts as risky (it was consumed above and
   leaves no emission).
3. Keep the refusal for `extend <non-constant>`, a mixed argument list, and a
   body that also mixes a method VERSION.

## Measurement (filled in below)

(measured after the patch)

## Result — the SHAPE changed during measurement

First form (skip the statement like `include`) gave 9 REFUSED→PASS and 7
REFUSED→BUILDFAIL, but the BUILDFAILs were `undefined method 'hi' for C.class`:
the analyzer resolves a cmethod of the extended module, yet the emitter never
wrote the mixin, so the class's singleton has no such method. Crystal's own
`extend` fixes that (`extend Greet` in `class C` makes `C.hi` work — hand-tested
on the emitted `.cr` before the source changed), and the final form emits it.

Three measurements corrected the emission:

1. `extend <constant>` must be spelled the way the DECLARATION is:
   `test_define_method_computed_name_implicit_rescue` extends `Flags`, which the
   emitter renames to `Sp_Flags` (Crystal has a builtin `Flags` annotation); the
   first emission wrote the Ruby name and Crystal answered `Flags is not a
   module, it's a annotation`.
2. Crystal's `extend` takes ONE module per statement, so a Ruby comma list
   (`include Helper, Loud` in a `class << self`, which the analyzer desugars to
   `extend`) needs one line per argument.
3. That list must be REVERSED: Ruby's `extend A, B` calls `extend_object` from
   the last argument to the first, so A's methods win (`p C.who` answers `:a` on
   CRuby 4.0.9, measured in `/tmp/exp/n165/ord.rb`); forward order answered
   `:loud` where the oracle said `:helper` — a DIFF caught on the 16-program
   subset before landing.

Final corpus measurement over the 16 changed programs (`/tmp/n165-run6`):
**13 PASS / 3 BUILDFAIL / 0 DIFF** (all 16 were REFUSED before).

| program | before | after |
|---|---|---|
| class_macro_never_called | REFUSED | **PASS** |
| class_macro_called_from_another_macro | REFUSED | **PASS** |
| class_macro_keyword_param_attr_reader | REFUSED | **PASS** |
| class_macro_named_only_where_it_goes | REFUSED | **PASS** |
| class_macro_through_superclass | REFUSED | **PASS** |
| class_body_macro_reverse | REFUSED | **PASS** |
| class_macro_self_name | REFUSED | **PASS** |
| macro_inspect_runtime | REFUSED | **PASS** |
| define_method_computed_name_implicit_rescue | REFUSED | **PASS** |
| extend_module | REFUSED | **PASS** |
| extend_module_local_to_sibling | REFUSED | **PASS** |
| issue_3177 | REFUSED | **PASS** |
| sclass_include_module_methods | REFUSED | **PASS** |
| class_macro_reached_by_forwarding_or_op_assign | REFUSED | BUILDFAIL (`can't declare instance variables in Counter because U extends it`) |
| extend_module_ivar | REFUSED | BUILDFAIL (`can't declare instance variables in ClassMethods because Win extends it`) |
| module_function_extend_include | REFUSED | BUILDFAIL (`expected argument #1 to 'Foo.coordinate' to be Int64, not Nil`) |

The three exposures name the next seam: a module method that assigns an
instance variable (Crystal cannot declare ivars on a mixin), and one
argument-type mismatch at a `module_function` call.

Ledger probe (`/tmp/exp/n165/led/ext4.rb`) covers a plain extend, a path-nested
`extend Outer::Deep`, an extend beside a constant write, and calls to the
extended methods, and is byte-identical to CRuby; it is pinned as
`class_body_extend_constant_decl`.

Counts: before PASS 2,392 / BUILDFAIL 97 / REFUSED 6,634; after **PASS 2,405 /
DIFF 34 / EXITDIFF 2 / BUILDFAIL 100 / REFUSED 6,618**.
