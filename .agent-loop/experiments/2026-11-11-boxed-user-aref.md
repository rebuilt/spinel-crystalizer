# A boxed user class's `[]` reached through a poly slot

Item: `test/ivar_recv_before_boxed_index_user_brackets` (DIFF since iteration
913).

## Shape

```ruby
class Idx
  def initialize(owner) = @owner = owner
  def [](k)               # reassigns the owner's ivar
    @owner.swap!
    1
  end
end
class Holder
  def initialize
    @data = [10, 20, 30]
    @lut  = [Idx.new(self), 0][0]   # mixed literal -> boxed SpValue
  end
  def read = @data[@lut[:x]]
end
```

The emitter declares `@lut : SpValue` (the mixed-literal lift boxes the `Idx`
element) and emits `@data[@lut[:x]]`. At run time `SpValue#[]` reaches its
`when SpBox then sp_box(v[i])` arm, whose `SpBox#[]` only knows `Array`/`Hash`
values and raises `undefined method '[]' (ArgumentError)`.

## Measured facts

1. `@data[@lut[:x]]` COMPILES although `SpValue#[]` is declared `: SpValue`.
   Crystal infers the call as `NoReturn` (the box branch never type-checks for
   the virtual `SpBox+` set here), which is why the index was accepted by
   `Array(Int64)#[]`. Once the box branch really answers `SpValue`, the index
   becomes `Array#[](SpValue)` and is a BUILD error, so an index conversion is
   part of the rung.
2. A plain redefinition of `SpBox#[]` (adding a forwarding `else`) instantiates
   `sp_box_send(SpBox(Holder))` for the first time; its `data` arm calls
   `sp_box(Array(Int64))`, which pulls `SpBox(Array(Int64))` into the `SpBox+`
   virtual set and re-typechecks the Array branch with the Symbol key:
   `Array(Int64)#[]?(Symbol)` is a build error. A **typed overload**
   `def [](i : Symbol)` never mentions `@val`, so it avoids that cascade
   entirely and leaves the untyped method (container indexing) untouched.
3. That overload instantiates the per-class `[]` arm, which spelled
   `sp_unbox_sym(args[0])`; `sp_unbox_sym`'s fallback is
   `raw.to_s.to_sym`, and **Crystal 1.21 has no `String#to_sym`**, so the
   helper is a latent uncompilable (never instantiated before). The arm is
   spelled `args[0].raw.as(Symbol)` instead — a Symbol box stores a Symbol.
4. The emitter's index conversion: when the OUTER receiver is an Array and the
   index is an index READ whose receiver is boxed, emit `(<index>).to_i`
   (`SpValue#to_i` is Ruby's Integer answer for the index kinds an Array
   accepts).
5. Receiver order: `@data[@lut[:x]]` reads `@data` (the old array) before
   evaluating the index, which is exactly why the test exists; the hand patch
   printed CRuby's `20` and the new array `[0, 0, 0]`.

## Hand patch (byte-identical to CRuby)

The three pieces over the emitted `orig.cr`:

```
def read()          # emitted
  @data[(@lut[:x]).to_i]
end

class SpBox(T)      # gated reopen, appended
  def [](i : Symbol)
    sp_box_send(self, "[]", [sp_box(i)])
  end
  def []=(i : Symbol, v)
    sp_box_send(self, "[]=", [sp_box(i), sp_box(v)])
    v
  end
end

when "[]" then ... v.val.[](args[0].raw.as(Symbol)) ...   # arm spelling
```

Output `20` / `[0, 0, 0]`, identical to `ruby`. Emitted by the landed change:
the three pieces above.

## Landed

- `CrGen.uses_boxed_aref` (`cr_any_method_named(&g, "[]")`): a program that
  defines a user `[]` gets the gated `SpBox` reopen (a typed Symbol overload
  for `[]`/`[]=`).
- `cr_emit_sp_box_send_overload` spells a Symbol parameter
  `args[0].raw.as(Symbol)`.
- The index-read argument emitter converts a boxed index read used on an Array
  to `.to_i`.

Manifest delta: 26 programs (the programs that define `[]` plus the programs
whose per-class arm carries a one-Symbol parameter). All 26 re-ran through the
corpus harness: 19 PASS, 7 BUILDFAIL, and the ONLY status change is the target
DIFF→PASS. No PASS regression.
