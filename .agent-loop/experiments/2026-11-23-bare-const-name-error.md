# 2026-11-23 — a bare constant read nothing can define (phase n61)

## Item

`test/proc_unknown_tail_raise.rb` (BUILDFAIL): a block whose tail is a bare read
of a name nothing defines. Ruby resolves the constant when the read RUNS and
raises `NameError: uninitialized constant NoSuchConst`; Crystal resolves the same
spelling at COMPILE time and rejects the emitted program with
``undefined constant: NoSuchConst``. Goal: emit Ruby's raise, and never break a
program where the name does resolve.

## Hypothesis and discriminating probes

H1 — a bare `ConstantReadNode` whose emitted name is nothing the emitter knows
can be emitted as `raise(SpNamedError.new("NameError", "uninitialized constant X"))`.
`raise` is `NoReturn`, so the expression still fits whatever the read feeds.

Hand-patched the emitted `.cr` first (`/tmp/opencode/exp/n61/pur1.cr`): built and
printed `NoMethodError / NameError / done`, byte-identical to CRuby and to the
pinned `.expected`. Probes on the shapes the raise could land in:

| probe | CRuby | emitter |
| --- | --- | --- |
| `raise(...)` as a statement / a method tail | NameError | builds, byte-identical |
| `y = (Zzz.deep(1) rescue :deep_rescued)` | `:deep_rescued` | `raise(...).deep(1_i64)` builds (a call on `NoReturn` is legal in Crystal) and answers the same |
| `defined?(NoSuch)` | `nil` | **refused before emission** (`defined?` of a constant is outside the subset), so the arm is never reached |
| `rescue NoSuchExc` | NameError | **refused** by the exception-class arm ("the exception class 'NoSuchExc' has no Crystal equivalent") |
| `f = -> { Late }; Late = 1; f.call` | `1` | must NOT raise — the write is AFTER the read, in another scope |

The last row is the trap that decides the gate: Ruby's lookup is by name at run
time, so the claim must stand down for **any** constant write anywhere in the
program (including the `Owner__NAME` spelling a class-body constant is
flattened to), for `require`/`load`/`autoload`/`const_set`/`const_missing`/
`eval`/`*_eval`, and for every name Ruby or this backend itself defines.

## Measurement: which corpus programs claim the arm

`require` leaves **no node** in the node table (the loader splices the file in)
— a first version scanned nodes and so let 42 `TCPSocket` + 20 `UDPSocket` claims
through from `require "socket"` programs, which would have turned working
programs into a wrong `NameError`. The loader's registry is the right source:
`g_nrequired_features > 0 || g_require_unread` (iteration 44 already read
`sp_feature_required` for the same reason).

Second measurement: an emission-only sweep of all 9,159 programs
(`bin/spinel --target crystal f -S`, 30 s at `-P16`) with a temporary
`SPINEL_CRYSTAL_DEBUG_CONST` print at the claim:

* before the tightenings: **145 programs** claimed. Intersected with
  `test/crystal_corpus_baseline.txt` that is 3 programs —
  `test_const_builtin_mixin_presence` (PASS, name `PI`),
  `test_flock_nonblock_held` (PASS, name `SystemCallError`) and the target
  (BUILDFAIL, `NoSuchConst`). **Two of the three are baselined PASSes**, so the
  naive gate regresses the ledger.
* `PI` is in scope through `class MathMixin; include Math` (the emitter's
  `includes_math` flag covers only a top-level include), and `SystemCallError`
  and the other Ruby builtins are not filtered by `comp_class_index`. Both went
  on the never-claim list: the whole measured `Object.constants` surface of this
  corpus's oracle (`ruby -e 'p Object.constants.map(&:to_s).sort'`, 120 names —
  over-broad by the default gems loaded there, which is the safe direction),
  plus `PI`/`E`, the emitter's own `Sp*`/remapped spellings and Crystal's types.
* after the tightenings: **1 program claims, and it is the target**. The
  manifest diff confirms it — exactly one line changes.

## Result

`bash scripts/crystal_agent_gate.sh`: the only red leg before regeneration was
the manifest, naming exactly `test_proc_unknown_tail_raise`. A
`scripts/crystal_corpus.sh` run over the three touched programs reports
`PASS 3` (target BUILDFAIL→PASS byte-identical; both baselined PASSes hold).
