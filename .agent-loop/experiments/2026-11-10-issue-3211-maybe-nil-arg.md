# `issue_3211` — a maybe-nil CALL argument at a definite parameter

Date: 2026-11-10 (iteration 5 of this driver's loop; iteration 885 of the loop)
Item: the nilable-parameter model, entered from `test_issue_3211`.

## Program

```ruby
def maybe_string(flag) = flag ? "foo" : nil
def crash(value) = value.end_with?("o")
p crash(maybe_string(true))
def sw(v) = v.start_with?("f")
p sw(maybe_string(true))
```

Expected: `true` / `true`.

## Measurement

```sh
bin/spinel --target crystal test/issue_3211.rb -S > i3211.cr
# def crash(value : String)
# p(crash(maybe_string(true)))
# crystal build: expected argument #1 to 'crash' to be String, not (String | Nil)
```

The callee parameter is emitted with a definite type (the analyzer typed it
`String`) and the call site passes a user method whose tail is
`flag ? "foo" : nil`. `cr_call_may_nil` already recognises exactly that answer
shape (iteration 648's rule for a local bound to such a call), and
`cr_scan_nilable_params` only widened a parameter for a LITERAL nil or a
seedless symbol fold.

Hand-patch first:

```crystal
p(crash((maybe_string(true)).not_nil!))
p(sw((maybe_string(true)).not_nil!))
```

builds and prints `true`/`true`, byte-identical to CRuby.

Two designs were considered:

- **(A) widen the parameter to `String?`.** The body is
  `SpLM.sw_subject(value, "end_with?")`, which is generic and raises Ruby's
  `NoMethodError` for nil, so this compiles here — but a body that dereferences
  the parameter (`value.size`) does not, and every program of this family would
  become a build error. Rejected as the general rule.
- **(B) assert at the call site.** Ruby passes nil through and the CALLEE's use
  raises, so the argument is the right place for the failure; `Object#not_nil!`
  exists for every Crystal type, so a call whose inferred type is in fact
  non-nilable is a no-op and no passing program changes shape.

Landed: (B) for a parameter whose body does NOT test the value for nil, and the
existing widening (A) for one that does (a guard narrows the nilable slot, which
is the rule the seedless fold already used). See
`cr_arg_needs_nn` and `cr_scan_nilable_params`.

## Result

Manifest delta 11 programs, all re-run through the corpus harness: **2
BUILDFAIL→PASS** (`test_issue_3211`, `test_nil_typed_arg_object_param`), 8
baselined PASSes held, and the pre-existing DIFF
(`test_paren_def_body_versions`) answers identically before and after (its
emitted change is `one((one(x)).not_nil!)`, and the two builds print the same
six lines). No new DIFF, no inventory row owed.
