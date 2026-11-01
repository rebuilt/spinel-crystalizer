# 2026-10-31 — a getter returning an SpStr ivar joins the mutator dispatch (1 PASS)

## Hypothesis

The remaining scan exposure `test_scan_call_subject_mutated_in_block`:

```ruby
class B
  attr_reader :s
  def initialize; @s = +"ab"; end
end
b = B.new
b.s.scan(/./) { |m| ...; b.s << "z" if acc.size == 1 }
```

fails on `undefined method '<<' for String (compile-time type is
(SpStr | String))`: the getter's emitted return type is the ivar's
`String | SpStr`, but the mutator arm only knew local reads, ivar reads and
container reads. The subject side already translates (the scan arm fires); only
the block's `b.s << "z"` is raw.

## Experiment

- The first predicate attempt used `cr_callee_scope("s", ...)` plus
  `cr_single_ivar_body`, and did not fire. An `attr_reader :s` is emitted from
  the class's `readers[]` list, not from a DefNode scope, so no callee scope
  exists for it.
- The working predicate walks the receiver's emitted class chain and checks
  BOTH the generated reader list (`readers[i] == name`, ivar `@name`) and a
  hand-written single-ivar getter (`cr_method_scope_in_chain` +
  `cr_single_ivar_body`), then asks `cr_ivar_is_spstr` for that owning class.
- `sp_mut_shovel` already has an SpStr arm and a generic String arm, so the
  `String | SpStr` receiver dispatches at run time with no new helper.

## Change

`cr_call_returns_spstr_ivar` (narrow: zero-argument call on a user-object
receiver whose getter answers an SpStr ivar) joins the maybe-SpStr mutator arm,
so `b.s << "z"` emits `sp_mut_shovel(b.s(), "z")`.

## Result

Manifest delta is exactly 2 programs: the target BUILDFAIL→**PASS**
(byte-identical to CRuby: `"string modified"`, `["a*"]`, `"abz"`), and
`test_share_stub_raise_target_handle` (BUILDFAIL at baseline) keeps that status
with a changed emission. No baselined PASS changed status; no new DIFF. Agent
gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,335**, BUILDFAIL 354, REFUSED 7,363. Next:
the two `scan_param_subject_*` programs need an SpStr-array parameter pin
(the callee parameter is pushed an SpStr entry and the call site passes `[]`),
then `scan_subject_exception_to_s` and the other accumulated exposures.
