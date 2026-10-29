# 2026-10-29 — user globals: one class property each (+5 PASS)

## Model

Ruby globals become one **class property per global** in an emitted module,
typed from the analyzer:

```crystal
module SpGlob
  @@count : Int64? = nil
  def self.count : Int64?
    @@count
  end
  def self.count=(v : Int64?)
    @@count = v
  end
end
```

- a concrete analyzer type gives `T?` (Ruby's unset global is nil) and the read
  site appends `.not_nil!` where the surrounding use is not nil-tolerant — the
  same rule `$!` already uses;
- a poly type gives `SpValue` (initialised to the boxed nil) and writes box;
- only **spellable** names are claimed (`$name` with an identifier after the
  `$`); `$_`, `$1..$9`, `$-w` and punctuation globals stay refused;
- `$!` keeps its special slot and its read-only refusal.

A whole-tree pre-pass (`cr_scan_globals`, mirroring `cr_mentions_last_error`)
collects the names and their first concrete type; `module SpGlob` is emitted
only when the program mentions one.

## Measured

| shape | result |
|---|---|
| reads, writes, `||=` for a concrete global | landed |
| `$x op= v` as a **statement** | landed |
| `$x op= v` as a **method tail** | **refused**: emitting it made `test_gvar_opassign_value` answer 10 where Ruby says 8 (the tail/return path needs its own investigation) |
| `$x &&= v`, poly op-assign | refused by name |

The 180 programs that mention a global: **5 PASS / 4 BUILDFAIL / 171 REFUSED,
0 DIFF** (`case_value_untaken_arm_effects`, `exc_frame_early_return_pops`,
`map_recv_emitted_once`, `nil_typed_equality`, `puts_array_call_once`). The four
baselined-PASS programs that mention a `$global` all still PASS.

Two honesty canaries asserted the old blanket refusal
(`scripts/crystal_difference_test.sh`: `p $x` must be refused). They now assert
a shape that is still outside the subset — `$x &&= 1` ("an assignment to the
global variable '$x'") — which is a capability update, not a weakening.

Expected adopted-relative counts: **PASS 1,052**, DIFF 71, BUILDFAIL 319,
REFUSED 6,497.
