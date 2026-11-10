# 2026-11-10 — a class-body constant that reads a local (class_eval text graft)

Item: M3, iteration 857. Iteration 848's remaining exposure,
`test_class_eval_text_nested`.

## Measured shape

```ruby
class K
  class_eval "class_eval \"def n = 1\""
  class_eval "y = 2; class_eval \"def m = 3\""
  t = 7
  class_eval "t2 = t + 1; class_eval 'T3 = t2 + t'"
  p defined?(t2)
end
p K.new.n, K.new.m, K::T3     # nil / 1 / 3 / 15
```

The graft renames the texts' locals (`__ev_p1K_6_y__cbp1K_0`, `t__cbp1K_0`,
`__ev_p1K_11_t2__cbp1K_0`) and appends the statements to the class body. The
nested text's `T3 = …` is a class-body CONSTANT write, which the emitter emitted
in the class's declaration block ("pure declaration; hoists safely") while the
locals it reads were emitted in the Pass-2 reopening, so the constant ran first:

    class K
    def n() … end
    def m() … end
      T3 = __ev_p1K_11_t2__cbp1K_0 + t__cbp1K_0   # undefined local
    end
    class K
      … t2 = t + 1 …
    end

Two measured facts:

- moving the constant write to its own position (detach it when its value reads
  a local) fixes the ORDER but not the build: Crystal's constant initializer can
  name **no local at all** (`undefined local variable or method … for K.class`),
  even one assigned in the same class body;
- a class VARIABLE *is* allowed there (probes: `@@x : Int64 = 7; T = @@x + 1`
  compiles and answers 8), and a class variable needs its type annotated on the
  first write (`can't infer the type of class variable`).

## Change

- A class-body `ConstantWriteNode` whose value subtree reads a local is no
  longer emitted in the declaration block: it is recorded as a detached body
  statement and runs at the statement's own position (`cbs_vars` detection).
- For a class carrying such a constant, the detached body statements emit their
  LOCALS as class variables (`@@name`, type-annotated on the first write), so
  the same statement chain feeds the constant initializer. The gate is per
  CLASS and needs a constant that reads a local: a body without one keeps plain
  locals — which is what `test_body_local_invented_name_spelling` observes (its
  user locals are *named* `a__cbp1`/`t__cbp1`; a name-prefix test converted them
  and turned that baselined PASS into a BUILDFAIL, measured and rejected before
  landing).

## Result

`test_class_eval_text_nested` BUILDFAIL→**PASS**, byte-identical to CRuby
(`nil`, `1`, `3`, `15`). Manifest delta is exactly that program;
`test_body_local_invented_name_spelling` holds PASS on the targeted subset.

Counts at HEAD: PASS **1,773**, DIFF 32, EXITDIFF 2, BUILDFAIL **196**, REFUSED
**7,156** (9,159 programs).
