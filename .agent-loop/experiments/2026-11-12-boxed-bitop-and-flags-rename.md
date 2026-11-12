# 2026-11-12 — the boxed bitwise operand (parked) and a user class named `Flags`

Assigned item (iteration 944): `test/bundle_classd_19`, whose emitted line was
`puts(h.same_page?(h.x(), h.x() | 256_i64))` and whose error was
`undefined method '|' for SpValue`.

## Part A — `test/bundle_classd_19`: MULTI-SEAM, parked

Hypothesis: adding `SpValue#|`/`#&`/`#^` (Ruby's `Integer#|` protocol on the boxed
value) closes the program.

Command:

```sh
bin/spinel --target crystal test/bundle_classd_19.rb -S > prog.cr
# hand-patch the two `|` lines to sp_bitop_any(recv, arg, "|") and append:
#   class TypeError < Exception; end
#   def sp_bitop_arg_name(x) ... end
#   def sp_bitop_any(x, y, op) ... end   (Integer arm, nil arm, NoMethodError)
crystal build --release -o patched.bin prog.cr ; ./patched.bin > got.out
ruby test/bundle_classd_19.rb > ref.out ; diff -u ref.out got.out
```

Result: the build succeeds and the program runs further, then:

```
-100            (CRuby)
+100.0          (Crystal: `arr[1][2] / 3` emitted with `/` on a narrowed read)
+Unhandled exception: undefined method '[]' (ArgumentError)   # SpValue#[], line 844
```

Measured seams (three, not one):

1. **boxed bitwise operator** — `h.x() | 256_i64` emits the native infix on an
   `SpValue`; the runtime has `+ - * / < <= > >= <=>` on `SpValue` but no
   `| & ^`. Ruby's protocol measured with CRuby 4.0.9: Integer receiver/integer
   operand is the bit op; a Float or String operand is
   `TypeError: <inspect|class> can't be coerced into Integer` (Float prints
   `2.0`, String prints `String`, Symbol `:a`, Bool `true`, nil `nil`);
   String/Symbol/Float/Array/user-object receivers are
   `NoMethodError: undefined method '|' for an instance of <class>`; a **nil**
   receiver is NilClass's truthiness (`nil | x` → Bool truthiness of x,
   `nil & x` → false, `nil ^ x` → truthiness of x).
2. **`SpValue#[]` on a boxed Integer** — the emitted `v[0]` where `v` is the
   boxed 180 raises `ArgumentError: undefined method '[]'`; Ruby's
   `Integer#[]` is bit extraction (bit i, 0 for i < 0 or past the top).
3. **integer division on the narrowed cast read** — `arr[1][2] / 3_i64` is
   emitted `([...].as(Array(Int64)).not_nil![2]) / 3_i64`, and Crystal's Int `In
   `/` is Float division, so the answer is `100.0` where CRuby answers `100`.
   The `/`→`//` rewrite did not fire because the receiver's analyzer type is
   poly while the EMITTED expression is `Int64`.

Conclusion: three independent rungs. Parked by name in `BLOCKERS.md` with the
above decomposition (the bitwise arm is the first of them and buys nothing
alone — no other corpus program reaches a boxed `|`/`&`/`^`). Not landed.

## Part B — `test/op_method_bitwise`: a user class named `Flags`

The survey of run `20261112-104722` names this program's first error as
`Flags is not a class, it's a annotation` — Crystal spells `@[Flags]` as an
annotation, so `class Flags` cannot be reopened, exactly the stdlib-collision
family `cr_sp_renamed_leaf` already carries for `Value`, `Box` and `Channel`.

Command / measurement:

```sh
bin/spinel --target crystal test/op_method_bitwise.rb -S > flags.cr
sed 's/\bFlags\b/Sp_Flags/g' flags.cr > flags2.cr     # hand patch = the rename
crystal build --release -o flags2.bin flags2.cr
./flags2.bin > got ; ruby test/op_method_bitwise.rb > ref ; diff -u ref got
```

Result: **IDENTICAL** (8 lines, the user `|`/`&`/`^`/`%` methods answer
`101/201/301/401` and the builtin guard lines answer `7/4/4/1`). One seam.

Conclusion: add `"Flags"` to `cr_sp_renamed_leaf`. No program can regress: a
user `class Flags` cannot build today at all. The class-site rename covers the
constructor receiver through the `NK_ConstantReadNode` arm (iteration 505's
miss), which the emitted-file diff confirms.
