# 2026-11-03 — a builtin class constant STORED IN a literal is a class value (1 DIFF→PASS)

## Item

`test_class_in_collection` differed on six lines:

```ruby
str_keyed = { "a" => String, "b" => Integer }
puts str_keyed["b"]     # CRuby Integer, emitted Int
classes = [String, Integer, Hash]
puts classes[1]         # Integer vs Int
puts sym_keyed[:bar]    # Array vs Array(T)
```

A class constant in a container was spelled with Crystal's TYPE (`Int`,
`Array(T)`), so the container held metaclasses whose rendering is Crystal's
name. The parked `class-display-name` rung named exactly this unblock.

## Measured first (what the container holds)

`{ "a" => String }` already emitted the Crystal class `String` and rendered
"String" — only the differently-spelled builtin names diverged (`Int`,
`Array(T)`, `Hash(SpValue, SpValue)`). So the fix is the STORED VALUE, not the
render site: a class constant in a literal must be Ruby's class VALUE.

## Landed

- `cr_is_builtin_class_name` — the Ruby core CLASS names (not modules), with a
  user class of the same name winning, complementing `cr_core_class_name` (which
  only carries the differently-spelled names);
- in the constant-read emission, when such a name (or a `cr_core_class_name`
  hit) is an ARRAY element or a hash VALUE (the parent map decides; a hash KEY
  is excluded because a shim there would need Ruby's `Class#hash`/`#eql?`), the
  value is emitted as `SpClassName.new("<Ruby name>")`.

`SpClassName` is the emitter's existing class-value shim (`getter name`, `to_s`,
`inspect`, `==`), so storage, rendering and equality all keep Ruby's name.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness it goes
**DIFF→PASS** (byte-identical to CRuby), and three co-checked class-value
programs keep their verdicts (two PASS and iteration 548's
`class_named_like_builtin_module_path` PASS).

## Residual (measured, not fixed)

`test_root_constant_shadowed_by_module` keeps its DIFF: `p B.h` is
`::Hash.new.class`, i.e. `.class` on a CONTAINER VALUE, which the emitter answers
with a raw Crystal `.class` (rendered `Hash(SpValue, SpValue)`). Routing a
container value's `.class` through the name shim is the next seam — separate
from the stored-value one fixed here.
