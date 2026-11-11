# A class name has no length limit, but the emitted buffer did (2026-11-10, iteration 15 / 896)

## Item

`test_long_class_name_methods` (baseline BUILDFAIL): a 300-byte class and a
700-byte class, reached through their class methods.

## Measured failure

```sh
bin/spinel --target crystal test/long_class_name_methods.rb -S > /tmp/x/lc.cr
awk 'length($0)>300 {print NR": "length($0)}' /tmp/x/lc.cr
```

Before the fix the emitted file named the 700-byte class three different ways:

| site | emitted name length | buffer |
|---|---|---|
| `class …` declaration | 511 | `char cb[512]` in `cr_emit_class` |
| `def sp_box(v : …)` parameter | 255 | `char cbuf[256]` at the box-helper site |
| `p(Longer…)` use sites | 700 | constant-path read (no local buffer) |

So the declaration and the helper spelled a truncated constant that no use site
names: `crystal build` fails with `undefined constant Longerbbbb…`.

## Change

- `CR_CLASSNAME_CAP` (1,024 bytes) replaces every fixed buffer that receives an
  emitted class name — 47 declarations plus the parent/box-helper ones (49
  total). 1,024 is ~14x the longest corpus class name (this program's 700); the
  runner-up is 64 bytes.
- `cr_emitted_class_name`, `cr_class_type_name` and the chain walk now set a
  `cr_cn_overflow` flag when they cannot hold the whole name (including a chain
  deeper than the fixed 16-entry walk), and `cr_emit_class` refuses the class BY
  NAME ("a class name longer than the backend's 1023-byte class-name cap")
  rather than truncate it.

## Result

```sh
crystal build --release -o /tmp/x/lc.bin /tmp/x/lc.cr   # ok
ruby test/long_class_name_methods.rb > ref;  ./lc.bin > got;  diff ref got  # identical
```

Ruby's answers are `7`, `21`, `8`; the emitted program prints exactly those.

Manifest delta is exactly one program (`test_long_class_name_methods`); the
emitted spelling of every other program is unchanged. A 5-program subset
(`test_long_class_name_methods`, `test_long_class_name_poly_attr_write`,
`test_long_ivar_names`, `test_compact_class_path_namespace`,
`test_class_spaceship`) reports 3 PASS / 2 REFUSED with the two refusals at
their baselined status, i.e. `test_long_class_name_methods` BUILDFAIL→PASS and
0 regressions. `scripts/crystal_agent_gate.sh` green.
