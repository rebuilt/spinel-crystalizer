# 2026-11-09 — a mixed-literal element read in CALL-ARGUMENT position (+1 PASS)

## Hypothesis

Iteration 821 left `test_poly_match_interp_pattern_user_claimed` at
BUILDFAIL: `rate(outs[0], "clock.rate")` with `outs = ["key:...", 1]` handed a
`Int64 | String` union to a parameter whose body calls `match`. The
instantaneous cast in `cr_fresh_literal_elem_ty` (`outs[0].as(String)`) was
gated to USER-OBJECT elements of a local literal; a scalar element was cast
only when the read was a call RECEIVER. The read here is a call ARGUMENT.

## Measurement

A temporary debug print showed the function entered with
`mixed=1, et=TY_STRBUF, els[vi]=StringNode`, and the local branch returned 0 at
`if (from_local && !ty_is_object(et) && !argpos …)`. The read's parent is an
`ArgumentsNode` (kind 5), whose parent is the `CallNode` — so an argument
position check must climb one level.

## Change

- `cr_local_reads_only_indexed(g, recv)`: every read of the local must be the
  receiver of a plain `[]` read, so the array never escapes to a callee that
  could store into it (the same evidence `cr_range_bound_cast` uses).
- `cr_fresh_literal_elem_ty`: a read in CALL-ARGUMENT position (parent
  `ArgumentsNode` → `CallNode`) of a local whose literal is its single write and
  whose reads are all indexed is cast to the selected element's type. A
  `TY_STRBUF` element that is emitted as a mutable `SpStr` is left to its union
  (the String spelling would not type check).

## Result

Manifest delta is exactly 10 programs (the local's array must not escape, which
kept four broader candidates out). Targeted corpus run over all 10:

- `test_polyarray_insert_delete_at` BUILDFAIL→**PASS**, byte-identical to CRuby.
- `test_poly_match_interp_pattern_user_claimed` stays BUILDFAIL (821's recorded
  exposure); its next seam is `find(...)` answering `MatchData | Nil` and the
  chained `[1]` — a nil-flow rung, not the cast.
- The other 8 keep their baseline status (4 PASS, 4 BUILDFAIL): no PASS
  regression, no new DIFF.

## Build-environment repair (same turn, not a source change)

The driver's gate log `gate-001.log` showed `make bin/spinel` failing in
`-lcrypt` (libxcrypt is not on the nix GCC's default linker path). The checkout
was left with no `bin/spinel`, so every later gate step failed. Repair: the
gitignored machine-local override `local.mk` (a facility `common.mk` documents)
adds `LDFLAGS += -L/run/current-system/sw/lib`; `make bin/spinel` and the gate
are green again. No tracked file changes for this.

## Conclusion

Land. Counts at HEAD: PASS **1,733**, DIFF 32, EXITDIFF 2, BUILDFAIL 202,
REFUSED 7,190.
