# 2026-10-27 — MatchData named-group access and #names

Item: `test_matchdata_named_groups` (REFUSED for `names`).

## Measurement (CRuby 4.0.6)

```
m = "2026-06".match(/(?<y>\d+)-(?<mo>\d+)/)
m[:mo]            # "06"   -- a Symbol names the group (m["mo"] too)
m.named_captures  # {"y"=>"2026", "mo"=>"06"}
m.names           # ["y", "mo"]
alt = "x".match(/(?<a>x)|(?<b>y)/)
alt[:b]           # nil    -- a KNOWN but unmatched group
m[:nope]          # IndexError: undefined group name reference: nope
```

Crystal's `MatchData#[]` takes a String (not a Symbol), raises KeyError for a
known-but-unmatched group, and has no `names`.

## Change

- `md.names` (argc 0, TY_MATCHDATA) emits `.named_captures.keys` (the same
  pattern order); the refusal row was removed.
- `md[:name]` / `md[sym]` emit `sp_md_name(md, name)`, which raises Ruby's
  IndexError ("undefined group name reference: <name>") for an unknown name and
  answers nil for a known-but-unmatched one; a value position asserts.
- The arm is restricted to a STATICALLY MatchData receiver: with the poly
  `cr_expr_may_matchdata` heuristic included, `test_poly_recv_hash_dup` (a
  Hash receiver with a user `match`) turned DIFF → BUILDFAIL.

## Result

- `test_matchdata_named_groups`: REFUSED → PASS.
- Manifest 19 programs, all re-run: 12 PASS, the rest unchanged BUILDFAIL/DIFF.
- The first full gate run reported a transient ledger failure (agree=82); a
  direct re-run of the ledger and then the full gate were green
  (agree=103 refuse=20 diverge=4).
