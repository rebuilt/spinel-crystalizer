# Kernel#warn's keyword family — 5 REFUSED→PASS

Item (iteration 56 of the 2026-12-03 run): the `Kernel#warn` keyword family,
5 sole-obstacle programs refusing at `a keyword-argument hash in a positional
position`:

```
test/warn_category.rb             5 warn calls with category:
test/warning_category.rb          Warning[] / Warning[]= / Warning.warn and warn(category:)
test/warn_double_splat.rb         warn(**opts), warn("with opts", **opts), warn(**{})
test/warn_uplevel_zero.rb         warn(..., uplevel: 0) in a method and at top level
test/warn_uplevel_zero_kernel.rb  Kernel.warn(..., uplevel: 0)
```

## Hypothesis

The whole family is one call-site arm plus a small runtime model: the messages
are evaluated into temps first (a suppressed message still runs), then
`category:` gates the print through CRuby's four warning flags, `uplevel: 0`
prefixes the location the call is written at (the parser already stamps
`warn_line`/`warn_path` for the C backend), `Warning[]`/`Warning[]=` read and
write the same flags, `Warning.warn` writes its String as-is, and a forwarded
`**opts` is evaluated and ignored.

## Measurements (CRuby 4.0.9 here)

Categories and their defaults — exactly four, everything else is ArgumentError:

```
[:deprecated, false] [:experimental, true] [:performance, false]
[:strict_unused_block, false]
Warning[:"legacy_let"]  -> ArgumentError: unknown category: legacy_let
Warning["deprecated"]   -> TypeError: wrong argument type String (expected Symbol)
Warning[1]              -> TypeError: wrong argument type Integer (expected Symbol)
warn("x", category: nil) -> prints x (nil is "no category")
warn("y", bogus: 1)      -> ArgumentError: unknown keyword: :bogus
Warning.warn(42)         -> TypeError: wrong argument type Integer (expected String)
Warning.warn("z\n")      -> nil, stderr "z\n" (no newline of its own)
```

`Warning[:x] = v` answers `v`; a later read answers `v`'s TRUTHINESS
(`Warning[:experimental] = "yes"` then `Warning[:experimental]` is `true`, and
`test/warning_category.rb` asserts `["yes", true]`).

The `uplevel: 0` prefix is printed by every call WITH a message argument, even
one that renders nothing, and a call with no message prints neither:

```
warn(uplevel: 0)              -> (nothing)
warn([], uplevel: 0)          -> "file:1: warning: " with NO trailing newline
warn([[]], uplevel: 0)        -> the same
warn(nil, uplevel: 0)         -> "file:1: warning: \n"
warn("", uplevel: 0)          -> "file:1: warning: \n"
warn("a", [], uplevel: 0)     -> "file:1: warning: a\n"
warn([], "a", uplevel: 0)     -> "file:1: warning: a\n"
warn()                        -> (nothing)
warn(nil)                     -> "\n"
```

The corpus compares only stdout and exit status (`crystal_corpus.sh` checks
stderr through the `.err.expected` sidecar only when `CRYSTAL_CORPUS_STDERR=1`),
but every one of these programs has an `.err.expected`, and the emitted program
was matched against it too.

## Prototype (hand-written .cr, before touching the emitter)

`/tmp/exp/warn/proto.cr` (the `warning_category.rb` body) and
`/tmp/exp/warn/proto2.cr` (the `warn_uplevel_zero.rb` body) were compiled and
diffed against CRuby: stdout AND stderr byte-identical for both. That settled
the Crystal shapes:

- a `module SpWarning` with a `@@flags` Hash literal, a generic `aset(cat, v)`
  (answers `v`, stores `sp_warn_truthy(v)`) and `check(cat : Symbol) : Bool`
  (raises `ArgumentError.new("unknown category: #{k}")`);
- `(begin __spwmN = <msg> ... if SpWarning.check(:cat) ... end nil end)` as the
  expression form — the messages evaluate before the gate;
- `def sp_warn_at(pre : String, *msgs)` printing the prefix then
  `sp_warn_render(STDERR, m)` per message. The first version buffered into an
  `IO::Memory` and dropped the prefix when the rendering was empty; the probe
  above disproved that (Ruby prints the bare prefix for `warn([], uplevel: 0)`),
  so the buffer was dropped.
- `def s(x); x; end; opts = s({})` types the empty literal
  `Hash(SpValue, SpValue)` at the call site, so `**opts` is evaluable; an
  INLINE `warn(**{})` has no inferable Crystal type (`for empty hashes use
  '{} of KeyType => ValueType'`) and no side effect, so the empty literal is
  simply not emitted.

## Result

Manifest delta is exactly the five programs (2,821 emitted, was 2,816). All five
re-ran with their `.err.expected` sidecar: **5 REFUSED→PASS**, byte-identical to
CRuby on stdout and stderr, 0 PASS regressions over the 38-program
`Warning`/`warn` subset (the other 33 keep their verdicts: 6 PASS, 2 DIFF,
25 REFUSED). No new DIFF. Gate green.

`warn()` with no arguments also stopped emitting `sp_warn(nil)` (an empty
line Ruby never prints): it emits `nil`. No corpus program reaches that arm yet
(manifest-neutral), so it is an exactness fix, not a gain.

Counts at HEAD: **2,641 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 /
REFUSED 6,337**.
