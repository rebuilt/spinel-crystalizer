# `class X < BasicObject` is refused (DIFF→REFUSED)

Date: 2026-10-29 (iteration 260)
Frontier item: the DIFF scan's two-line entries; `test_basicobject_dup_rescued`
answers `1` where CRuby answers `NoMethodError`.

## Why it diverges

```ruby
class BO < BasicObject
  def initialize; @x = 1; end
  def own; @x; end
end
a = BO.new
r = (a.dup.own rescue $!.class)   # NoMethodError -- BasicObject has no dup
p r
```

The emitter drops a builtin superclass from the header (`class BO`, inheriting
Crystal's `Reference`/`Object`), so `a.dup` exists and returns a copy; `.own`
answers 1. Ruby's blank slate has no `dup`, `object_id`, `is_a?`, `send`, ... at
all.

## Disposition

Crystal has no blank-slate root: every class inherits `Reference`/`Object`. A
BasicObject subclass therefore cannot be reproduced method-for-method; the
honest answer is a named refusal at the class header, which is what the emitter
now does ("a BasicObject subclass (Crystal's root is Object/Reference, whose
dup/object_id/is_a? answer where Ruby's blank slate raises NoMethodError)").

Eleven corpus programs mention `< BasicObject`; ten were already REFUSED and are
unchanged, and the manifest delta is exactly one program.

## Measurement

`test_basicobject_dup_rescued`: **DIFF → REFUSED**, line-anchored. 0 PASS lost.

Expected at HEAD: **PASS 1,122**, DIFF 66, BUILDFAIL 323, REFUSED 6,426. Its
inventory row goes stale and must be removed at the next adoption.
