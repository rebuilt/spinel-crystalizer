# 2026-10-27 — Range#min(n) / Range#max(n)

Item: `test_range_min_max_count_bounds` (BUILDFAIL, `undefined method '<=>' for
Nil`).

## Measurement (CRuby 4.0.6)

```
(1..).min(3)        # [1, 2, 3]
(..5).max(2)        # [5, 4]   -- max(n) descends from the end
("a".."e").min(2)   # ["a", "b"]
("a".."e").max(2)   # ["e", "d"]
(1.0..5.0).min(2)   # TypeError (a Float bound cannot be iterated)
(1..5.0).min(2)     # [1, 2]   -- an Int begin with a Float end steps by one
```

Crystal has no `Range#min(n)`/`max(n)`, and its Enumerable fold compares the nil
bound of a one-sided range.

## Change

`sp_range_min_n` / `sp_range_max_n` with overloads: a Float-begin range raises
TypeError, a beginless min / endless max raises RangeError, a beginless Int max
counts down from the end, an Int-begin/Float-end min steps by one, and the
general case uses `first(n)` / `to_a.last(n).reverse` (`Range#last(n)` does not
exist). Emitted for `Range#min(n)`/`max(n)` (guarded by `uses_range_minmax`);
`uses_range_error` supplies the RangeError class.

## Result

- `test_range_min_max_count_bounds`: BUILDFAIL → PASS.
- Manifest changed for 2 programs; both re-run PASS (`test_range_negative_count_arg`
  stays PASS). Gate green.
