# n149 — a top-level `include <Mod>` mixes the module into Object

Census (fresh this turn, `scripts/crystal_obstacle_survey.sh` over all 9,159
programs, per-program logs kept under `~/.cache/whys149`): 2,306 sole-obstacle.
The largest non-parked coherent SPELLING bucket is the top-level `include`:
11 programs whose only distinct reason is `method 'include' is not in the
Crystal subset` plus the bare calls of the included module's methods.

| program | extra names in the why set |
| --- | --- |
| `toplevel_include_module_method` | `double004`, `greet004` |
| `toplevel_include_two_modules` | `m`, `only_a`, `only_b` |
| `toplevel_include_module_function` | `hello`, `bye`, `greet`, `shared`, `only_in_first`, `only_in_second`, `tail_only` |
| `module_included_class_and_toplevel` | `fill`, `wrap` |
| `cls_fact_toplevel_include_bare_call` | — |
| `toplevel_include_copied_method_nil_arg` | `f` |
| `toplevel_include_in_block` | `h`, `twice` |
| `bare_gets_defers_to_own_gets` | — |
| `main_implicit_self_itself` | `clone` |
| `module_method_call_per_includer` | `show` |
| `const_toplevel_include_colliding_leaf` | — (a module with CONSTANTS only) |

## Probes (Crystal 1.21, `/tmp/opencode/cx`)

| probe | result |
| --- | --- |
| `module M … end; include M; puts hi` at top level | **works** (the top-level include mixes into Object; bare calls resolve) |
| two includes of a module defining the same name | the LAST include wins (Ruby's order) |
| `include A, B` | **syntax error** (`unexpected token: ","`) — one module per statement, so `include A, B` must be emitted as `include B` then `include A` (A nearest Object, Ruby's rule) |
| include before the module declaration | `undefined constant M`: the module must be declared first (the emitter's Pass 1 emits all declarations before main statements, so this holds) |
| `module FromInclude; def gets; "x"; end; end; include FromInclude; p gets` | prints **nil** — Crystal's prelude `gets` (an Object method) WINS over the included module method. Ruby's chain is `[Object, FromInclude, Kernel]`, so Ruby's `gets` loses. **Shadow gate required.** |
| `module Helpers; def show(x); puts(x); end; end` included at top level and in a class that defines `puts` | the class's own `puts` wins for `self` (Ruby agrees) |

A second measured trap, independent of this rung: `def puts(x) = Kernel.puts(…)`
is emitted as `def puts(x); puts(…); end` — infinite recursion. A program that
both defines an instance method `n` and calls `Kernel.n` is excluded from this
rung (its include is not claimed), so the rung cannot turn it into a runtime
crash. That gap is pre-existing and belongs to its own (Kernel receiver) rung.

## Design

1. Emit a DIRECT top-level `include <program module>` as Crystal's own
   `include ::<emitted name>` at the statement's position. Pass 1 emits every
   class/module declaration before the main statements, so the module is always
   declared first. Multi-argument includes emit the LAST argument first, so the
   first argument is nearest Object as Ruby has it.
2. Accept a BARE call to a method defined on a module the top level includes,
   directly or through that module's own includes (the analyzer records both
   through `elab_class_mixins`), in `cr_user_method_ok_own`'s bare branch —
   Crystal resolves such a call through Object's include, so emitting it is
   exact.
3. Gates, all measured above:
   - the argument must name a PROGRAM module (not a class, not a builtin);
   - it must not be reopened (`cr_name_reopened`, the emitter's existing rule);
   - it must define at least one method (a module of CONSTANTS only is the
     existing `cr_toplevel_include_consts_only` shape and stays where it is:
     Crystal's include imports no constants);
   - no method of it (or of a module it includes) may be named like a Crystal
     Object/prelude method (`cr_objpub_rows` plus the Kernel private surface):
     those would be SHADOWED by Crystal's own Object method and answer wrongly
     (measured: `gets`, `clone`);
   - a program that defines an instance method `n` and calls `Kernel.n` is not
     claimed (the pre-existing recursion seam above);
   - an include that is not a direct top-level statement (`1.times { include H }`)
     keeps its refusal; a non-direct include is not emitted, so its bare calls
     must stay refused too (the same claim helper decides both).

## Measured (after landing)

Manifest delta is exactly 8 programs (the authoritative blast radius):

| program | was | now |
| --- | --- | --- |
| `toplevel_include_module_method` | REFUSED | **PASS** |
| `toplevel_include_two_modules` | REFUSED | **PASS** |
| `toplevel_include_module_function` | REFUSED | **PASS** |
| `module_included_class_and_toplevel` | REFUSED | **PASS** |
| `cls_fact_toplevel_include_bare_call` | REFUSED | **PASS** |
| `toplevel_include_yielding_method` (not in the sole bucket: a `yield`ing module method) | REFUSED | **PASS** |
| `module_method_call_per_includer` | REFUSED | BUILDFAIL — `expected argument #1 to 'Foo#show' to be Pt, not Int64`: an unannotated module method is monomorphized once per module, so two includers with different argument types do not agree |
| `toplevel_include_copied_method_nil_arg` | REFUSED | BUILDFAIL — `undefined constant NoMethodError`: the gated `sp_to_f_any` catch-all raises it while `uses_no_method_error` is unset |

All six PASSes are byte-identical to CRuby 4.0.9. 0 PASS regressions, 0 new
DIFF, 0 inventory rows owed. Kept refused on purpose: `bare_gets_defers_to_own_gets`
and `main_implicit_self_itself` (the shadow gate: `gets`, `clone`),
`toplevel_include_in_block` (not a direct statement),
`const_toplevel_include_colliding_leaf` (constants-only module).

A nested target (`include Outer::Inner`) resolves through the module's
registered LEAF (`cr_include_decl` does the same); the emitted statement still
spells the full emitted name (`include ::Outer::Inner`).

Residuals for a later turn: (a) mark `uses_no_method_error` where
`uses_to_f_any`/`uses_to_i_any` are set (the generic arm raises it); (b) a
typed parameter for a module method included by several classes (the
monomorphization seam); (c) `Kernel.<name>` inside a method of the same name is
emitted as the bare name and recurses — the Kernel-receiver rung.

