# 2026-11-13 — CRuby's `<=>` / Comparable defaults (for the next item)

Taken while sizing `test/boxed_comparable_builtin_default` (the `## NEXT` item),
not used by this turn's change. `/tmp/nix-shell.arlqqm/opencode/cmp_probe.rb`,
run on the local oracle.

```
Comparable.instance_methods(false)   # [:clamp, :between?, :<=, :>=, :==, :<, :>]
Object.instance_method(:<=>).owner   # Kernel    (Object#<=> is ==-based)
Numeric.instance_method(:<=>).owner  # Numeric   (identity for a non-Numeric)
```

| class | `a <=> b` | `a <= b` |
|---|---|---|
| `CD` = Comparable + `def ==(o) = true` | `0` | `true` |
| `CE` = `def ==(o) = true`, no Comparable | `0` | NoMethodError `undefined method '<=' for an instance of CE` |
| `S = Struct.new(:a) { include Comparable }`, two `S.new(1)` | `nil` | ArgumentError |

Reading: `Comparable` supplies the ordered operators (and its own `==`) but no
`<=>`; the `<=>` a bare class gets is `Kernel#<=>`, which asks `==` and answers
`0`/`nil`. A Comparable class that does NOT define its own `==` re-enters —
`Comparable#==` is `(self <=> obj) == 0`, and `Kernel#<=>` asks `==` again, whose
re-entry answers nil — so the whole family declines to nil and every ordered
operator then raises `ArgumentError: comparison of <Class> with <Class> failed`.
`Numeric#<=>` answers 0 by identity and nil for a non-Numeric, which is why the
program's `NumericDefault` pair prints nil.

The emitted failure at the iteration-35 HEAD: the program builds and prints its
first line, then

```
Unhandled exception: undefined method '<=' for an instance of NumericDefault (NoMethodError)
  from bc.cr:2166:5 in 'sp_rel_any'
```

so `sp_rel_any` (helper `src/codegen_crystal.c:41393`, arm 19412) needs an arm
for a program class whose ordered operator comes from `Comparable`.
