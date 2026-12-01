# 2026-12-01 — `raise ..., cause: <c>` (the keyword-hash bucket's cause family)

## Census

Fresh sole-obstacle scan at the n179 HEAD (per-program `SPINEL_CRYSTAL_WHYS=1`,
9,159 programs): **57** programs whose ONLY reason is
`a keyword-argument hash in a positional position`. Grouped by the call the
keyword sits under:

| group | programs |
|---|---|
| `round/floor(half:)` (Float/Integer/Rational) | 7 |
| `raise ..., cause:` | 6 |
| `gets/readlines(..., chomp:)` | 6 |
| `warn(category:/uplevel:)` | 5 |
| `Struct`/`Data` keyword constructors | ~10 |
| `Process.spawn(in:, out:)`, `String.new(capacity:)`, … | the rest |

The `cause:` family is the smallest coherent group whose runtime model already
exists on both sides (`SpCause`/`sp_raise`/`sp_exc_cause` landed at iteration
868), so it is this turn's item.

## Hypothesis

`raise "x", cause: c` refuses because the trailing `NK_KeywordHashNode` sits in
`arguments.arguments` (Prism puts it there), so every raise arm's `argc` is one
too high and the generic tail emits the hash as a positional value. Translating
the keyword needs: (a) a cause helper that applies Ruby's three run-time rules,
(b) an emitter arm that builds the exception VALUE and passes it plus the cause.

## Experiment — the helper's semantics (probed, byte-identical)

`/tmp/exp37/helper.cr` implements the candidate helper and the six behaviours
CRuby documents:

```crystal
class Exception
  property sp_cause : Exception? = nil
end
def sp_raise_cause(e, c) : NoReturn
  unless c.nil?
    unless c.is_a?(Exception)
      sp_raise(TypeError.new("exception object expected"))
    end
    if c.same?(e)
      # the object named as its own cause leaves its cause as it is
    else
      x : Exception? = c
      while x
        sp_raise(ArgumentError.new("circular causes")) if x.same?(e)
        x = x.sp_cause
      end
      e.sp_cause = c
    end
  else
    e.sp_cause = nil
  end
  raise e
end
```

CRuby 4.0.9 output vs the helper's (sp_cause read through `sp_exc_cause`):

```
["a", nil]                      ["c", "first"]
[ArgumentError, "circular causes", nil, nil]
[TypeError, "exception object expected", nil]
["y", nil]
```

Both columns identical. CRuby probes that pin the rest of the surface:

```
raise 5, cause: nil        => TypeError "exception class/object expected"
raise nil                  => TypeError "exception class/object expected"
raise "x", cause: 5        => TypeError "exception object expected"
raise cause: nil           => ArgumentError "only cause is given with no arguments"
```

The last shape (no positional argument) has no corpus program and keeps its
refusal.

## Emission plan

1. `cr_raise_cause_kw`: the trailing hash must be EXACTLY one `cause:` entry
   (`elements` = 1 x `AssocNode`, key a `SymbolNode` named `cause`); a
   double-splat or any other key keeps the named refusal.
2. `cr_emit_raise_payload`: the exception VALUE without the raise verb —
   `Cls.new` / `Cls.new("Cls")` / `Cls.new(msg)` / `SpNamedError.new(...)` for a
   constant class, `RuntimeError.new(msg)` for a String literal, and the value
   itself otherwise. A computed class value and a computed String message keep
   the refusal.
3. `sp_raise_cause(<payload>, <cause>)`, gated with `g->uses_exc_cause = 1` and
   `g->uses_class_render_type_error = 1` so the `sp_cause` slot and the
   `TypeError` class are declared.

The new arm sits at the top of `cr_emit_kernel_call` and fires only on a
trailing keyword hash — a shape the emitter refuses today — so no baselined
program's emission can change.
