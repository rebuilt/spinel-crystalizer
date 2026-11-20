# Container freeze: the census, and the Array index store (n5g)

Date: 2026-11-19 (loop iteration 10). Assigned item: "Ruby's frozen bit on a
CONTAINER ELEMENT" -- `xs[0].freeze` then `xs[0] << "x"` raising FrozenError.

## Census (hypothesis: the element freeze is the gap) -- DISPROVED

Hypothesis: emitted programs refuse `freeze` on an element read of a container.
Command: for every key in `test/crystal_emission_manifest.txt` (2,279 emitted
programs) re-emit with `SPINEL_CRYSTAL_WHYS=1` and grep the refusal lines for
`freeze`. Result:

    programs emitted and re-emitted: 2279
    programs whose whys mention freeze: 0

Both `freeze` arms answer, so no emitted program asks for the refusal: the
element path is answered by n5f's `cr_call_returns_spstr_ivar` (a mutable-String
element read answers SpStr and `freeze` is a no-op on it), and a whole-container
`freeze` is answered by `cr_scan_is_container_frozen`. So the item as framed has
no subject.

The refusal `method 'freeze' is not available on this receiver` comes from
`cr_scan_container_freeze`'s companion `cr_freeze_unsupported`. Restricting the
census to the 16 programs whose ONLY first-obstacle line names `freeze`: 15 are
Array/Hash container freezes, 1 reports `has=0`.

## Instrumented veto table (the real gap)

Hypothesis: the scan releases a program only when every write to a frozen
container is a site it can render, and that list has one Hash-only member.
Command: temporary `CR_DBG_FZ=1` prints from `cr_scan_container_freeze` (the
prints were reverted before this step was committed), over those 16 programs.
Result: see the table below. `cr_frz_hash_store` -- the only allowed write site
-- claimed a Hash receiver and nothing else, so `[1,2,3].freeze[0] = 9` was
"unsupported assignment to a frozen container" and the program refused. The
other vetoes are methods the program never calls on a frozen receiver (the
frozen check for `slice!`, `shift`, `pop`, `map!`, `merge!`), which is why those
programs are refused without any frozen mutation in them.

## CRuby 4.0.9 `[]=` on a frozen Array (probe: /tmp/exp/fz/probe.rb)

    a[1] = 9 (in range)      FrozenError: can't modify frozen Array: [1, 2, 3]
    a[3] = 9 (== len)        NO raise -- grows to [1, 2, 3, 9]
    a[-1] = 9                IndexError: index -5 too small for array: minimum is -3
    a[-3] = 9 (in range)     FrozenError (frozen test beats the index test)
    a[1.7] = 9 / a[true] = 9 / to_int object   FrozenError; to_int NEVER runs
    a[:x] = 9                FrozenError (not the Symbol TypeError)
    h[:a] = 9 (frozen Hash)  FrozenError: can't modify frozen Hash: {:a=>1}
    h.delete / h.clear       FrozenError: can't modify frozen Hash: {:a=>1}

Conclusions taken into the gate: the frozen check precedes index conversion, so
a typed store renders those shapes correctly; a negative index is the one shape
that would print the wrong message; past-the-end growth is Ruby semantics the
parked nil-extension rung owns. The literal index gate therefore answers
`ix >= 0` only.

## Measured

**Before:** `test/frozen_array_error_inspect.rb` (the 2026-09-24 reproducer
`916ec8d62`: four frozen arrays stored through a literal index, plus `<<` on a
frozen `Array(String)`) is REFUSED; its baseline row 3037 says REFUSED.

**After:** `cr_frz_index_store` (Array/Hash receiver, literal non-negative
index) releases it: the store emits `(SpFrz.check(f); f[0] = false)`, whose
class name and `inspect` are computed at run time. The program builds and is
**REFUSED -> PASS**, byte-identical to its `.expected`:
`can't modify frozen Array: [true, false, true]`, `[1, 2]`, `[1, "a"]`,
`["x", "y"]`, `true`. Manifest delta is exactly that one row (2,279 -> 2,280
emitted / 6,879 refused). Gate green: agree=129 refuse=16 diverge=0, inventory
clean at 32 rows (26 structural, 6 environmental).

**Tree churn** (recorded because it cost this turn time): a prior session left
two UNTRACKED test files, `test/frozen_array_error_inspect.rb` (a frozen Hash
store, 42 bytes) and `test/frozen_container_element_mutate.rb`
(`a = [1, 2]; a.freeze; a[1] = 9; p a`). At 15:33 the n5f commit landed and the
working tree again holds HEAD's tracked `frozen_array_error_inspect`; the other
file is gone. Neither name is in the current 9,159-program corpus list or the
committed baseline, so no status move belongs to them -- but the 14:48 driver
run lists `test_frozen_container_element_mutate DIFF` (Crystal then printed
`frozen Array: [1, 2]`, CRuby `can't modify frozen Array: [1, 2]`), which the
next run will not reproduce. Untracked notes under `.agent-loop/experiments/`
disappear the same way: this file was written at ~15:40 and found truncated at
16:10 -- re-verify a note after writing it.


## The veto table (per-program, for n5h)

```
hash_frozen_dup_inspect          frozen?    frozen?  frozen?
array_frozen_dup_taint           frozen?    frozen?  frozen?
array_freeze_taint               frozen?    frozen?  frozen?
array_frozen_each_rejects_mutate frozen?    frozen?  frozen?
array_frozen_freeze_idempotent   frozen?    frozen?  frozen?
array_frozen_replace             frozen?    replace  dup, replace, frozen?, hash, replace
dir_frozen_each_rejects_mutate   frozen?    frozen?  frozen?
env_hash_frozen_each_rejects     frozen?    frozen?  frozen?
hash_compare_by_ident_frozen     frozen?    frozen?  frozen?
frozen_array_index_assign        slice!     slice!   -
frozen_array_modify_helpers      slice!     slice!   clear, delete, delete_at, slice!
frozen_array_helpers_mutation    slice!     slice!   clear, delete, slice!
array_frozen_helpers_beyond      shift      slice!, pop, shift  clear, compact!, delete, delete_at, flatten!, pop, push, shift, slice!, uniq!
array_slice_bang_frozen          slice!     slice!   slice!
frozen_hash_merge_bang           merge!     map!, merge!  clear, compact!, delete, keep_if, map!, merge!, replace, select!, transform_keys!, transform_values!
array_map_bang_frozen            map!       map!     clear, compact!, delete, map!, pop, push, reject!, replace, select!, shift, slice!, sort!, sort_by!, uniq!
issue_3002                       merge!     map!, merge!  clear, compact!, delete, delete_if, each, each_pair, keep_if, map!, merge!, replace, select!, transform_keys!, transform_values!
frozen_container_element_mutate  -          -        (released; DIFF, see the finding above)
array_fresh_frozen_push          <<         <<       -
map_bang_fresh_receiver          map!       map!     map!
```

(Columns: first veto; "unchecked" = the method called on a container the scan
proved frozen; "frozen?" = the program-wide veto, whose container reads are
listed last.) `test/issue_3002` and `test/frozen_hash_merge_bang` also list
`each`/`each_pair`/`delete_if`/`keep_if`/`transform_*!` -- n5h only needs the
mutators those programs actually call.
