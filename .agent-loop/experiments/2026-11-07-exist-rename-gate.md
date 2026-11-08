# `exist?` -> `exists?` is a File/Dir/FileTest rename, not a global one (iteration 801)

## Hypothesis

`cr_translate_name` renames every `exist?` call to Crystal's `exists?`
unconditionally. Ruby's `exist?` is an ordinary method name a user module or
class may define (`module_function :exist?`), so a call on such a receiver was
emitted with a name that does not exist.

## Experiment

```
bin/spinel --target crystal test/i1035.rb -S > p.cr
crystal build --release -o p p.cr
```

Result: `undefined method 'exists?' for M:Module` at
`puts(M.exists?("found"))`, although the emitted `module M` carries
`def self.exist?` (the module-function argument form is emitted correctly).

Hand-patching the emitted call to `M.exist?` builds and the output is
byte-identical to CRuby (three lines). So the only seam is the rename.

## Change

`cr_translate_name` now returns `exists?` only when the receiver is a
`ConstantReadNode` naming `File`, `Dir` or `FileTest` and no program class of
that name defines `exist?`/`exists?`; every other receiver keeps the Ruby name.

## Measurement

- manifest delta: exactly one program (`test_i1035`);
- targeted run over all 40 test files mentioning `.exist?`:
  14 PASS / 24 REFUSED / 2 BUILDFAIL, and the only status change against the
  baseline is `test_i1035` BUILDFAIL->PASS (the File/Dir users, including the
  baselined `test_dir_methods`, are unchanged);
- `bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
  agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS with no new DIFF and no PASS regression. The gate now
counts **PASS 1,711 / BUILDFAIL 217 / REFUSED 7,197** at HEAD.
