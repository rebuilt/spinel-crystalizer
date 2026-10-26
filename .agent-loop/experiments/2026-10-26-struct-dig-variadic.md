# 2026-10-26 — Variadic `Struct#dig`

- Date: 2026-10-26 (driver iteration 5 / loop 46)
- Corpus key: `test_struct_dig` (`undefined method 'dig' for Person`).
- Hypothesis: extend the iteration-45 one-key `dig` arm to the variadic form.

## Evidence

Ruby's `Struct#dig(key, *rest)` is `self[key]` for one key and
`self[key].dig(*rest)` for more; a missing member, an out-of-range position or a
nil intermediate all answer nil (unlike `[]`, which raises NameError/IndexError).
The emitted struct class has `[]` for Symbol/String/Int64; the iteration-45 arm
only handled `argc == 1`.

## Change

The struct `dig` arm now accepts one or more keys and emits the bracketed chain
`recv[k1][k2]…` inside `(begin … rescue nil end)`, so a miss at any step answers
nil, matching Ruby. The `NameError` runtime class flag is still set (the struct
`[]` arm may raise it).

## Result

- `test_struct_dig` BUILDFAIL → **PASS** (member dig by symbol/string/int and
  nested hash dig).
- The manifest changed for **exactly that one program**.
- 3-file struct-dig subset: 3 PASS, including the two iteration-45 gains.
- 1-file manifest subset: the target, BUILDFAIL→PASS; no other program moved.

## Follow-up

The `Hash(…)#[]=` key/value mismatch cluster was re-probed first: the user store
arms do not see the mixed-key shapes (the failure comes from
`sp_hash_store_any`'s generic branch), and a static key-family test did not fire
(`h2[:b] = 2` reports `Hash(String,Int64)`). It remains the poly-hash
representation seam, parked with the cluster description in STATE.
