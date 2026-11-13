# The class-value rendering of a `keyword_init: true` Struct (iteration 31)

## Question

Iteration 30's keyword Struct constructor lifted
`test/struct_keyword_init_inspect` to a BUILDFAIL whose first error is
`undefined method 'keyword_init?' for K.class`. The emitted program already
folds every other class-value render (`p K.name` -> `p("K")`). What is the
minimum set of spellings needed to make the program byte-identical to CRuby,
and is the handoff's claim that `K.to_s` also carries the suffix right?

## Orienting probe

    ruby test/struct_keyword_init_inspect.rb

CRuby (the `.expected` oracle) answers:

    1  "K"                            p K.name
    2  "K"                            p K.to_s        <-- BARE
    3  "K(keyword_init: true)"        p K.inspect
    4  K(keyword_init: true)          p K
    5  "J"  6 "J"  7 "J"  8 J         plain Struct: no suffix anywhere
    9  "DD" 10 "DD" 11 "DD" 12 DD     Data: no suffix
    13 #<struct K a=1>
    14 K(keyword_init: true)          p k.class       (inspect)
    15 "K(keyword_init: true)"        p k.class.inspect
    16 "K"                            p k.class.to_s  <-- BARE
    17 "K"                            p k.class.name  <-- BARE
    18 true                           K.keyword_init?
    19 nil                            J.keyword_init? (nil, NOT false)
    20 J
    21 "K"                            "#{K}" (to_s)

So the handoff's `p K.to_s` -> `K(keyword_init: true)` line is WRONG: Ruby's
`Struct.keyword_init?` is an inspect-only suffix. `Module#to_s`/`#name` stay
bare and interpolation uses `to_s`. Also `J.keyword_init?` is `nil`, not
`false`, and `Data.define(:a).keyword_init?` raises NoMethodError
(`undefined method 'keyword_init?' for class D`) — probed with ruby directly.

## Hand-patched emitted `.cr` (the discriminating experiment)

    bin/spinel --target crystal prog.rb -S > prog.cr
    # patch:
    #   class K: def self.keyword_init?; true; end
    #   class J: def self.keyword_init?; nil; end
    #   p("K")            -> p("K(keyword_init: true)")     (the .inspect line)
    #   p(K)              -> p(SpKwRender.new("K"))
    #   p(sp_class_of_exc(k))          -> p(SpKwRender.new("K"))
    #   p(sp_class_of_exc(k).inspect())-> p(SpKwRender.new("K").inspect())
    #   p(sp_class_of_exc(k).to_s())   -> p(SpKwRender.new("K").to_s())
    #   p(sp_class_of_exc(k).name())   -> p(SpKwRender.new("K").name())
    # where SpKwRender = struct with getter name, inspect -> "<name>(keyword_init: true)",
    # to_s -> "<name>"
    crystal build --release -o patched.bin patched.cr && ./patched.bin

Result: byte-identical to `ref.out` (`diff -u` empty). So four pieces suffice:

1. a `keyword_init?` reader on the emitted Struct class (true for a
   kw-init class, nil for a plain one; NOT on Data), inherited through the
   chain, suppressed when the program defines its own `self.keyword_init?`;
2. the `K.inspect` class-value fold appends `(keyword_init: true)`, while
   `name`/`to_s` stay bare;
3. a bare `K` as a `p`/`pp` argument renders through a class-name shim whose
   `inspect` carries the suffix (Crystal's raw class value prints the bare
   emitted name);
4. `k.class` in a render position for a receiver that traces statically to a
   `K.new(...)` site uses the same shim (the `sp_class_of_exc` runtime shim
   cannot know `keyword_init`).

`puts`/`print` stay on the old path: they call `to_s`, which is bare.

## Result

The hand patch is `IDENTICAL`; the implementation follows it. The five other
`keyword_init?` users were measured after the change.
