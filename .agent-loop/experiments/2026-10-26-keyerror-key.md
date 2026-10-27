# 2026-10-26 — KeyError#key and Ruby's "key not found" message

- Date: 2026-10-26 (driver iteration 24 / loop 65)
- Item: `e.key` on a `KeyError` (2 programs: `test_empty_hash_key_context`,
  `test_issue_3027`).
- Hypothesis: Crystal's `KeyError` has neither the missing key nor Ruby's
  message, but both are known at the raise site, so a helper can construct the
  error with both and a reopened `KeyError` can expose `key`.

## Change

- One-argument `Hash#fetch(key)` (scalar key) now goes through
  `sp_hash_fetch`, which raises a `KeyError` carrying the key and Ruby's
  message:

  ```crystal
  class KeyError
    property sp_key : String | Int64 | Float64 | Symbol | Bool | Nil = nil
    def key; sp_key; end
  end
  def sp_hash_fetch(h : Hash(K, V), k : K) : V forall K, V
    h.fetch(k) do
      e = KeyError.new("key not found: #{k.inspect}")
      e.sp_key = k
      raise e
    end
  end
  # the boxed Hash(SpValue, SpValue) forms of the empty-literal pin take the
  # raw scalar key and box it for the lookup
  def sp_hash_fetch(h : Hash(SpValue, SpValue), k : K) : SpValue forall K
  ```

- One-argument `ENV.fetch(key)` goes through `sp_env_fetch`, which raises the
  same error (Ruby's ENV message is the same "key not found: <inspect>").
- The `KeyError` reopen and helpers are appended only when used
  (`g->uses_key_error_key`), so no other program's emission changes. A
  non-scalar key keeps Crystal's plain `h[key]` (the carry field is a scalar
  union).

## Result

```
test_empty_hash_key_context  BUILDFAIL -> PASS    (p e.key -> :missing, 99)
test_issue_3027              BUILDFAIL -> PASS    (e.key -> "SPINEL_...", e.message)
```

Manifest changed for 6 programs: the two above, the already-PASS
`test_hash_fetch_keyerror` (re-run PASS), and three that stay BUILDFAIL
(`hash_one_class_values_bounds`, `hash_store_via_local_from_param_element`,
`issue_3120`). No baselined PASS moved. Expected corpus: **PASS 904, DIFF 72,
BUILDFAIL 358, REFUSED 6,603**.
