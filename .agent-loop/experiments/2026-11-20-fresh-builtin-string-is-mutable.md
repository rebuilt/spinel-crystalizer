# 2026-11-20 — a String the builtin just built is a MUTABLE object (phase n12)

## Item

The `setbyte` cluster the previous handoff queued: 5 programs whose SOLE
refusal obstacle names `setbyte`.

```sh
grep -l '\bsetbyte\b' test/*.rb | wc -l                                          # 38
# of those, whose ONLY distinct --whys obstacle names setbyte (measured on the
# pre-change tree; at HEAD the two landed programs no longer refuse at all):
for f in $(grep -l '\bsetbyte\b' test/*.rb); do
  w=$(SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal "$f" -S 2>&1 \
        | grep 'spinel-crystal-why:' | sed 's/.*why: //' | sort -u)
  n=$(printf '%s\n' "$w" | sed '/^$/d' | wc -l)
  [ "$n" = 1 ] && printf '%-40s %s\n' "$f" "$w"
done
```

`setbyte_nul_bytes`, `bundle_string_c`, `reader_alias_takes_handle`,
`shared_handle_arg_keeps_object`, `bundle_classd_43`.

## Hypothesis and discriminating probe

The obstacle text is the generic allowlist line
`method 'setbyte' is not in the Crystal subset` (Crystal has no `setbyte` at
all: the emitter's arm at `codegen_crystal.c:34226` needs a receiver the scan
proves mutable). The receiver is never the mystery. In every case the program
does

```ruby
s = +"\0" * 4          # or  s = "abcd" + "efgh"   or  s = [1,2].pack("C*")
s.setbyte(0, 67)       # Ruby: one fresh MUTABLE object
```

i.e. a local bound to a String **the builtin just built** (`+`, `*`,
`Array#pack`). All three calls are typed `TY_STRING`, so the emitter spells them
as a Crystal `String`, which is immutable, and every in-place mutator on the
local is then refused.

Probe (before any source change):

```sh
printf 's = "ab" + "cd"\ns.setbyte(0, 67)\np s\n' > /tmp/opencode/exp/setbyte/p1.rb
bin/spinel --target crystal /tmp/opencode/exp/setbyte/p1.rb -S
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal /tmp/opencode/exp/setbyte/p1.rb -S
```

```
spinel-crystal-why: method 'setbyte' is not in the Crystal subset
```

Verified separately, on the PRE-change tree, that **no** baselined PASS could be
lost by binding such a local as the mutable buffer: with `s = "ab" + "cd"` (and
the `*` / `pack` forms), `s.strip!`, `s << "x"`, `s.upcase!`, `s.slice!(0)` were
ALL refused then (the same generic subset line for the name, or Crystal's
immutable-`String` method for the ones that have a Crystal twin). So the change
could only turn refusals into emission.

The pre-existing `setbyte` arm's own comment (`codegen_crystal.c:34222`) gave the
reason for refusing this shape — "a definite immutable String (a literal, a `+`
result) keeps the refusal, because Ruby raises FrozenError for a literal and the
backend does not model the frozen bit". That conflated two cases: a LITERAL is
frozen (and with `# frozen_string_literal: true`, `+` too — that is
`test_bundle_classd_43`, still refused), but the object `+`, `*` and `pack`
ANSWER is a fresh heap String that Ruby mutates in place.

## Design choice — bind the LOCAL, not the VALUE

Rejected alternative: extend `cr_str_value_is_fresh` (the value model iteration
880 uses for a fresh *array*) so the call site copies. That is wrong here:
`SpStr.wrap` at the point of use would mutate a **copy**, so
`s.setbyte(0, 67); p s` would print the unmutated string — a silent divergence,
exactly what the "honest refusal beats a hidden divergence" rule forbids.
Binding the local once to `SpStr.wrap(<build>)` makes the local and every
mutator read name the same object, and the value is *fresh*, so the copy
`SpStr.wrap` makes is indistinguishable from Ruby's object.

Landed shape (`src/codegen_crystal.c`):

- `cr_call_is_fresh_str_build(g, id)` — the call is typed `TY_STRING`, carries
  no block, has exactly one argument, and is `+` (String/Strbuf + String/Strbuf),
  `*` (String/Strbuf × Int) or `pack` (array of known kind × String). An operand
  that is already the mutable handle is excluded (its emitted spelling is the
  `String | SpStr` union, which `SpStr.wrap` has no overload for), and so is any
  of `String#+`, `String#*`, `Array#pack` the program reopens
  (`cr_class_reopened_method`).
