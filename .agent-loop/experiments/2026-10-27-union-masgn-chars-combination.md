# 2026-10-27 — union masgn targets, chars/length dispatch, Array combinations

- Date: 2026-10-27 (iteration 7 / loop 157)
- Items: `test_container_read_blockless_enumerator` plus the Array
  combination/permutation family.

## Changes

1. **Union fact on masgn targets**: `i, text = pair` with `pair = [0, "hello"]`
   binds each target to a union element type. The MultiWriteNode now registers
   its targets in `union_locals` when the RHS is a mixed array literal (or a
   local bound to one).
2. **`chars` on a union-emitted local**: the poly `chars` arm emitted
   `<recv>.chars`, which does not compile on the Integer arm. When the receiver
   is union-emitted, `sp_chars_any` dispatches at compile time (String/SpStr →
   one-character Strings, else NoMethodError). A *general* poly receiver keeps
   `sp_chars_str`, whose model also answers a user class's own chars — replacing
   it wholesale regressed three PASSes, caught by the changed subset.
3. **`size`/`length` on a union-emitted local**: `sp_len_any` answers
   String/SpStr/Array/Hash sizes, Integer#size (8), and Ruby's NoMethodError for
   the rest (Integer#length included).
4. **Array combinatorics**: `combination`/`permutation`/`repeated_combination`/
   `repeated_permutation` are renamed to Crystal's `...s` spellings for an array
   receiver (a block runs over `.each`).

## Result

```
test_container_read_blockless_enumerator  BUILDFAIL -> PASS
test_array_combination                    REFUSED  -> PASS
test_array_combination_block              REFUSED  -> PASS
test_array_nil_bit_after_shift_and_backtrack  REFUSED -> BUILDFAIL
test_combination_returns_enumerator           REFUSED -> BUILDFAIL
```

The two REFUSED→BUILDFAILs are Crystal's own `Array#combinations` failing to
type-check for Int64 elements ("argument #1 of yield expected to be Int32, not
Int64"), i.e. the Ruby-semantics port of the combinatorics is the next rung; the
blockless Enumerator's *class* also differs from Ruby's, so that program cannot
pass without an Enumerator model. No baselined PASS regressed (6-program changed
set). Expected: PASS 972 adopted-relative (976 true), BUILDFAIL 305, REFUSED
6,585.
