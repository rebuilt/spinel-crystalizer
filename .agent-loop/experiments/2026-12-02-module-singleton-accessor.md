# Module singleton accessor (`module M; class << self; attr_accessor :x; end; end`)

Iteration 6 of the 2026-12-02 run (phase n192). Item: the 9 sole-obstacle
corpus programs whose first obstacle is `class << obj` on a MODULE holding
`attr_accessor`/`attr_reader`/`attr_writer`:

  module_acc_dispatch_param_box   module_accessor_delete_chain
  module_accessor_nil_check       module_dispatch_param_widen
  module_singleton_accessor       module_singleton_accessor_poly
  module_singleton_self_accessor  module_singleton_attr_accessor
  respond_to_module_singleton_accessor

## Measured before the change

- All 9 stop at the emitter's `class << obj` refusal
  (`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/<f>.rb -S`).
- `--dump-ast` shows the node is a `SingletonClassNode` whose body is the
  `attr_accessor` CallNode; the analyzer's `desugar_singleton_attr` only rewrites
  `Foo.singleton_class.attr_accessor`, not the `class << self` spelling, so no
  scope exists for the accessor. The C backend instead synthesizes a file-scope
  poly constant `<Mod>_<accessor>` (measured in its emitted C: `sg_Cfg_adapter`).
- `--emit-types` types `<Mod>.adapter` as `poly` (dispatch "direct"), so the
  emitter already emits `Cfg.adapter()` / `Cfg.adapter=(v)` as plain calls --
  only the module body is missing.
- Ruby-source `@@x` is itself refused (`ClassVariableReadNode`), so the storage
  has to be an emitter-side model.

## Probe: Crystal module class variable (accepted)

    module Cfg
      @@adapter : SpValue = sp_box(nil)
      def self.adapter; @@adapter; end
      def self.adapter=(v); @@adapter = sp_box(v); end
    end

compiles and answers `sqlite` / `false` / `"[2, 3]"` for `puts`, `.nil?` and
`.inspect` on the stored value (`/tmp/exp/modacc/p1.cr`). A reopened module
re-declares the class variable without error (`p3.cr`), so a module declared in
two places emits its slot once (only one `class << self` body).

## What was landed

1. `cr_scan_module_accessors` pre-pass (after the parent map, before any body)
   registers `(module class index, accessor name)` for every `class << self`
   body of a MODULE with literal `attr_*` names. It refuses the whole rung when
   a name is not a plain identifier, when a program class method of that name
   already exists (a second `def self.x`), or when ANY read of the accessor is
   not a shape the boxed slot answers (`cr_modacc_read_shape_ok`: an argument,
   a stand-alone statement, or the receiver of `nil?`/`to_s`/`inspect`/`class`/
   `hash`/`object_id`/`equal?`/`eql?`/`is_a?`/`kind_of?`/`instance_of?`/`to_i`/
   `to_f`/`+`/`-`/`*`/`/`). That gate is what keeps the five programs that call
   a method on the stored module value (`.answer`, `.delete`, `.fetch`,
   `.update`, `.name`, `.tag`) at today's named refusal instead of turning them
   into BUILDFAIL exposures: the class-VALUE model is what they need.
2. `cr_emit_modacc` writes the class variable and the `def self.x` / `def self.x=`
   pair (the writer boxes through `sp_box`, so any Ruby value fits).
3. `cr_recv_is_modacc` recognises the read (`<Mod>.x`, or `self.x` inside the
   module's own class method) and is wired into `cr_node_is_spvalue` (arithmetic,
   truthiness, boundary boxing) and the `sp_nil?` arm (`x.nil?` on the boxed
   slot; Crystal's `Nil`/`Object#nil?` cannot answer the boxed nil).

## Measurement

- Whole-corpus emission manifest delta: exactly the 4 programs whose reads are
  all in the allowed shapes -- `test_module_accessor_nil_check`,
  `test_respond_to_module_singleton_accessor`,
  `test_module_singleton_attr_accessor`, `test_module_singleton_self_accessor`.
  The other five of the nine keep an unchanged (refused) emission.
- `scripts/crystal_corpus.sh` over all 154 corpus programs whose source contains
  `class << self`: baseline 4 PASS / 150 REFUSED, after 8 PASS / 146 REFUSED --
  exactly four REFUSED→PASS, **0 regressions, 0 other moves**.
- The four programs run byte-identical to CRuby (`diff` empty) after
  `crystal build --release`.
- `bash scripts/crystal_agent_gate.sh`: green (agree=177 refuse=18 diverge=0,
  inventory clean at 34 rows).

## Conclusion

+4 PASS (`2,461` → `2,465` expected). The remaining five need the class-VALUE
model (a runtime dispatch on a stored module/class value), not another gate;
they stay parked in `BLOCKERS.md` under the module accessor entry.