- `cr_local_write_is_fresh_str_build(g, id, val)` — the value is such a build,
  the name satisfies `cr_local_mutated_string` (some in-place mutator reads it),
  and **every** write to that name in that scope is such a build (a rebind would
  assign a Crystal String into the `SpStr` slot).
- the local-write emitter arm emits `name = SpStr.wrap(<expr>)` and registers
  the name in `g->spstr_locals`, so every mutator/dispatch arm sees it;
- `cr_scan_spstr_params` admits the same shape, so such a local handed to a
  callee widens that parameter to `String | SpStr`.

Forward declarations were needed: `cr_scan_spstr_params` (line ~4761) uses the
predicate long before its definition (~40210) and GCC 16 rejects a static
declaration that follows a non-static use.

## Result

```sh
make -j"$(nproc)" bin/spinel                                # clean
printf '%s\n' test/setbyte_nul_bytes.rb test/bundle_string_c.rb \
  test/issue_3325_poly_str_shl_store.rb \
  test/issue_3327_strbuf_push_typed_array.rb \
  test/string_splice_repeated_gc.rb > /tmp/subset.txt
bash scripts/crystal_corpus.sh /tmp/subset.txt /tmp/subset5 4
```

`PASS 2 / BUILDFAIL 3`, and the manifest delta is EXACTLY five rows
(2,300 → 2,305 emitted, 6,859 → 6,854 refused), all five previously `-`
(refused), so no baselined PASS lost its emission:

| program | before | after |
|---|---|---|
| `test_setbyte_nul_bytes` | REFUSED | **PASS** (byte-identical to live CRuby) |
| `test_bundle_string_c` | REFUSED | **PASS** (byte-identical to live CRuby) |
| `test_issue_3325_poly_str_shl_store` | REFUSED | BUILDFAIL (exposure) |
| `test_issue_3327_strbuf_push_typed_array` | REFUSED | BUILDFAIL (exposure) |
| `test_string_splice_repeated_gc` | REFUSED | BUILDFAIL (exposure) |

The other three `setbyte`-sole programs keep their named refusals
(`reader_alias_takes_handle:26`, `shared_handle_arg_keeps_object:27`,
`bundle_classd_43:15`) — see the deferred rungs below.

The rung is not `setbyte`-specific: the whole in-place family now works through
such a local, e.g. `s = "ab" + "cd"; s.strip!; s << "x"; s.upcase!; s.slice!(0);
p s` emits, builds and prints `BCDX`, byte-identical to live CRuby
(`/tmp/opencode/exp/setbyte/m1.rb`).

Exposure errors (`crystal build --release`):

```
test_issue_3325_poly_str_shl_store      expected argument #1 to 'Array(String)#push' to be String, not SpStr
test_issue_3327_strbuf_push_typed_array expected argument #1 to 'Array(String)#push' to be String, not SpStr
test_string_splice_repeated_gc          undefined method 'byte_slice?' for SpStr
```

Full gate green: `GATE: green`, agree=129 refuse=16 diverge=0, inventory clean
at 34 rows. HEAD therefore reads PASS 2,158 / DIFF 34 / EXITDIFF 2 / BUILDFAIL
111 / REFUSED 6,854.

## Deferred rungs (measured, not attempted)

1. **The fresh String travelling into an ivar slot.** `reader_alias_takes_handle`
   and `shared_handle_arg_keeps_object` build the String in a caller and hand it
   through a constructor argument (`Owner.new("\0" * 4)` → `@buf`). The
   `String | SpStr` ivar/parameter marking walks literal and reader sources, not
   a fresh builtin build, so the slot stays `String`. The unblock is to make
   `cr_scan_is_spstr_d` answer the same predicate this rung uses for the
   call-site walk's argument source.
2. **A `setbyte` on a frozen literal.** `bundle_classd_43` carries
   `# frozen_string_literal: true`, so Ruby raises `FrozenError`; the emitter has
   the frozen-String registry (iteration 916/918) but no `setbyte` arm that
   consults it. That rung answers Ruby's exact `can't modify frozen String` text.
3. **`SpStr` byte surface** (`byte_slice?`/`byteslice`) — the one-program
   exposure, cheapest next item.
4. **A container that must widen for a pushed `SpStr`** (`Array(String)#push`
   receiving the handle) — the two-program exposure; iteration 429 covers the
   opposite direction (a String pushed into an `Array(SpStr)` is wrapped).
