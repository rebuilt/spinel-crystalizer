# n301 — `recv[key] op= v` writes the value Ruby captured

Item: `test/index_opw_local_recv_root`, the real blocker of the target the two
previous rungs exposed (n297's `String#b` and n300's `map(&:size)`). The
program emits at HEAD and fails `crystal build`:

```
In prog.cr:1969:8
 1969 | p(hist(sp_str_mul(SpStr.new(("\x01\x02\x03").to_s), 4_i64), ...
Error: expected argument #1 to 'hist' to be String, not SpStr
```

`hist(rows, …)` is spelled `rows : String`; the argument is `"\x01\x02\x03".b *
4`, whose value this file emits as `sp_str_mul(...)`, an `SpStr`. The
`String | SpStr` parameter marking (`experiments/2026-12-06-index-opw-param-
marking.patch`) was measured, works, and is parked here because the same
program's THREE `a[k] op= v` sites would then build and answer WRONG.

## Two probes, before touching the source

(a) Crystal's compound index assignment, on a local the key rebinds:

```crystal
a = [1, 2, 3]
a[(a = [10, 20, 30]; 1)] += 5   # Crystal: [10, 25, 30]   Ruby: [10, 20, 30]
b = [1.0, 2.0, 3.0]
b[(b = [9.0]; 0)] += 0.5        # Crystal: [9.5]          Ruby: [1.0, 2.5, 3.0]
```

So Crystal re-reads the local's SLOT after the key: the write lands in the
container the key rebound the variable TO. Ruby applies the read-modify-write
to the VALUE it captured first.

(b) the same with a CALL receiver and a side-effecting key, to learn Crystal's
evaluation ORDER:

```crystal
def m : Array(Int64); puts "m called"; [1i64, 2i64]; end
def k : Int64;        puts "k called"; 0i64;        end
m[k] += 1             # prints "k called" then "m called"
```

Crystal evaluates the KEY before the receiver — the opposite of Ruby — but it
does evaluate each once, so a call receiver has no double-evaluation problem;
it is the ORDER and the local-slot re-read that diverge.

## Marking alone, measured (the parked patch, minus n300's `&:size` hunk)

Applied and built: the program now compiles and runs, and answers

```
[10, 25, 30, 1000]   vs Ruby  [10, 20, 30, 1000]
[1000, 999007]       vs Ruby  [1000, 999000]
3891                 vs Ruby  3890
```

three sites of one defect (`rebind_key`, `rebind_rhs`, `@h[swap] += 1`). A
BUILDFAIL→DIFF is forbidden, so the marking ships only with the fix below.

## Fix

In `cr_emit_stmt`'s `NK_IndexOperatorWriteNode` arm, for the concrete
single-index form with a LOCAL or IVAR receiver, bind both up front in Ruby's
order and spell the store out (value position answers the stored value, as
Ruby's does):

```crystal
(
  __spixr4 = a                    # Ruby: the receiver's value first
  __spixk5 = (a = [...]; 1)       # then the key
  __spixr4[__spixk5] = __spixr4[__spixk5] + 5_i64
)
```

The frozen-container check the arm already carried moves onto the temp
(`.tap { SpFrz.check(__spixr) }`), which is exactly the object Ruby checks,
and the arm's old "read is spelled twice, so only a plain variable is claimed"
restriction is gone — the read is spelled once now. A CALL receiver keeps the
existing `recv[key] op= v` spelling untouched (probe (b): no double side
effect, and a rebind of a receiver nothing names is unreachable).

The marking patch is the four pieces `experiments/2026-12-06-index-opw-param-
marking.patch` names minus the `cn_spx_size_name`/`in_spx_size` hunk, which
landed at n300: `cr_str_mul_shape_ok` + `cr_str_mul_is_spstr` (frame-bounded
by the new `CrGen.mul_spstr_depth`, the `d.with(b: d.b * 2)` cycle), the `*`
arm in `cr_value_is_spstr`, the pre-pass twin `cr_str_mul_is_spstr_scan` plus
its `b` arm in `cr_scan_is_spstr_d`, and the emission arm switched to ask
`cr_str_mul_is_spstr` so the emission and the two models can never disagree
about which `*` is the helper.

## Result

`test/index_opw_local_recv_root` BUILDFAIL→**PASS**, byte-identical to CRuby.
Manifest delta EXACTLY 16 programs (13 compound-index users, and the `*`/`b`
parameter marking), all 16 re-run through the corpus harness:

```
14 PASS / 2 BUILDFAIL      (baseline for the same 16: 13 PASS / 3 BUILDFAIL)
```

the 13 baselined PASSes held, the target is the only transition, 0 PASS
regressions, 0 new DIFF. The two held BUILDFAILs are at unrelated next seams:
`test_index_opw_local_hash_recv_root` `expected argument #1 to 'Int64#+' to be
Int64, not (Int64 | String)` (the emitted-union member dispatch), and
`test_poly_each_struct_elsewhere` `not SpValue` in the same place (the boxed
dispatch). So the marking's `*` half pays for itself only in this program, and
`test_index_opw_local_hash_recv_root` is the hash twin still waiting there.
