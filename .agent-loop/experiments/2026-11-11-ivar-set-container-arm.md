# M3: the `sp_ivar_set` arm for a container-typed ivar (2026-11-11, iteration 914)

Item: the second seam iteration 913's `test_array_push_stmt_ivar_set_by_name`
landed on. The per-class `sp_ivar_set` generator spelled an arm only for the
scalar kinds (`cr_unbox_fn`) and user classes (`ty_is_object`), so an ivar
declared `Array(...)` / `Hash(...)` got NO arm, `def sp_ivar_set` shipped an
empty `case` and the write was silently DROPPED.

## Measured first (no source change)

```sh
# x = C.new; x.instance_variable_set(:@a, [7]); p x.a   (C has @a = [1])
bin/spinel --target crystal prog.rb -S > prog.cr
grep -A4 'def sp_ivar_set' prog.cr
#   def sp_ivar_set(name : Symbol, val : SpValue) : SpValue
#     case name
#     end
#     val
#   end
crystal build --release -o prog.bin prog.cr && ./prog.bin   # [1]
ruby prog.rb                                                # [7]
```

That is a WRONG ANSWER with no build error — the write is dropped because no
case branch matches.

## Hypothesis

Crystal cannot `as`-cast between array element types, but `sp_box` wraps a
stdlib container in `SpBox(T)` — except the value here is already an array, so
it reaches the arm as `SpValue(SpBox([1_i64]))`.

- a CONCRETE container slot (`Array(Int64)`, `Hash(String, Int64)`,
  `Array(SomeClass)`) takes the existing `sp_unbox_as(val, <slot type>)`, the
  same helper the user-class arm uses;
- a `TY_POLY` slot IS the boxed `SpValue`, so its arm stores `val` unchanged;
- a SYMBOL slot cannot use the runtime's `sp_unbox_sym`, which does not compile
  (`String#to_sym` does not exist in Crystal) and was never instantiated; the
  boxed Symbol's raw IS the symbol, so the arm reads `val.raw.as(Symbol)`;
- a boxed CARRIER slot (`Array(SpValue)` / `Hash(SpValue, SpValue)`, the
  empty-literal pin) would need an element-wise rebox Crystal cannot spell
  here, so it is refused by name instead of emitting a cast that fails.

## Measured after the arm

```
Array(Int64)            -> @a = sp_unbox_as(val, Array(Int64))          [7]
Hash(String, Int64)     -> sp_unbox_as(val, Hash(String, Int64))        same
Hash(Int64, Int64)      -> sp_unbox_as(val, Hash(Int64, Int64))         same
Array(Int64), nil set   -> (val.raw.nil? ? nil : sp_unbox_as(...))      same
integer ivar            -> @n = sp_unbox_i(val)                         same
Symbol ivar             -> @y = val.raw.as(Symbol)                      same
inherited ivar (Sub)    -> the Sub arm exists; @a resolves to Base's    same
Array(SpValue) pin      -> refused by name (was: silently dropped write)
```

The hand-patched-and-rebuilt probes are byte-identical to CRuby for every row
above. `test_array_push_stmt_ivar_set_by_name` now prints `[1, 5]` / `[100]`,
matching its `.expected`.

## Scope

The manifest delta over the whole corpus is EXACTLY one program
(`test_array_push_stmt_ivar_set_by_name`); all 69 corpus programs that mention
`instance_variable_set` were emitted and compared with the manifest, and no
other program's bytes moved (the other 68 are either already refused or their
ivar kinds were already covered). A 69-program corpus-harness run gives
`PASS 7 / REFUSED 61 / BUILDFAIL 1`, the only status move against the latest
full run being the target BUILDFAIL→PASS; no PASS regressed.

Refused-by-name residual (no corpus program): a String-array or object-array
ivar written ONLY through `instance_variable_set` is still refused earlier, by
the declaration (`an instance variable with a poly/unknown type`), and a
nil-gap / `Array(SpStr)` ivar written that way likewise; the boxed-carrier
slot is the new named refusal above.
