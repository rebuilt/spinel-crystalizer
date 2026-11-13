# The boxed-ivar `concat` (iteration 963)

Item: the last BUILDFAIL in the 97-program `class Object`/`module Kernel` reopen
subset, `test/object_method_ivar_append_handle` (the exposure iteration 956
opened; residual recorded at 917–918).

## Hypothesis

Inside a `class Object` method the analyzer lowers the receiver's ivar read
(`@x`) to `instance_variable_get(:@x)` on `self` (the `BIV_OBJECT` rewrite in
`analyze_desugar.c`), which the emitter spells `sp_ivar_get_dyn((self), :"@x")`
and types `SpValue` whatever the concrete class's slot holds. So

```ruby
def addx(s) = @x.concat(s, "!")
```

emitted `sp_concat_n(sp_ivar_get_dyn((self), :"@x"), s, "!")`, and
`sp_concat_n`'s generic body (`d.each { |x| r.concat(x) }`) has no
`String#concat` for an `SpValue` (Crystal 1.21 also removed `String#concat`).
The `<<` sibling in the same program already worked through
`sp_ivar_get_shovel(v : SpValue, x)`.

## Experiment

1. Emit at HEAD and confirm the shape:

   ```
   bin/spinel --target crystal test/object_method_ivar_append_handle.rb -S
   ```
   `def addx(s : String)` body:
   `sp_concat_n(sp_ivar_get_dyn((self), :"@x"), s, "!")` — as predicted.

2. Hand-patch the emitted `.cr` with a gated helper twin of the shovel and
   build it:

   ```
   def sp_ivar_get_concat(v : SpValue, *args) : SpValue
     case r = v.raw
     when SpStr
       args.each { |x| r << sp_str_append_any(x.raw) }
       v
     when String
       raise FrozenError.new("can't modify frozen String: #{r.inspect}")
     else
       raise NoMethodError.new("undefined method 'concat' for " + ...)
     end
   end
   ```
   Call site: `sp_ivar_get_concat(sp_ivar_get_dyn((self), :"@x"), sp_box(s), sp_box("!"))`.

   Result: byte-identical to CRuby (`"initZ" / "beeQ" / "beeQ" / "beeQW!" /
   "beeQW!V"`). The in-place identity through the box is right: `b.appx("Q")`
   answers the String, `b.addx("W")` grows the SAME String (`b.x` then reads
   `beeQW!`), and the stale alias `y` keeps the pre-append text.

   Note `sp_str_append_any(SpStr)` answers `x.to_s`, a fresh snapshot, so
   `@x.concat(@x)` cannot loop.

## Conclusion

Land it: a new `cr_call_is_obj_ivar_get` / `cr_expr_is_dyn_ivar_get_read` pair
(keyed on the call's own Scope, so the pre-pass and the emission agree) gates
the arm to exactly the analyzer's `BIV_OBJECT` lowering of an ivar read; the
pre-pass `cr_scan_ivar_get_shovel` sets `uses_ivar_get_concat`; the helper is
emitted after the shovel. Manifest delta: exactly the one target program.

Residual (no corpus program) / measured, not taken: an ivar whose slot holds an
**Array** read through the box is an `SpBox(Array(T))` raw, and Ruby's
`Array#concat` widens in place. That is the same gap the `<<` shovel already
has (its `else` arm raises NoMethodError for a boxed Array); appending through
it needs the boxed-container model (a boxed carrier whose element type is
`SpValue`, or a per-element conversion), so it is recorded in STATE rather than
half-implemented. The claim is corpus-scoped: grep over the 97 reopen programs
shows `concat` only in the target.
