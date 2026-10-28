# 2026-10-28 — Ruby's nil-answering `s[i..]`, and a ledger concurrency flake

Item: the endless-range String index (pack-chain step; `str_endless_range_from_zero`).

## Hypothesis / experiment

Ruby's `s[i..]` answers nil when `i` is past the end and `""` exactly at it;
Crystal's open-Range `String#[]` raises `IndexError` for `i > length`. Probe
against CRuby:

```
s = "hello"
p s[0..], s[1..], s[0...], s[9..], s[-3..]   # hell / ello / hello / nil / llo
p "héllo"[1..]                                # "éllo"
```

The old lowering crashed on the whole line (`s[(9_i64..nil)]`).

## Change

`sp_str_tail(s, i) : String?` — char-indexed (`s.size`, then `s[j, n-j]`), so a
negative start and a multibyte receiver agree with CRuby — emitted for a
nil-tolerant String read of an endless Range (`g->nil_ok`, i.e. a p/puts/print
argument or another nil-tolerant context); `.not_nil!` keeps the String type in
a nil-intolerant read. There is also an `SpStr` overload.

Probe passes byte-for-byte; manifest diff is exactly one program
(`test_string_index_multibyte_offsets`, a baselined DIFF whose FIRST line now
matches CRuby — its diff moved to the next line's `String::Builder` bounds).

## Tooling finding (important)

`scripts/crystal_difference_test.sh` is FLAKY at high parallelism on this box:

```
--jobs 24  -> FAIL (agree=58, then agree=11) with bogus "emitted Crystal does
              not compile" failures
--jobs 12  -> PASS (agree=104)
--jobs 8   -> PASS (agree=104)
```

That is what failed iteration 164's gate (and made the revert look bad): the
gate passes `--jobs "$JOBS"`, default 24 here. `JOBS=12 bash
scripts/crystal_agent_gate.sh` is green. Recorded in BLOCKERS.md; the gate
itself is unchanged (env knob, not a weakening). Probably the shared Crystal
build cache / fd pressure that `crystal_corpus.sh` documents.

## Conclusion

Landed: gate green at `JOBS=12` (build, refusal gate, manifest 7,939 / 1,371,
DIFF inventory 71, ledger agree=104). No PASS change: expected counts stay 988 /
71 / 304 / 6,570. Next pack-chain seams: `e.message` `String?`, `Errno::ENOENT`
naming, boxed-integer `to_s(16)`.
