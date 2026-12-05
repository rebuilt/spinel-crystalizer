# The splatted `gsub`/`sub` run-time pattern dispatch and the blockless-gsub Enumerator (n259, 2026-12-04)

Item: `test_splat_gsub_runtime_length` (BUILDFAIL at the n258 HEAD). Its first
build error was `s.gsub(__spls6[0_i64])`: the len-1 arm of the splat ladder
reads an element of `[/b/, "X"]`, so the emitted Crystal value is
`Regex | String`, and Crystal's `String#gsub` takes one or the other. The same
union breaks the two-argument replacement form, the block form, and the bang
forms on the mutable `SpStr`.

## Measurements that shaped the change

1. **CRuby's blockless enumerator**: `p s.gsub(/b/)` prints
   `#<Enumerator: "abcb":gsub(/b/)>`. The existing emitter arm for a DEFINITE
   pattern returns Crystal's `Enumerator(String)` (the runtime wrapper), whose
   inspect is `#<Enumerator(String):0x... @items=[...]>` — a latent divergence
   the corpus never printed because no compiling program reached it. The
   existing arm was therefore left untouched (see the trap below), and the new
   helpers use a Ruby-labelled value.

2. **Ruby's conversion order**: `"x".gsub(1, 2)` names the REPLACEMENT
   (`no implicit conversion of Integer into String`), so a two-argument helper
   converts the replacement before it checks the pattern. `gsub(1, "x")` then
   names the pattern: `wrong argument type Integer (expected Regexp)`; the name
   spelling is `nil`/`true`/`false` for the immediates, the class name
   otherwise, and `Regexp` for a Regex replacement (Crystal's
   `sp_ruby_class_name` says "Regex" and "NilClass"), so `sp_gsub_cn` maps those
   three cases.

3. **The blockless enumerator is LAZY about the pattern**:
   `e = "x".gsub(1)` returns an Enumerator without raising; `e.to_a` raises the
   pattern TypeError. The value therefore keeps the pattern and computes the
   matches on first use.

4. **A bang enumerator's walk edits the receiver**: `y = "abcb".dup;
   e = y.gsub!(/b/); e.to_a` leaves `y == "ac"` (the walk's block answers nil,
   so the replacement is ""), `e.each { "Y" }` leaves `"aYcY"` and returns that
   String, `e.map { "Z" }` returns `["Z", "Z"]` and ALSO leaves `"ac"` (the
   Enumerable method's own each-block answers nil), and `e.select { }` behaves
   the same way. All probed on CRuby 4.0.9.

5. **Crystal's `yield` rule**: a block containing `yield` cannot be passed to a
   method that CAPTURES its block (`&block`). The emitted `SpStr#gsub!(pat,
   &block)` captures, so a helper `def sp_spstr_gsub_blk(..., & : String ->
   String); s.gsub!(p) { |m| yield m }; end` does not compile
   (`can't use yield inside a proc literal or captured block`). The bang block
   form is therefore emitted INLINE (one copy of the user's block per kind arm,
   receiver and pattern bound once), and the enumerator computes its matches
   first and applies the caller's answers through a `String -> String` Proc
   (`render`), so no `yield` ever crosses a captured block.

6. **A naive splat-arm gate** (`nt_int(g->nt, id, "splat_arm")`) would have
   rewritten `test_splat_into_fixed_arity_builtin` and
   `test_splat_builtin_predicate_family` (both baselined) for no gain; gating on
   the ARGUMENT's static kind instead (`pdef && rdef` keeps Crystal's own
   spelling) leaves every definite-pattern call untouched.

## Change

- `cr_emit_gsub_kind_dispatch` (in `cr_emit_call_special`, before every other
  sub/gsub arm) claims `sub`/`sub!`/`gsub`/`gsub!` on a definite String or
  mutable `SpStr` receiver when the pattern or the replacement is NOT statically
  a String/Regexp. A Hash replacement keeps its own arm; a plain-String bang
  stays refused; a non-bang block on a mutable `SpStr` keeps the existing
  new-String arm.
- Gated prelude (`uses_gsub_iter`): `sp_gsub_cn`/`sp_gsub_repstr`,
  `sp_gsub_pat_err`, the `SpGsubIterator(P)` value, `sp_gsub_iter`,
  `sp_gsub_blk`, `sp_gsub_rep`, `sp_spstr_gsub_rep`, and the
  `sp_gsubenum_to_a` overload set (the value, Crystal's `Iterator`/`Enumerator`,
  nil, and the two raising String kinds).
- `cr_splat_dispatch_name` extends the n258 marker read to the four
  substitution names, and `cr_local_splat_dispatch_name` follows a stored
  ladder value, so `.to_a`/`.entries` on either dispatches (`sp_gsubenum_to_a`)
  instead of failing to compile on the arm union.

## Result

- Manifest delta: exactly one program, `test_splat_gsub_runtime_length`,
  BUILDFAIL→PASS byte-identically to CRuby (all 18 lines). No other program's
  emitted text changed (checked with `crystal_emission_manifest.sh check`).
- An 18-program targeted run over the gsub/sub/bang/splat family: the five
  baselined PASSes hold, `test_splat_gsub_runtime_length` is the only forward
  transition against the baseline, and 0 PASS regressions. `test_splat_index_
  runtime_length` also reads PASS because its baseline row predates n258.
- Gate green (agree=177), inventory clean.
- CRuby-vs-emitted probes for the error surface are byte-identical:
  `gsub(*[1])` (an Enumerator, then its `to_a` raises), `gsub(*[1, "x"])` (the
  pattern error), `gsub(*[/b/, 1])` (the replacement error), and
  `gsub(*[nil]).to_a` (`wrong argument type nil (expected Regexp)`).

## Residuals (measured, not fixed here)

- `test/gsub_bang_blockless_enum` stays REFUSED: its `e.each { |m| ... }` on
  the stored ladder value needs an `.each` dispatch over the same arm union
  (`(SpGsubIterator | SpStr | Nil)#each`), and its `p "abcb".gsub(/b/)` still
  takes the existing definite-pattern `sp_gsub_enum`, whose Crystal inspect is
  not Ruby's. The program was REFUSED in the baseline and is unchanged.
- A Hash replacement reached through a splat element (`[/re/] + [hash]`) would
  raise the replacement TypeError where Ruby substitutes; no program reaches it
  and the static Hash shapes keep their own arm.
