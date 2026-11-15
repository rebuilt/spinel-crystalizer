# 2026-11-15 — a Ruby String mutator answers its RECEIVER (the chain)

Item (a) of the handoff: `test/sub_block_value_operands.rb` line 20,
`id(u).upcase!.sub!("W") { |m| m + m }`, is the program's sole obstacle
(`SPINEL_CRYSTAL_WHYS=1` names exactly `method 'sub!'`).

## Hypotheses

H1. `id(u)`, a bare identity forwarder, is NOT yet recognised as the buffer, so
    the chain needs both links.
H2. The chain needs a run-time helper handed BOTH the intermediate value and the
    next method's name, because the emitted answer of a bang mutator is `SpStr?`.

## Commands and results

1. Emit the first link alone (`/tmp/nix-shell.arlqqm/opencode/exp/rung14/a.rb`,
   `def id(v) = v; u = +"wbcw"; id(u).upcase!`):

   ```
   def id(v : String | SpStr)
     v
   end
   u = SpStr.wrap("wbcw")
   sp_mut_upcase(id(u))
   ```

   → **H1 is FALSE.** The identity forwarder already answers the buffer (the
   `String | SpStr` parameter marking), and `upcase!` reaches the union mutator
   arm, which emits `sp_mut_upcase`. The only missing link is the second one.

2. `src/crystal_runtime.h`: `sp_mut_upcase(s : SpStr) : SpStr?` and the
   `SpStr#upcase! : SpStr?` method (also `downcase!`, `capitalize!`, `strip!`,
   `chomp!`, `reverse!`, `sub!`, `gsub!`) answer **nil when nothing changed**, as
   Ruby does. So the receiver of the next call really is nilable: **H2's premise
   is right**, but the helper already exists — `sp_nil_recv(v, name)` raises
   `undefined method '<name>' for nil` and answers `v.not_nil!`, and
   `cr_emit_recv` already routes every nilable receiver through it (guarded by
   `g->nil_ok`, which the NilClass-surface names set, so `x.nil?`/`inspect`/
   `to_s`/`is_a?`/`equal?`/`hash` keep their nil-tolerant read).

3. Hand-patch the emitted `.cr` (`c.cr`): replace the statement with
   `sp_nil_recv(sp_mut_upcase(id(u)), "sub!").sub!("W") { |m| m + m }`, append
   the `sp_nil_recv` helper and the `NameError`/`NoMethodError` declarations
   (`NoMethodError` is not a Crystal constant), `crystal build --release`:

   ```
   $ ./c.bin      "WWBCW"
   $ ruby c2.rb   "WWBCW"
   ```

   Byte-identical.
4. The nil arm (`d.rb`: receiver `"ABC"`, so `upcase!` answers nil):
   CRuby 4.0.9 says `undefined method 'sub!' for nil (NoMethodError)`, exit 1;
   the patched binary raises the same text with the same exit status. The arm is
   therefore Ruby's, not Crystal's `NilAssertionError`.
5. Which inner shapes really answer `SpStr?` — read off the emitter:
   * receiver definite `SpStr` → the generic mutator arm emits `recv.<bang>()`,
     typed `SpStr?` for the six zero-argument bangs (`upcase!`, `downcase!`,
     `capitalize!`, `strip!`, `chomp!`, `reverse!`) and for `sub!`/`gsub!`;
   * receiver a `String | SpStr` union → the only bang arm there is
     `sp_mut_upcase` : `SpStr?`; the others are refused;
   * receiver a `String | SpStr` **parameter slot** → the write-back arm answers
     `String | SpStr | Nil`, so `.sub!` would not compile for the String member:
     a slot receiver is excluded;
   * a plain `dup` chain (`<<`, `concat`, `replace`, `insert`, `prepend`, `clear`,
     `succ!`) answers the non-nilable `SpStr` — no narrowing needed, and
     `cr_value_is_spstr` already claims `<<`/`concat`.

## Conclusion

Land the second link as a predicate + the existing `sp_nil_recv` narrowing:

* `cr_spstr_bang_answer` — true for a zero-argument `upcase!`/`downcase!`/
  `capitalize!`/`strip!`/`chomp!`/`reverse!` call whose receiver is the shared
  handle, another such answer (so an arbitrarily long chain works, each level
  wrapped once), or — for `upcase!` only — a union that may hold the handle and
  is not the parameter slot; refused outright if any user scope names the method.
* `cr_emit_recv` asserts such a receiver through `sp_nil_recv`, naming the OUTER
  call, which is Ruby's message for the nil the first mutator answered.
* the SpStr mutator arm takes the chain as its receiver, so the outer call runs
  on the narrowed `SpStr`.

`sp_nil_recv` is already gated (`uses_nil_recv`), `cr_emit_recv` already sets it
with `uses_no_method_error`, so no new prelude text and no new `uses_*` flag.
