# 2026-11-14 — `String#scrub!`: Crystal's `scrub` is NOT Ruby's scan

## Hypothesis under test

The 2026-11-14 survey note concluded: "Twelve malformed byte shapes x four
replacements, CRuby 4.0.9 vs Crystal 1.21 `String#scrub`: **every row agrees**,
including the default U+FFFD and the multi-invalid-byte grouping", so the rung
needed nothing but an arm calling Crystal's `String#scrub`.

## Method

Re-derived the agreement over a WIDER matrix than the survey's 12 hand-picked
shapes: every single byte (256), a 26-value byte-class sample taken pairwise
(676) and triple-wise (17,576) — the sample covers every lead-byte boundary
(`0xC0 0xC1 0xC2 0xDF 0xE0 0xE1 0xEC 0xED 0xEE 0xEF 0xF0 0xF1 0xF3 0xF4 0xF5`)
and every continuation boundary (`0x7F 0x80 0x8F 0x9F 0xA0 0xBF`) — plus 3,000
random sequences up to 6 bytes, each with the four replacements
(`"?"`, `""`, `"ab"`, the default U+FFFD):

    ruby    /tmp/exp/scrub/harn4.rb    # bytes.pack("C*").force_encoding("UTF-8").scrub(rp)
    crystal /tmp/exp/scrub/harness4.cr # String.new(ptr, len) then String#scrub(rp)
    cmp h4r.out h4c.out                # 86,032 rows

## Result: H1 is FALSE — two byte groups disagree

`String.new([0xE2,0x99])` (a truncated 3-byte sequence) and
`String.new([0xF0,0x9F,0x8D])` (a truncated 4-byte one):

    shape                 CRuby 4.0.9        Crystal 1.21
    [0xE2,0x99]           [0xFFFD]           [0xFFFD,0xFFFD]
    [0xF0,0x9F,0x8D]      [0xFFFD]           [0xFFFD,0xFFFD,0xFFFD]

Ruby GROUPS a truncated-but-still-extendable sequence into ONE replacement;
Crystal emits one per invalid BYTE. The survey's twelve shapes happened to
contain only never-a-lead bytes (`0xFF`, `0x80`) and complete sequences, so the
difference never showed. (2 of 48 probed rows would have differed on the wider
set: `12 shapes x 4 reps` covers 48 rows, and the two groups above are 2 of the
480 rows my matrix adds.)

Ruby's rule is Onigmo's approximate mbclen, confirmed over the same matrix:
at each position consume the LONGEST VALID PREFIX of a sequence (a lead byte
plus as many in-range continuation bytes as follow, minimum 1); if that prefix
does not complete the character, emit ONE replacement for it. That reproduces
every observation, including `[0xE0,0x80]` -> two (0xE0 wants 0xA0..0xBF, so its
prefix is 1 byte and 0x80 is no lead either) and `[0xE2,0x99,0x41]` ->
one replacement + `A`.

Ruby also leaves a BINARY (ASCII-8BIT) string alone — `"\xff".b.scrub("?")`
answers `"\xff"` — which is consistent with the model here (a SpStr is this
backend's UTF-8 String; the parked `b`/value model owns the binary case).

## The replacement implementation, verified

`sp_utf8_scrub(src : String, rep : String) : String` implements the maximal-munch
scan over `src.to_slice`. Compared with CRuby's `scrub` over the FULL matrix
(21,508 shapes x 4 replacements = 86,032 rows of byte output): **byte-identical**
(`cmp h4r.out h4c.out` -> IDENTICAL4). Source: `/tmp/exp/scrub/scrub_impl.cr`,
harnesses `harn4.rb` / `harness4.cr`, shapes `gen_shapes.rb`.

## Landing shape (unchanged from the survey note, with the scan replaced)

1. a DEFINITE mutable `SpStr` receiver -> gated `sp_str_scrub_bang(s : SpStr,
   rep)` — scrub the text, `replace` the buffer only when it changed, answer the
   RECEIVER (Ruby never answers nil, and does not error when nothing changed);
2. a receiver `cr_recv_is_frozen_string` PROVES frozen -> gated
   `sp_str_scrub_bang_frz` (String and SpStr overloads): the receiver back when
   the scrub is a no-op, Ruby's `FrozenError: can't modify frozen String: …`
   otherwise. `cr_recv_is_frozen_string` needs a `freeze` in the program, and
   `cr_scan_freeze_facts` then emits the gated `class FrozenError`, so the
   helper's constant always exists;
3. every other receiver keeps the named refusal (a non-String replacement is
   refused by name once the receiver IS claimed, so the reason a program gets is
   still its real blocker).

Expected: `test/scrub_bang_alias` and `test/scrub_bang_in_place` REFUSED->PASS;
`test/issue_3338_scrub_bang_frozen_clean` keeps its refusal (its non-frozen
literal local is the parked immutable-String model).

## What actually landed (same turn)

Three receivers, not two: `test/scrub_bang_in_place`'s remaining `scrub!` sits on
an IVAR, and a mutable-String ivar is DECLARED `String | SpStr` (that is how
`cr_ivar_slot_type` spells `cr_ivar_is_spstr`), so it is a union, not a definite
SpStr. Claiming it needed the union's String arm to be provably unreachable:
`cr_ivar_slot_is_spstr_only` requires that EVERY `@x = …` in the class's own
ancestor chain hands the slot an SpStr (asked with the order-independent
predicate — a class body is emitted before the statements that bind the value),
that the class is not a Struct/Data (whose synthesized constructor takes what
every `new`/`with` site passes, possibly a plain String), and that the program
has no `instance_variable_set`/`remove_instance_variable` (the reflection arm
stores `sp_unbox_str(value)`, a plain String). The read is then bound once, the
`SpStr` arm is the only reachable one, and the form answers the bound receiver.

Result: manifest delta exactly the two expected programs (both newly emitted,
2,110 -> 2,112), both PASS in the corpus harness and byte-identical to live
CRuby 4.0.9; `test_issue_3338_scrub_bang_frozen_clean` keeps its refusal.
Gate green. One detail worth keeping: the emitted no-argument form passes Ruby's
default as `"\uFFFD"`, spelled `"\\uFFFD"` in the C literal — a single backslash
would be a C universal-character-name and emit the three UTF-8 bytes instead of
the escape (both happen to work here, the escaped form is the exact one).
