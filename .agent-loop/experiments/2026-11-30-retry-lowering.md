# 2026-11-30 — Ruby's `retry` lowered to a synthetic begin loop (phase n147)

## Front of the item

The driver's NEXT item asked for a fresh sole-obstacle census before picking
between `Hash.new(default)` in value position and `a `retry``. The census was
re-run this turn over all 9,159 programs with `SPINEL_CRYSTAL_WHYS=1`
(logs under `~/.cache/spinel-census-n147/logs`, 29 s wall at `-P24`; 6,694
refused / 2,315 sole-obstacle). The two buckets are tied at **11 sole
obstacles each**:

- `Hash.new(default) in value position` — the 11 programs are the empty-hash
  return-back-propagation family (`empty_hash_method_return`,
  `hash_new_default_proc`, `hash_return_backprop_polypoly`, ...); the emitter
  refuses because the analyzer leaves the CALL node unresolved in value
  position, and the fix is a return-type back-propagation rung (the local
  binding already has one), not a spelling.
- `a `retry`` — 11 programs: `rescue`, `exception_cause`,
  `ensure_after_rescue_raise`, `retry_beside_ensure`,
  `setjmp_local_volatile`, `hangs_548`, `default_retry_counts_up`,
  `string_split_local_each_retry`, `string_split_map_bang_retry`,
  `string_split_local_each_in_retrying_rescue`,
  `modifier_rescue_return_pops`.

`retry` is a self-contained CONTROL-FLOW lowering that touches no value model,
so it was taken.

## Hypothesis

Ruby's `retry` is only valid in a rescue clause and restarts the begin body.
Crystal's begin/rescue has no form for it, but a raise of a dedicated
exception unwinds exactly like Ruby's jump: through any `ensure` the clause
opened, and past the clause it came from. So a begin whose clause holds a
retry can be emitted as

```crystal
while true
  begin
    <the user begin, unchanged>
    break
  rescue SpRetry
  end
end
```

with the retry site emitting `raise SpRetry.new`, and an `ensure` on the user
begin moved OUTSIDE the loop (Ruby runs it once, when the construct finally
exits — measured: `test/ensure_after_rescue_raise.rb` prints
`ensure after retry` once after `tries 3`).

Value position (`def pd; begin ... rescue retry end; end`, the begin is the
method tail) rides Crystal's `break <expr>`: `break (<user begin>)` makes the
while answer the begin's value. Probed:

```cr
class SpRetry < Exception
end

def f(n)
  begin
    while true
      begin
        break (begin
          n += 1
          raise "x" if n < 3
          n * 10
        rescue
          raise SpRetry.new
        end)
      rescue SpRetry
      end
    end
  end
end
p f(0)          # 30
```

and the ensure-once shape (`p2.cr`: `["body", "body", "body", "ensure"]`) and
the value+ensure shape (`p3.cr`: `11`, `11`, `"ok"`, `"ok"`) both match CRuby.

## Gate (what the lowering must NOT claim)

Soundness hinges on the synthetic `while` not capturing a user `break`/`next`
and on nothing swallowing the `SpRetry`:

- a `retry` under a nested begin that has its own rescue clause belongs to
  THAT begin (it gets its own wrapper), so this begin is not claimed;
- a `retry` under a rescue MODIFIER would be swallowed by the modifier's
  emitted catch-all `rescue` (measured in CRuby: `(retry if n < 4) rescue nil`
  reaches `n == 4`, i.e. the retry does NOT belong to the modifier), so it is
  refused;
- a `break`/`next`/`redo` in the body or the clauses that is not already
  inside its own block/loop would bind to the synthetic `while` instead of the
  user's construct, so the begin keeps the refusal;
- an `ensure` containing `return` keeps the existing SpEnsureReturn rewrite
  and is refused (the retry lowering moves the ensure out of the loop).

## Exact source diff (recorded before touching the tree)

```diff
--- a/src/codegen_crystal.c
+++ b/src/codegen_crystal.c
@@ CrGen flags, after uses_ensure_return
+  int uses_retry;      /* a `retry` in a rescue clause was lowered to a raise of
+                          SpRetry caught by a synthetic begin loop; the class
+                          is appended only then. */
+  int retry_emit;      /* emitting the clause bodies of the begin being lowered:
+                          an NK_RetryNode raises SpRetry. */
@@ before cr_emit_rescue
+/* Ruby's `retry` ... (scan helpers: cr_retry_scan, cr_retry_has_return) */
@@ cr_emit_rescue, after ens_stmts is computed
+  if (clause >= 0 && !g->retry_emit) { ...claim/gate/emit wrapper... return; }
@@ cr_emit_expr default
+      if (k == NK_RetryNode && g->retry_emit > 0) {
+        g->uses_retry = 1;
+        buf_puts(b, "raise SpRetry.new");
+        return;
+      }
@@ prelude, after SpEnsureReturn
+  if (g.uses_retry) buf_puts(&b,
+    "class SpRetry < Exception\nend\n\n");
```

## Measured before landing

Probes under `/tmp/exp/n147` (`p1.cr`..`p3.cr`, Crystal 1.19.1): `break value`
from a while inside begin/rescue yields the value; the ensure outside the loop
runs once; a retry from a clause nested in an inner begin-without-rescue runs
that inner ensure per attempt and restarts the outer body (matches CRuby).

## Result

Manifest delta is exactly the nine programs whose only refusal was the retry
(0 collateral; 2,472 → 2,481 emitted of 9,159). A targeted corpus run of all
eleven retry-sole programs goes from 0 PASS / 11 REFUSED to **8 PASS / 1
BUILDFAIL / 2 REFUSED**:

| program | result |
| --- | --- |
| `test_rescue` | REFUSED→**PASS** (byte-identical) |
| `test_exception_cause` | REFUSED→**PASS** |
| `test_retry_beside_ensure` | REFUSED→**PASS** |
| `test_hangs_548` | REFUSED→**PASS** |
| `test_default_retry_counts_up` | REFUSED→**PASS** |
| `test_string_split_local_each_retry` | REFUSED→**PASS** |
| `test_string_split_map_bang_retry` | REFUSED→**PASS** |
| `test_string_split_local_each_in_retrying_rescue` | REFUSED→**PASS** |
| `test_setjmp_local_volatile` | REFUSED→BUILDFAIL (`previous` is `Int64 | Nil` in the ensure's `context.user = previous`) |
| `test_ensure_after_rescue_raise` | stays REFUSED: reads `$!` in an ensure body (the emitted SpErr slot is stale — a separate rung) |
| `test_modifier_rescue_return_pops` | stays REFUSED: retry under a rescue modifier would be swallowed |

The first draft of the ensure placement emitted the ensure inside the loop (the
recursive `cr_emit_rescue` re-read the ensure from the node), which printed
`ensure after retry` four times; `g->retry_skip_ens` (the begin's node id)
makes the re-entry skip it, and the output becomes byte-identical.

Gate green: `agree=143 refuse=16 diverge=0` (the new ledger case
`retry_restarts_the_begin` pins the ensure-once and valued-begin rules).
HEAD expects **2,352 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 93 / REFUSED
6,678**; the claim stays measured at `20261130-193614` (2 emitter commits of
drift), since a re-baseline needs a loop-owned corpus run.

