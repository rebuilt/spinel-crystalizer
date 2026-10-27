# 2026-10-27 — boxing a union expression (boxed-ivar follow-up)

Item: `test_ivar_recv_before_boxed_index_user_brackets` (one of the boxed-ivar
landing's 12 REFUSED→BUILDFAIL follow-ups).

## Measurement

The emitted class is

```crystal
class Holder
  @data : Array(Int64)
  @lut : SpValue
  def initialize()
    @data = [10_i64, 20_i64, 30_i64]
    @lut = sp_box([Idx.new(self), 0_i64][0_i64])
  end
```

and Crystal answers `this 'initialize' doesn't explicitly initialize instance
variable '@lut' of Holder, rendering it nilable` at the `def initialize` line,
even though the assignment is a direct top-level statement of that initialize.

A minimal reproduction with the SAME shape — `@lut = sp_box([Idx.new, 0][0])`
where the array element type is `Idx | Int32` and `sp_box` has an `Int32` and an
`Idx` overload — compiles and initialises fine (Crystal resolves the union across
the overloads at run time). So the emitted overload SET (the full runtime has
`sp_box(v : SpValue::Raw)` plus per-class `sp_box(v : Idx)`) is what makes the
resolution differ; the error message is a red herring (it reports the initialize,
not the overload).

## Next probe

Reproduce with the real runtime's overloads: emit the program, replace only the
array literal by a typed `Array(SpValue)` (`[sp_box(Idx.new(self)), sp_box(0)][0]`)
and see whether the initialize error disappears. If it does, the fix is to widen
a mixed literal that holds a user class to `Array(SpValue)` — the parked
mixed-literal element-type rung — rather than to change `sp_box`.

No source change this iteration; tree clean; fast gate green; counts unchanged
(966 / 313 / 6,588 expected).

## Probe results (iteration 129)

On the emitted program (no source change, patched copies in /tmp):

| `@lut = …` in `Holder#initialize` | build |
|---|---|
| `[sp_box(Idx.new(self)), sp_box(0_i64)][0_i64]` (as emitted) | **fails** |
| `[sp_box(Idx.new(self)), sp_box(0_i64)][0_i64]` with a typed `Array(SpValue)` | **fails** |
| `sp_box(0_i64)` | ok |
| `sp_box(Idx.new(self))` | **fails** |

So it is not the union boxing and not the mixed literal: the trigger is
`sp_box(<a user struct that holds a reference to self>)`. The generated overload
`def sp_box(v : Idx) : SpValue; SpValue.new(SpBox.new(v)); end` is emitted AFTER
the class; Crystal reports the failure at the `initialize` rather than at the
call, which is why the message is misleading. The next probe is to call
`sp_box(Idx.new(Holder.new))`-style from top-level code (not from an initialize)
and to inline the body (`SpValue.new(SpBox.new(Idx.new(self)))`) to see whether
the `SpBox(Idx)` instantiation is what fails.

## root cause (iteration 130)

`@lut = sp_box(Idx.new(self))` fails **because `self` escapes**: the same call
from top-level code, and the same call with another instance
(`sp_box(Idx.new(Holder.new))`), both build; two-stepping through a temporary
does not help. Crystal then refuses to prove the ivar initialised and asks for a
nilable declaration — which the emitter can now do
(`cr_ivar_init_self_escape`: a write to the ivar whose value mentions `self`
makes the declaration `T?`).

Measured over the manifest: 2 programs change; the target then BUILDS but
answers `SpValue#[]` (ArgumentError) where Ruby calls the user struct's `Idx#[]`
— i.e. the boxed value needs DISPATCH, not a nilable slot. That is
REFUSED → DIFF, the direction the loop must not take, so the change was
reverted.

Every remaining boxed-ivar follow-up therefore lands on the same requirement:
dispatch a call on a boxed value to the runtime class (the parked
`CR_POLY_DISPATCH` rung). No turn-sized alternative remains.
