# 2026-11-15 — the two stale DIVERGE ledger cases (driver iteration 17)

## Question

`scripts/crystal_difference_test.sh` pins five dispositions; two of its
`expect_diverge` cases print the advisory note

    NOTE [diverge <label>]: now AGREES with CRuby -- promote to expect_agree?

on every gate run: `p25_diverge_hash_pair_is_array` (the Hash pair Tuple → Array,
closed by old-loop iteration 557) and `p25_diverge_bool_class_identity`
(`TrueClass`/`FalseClass` exact tests, closed by old-loop iteration 553). Is
either still a divergence? If a case agrees byte-for-byte, `expect_agree` is the
STRICTER pin (it FAILs on any difference), so promoting is a stronger net, not a
weaker one.

Note: the file contains exactly TWO `expect_diverge` calls (`grep -n` finds them
at :728 and :736); the driver's handoff mentioned "three others" — a stale
reading. Promoting both leaves `n_diverge=0` and the helper unused.

## Hypothesis

Both programs now agree with CRuby byte-for-byte, so both should be `expect_agree`.

## Command

Emitted, built and ran each pinned source in its own directory (emit and build
from the same path), against `ruby` 4.0.9:

```sh
W=/tmp/nix-shell.arlqqm/opencode/exp/led
for n in p25_diverge_hash_pair_is_array p25_diverge_bool_class_identity; do
  bin/spinel --target crystal prog.rb -S > prog.cr    # in $W/$n
  CRYSTAL_CACHE_DIR=$W/$n/cache crystal build --release -o prog.bin prog.cr
  ruby prog.rb > rb.out; ./prog.bin > cr.out; diff -u rb.out cr.out
done
```

## Result

Both emit, both build, both byte-identical:

- hash pair: `["[\"x\", 1]", "[\"y\", 2]"]` on both sides — the emitter answers
  the pair as a Ruby `[key, value]` Array, not Crystal's Tuple.
- bool classes: `true / :yes / true / false / true / false` on both sides —
  `TrueClass === x` / `FalseClass === x` are emitted as the EXACT `x == true` /
  `x == false` tests (old-loop iteration 553).

## Conclusion

Both cases are `expect_agree`. Promoted in place, following the file's existing
precedent (`string_index_char_closed`: "pinned as a diverge before rung #3 …
Measured agreeing 2026-10-18; promoted."), and their labels renamed to drop the
word `diverge` (`p25_hash_pair_is_array`, `p25_bool_class_identity`) so an
`[agree …]` line does not claim to be a divergence. Nothing outside the script
and STATE.md's `## NEXT` names the old labels (`grep -rn p25_diverge` over
scripts/, test/, docs/ finds the script alone). The `expect_diverge` helper and
the DIVERGE section header stay for the next known divergence.
