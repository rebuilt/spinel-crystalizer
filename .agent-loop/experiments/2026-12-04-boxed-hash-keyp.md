# Hash#key? on a boxed hash: measured, PARKED (0 PASS, 11 downgrades)

Date: 2026-12-04 (iteration 4 of the 2026-12-04 run)

## Hypothesis (the assigned item)

A per-name sole-obstacle survey named `Hash#key? on a boxed value (Crystal
defines only has_key?, and the dispatch seam has no arm for it)` as the ONLY
refusal in 12 programs: `empty_hash_nonscalar_key`, `empty_hash_param_default`
and the ten `hash_nil_key_*` programs. The concrete-hash path already rewrites
`key?` -> `has_key?`; the refusal claimed these 12 because their receiver is a
hash pinned to the boxed-key kind (`cr_recv_pin_kind == 2`) and their key is a
VARIABLE, which the old arm allowed only for a literal. So the rung looked like:
let the pinned receiver pass its RAW key to Crystal's own `has_key?` (which is
`def has_key?(key)` untyped and compares `entry.key == key`, i.e. SpValue's
`==` -- the same comparison the pinned carrier's `[]` read and `[]=` store use).

## Measurement (temporary KEYQDBG print in the refusal arm)

All 12 fire the same refusal. The key kinds and the pin:

| program | key kind | pin |
|---|---|---|
| empty_hash_nonscalar_key | `TY_INT_ARRAY` (`[1, 2]`) | 2 |
| empty_hash_param_default | `TY_POLY` (`name003`, a String param) | 2 |
| the ten hash_nil_key_* | `TY_INT` (`x`, a block param) | 2 |

The arm was then implemented as: pin==2 and the key kind is an immediate
(INT/STRING/SYMBOL/BOOL/NIL) or POLY/UNKNOWN -> fall through to the ordinary
`has_key?` rename with the raw key; a container/Range/Float/SpStr key keeps the
named refusal. (Float: the carrier's `==` says 1 == 1.0 where Ruby's `eql?`
says false; container: the carrier stores the key as a `SpBox`, compared by
identity.)

## Result: 0 PASS

Built and ran all 12 against live CRuby:

| program | result | first next seam |
|---|---|---|
| empty_hash_nonscalar_key | REFUSED (kept) | Array key kind |
| empty_hash_param_default | BUILDFAIL | `sp_send_any` arg is `(Array(SpValue) \| Array(String))` at `d003.empty?` (the boxed-container union) |
| hash_nil_key_caller_local | BUILDFAIL | `Hash(SpValue, SpValue)#[]=` got Int64 at `g[7] = 1` (the receiver read is typed nil by the nil-flow) |
| hash_nil_key_method_answer | DIFF | run-time `Index out of bounds` at `b = ints[i]` (i = 7) |
| hash_nil_key_method_answer_begin | BUILDFAIL | `first_seen` parameter 2 is Int64, the call passes `(Int32 \| Int64)` |
| hash_nil_key_method_answer_beside_literal | DIFF | `Index out of bounds` at `b = ints[i]` |
| hash_nil_key_method_answer_case | BUILDFAIL | `first_seen` parameter 2 (as above) |
| hash_nil_key_method_answer_elsif_ladder | DIFF | `Index out of bounds` at `b = ints[i]` |
| hash_nil_key_method_answer_logic | BUILDFAIL | `first_seen` parameter 2 |
| hash_nil_key_method_answer_logic_bare | BUILDFAIL | `first_seen` parameter 2 |
| hash_nil_key_method_answer_rescue_mod | BUILDFAIL | `first_seen` parameter 2 |
| hash_nil_key_method_answer_rescue_mod_bare | BUILDFAIL | `first_seen` parameter 2 |

Landing it would replace 12 honest refusals with 3 DIFF + 8 BUILDFAIL and gain
nothing, so the change was REVERTED (tree at HEAD).

## Conclusion

The 12 are not a `key?` cluster: every one is the parked nil-extension read
(`[3, b, 3, b]` where `b = ints[<dynamic out-of-range>]` must be Ruby's nil,
then flows through array literals, `tally`/`count`/`first_seen` parameters).
The two extras have their own models (boxed-container union; the mutable-String
value in a typed hash). `empty_hash_nonscalar_key` also shows that the pinned
carrier's ARRAY key read is already dishonest (`h[sp_box([1,2])]` is a `SpBox`
compared by identity, so its `p h[[1, 2]]` prints nil where CRuby prints
"pair"), so that program cannot reach PASS through `key?` at all.

Parked in `BLOCKERS.md` with the per-program seams; the unblock is the
nil-flow-through-locals model (a dynamic index read that is used
nil-tolerantly takes `[]?`, and the receiving parameter widens to `T?`).
