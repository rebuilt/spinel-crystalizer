# n164 — `Klass.try_convert(x)` for the six Ruby classes

## Probe (CRuby 4.0.9, the oracle)

```
p Array.try_convert(x).equal?(x)        # true   (x an Array)
p Integer.try_convert(2.9)             # 2      (to_int truncates toward zero)
p Integer.try_convert(-2.9)            # -2
p Regexp.try_convert(R.new)            # nil    (to_re is NOT consulted)
p Array.try_convert(A.new)             # [9]    (to_ary IS consulted)
p String.try_convert(S.new)            # "q"    (to_str IS consulted)
p String.try_convert(:x), String.try_convert(nil)  # nil nil
p IO.try_convert($stdout).class        # IO
p Hash.try_convert([[1]])              # nil
```

So `Array`/`Hash`/`String`/`Integer`/`IO` consult one conversion method each
(`to_ary`/`to_hash`/`to_str`/`to_int`/`to_io`) and answer the value itself when
it already is one of the class; `Regexp` consults nothing at all.

## Crystal experiment — union argument dispatch

`/tmp/exp/tryconv/{a,b}.cr`:

```crystal
def tc(v : Array(T)) : Array(T)? forall T
  v
end
def tc(v : Int64) : Int64?
  v
end
def tc(v) : Nil
  nil
end
a = [[1, 2], "x"][0]        # Array(Int32) | String
r = tc(a)  # => [1, 2]; typeof(r) == (Array(Int32) | Nil)
h = [{a: 1}, "x"][0]
typeof(tc(h)) == Nil        # Hash and String both fall to the catch-all
```

Crystal DOES dispatch a union argument across these overloads at run time (one
`is_a?` arm per member), and the result type is the union of the matching arms.
The inside-out noting: the analyzer type says POLY for such a value, but the
EMITTED type is the concrete union, which is what the runtime dispatch sees.

## Design landed

One gated prelude block (`uses_try_convert`) with a helper per class:

```crystal
def sp_try_conv_array(v : Array(T)) : Array(T)? forall T; v; end
def sp_try_conv_array(v) : Nil; nil; end
```

and the same shape for `Hash(K, V)`, `String`, `Regexp`, `IO`, plus
`sp_try_conv_integer` with `Int` and `Float` arms (both `to_i64`). The arm in
`cr_emit_call_special` claims a `ConstantReadNode` receiver naming one of the
six classes when no program class owns that name and the program defines no
instance method of the class's conversion name (the catch-all would answer
Ruby's `to_ary` call with nil). A `String.try_convert` argument that may be a
mutable `SpStr` keeps the refusal (Ruby answers the string itself; the
catch-all would answer nil, and the handle is not a `String`).

A non-nil-safe use appends `.not_nil!` (`g->nil_ok` is 0), matching iteration
885's precedent: Ruby raises `NoMethodError` there, Crystal's assert is the
accepted stand-in.

## Measured result

(see the phase entry in docs/internals/crystal-backend.md)
