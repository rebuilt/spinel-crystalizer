# A zero-argument `String.new` as a mutable String — measured, reverted

Date: 2026-11-01 (iteration 446).

## Question

`test/i1027` (baselined DIFF) interpolates the answer of a method that builds a
String:

```ruby
module M
  def self.make
    s = String.new
    s << "hello"
    s
  end
end
puts "[#{M.make}]"
```

CRuby prints `[hello]`. The emitted program printed `[]`.

## Measurement

```
module M
def self.make()
  s = String.new()            # Crystal's IMMUTABLE String
  sp_mut_shovel(s, "hello")   # the generic arm: `x.is_a?(SpStr) ? ... : nil`
  s
end
end
```

`String.new` with no arguments has no arm, so it fell through to Crystal's
`String.new()`; the later `sp_mut_shovel` sees a plain String, takes the
`(x, y) : SpStr?` arm and answers nil, so the local never grows. The analyzer
already knows better: `--emit-types` reports the call as `string` but the
LOCAL WRITE as `strbuf` (the mutable-string storage refinement).

## Prototype (reverted)

`String.new` with zero arguments on the builtin `String` constant emitted
`SpStr.new("")`. Manifest delta 8 programs. Targeted run of all eight:

```
test_i1027                     DIFF -> PASS   (the target)
test_map_block_string_new_join DIFF -> PASS   (the same builder shape)
test_byref_param_name_group    DIFF -> BUILDFAIL
test_mutable_str_into_str_array DIFF -> BUILDFAIL
(test_bundle_misc_c_31, test_poly_arg_fresh_string_handle keep PASS;
 test_string_append_boxed_integer, test_string_global_handle_param keep BUILDFAIL)
```

The two degradations are real and were measured:

- `test_byref_param_name_group` passes the buffer through a method that only
  FORWARDS it: `Page.body_into(io)` hands `io` to `Parts.frag_into(io)`, whose
  parameter is already spelled `String | SpStr`. `body_into`'s own parameter is
  spelled `String` (the annotation rule only sees a direct mutation), so the
  call site now rejects the SpStr. The fix is a transitive pass over the call
  edges for the `String | SpStr` parameter annotation.
- `test_mutable_str_into_str_array` pushes a builder into an `Array(String)`
  local and now reaches
  `sp_store_any(a : Array(String), x : SpStr)` — no overload. The fix is the
  `Array(SpStr)` spelling for a local whose stores are mutable Strings (the
  element-type pin the ivar/parameter paths already have).

A narrower trigger was checked and rejected as insufficient: gating on the
analyzer's `strbuf` local type does not separate these programs (all three
write nodes are `strbuf`), and the emitter's only in-tree builder-local fact
(`an_builder_local_fresh` in `src/analyze.c`) is static to the share walk and
would need a new shared-code entry point — while `test_mutable_str_into_str_array`
is a builder local too, so it would still degrade.

## Conclusion

Reverted: landing it would convert two baselined DIFFs into Crystal BUILD
errors (a rejected translation that names nothing), which the honesty rule does
not allow. No source change, no PASS change; tree back at HEAD and the manifest
check green. The two follow-on seams are the frontier:
a TRANSITIVE `String | SpStr` parameter annotation, and the `Array(SpStr)`
local pin for mutable-string stores. Either one unlocks this rung (+2 PASS).
