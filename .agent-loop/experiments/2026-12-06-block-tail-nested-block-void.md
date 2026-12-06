# 2026-12-06 (n294) — a block tail whose call carries a block of its own

## Question

`cr_emit_block`'s raise-only tail arm (`src/codegen_crystal.c:28498-28508`)
appends `nil` when `cr_subtree_has_void_call` (`:27607`) finds a `TY_VOID` call
anywhere in the block tail's subtree. The handoff's diagnosis: the walk is blind
over every ref, so a `raise` living inside a NESTED BLOCK of the tail call is
counted as the tail's own value, and the enclosing block answers `nil` where Ruby
answers the call's value. Is that the cause, does stopping at the block boundary
fix it, and how many programs does the arm actually reach?

## Hypothesis

Ruby's nested block's value is the BLOCK's, not the enclosing call's. The walk
must not descend into a `BlockNode`/`LambdaNode`: the call's own analyzer type
(checks at the current node) already decides whether the tail is NoReturn. The
nested block still gets its own `nil`, because the arm runs for it too.

## Discriminating probes (before any emitter change)

1. Reproduced the divergence from the test itself (no reduction needed — the
   whole program emits at HEAD):

   ```
   bin/spinel --target crystal test/toplevel_include_yield_value_tail.rb -S > t.cr
   crystal build -o t.bin t.cr && ./t.bin          # rc 1: FAIL: raising block
   ruby test/toplevel_include_yield_value_tail.rb  # ok raising block / ... / 6
   ```

   The emitted block (t.cr:1922) is exactly what the handoff showed: the tail
   `raises?() do raise DbErr, "boom" end` followed by `nil`, so `check`'s
   `unless yield` takes the raise.

2. Is `raises?` itself typed VOID? No — the emitted definition (`t.cr:1900`) is
   `def raises?(&)` returning `false`/`true` through a `rescue DbErr`. So the
   `nil` can only come from the walk seeing the nested block's `raise`. The
   diagnosis holds.

3. Hand-patched proof: deleting the outer `nil` (line 1928) makes the program
   build and print `ok raising block` + `ok quiet block`; it then stops on the
   third statement (`T.raises? { raise DbErr, "boom" }`), the same shape through
   the module receiver — i.e. one seam, two sites.

## Census: where does the arm actually fire?

The function has exactly one caller (the arm) plus its own recursion
(`grep -n cr_subtree_has_void_call`), so the census is the emission delta of
the one-line change over the whole corpus, taken with two binaries (a copy of
the pre-change binary must sit in `bin/` — a copy in /tmp cannot find
`builtins/enumerable.rb` and refuses everything, which produced a first,
bogus census of 2,862 changed programs):

```
SPINEL=bin/spinel.head bash scripts/crystal_emission_manifest.sh generate /tmp/.../man.head.txt
SPINEL=bin/spinel      bash scripts/crystal_emission_manifest.sh generate /tmp/.../man.fix.txt
join -t$'\t' -j2 ... | awk -F'\t' '$2!=$3'      # -> 5 programs
```

`test_ensure_keeps_string_raise_cause` (3 nils dropped), `test_fail_diverges_like_raise`
(1), `test_gc_roots_beyond_array` (11), `test_raise_only_method_more_positions`
(1), `test_toplevel_include_yield_value_tail` (2). Every dropped line is a `nil`
after a nested block's `end` (or `end)` / `))`), i.e. exactly the block-boundary
case. 2,857 emitted programs are untouched, so the arm's own population — a
block tail that IS a raise-only call, iteration 675's reason for existing — is
unchanged.

## Result

With the walk stopped at `NK_BlockNode`/`NK_LambdaNode`:

| program | baseline | with the change |
|---|---|---|
| test_ensure_keeps_string_raise_cause | PASS | PASS |
| test_fail_diverges_like_raise | PASS | PASS |
| test_gc_roots_beyond_array | DIFF (oracle-drift, environmental) | DIFF |
| test_raise_only_method_more_positions | PASS | PASS |
| test_toplevel_include_yield_value_tail | REFUSED (DIFF at HEAD) | **PASS**, byte-identical to live CRuby and to its `.expected` |

`crystal_corpus.sh` over exactly those five: PASS 4 / DIFF 1, 0 regressions.

## Conclusion

The arm must not see through a block or lambda literal. The change lands. Two
corrections to the handoff: the baselined
`test_yield_receiver_builtin_itself_hash_and_case_methods` DIFF is NOT this
family — its emission does not change at all, so its `yield-value` inventory row
stays owed by whatever else causes it; and the `yield-value` row n293 owed for
`test_toplevel_include_yield_value_tail` is now moot (the program is a PASS, so
no row is added at the next adoption).
