# 2026-11-03 — a rescue variable shared by two clauses asserts at its message read (BUILDFAIL→PASS)

Iteration 538. Frontier: the singleton BUILDFAIL tail. `test_rescue_arms_share_a_name`
was picked because its failure is a plain emitter shape, not a model.

## Measurement

    def two_clauses(x)
      raise x
    rescue Misplaced => e
      puts "M #{e.line} #{e.said} #{e.message}"
    rescue Refused => e
      puts "R #{e.said} #{e.message}"
    end

    Error: undefined method 'message' for Nil (compile-time type is (Refused | Nil))

Two rescue clauses binding the SAME name share one local, and Crystal types that
local `T?` (an arm need not assign it). Ruby is fine: the arm that runs has
assigned it. The emitted `(__spmsg0 = (e).message; …)` therefore does not compile.
The emitter cannot see nilability here: the analyzer says TY_EXCEPTION and the
local is not in `nilable_locals`.

## Change

1. `cr_emit_rescue` collects, per begin, the clause variables bound by MORE THAN
   ONE clause of the same chain into `g->dup_rescue` (names; the shape is rare).
2. The exception `message`/`to_s` arm, when the receiver is such a variable,
   emits `(e).not_nil!.message` with the same class-name fallback — the arm that
   runs HAS bound it, so the assert is exact (and a program that reads it outside
   every arm still gets the ordinary nilable path).

## Result

The program prints CRuby's output byte-identically. Emission manifest delta:
exactly that one program. Re-measured over all 93 `*rescue*` corpus programs:
**1 BUILDFAIL→PASS, 0 regressions** (26 PASS / 4 BUILDFAIL / 63 REFUSED held).

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,479 / DIFF 85 (0 fixable) / BUILDFAIL 310 / REFUSED 7,283**.

## Corpus note

The driver's run `20261103-000556` is CORRUPTED: `results.txt`,
`corpus-gate.txt`, `delta-run.log` and `meta.tsv` are all 0 bytes (the server
restarted while the driver was working), although its driver log line records
PASS 1,478 / BUILDFAIL 311 / DIFF 85 / EXITDIFF 2 / REFUSED 7,283 and `COMPLETE`
exists. It is NOT adopted; the next driver run must re-produce a usable
`results.txt`.
