# `first`/`last` on a statically non-empty array (iteration 9, 2026-11-17)

## Item

`test/index_store_stmt_receiver_first`'s `put_block_index`:

```ruby
@data[[i].map { |k| swap(k) }.first] = "b"
```

Ruby's `first` on a one-element literal is the element itself, so the store
index is an Integer. The emitter's `CR_POLY_CONTAINERS` arm spelled every
Array `first`/`last` as Crystal's nil-answering `first?`/`last?`, so the index
was `Int64 | Nil` and the build failed:

```
Error: expected argument #1 to 'Array(String)#[]=' to be Int, not (Int64 | Nil)
```

## Measurement

Hand-patch first: the emitted `.cr` with `.first?` -> `.first.not_nil!` at that
one site built and printed CRuby's exact ten lines:

```
["q", "b", "c"] / ["z", "y", "x"] / ["a", "r", "c"] / ["z", "y", "x"] /
["a", "b", "b"] / ["z", "y", "x"] / [1, 0, 3] / [7, 8, 9] / [9, 2] / [5, 6]
```

`diff -u ref.out got.out` -> identical.

The isolated repro `[1].map { |x| x }.first` at top level is REFUSED by a
different path ("an index read on a `do ... end` block call"), because the
analyzer rewrites `first` to `[]`(0) for a concrete Array; the target keeps the
`first` call because `swap` assigns an ivar, so its receiver type is not the
concrete-array narrowing and the `CR_POLY_CONTAINERS` arm claims it.

The sibling `test_dup_untyped_index_write_shape` has a different, single error
(`undefined method '[]' for Int64` on `(node[0_i64]).not_nil!`): its receiver is
a block parameter Crystal monomorphized narrow, i.e. the parked poly-parameter
model, not this arm. It is not in this slice.

## Change

`cr_expr_nonempty_array` (depth-bounded): an array literal with elements, a
local whose only write is one (the existing `cr_local_binds_nonempty_array`), or
a count-preserving iterator (`map`/`collect` with a block that cannot `break`,
`sort`/`sort_by`/`reverse`/`rotate`/`dup`/`clone`/`to_a` with no block) over
such a value. The `first`/`last` arm then emits `.first`/`.last` (the element
type) instead of `.first?`/`.last?`.

## Result

Manifest delta is EXACTLY one program (`test_index_store_stmt_receiver_first`).
The corpus harness over that one program: PASS. Full gate green (build, refusal
gate, manifest 2,175 emitted / 9,159, inventory 32 rows, ledger agree=118
refuse=17 diverge=0). Gain: 1 BUILDFAIL -> PASS.
