# A qualified class in `is_a?` (iteration 316)

## Finding

The `is_a?` bucket (3 sole programs) is not about the receiver: the allowlist
gate's `isa_const` test accepted only a `ConstantReadNode` argument, so a
QUALIFIED class name (`e.is_a?(App::HelpRequested)`, a `ConstantPathNode`) fell
through the is_a? arm and was refused as `method 'is_a?' is not in the Crystal
subset` — even though the arm resolves the path's leaf to the class and the
emitted Crystal keeps the qualified type (`module App; class HelpRequested`).
A debug print confirmed the arm found the class (`ci` resolved).

## Change

`isa_const` accepts `NK_ConstantPathNode` too, so a qualified class constant
takes the same arm as an unqualified one.

## Result

Manifest delta is exactly four programs, and every one is a PASS:

```
REFUSED -> PASS  test_case_when_qualified_exception
REFUSED -> PASS  test_introspection_constant_path
REFUSED -> PASS  test_isa_self_in_base_method
REFUSED -> PASS  test_issue_3258
```

No PASS lost; the ledger and the full gate are green. Expected at HEAD:
**PASS 1,213**, DIFF 58, BUILDFAIL 347, REFUSED 6,319.
