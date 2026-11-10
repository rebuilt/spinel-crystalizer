# 2026-11-10 — a user reader on a bare-rescued exception

Item: M3, iteration 865. Frontier: the `undefined method 'code' for Exception`
singleton of the BUILDFAIL survey (`test_rescue_module_bare_reader`).

## Measured shape

```ruby
class CodedError < StandardError
  attr_reader :code
  def initialize(c); @code = c; super("coded"); end
end
begin
  raise CodedError.new(42)
rescue => err
  p err.code
end
def risky(n)
  raise CodedError.new(n * 2)
rescue => e
  e.code
end
p risky(21)
```

A bare `rescue => v` binds Crystal's catch-all `Exception`, so `v.code` has no
Crystal form, while Ruby dispatches to CodedError#code. The emitter already had a
per-class `case` over the program's exception classes for a zero-argument user
method on an exception-typed receiver (iteration 793's arm), but two gates kept it
off:

- the arm required `comp_ntype(recv) == TY_EXCEPTION`, while the analyzer knows
  the exact raised class (a TyKind object encoding, measured printing as 1005) —
  the emitted Crystal binding is still `Exception`, so a `case` narrows it there;
- the arm scanned SCOPES for the method name, and `attr_reader :code` is a
  READER, not a def scope.

## Change

- `cr_recv_is_exception` accepts `TY_EXCEPTION` or an object-typed receiver whose
  class is a user exception class (`cr_exception_superclass` non-NULL).
- `cr_class_defines_method` counts `attr_reader` names (and the class chain) as
  the arm's method test, replacing the two raw scope scans.

## Result

`test_rescue_module_bare_reader` BUILDFAIL→**PASS** (alertable direct/inherited,
the fall-through arm, the module-vs-class chain, `42`, `coded`, `42`).
Manifest delta 9 programs, all re-run through the corpus harness: the target is
the only transition and the other 8 held PASS (`test_exception_subclass_ivar*`,
`test_rescue_var_subclass_method`, `test_rescue_arms_share_a_name`, …). No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,783**, DIFF 32, EXITDIFF 2, BUILDFAIL **186**, REFUSED
**7,156** (9,159 programs).
