# 2026-11-25 — the shared-body index read (phase n104)

## Question

n103 refused the boxed `Hash.new(d)` carrier for ANY program that index-reads a
method parameter (`cr_index_reads_param`), because a def body is emitted ONCE and
Crystal instantiates it per call site: one text has to answer Ruby's default for
`lookup(h, "missing")` and nil for `lookup(e, "nope")`. Is there one read spelling
that does both, and what does it cost the programs that already PASS?

## Probe 1 — reproduce the raise, unchanged emission

Bypassed the veto only (`if (!boxed) return 0;`), rebuilt, emitted
`test/poly_aref_hash_default.rb`:

    def lookup(recv, key)
      recv[key]
    end
    h : Hash(String, String) = sp_hash_dflt(Hash(String, String).new, "")
    s : Hash(Symbol, SpValue) = sp_hash_dflt(Hash(Symbol, SpValue).new, sp_box("none"))
    e = { "k" => 1_i64 }
    p(lookup(e, "k"), lookup(e, "nope"))

`crystal build --release` clean; the run printed CRuby's first nine lines and died:

    Unhandled exception: Missing hash key: "nope" (KeyError)
      from .../hash.cr:1202:9 in 'lookup'

So the `Hash.new(d)` instantiations were ALREADY right (n102's reopen installs
`@block`, so Crystal's own `[]` answers the default). The single divergence is the
hash WITHOUT a default: Crystal raises, Ruby answers nil.

Conclusion: this is not a "default" problem, it is Ruby's `Hash#[]` —
"the default, whatever it is (nil if the hash has none)" — and one spelling covers
both.

## Probe 2 — the hand-patched read, both targets

Hand-edited the two emitted `.cr` files, adding

    def sp_ix_dflt(h : Hash(K, V), k) forall K, V
      h.has_key?(k) ? h[k] : h.default
    end
    def sp_ix_dflt(x, k)
      x[k]
    end

and rewriting the two shared bodies (`lookup`, `plain`, `show`) to call it:

| program | build | vs CRuby |
|---|---|---|
| `test_poly_aref_hash_default` | ok | byte-identical (16 lines) |
| `test_sym_hash_default_through_poly_receiver` | ok | byte-identical (3 lines) |

The generic `x[k]` arm is what the body spelled before, so an Array, a String or a
user class (`Row#[]`, `Bag#[]`) answers exactly as it did; a `Hash(K, V)` is the
only type the first overload claims, and `SpDefaultHash` (the `Hash.new { }`
wrapper) is not a `Hash(K, V)` so it keeps its own block-running `[]`.

## Probe 3 — how wide may the gate be?

The read arm must not move a baselined PASS's emission. Three candidate gates for
"this read is a shared-body read":

1. receiver is a def parameter, index is not a Range — the plain rule.
2. (1) + the receiver's analyzer type is TY_POLY/TY_UNKNOWN — the class really is
   undecidable, which is when the emitter has nothing better to spell.
3. (2) + `cr_program_has_dflt_hash` — the program builds a defaulted hash at all
   (`Hash.new(1 arg)`, or a `default`/`default=` call).

(3) is what landed: the manifest delta is **exactly the two targets** (2,421 →
2,423 emitted), so no other program's emitted text moves at all and no baselined
PASS can be affected by construction. (1) or (2) alone would re-emit every
poly-parameter index read in the corpus to chase one divergence; the reopen's
`default` reader is also only guaranteed present when the program built a defaulted
hash (the arm sets `uses_ix_dflt`, which now also triggers the reopen, so the
helper never names a method that is not emitted).

## Probe 4 — the `[]=` half of the veto stays

`cr_index_reads_param` checked `[]` AND `[]=`. A store cannot be fixed the same
way: the carrier's value slot is `SpValue` and the shared body's one text stores
the CONCRETE value (the emitter boxes only for a local the wedge registered by
name). Boxing unconditionally would break the concrete instantiation. The scan is
therefore narrowed to `[]=` (`cr_param_iwrite`) and the carrier veto kept for it.

## Measurement

* The two targets through the repo harness: **2 PASS**, byte-identical.
* The 153 `Hash.new`-mentioning programs, old binary vs new (committed baseline
  `20261125-054408`): 17 PASS / 9 BUILDFAIL / 127 REFUSED, and every move is
  already accounted for — 6 gains (n102's `test_sub_hash_default`,
  `test_lrama_features`, n103's `test_sub_hash_default_interp`,
  `test_sym_int_hash_missing_key_nil`, and this rung's two), 8 REFUSED→BUILDFAIL
  exposures n102/n103 recorded. **0 PASS regressions, 0 new DIFF, 0 new EXITDIFF.**
* Full gate green: refusal gate, manifest (delta exactly 2 lines), inventory
  33 rows, difference ledger agree=132 refuse=17 diverge=0.

## Conclusion

Land (3). The read spelling is Ruby's `Hash#[]`, so it is a latent-divergence fix
for every shared body that index-reads a parameter of a program with a defaulted
hash, not a guess; the store veto keeps n103's honesty where no single text exists.
