# 2026-11-15 — a nilable GLOBAL slot plus Ruby's NoMethodError nil arm

Item (a) of the iteration's frontier list. Subject program:
`test/scan_param_subject_hash_keys.rb` (sole obstacle: `method 'upcase!' is not
in the Crystal subset` at line 4, `$s.upcase!` inside `def hash`).

## Discriminating probes (bin/spinel --target crystal -S, SPINEL_CRYSTAL_WHYS=1)

Working dir `/tmp/nix-shell.arlqqm/opencode/exp/rung13`.

1. `g1.rb` — `$s = +"abc"; $s.upcase!; p $s`
   → REFUSED `method 'upcase!' is not in the Crystal subset`.
   So the handoff's premise ("the scan already marks the union; only the nil arm
   is missing") is HALF right: the union mark exists, but neither
   `cr_read_is_spstr` (LOCAL reads in `spstr_locals` only) nor
   `cr_value_is_spstr` (no `NK_GlobalVariableReadNode` branch at all) recognises
   the READ, so `cr_spstr_mutator` never reaches the SpStr arm.
2. `g2.rb` — same with `$s << "x"`
   → REFUSED `method '<<' is not available on this receiver (Crystal's String is
   immutable …)`. Same root cause on the append path.
3. `g3.rb` — `$s = +"abc"; p $s; $t = $s; p $t` (no mutator) → emitted:

   ```crystal
   module SpGlob
     @@s : (String | SpStr)? = nil      # the slot IS nilable
     def self.s : (String | SpStr)?; @@s; end
   …
   SpGlob.s = SpStr.wrap("abc")         # the write stores an SpStr
   p(SpGlob.s)
   ```

   Confirms both halves of the model: the slot type is the
   `String | SpStr` union (`codegen_crystal.c` 41531-41540, `spstr_globs` +
   `cr_glob_slot_type` == `"String"`), it is declared `T?` because Ruby's unset
   global is nil, and every write of a mutable String stores an `SpStr`.

## Question the design has to answer

Adding a global arm to `cr_value_is_spstr` would be one line, but the set is
read from ~40 call sites (parameter widening, container pins, `dup` model,
`is_a?(String)`), and `SpStr`'s READ surface is curated: any read the class does
not define (`$s.scan`, `$s.chars`, …) becomes a build error. Rejected for that
reason — the same curated-surface trap that gated the tail-`dup` rung.

## Chosen shape (probe: build + run against CRuby 4.0.9)

A dedicated receiver predicate, used at the mutator position only:

* `cr_glob_spstr_recv(g, id)` — the read names a `spstr_globs` global whose slot
  is the union (`!cr_glob_poly` and `cr_glob_slot_type == "String"`) AND every
  `NK_GlobalVariableWriteNode` of that name stores an SpStr value; any `||=` /
  `&&=` / `op=` / mass-assign target for the name disqualifies it. The last
  clause is what makes the helper's plain-String arm UNREACHABLE rather than a
  silently wrong `SpStr.wrap` copy: the immutable-String mutator model stays the
  parked gap, and a global that can hold a plain String keeps today's refusal.
* emission: `sp_glob_spstr(<recv>, "<name>").<name>` for a zero-argument
  `cr_spstr_mutator` name (all eight — upcase!, downcase!, capitalize!, strip!,
  chomp!, reverse!, succ!, clear — are defined on `SpStr`), guarded by
  `!cr_user_method_ok` AND `!cr_any_method_named` (a reopened `class String` is
  invisible to the former — the measured fact from the `prepend` rung).
* gated helper, own `uses_glob_spstr` flag (never sharing the shipped
  `sp_mut_upcase` block, whose generic overload is live for `String | SpStr`
  PARAMETERS where a nil can never occur):

  ```crystal
  def sp_glob_spstr(v : (String | SpStr)?, name : String) : SpStr
    raise NoMethodError.new("undefined method '#{name}' for nil") if v.nil?
    raise NoMethodError.new("undefined method '#{name}' for an instance of String") unless v.is_a?(SpStr)
    v.not_nil!.as(SpStr)
  end
  ```

  The nil arm is Ruby's answer (`undefined method 'upcase!' for nil`), which is
  what `sp_nil_recv` already does; `NoMethodError` is not a Crystal constant, so
  the arm sets `g->uses_no_method_error = 1` beside its own flag.

## Result

LANDED. The manifest delta is **exactly ONE row** of 9,159 (2,132 → 2,133
emitted, 7,027 → 7,026 refused): `test_scan_param_subject_hash_keys`
REFUSED→**PASS**, byte-identical to live CRuby 4.0.9, verified through
`scripts/crystal_corpus.sh` (`PASS 1`). Nothing else can move — every other
program's emitted bytes are identical.

Extra probes:

* `g4.rb` (`p $s.upcase!` in VALUE position) builds and prints `"ABC" "ABC"`,
  identical to CRuby — `SpStr#upcase!` answers `SpStr?`, Ruby answers self or
  the receiver, and here the mutation always happens.
* `g6.rb` (a global with NO write at all, so the slot is the poly `SpValue`) is
  NOT claimed by the gate: the emission is byte-identical to the base commit
  (verified against a stashed build) — the pre-existing BUILDFAIL stays, no
  honesty regression.
* `g5.rb` (the raise caught by `rescue NoMethodError`) stays REFUSED on the
  parked exception-catch mapping, so the nil arm's text is only observable at
  top level, where Ruby and the emitted program both print
  `undefined method 'upcase!' for nil`.

Two traps hit and fixed during implementation, both worth remembering:

1. The receiver was first emitted with the call position's `.not_nil!`
   (`SpGlob.s.not_nil!`), which defeats the nil arm entirely — the helper must
   SEE the nil. `cr_emit_recv_nilok` is the existing idiom.
2. Refactoring the arm into `cr_emit_glob_str_mutator` inverted
   `cr_user_method_ok`'s polarity (its inline form is a REQUIRED `!`-condition;
   in the bail-out list it must be positive). Symptom: the manifest delta went
   to ZERO rows. `cr_user_method_ok` == "the program defines this method", so
   the requirement is `!cr_user_method_ok` and the bail-out is the bare call.
   Always re-generate the manifest after an extraction and compare the hash:
   the target row must carry the SAME hash as the inline version (`a1d59732…`).
