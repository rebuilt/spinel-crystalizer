# A stale divergence pin: `window_short_last_slice` now agrees (iteration 337)

## Finding

The difference ledger printed the same note on every gate run:

```
NOTE [diverge window_short_last_slice]: now AGREES with CRuby -- promote to
expect_agree? (no nil for a slice element that is not there; Crystal raises
IndexError)
```

The case is `p [1, 2, 3, 4, 5].each_slice(2).map { |a, b| a }`. Probed directly:
CRuby answers `[1, 3, 5]` and the emitted program answers `[1, 3, 5]` — the
nil-safe `sp_masgn_at` each_slice row (iteration 268) covers exactly this shape,
so the pin has been stale since then.

## Change

The entry moved from `expect_diverge` to `expect_agree` (with the reason in a
comment). No emitter change.

## Result

The ledger reads **agree=107 refuse=19 diverge=2** (was 106/19/3) and the
recurring NOTE is gone. Counts unchanged: PASS 1,242 expected, DIFF 66,
BUILDFAIL 326, REFUSED 6,303.
