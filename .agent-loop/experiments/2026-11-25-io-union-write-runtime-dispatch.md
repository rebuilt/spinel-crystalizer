# 2026-11-25 — IO#write on a union receiver, and what Crystal really does with an untyped overload arm (iteration 85)

## The target (re-measured at HEAD before anything was written)

`test/poly_write_nilable_int_io_converted.rb`, six statements:

```ruby
class Counter
  def write(n) = n == 0 ? nil : 1
end

def put(io, n) = io.write(n)

[Counter.new, $stdout].each { |io| p put(io, 12) }
p put(Counter.new, 0)
```

Still a genuine BUILDFAIL at HEAD (`bin/spinel --target crystal … -S` then
`crystal build --release`):

```
Error: expected argument #1 to 'IO::FileDescriptor#write' to be Slice(UInt8)
       or SpStr, not Int64
Overloads are: - IO::Buffered#write(slice : Bytes) - IO#write(s : SpStr)
```

`[Counter.new, $stdout]` gives `put`'s unannotated parameter the union
`Counter | IO::FileDescriptor`, and the `write` arm's gate (`srt == TY_IO ||
cr_recv_is_io_const || cr_recv_is_io_elem || cr_recv_is_io_pipe_element`) does
not fire for a poly receiver, so the call emits bare.

Ruby's answer: `IO#write` takes ANY object, writes its `to_s` and answers the
BYTE COUNT (`put($stdout, 12)` is 2), while `Counter#write` answers its own
value — and it is driven with the ORIGINAL argument, not its `to_s`
(`put(Counter.new, 0)` is nil, which `"0" == 0` would break). CRuby: `1\n122\nnil\n`.

## Hypothesis from the handoff, and its refutation

The handoff's Item B rests on phase n112's probe: *Crystal dispatches overloads
per union member, so an untyped catch-all only ever receives a member no specific
arm accepts.* The obvious rung is therefore

```crystal
def sp_io_write_any(io : IO, arg) : Int64
  sp_io_write(io, arg.to_s)
end
def sp_io_write_any(recv, arg)
  recv.write(arg)
end
```

That does **not** build (`/tmp/opencode/exp/n113/p1.cr`, `p5.cr`, `p7.cr`):

```
Error: expected argument #1 to 'IO::FileDescriptor#write' to be Slice(UInt8),
       not Int64
```

Three probes isolate the rule (`p4`, `p9`, `p10`, Crystal 1.19.1):

| probe | arms | generic arm's body | result |
|---|---|---|---|
| `p4`  | `(x : IO, y)` + `(x, y)` | `x.class` (typeable for every member) | **splits**: `"io IO::FileDescriptor"` / `"any Counter"` |
| `p10` | same, generic unannotated | `"any #{x.class}"` | **splits** |
| `p9`  | `(x : Int64, y)` + `(x, y)` | `x.abs` (String has no `abs`) | **error**: `undefined method 'abs' for String (compile-time type is (Int64 \| String))` |

So the per-member SPLIT is real (p4/p10 choose the most specific arm per member
at run time), but the untyped arm's **body is still type-checked against the
whole union**: n112's arm worked because `raise` is typeable for every member.
An untyped catch-all is therefore safe only when its body is member-agnostic —
it cannot be the arm that calls a method the union does not uniformly answer.
(Recorded in STATE's `## NEXT`: this narrows the standing Item B advice.)

## What works: a run-time `is_a?(IO)` with both operands bound once

`p8.cr` — the durable form phase 646 already named — builds and is
byte-identical to CRuby:

```crystal
def put(io, n : Int64)
  __spw0 = io
  __spw1 = n
  __spw0.is_a?(IO) ? sp_io_write(__spw0, __spw1.to_s) : __spw0.write(__spw1)
end
```

```sh
crystal build --release -o p8.bin p8.cr
diff -u <(ruby test/poly_write_nilable_int_io_converted.rb) ./p8.bin   # empty
```

`sp_io_write(io : IO, s : String) : Int64` is already in `CR_RUNTIME` (emitted
unconditionally at the head of every program), so the rung needs **no prelude
change** — the manifest delta is only the gated call sites. Crystal narrows an
`is_a?` only for a *named* value, so the receiver is bound in a temp unless the
read is a local or an instance variable; the argument is bound unless it is a
pure read (Ruby evaluates it once either way).

## Gate

`srt` is TY_POLY/TY_UNKNOWN, `write` with one argument and no block, no program
method of the name on the receiver, and the receiver traced to a source that may
be an IO stream: a stream constant, a TY_IO expression, an element (or
index read) of an array literal with such an element, a local's single write, the
first parameter of a block over such a literal, or a user method's parameter
over its bare call sites (`put(io, 12)` → the block parameter → `[Counter.new,
$stdout]`). The else arm re-emits exactly what the emitter emits today, so an
over-approximation cannot change a program that has no IO in the union; a union
whose IO member is nilable stays a BUILDFAIL, as it is now.

## Landed result

The runtime test compiled and the target passed: manifest delta is exactly 2
programs (`test_poly_write_nilable_int_io_converted`, which went
BUILDFAIL→PASS byte-identical at `1` / `122` / `nil`, and the baselined PASS
`test_share_strings_class_value_builtin_io`, which held). Gate green: refusal
gate, manifest 2,423 emitted / 9,159, inventory 33 rows, difference ledger
agree=132 refuse=17 diverge=0; `crystal_status.sh --check` ok.
