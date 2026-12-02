# n196 — the constant-alias path read (`Shop::Money.new`)

## Hypothesis

`test_const_alias_class_is_a` emits `Shop::Money` for a written path whose leaf
is a constant ALIAS (`Money = Support::Money` inside `module Shop`). The
analyzer flattens that alias's declaration to `Shop__Money`, so in Crystal the
only nameable constant is `Shop::Shop__Money`; the written path resolves to
nothing and `crystal build` fails with `undefined constant Shop::Money`.

## Command / result

```
bin/spinel --target crystal test/const_alias_class_is_a.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
```

emits (module `Shop`):

```
  Shop__Money = Support::Money
  Cash = Support::Money
end
...
b = Shop::Money.new(250_i64)
p(b.is_a?(Shop::Money))
```

and Crystal answers `In prog.cr:1945:5 ... Error: undefined constant
Shop::Money`. The plain `is_a?` arguments carry the same unnameable path, and
the `instance_of?` fold already spells the real class (`Shop::Support::Money`).

Probe: Crystal accepts an alias constant as an `is_a?` type:

```
module Shop
  module Support
    class Money; def initialize(@cents : Int64); end; end
  end
  Shop__Money = Support::Money
end
b = Shop::Shop__Money.new(250_i64)
p(b.is_a?(Shop::Shop__Money))               # true
p(Shop::Shop__Money == Shop::Support::Money) # true
```

## Conclusion

`cr_emit_const_path` needs one more arm: when the written path `<parent>::<leaf>`
names no class at that path, and the program declares the flattened constant
`<parent>__<leaf>` (what `cr_const_owner_of` reports an owner for), spell
`<owner>::<parent>__<leaf>`. That is a value/type alias of the aliased class, so
`is_a?`/`instance_of?` answers are unchanged. Measured by a manifest-delta run
over every affected program.

## Result (measured)

With the arm in place the target BUILDS and then stops at
`undefined method 'cents' for an instance of SpBox(Shop::Support::Money)`:
`[b, a].max` goes through the boxed `sp_arr_max`/`sp_send_any` seam, and
`cr_emit_sp_box_send_overload` never emitted an arm for a NESTED class (its
`enclosing_class != -1` early return). Hand-patching `sp_box_send` for the
nested type is byte-identical to CRuby; the emitter now also emits it from the
nested-class loop that already emits the `sp_box` overloads.

`test_const_alias_class_case_when` then shows `when Shop::Money, Shop::Cash`
emitting the same label twice; hand-deduping it is byte-identical to CRuby, so
the when-list now drops a repeated CONSTANT label (Ruby permits the repeat and
a constant label has no side effect).

Final measured delta: 57 programs, `test_const_alias_class_is_a`
BUILDFAIL→PASS and `test_const_alias_class_case_when` BUILDFAIL→PASS, 0 PASS
regressions, 0 new DIFF. The three remaining changed BUILDFAILs are at
unrelated next seams (`R::Cam.new` Struct nil-fill, `sp_shift_any` on an
SpValue, `G::T::MonitorTrace::Monitor#synchronize`).
