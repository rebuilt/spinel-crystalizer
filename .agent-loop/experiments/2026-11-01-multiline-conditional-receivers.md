# 2026-11-01 — multi-line conditional receivers in helper calls (2 PASS)

## Items

Both `expecting token ')', not ','` programs pass a multi-line `if`/`case`
expression where Crystal needs a single expression:

- `test_identity_conditional_poly_arms`: `sp_ident(if c ... end, t)` — the comma
  after `end` is parsed as part of the control expression.
- `test_hash_literal_conditional_receiver_key`: `(c ? {} : {})[k] = v` emitted
  `sp_hash_store_any(if c ... end, k, v)` (same parse failure), and the read
  `(c ? {} : {})[5]` emitted the `if ... end` followed by `[5]` as a separate
  statement, so it answered the hash instead of its missing-key nil. With the
  receiver parenthesized, the read then raised Crystal's `KeyError` for a
  missing key where Ruby answers nil.

## Change

- `sp_ident`'s operands are parenthesized when they are a multi-line
  `if`/`unless`/`case` (only then, so other `equal?` programs keep a
  byte-identical prelude).
- The two `sp_hash_store_any(receiver, ...)` spellings parenthesize the receiver
  under the same condition.
- The generic index read parenthesizes a multi-line `if`/`unless`/`case`
  receiver before `[`, so the bracket attaches to the conditional value.
- A conditional receiver whose analyzer kind is `TY_POLY_POLY_HASH` takes the
  boxed-key read and the miss-to-nil coalescing (`[sp_box(k)]? ||
  SpValue.new(nil)`), matching Ruby's nil for a missing key; the extension is
  limited to a control-expression receiver, so no other poly hash read changes.

## Result

Manifest delta is exactly 2 programs, both BUILDFAIL→**PASS**, byte-identical to
CRuby: `test_hash_literal_conditional_receiver_key` and
`test_identity_conditional_poly_arms`. No other emission moved, so no baselined
PASS could regress; no new DIFF. Agent gate green; ledger agree=107 refuse=19
diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,350**, BUILDFAIL 340, REFUSED 7,362.
