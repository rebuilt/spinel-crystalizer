# 2026-10-28 — three M3 attempts measured and reverted

All three were run against the current 304–305-program BUILDFAIL list and the
difference ledger; none could be landed, and the blocking fact is the same each
time. Recorded so the next attempt starts from the measurement, not the guess.

## 1. `Hash(K, V)#[]=` through `sp_hash_store_any` (2 programs)

`test_hash_store_boxed_returns`, `test_hash_store_via_local_from_param_element`:
the failing line is inside the *helper*, not the call site —

```crystal
def sp_hash_store_any(h, k, v)
  case hh = h
  when Hash(SpValue, SpValue) then hh[sp_box(k)] = sp_box(v)
  when Array(SpValue)         then hh[k.as(Int)] = sp_box(v)
  else                             hh[k] = v      # Hash(String, Int64) with a String value
  end
end
```

The receiver is a union whose concrete hash arm cannot hold the pair, so the
`else` arm does not compile. Ruby widens that hash; the backend would need the
*analyzer* to widen the hash the store reaches through the box
(`r0 = {"x" => 0}` … `br["x"] = "s"`), which is an inference change, not an
emitter one. Refusing at the call site is not possible either: the receiver's
union arms are not known to the emitter.

## 2. `Exception#message` as a String (3 programs)

Ruby's `Exception#message` is always a String; Crystal's is `String?`. Routing
the no-argument call through `sp_exc_message(e)` (message, or the class name when
unset — Ruby's default text) makes all three build. They then **DIFF**, each for
an independent reason — so the change is a BUILDFAIL→DIFF conversion and was
reverted:

- `test_cmp_two_elem_reads`: the binary produces no output (the known
  `crystal/system/unix/time.cr` crash, BLOCKERS #22);
- `test_dir_entries_children`: `Dir` error text (`Error opening directory:
  '/x': No such file or directory` vs Ruby's `No such file or directory @
  dir_initialize - /x`);
- `test_sort_block_nil_answer`: NaN/nil min/max/sort answers.

## 3. Block auto-splat for an unknown yield row (2 programs)

`test_issue_2930` (`r.reject { |a, b| b == 0 }` with `r` a poly block param) and
`test_uniq_block_pair_splat` (`a.uniq { |x, y| x }`).

The plain destructuring path (`a, b = elem`) only fires when
`ty_block_yield(recv_ty, meth)` knows the row; for `TY_POLY`/`TY_POLY_ARRAY`
receivers it returns 0. A guarded binding
(`a = elem.is_a?(Array) ? elem[0]? : elem`, `b = … : nil`) plus a proxy lookup
on the array family row made `test_issue_2930` **PASS** — but re-running the
affected programs showed **6 baselined-PASS regressions**
(`case_empty_literal_branch` etc. survived, but `concat_boxed_source` and
`fold_nonempty_array_seed` went BUILDFAIL and `hash_const_into_defaulted_param`,
`poly_each_mutating_block`, `poly_recv_hash_each_dispatch`,
`reduce_array_accumulator` went DIFF). The array-family proxy row does not
describe what those calls yield, so the guard changes the parameters' types.
Letting the table row win when it exists restored the ledger (`agree=104`) but
the regressions stayed. Reverted.

**Conclusion:** all three need a fact the emitter does not have (the widened
container the analyzer chose, the exception message's non-nil contract at the
use site, or the real yield arity of a poly receiver). None is a call-arm tweak.
