# 2026-11-20 — how Ruby renders the receiver in a NoMethodError (iteration n20)

Item from n19's `## NEXT` (1): the union `split` dispatch's NIL member. A
receiver that may be nil falls to the union `case`'s `else`, which spells the
message `"undefined method 'split' for " + sp_ruby_class_name(recv)` — and
`sp_ruby_class_name` is the `.class`-name helper: it answers `NilClass`, where
CRuby's message answers the receiver itself.

## Hypothesis

CRuby renders the receiver of a NoMethodError as `nil` / `true` / `false` for
the three singletons and as `an instance of <Class>` for everything else, so the
union-dispatch `else` arms diverge for a nil member (n19's item) AND for a
boolean member AND for every non-immediate kind (the missing "an instance of").

## Probe 1 — CRuby 4.0.9's message surface (`/tmp/exp/n20/msgs.rb`)

    nil:    undefined method 'foobar' for nil
    true:   undefined method 'foobar' for true
    false:  undefined method 'foobar' for false
    :hi:    undefined method 'foobar' for an instance of Symbol
    5:      undefined method 'foobar' for an instance of Integer
    1.5:    undefined method 'foobar' for an instance of Float
    "s":    undefined method 'foobar' for an instance of String
    [1]:    undefined method 'foobar' for an instance of Array
    {}:     undefined method 'foobar' for an instance of Hash
    (1..3): undefined method 'foobar' for an instance of Range
    :"a b": undefined method 'foobar' for an instance of Symbol

So: the three singletons answer their literal; a Symbol does NOT answer `:sym`
(that was Ruby 3.x), so only nil/true/false need a special case. (The two
existing helpers `sp_binop_recv_name` and `sp_rel_recv_name` already encode the
nil/Bool rule for the arithmetic and comparison dispatches, each for its own
family.)

## Probe 2 — what the emitter answers (`/tmp/exp/n20/probe3.rb`)

    a = [nil, "a,b", 5]; x = a[0]
    x.split(",")   x.gsub(/a/, {"a" => "b"})   (and the same on a[1], a[2], [true,...][0])

    hypothesis  the union `case` else renders the CLASS name, so nil/Bool/other
                members all print a wrong receiver
    command     bin/spinel --target crystal probe3.rb -S; crystal build; run
    expected    CRuby (ref3.out)  vs  emitted (got3.out)
    result      CRuby                          emitted
              split' for nil               split' for NilClass
              gsub'  for nil               gsub'  for NilClass
              split' for an instance of Integer   split' for Integer
              split' for true              split' for TrueClass
              ["a", "b"]                   ["a", "b"]        (the String arm is fine)
    conclusion  CONFIRMED, at all three arm shapes that build: the two `split`
                union arms (`sp_ruby_split`, `sp_regex_split`), the `gsub`/`sub`
                Hash-replacement arm, and the pick-style `length`/`size` arm
                (that one did not BUILD for this receiver — `p y.size` on the
                union — so it is a separate BUILDFAIL seam, listed in the
                census below).

## Probe 3 — does any corpus program observe it?

The four arms fire only on a union/poly receiver whose kind is not String at
run time. `grep -c` over the emitted programs (the manifest delta after the
change, below) names the programs that carry the message at all; every one of
them was re-run through the corpus harness. Result: no status move — the
divergence is LATENT (n19 measured the same: no DIFF moved). This is an honesty
step worth no PASS.

## Census of the message sites (what this turn does and does not touch)

Fixed — the four emitter sites that build a NoMethodError message out of
`sp_ruby_class_name(recv)` with no receiver rule:
  * `sp_ruby_split` union arm, `sp_regex_split` union arm (the `split` family),
  * `sp_gsub_hash` union arm,
  * the pick-style `size`/`length` union arm.
They now go through ONE gated helper `sp_nmethod_recv_name(x)` (the decision
lives in one place, as `sp_binop_recv_name` / `sp_rel_recv_name` do for their
families), so the four cannot drift apart and a later arm reuses it.

NOT touched, recorded as the follow-up census:
  * the `#{x.class}` catch-all arms inside the poly helpers (`sp_step*`,
    `sp_chars_any`, `sp_each_*`, `sp_codepoints`, `sp_lines_any`, …): they render
    Crystal's `Float64`/`Int64` where CRuby says `Float`/`Integer` — many sit in
    the UNCONDITIONAL prelude, so editing them is a whole-corpus re-emission and
    belongs in its own turn with that validation cost.
  * the pick-style `length`/`size` arm does not fire for a local bound from a
    mixed-literal element read (`cr_len_recv_pickish`), so that shape is a
    BUILDFAIL, not a message problem.
