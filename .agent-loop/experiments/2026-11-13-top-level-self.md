# The top-level-self model (iteration 962)

## Question

Iteration 956 made `class Object` / `module Kernel` reopenings translate, which
left two programs BUILDFAIL on Crystal's `there's no self in this scope`:
`test/object_reopen_implicit_self` and `test/kernel_reopen_public_receiver`.
The handoff proposed emitting a receiverless top-level call BARE, falling back
to a synthesized `main` object only if a bare call cannot resolve.

## Measurement 1 — a bare top-level call cannot reach a reopened Object method

```crystal
class Object
  def plain_helper; 42; end
end
p plain_helper            # Error: undefined local variable or method
                          # 'plain_helper' for top-level
```

A Crystal top-level `def` is a file-local `main` method, NOT an Object instance
method, so the inverse spelling fails too:

```crystal
def plain_helper; 42; end
class Report; def b; self.plain_helper; end; end
                          # Error: undefined method 'plain_helper' for Report
```

Conclusion: the cheap slice (drop the receiver) is dead. The `main` object is
required.

## Measurement 2 — what the two emitted programs actually need

`object_reopen_implicit_self` emits exactly two top-level `self` uses
(`p(self.plain_helper())` and `p((self.yielder() do … end))`). Hand patch:
wrap the prelude-equivalent class below, substitute `self` -> `SP_MAIN`:

```crystal
class SpMain
  def self.name : String; "Object"; end
  def inspect(io : IO) : Nil; io << "main"; end
  def to_s(io : IO) : Nil; io << "main"; end
end
SP_MAIN = SpMain.new
```

Result: byte-identical to CRuby. `x.class.name` answers "Object" through the
`self.name` override (probed separately), so `sp_ruby_class_name(SP_MAIN)` and
therefore `p me.class` need no prelude change.

`kernel_reopen_public_receiver` needs the same substitution inside the HOISTED
top-level Kernel defs (`def me(); SP_MAIN; end`), which is Ruby-correct: a
top-level `def` is a private Object method whose callers are bare calls, so its
`self` is always main. With that substitution two further lines differ:

- `p Object.new.me.class` -> `SpRbObject` where CRuby answers `Object`
  (`Object.new` already emits `SpRbObject.new()`, iteration 762).
- `p((5.helper rescue $!.class))` -> `:h` where CRuby answers `NoMethodError`:
  `module_function` makes `helper` a PRIVATE instance method of the desugared
  `class Object` clone, and the emitter has no visibility check at all, so the
  explicit-receiver call reaches it. The C backend has
  `emit_object_reopen_vis_refusal` for exactly this shape.

Hand-patching those two as well (a `self.name` on `SpRbObject`, and Ruby's
`private method 'helper' called for an instance of Integer` raise) makes the
program byte-identical to CRuby.

## Decision

Land the `main` object (`SpMain` + `SP_MAIN` + `self.name`/inspect/to_s), emit
it only for a program whose top-level scope mentions `self` (skipping
class/module bodies, where `self` is the type), give `SpRbObject` the `Object`
name, and add the narrow visibility arm for a private Object-reopening method
reached with an explicit receiver.

## Gating traps measured

- `self` inside a CLASS BODY (`class C; p self; end`) is the type, not main;
  `cr_emit_class` does not set `cur_class`, so the SelfNode arm needs an
  explicit `in_type_body` flag.
- `modifier`/receiverless calls are untouched: at the top level a bare call to
  a top-level def keeps its bare spelling and only its BODY (self) changes.
