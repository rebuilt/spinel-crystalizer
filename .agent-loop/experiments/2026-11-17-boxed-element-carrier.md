# The container-element carrier: a boxed SpValue beside a mutable-String handle

Iteration 18 of the 2026-11-17 run. Item C of the handoff, first slice:
`test/route_object_ivar`.

## The program

```ruby
class Object
  def label = @label
end
class Labelled
  def initialize(s) = (@label = s)
end
class OtherLabel
  def label = +"other"
end
s = +"text"
objects = [Labelled.new(s), OtherLabel.new, 5]
labels = [objects[0].label, objects[1].label]
labels[0] << "!"
p labels, s, objects[2].label
```

CRuby: `["text!", "other"] / "text!" / nil`. Before the change the emitter
refused at line 15 with `method '<<' is not available on this receiver
(Crystal's String is immutable …)`.

## Why the arm could not see it

* The analyzer types BOTH literal elements `TY_STRING` (measured with a
  temporary `CRDBG` print: `el0 ty=7 spv=0 retspv=0 spstr=0 boxivar=0`,
  the same for `el1`).
* The emitted Crystal differs: `class Object`'s `@label` read is rewritten by
  the analyzer's `biv_rewrite` (BIV_OBJECT) into
  `instance_variable_get(:@label)` on `self`, which the emitter answers with
  `sp_ivar_get_dyn(...)` — a BOXED `SpValue`. So the literal is
  `Array(SpValue | SpStr)` while the analyzer believes `Array(String)`.
* `cr_shovel_recv_may_spstr` did not claim it (`srt` is `TY_STRING`, not a
  union), and `cr_missing_method`'s `TY_STRING`/`<<` row refused it.

## Hand patch first (the handoff's requirement)

Patched the emitted `.cr` by hand: one helper and
`sp_shovel_carrier(labels[0_i64], "!")`:

```crystal
def sp_shovel_carrier(x, y) : SpStr?
  if x.is_a?(SpStr) then x << y
  elsif x.is_a?(SpValue)
    r = x.raw
    r.is_a?(SpStr) ? (r << y) : nil
  else nil
  end
end
```

`crystal build --release` succeeded and the output was byte-identical to
CRuby, so the carrier decision was settled before any emitter work. (A union
receiver does NOT distribute over overloads — a specific `(SpStr, x)` overload
plus a generic is what Crystal resolves, so the helper is one generic function.)

## The shipped form

* `cr_call_answers_boxed_obj_ivar` — a zero-argument call to the program's own
  `class Object` method whose body is a bare ivar read (so the analyzer's
  `instance_variable_get` lowering, and therefore `sp_ivar_get_dyn`). The
  receiver's static type is POLY here, so the element's class is resolved first
  (`cr_mixed_elem_class`: the constant-index read of a local whose single write
  is an array literal — the read the index emitter already casts) and the
  chain walked; an implicit superclass is not linked in the class table, so a
  chain that finds nothing falls through to the core Object.
* `cr_shovel_recv_boxed_elem` — `<<`'s receiver is `[]` on a local whose single
  write is an array literal mixing one such boxed element with String-ish
  elements (every other element must be `TY_STRING`/`TY_STRBUF`/`TY_NIL`, so a
  scalar element cannot turn `<<` into a SHIFT).
* `cr_missing_method` returns NULL for that shape (the `TY_STRING`/`<<` row
  would otherwise refuse before the arm runs).
* `sp_boxed_elem_shovel` (gated on `uses_boxed_elem_shovel`, pre-scanned in
  `cr_scan_ivar_get_shovel` so the prelude flags are known before the helper
  section is written): the box's mutable-String arm appends through the shared
  handle and answers the box; a raw `SpStr` appends and answers itself; a plain
  String is this model's frozen String (`SpFrz.raise_frz`, the same rule
  `sp_ivar_get_shovel` already uses); a nil element raises Ruby's
  `NoMethodError`.

Name collision found: `uses_elem_shovel`/`sp_elem_shovel` already exist for the
`Array(SpStr)` element (`v : SpStr?`), so the new pair is
`uses_boxed_elem_shovel`/`sp_boxed_elem_shovel`.

## Result

`test/route_object_ivar` REFUSED -> **PASS**, byte-identical to CRuby. Manifest
delta is EXACTLY that one program (2,196 -> 2,197 emitted). The one-program
corpus run reports 1 PASS. Full gate green (agree=118 refuse=17 diverge=0).
Counts at HEAD: expected **PASS 2,056 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 /
REFUSED 6,962**.

## Not landed (measured, for the next slices of Item C)

`test/dispatched_yield_element`, `test/route_dispatch_instance_exec` and
`test/array_concat_capture_identity` were NOT changed by this arm: their
manifest rows are unchanged and each still refuses. Their first obstacle is a
different producer of the same carrier (a callee tail, an `instance_exec`
answer, a global array slot), so they are the next slices rather than extra
arms here.
