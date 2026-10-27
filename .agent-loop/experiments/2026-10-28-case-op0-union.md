# 2026-10-28 — zero-argument case mapping on a union receiver

- Date: 2026-10-28 (driver iteration 37 / loop 78)
- Item: `test_poly_recv_class_value_split_limit` — `h[:a].split(",", 2).map(&:upcase)`
  where the split result's element is a Crystal union (the poly hash's String arm
  splits to String, the module arm returns `[n, s]`, so the element type widens).
- Ruby: the String arm upcases; a non-String arm raises NoMethodError (a Symbol
  arm would need a new Symbol, which Crystal cannot mint at run time).

## Change

- A ZERO-argument `upcase`/`downcase`/`capitalize`/`swapcase` on a poly/union
  receiver (same `cr_value_emitted_union`/determination as the option form) goes
  through `sp_case_op0(x, name)`:
  - String arm: `x.upcase`/`downcase`/`capitalize`; Crystal has no
    `String#swapcase`, so it is spelled
    `x.chars.map { |c| c.uppercase? ? c.downcase : c.upcase }.join`;
  - any other type raises Ruby's NoMethodError text.
- The Symbol arm is deliberately absent: Ruby would return a new Symbol, which
  Crystal cannot create at run time, so it raises instead of silently answering
  a String.

## Result

```
test_poly_recv_class_value_split_limit  BUILDFAIL -> PASS
```

Manifest changed for 16 programs; all re-run — the 9 baselined PASSes among them
stay PASS and the other 6 stay BUILDFAIL. Expected corpus: **PASS 916, DIFF 72,
BUILDFAIL 346, REFUSED 6,603**.
