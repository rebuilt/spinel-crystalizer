# 2026-11-01 — match? on a poly receiver dispatches at run time (1 PASS)

## Item

`test_boxed_match_user_method`:

```ruby
class Zone
  def match?(re) = re.match?(@n) ? :hit : nil
end
def m(x) = x.match?(/ab/)
p m("xaby"); p m(:ab); p m(Zone.new("ab"))
```

`x` is a poly parameter specialized per call site. The `match?` arm only
handled a String/Regex receiver (`sp_match_p`), so the generic path emitted
`x.match?(/ab/)` and the String call site failed (Crystal has no `String#match?`).
A user object's own `match?` must still answer.

## Change

When `match?` has one String/Regex pattern and the receiver is Poly/Unknown (or an
emitted union), emit the gated `sp_match_any(recv, pat)`:
String/SpStr/Symbol/Regex arms reuse `sp_match_p`; Nil and the common scalar and
container builtins raise Ruby's NoMethodError; the generic arm calls the
receiver's OWN `match?` (Crystal monomorphizes the method body per call site, so
a user object's method resolves).

## Result

Manifest delta is exactly 1 program: `test_boxed_match_user_method`
BUILDFAIL→**PASS**, byte-identical to CRuby (`true`, `true`, `:hit`, `nil`, `2`).
No other emission moved, so no baselined PASS could regress; no new DIFF. Agent
gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,378**, BUILDFAIL 327, REFUSED 7,347.
