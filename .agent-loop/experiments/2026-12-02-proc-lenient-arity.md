# 2026-12-02 — the `proc` / `lambda` literal surface: Ruby's LENIENT proc arity (iteration 19)

## Frontier re-measurement at HEAD

The handoff's item is the `proc`/`lambda` bucket. A first-obstacle census over
the whole corpus (`SPINEL_CRYSTAL_WHYS=1` on every `crystal_corpus_list.sh`
entry, 9,159 programs, 33 s at 16 jobs) gives **114** programs whose FIRST
obstacle is `method 'proc' is not in the Crystal subset` and **18** for
`lambda`; of those, **32 are sole-obstacle** (the real upper bound on a pure
proc rung). Reading the 32:

| family | programs |
|---|---|
| lenient arity (`.call` with fewer/more args than the literal) | `int_unbox_nil_ops`, `int_unbox_nil_sentinel`, `scalar_class_test_reads_nil` (+ an alias) |
| rest/post params (`\|*a, b\|`) | `array_eq_cross_kind` |
| keyword params (`\|a, k: 1\|`) | `proc_positional_hash_user_call`, `proc_poly_slot_object_arg_user_call` |
| non-local `return` (top-level LocalJumpError) | `toplevel_proc_return`, `toplevel_proc_return_ensure`, `proc_return_ensure_raise` |
| Proc VALUE escape (`&pr`, container, `default_proc=`) | ~14 programs |
| mutable-String handle / cell mutation | ~6 programs |
| `Symbol#to_proc` / `Proc#arity` introspection | `issue_3097`, `proc_introspection` |

The existing arm (`cr_proc_lit_block` + `cr_scan_proc_literals`, the 2026-11-18
rung) already emits a pinned literal as Crystal's `->(...) { }`, but it requires
**every `.call` site to pass exactly the literal's arity** (`ac != nparams` is a
gate). That gate is the one Ruby Proc semantic the emitted representation gets
wrong: a `proc` is LENIENT (a missing argument binds nil, a surplus argument is
evaluated and dropped) while a `lambda` is strict — and the gate currently keeps
both refused.

## Probe (Crystal)

`/tmp/exp/proc-lenient`: Crystal's proc literals take no default parameter
(`->(a : Int32, b : Int32? = nil)` is a parse error) and no splat
(`->(*a : Int32)` is a parse error), so a fixed-arity Proc cannot express
Ruby's leniency by itself. But the emitter knows every `.call` site (the pin
requires it), so the call can be spelled:

* short call -> pad the tail with `nil`, and declare every omitted parameter
  `T?`;
* long call -> evaluate every argument into a temp in Ruby's order, then call
  with only the proc's own parameters (extras dropped).

Hand-patched emitted `.cr` for the two target bodies, compared with CRuby:

```
pr = ->(a : Int64, b : Int64?) { p(b) }
pr.call(1_i64, nil)          # nil
pr.call(1_i64, 2_i64)        # 2
(begin; __e3 = 3_i64; pr.call(1_i64, 2_i64); end)   # 2

pr = ->(a : Int64, b : Int64?) { w = b; p([(w.is_a?(Int)), (w.is_a?(Nil)), true]) }
```
byte-identical to CRuby's `nil`, `2`, `2` and `[false, true, true]`,
`[true, false, true]`.

## Design (the slice landed this turn)

1. `cr_proc_lit_is_lambda` — `->` / `lambda` are strict; `proc` / `Proc.new`
   are lenient.
2. A lenient proc literal may be pinned when a `.call` site passes a different
   arity, provided every argument is a plain value (no splat, no keyword hash
   at a mismatched site) and every parameter any site OMITS is nil-tolerant in
   the body (`cr_proc_param_nil_safe`: `cr_gap_read_ok` plus a class-test
   argument arm and a one-level `w = b` binding follow).
3. The pinned literal's signature marks an omitted parameter `T?`.
4. The `.call` arm spells padding/dropping explicitly.
5. Alias locals (`m = pr`, every read a `.call`) are followed, so
   `scalar_class_test_reads_nil` can be claimed.

A `lambda`/`->` literal keeps the strict gate exactly as before, and a proc
whose omitted parameter is used concretely (Ruby would raise NoMethodError at
the short call) keeps its named refusal.

## Results

Landed: `cr_proc_lit_is_lambda`, the lenient use check (alias locals followed),
the omitted-parameter nil-safety gate, the `(T)?` parameter spelling, and the
call-site padding/dropping arm. Measured over all **751** corpus programs that
mention a proc/lambda: exactly ONE transition, `test_scalar_class_test_reads_nil`
REFUSED->**PASS**, byte-identical to CRuby. 0 PASS regressions, 0 new DIFF,
0 BUILDFAIL exposures. Manifest delta exactly that program (2,652 emitted).

### Parked (the gate would admit them; the pin withholds them)

The same lenient shape appears in two other sole-obstacle programs, and each
then stops at an UNRELATED pre-existing emitter seam — measured by building
them:

1. `test_int_unbox_nil_ops` — BUILDFAIL `undefined method '+' for Nil` at
   `p(x + 1_i64)` (`ops(x : Int64?)`), and after the binary operand fix a second
   one at `p(-(x))` (unary minus). The analyzer's `nullable_int` slot declares
   `Int64?`, while `cr_operand_nilable` only knew the emitter-side pins.
2. `test_int_unbox_nil_sentinel` — DIFF: after the proc lines it prints `0` where
   CRuby prints `nil` at `p t` for a `catch` that throws nil; the emitted
   `sp_unbox_i(sp_catch(...))` maps the boxed nil to the 0 sentinel (the
   program's own subject).

Two candidate one-line fixes were measured and REVERTED (they belong to their
own rungs, and would move emission corpus-wide without buying a PASS here): add
`cr_node_maybe_nil(id)` to `cr_operand_nilable`, and let a nilable receiver's
`to_i` reach `sp_to_i_any` (whose Nil arm is 0). With both, sentinel reaches the
catch seam and ops reaches unary minus.

Because the print-of-nil body shape is exactly what the two parked programs use,
`cr_proc_param_nil_safe` deliberately does NOT accept `cr_gap_read_ok`'s print
arm: a nil TEST/class test, a comparison operand, a truthiness use and a
`w = param` binding are the measured end-to-end shapes. The print form is
rendered correctly in isolation (probed) and is parked behind the two seams.

Next slices of the same item, by size: static Proc introspection folds
(`test_proc_introspection`: `arity`/`lambda?`/`parameters`, where a proc's
required params report `:opt` and a lambda's `:req`), and `Symbol#to_proc`
(`test_issue_3097`).
