# 2026-11-22 — the array SPLICE store with a foreign replacement (phase n43)

## Item

`recv[i, len] = rep` and the Range form `recv[i..j] = rep`, when `rep`'s element
kind is foreign to the receiver's. The two BUILDFAIL survey members are
`test/poly_array_splice_equal_length.rb` and `test/poly_ivar_slice_bound.rb`.

First errors, measured at HEAD (`crystal build --no-codegen` on the emitted file):

```
fresh_poly_ivar_slice_bound.cr:1821:37
  xs[0_i64, sp_splice_count(1_i64)] = [B.new()]
  Error: expected argument #3 to 'Array(A | Int64)#[]=' to be (A | Int64)
         or Array(A | Int64), not Array(B)

fresh_poly_array_splice_equal_length.cr:1774:36
  b[0_i64, sp_splice_count(3_i64)] = [1_i64, 2_i64, 3_i64]
  Error: expected argument #3 to 'Array(Bool)#[]=' to be Array(Bool) or Bool,
         not Array(Int64)
```

## Hypotheses, and which one the compiler disproved

1. **Write a `sp_arr_splice(a, i, n, rep)` helper.** Rejected before building:
   the build error is about the RECEIVER's element type, which no call-site
   helper can change. A helper would also have to reproduce the negative-index,
   clamping, answer-is-the-replacement and nil-padding rules — the last of those
   is the parked nil-extension rung, so the helper could not be complete.
2. **Widen the literal's element union** (`Array(Bool | Int64)`). Rejected: a
   union element type makes every read of the local a union, and the reads that
   are already PASS (`p a`, `xs[0].instance_variable_set`) would need the
   whole nil/union tolerance machinery. `test_poly_ivar_slice_bound` also shows
   why: the value stored is a different CLASS (`B` for `A`), which no element
   union of a FRESH literal can name without becoming `A | B | Int64` and
   breaking the reader's `.instance_variable_set` fold.
3. **Reuse the existing boxed-carrier lift** — `g->arr_box_lits` (the literal
   pin the `fill`, callee-store, fresh-push and constant widenings use,
   iterations 703/715/880/902/884) plus `sp_boxed_arr`. **This is what landed.**

Measured fact that makes the gate cheap: Crystal's three-argument
`Array(T)#[]=` accepts a replacement whose element kind is a SUBSET of `T`'s
union, so `a[1, 2] = [9, 8]` on `[1, "x", :s, nil, 2.5]` already compiles and
`d[1, 1] = [7, 8, 9]` on `[0, "z"]` too. Only a FOREIGN kind fails, which is
exactly the question `cr_lit_push_needs_lift` already asks for a pushed element.

## The change

`src/codegen_crystal.c`:

- `cr_widen_store_recv_lit` / `cr_store_recv_boxed` (renamed from
  `cr_fill_recv_lit` / `cr_fill_recv_boxed`): the array LITERAL a widening store's
  receiver is, and whether a widening scan pinned it into the boxed carrier.
- `cr_scan_slice_boxing` (registered beside `cr_scan_fill_boxing`): for every
  three-argument `[]=`, or a two-argument one whose index is a Range, whose
  replacement is a non-empty array LITERAL, pin the receiver's fresh literal
  (itself, or the literal a local's only write is) when
  `cr_lit_push_needs_lift` says the replacement's kinds match none of the
  receiver's own elements. Skips a splat element, a mutable-String (SpStr
  HANDLE — the shared-handle rung), a local the nil-gap model owns
  (`gap_arrays`), and a non-literal replacement.
- The store sites: three arguments →
  `recv[i, sp_splice_count(n)] = sp_boxed_arr(rep)`; the Range form →
  `recv[range] = sp_boxed_arr(rep)`; `cr_slice_value_boxable` keeps a POLY /
  UNKNOWN replacement on the existing NAMED refusal (Ruby would splice its
  elements one by one at run time — not this model). An empty literal is Ruby's
  delete, spelled `Array(SpValue).new`.
- The two-argument store arm takes the boxed spelling too
  (`else if (cr_store_recv_boxed(...)) box_val = 1`) so `a[i] = v` on a lifted
  literal boxes instead of failing to build.
- The boxed element's ivar reflection: `sp_ivar_get(v : SpValue, …)` and
  `sp_ivar_set(v : SpValue, …)` overloads (inside the gated `uses_ivar_get`
  blocks) that open the box and ask the object inside. Without them the untyped
  generic `sp_ivar_get(v, name)` matches an SpValue receiver and answers NIL —
  a silently WRONG answer, not a build error. That is this rung's trap.

## Probes

Ruby's answers (the `.expected` files are the oracle) for the shapes the rung
touches — equal-length overwrite, lengthening, shortening, self-splice
(`a[0,2] = a[3,2]`, `e[1,2] = e`), a nil-filled receiver, the Range form, and
an Array-valued splice into an object array — are all reproduced: the two
programs run byte-identical.

Hand-patch BEFORE the C change (`/tmp/opencode/n43/patch{1,2}.cr`, built and
RUN): byte-identical to both `.expected` files. After the C change the emitted
files differ from the hand-patch only in the carrier SPELLING at the receiver
(`([sp_box(A.new()), sp_box(0_i64)] of SpValue)` — the pin's existing spelling —
where the hand-patch wrote `sp_boxed_arr([...])`) and the helper block's
position, and both emitted programs build and run byte-identical to CRuby:

```
crystal build -o new_X.bin new_X.cr && ./new_X.bin > out_X.txt
diff -u test/X.rb.expected out_X.txt     # both: no output
```

## Fallout

`crystal_emission_manifest.sh generate`: 33 of 2,329 emitted programs change —
the 2 targets plus the 31 programs that emit the `sp_ivar_get` / `sp_ivar_set`
helper blocks (the two new overloads are inside those gated blocks; the
UNCONDITIONAL prelude is untouched, so no whole-corpus re-emission).

All 33 run through the corpus harness (`crystal_corpus.sh`, 8 jobs):

```
BUILDFAIL   1
PASS        32
MOVES: BUILDFAIL -> PASS  test_poly_array_splice_equal_length
MOVES: BUILDFAIL -> PASS  test_poly_ivar_slice_bound
```

30 baselined PASSes hold, `test_data_ivar_set_value_gc` stays BUILDFAIL at its
next seam (a `Data` value's ivar surface), 0 new DIFF, 0 REFUSED moved.

Gate: `bash scripts/crystal_agent_gate.sh` green (see the commit message).

## Conclusion

One rung, two PASSes, no new refusal, no regression. The lift stays the single
carrier mechanism for "Ruby widens this container in place": splice now feeds it
the same question the push, `fill` and callee-store paths already ask.

Left refused / parked by this item: a POLY or UNKNOWN replacement (needs the
run-time splice of the parked boxed-container / union-member model), a
mutable-String replacement (the shared-handle rung), a receiver that is not a
fresh literal or a single-write local of one (a parameter, ivar or constant
wants the caller-widening wall), and a past-the-END single-index store (the
parked nil-extension padding).
