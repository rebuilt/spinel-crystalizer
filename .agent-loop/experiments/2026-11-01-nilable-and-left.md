# 2026-11-01 — a nilable left of `&&` answers nil, not its truthy type (1 PASS)

## Item

`test_nil_time_return_narrow_logic`:

```ruby
module M
  def self.maybe(s)
    (s && Time.at(0).utc) || nil
  end
end
a = M.maybe("x")
if a.nil? ... else puts a.year.to_s end
```

Ruby's `s && Time` answers Time when `s` is truthy and `s` itself when it is
falsy; for a `String?` parameter the only falsy value is nil, so the method
answers `Time | Nil`. Crystal types `s && time` as `String? | Time` (the left's
whole type survives), so the caller's `else` arm is `String | Time` and
`.year` failed.

## Change

The `&&` arm now emits `(left ? right : nil)` when the left is a known nilable
local/parameter of a non-Bool kind (not Poly/Unknown). The truthy arm's type
is dropped and only nil represents the falsy path, which is exact for a non-Bool
nilable value. Bool lefts keep the plain `&&` (false is a real answer).

## Result

Manifest delta is 4 programs: `test_nil_time_return_narrow_logic`
BUILDFAIL→**PASS**, byte-identical to CRuby on all six lines; the three
baselined PASSes in the set (`test_issue_2896`,
`test_poly_dispatch_value_type_to_s`, `test_tools_diff_classify`) stay PASS.
No PASS regression; no new DIFF. Agent gate green; ledger agree=107 refuse=19
diverge=2.

The union-`<<` case-split retry is recorded in
`experiments/2026-11-01-union-shovel.md`: it builds but exposes the union
concat and the mutable-value Hash seams, so it was reverted.

## Conclusion

Land it. Expected at HEAD: **PASS 1,373**, BUILDFAIL 332, REFUSED 7,347.
