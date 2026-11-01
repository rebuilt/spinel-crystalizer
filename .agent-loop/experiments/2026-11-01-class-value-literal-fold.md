# 2026-11-01 — a class-value literal read folds to the class constant (2 PASS)

## Hypothesis

`test_exception_accessor_dispatch_class`:

```ruby
class Cfg
  def self.key = :k
end
k = [Cfg, 0][0]
p k.key
```

The emitter builds the literal as `Array(Cfg.class | Int64)`; the constant
index read answers that union, so `k.key` is emitted raw and fails on the Int64
arm (`undefined method 'key' for Int64`). The fresh-literal constant-index rung
(iterations 364/371) deliberately casts only SCALAR element kinds
(`cr_is_scalar_elem`), so a class value is left as the union.

## Change

In the index-read emission, a fresh `ArrayNode` of side-effect-free elements
(constants and literals only) read at a constant index that selects a
`ConstantReadNode` folds to that constant expression directly. `[Cfg, 0][0]`
becomes `Cfg`, whose metaclass type answers the class method; inherited class
methods (`Child2.result` from `Parent2`) work the same way. The fold is limited
to constants so no call or side effect is skipped, and to a direct literal
receiver so no method evaluation is elided.

## Result

Manifest delta is 2 programs, both BUILDFAIL→**PASS**:
`test_exception_accessor_dispatch_class` (byte-identical to CRuby: `[:k, :r]`,
`:inherited`) and `test_exception_subclass_allocate_override`. No baselined PASS
changed status; no new DIFF. Agent gate green; ledger agree=107 refuse=19
diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,348**, BUILDFAIL 342, REFUSED 7,362.
