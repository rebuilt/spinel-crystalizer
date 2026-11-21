# 2026-11-20 — a fresh builtin String through a constructor argument (phase n15)

## Item

`STATE.md` NEXT rung (1): phase n12 bound the local a builtin String build
binds (`"\0" * 4`, `"a" + "b"`, `[x].pack`) as the shared mutable `SpStr`, but
the route stops at a constructor argument. `test/reader_alias_takes_handle.rb`
(`Binned.new("\0" * 4)`, mutated through `w = binned.bytes; w.setbyte(1, 7)`)
and `test/shared_handle_arg_keeps_object.rb` (`Owner.new("\0" * 4)`, mutated
through `def write(i, v) = @buf.setbyte(i, v)`) were refused: the parameter —
and so the `@buf = buf` slot — was not marked, the initializer stored a copy,
and the mutation was lost.

## Hypothesis and probe

`cr_scan_is_spstr_d` already answers a builtin that builds a fresh mutable
String (`cr_call_is_fresh_str_build`: `+`, `*`, `pack`), and the ivar store
reads the parameter, so admitting that shape at the parameter's call sites
should be enough — with the argument wrapped in `SpStr.wrap(...)` so the value
is the buffer the `String | SpStr` annotation spells. Hand-patching the emitted
file for `reader_alias_takes_handle` (`Binned.new(SpStr.wrap("\x00" * 4_i64))`,
`@bytes : String | SpStr`) builds and prints CRuby's answer byte-identically.
The route is the emitter's marking, not the runtime.

## The discriminating measurements

**(1) Where may the admission go?** Admitting `cr_call_is_fresh_str_build`
inside `cr_scan_spstr_params`'s call-site walk wherever a parameter's mark
propagates (the fixpoint that also marks forwarding parameters):

- manifest delta **58 programs**, of which the 2 targets;
- 58-program run: 43 PASS / 9 DIFF / 3 BUILDFAIL / 3 CRASH, with **nine
  baselined-PASS regressions** — `byref_param_name_group`,
  `frozen_nul_literal_cache`, `gc_root_call_args` PASS→BUILDFAIL;
  `gc_root_heap_param`, `poly_gc` PASS→REFUSED; `op_method_shift`,
  `poly_recv_default_value_type` PASS→BUILDFAIL;
  `regex_globals_saved_frame_gc` PASS→DIFF.

A parameter whose callee merely forwards the value gets its `String | SpStr`
spelling at every instantiation and breaks the concrete one. Reverted.

**(2) Constructor sites only.** Admit it when the call IS a constructor
(`ctor_site = cr_constructor_scope(g, nm, recv)` non-negative). 9-program
manifest delta; `reader_alias_takes_handle` PASS, but
`test_poly_recv_default_value_type` still **PASS → BUILDFAIL**:
`P.new(@b + sep)` marks `initialize(b)`, which widens `@b`, and
`P#join`'s own `@b + sep` then fails
`expected argument #1 to 'String#'+' to be String, not (SpStr | String)`.

**(3) Only where the slot is mutated (landed).** The widening is needed exactly
where the stored ivar is observed through a mutation, so
`cr_ctor_param_ivar_is_mutated` requires the initializer to store the parameter
into an ivar, and `cr_ivar_mutated_observed` requires that ivar to be a String
mutator's receiver — directly (`@buf.setbyte(i, v)`) or through a local bound
from that read or from a zero-argument reader of the same name
(`w = binned.bytes; w.setbyte(1, 7)`). `P`/`R`/`S` mutate nothing, so their
`@b` keeps the plain String slot.

Result over the manifest delta, which the gate narrows to **exactly the two
targets** (both previously refused, 2,305 → 2,307 emitted), re-run through the
corpus harness:

| program | old | new |
|---|---|---|
| test_reader_alias_takes_handle | REFUSED | **PASS** (byte-identical) |
| test_shared_handle_arg_keeps_object | REFUSED | BUILDFAIL |

0 PASS regressions (nothing else re-emits), 0 new DIFF.

## Residuals (recorded, not hidden)

- `shared_handle_arg_keeps_object`: parts (a)–(c) now carry the handle. Part
  (d) still fails at `Helper.open_into(io)` with `io` an `Array(SpValue)`
  element — `expected argument #1 to 'Array(SpValue)#<<' to be SpValue, not
  String`. Measured pre-existing: HEAD's emitted file contains the identical
  line and fails identically. The status move is REFUSED → BUILDFAIL at the
  program's real next seam, the parked boxed-container `<<` model.
- `+` answers a fresh but *unfrozen* String, so admitting it is semantically
  right; it is simply the shape whose slot widening is observable, and the
  mutation gate is what keeps it out of a slot nothing mutates.
- `pack` was never reached by a constructor site in the corpus: the two shapes
  that fire are `*` (both targets).

## Gate

`bash scripts/crystal_agent_gate.sh` → green (`agree=129 refuse=16 diverge=0`,
manifest 2,307 emitted, inventory 34 rows clean). The corpus PASS count is owed
to the driver's next run: **2,162 expected** (2,161 at the previous HEAD + 1,
with `shared_handle_arg_keeps_object` counted in BUILDFAIL).
