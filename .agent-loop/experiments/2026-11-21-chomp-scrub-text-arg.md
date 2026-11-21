# 2026-11-21 — `chomp!`/`scrub!` with a shared-handle argument (phase n27)

Item (1) of the n26 handoff: `test/string_chomp_scrub_rebind.rb`, the last
member of the `String, not SpStr` BUILDFAIL family that closes without a parked
model. The handoff sized it as "three `SpStr#scrub!` forms + a maybe-nil ivar
receiver"; measured, it is TWO pieces and no block form.

## Setup

```sh
make -j"$(nproc)" bin/spinel
bin/spinel --target crystal test/string_chomp_scrub_rebind.rb -S > /tmp/exp/scrub/prog.cr   # stderr kept OUT (trap n9)
crystal build --no-codegen /tmp/exp/scrub/prog.cr
```

First (and only) build error:

```
1807 | sp_str_scrub_bang(__rr_21, (s = SpStr.wrap("x")))
Error: expected argument #2 to 'sp_str_scrub_bang' to be String, not SpStr
Overloads are: - sp_str_scrub_bang(s : SpStr, rep : String)
```

## Measurement 1 — the replacement/separator argument

`s.scrub!(s = +"x")` / `s.chomp!(s = +"b")`: the ARGUMENT is a
`LocalVariableWriteNode` whose emitted value is the shared `SpStr` buffer, but
whose ANALYZER type is `TY_STRING`. Both arms therefore take their
String-kind gate and hand the handle straight to the runtime helper.

`sp_mut_chomp_b` does have an untyped fallback

```crystal
def sp_mut_chomp_b(s, other) : SpStr?
  s.is_a?(SpStr) ? sp_mut_chomp_b(s, other) : nil
end
```

and with `other : SpStr` NO typed overload matches, so the fallback re-selects
itself. Probe (`/tmp/exp/scrub/rec.cr`, the four real overloads + a SpStr
argument): `crystal build` succeeds and the binary dies with

```
Stack overflow (e.g., infinite or very deep recursion)      rc=11
```

So an `SpStr` passed to `sp_mut_chomp_b` is a CRASH, not a wrong answer — a
live latent defect in the arm, currently unobservable because the only corpus
program that emits `sp_mut_chomp_b(<recv>, <SpStr>)` is this one (grep over the
29 programs mentioning `chomp!`/`scrub!`: `loop_size_hoist_mutators`,
`scrub_bang_alias`, `scrub_bang_in_place`, `string_chomp_scrub_rebind`,
`string_lines_element_alias_mutation`, `string_lines_local_each_mutation`; only
this one passes a handle — the rest pass literals).

Ruby converts both arguments with `to_str` and keeps only their TEXT, so the fix
is the CALL SITE: emit the argument as its text when the value is (or may be)
the shared buffer. `comp_ntype` alone is not enough (it says `TY_STRING` here);
the emitter's own predicate is `cr_value_or_scan_is_spstr`, plus the one look-through
`cr_scan_is_spstr_d` already has and `cr_value_is_spstr` does not: a binding
answers its assigned value (`NK_LocalVariableWriteNode` → `value`). The look-through
is kept LOCAL to the new emitter helper: adding it to `cr_value_is_spstr` would
widen that predicate's ~dozens of users (parameter marking, n26's `+` routing,
the `dup`-to-SpStr gates) for one program.

## Measurement 2 — the nilable ivar slot

With the argument fixed, the next error is the receiver:

```
1781 | sp_str_scrub_bang(__rr_p13CleanupHolder_3run_21, ...)
Error: expected argument #1 to 'sp_str_scrub_bang' to be SpStr, not (SpStr | String | Nil)
```

`@s` has no `initialize` assignment, so the emitted class declares
`@s : String | SpStr?` (`@s = nil`); the arm takes the `mut_recv` route because
the read's analyzer type is `TY_STRBUF`, and `sp_str_scrub_bang` has no fallback
arm the way `sp_mut_chomp_b` does. (The handoff's "`@s = nil` branch" is this
declaration, not a branch in the program.) The fix is the same shape the chomp
helper already uses — one more gated overload:

```crystal
def sp_str_scrub_bang(s, rep : String) : SpStr?
  s.is_a?(SpStr) ? sp_str_scrub_bang(s, rep) : nil
end
```

The typed `(SpStr, String)` overload stays more specific, so every existing call
site resolves exactly as before (5 other programs emit the helper; the
`slot_recv` shape passes `__spsb0.as(SpStr)`).

## Result — hand-patched emitted file

`/tmp/exp/scrub/p2.cr` = `prog.cr` with (a) `.to_s` on the three `chomp!`
separators and the three `scrub!` replacements and (b) the fallback overload:
`crystal build --release` clean, output **byte-identical to CRuby's**
`test/string_chomp_scrub_rebind.rb.expected` (all 10 lines).

`/tmp/exp/scrub/p3.cr` = `p2.cr` minus the three `chomp!` `.to_s`:
`Stack overflow`, rc=11 — so the argument piece is necessary, not cosmetic.
The receiver overload is necessary by the error above.

## Not needed (so it is not built)

* `scrub!`'s BLOCK form: this program has no block; the arm's `block < 0` gate
  keeps the named refusal (`String#scrub! with a block is not yet supported`),
  and no BUILDFAIL program asks for it.
* the frozen variants `sp_str_scrub_bang_frz`: `cr_recv_is_frozen_string` proves
  a non-nilable receiver, so they need no fallback.

## Conclusion

Land both pieces in one step: `cr_emit_str_text_arg` (Ruby's text of the
argument) at the two `chomp!` sites and in the `scrub!` replacement, and the
fallback `sp_str_scrub_bang` overload in the `uses_str_scrub_bang` prelude block.
