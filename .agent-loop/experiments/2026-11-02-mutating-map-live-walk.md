# 2026-11-02 — a mutating `map`/`each` block walks the live array (DIFF→PASS, a SEGFAULT fixed)

Iteration 509. Frontier item (2): the crash parked at iteration 508.

## The divergence

    class Pack
      def churn
        hps = @pack.map { |m| @pack.clear; ...300k allocations...; m.hp }
        p hps

Ruby's `map` re-reads the collection's LENGTH at every step, so after `clear`
the walk stops and `hps` is `[1]`. Crystal's `map` captures the size up front and
then reads freed slots — the emitted program **SEGFAULTED** (invalid memory
access), which is why the corpus row is a DIFF and not merely a wrong answer.

## Change

A gated index-driven walk for `map`/`each` with a block that MENTIONS the receiver
in a length-changing call (`clear`, `pop`, `shift`, `delete`, `delete_at`, `push`,
`<<`, `concat`, `unshift`, `insert`, `[]=`):

    def sp_map_live(a : Array(T), &block : T -> U) : Array(U) forall T, U
      out = [] of U
      i = 0
      while i < a.size
        out << block.call(a[i])
        i += 1
      end
      out
    end
    # sp_each_live is the same walk, answering the receiver

The receiver's name is matched (a local or an ivar read), and the arm is limited
to ARRAY receivers (`ty_is_array`/`ty_is_obj_array`).

## Measured trap

The first cut also fired for a HASH receiver (`h.each { |k, v| h.delete(k) }`),
where `sp_each_live(a : Array(T))` does not apply — two baselined PASSes
(`test_hash_each_next`, `test_poly_each_mutating_block`) became BUILDFAIL. The
arm is now array-only and both hold.

## Result

`test_obj_array_map_element_root` **DIFF→PASS** (the segfault is gone and the
answer matches CRuby). Manifest delta is exactly that one program. The affected
four-program subset (`poly_walk_array_kinds`, `hash_each_next`,
`poly_each_mutating_block`, the target) is 3 PASS + 1 unchanged BUILDFAIL.

Its inventory row is now OWED (with `test_yield_block_tail_num_iter` from
iteration 507): the inventory is checked against the baseline, which still
records both as DIFF until the driver's next full run re-baselines.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
that one row, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,455**, DIFF **88** (2 rows owed), BUILDFAIL **315**,
REFUSED **7,299**.
