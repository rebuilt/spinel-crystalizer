# n185 — `String.new(content?, capacity:, encoding:)`: the two keyword hints

## Item (from the n184 handoff)

`test/string_new_capacity.rb` refuses only on the keyword hash at lines 5, 9,
19 and 27 (`a keyword-argument hash in a positional position`).

## Measurements before any source change

CRuby 4.0.9 output for the program (the oracle):

```
"x"
""
"y"
""
"abc"
"hello"
```

With the keyword arguments stripped textually (`sed`, a scratch copy under
`/tmp/exp/n185/stripped.rb`), the emitted program builds and prints exactly
those six lines — so the mutable-String part (`s = String.new("ab"); s << "c"`)
already works, and the keyword hash is the only obstacle.

Form of the refusal: `SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal
test/string_new_capacity.rb -S` answers

```
spinel: .../test/string_new_capacity.rb:5: a keyword-argument hash in a positional position (4 total outside the subset)
```

i.e. the keyword hash arrives as one more POSITIONAL argument in `argv`, so
`String.new("x", capacity: 100)` is `argc == 2` with `argv[1]` a
`NK_KeywordHashNode`, and `String.new(capacity: 50)` is `argc == 1` with
`argv[0]` the hash.

## Design

Ruby evaluates every argument of `String.new` and then ignores `capacity:`
entirely and accepts `encoding:` as the encoding of the fresh buffer. The
backend's String is UTF-8 and `SpStr.new(str)` copies, so:

* `capacity:` is the identity for a SIDE-EFFECT-FREE value (a literal or a
  read), which is what `cr_node_is_pure_read` proves; any other value keeps the
  named refusal (the alternative is a sequence that evaluates it, which no
  corpus program needs).
* `encoding:` is accepted only for a literal naming UTF-8, reusing
  `cr_enc_utf8_literal` (the n181 rule).

Every element of the trailing hash must be an `AssocNode` with a literal Symbol
key named `capacity` or `encoding`, at most once each; a `**opts` element, a
computed key, a duplicate or any other key keeps the named refusal. The content
keeps the existing arm's type gate (`TY_STRING`/`TY_STRBUF`), so a non-String
content (Ruby: `TypeError`) is not silently coerced.

The emission is the existing spelling: `SpStr.new(<content>)`, or
`SpStr.new("")` when the content is absent.

