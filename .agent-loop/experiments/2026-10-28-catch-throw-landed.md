# 2026-10-28 — `catch`/`throw` landed (+5 PASS) via a tag-carrying exception

## Hypothesis

Ruby's `catch(:tag) { ... }` / `throw :tag, v` is a tag-scoped non-local exit.
Crystal has no `throw`, but it has unwinding exceptions, so the pair maps onto
one: a boxed tag + boxed value on a dedicated `SpThrow < Exception`, and a
`sp_catch` helper that catches it, compares tags, answers the thrown value or
the block's value, and re-raises a non-matching tag (Ruby propagates it to the
next enclosing catch).

## Frontier size

`SPINEL_CRYSTAL_WHYS=1` over the corpus: **44 programs** name `catch`/`throw` as
an obstacle; **9 have no other obstacle** (`catch_depth_bounded`,
`catch_in_fiber_body`, `catch_throw_string_value`, `catch_throw_through_loop`,
`else_runs_ensure`, `issue_3098`, `nested_catch`, `range_each_no_block_param`,
`throw_method_block_value`). No baselined-PASS program mentions either name, so
the emission is confined to currently-REFUSED programs.

## Prototype and two corrections

First version (arms only):

```
sp_catch(sp_box(:tag)) do ... end        # catch
raise SpThrow.new(sp_box(:tag), sp_box(v))   # throw
```

measured **4 PASS / 2 DIFF / 2 BUILDFAIL / 1 REFUSED** on the 9. The two DIFFs
were both avoidable and both instructive:

1. `test_throw_method_block_value` defines its own `def throw(tag, value)`; the
   arm hijacked it. Fixed with the standard shadowing guard
   `!cr_user_method_ok(g, name, TY_UNKNOWN, 1)` on both arms.
2. `test_issue_3098` is `(throw :x rescue $!)`: an *uncaught* throw is Ruby's
   `UncaughtThrowError`, and this program compares two of them
   (`a001 == b001` is **true** in CRuby because `UncaughtThrowError#==` is
   structural there, while a Crystal exception compares by identity). Rather
   than model that surface, a `throw` that is not lexically inside a `catch`
   is **refused by name** (`g->catch_depth == 0`), which keeps the program
   REFUSED instead of turning it into a DIFF.

## Landed measurement

All 44 programs: **5 PASS / 2 BUILDFAIL / 37 REFUSED, 0 DIFF**.

Newly PASS (all were REFUSED): `catch_depth_bounded`,
`catch_throw_through_loop`, `nested_catch`, `range_each_no_block_param`,
`throw_method_block_value`.

The two BUILDFAILs are named next seams, not silent failures:

- `test_catch_throw_string_value` — `n = catch(:num) { throw :num, [1,2,3] };
  p n.sum`: the catch answers a boxed `SpValue` (its analyzer type is not a
  concrete array), so `sum` needs the `SpValue` method surface;
- `test_else_runs_ensure` — Crystal rejects `return` inside `ensure`
  ("can't return from ensure"); Ruby allows it. Unrelated to catch/throw, and
  previously hidden behind the refusal.

## Shape of the emission

```crystal
class SpThrow < Exception
  getter tag : SpValue
  getter val : SpValue
  def initialize(@tag : SpValue, @val : SpValue)
    super("uncaught throw")
  end
end
def sp_catch(tag : SpValue, &block : -> T) : SpValue forall T
  begin
    sp_box(yield)
  rescue t : SpThrow
    raise t unless t.tag == tag
    t.val
  end
end
```

emitted only when a `catch`/`throw` was actually translated (`g->uses_catch`),
so the manifest moves only for the programs that newly emit. A scalar
destination unboxes the helper's `SpValue` at the call (`sp_unbox_s`/`_i`/…),
the same rule every other boxed helper follows.

Manifest diff: exactly **7 programs** (`catch_depth_bounded`,
`catch_throw_string_value`, `catch_throw_through_loop`, `else_runs_ensure`,
`nested_catch`, `range_each_no_block_param`, `throw_method_block_value`), which
is the 5 PASS plus the 2 REFUSED→BUILDFAIL conversions. Emitted count 1,378 →
1,385; REFUSED 6,561 → 6,554.

Expected adopted-relative counts: **PASS 999**, DIFF 71, BUILDFAIL 307,
REFUSED 6,554 (969 + 16 + 2 + 1 + 6 + 5).
