# 2026-12-06 (n302) — the union/boxed arithmetic operand rung: measured, NOT landed

## Item

`## NEXT` named the arithmetic twin of `sp_rel_any`: an operand of `+` that is a
UNION or BOXED value does not type check, and the two BUILDFAILs n301 left in
its wake were claimed to be "the frontier's cheapest pair" sharing one root —
`test/index_opw_local_hash_recv_root.rb` and `test/poly_each_struct_elsewhere.rb`.

## Hypothesis

One gated kind-dispatch helper (`sp_add_dyn`, the `sp_rel_any` shape) clears both
programs' `+` seam and each program then builds.

## Method

1. Reproduced both `crystal build` errors verbatim from the HEAD emission
   (`/tmp/opencode/n302/a.cr`, `b.cr`).
   - A: `expected argument #1 to 'Int64#+' to be Int64, not (Int64 | String)`
     at `__spixr5[__spixk6] = __spixr5[__spixk6] + (if i.even?() "y" * 50_i64
     else 2_i64 end)` (from `mixed`, `test/index_opw_local_hash_recv_root.rb:43`).
   - B: the same with `not SpValue` at `acc[0] += op` (`test/poly_each_struct_elsewhere.rb`).
2. Instrumented the emitter with a temporary `SPINEL_IXP_DEBUG` print in the
   `NK_IndexOperatorWriteNode` arm to read the ANALYZER types at the failing
   sites (that print has been reverted; the tree is clean and `bin/spinel` is
   byte-identical to `bin/spinel.head`):
   - A: `recv=str_poly_hash val=poly` — the LHS read is a `String | Int64`
     element of a `str_poly_hash`, the RHS is the analyzer's POLY value.
   - B: `recv=int_array val=poly` — a boxed (`SpValue`) operand beside a
     concrete `Array(Int64)` carrier.
3. Hand-patched A's emitted `.cr` with the dispatch helper (verified spelling,
   `/tmp/opencode/n302/a_patch.cr` — builds past the `+`):

   ```crystal
   def sp_add_dyn(x, y)
     xa = x.is_a?(SpStr) ? x.to_s : x
     ya = y.is_a?(SpStr) ? y.to_s : y
     if xa.is_a?(Int) && ya.is_a?(Int)          then xa.to_i64 + ya.to_i64
     elsif xa.is_a?(Int) && ya.is_a?(Float)     then xa.to_f + ya
     elsif xa.is_a?(Float) && ya.is_a?(Float)   then xa + ya
     elsif xa.is_a?(String) && ya.is_a?(String) then xa + ya
     elsif xa.is_a?(Array)  && ya.is_a?(Array)  then xa + ya
     else                                            sp_binop_bad("+", xa, ya)
     end
   end
   ```

   A CRYSTAL GENERIC (untyped parameters) is what makes this type check: it is
   specialized per call site, the statically-false `is_a?` arms are eliminated,
   and the answer type is the specialization's — the same mechanism that makes
   `sp_rel_any` (n922) work. `sp_binop_bad`/`sp_binop_arg_name` (the existing
   coercion-error pair) answer Ruby's `TypeError` text; the helper needs a
   `class TypeError < Exception` and must be emitted BEFORE the first top-level
   `def` that calls it.
4. Continued patching A to byte-identical to CRuby to count the remaining seams.

## Result — hypothesis DISPROVED

`sp_add_dyn` clears the `+` seam (verified: the `Int64#+` error is gone), and
each program then stops on further, UNRELATED seams:

| program | seam 1 (this rung) | seam 2 | seam 3 |
| --- | --- | --- | --- |
| `index_opw_local_hash_recv_root` | union `+` ✔ cleared | `h["a"].size` → `undefined method 'size' for Int64 (compile-time type is (Int64 \| String))` — the parked union `.size` dispatch (n636) | `def junk = Array.new(500){…}.size` answers Crystal **Int32**, so `h["z" => junk]` becomes `Hash(String, Int32)` and `+ 7_i64` fails: `expected argument #2 to 'Hash(String, Int32)#[]=' to be Int32, not (Int32 \| Int64)` — a method-TAIL `.size` is not narrowed to Ruby's Integer (n300 narrowed only the `&:sym` desugar) |
| `poly_each_struct_elsewhere` | boxed `+` ✔ cleared | `acc[0] += op` stores into a CONCRETE `Array(Int64)` carrier: the boxed-store container widening (n703/n880 family) | — |

So the rung the handoff called a "cheap pair" is **three rungs for one program
and two for the other**, and landing the arithmetic dispatch alone gains
**0 PASS** while re-emitting every program that has a poly/union operand beside a
`+` — pure manifest churn with no status move. Not landed.

Two side observations, both disproved by probe:
- The `Hash(String, Int32)` above is NOT an endless-def literal problem:
  `def lit_hash = { "a" => 1 }` emits `{ "a" => 1_i64 }` correctly
  (`/tmp/exp/p1/`). The Int32 comes from Crystal's `Array#size`, i.e. from the
  method-tail `.size` not being narrowed.
- The `uniq!` `__spubn1` temp defect `## NEXT` also offers is not reachable at
  HEAD: its only exposing program `test/poly_array_uniq_bang_dups` is REFUSED
  (emit rc=1) on the program's own `def hash`, which n298 measured and reverted.
  Fixing the temp would move 0 programs.

## Conclusion

The `sp_add_dyn` spelling above is the validated design for the arithmetic rung
and should be landed **together with** (a) the union `.size` dispatch or (b) the
boxed-store container widening, whichever is taken; alone it buys nothing. The
two named targets are NOT one item. Reverted; no source change; counts stay
**2,709 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,292** expected.