`cr_scan_is_spstr` (via `cr_scan_is_spstr_d`'s `String.new` arm) must also
answer the keyword shapes so `s = String.new("ab", capacity: 8)` is a mutable
handle at the `<<`.

## Exact diff

New helper beside `cr_kw_one`/`cr_enc_utf8_literal` (after
`cr_enc_utf8_literal`, ~src/codegen_crystal.c:30328):

```c
/* `String.new(str?, capacity: n, encoding: "<utf8>")`: Ruby evaluates every
   argument, then ignores `capacity:` (a sizing hint) and takes `encoding:` as
   the buffer's encoding -- which is the backend's own UTF-8. So both keywords
   are the identity when their values are side-effect-free (a computed value
   would have to be evaluated, so it keeps the named refusal) and `encoding:`
   names UTF-8. Every element must be one of those two literal-Symbol keys, at
   most once each: a `**opts`, a computed key or any other key answers 0. */
static int cr_str_new_kw_hints(CrGen *g, int kw) {
  if (kw < 0 || nt_kind(g->nt, kw) != NK_KeywordHashNode) return 0;
  int n = 0;
  const int *els = nt_arr(g->nt, kw, "elements", &n);
  if (n < 1 || !els) return 0;
  int cap = -1, enc = -1;
  for (int i = 0; i < n; i++) {
    if (els[i] < 0 || nt_kind(g->nt, els[i]) != NK_AssocNode) return 0;
    int key = nt_ref(g->nt, els[i], "key");
    int val = nt_ref(g->nt, els[i], "value");
    if (key < 0 || val < 0 || nt_kind(g->nt, key) != NK_SymbolNode) return 0;
    const char *ks = nt_str(g->nt, key, "value");
    if (!ks) return 0;
    if (sp_streq(ks, "capacity")) {
      if (cap >= 0) return 0;
      cap = val;
    } else if (sp_streq(ks, "encoding")) {
      if (enc >= 0) return 0;
      enc = val;
    } else {
      return 0;
    }
  }
  if (cap < 0 && enc < 0) return 0;
  if (cap >= 0 && !cr_node_is_pure_read(g, cap)) return 0;
  if (enc >= 0 && !cr_enc_utf8_literal(g, enc)) return 0;
  return 1;
}
```

New arm BEFORE the existing zero-argument `String.new` arm
(~src/codegen_crystal.c:44286):

```c
  /* Ruby's String.new(content, capacity:, encoding:) answers a fresh MUTABLE
     copy of the content; both keywords are hints (capacity is unobservable,
     encoding: names the backend's own UTF-8), so the positional content is
     emitted exactly as the keyword-less form and the hints are dropped. */
  if (recv >= 0 && block < 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "",
               "String") &&
      comp_class_index(g->c, "String") < 0) {
    int sc = -1, skw = -1, sok = 1;
    if (argc == 1 && nt_kind(g->nt, argv[0]) == NK_KeywordHashNode)
      skw = argv[0];
    else if (argc == 1)
      sc = argv[0];
    else if (argc == 2 && nt_kind(g->nt, argv[1]) == NK_KeywordHashNode) {
      sc = argv[0];
      skw = argv[1];
    }
    if (sc < 0 && skw < 0) sok = 0;
    if (sok && (argc > 2 ||
                (sc >= 0 && comp_ntype(g->c, sc) != TY_STRING &&
                 comp_ntype(g->c, sc) != TY_STRBUF)))
      sok = 0;
    if (sok && skw >= 0 && cr_str_new_kw_hints(g, skw)) {
      if (sc >= 0) {
        buf_puts(b, "SpStr.new(");
        cr_emit_expr(g, sc, b);
        buf_puts(b, ")");
      } else {
        buf_puts(b, "SpStr.new(\"\")");
      }
      return 1;
    }
  }
```

`cr_scan_is_spstr_d`'s `String.new` arm gains the keyword shapes:

```c
        if (argc == 1 &&
            (comp_ntype(g->c, argv[0]) == TY_STRING ||
             comp_ntype(g->c, argv[0]) == TY_STRBUF)) return 1;
        if (argc == 1 && cr_str_new_kw_hints(g, argv[0])) return 1;
        if (argc == 2 && cr_str_new_kw_hints(g, argv[1])) return 1;
```

## Result

See the phase entry in docs/internals/crystal-backend.md and the commit message
(measured manifest delta, subset run, gate result).

## Measured result

Manifest delta is exactly **1 program** (2,598 → 2,599 emitted / 6,561 → 6,560
refused of 9,159) — `test_string_new_capacity`, REFUSED→**PASS** byte-identical
to CRuby 4.0.9 (all six lines; `s = SpStr.new("ab")` then `sp_mut_shovel(s,
"c")` answers "abc"). A 97-program `String.new` subset reports PASS 27 /
BUILDFAIL 2 / REFUSED 68 with exactly two REFUSED→PASS rows: the target and
`test_byref_param_rebound_fresh_handed_on` (an n184-era gain the adopted
baseline predates — its emission is untouched here). 0 regressions, 0 new DIFF.

Refusal probes that stay refused (each measured against CRuby 4.0.9 first):

- `capacity: "4"`, `capacity: nil`, `capacity: true` — Ruby converts with
  `to_int`, so these are a TypeError; the arm only accepts a statically numeric,
  side-effect-free value and keeps the named refusal.
- `encoding: :utf8` — Ruby converts with `to_str`, so a Symbol is a TypeError;
  the arm requires a StringNode literal naming UTF-8 (`:utf8` is rejected even
  though `cr_enc_utf8_literal` alone would accept a Symbol).
- `encoding: "ISO-8859-1"` — accepted by Ruby but the value's encoding (and thus
  `p`'s escaping for non-ASCII bytes) is not modelled, so it keeps the refusal.
- a `foo:` key, a duplicate key, an `**opts` element — named refusal.

Latent divergence closed in the same arm (measured, zero corpus emission
change): `String.new(4)` emitted Crystal's `String.new(4_i64)` (a capacity
constructor) and printed "" where Ruby raises `TypeError: no implicit
conversion of Integer into String`. A definite Integer positional content now
emits the raise; `puts "before"; String.new(4); puts "after"` prints `before`
and exits 1 in both languages.

Gate green (build, refusal, manifest, inventory, difference ledger
`agree=175 refuse=18 diverge=0`; new case `string_new_capacity_and_encoding_hints`).
`crystal_status.sh --check` PASS.
