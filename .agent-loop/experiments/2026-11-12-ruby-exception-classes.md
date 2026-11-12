# Ruby's standard exception classes: measured, NOT landable alone (iteration 936)

Two items this turn.

## A. The assigned item is already PASS at HEAD (no source change needed)

`test/ivar_recv_before_boxed_index_user_brackets` (DIFF in
`test/crystal_corpus_baseline.txt`, row family `poly-container`) is not a
BUILDFAIL any more: at HEAD the emitted program builds and prints CRuby's
answer byte-identically.

```sh
bin/spinel --target crystal test/ivar_recv_before_boxed_index_user_brackets.rb -S > p.cr
crystal build --release -o p.bin p.cr && ./p.bin      # 20 / [0, 0, 0], rc 0
printf '%s\n' test/ivar_recv_before_boxed_index_user_brackets.rb > /tmp/subset.txt
bash scripts/crystal_corpus.sh /tmp/subset.txt /tmp/subset 1
# PASS  test_ivar_recv_before_boxed_index_user_brackets
```

The driver's run `.agent-loop/corpus/20261112-052140/meta.tsv` line 4543 also
records it `PASS` (iteration 925's typed `SpBox#[]` Symbol overload is what
closed it). So the baseline row and the inventory row are STALE: both must be
dropped at the next adoption. Nothing to implement.

## B. Ruby's exception classes: 199 sole-obstacle programs, but the rescue side
   cannot be claimed before the raise side

### Survey (from the driver's run, no re-emit)

The 7,136 `REFUSED` programs' first obstacles, read out of the run's per-program
`.emit` logs:

| reason | programs |
|---|---|
| poly/unknown ivar | 817 |
| keyword/rest parameters | 545 |
| poly receiver with no Crystal form | 322 |
| class/module body statement | 287 |
| lambda/proc | 163 |
| **an exception class with no Crystal equivalent** | **373** |

Of those 373, `SPINEL_CRYSTAL_WHYS=1` over each program shows **199 whose ONLY
refusal reason is the exception class**. Names (first obstacle): NoMethodError
157, TypeError 89, NameError 30, RangeError 17, SystemCallError 7, RegexpError 6,
FloatDomainError 5, IOError 4, ...

That is the largest single lever in the corpus, so it was prototyped.

### Design probe (works)

Crystal's `rescue` dispatches on the RUNTIME class, so the Ruby-named classes can
be subclasses of the existing `SpNamedError` and every raise site can build
through one factory:

```crystal
class SpNamedError < Exception; getter rname : String; ... end
class NameError < SpNamedError; end
class NoMethodError < NameError; end
class SpNamedError
  def self.build(n : String, m : String) : SpNamedError
    case n when "NoMethodError" then NoMethodError.new(n, m) else SpNamedError.new(n, m) end
  end
end
```

`/tmp/exp/exc/probe.cr` confirms `rescue e : NoMethodError` catches
`raise SpNamedError.build("NoMethodError", "boom")` and a `("TypeError", ...)`
value falls to the next clause. No analyzer change is needed.

### Prototype (implemented, measured, REVERTED)

`CR_MODELED_EXC` (14 StandardError-derived classes, parents as in Ruby), a
`cr_exception_name` mapping that also records an `exc_model_mask` bit, the
subclass + `SpNamedError.build` declarations in the gated prelude, and every
`SpNamedError.new(` emission site switched to `.build(`.

Measured over the 199 sole-obstacle programs
(`bash scripts/crystal_corpus.sh /tmp/exc199.txt /tmp/exc199 16`, 1m53s):

```
PASS 5   DIFF 37   BUILDFAIL 131   HANG 1   REFUSED 25   (199 programs)
```

5 reference-faithful gains against 37 silent divergences and a HANG is not a
trade this loop may take (a REFUSED program that becomes a wrong answer is worse
than the refusal).

### Why: the raise side names a different class than Ruby

The 5 PASSes are exactly the programs whose producer is OUR helper and already
raises the right name: `test_print_chr_range` (`sp_str_chr_of` raises
`RangeError`), `test_dig_multi_step_typeerror` (`sp_dig` raises `TypeError`),
`test_rbs_array_seed_box_violation`, `test_array_unresolved_inspect_no_segv` (the
nil-receiver arm raises `SpNamedError("NoMethodError")`) and
`test_begin_rescue_as_expression`.

The 37 DIFFs are programs that rescue a class around a BUILTIN operation whose
emitted raise does not carry Ruby's class. Reproduced one:

```sh
bin/spinel --target crystal test/array_each_nil_receiver_raises.rb -S > p.cr
crystal build --release -o p.bin p.cr && ./p.bin
# Unhandled exception: Nil assertion failed (NilAssertionError)  <- `.not_nil!`
```

Ruby raises `NoMethodError: undefined method 'each' for nil` there; the emitter
asserts instead, so the clause never fires. Every such site needs Ruby's
class+message at the raise, which is the raise-side rung, not the rescue mapping.

### Conclusion

Parked in `BLOCKERS.md`. The correct order is: (1) make each builtin raise site
raise Ruby's class (measurable per site: the program must print CRuby's
`e.class`/`e.message` after the raise), (2) only then claim the rescue mapping.
Until the raise side is faithful, the rescue mapping must stay refused.
