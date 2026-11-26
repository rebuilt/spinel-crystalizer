# 2026-11-25 — a mixed union receiver and Crystal's per-member overload dispatch (iteration 84)

## What the frontier actually looked like at HEAD

The handoff's Item A (`<=>` with a union operand, three BUILDFAIL rows) was
re-measured before anything was written, exactly as the standing rule requires
(an adopted run's BUILDFAIL row can be a stale cached verdict):

```sh
for t in hash_sort_by_key_rooted issue_2876 multi_assign_ivar_type; do
  bin/spinel --target crystal test/$t.rb -S > /tmp/exp/$t.cr
  crystal build --release -o /tmp/exp/$t.bin /tmp/exp/$t.cr
  diff -u <(ruby test/$t.rb) <(/tmp/exp/$t.bin)
done
```

All three BUILD **and** answer byte-identical to CRuby: already credited as PASS
by phases n104/n107, the run's rows are stale. The fourth program in that
cluster, `test_step_boxed_nil_limit_endless`, still fails to build and stays
parked (it is the endless-`step` + `sp_each_slice_enum` TIMEOUT hazard).

Item B of the handoff (`Hash#default(v)` setter) is likewise stale:
`test_hash_default_proc_key` builds and passes at HEAD.

So the whole frontier was rebuilt from HEAD, not from the ledger. All 103
BUILDFAIL programs of run `20261125-153319` were re-emitted and built:

```sh
awk '$1=="BUILDFAIL"{print $2}' $D/results.txt | sed 's/^test_//; s/$/.rb/' > bf.txt   # 103
cat bf.txt | xargs -P$(nproc) -I@@ sh -c 'spinel --target crystal test/@@ -S > emit/@@.cr 2>logs/@@.emit'
cat names.txt | xargs -P$(nproc) -I@@ sh -c 'crystal build --no-color -o /dev/null emit/@@.cr > logs/@@.build 2>&1'
```

Result: **8 build at HEAD** (all eight answer byte-identical to CRuby — stale
verdicts, nothing to do) and **95 build errors, every single one a singleton**:
the largest first-error cluster is one program. The unit of work is therefore a
rung one program at a time, chosen by how small the program is:

```
5  string_boxed_local_iterator_element   sp_mut_insert given (Int64 | SpStr)
6  poly_write_nilable_int_io_converted   IO::FileDescriptor#write given Int64
7  map_bang_fresh_receiver               sp_match_p argument #2 union
7  ruby_version_value                    deliberate oracle drift (iteration 782)
7  scan_subject_yield_in_block           parked
```

## The discriminating question

`test/string_boxed_local_iterator_element.rb` is five statements:

```ruby
k = ARGV.size
s = [+"xy", 1][k]            # Int64 | SpStr
[s].each { |e| e.insert(0, "<") }
[s].map  { |e| e.concat(">") }
p s
```

Its one build error is

```
Error: expected argument #1 to 'sp_mut_insert' to be (SpStr | String) or SpStr,
       not (Int64 | SpStr)
```

`sp_mut_insert` has a `SpStr` arm and a `String | SpStr` arm. The question the
whole rung turns on: **when an argument is a union, does Crystal pick ONE
overload for the whole union, or does it dispatch per member?** If the former,
an untyped catch-all arm would swallow the SpStr member too and silently stop
mutating — a hidden divergence. If the latter, an untyped arm that raises is
exactly Ruby (that member has no `insert`).

Probe (`/tmp/opencode/exp/n114/ov2.rb`):

```crystal
def g(x : Int64) : String; "int64"; end
def g(x : String) : String; "string"; end
def g(x) : String; "any #{x.class}"; end
[1_i64, "a", nil].each { |v| p g(v) }
```

```
"int64"
"string"
"any Nil"
```

Per member, most-specific-first. Crystal already splits the union at run time;
the error is simply that the `Int64` member had NO arm. The same shape already
ships for `sp_mut_prepend` (three arms, the third untyped and raising), which is
the precedent. A statically `SpStr` or `String | SpStr` receiver keeps its own
more specific arm, so nothing that compiles today changes arm.

## Hand-patch measurement

Appended the third arm to the emitted file and built and ran it:

```sh
crystal build -o q.bin q.cr && diff -u <(ruby test/string_boxed_local_iterator_element.rb) ./q.bin
```

Byte-identical, `"<xy>"` — one arm, no other seam in the program.

## Landed result

The arm went into the `uses_mut_insert` prelude block (with
`cr_prelude_recv_name_def` so the message names the receiver; `NoMethodError` is
already declared for that flag). Manifest delta is exactly the 8 programs that
emit `sp_mut_insert`; all 8 re-run through the corpus harness:

```
PASS  8 / 8     (target BUILDFAIL→PASS, seven baselined PASSes held)
```

0 PASS regressions, 0 new DIFF, 0 exposures. The `Int64` member's raise text is
not corpus-exercised (no program rescues and prints it), so it reuses the
shared `sp_nmethod_recv_name` rendering rather than a measured one.
