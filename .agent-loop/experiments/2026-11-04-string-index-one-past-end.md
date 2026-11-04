# String#[Integer] at index == length answers nil, not ""

Iteration 614 (2026-11-04), M3 item: the DIFF row
`test_string_index_multibyte_offsets` (family `string-faces`).

## Hypothesis

Ruby's one-character String read `s[i]` answers a one-character String and
`nil` exactly at `i == s.length` (and past it). The emitter's `sp_str_at`
helper spells the read as Crystal's two-argument slice `s[i, 1]?`, which
answers the empty string at that one boundary. If that is the only difference,
a one-line boundary guard closes the row.

## Commands and probes

```
bin/spinel --target crystal test/string_index_multibyte_offsets.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/string_index_multibyte_offsets.rb > ref.out; diff -u ref.out got.out
```

The diff was 9 lines, every one the same token change: Crystal printed `""`
where CRuby printed `nil` (the `s[len]` position of each of the eight test
strings plus the long-string loop). All other positions, slices, negative
indices, NULs and multibyte characters already agreed.

Probed the exact boundary in CRuby:

```
ruby -e 'p "abc"[3], "abc"[3,1], "abc"[4,1], "abc"[-4,1], ""[0], ""[0,1]'
# nil, "", nil, nil, nil, ""
```

So the fix is `return nil if i == s.size` before the `s[i, 1]?` shape, and
only for the integer arm; the Range/String/Regex arms are unchanged.

Hand-patching the emitted helper with that guard made the whole program
byte-identical to CRuby (`diff -q` clean, exit 0).

## Conclusion

Implemented as a GATED helper (`sp_str_at_exact`, appended only when a
single-index String read is emitted) rather than editing the shared runtime
text, so the manifest delta stays reviewable: 18 programs, all HASH-only
changes (no status flips). A targeted corpus run over exactly those 18
programs gives 15 PASS / 1 DIFF / 2 BUILDFAIL against 14 PASS / 2 DIFF / 2
BUILDFAIL before: the target **DIFF→PASS** and `test_str_index_cmp_multibyte`
stays DIFF (a different multibyte comparison seam), **0 regressions**.

Ledger note: the adoption corpus still carries the target's DIFF, so its
inventory row stays until the next full-run adoption removes it.
