# 2026-11-01 — mutable-value Hash ivar probed and reverted (no status)

## Plan

`test_hash_each_value_into_mutable_string_param` (after iteration 428's union
element split) stops on a class whose `@h = {}` is pinned `Hash(String,String)`
while its `[]=` parameter is `String | SpStr`. I prototyped:

- `cr_ivar_hash_str_spstr`: an ivar whose `[]=` store assigns a value that may be
  an SpStr is declared `Hash(String, String | SpStr)`;
- the empty HashNode initializer under that ivar write spells
  `Hash(String, String | SpStr).new` (both the statement and the value-position
  ivar-write paths).

It builds and the class is consistent, but the program still stops on the union
HASH STORE: `other = fetch_any(0)` is `Hash(String, Array(SpValue)) | Flashy`,
and `other["x"] = +"ab"` goes through `sp_hash_store_any`, whose concrete
`Hash(String, Array(SpValue))` instantiation rejects the SpStr value. A call-site
split cannot name the Hash arm's K/V (the emitter does not know them), and the
parked poly-hash model is needed; a checked-store fallback would turn sibling
programs into DIFFs (Ruby widens the hash). The prototype moved no status, so it
was reverted with the probe recorded here.
