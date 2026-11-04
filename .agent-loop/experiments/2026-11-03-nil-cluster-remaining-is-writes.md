# 2026-11-03 (31) — what is left of the `Index out of bounds` cluster is the nil-EXTENSION WRITE (measured; no source change)

Re-running the remaining members of the cluster at HEAD, and reading their
sources, puts all of them on one missing model:

| program | first failure |
|---|---|
| `test_or_default_never_nil` | `@ram[i % 8] = v` — a WRITE past the end of `@ram = [0] * 4` (Ruby pads with nil) |
| `test_nested_while_shared_header` | `a[a.size + j] = a[i] + j` — a growth WRITE inside a loop |
| `test_hoisted_arg_keeps_nil` | `ys[1]` is nil (read fixed by 597's machinery would apply), but the callee's `a + b` must then raise `NoMethodError` for nil, which needs a dynamic `+` |
| `test_hash_nil_key_local_copy` | blocked on the analyzer element-iterator flag (602) |
| `test_hash_nil_key_program_last_print` | ADOPTED PASS (599) |

So the cluster's remainder is not another tally gap: it is the **nil-extension
representation** — an array that a store can grow must have `T?` elements (Ruby
pads the gaps with nil) and the store must go through a helper that grows and
pads. That is a declaration/representation change (every read of such an array
then yields `T?`), which 592 measured cannot be approximated by making the READ
nilable alone: `[]?` without a nil-tolerant use regressed six programs.

The cheapest discriminating experiment for the next attempt is on
`test_or_default_never_nil` alone: declare `@ram : Array(Int64?)` (an ivar whose
only write is a literal `[0] * 4` and whose stores can exceed its length), route
the store through `sp_aset_pad`, and run the program plus the ivar-array PASS
subset. If that holds, the local form (`grow`) follows.

No source change; the tree is at HEAD.

Counts unchanged: PASS 1,524 expected / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276.
