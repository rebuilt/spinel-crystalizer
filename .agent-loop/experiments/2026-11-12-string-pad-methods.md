# String-pad `ljust`/`rjust`/`center` with a STRING pad (`test_issue_3222`)

Iteration 941 (2026-11-12). Item: land Ruby's String padding methods, whose pad
argument is a STRING (repeated and truncated to the width) while Crystal's
`String#ljust`/`#rjust`/`#center` take a single `Char`.

## Target

`test/issue_3222.rb` was BUILDFAIL at HEAD:

```
Error: expected argument #2 to 'String#ljust' to be Char or Int, not String
```

## Probes (CRuby 4.0.9)

```ruby
"a".center(8,"ab")   # "abaaabab"   left = need/2, right = need-left, pad RESTARTS per side
"a".center(9,"ab")   # "ababaabab"
"a".center(2,"ab")   # "aa"         left = 0
"ab".center(1,"x")   # "ab"         width <= size -> unchanged
"a".ljust(3,"")      # ArgumentError "zero width padding"  (raised even if no padding is needed)
"abc".ljust(2,"")    # ArgumentError "zero width padding"
"a".ljust(3,nil)     # TypeError (nil pad is NOT claimed here)
"é".ljust(3,"-")     # "é--"        width is CHARACTERS
"a".ljust(7,"あb")   # repeats/truncates by CHARACTERS
```

An Integer receiver answers `NoMethodError: undefined method 'ljust' for an
instance of Integer`.

## Hand patch

Helpers written into the emitted `.cr` and the three call sites rewritten by
hand: the whole target printed byte-identical to CRuby. The first hand patch
still failed at the `map` line: `[["hi", 1]].map { |k, v| k.ljust(4) }` binds
`k` as `Int64 | String` (Crystal types the inner literal
`Array(Int64 | String)`), so the helper family also needs a catch-all arm that
answers Ruby's NoMethodError — probed that Crystal's multi-dispatch picks the
`String` arm for a `Int64 | String` union and the catch-all only for the Int
member.

A second patch pass found two more receiver kinds the helper must accept:
`SpStr` (a shared-mutable String answers a fresh plain String, as Ruby does)
and `SpValue` (a boxed hash value: `h = {}; h[:a] = "hi"; h[:a].rjust(5,"ab")`
is boxed, and the helper unboxes with `.raw` and re-dispatches).

## Landed

* Emitter arm at the top of `cr_emit_call_special`: `ljust`/`rjust`/`center`
  with a `TY_INT`/`TY_BIGINT` width and a definite-`TY_STRING` pad on a
  definite-`TY_STRING` receiver, or on a `TY_POLY`/`TY_UNKNOWN` receiver with no
  program-defined method of that name (`cr_any_method_named`), plus the
  one-argument form for the poly receiver only (a definite String already
  agrees natively). Gated off `cr_user_method_ok`.
* `uses_str_pad` prelude family `sp_ljust_s`/`sp_rjust_s`/`sp_center_s`:
  String arm (Ruby's character width, the empty-pad ArgumentError raised BEFORE
  the width comparison, repeat-and-truncate pad), `SpStr` arm (`to_s`), `SpValue`
  arm (`.raw`), and a catch-all raising Ruby's NoMethodError. The poly receiver
  also sets `uses_no_method_error` so `class NoMethodError` is emitted.

## Measurement

* Manifest delta is exactly two programs: `test_issue_3222` (BUILDFAIL→PASS) and
  `test_boxed_transform_poly_answer` (a parked BUILDFAIL whose `x.center(14,"*")`
  now emits the helper; it stays BUILDFAIL at its next seam).
* The 45 corpus programs that mention `.ljust`/`.rjust`/`.center` re-ran
  unchanged except the target (43 REFUSED, 1 other BUILDFAIL).
* A CRuby-diffed probe covers the empty pad, the multibyte pad, the centre
  restart rule, a wider-than-width receiver, and the Integer-receiver
  NoMethodError text — byte-identical.
* Gate green (`JOBS=12`): manifest PASS, inventory PASS (32 rows), ledger
  agree=109 refuse=18 diverge=2.
