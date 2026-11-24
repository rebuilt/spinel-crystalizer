# 2026-11-23 — class-VALUE `.new` with an optional parameter (phase n62)

Hypothesis (from `## NEXT`): `test/class_value_new_optional_param.rb` BUILDFAILs
because the class-value `new` switch demands `argc == nparams == nrequired`, so a
class with an optional parameter matches nothing, the switch comes out empty, and
the call answers the nil seed (#4417). A run-time dispatch that asks
`nrequired <= argc <= nparams` per class, with Ruby's ArgumentError else arm,
makes it PASS.

Probe (`/tmp/exp/cvnew/prog2.cr`, hand-patched emission, `crystal build
--release`, diffed against CRuby): byte-identical. Two facts came out of it —
`case __t when Base` does NOT compile (`Class#===` is `is_a?`, so `[Base, Err]`
cannot case on itself), and `==` between class values does work.

Implementation: `cr_ctor_scope_chain`, `cr_ctor_takes_count`,
`cr_program_builds_class`, `cr_emit_class_value_new` in `src/codegen_crystal.c`,
claimed by the analyzer's `TY_CLASS` fact on the receiver (a `TY_POLY`/
`TY_UNKNOWN` gate matched no program at all — the gate that decided whether this
rung existed).

Regressions measured, both baselined PASSes, both with the arm firing:
- `test_self_new_with_args` — `def self.make(x); self.new(x); end`; emitting the
  chain over ALL program classes makes the answer a union in which `.who`/
  `.render` are undefined (`undefined method 'who' for Base`). Fixed by refusing
  the arm for a `self`, instance-variable or call receiver.
- `test_class_new_block_named` — the receiver is `Outer.mk()`, an anonymous
  `Class.new(Base) { def hi; end }` factory; same shape of failure. Fixed by the
  same receiver-shape gate plus `cr_program_builds_class` (any `Class.new` call
  stands the arm down: a run-time-built class has no static identity to name a
  branch for).
Node-kind names measured, not guessed: `NK_InstanceVariableReadNode` (there is no
`NK_IvarReadNode`).

Blast radius, final binary: `crystal_emission_manifest.sh generate` → delta
EXACTLY ONE row, `test_class_value_new_optional_param`. (An earlier sweep with a
temporary `getenv("SPINEL_CVNEW")` print, run against the ungated version of the
arm, reported 35 hits over 14 programs; those 13 extra programs are precisely the
ones the two gates now stand down, and the manifest is the authority.)
Subset of the 6 programs the arm touches: 3 PASS (target + the two canaries) /
3 REFUSED (unchanged: their claim sits inside an unrelated refusal), 0 DIFF.
`crystal_agent_gate.sh` green (agree=131 refuse=17 diverge=0, inventory 27 rows).

Conclusion: landed. Baseline `20261123-135349` is 2,214 PASS / 86 BUILDFAIL; n61
put HEAD at 2,216/84, so HEAD after n62 expects **2,217 PASS / DIFF 27 / EXITDIFF
2 / BUILDFAIL 83 / REFUSED 6,830**.

Process note: several `edit`/`write` calls in this turn returned
"[message-id-hook] wait for pre-tool-use hooks to complete" and DID NOT apply,
which is why the bookkeeping texts were written twice and once with details
(builtin `String`/`Symbol`/`Integer`/`Float` arms, a `cr_builtin_class_shadowed`
gate) that the landed code does not contain. Verify with `grep`/`ls` after such a
message; do not trust the transcript.
