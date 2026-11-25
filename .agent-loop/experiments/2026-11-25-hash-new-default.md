# 2026-11-25 (iteration 72) — `Hash.new(default)`: the pin is easy, the ANSWER of a missing key is the rung

## Hypothesis

`cr_missing_method` refuses every one-argument `Hash.new(d)` with
"Hash.new(default) in value position (Crystal cannot infer the key type; only a
first-binding local is pinned concretely)", and 17 sole-obstacle programs
(`/tmp/exp/n61/sole1.tsv`) name that refusal as their only obstacle, all
baselined REFUSED. The hypothesis: the refusal arm over-refuses — it rejects
`argc == 1` unconditionally, even where the ANALYZER has already decided the key
kind from the program's own stores, so claiming the concrete, nameable cases
turns some of the 17 into PASS.

## Census (17 programs, `/tmp/exp/inc72/`)

All 17 emit ZERO bytes at HEAD and print that one obstacle (`unsupported=1`).
Three shapes: a literal default (`Hash.new(0)`, `Hash.new("?")`), a BLOCK
default (`Hash.new { |h, k| h[k] = m }`), and the `default_proc` introspection
rows (`test_hash_new_default_proc`, `test_hash_default_proc_key`).

Why the refusal text is wrong about the LOCAL case (debug print in the decl
wedge, gated by `CR_DBG_HND`, since removed):

    HND counts lt=24 hnew=1 hdef=6 hblock=-1     # test_issue_2876's `counts`

`lt=24` is `TY_STR_INT_HASH`: the analyzer DOES back-propagate the key type onto
the LOCAL of `counts = Hash.new(0)`. But the CALL node itself stays unresolved:

    ARM id=3 callty=0 dfty=3                     # TY_UNKNOWN call, TY_INT default

so the expression-position arm cannot see the fact the declaration has. That
asymmetry is why the claim lives at two sites (the decl wedge asks the local's
type, the expression arm asks the call's own type).

## Crystal semantics, probed (`/tmp/exp/inc72/sem.cr`)

* `Hash(String, Int64).new(0_i64)` — positional. Crystal has no `default:`
  keyword argument for `Hash.new`.
* Crystal has NO `default` reader at all, and `Hash#[]?` BYPASSES the default
  (answers nil) while `Hash#[]` runs it.
* A defaulted hash's `inspect` renders the pairs exactly as Ruby's does — the
  default is invisible to `p`, so no rendering work is needed.

## Spelling decision

`sp_hash_dflt(Hash(K, V).new, <default>)` — construction hands the default to
n911's gated Hash reopen `sp_default=`, which stores it AND installs the constant
block, so a missing key AND `#default` both answer it. The positional
`Hash(K, V).new(d)` was rejected: with it, `h.default` answers nil through the
reopen's reader (Crystal has none of its own), i.e. the run-time default is the
only spelling where Ruby's `#default` face and `h[missing]` agree. The pre-existing
`wedge_ok`/`TY_UNKNOWN` path keeps its positional spelling untouched — those
programs are baselined.

Claim gate (`cr_hash_dflt_claim`, above `cr_map_type`): the given analyzer type
spells `Hash(`…, contains no `SpValue` (the boxed carrier's key protocol is the
parked model), its value type is exactly the default's own type (`strrchr(',')`
+ compare to the closing paren), and the program reads neither `default_proc`
nor `to_proc` (the Proc faces stay unmodelled). A first version compared
`hs.p[hl - dl - 2] == ','` and claimed NOTHING, because the spelling is
`", "` — comma SPACE: the comma is one further back. That bug is why the first
measurement below saw 12 of 17 still refused.

## Measurement 1 — the claim alone, over the whole family

Not the 17 but every program that mentions `Hash.new` (153 of 9,159; baseline
11 PASS / 1 BUILDFAIL / 141 REFUSED), through the corpus harness at JOBS 22:

    PASS 11 (all held)   BUILDFAIL 5 (+4)   DIFF 2 (+2)   REFUSED 135 (-6)

ZERO PASS and TWO NEW DIFFs. Both DIFFs were the rung's own incompleteness, not
an unrelated seam:

1. `test_lrama_features` line 83 `puts counter["z"]  # 0 (default)` printed
   BLANK: the missing-key read is emitted as the nil-answering `[]?` (Ruby's
   nil-for-a-miss spelling), which bypasses Crystal's default.
2. `test_sub_hash_default`: `"hello".sub(/l/, h)` with `h = Hash.new("?")`
   printed `"hello"` where CRuby prints `"he?lo"` — `sp_gsub_hash` (n842)
   substitutes `""` for a key the hash does not have, which is Ruby's rule ONLY
   for a hash with no default.

Landing that would have been two hidden divergences for nothing.

## The two pieces that make the default ANSWER

1. `cr_scan_default_hash_locals` (a pre-pass beside `cr_scan_fill_boxing`): every
   local a `Hash.new(d)` binds joins `default_hashes`, the NAME-keyed set whose
   index read is `[]` rather than `[]?`. Name-keyed, exactly like the block-default
   rule beside it, because the read site sees only the name — so it covers the
   declaration, a conditional arm and a method's return alike. `x = Hash.new(d)`
   covers the `wedge_ok`/`TY_UNKNOWN` positional path too, where `[]` is equally
   the Ruby-faithful read.
2. `sp_gsub_hash`'s miss arm became `h.has_key?(key) ? h[key] : h.default`, and
   a nil answer still prints `""` — Ruby's exact rule (`rb_hash_aref` gives nil
   for a hash with no default, and `sub` converts that to `""`). The Hash reopen
   is therefore emitted for `uses_gsub_hash` as well, since the reader lives there.

## Measurement 2 — same 153 programs

    PASS 13 (+2)   BUILDFAIL 5 (+4)   DIFF 0   REFUSED 135 (-6)

    REFUSED->PASS       test_lrama_features
    REFUSED->PASS       test_sub_hash_default
    REFUSED->BUILDFAIL  test_hash_sort_by_key_rooted   Int64#> (Int64 | String)
    REFUSED->BUILDFAIL  test_issue_2876                Int64#> (Int64 | String)
    REFUSED->BUILDFAIL  test_index_opw_local_hash_recv_root  Int64#+ (Int64 | String)
    REFUSED->BUILDFAIL  test_string_conformance_wave2  can't cast Nil to Int

11 baselined PASSes hold, 0 DIFF. Each exposure is a mixed-union compare (the
parked emitted-union-member dispatch) or an unrelated cast — not this rung.

## Manifest delta and its re-run

`crystal_emission_manifest.sh generate`: 2,408 -> 2,415 emitted, exactly 10
programs changed. All 10 re-run through the harness:

    PASS->PASS  test_gsub_with_hash_replacement, test_poly_gsub_str_str_hash,
                test_regexp_sub_gsub_realloc, test_sub_gsub_hash_any_values
    (the four are `uses_gsub_hash` re-emissions: they gained the Hash reopen)
    REFUSED->PASS, REFUSED->BUILDFAIL as above.

No other program's emission changed, so no other verdict can move.

## Still refused, on purpose

`default_proc`/`to_proc` readers (`test_hash_new_default_proc`,
`test_hash_default_proc_key`); a hash the analyzer left poly (K has no source —
`test_sym_int_hash_missing_key_nil`'s `c = Hash.new(0)` is only ever READ, so no
key kind is decidable); a default whose type disagrees with V; `Hash.new` with no
argument; and a value-position default whose use needs the parked boxed-hash model.
