# A zero-argument `fetch_values` on a poly receiver (measured, PARKED)

Item: iteration 24's assigned NEXT item — the singleton BUILDFAIL
`undefined method 'fetch_values' for Array(Int64)` in the survey over run
`20261113-063513`, program
`test/yield_receiver_builtin_array_hash_string_more_shared` (1 program, upper
bound 1 PASS).

## Hypothesis

The program's `def t_fetch_values = yield.fetch_values` is called with an
Array(Int64), an Array(String) and a Hash(Symbol, Int64) site, so the receiver
is a union/poly value and a `sp_fetch_values_any` kind dispatch (Array/Hash →
Ruby's `[]`, else NoMethodError) closes the program.

## Command

```sh
bin/spinel --target crystal test/yield_receiver_builtin_array_hash_string_more_shared.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr       # first error only
ruby test/yield_receiver_builtin_array_hash_string_more_shared.rb > ref.out
# then hand-patch prog.cr one seam at a time and re-build
```

CRuby 4.0.9 probe of the names the file uses:

```sh
ruby -e 'p [3,1,2].fetch_values; p ["b","a"].fetch_values; p({a:1}.fetch_values); p "ab".fetch_values rescue p $!'
ruby -e 'p(+"abc".concat); p [3,1,2].concat; p 7.next; p "abc".next; p :ab.next'
```

## Result

`fetch_values` is NOT the last seam. Emitting and hand-patching the file in
order (each patch one helper, `crystal build` reports the next error) shows the
program needs, in one method set:

| name | Ruby's answer per kind | emitted shape today |
|---|---|---|
| `fetch_values` (0 arg) | Array → `[]`, Hash → `[]`, String → NoMethodError | build error |
| `concat` (0 arg) | Array → self, String/SpStr → self, Hash → NoMethodError | build error (`SpStr#concat` needs 1 arg) |
| `deconstruct`, `difference`, `intersection`, `to_ary` | Array → copy | build error |
| `union` | Array → deduped copy | build error |
| `next` | Integer → +1, String → succ, **Symbol → a NEW symbol (`:ab` → `:ac`)** | build error |
| `flatten(n)`, `max(n)`, `min(n)`, `insert(n)` | per kind (Hash `max(n)`/`min(n)`/`flatten` answer their pairs) | build error |

With all of those hand-patched to per-kind helpers the program builds and its
output matches `ref.out` EXCEPT the symbol line: `:ab.next` is `:ac` in Ruby,
and Crystal cannot create a symbol at run time (`String#to_sym` does not exist;
`Symbol#succ` is refused by name at `codegen_crystal.c`, "Crystal cannot create
symbols at run time"). Hand-patching that one arm to a literal `:ac` makes the
program byte-identical, which proves the arm set is otherwise complete — and
proves the program is unreachable for the backend's current Symbol model.

## Conclusion

The item is PARKED, not landed. Two independent reasons:

1. it is a ten-name, one-method-set program, so a single dispatch clears at most
   one of its seams (the item's own instruction: do not land a partial over a
   multi-seam program);
2. the `next` arm needs runtime Symbol creation, which is the Symbol model, not
   a dispatch fix.

Recorded in `BLOCKERS.md` with the cheapest unblock (a table of the program's
interned symbols plus their `succ` closure, dispatched by name at run time, or
an analyzer proof that no Symbol `next` reaches a run-time value).

The turn landed the frontier's next closeable singleton instead: the
two-argument `update` on a union receiver (`test/poly_user_void_arm_nil`,
BUILDFAIL→PASS), see `docs/internals/crystal-backend.md`.
