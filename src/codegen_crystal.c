/* Crystal proof-of-concept backend for Spinel.
 *
 * A second code generator that reads the SAME in-memory analysis the C backend
 * uses (the Compiler produced by analyze_program over the NodeTable) and emits
 * Crystal source instead of C. It exists to answer one question: does the
 * whole-program type inference carry enough information for a non-C target, and
 * do Ruby's block/control-flow semantics in Spinel's supported subset survive
 * translation to Crystal's block model?
 *
 * It deliberately covers only a small, concrete subset (literals, locals,
 * arithmetic/comparison, if/while, def, classes with ivars + accessors,
 * Array/Hash/String, and each/map/select/sum/times blocks). Anything outside
 * the subset is counted as an "unsupported" metric rather than translated, so
 * the corpus run measures how much of a real program falls in the gap.
 *
 * The C backend's emitter (codegen*.c) is intentionally NOT reused: its helpers
 * are fused to the sp_* runtime ABI (sp_RbVal boxing, SP_GC_ROOT, GNU statement
 * expressions, cls_id switches). Reusing them would prove nothing about the
 * analysis contract. This file walks the NodeTable directly and maps TyKind onto
 * Crystal's own type system.
 */
#include "analyze.h"   /* -> compiler.h -> node_table.h, types.h */
#include "crystal_runtime.h"   /* CR_RUNTIME: the boxed poly-value runtime */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ---- output buffer (defined in codegen_util.c, shared with the C backend) ---- */
typedef struct { char *p; size_t len, cap; } Buf;
void buf_putn(Buf *b, const char *s, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_printf(Buf *b, const char *fmt, ...);
const int *call_args(const NodeTable *nt, int id, int *argc);
/* Rejection diagnostic shared with the C backend (codegen_util.c): names the
   feature and stops, anchored to the Ruby source line of `id`. This is what
   turns a construct outside the subset into a hard error instead of a silent
   `nil` placeholder that would ship as wrong output. */
__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg);
/* True when `val` is a `Struct.new(...)` / `Data.define(...)` call (analyze_scope.c). */
int is_struct_call(Compiler *c, int val);
/* True when the class is a module (analyze_scope.c). */
int comp_class_is_module(Compiler *c, ClassInfo *ci);
/* True when `name` is a reopen of a builtin class (codegen_util.c): it inherits
   Crystal's own type, so it gets neither a per-class sp_box overload nor a
   generated dispatch arm. */
int is_builtin_reopen(const char *name);
/* True when class `ci` is a subclass of a Ruby exception class (codegen.c):
   walks the superclass chain to a builtin exception name. Used to carry a
   Crystal exception base for a user exception class whose Ruby base has none. */
int class_is_exc_subclass(Compiler *c, int ci);

/* ---- emitter state ---- */
typedef struct { char **names; int n, cap; } NameSet;

typedef struct { char **names; int *reads; int *safe; int n, cap; } NilUseTally;

typedef struct {
  Compiler *c;
  const NodeTable *nt;
  const int *parent;  /* an_parent_map over nt: who owns each node, so a
                         multiple assignment can tell a real one from the
                         synthetic MultiWriteNode a destructuring block
                         parameter lowers to. */
  NameSet locals;     /* declared local names in the current scope (stacked) */
  NameSet poly_arrays;/* locals declared Array(SpValue) (a widened empty `[]`):
                         a push to one boxes, but a push to a concrete array --
                         even one whose analyzer kind is TY_POLY_ARRAY before the
                         object-array narrowing -- must not. Keyed by name so the
                         decision matches the container actually emitted. */
  NameSet poly_hashes;/* locals declared Hash(SpValue, SpValue) (a widened empty
                         `{}` or `Hash.new`): a store to one boxes the key AND
                         the value, and an index read boxes the key. Keyed by
                         name for the same reason as poly_arrays. */
  NameSet gap_arrays; /* locals bound to a literal array that is stored past its
                         length: Ruby fills the holes with nil, so the local is
                         emitted Array(T?) and the store uses sp_arr_gap_store.
                         Keyed scope@name by cr_scan_gap_arrays. */
  NameSet poly_elems; /* block parameters bound to an ELEMENT of a pinned wide
                         container: the yielded value is the SpValue itself (a
                         `map` over `banks` yields `b : SpValue`), so reads of
                         one dispatch through the seam. Kept apart from
                         poly_arrays: a container holder is a NAKED crystal
                         container whose own methods answer natively, while an
                         element holder IS an SpValue and needs `sp_send`. */
  NameSet returns_boxed;/* user methods whose every return path answers a
                         pinned-container ELEMENT (an SpValue), keyed by the
                         resolved callee scope. A call whose callee is here is
                         itself an SpValue, so a call on IT dispatches through
                         the seam (`p c.bank(2).n`). */
  NameSet returns_cont; /* user methods whose every return path answers the same
                         pinned BOXED CONTAINER (`def items; []; end`, a getter
                         returning a pinned ivar), keyed "scope@name#kind" with
                         1 = Array(SpValue), 2 = Hash(SpValue, SpValue). The
                         emitted call IS the naked carrier, so a push or index
                         write onto it boxes exactly as onto the local or ivar
                         the getter hands back (`mix() << v`). */
  NameSet boxed_locals;/* locals declared `x : SpValue` by the P22b boxing path.
                         A read of one is unboxed where the analyzer narrowed it
                         to a concrete type. A poly PARAMETER is not here: it is
                         not boxed (CR_POLY_BOXED is off), so it must not be
                         unboxed as if it were an SpValue. Scope-stacked with
                         `locals`. */
  const char *cur_write_name; /* the local being bound by the write whose value
                         is currently emitted (lets a value choose a lazy form
                         when the local is later `.next`ed). */
  NameSet endless_sources; /* locals bound to an array literal holding a
                         beginless/endless Range: a step read from one must stay
                         lazy. */
  NameSet union_locals;  /* locals whose emitted Crystal type is a UNION (a mixed
                         literal's element read): a call whose receiver-specific
                         meaning differs per arm needs a runtime dispatch. */
  NameSet spvalue_locals; /* locals whose first write emits an SpValue although
                         the analyzer typed them a user object class (a boxed
                         hash's element): a read unboxes back to the class. */
  NameSet nilable_locals; /* locals whose emitted value may be nil although the
                         analyzer type is concrete (a `match`/`gets` result):
                         a receiver read in a nil-intolerant position asserts
                         `.not_nil!`, which is the failure Ruby gives. */
  NameSet nilable_ivars; /* "<class index>@<ivar>" keys for ivars whose
                         DECLARATION is nilable while the analyzer type is
                         concrete (no initialize assigns them). */
  NameSet spstr_globs; /* user globals written a mutable SpStr (`$g = +"a"`):
                          their SpGlob slot is spelled `String | SpStr`. */
  NameSet spstr_locals;/* locals holding a mutable SpStr: `s = +"a"`, an alias of
                          one, or a block parameter bound to an SpStr element.
                          Mutating methods on such a read bypass the String
                          immutable refusals. */
  NameSet spstr_arrays;/* locals whose array elements are SpStr (an array
                          literal of `+"..."` values). */
  NameSet spstr_hashes;
  NameSet default_hashes;/* locals created by `Hash.new { ... }` with a default
                         block: a missing key must run the block, so an index
                         read emits Crystal's `[]`, not the nil-answering
                         `[]?` (which bypasses the default). *//* locals whose hash values are SpStr. */
  NameSet spstr_params;/* "scope@name" keys for user-method parameters that a
                          call site passes an SpStr to; emitted as String | SpStr. */
  NameSet nilable_params;/* "scope@name" keys for user-method parameters that a
                            call site passes a literal nil to; emitted as T? so
                            the call compiles (Ruby accepts nil there). */
  NameSet spstr_returns;/* "scope@name" keys for user methods whose value is an SpStr
                           (a parameter pass-through or a `+`/dup of one). */
  NameSet spstr_maybe; /* locals/block params that may hold an SpStr in a union
                          (mixed containers); is_a?(String) must include SpStr. */
  NameSet spstr_ivars; /* "c<id>@name" keys for String ivars assigned an SpStr. */
  int spstr_string_wrapped; /* a user `class String` reopen has been mirrored
                               onto SpStr */
  int poly_sites;     /* metric: expression nodes inferred as TY_POLY/TY_UNKNOWN */
  int unsupported;    /* metric: constructs outside the PoC subset */
  int first_unsup;    /* node id of the first unsupported construct (-1 if none);
                         anchors the end-of-run refusal to a Ruby source line */
  /* 320, not 160: the reason names the construct in words, and several of the
     existing ones (the exception-class list in particular) ran past 160 and
     were cut mid-identifier, which both hid the reason and split the survey
     histograms at the cut. */
  char first_why[320];/* what that first construct was, in words for the diagnostic */
  int cur_class;      /* class_id of the method being emitted (-1 at top level);
                         lets a receiverless call resolve against the enclosing
                         class's own methods, like Ruby's implicit self */
  Scope *cur_meth;    /* the method whose body is being emitted, NULL at top level
                         and outside a def. `super` needs its name and arity to
                         check the call against the superclass chain. */
  int nclasses;       /* classes emitted */
  int nmethods;       /* methods emitted */
  int tail_value;     /* node id of the last statement of the method/block body
                         currently being emitted, or -1. That statement's value
                         is the method's or block's return value, so it is NOT a
                         discarded read -- and turning a trailing read into `[]?`
                         would silently widen the return type to a union that
                         every caller then has to absorb. */
  int nil_ok;         /* the expression being emitted sits in a position that
                         tolerates nil (a `.nil?` receiver, an `||` left arm, an
                         inspect/to_s receiver), so a Hash/Array read there must
                         answer nil like Ruby's rather than raise. Set by the
                         parent around the child's emission, not a property of the
                         node itself. */
  NilUseTally nil_uses; /* per method: for each local, how many of its reads sit
                           in a nil-tolerant position and how many reads it has in
                           total. A binding from a maybe-missing read is declared
                           `T?` only when every read tolerates nil. */
  const char *rescue_var; /* name bound by the rescue clause currently being
                             emitted, or NULL outside one. Ruby's bare `raise`
                             re-raises `$!`; Crystal's is `raise e`, so a re-raise
                             needs the binding the enclosing clause introduced.
                             Set around the emission of a clause body, which may
                             itself contain nested begin/rescue. */
  /* The parent-set context for the expression about to be emitted, and the
     context of the node being emitted. cr_emit_expr snapshots `ctx` into
     `cur_ctx` and resets it for the node's own children (whose context is the
     default below). `value` is 1 when the expression's value is used (an
     argument, an RHS, a condition) and 0 for a discarded statement;
     `class_render` is 1 inside an argument of p/puts/print/pp, where a `.class`
     result is rendered rather than dispatched on. */
  struct { int value; int class_render; } ctx, cur_ctx;
  /* One-shot: a remap that itself yields the block one Ruby-ENTRY value per
     iteration (sp_scan_ruby) forces the 2+-param auto-splat desugar in the
     next cr_emit_block, without consulting ty_block_yield -- whose scan row
     is shape-gapped (IRF_GAP_FWD) and knows no yield protocol for the name. */
  int blk_splat_hint;
  /* The paired optional-block emission: 0 outside a pair, 1 in the `&`
     (blockful) copy of a def and 2 in its blockless sister. The pair exists
     when the body reads `block_given?` -- a name Crystal does not have -- so
     the &-copy answers it `true`, the blockless copy answers it `false`, and
     the blockless copy's `yield` becomes a raise (Ruby answers LocalJumpError
     there; stdout is empty from that line either way). */
  int blockcopy;
  int tmp_seq;          /* counter for synthetic emitter-local names, so two
                           desugarings in one method never collide */
  int uses_last_error;  /* set by a whole-program pre-pass when any `$!` read or
                           write exists. The SpErr slot and the save/restore
                           around every rescue clause are emitted only then, so a
                           program that never spells `$!` keeps its exact
                           previous output. */
  int uses_zip_pad;     /* a `zip` block over Array arguments was emitted; the
                           sp_zip_pad helper is appended only then, so every
                           other program's output is byte-identical. */
  int uses_clamp_str;   /* a two-bound String#clamp was emitted; the
                           sp_clamp_str helper (which raises on an inverted
                           bound, as Ruby does) is appended only then. */
  int uses_str_plus;    /* a String `+=` with a non-String operand was emitted;
                           sp_str_plus and its TypeError class are appended
                           only then. */
  int uses_to_i_any;    /* no-argument to_i on a poly/union receiver went
                           through sp_to_i_any (Ruby's lenient parse). */
  int uses_add_any;     /* `+` on a poly/union receiver went through
                           sp_add_any (Int/Float arithmetic, String concat,
                           TypeError otherwise). */
  int uses_len_any;     /* size/length on a union-emitted local went through
                           sp_len_any (String/SpStr/Array/Hash size, Int#size). */
  int uses_nil_pred;    /* the program defines a user `nil?` (emitted as
                           sp_nil_pred_user), so every `.nil?` went through the
                           sp_nil_pred dispatch (user classes, then Nil/other). */
  int uses_chars_any;   /* `chars` on a poly/union receiver went through
                           sp_chars_any (String arm only). */
  int uses_each_byte;   /* each_byte/each_codepoint on a poly/union receiver went
                           through sp_each_byte/sp_each_codepoint (Array of byte
                           values, NoMethodError for a non-String). */
  int uses_case_op;     /* upcase/downcase/capitalize/swapcase WITH arguments on a
                           poly/union receiver: Ruby evaluates the options, then
                           raises ArgumentError or NoMethodError per arm. */
  int uses_to_i_base;   /* to_i(base) on a poly/union receiver went through
                           sp_to_i_base. */
  int uses_step;        /* a blockless step on a poly/union receiver went
                           through sp_step1/sp_step2. */
  int uses_step_iter;   /* a step in a lazy context (block form or a local later
                           `.next`ed) went through sp_step1_i/sp_step2_i. */
  int uses_key_error_key; /* a one-argument Hash#fetch was emitted through
                             sp_hash_fetch, which carries Ruby's KeyError#key;
                             the KeyError reopen is appended only then. */
  int uses_masgn_at;    /* a non-literal multiple-assignment RHS was split at
                           run time; sp_masgn_at is appended only then. */
  int uses_arr_gap;     /* a nil-gap array store was emitted; the
                           sp_arr_gap_store helper is appended only then. */
  int uses_nilable;     /* a call-bound array was widened to Array(T?); the
                           sp_nilable helper is appended only then. */
  int uses_idx_check;   /* a negative-literal array store was emitted; the
                           sp_arr_idx_check helper (Ruby's IndexError text)
                           is appended only then. */
  int uses_clamp_str_range; /* a String#clamp(Range) was emitted; the
                           sp_clamp_str_range helper (Ruby's exclusive-range
                           message) is appended only then. */
  int uses_str_step0;   /* a String-range step with a literal non-positive
                           count was emitted; sp_str_range_step0 (CRuby's
                           zero/negative rule) is appended only then. */
  int uses_str_digits;  /* an all-digit String Range was walked; the numeric
                           sp_str_upto_digits helpers are appended only then. */
  int uses_file_reopen; /* a File#reopen(File) was emitted; the IOError wrapper
                           (Ruby's class display and "closed stream" text) is
                           appended only then. */
  int uses_file_zero;   /* a File.zero? / File.empty? class predicate was
                           emitted; the missing-path-safe helper is appended
                           only then. */
  int uses_file_join;   /* File.join was emitted; Ruby's separator rule and
                           Array flattening are appended only then. */
  int uses_file_basename2; /* File.basename(path, suffix) was emitted; Ruby's
                           glob-suffix rule is appended only then. */
  int uses_no_method_error; /* a Ruby call that CRuby 4.0 answers with
                           NoMethodError was emitted; the class is appended
                           only then. */
  int uses_range_minmax; /* Range#min(n)/max(n) was emitted; the helper is
                           appended only then. */
  int uses_bsearch_range; /* Range#bsearch over an Integer range was emitted;
                           CRuby's sequence search is appended only then. */
  int uses_send_any;    /* a no-argument call on a boxed value of unknown
                           class was dispatched; the helper is appended. */
  int uses_to_s_base;   /* to_s(base) on a boxed value was emitted; the
                           dispatch helper is appended only then. */
  int uses_md_name;     /* a MatchData named-group read was emitted; the
                           helper that answers nil for a known-but-unmatched
                           group and IndexError for an unknown one is appended. */
  int uses_reduce_op;   /* inject/reduce with a run-time operator name was
                           emitted; the Symbol/String dispatch is appended. */
  int uses_values_at;   /* Array#values_at was emitted; Ruby's index coercion
                           (Float truncation, Range, nil padding) is appended. */
  int uses_hash_values_at; /* Hash#values_at was emitted; the Array/nil-padding
                              helper is appended (Crystal answers a Tuple and
                              raises on a miss). */
  int uses_hash_fetch_values; /* Hash#fetch_values was emitted; the KeyError and
                                 block helpers are appended. */
  int uses_flt_mod;     /* a Float `%`/`modulo` was emitted; CRuby's flodivmod
                           (signed-zero) helper is appended. */
  int uses_object_id_boxed; /* object_id on a boxed value; the unwrapper is
                               appended. */
  int includes_math;    /* a top-level `include Math`: bare Math functions and
                           PI/E resolve to Crystal's Math module. */
  int uses_arr_slice2;  /* Array#[start, len] in a nil-tolerant read; the
                           negative-count-aware helper is appended. */
  int uses_fmt_bin;     /* a literal format with %b/%B was emitted; the Ruby
                           binary formatter is appended. */
  int uses_class_of_exc; /* a rendered `.class` was emitted; the shim mapping
                            Crystal's DivisionByZeroError to ZeroDivisionError
                            is appended. */
  int uses_demangle_class; /* a class VALUE's name was emitted; the de-mangler
                              that turns the emitter's flattened `A__B` back
                              into `A::B` is appended. */
  int uses_splice_count; /* an Array slice store was emitted; Ruby's IndexError
                            for a negative length is appended. */
  /* The user globals the program mentions (everything but `$!`): one class
     property each in the emitted SpGlob module. */
  char *globs[24];
  TyKind glob_types[24];
  int nglobs;
  int uses_arr_fetch_values; /* Array#fetch_values(indexes) was emitted; the
                                boxed pair (block/missing-index) is appended. */
  int uses_arr_delete_at; /* Array#delete_at was emitted; the nil-for-out-of-
                            range helper is appended only then. */
  int uses_chunk;       /* Enumerable#chunk materialized with .to_a was emitted;
                           the CRuby-conformant grouping helper is appended. */
  int uses_display;     /* Kernel#display was emitted; the to_s-writer helper is
                           appended only then. */
  int uses_between;      /* Comparable#between? was emitted for String/Symbol;
                            the CRuby-conformant helpers are appended then. */
  int uses_str_oct;      /* String#oct was emitted; the CRuby-conformant
                            prefix-detecting parser is appended only then. */
  int uses_object_id;    /* Object#object_id was emitted; the per-kind id
                            helper is appended only then. */
  int uses_str_swapcase;  /* String#swapcase was emitted; the case-flipping
                            helper is appended only then. */
  int uses_io_write_many; /* IO#write with more than one argument was emitted;
                           the variadic wrapper is appended only then. */
  int uses_time_at;     /* Time.at with a sub-second argument was emitted; the
                           nanosecond-literal parser is only code-side. */
  int uses_time_surface;/* a Time field/rounding method was emitted; the helpers
                           are appended then. */
  int uses_time_inspect;/* Time#inspect was emitted; the CRuby-spelling helper
                           is appended only then. */
  int uses_glob;        /* Dir.glob was emitted; the `[!`-fixing wrapper is
                           appended only then. */
  int uses_hash_count;  /* Hash#count(item) was emitted; the entry-counting
                           helper is appended only then. */
  int uses_hash_slice;  /* Hash#slice was emitted; sp_hash_slice is appended. */
  int uses_hash_except; /* Hash#except was emitted; sp_hash_except is appended. */
  int uses_time_iso;    /* Time#iso8601/#xmlschema/#rfc2822 was emitted; the
                           rendering helpers are appended only then. */
  int uses_time_cmp;    /* a Time comparison with a non-Time operand was
                           emitted; the comparison helpers are appended. */
  int uses_time_ctor;   /* Time.utc/local/new with numeric fields was emitted;
                           the range-checking constructor helper is appended. */
  int uses_math_f;      /* a Math.<fn> call with a non-numeric argument was
                           emitted; the Float coercion helper is appended. */
  int uses_int_conv;    /* Kernel#Integer was emitted; the strict, Ruby-message
                           conversion helpers are appended only then. */
  int uses_float_conv;  /* Kernel#Float was emitted; likewise. */
  int uses_to_f_any;    /* to_f on a poly/union receiver was emitted; the
                           arm-dispatching helper is appended only then. */
  int uses_pack;        /* Array#pack with a covered literal format; the
                           directive helper is appended only then. */
  int uses_unpack;      /* String#unpack1 likewise. */
  int uses_str_tail;    /* String#[i..] in a nil-tolerant spot was emitted;
                           the nil-answering tail helper is appended. */
  int uses_str_strip;   /* String#strip/lstrip/rstrip was emitted; the Ruby
                           conformant (NUL-aware) trim helpers are appended
                           only then. */
  int uses_str_chomp;   /* String#chomp was emitted; the CRuby-conformant
                           separator helpers (one- and two-argument) are
                           appended only then. */
  int uses_str_ord;     /* String#ord was emitted; the empty-string-checking
                           codepoint helper is appended only then. */
  int uses_str_chop;    /* String#chop was emitted; the character-chopping
                           helper (chomp's separator rules first) is appended
                           only then. */
  int uses_boxed_shovel; /* `<<` on a boxed value was emitted; the String/SpStr
                           append helper is appended only then. */
  int uses_sort_by_any; /* sort_by with a block over a poly array was emitted;
                           the stable Schwartzian lowering is appended then. */
  int uses_cmp_any;    /* sort/sort!/min/max over a poly array was emitted; the
                           Ruby comparator (ArgumentError on incomparable
                           elements) is appended then. */
  int uses_slice_bang; /* Array#slice! was emitted; the in-place helpers are
                           appended then. */
  int uses_str_slice_bang; /* String#slice! (mutable receiver) was emitted; the
                              SpStr in-place helpers are appended then. */
  int uses_then;       /* `then`/`yield_self` was translated; the helper that
                           yields the receiver to the block is appended then. */
  int uses_eql;        /* `eql?` was translated; the class-strict equality
                           helper is appended then. */
  int uses_arr_pop2;   /* pop/shift on a CONCRETE non-empty array went through
                          the `T?` helpers (Ruby answers nil on empty). */
  int uses_concat_n;   /* a multi-argument `concat` went through sp_concat_n (it
                          snapshots each argument before appending, as Ruby does). */
  int uses_concat_any; /* `concat` onto the boxed carrier went through
                          sp_concat_any (it boxes a concrete argument's elements). */
  int uses_io_pid;     /* IO#pid was emitted; the closed-stream-checking helper
                          is appended then. */
  int uses_concat_n_any; /* a MULTI-argument `concat` onto the boxed carrier:
                          sp_concat_n_any snapshots and boxes each argument. */
  int uses_uniq_eql;   /* uniq/uniq! on a poly receiver: the eql?-comparing
                           dedupe helper is appended then. */
  int uses_min_cmp;    /* min/max with a comparator block; the fold helper is
                           appended then (Crystal's min/max take no block). */
  int uses_ident;      /* `equal?` was translated; the identity helper (same?
                           for references, class+value for scalars) is appended. */
  int uses_class_of_boxed; /* `.class` on a boxed value; the unboxing name
                           shim is appended then (SpClassName itself is
                           unconditional, this wrapper is not). */
  int uses_catch;      /* catch/throw was emitted; the SpThrow exception and the
                           tag-matching sp_catch helper are appended only then. */
  int catch_depth;     /* lexically inside a `catch` block: a `throw` outside one
                           can never be caught and would answer Ruby's
                           UncaughtThrowError (a class/equality surface this
                           backend does not model), so it stays refused. */
  int uses_store_any;  /* a push/insert on a receiver whose emitted array may
                           be the boxed carrier was emitted; the overload pair
                           that boxes only for Array(SpValue) is appended. */
  int uses_arr_fill;    /* Array#fill with a non-Int start (or a boxed value)
                           was emitted; the helper is appended only then. */
  int uses_map_bang;    /* map!/collect! on a boxed array was emitted; the
                           boxing helper is appended only then. */
  int map_bang_mask;    /* which TYPED variants of the fold are needed: 1 =
                           Int64 receiver element (unbox_i), 2 = String
                           (unbox_s), 4 = Float64 (unbox_f). */
  int uses_arr_delete;  /* Array#delete with a not-found block was emitted; the
                           helper is appended only then. */
  int uses_range_size;  /* Range#size was emitted; the infinite/endless-end
                           helper is appended only then. */
  int uses_range_error; /* a one-sided Range query was emitted; RangeError (and
                           TypeError) are appended only then. */
  int uses_int_chr;     /* Integer#chr was emitted; the 0..255 binary-byte
                           helper (and RangeError) are appended only then. */
  int uses_sum_block;   /* a block (or poly-array) `sum` was folded through the
                           boxed sp_add_any; the helper is appended only then. */
  int uses_hash_sum;    /* a Hash#sum was emitted; Ruby's seed rule and
                           TypeError are appended only then. */
  int uses_puts_array;  /* Kernel#puts on an Array was emitted; the flattening
                           sp_puts helper is appended only then. */
  int uses_md_neg;      /* a negative integer MatchData index was emitted; the
                           sp_matchdata_neg helper (groups-only negative
                           indexing) is appended only then. */
  int uses_round_neg;   /* a poly `.round(<=0)` was emitted; the tag-dispatching
                           sp_round_neg helper is appended only then. */
  int uses_flt_nd;      /* a Float rounding call with a runtime ndigits was
                           emitted; the union-returning sp_flt_nd_* helpers are
                           appended only then. */
  int uses_bsearch_float; /* a Float Range#bsearch was emitted; the bit-level
                           sp_bsearch_float helpers are appended only then. */
  int uses_at_exit_proc; /* Kernel#at_exit was emitted; the Proc-returning
                           sp_at_exit_register helper is appended only then. */
  int uses_to_h;        /* Array#to_h was emitted; the Ruby-validating
                           sp_to_h helpers are appended only then. */
  int uses_class_render_type_error; /* a runtime helper raises Ruby's
                           TypeError; `class TypeError < Exception` is appended
                           once (Crystal has none). */
  int uses_class_render_name_error; /* a struct member miss raises Ruby's
                           NameError; `class NameError < Exception` is
                           appended once (Crystal has none). */
  int pin_depth;        /* re-entrancy guard shared by the two pin scans that
                           follow a value (a constant's initializer, an ivar's
                           write): `A = B` / `B = A` and `@x = @y` / `@y = @x` are
                           programs the parser accepts, so the scan answers "not
                           pinned" past a few levels rather than recursing. */
} CrGen;

/* A CallNode's shape, bundled so the call handlers take (g, c, b) instead of
   seven separate arguments -- the data clump they all share. The handler bodies
   re-bind the members to locals, so only the signature changes. */
typedef struct {
  int id;
  const char *name;
  int recv;
  int argc;
  const int *argv;
  int block;
} CrCall;

/* Record that `id` is outside the supported subset. Emission continues (a
   placeholder is emitted by the caller) so the whole program is scanned and the
   count is complete; codegen_program_crystal refuses at the end if any were seen,
   naming the first one. */
static void cr_mark_unsupported(CrGen *g, int id, const char *why) {
  g->unsupported++;
  if (g->first_unsup < 0) {
    g->first_unsup = id;
    snprintf(g->first_why, sizeof g->first_why, "%s", why);
  }
  /* Obstacle-set survey (E10): with SPINEL_CRYSTAL_WHYS=1 every unsupported
     construct prints its own reason, so a survey can report the SET of a
     program's obstacles rather than only the first. The run is still refused at
     the end exactly as before; the extra lines go to stderr and are ignored by
     the normal pipeline. */
  static int all = -1;
  if (all < 0) all = getenv("SPINEL_CRYSTAL_WHYS") != NULL;
  if (all) fprintf(stderr, "spinel-crystal-why: %s\n", why);
}

/* Same as cr_mark_unsupported, for a reason that has a name in it. Building the
   message here keeps the call sites free of the `char msg[N]; snprintf(...)`
   dance and centralises the truncation (a long name can never overflow). */
static void cr_mark_unsupportedf(CrGen *g, int id, const char *fmt, ...)
  __attribute__((format(printf, 3, 4)));
static void cr_mark_unsupportedf(CrGen *g, int id, const char *fmt, ...) {
  char msg[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  cr_mark_unsupported(g, id, msg);
}

static void cr_indent(Buf *b, int n) { for (int i = 0; i < n; i++) buf_puts(b, "  "); }

/* ---- local-name set (per-scope declaration tracking) ---- */
static int nameset_has(NameSet *s, const char *name) {
  if (!name) return 0;
  for (int i = 0; i < s->n; i++) if (sp_streq(s->names[i], name)) return 1;
  return 0;
}
static void nameset_add(NameSet *s, const char *name) {
  if (!name || nameset_has(s, name)) return;
  if (s->n == s->cap) {
    s->cap = s->cap ? s->cap * 2 : 16;
    s->names = realloc(s->names, sizeof(char *) * s->cap);
  }
  s->names[s->n++] = (char *)name;
}
/* Same, but owning the string: composed keys would otherwise dangle. */
static void nameset_add_copy(NameSet *s, const char *name) {
  char *dup;
  if (!name || nameset_has(s, name)) return;
  dup = malloc(strlen(name) + 1);
  if (!dup) return;
  strcpy(dup, name);
  nameset_add(s, dup);
}
/* Save the current depth so a nested scope (method/block) can be popped back.
   Both the declared-local and the boxed-local sets are stacked together. */
typedef struct { int locals_n, boxed_n, spstr_n, spstr_a_n, spstr_h_n, spstr_m_n,
                 nl_n, ul_n, es_n, sv_n; } ScopeMark;
static ScopeMark cr_push_scope(CrGen *g) {
  ScopeMark m = { g->locals.n, g->boxed_locals.n, g->spstr_locals.n,
                  g->spstr_arrays.n, g->spstr_hashes.n, g->spstr_maybe.n,
                  g->nilable_locals.n, g->union_locals.n, g->endless_sources.n,
                  g->spvalue_locals.n };
  return m;
}
static void cr_pop_scope(CrGen *g, ScopeMark m) {
  g->locals.n = m.locals_n;
  g->boxed_locals.n = m.boxed_n;
  g->spstr_locals.n = m.spstr_n;
  g->spstr_arrays.n = m.spstr_a_n;
  g->spstr_hashes.n = m.spstr_h_n;
  g->spstr_maybe.n = m.spstr_m_n;
  g->nilable_locals.n = m.nl_n;
  g->union_locals.n = m.ul_n;
  g->endless_sources.n = m.es_n;
  g->spvalue_locals.n = m.sv_n;
}

/* ---- staged poly-runtime seam ----

   The boxed-value runtime (src/crystal_runtime.h: SpValue, sp_box, the scalar
   operators, SpObject#sp_send) is emitted into every program. The emitter side
   that USES it is staged behind two independently-flippable switches, because
   the container half and the method-boundary half have different prerequisites:

     CR_POLY_CONTAINERS (P21) -- widened containers become
       Array(SpValue)/Hash(..., SpValue); their literals and writes box, and a
       block iterating one unboxes the element to the block parameter's type.
       This does not need a callee body to cooperate, so it can land first.

     CR_POLY_BOXED (P22) -- widened locals/ivars/parameters become SpValue, a
       concrete argument is boxed into a widened parameter, a call on a widened
       receiver routes through sp_send, and a widened predicate is guarded with
       truthy?. This cannot land before the callee-body half (dispatch +
       unboxing inside a widened method), because boxing an argument to a
       widened parameter without it turns working translations into build
       errors. The corpus gate holds every phase to zero PASS regressions.

   The code for both is kept in place so each phase is a one-line flip (plus
   that phase's own work), not a re-derivation. */
#define CR_POLY_CONTAINERS 1
#define CR_POLY_BOXED 0
#define CR_POLY_LOCALS 0
#define CR_POLY_DISPATCH 0
/* A widened (poly) instance variable is the boxed runtime value. Unlike a local
   -- where Crystal's own union already resolves the methods (P22b) -- an ivar
   must be DECLARED, and a poly one has no Crystal spelling, so it is currently a
   hard refusal. Boxing it behind SpValue unblocks that shape; staged off until
   measured. */
#define CR_POLY_IVARS 1
/* Boundary boxing: a COMPARISON between two method parameters the analyzer left
   a raw UNION (`def less(a, b); a <= b; end` called with Int, String, Bool, nil,
   so the params are `Int64 | String | ...`) boxes both sides to SpValue, routing
   the operator through the runtime's comparator instead of asking Crystal to
   resolve `Int64#<=(String)`. Unlike CR_POLY_LOCALS this boxes no LOCAL slot: the
   value keeps its native union everywhere else, and only a comparison is touched
   (it answers Bool, so the box stays inside the expression). This is the
   "boundary" the P22b evidence pointed at. */
#define CR_POLY_BOUNDARY 1

/* ---- forward declarations ---- */
static void cr_emit_expr(CrGen *g, int id, Buf *b);
static int cr_param_is_spstr(CrGen *g, Scope *s, const char *name);
static int cr_param_is_nilable(CrGen *g, Scope *s, const char *name);
static void cr_scan_spstr_params(CrGen *g);
static void cr_scan_nilable_params(CrGen *g);
static int cr_program_defines_method(CrGen *g, const char *name);
static TyKind cr_ivar_type(CrGen *g, const char *name);
static int cr_user_method_ok(CrGen *g, const char *name, TyKind rt, int bare);
static int cr_empty_literal_kind(CrGen *g, int id);
static int cr_bare_empty_value(CrGen *g, int id);
static int cr_cond_empty_literal_kind(CrGen *g, int id);
/* Ruby's %b/%B binary formatter rewrite (see the definition). */
static int cr_emit_bin_fmt(CrGen *g, int id, int fmt_node, const int *argv,
                           int argc, Buf *b);
static int cr_recv_pin_kind(CrGen *g, int recv);
static int cr_node_is_spvalue(CrGen *g, int id);
static int cr_pin_has(CrGen *g, NameSet *s, int node, const char *name);
static int cr_local_default_hash(CrGen *g, int recv);
static void cr_pin_add_scope(CrGen *g, NameSet *s, Scope *sc, const char *name);
static int cr_pin_has_ivar(CrGen *g, NameSet *s, int node);
static void cr_pin_add_ivar(CrGen *g, NameSet *s, const char *name);
static int cr_ivar_empty_pin(CrGen *g, ClassInfo *ci, const char *name);
static Scope *cr_callee_scope(CrGen *g, const char *name, TyKind rt, int bare);
static int cr_emitted_parent(CrGen *g, ClassInfo *ci);
static void cr_pin_scope_key(char *out, size_t n, Scope *sc, const char *name);
static int cr_map_type(CrGen *g, TyKind t, Buf *b);
/* True when some visible call site of a scope omits positional param `pi`
   (defined below, near the class-body scans). */
static int cr_param_omitted_anywhere(CrGen *g, Scope *s, int pi);
static void cr_emit_stmts(CrGen *g, int body_id, Buf *b, int indent);
static void cr_emit_stmt(CrGen *g, int id, Buf *b, int indent);
static void cr_emit_call(CrGen *g, int id, Buf *b);
/* Recursion guard for the `enum_self_result` wrapper: it re-emits the same call
   node once, and must not wrap again. */
static int cr_selfres_active = -1;
/* Recursion guard for the setter-assignment value wrapper (same node). */
static int cr_setter_val_active = -1;
static void cr_emit_unless(CrGen *g, int id, Buf *b, int indent);
static void cr_emit_while(CrGen *g, int id, Buf *b, int indent);
static void cr_emit_until(CrGen *g, int id, Buf *b, int indent);
/* The widest `yield` arity in a user method's body, or 0 when it has none. A
   block passed to such a method must declare exactly that many parameters --
   unlike the builtin iterators, which `ty_block_yield` describes. The arity is
   the largest argument count of any YieldNode in the method's scope. */
static int cr_scope_yield_arity(CrGen *g, Scope *s) {
  if (!s || !s->yields || s->body < 0) return 0;
  int maxn = 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_YieldNode) continue;
    if (comp_scope_of(g->c, id) != s) continue;
    int argc = 0; call_args(g->nt, id, &argc);
    if (argc > maxn) maxn = argc;
  }
  return maxn;
}

/* True when a user method's `yield` calls disagree on arity (a `yield a, b`
   beside a `yield a`). Ruby nil-fills the missing block parameters; Crystal
   infers one block signature and rejects a later `yield` of a different arity,
   so such a method is refused rather than emitted as a build error. */
static int cr_scope_yield_arity_uniform(CrGen *g, Scope *s) {
  if (!s || !s->yields) return 1;
  int seen = -1;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_YieldNode) continue;
    if (comp_scope_of(g->c, id) != s) continue;
    int argc = 0; call_args(g->nt, id, &argc);
    if (seen < 0) seen = argc;
    else if (seen != argc) return 0;
  }
  return 1;
}

static void cr_emit_block(Buf *b, CrGen *g, int block, int indent, int recv,
                          const char *meth);
static int cr_has_unverified_poly_call(CrGen *g);
static void cr_emit_if(CrGen *g, int id, Buf *b, int indent);
static void cr_emit_case(CrGen *g, int id, Buf *b, int indent);
static int cr_subtree_calls_next(CrGen *g, int id);
static void cr_emit_class(CrGen *g, ClassInfo *ci, Buf *b, int is_module,
                          int depth, int node);
static void cr_emit_method(CrGen *g, Scope *s, Buf *b);
static int cr_single_expr(const NodeTable *nt, int stmts_id);
static int cr_tail_stmt(CrGen *g, int body);
static void cr_scan_nil_uses(CrGen *g, int id, NilUseTally *out, int safe);
static void cr_emit_recv(CrGen *g, int recv, Buf *b);

/* The SpGlob member that carries a Ruby global. Crystal method names must start
   lowercase (an uppercase name is read as a CONSTANT and `def Foo` is a parse
   error), while Ruby globals may be `$DEBUG`; those get a `g_` prefix. The
   prefix is applied by every emission site through this one helper, so the
   definition and the reads/writes always agree. */
static void cr_glob_member(const char *idn, Buf *b) {
  if (idn && idn[0] >= 'A' && idn[0] <= 'Z') buf_puts(b, "g_");
  buf_puts(b, idn ? idn : "");
}

/* A widened (poly) value: the boxed runtime type, never `untyped`. */
static int cr_is_poly(TyKind t) { return t == TY_POLY; }

/* ---- type mapping: TyKind -> Crystal type name ----
   Writes the Crystal type to b. Returns 1 when the result is a CONCRETE type
   (usable as an annotation), 0 when there is no Crystal spelling.

   TY_POLY maps to SpValue: the boxed runtime value a widened slot takes. A
   poly container maps to a container OF SpValue, which is a real Crystal type
   (Crystal 1.21 removed `untyped`, so `Array(untyped)` was never a spelling --
   it only ever produced a parse error). TY_UNKNOWN stays non-concrete: it is
   "not inferred / unsupported", not a value with a boxed representation. */
static int cr_map_type(CrGen *g, TyKind t, Buf *b) {
  switch (t) {
    case TY_INT:        buf_puts(b, "Int64"); return 1;
    case TY_BIGINT:     buf_puts(b, "BigInt"); return 1;
    case TY_FLOAT:      buf_puts(b, "Float64"); return 1;
    case TY_STRING:
    case TY_STRBUF:     buf_puts(b, "String"); return 1;
    case TY_SYMBOL:     buf_puts(b, "Symbol"); return 1;
    case TY_BOOL:       buf_puts(b, "Bool"); return 1;
    case TY_INT_ARRAY:      buf_puts(b, "Array(Int64)"); return 1;
    case TY_FLOAT_ARRAY:    buf_puts(b, "Array(Float64)"); return 1;
    case TY_STR_ARRAY:      buf_puts(b, "Array(String)"); return 1;
    case TY_POLY_ARRAY:
      /* P21 keeps this non-concrete here on purpose. Mapping every poly-array
         EXPRESSION to Array(SpValue) would widen reads too, and reads are
         deferred to P22 (unboxing at the read site). The boxed container type
         is written explicitly where it is created -- the empty-literal pin --
         and written into where it is mutated (<< / push / []=). */
      buf_puts(b, "Array(untyped)"); return 0;
    case TY_STR_INT_HASH:   buf_puts(b, "Hash(String, Int64)"); return 1;
    case TY_STR_STR_HASH:   buf_puts(b, "Hash(String, String)"); return 1;
    case TY_INT_INT_HASH:   buf_puts(b, "Hash(Int64, Int64)"); return 1;
    case TY_INT_STR_HASH:   buf_puts(b, "Hash(Int64, String)"); return 1;
    /* A symbol/string-keyed hash with poly values is the common `{a: 1}` /
       `{"x" => 1}` shape: the C backend boxes those values, but Crystal can
       type them concretely from the literal, and treating them as
       Hash(K, SpValue) over-widens every ordinary hash. Left non-concrete: the
       literal emits its own element types, and a use that needs the poly form
       is handled where it is read. */
    case TY_STR_POLY_HASH:
    case TY_SYM_POLY_HASH:
      break;
    /* A fully heterogeneous hash is the boxed Hash(SpValue, SpValue); as with
       the poly array above, the type is written where the container is created
       or mutated, not for every expression of the kind. */
    case TY_POLY_POLY_HASH:
      buf_puts(b, "Hash(untyped, untyped)"); return 0;
    default: break;
  }
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    if (cid >= 0 && cid < g->c->nclasses) { buf_puts(b, g->c->classes[cid].name); return 1; }
  }
  if (ty_is_obj_array(t)) {
    int cid = ty_obj_array_class(t);
    if (cid >= 0 && cid < g->c->nclasses) { buf_printf(b, "Array(%s)", g->c->classes[cid].name); return 1; }
  }
  buf_puts(b, "untyped");
  return 0;
}

/* True when a Ruby local's name is reserved in Crystal and so cannot be emitted
   verbatim. Ruby and Crystal share most keywords, so a local named `class` or
   `if` is already broken in Ruby; the ones that matter are the Crystal-only
   keywords `out`, `in`, `as` and `with`, which are ordinary Ruby identifiers. A
   local named `out` used to emit `out = ""` and fail to compile with "expecting
   variable or instance variable after out", because Crystal's parser reads `out`
   as the start of an out-parameter. The Ruby-keyword list is included too:
   renaming those is harmless (they cannot be legal Ruby locals) and keeps one
   rule instead of an incomplete keyword list. */
static int cr_is_reserved(const char *n) {
  if (!n) return 0;
  static const char *const kw[] = {
    "alias", "abstract", "annotation", "as", "begin", "break", "case", "class",
    "def", "do", "else", "elsif", "end", "ensure", "false", "if", "in",
    "module", "next", "nil", "out", "rescue", "retry", "return", "self", "super",
    "then", "true", "unless", "until", "when", "while", "with", "yield",
  };
  for (size_t i = 0; i < sizeof kw / sizeof kw[0]; i++)
    if (sp_streq(n, kw[i])) return 1;
  return 0;
}

/* The emitted name for a Ruby local: `_cr_<name>` when reserved, else the name
   itself. The rename is a pure function of the Ruby name, so every occurrence of
   that local -- its write, its reads, a block parameter, a multi-assign target,
   a method parameter -- maps to the same identifier and the binding still lines
   up. The analyzer's symbol table keeps the Ruby name (scope_local/nameset are
   keyed on it), so only the emitted text changes.

   The returned buffer is per-call, so the result must be used before the next
   cr_local call; callers either buf_puts it immediately or call it once per
   printf argument, which is safe because printf arguments are evaluated before
   the format is consumed. Four slots cover the widest single printf. */
static const char *cr_local(const char *n) {
  if (!n) return "";
  /* Crystal rejects `_` as a method-parameter name (only block params may be
     `_`), so rename a lone underscore consistently at every binding site. */
  if (sp_streq(n, "_")) return "_cr__";
  if (!cr_is_reserved(n)) return n;
  static char bufs[4][96];
  static int turn;
  char *out = bufs[turn++ & 3];
  snprintf(out, 96, "_cr_%s", n);
  return out;
}

/* True when the value of `node` may be nil although the analyzer's kind is a
   concrete scalar: a nil literal, or a local whose Int/Float slot carries the
   analyzer's nil bit (`n = nv > 0 ? nv : nil`). Ruby stores that nil as an
   element; a typed Array(T) cannot hold it. */
static int cr_node_maybe_nil(CrGen *g, int node) {
  if (node < 0) return 0;
  if (nt_kind(g->nt, node) == NK_NilNode) return 1;
  if (nt_kind(g->nt, node) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, node, "name");
  Scope *sc = comp_scope_of(g->c, node);
  LocalVar *lv = (n && sc) ? scope_local(sc, n) : NULL;
  return lv && lv->nullable_int;
}

/* The ELEMENT Crystal type of an array kind (for empty array literals).
   Returns 1 when the result is a CONCRETE Crystal type, 0 when there is no
   Crystal spelling. A poly element has NO spelling here: P21 widens only a
   heterogeneous SCALAR array to Array(SpValue), and that pin is written by the
   local-write path itself (it knows the pushes are scalars). Reaching this
   function with a poly/container element means a homogeneous container-of-
   containers or an unresolvable element, which P21 refuses rather than emit an
   Array(SpValue) whose pushes have no sp_box overload to answer them. */
static int cr_array_elem_type(CrGen *g, TyKind t, Buf *b) {
  switch (t) {
    /* scalar element types (the common `a << 1` / `a << "s"` case) */
    case TY_INT:        buf_puts(b, "Int64"); return 1;
    case TY_BIGINT:     buf_puts(b, "BigInt"); return 1;
    case TY_FLOAT:      buf_puts(b, "Float64"); return 1;
    case TY_STRING:
    case TY_STRBUF:     buf_puts(b, "String"); return 1;
    case TY_SYMBOL:     buf_puts(b, "Symbol"); return 1;
    case TY_BOOL:       buf_puts(b, "Bool"); return 1;
    /* array element types */
    case TY_INT_ARRAY:      buf_puts(b, "Int64"); return 1;
    case TY_FLOAT_ARRAY:    buf_puts(b, "Float64"); return 1;
    case TY_STR_ARRAY:      buf_puts(b, "String"); return 1;
    case TY_POLY:
    case TY_POLY_ARRAY:     buf_puts(b, "Object"); return 0;
    case TY_INT_ARRAY_ARRAY:  buf_puts(b, "Array(Int64)"); return 1;
    case TY_FLOAT_ARRAY_ARRAY: buf_puts(b, "Array(Float64)"); return 1;
    default: break;
  }
  if (ty_is_obj_array(t)) {
    int cid = ty_obj_array_class(t);
    if (cid >= 0 && cid < g->c->nclasses) { buf_puts(b, g->c->classes[cid].name); return 1; }
  }
  /* a single object pushed into the array (the common `a << Point.new` case) */
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    if (cid >= 0 && cid < g->c->nclasses) { buf_puts(b, g->c->classes[cid].name); return 1; }
  }
  buf_puts(b, "Object");
  return 0;
}

/* A scalar element kind that boxes into SpValue's Raw union with no wrapper:
   Int/Float/String/Symbol/Bool/Nil. These are exactly the members of Raw that
   a widened array may hold in P21. Anything else -- a user object, Struct,
   Range, Array, Hash, BigInt -- would need SpBox/SpObject (P22), so a widened
   array refuses it rather than emit a push with no sp_box overload. */
static int cr_is_scalar_elem(TyKind t) {
  return t == TY_INT || t == TY_FLOAT || t == TY_STRING || t == TY_STRBUF ||
         t == TY_SYMBOL || t == TY_BOOL || t == TY_NIL;
}

/* An element kind that has an `sp_box` overload in the emitted runtime, so a
   heterogeneous array holding it can be widened to Array(SpValue) and the
   element boxed on the way in (P22). A scalar rides SpValue::Raw directly; a
   user object hits its per-class overload (P22a); a stdlib container hits the
   Array/Hash/Range overloads; a poly value is either already an SpValue
   (identity) or a union of Raw members. Anything else -- BigInt, Regexp, Proc,
   a bare unknown -- has no overload, so the array keeps the honest P21 refusal
   rather than emitting a push that cannot resolve. */
static int cr_boxable_elem(TyKind t) {
  if (cr_is_scalar_elem(t)) return 1;
  if (t == TY_POLY) return 1;
  if (ty_is_object(t) || ty_is_obj_array(t)) return 1;
  switch (t) {
    case TY_INT_ARRAY:
    case TY_FLOAT_ARRAY:
    case TY_STR_ARRAY:
    case TY_POLY_ARRAY:
    case TY_INT_ARRAY_ARRAY:
    case TY_FLOAT_ARRAY_ARRAY:
    case TY_STR_INT_HASH:
    case TY_STR_STR_HASH:
    case TY_INT_INT_HASH:
    case TY_INT_STR_HASH:
    case TY_SYM_POLY_HASH:
    case TY_STR_POLY_HASH:
    case TY_POLY_POLY_HASH:
    case TY_RANGE:
    case TY_FLOAT_RANGE:
    case TY_STR_RANGE:
      return 1;
    default:
      return 0;
  }
}

/* For an empty array literal whose element type the inference left poly (the
   common `a = []` then `a << x` inside a block), scan the writes to that
   variable and decide how to pin it. Scans the whole table -- fine for the PoC
   corpus, where names are unambiguous.

   Every pushed argument counts, not just the first: `push`/`unshift` can take
   several, so `a.push(1, "x")` is seen as heterogeneous instead of being pinned
   from `1` alone and then failing to build on the `"x"`.

   Three outcomes:
   * homogeneous (every pushed element the same kind) -> *elem is that kind; the
     caller pins `Array(<elem>)` as before. A single object class pins to its
     name; a container element has no Crystal spelling and the caller refuses it.
   * heterogeneous, every element boxable -> *widen=1; the caller pins
     `Array(SpValue)` and boxes each push on the way in. A scalar already lives
     in SpValue's Raw union (P21); a user object or a stdlib container is carried
     by SpBox through the per-class / Array/Hash/Range `sp_box` overloads (P22).
   * heterogeneous with an element that has no `sp_box` overload -> *refuse_id is
     that push's node (the first one, in source order) and *refuse_kind its
     element kind; the caller refuses there rather than emit a push that cannot
     resolve. BigInt is the common case: it has no Crystal spelling in the boxed
     runtime.

   Index writes (`a[i] = v`) are handled conservatively. Ruby extends a short
   array on assignment where Crystal's `[]=` raises, so a write is safe only when
   its value already matches the pinned element type; a disagreeing write is
   refused at the write (the baseline emitted `Array(<T>)` it could not store
   into -- a build failure). A widened array cannot box an index write without
   proving the index in bounds, so any `[]=` beside a widening push is refused
   too. A lone `a[0] = v` with no push is left to the empty-literal refusal: it
   has no element type to pin from. */
static void cr_find_pushed_elem(CrGen *g, const char *varname, Scope *decl_scope,
                                TyKind *elem, int *widen,
                                int *refuse_id, TyKind *refuse_kind,
                                const char **refuse_why, int *all_arrays) {
  TyKind first = TY_UNKNOWN;
  int heterogeneous = 0, all_scalar = 1, npush = 0;
  int all_boxable = 1;
  int arrays_only = 1;
  int unboxable_id = -1; TyKind unboxable_kind = TY_UNKNOWN;

  /* Prefer pushes written in the declaration's own scope. A push in another
     method can share the bare name without sharing the local; the old
     whole-program scan let that collide. If there are no same-scope pushes
     (a captured local pushed inside a lambda, say), keep the old global scan. */
  int scope_pushes = 0;
  if (decl_scope) {
    int same = 0, all_arrays = 1;
    for (int id = 0; id < g->nt->count; id++) {
      if (nt_kind(g->nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(g->nt, id, "name");
      if (!nm || !(sp_streq(nm, "<<") || sp_streq(nm, "push") || sp_streq(nm, "unshift"))) continue;
      int recv = nt_ref(g->nt, id, "receiver");
      if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
      const char *rn = nt_str(g->nt, recv, "name");
      if (!rn || !sp_streq(rn, varname)) continue;
      if (comp_scope_of(g->c, id) != decl_scope) continue;
      same++;
      int argc = 0; const int *argv = call_args(g->nt, id, &argc);
      for (int a = 0; a < argc; a++)
        if (!ty_is_array(comp_ntype(g->c, argv[a])) &&
            !ty_is_obj_array(comp_ntype(g->c, argv[a])))
          all_arrays = 0;
    }
    /* Array-only pushes keep the whole-program scan: a same-scope array push
       can be a partially inferred nested element, while other scopes' pushes
       are what widen it to a spellable Array(SpValue). */
    scope_pushes = same > 0 && !all_arrays;
  }

  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "<<") || sp_streq(nm, "push") || sp_streq(nm, "unshift"))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    if (scope_pushes && decl_scope && comp_scope_of(g->c, id) != decl_scope) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    for (int a = 0; a < argc; a++) {
      TyKind et = comp_ntype(g->c, argv[a]);
      npush++;
      if (!ty_is_array(et) && !ty_is_obj_array(et)) arrays_only = 0;
      if (!cr_is_scalar_elem(et)) all_scalar = 0;
      if (!cr_boxable_elem(et)) {
        all_boxable = 0;
        if (unboxable_id < 0) { unboxable_id = id; unboxable_kind = et; }
      }
      if (first == TY_UNKNOWN) first = et;
      else if (et != first) heterogeneous = 1;
    }
  }

  /* Index writes to the same local: remember whether one exists and whether its
     value kind disagrees with the pushed element. */
  int has_aset = 0, aset_id = -1, aset_disagrees = 0; TyKind aset_kind = TY_UNKNOWN;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !sp_streq(nm, "[]=")) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    if (scope_pushes && decl_scope && comp_scope_of(g->c, id) != decl_scope) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc < 2) continue;
    TyKind vt = comp_ntype(g->c, argv[1]);
    if (!has_aset) { has_aset = 1; aset_id = id; aset_kind = vt; }
    if (first != TY_UNKNOWN && vt != first) aset_disagrees = 1;
  }

  *elem = first;
  *widen = 0;
  *refuse_id = -1;
  *refuse_kind = TY_UNKNOWN;
  *refuse_why = NULL;
  if (all_arrays) *all_arrays = arrays_only && npush > 0;
  if (!CR_POLY_CONTAINERS || npush == 0) return;   /* pre-P21, or no push to pin from */

  if (heterogeneous) {
    if (!all_scalar && !all_boxable) {
      *refuse_id = unboxable_id; *refuse_kind = unboxable_kind;
      *refuse_why = "a heterogeneous array whose element has no boxed representation";
      return;
    }
    if (!has_aset) { *widen = 1; return; }   /* heterogeneous (boxable) -> widen */
    *refuse_id = aset_id; *refuse_kind = aset_kind;
    *refuse_why = "an index write to an array widened by heterogeneous pushes";
    return;
  }
  if (has_aset && aset_disagrees) {
    *refuse_id = aset_id; *refuse_kind = aset_kind;
    *refuse_why = "an index write whose value type disagrees with the array's element type";
  }
}

/* Does a NON-EMPTY array literal bound to `name` receive a store whose element
   kind disagrees with the literal's own? Ruby widens the array in place; a
   Crystal literal types itself, so the later store would not build. The
   emitter answers it by boxing the carrier, the same Array(SpValue) the
   empty-literal pin uses. Only a HOMOGENEOUS scalar literal is widened: a
   literal that is already a union types itself, and a non-scalar element has
   its own representation. Pushes, `<<`, `concat` and index writes in the
   declaration's scope count (the pinned carrier's store arms box and grow). */
static int cr_literal_store_widens(CrGen *g, int val, const char *name, int decl_id) {
  if (!name || val < 0) return 0;
  int n = 0; const int *els = nt_arr(g->nt, val, "elements", &n);
  if (n == 0) return 0;
  TyKind lit = TY_UNKNOWN;
  for (int i = 0; i < n; i++) {
    if (nt_kind(g->nt, els[i]) == NK_SplatNode) return 0;
    TyKind et = comp_ntype(g->c, els[i]);
    if (!cr_is_scalar_elem(et)) return 0;
    if (lit == TY_UNKNOWN) lit = et;
    else if (et != lit) return 0;
  }
  if (lit == TY_UNKNOWN) return 0;
  Scope *ds = comp_scope_of(g->c, decl_id);
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "push") || sp_streq(nm, "<<") ||
                 sp_streq(nm, "unshift") || sp_streq(nm, "prepend") ||
                 sp_streq(nm, "insert") || sp_streq(nm, "concat") ||
                 sp_streq(nm, "[]=") || sp_streq(nm, "map!") ||
                 sp_streq(nm, "collect!"))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, name)) continue;
    if (ds && comp_scope_of(g->c, id) != ds) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    /* Only a single-INDEX store widens; a slice store (`a[1..2] = [...]`, the
       three-argument form) is refused on a widened receiver, so it must not
       turn one into the boxed carrier. */
    if (sp_streq(nm, "[]=") &&
        (argc != 2 || comp_ntype(g->c, argv[0]) != TY_INT)) continue;
    int is_concat = sp_streq(nm, "concat");
    int is_insert = sp_streq(nm, "insert");
    int is_aset = sp_streq(nm, "[]=");
    /* `map!`/`collect!` REPLACE every element with the block's answer: like a
       push, a block answering a foreign kind widens the receiver (the pinned
       carrier's arm boxes each result, unboxing the element the block reads). */
    if (sp_streq(nm, "map!") || sp_streq(nm, "collect!")) {
      int blk = nt_ref(g->nt, id, "block");
      if (blk < 0) continue;
      int tail = cr_tail_stmt(g, nt_ref(g->nt, blk, "body"));
      if (tail < 0) continue;
      TyKind bt = comp_ntype(g->c, tail);
      if (bt != TY_UNKNOWN && bt != TY_POLY && bt != lit &&
          cr_boxable_elem(bt)) return 1;
      continue;
    }
    for (int a = 0; a < argc; a++) {
      if ((is_insert || is_aset) && a == 0) continue;  /* the INDEX, not a value */
      TyKind at = comp_ntype(g->c, argv[a]);
      if (is_concat) {
        /* `concat` takes an ARRAY: it widens the element only when the
           source's own element kind differs. A literal argument's element is
           read from the AST (the analyzer calls a one-element symbol/float
           literal poly, which would hide the disagreement). A non-array
           argument (Ruby raises TypeError) is left to its own path. */
        TyKind ae = TY_UNKNOWN;
        if (nt_kind(g->nt, argv[a]) == NK_ArrayNode) {
          int an = 0; const int *aels = nt_arr(g->nt, argv[a], "elements", &an);
          if (an > 0) ae = comp_ntype(g->c, aels[0]);
        } else if (ty_is_array(at)) {
          ae = ty_array_elem(at);
        }
        if (ae == TY_UNKNOWN || ae == TY_POLY || ae == TY_POLY_ARRAY) continue;
        if (ae != lit && cr_boxable_elem(ae)) return 1;
        continue;
      }
      if (at != lit && cr_boxable_elem(at)) return 1;
    }
  }
  return 0;
}

/* The Crystal element spelling of a local's homogeneous array-literal
   initializer, or 0. The ANALYZER type of such a local is the post-mutation
   one (`c.map! { |s| s.length }` reads back as Int), so the element the block
   reads has to come from the literal itself. */
static int cr_literal_local_elem(CrGen *g, const char *name, int at_node, Buf *out) {
  if (!name) return 0;
  Scope *ds = comp_scope_of(g->c, at_node);
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_LocalVariableWriteNode) continue;
    const char *n = nt_str(g->nt, id, "name");
    if (!n || !sp_streq(n, name)) continue;
    if (ds && comp_scope_of(g->c, id) != ds) continue;
    int val = nt_ref(g->nt, id, "value");
    if (val < 0 || nt_kind(g->nt, val) != NK_ArrayNode) continue;
    int n2 = 0; const int *els = nt_arr(g->nt, val, "elements", &n2);
    if (n2 == 0) return 0;
    TyKind et = comp_ntype(g->c, els[0]);
    if (!cr_boxable_elem(et)) return 0;
    for (int i = 1; i < n2; i++)
      if (comp_ntype(g->c, els[i]) != et) return 0;
    return cr_map_type(g, et, out);
  }
  return 0;
}

/* Same idea for a bare `Hash.new` bound to a new local: Crystal cannot infer K
   and V from an argument-less constructor, so take them from the first `h[k] = v`
   store to that variable. Returns 0 when no store pins both. */
static int cr_find_stored_kv(CrGen *g, const char *varname, TyKind *k, TyKind *v) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !sp_streq(nm, "[]=")) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc < 2) continue;
    *k = comp_ntype(g->c, argv[0]);
    *v = comp_ntype(g->c, argv[1]);
    if (*k != TY_UNKNOWN && *v != TY_UNKNOWN) return 1;
  }
  return 0;
}

/* The key type of the first `h[...]` read of local `varname`, for a
   `Hash.new { ... }` whose only key evidence is reads (no `h[k] = v` store).
   Whole-program and name-keyed, matching cr_find_stored_kv beside it. */
static int cr_find_hash_read_key(CrGen *g, const char *varname, TyKind *k) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !sp_streq(nm, "[]")) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc != 1) continue;
    TyKind t = comp_ntype(g->c, argv[0]);
    if (t != TY_UNKNOWN && t != TY_POLY) { *k = t; return 1; }
  }
  return 0;
}

/* A concrete Array(T) spelling for a store's array-literal value, used when a
   default hash's V is the analyzer's poly array but the literal elements share a
   concrete kind (`y[:k] = [:v]`). */
static int cr_stored_array_v(CrGen *g, const char *varname, Buf *v) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "[]=") || sp_streq(nm, "store"))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc < 2 || nt_kind(g->nt, argv[1]) != NK_ArrayNode) continue;
    int n = 0; const int *els = nt_arr(g->nt, argv[1], "elements", &n);
    if (n == 0) continue;
    TyKind et = TY_UNKNOWN;
    int ok = 1;
    for (int i = 0; i < n && ok; i++) {
      TyKind t = comp_ntype(g->c, els[i]);
      if (t == TY_UNKNOWN || t == TY_POLY) ok = 0;
      else if (i == 0) et = t;
      else if (et != t) ok = 0;
    }
    Buf eb; memset(&eb, 0, sizeof eb);
    if (ok && cr_map_type(g, et, &eb)) {
      buf_printf(v, "Array(%s)", eb.p);
      free(eb.p);
      return 1;
    }
    free(eb.p);
  }
  return 0;
}

/* The key type of the first `h.merge({...})` argument, for a default hash whose
   own key evidence is only the block assignment. */
static int cr_find_hash_merge_key(CrGen *g, const char *varname, TyKind *k) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !sp_streq(nm, "merge")) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc < 1 || nt_kind(g->nt, argv[0]) != NK_HashNode) continue;
    int en = 0; const int *els = nt_arr(g->nt, argv[0], "elements", &en);
    if (en < 1) continue;
    int key = nt_ref(g->nt, els[0], "key");
    TyKind t = key >= 0 ? comp_ntype(g->c, key) : TY_UNKNOWN;
    if (t != TY_UNKNOWN && t != TY_POLY) { *k = t; return 1; }
  }
  return 0;
}

/* The type of a block's single tail expression, when it is concrete. Used for
   `Hash.new { ... }` where the default value's type comes from the block. */
static int cr_hash_block_ret(CrGen *g, int block, TyKind *v) {
  int body = nt_ref(g->nt, block, "body");
  int last = cr_tail_stmt(g, body);
  if (last < 0) last = cr_single_expr(g->nt, body);
  if (last < 0) return 0;
  /* A default block that writes through its hash answers the stored value:
     `hash[k] = expr` is a CallNode whose own type may stay unresolved, so take
     the value operand's type. */
  if (nt_kind(g->nt, last) == NK_CallNode) {
    const char *nm = nt_str(g->nt, last, "name");
    if (nm && (sp_streq(nm, "[]=") || sp_streq(nm, "store"))) {
      int argc = 0; const int *argv = call_args(g->nt, last, &argc);
      if (argc >= 2) {
        TyKind at = comp_ntype(g->c, argv[1]);
        if (at != TY_UNKNOWN && at != TY_POLY) { *v = at; return 1; }
      }
    }
  }
  TyKind t = comp_ntype(g->c, last);
  if (t == TY_UNKNOWN || t == TY_POLY) return 0;
  *v = t;
  return 1;
}

/* Map a default-hash block's array-valued tail to a concrete Crystal array
   type when all of its literal elements share a concrete scalar kind. The
   analyzer has no TY_SYM_ARRAY, so `hash[k] = [k]` otherwise stays a poly array
   that cr_map_type cannot spell. */
static int cr_default_hash_array_v(CrGen *g, int block, Buf *v) {
  int body = nt_ref(g->nt, block, "body");
  int last = cr_tail_stmt(g, body);
  if (last < 0) last = cr_single_expr(g->nt, body);
  if (last < 0) return 0;
  if (nt_kind(g->nt, last) == NK_CallNode) {
    const char *nm = nt_str(g->nt, last, "name");
    if (nm && (sp_streq(nm, "[]=") || sp_streq(nm, "store"))) {
      int argc = 0; const int *argv = call_args(g->nt, last, &argc);
      if (argc >= 2) last = argv[1];
    }
  }
  if (nt_kind(g->nt, last) != NK_ArrayNode) return 0;
  int n = 0; const int *els = nt_arr(g->nt, last, "elements", &n);
  if (n == 0) return 0;
  TyKind et = TY_UNKNOWN;
  for (int i = 0; i < n; i++) {
    TyKind t = comp_ntype(g->c, els[i]);
    if (t == TY_UNKNOWN || t == TY_POLY) return 0;
    if (i == 0) et = t;
    else if (et != t) return 0;
  }
  Buf eb; memset(&eb, 0, sizeof eb);
  if (!cr_map_type(g, et, &eb)) { free(eb.p); return 0; }
  buf_printf(v, "Array(%s)", eb.p);
  free(eb.p);
  return 1;
}

/* True when a Hash.new block's tail is a Crystal Int32-returning size read.
   The analyzer types Ruby integers as TY_INT (Int64), but `s.size` is Int32 in
   Crystal; a `Hash(K, Int64).new do ... end` then rejects the block. Only used
   when no store already fixed V. */
static int cr_hash_block_int32(CrGen *g, int block) {
  int body = nt_ref(g->nt, block, "body");
  int last = cr_tail_stmt(g, body);
  if (last < 0) last = cr_single_expr(g->nt, body);
  if (last < 0 || nt_kind(g->nt, last) != NK_CallNode) return 0;
  const char *n = nt_str(g->nt, last, "name");
  return n && (sp_streq(n, "size") || sp_streq(n, "length") ||
               sp_streq(n, "bytesize") || sp_streq(n, "count"));
}

/* Emit ` : Type` when t is concrete, nothing otherwise. */
static void cr_emit_type_ann(CrGen *g, TyKind t, Buf *b) {
  Buf tmp; memset(&tmp, 0, sizeof tmp);
  if (cr_map_type(g, t, &tmp)) { buf_printf(b, " : %s", tmp.p); }
  free(tmp.p);
}

/* A parameter's type annotation. Like cr_emit_type_ann, but a parameter some
   call site hands nil (LocalVar.nullable_int) is written with Crystal's `?`:
   the analyzer kept its Int/Float slot (the nil is not a separate element type)
   and merely marked the slot nilable, and `Int64?` is exactly Ruby's
   Integer-or-nil. The param reaches here only when a call passes nil, so it was
   already a hard build error as a plain `Int64`. */
static void cr_emit_param_ann(CrGen *g, Scope *s, const char *name,
                              LocalVar *lv, TyKind t, Buf *b) {
  /* A parameter a call site passes a literal nil to must accept nil, or the
     emitted call cannot compile ("expected argument #1 to 'up' to be String,
     not Nil"); Ruby's body decides what nil means from there (a guard narrows
     it, an unguarded use raises at run time exactly as in Ruby). The
     analyzer's own nil marker only exists for the Int/Float nil bit. */
  int nilable = (lv && lv->nullable_int) || cr_param_is_nilable(g, s, name);
  if (cr_param_is_spstr(g, s, name)) {
    buf_puts(b, nilable ? " : (String | SpStr)?" : " : String | SpStr");
    return;
  }
  Buf tmp; memset(&tmp, 0, sizeof tmp);
  if (cr_map_type(g, t, &tmp)) {
    /* `X?` binds to the last member of a union, so parenthesize a union. */
    if (nilable && tmp.p && strchr(tmp.p, '|')) buf_printf(b, " : (%s)?", tmp.p);
    else if (nilable) buf_printf(b, " : %s?", tmp.p);
    else buf_printf(b, " : %s", tmp.p);
  }
  free(tmp.p);
}

/* The inferred type of local `name` in the scope that owns node `id`, or
   TY_UNKNOWN. A local's widened type lives on its LocalVar, not on the read or
   write node, so a poly binding is only visible through the analyzer's scope. */
static TyKind cr_local_type(CrGen *g, int id, const char *name) {
  Scope *sc = comp_scope_of(g->c, id);
  LocalVar *lv = name ? scope_local(sc, name) : NULL;
  return lv ? lv->type : TY_UNKNOWN;
}

/* True when `id` is a plain single-index read (`a[i]` / `h[k]`) -- the index
   read that hands back an element/key value rather than a slice (`a[1..2]`,
   `a[i, j]`, `s[re, 1]`). */
static int argc_1_index_read(CrGen *g, int id) {
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !sp_streq(nm, "[]")) return 0;
  int argc = 0;
  call_args(g->nt, id, &argc);
  if (argc != 1) return 0;
  int argv = -1;
  const int *args = call_args(g->nt, id, &argc);
  if (!args) return 0;
  argv = args[0];
  return nt_kind(g->nt, argv) != NK_RangeNode;
}

/* True when a receiver node emits an SpValue: a read of a poly local -- which
   the local-slot half of P22 boxes by TYPE, either a nameset-pinned wide
   container holder or a plain poly local -- dispatches through the seam; a
   poly COMPOUND (`if`/`case`) emits a raw union, not an SpValue, so
   `cr_is_poly(comp_ntype)` alone cannot decide whether boxed dispatch applies
   -- using it there called `sp_send`/`sp_nil?` on a union (`undefined method
   'sp_send' for Array(String)`).
   From the container rung: an INDEX READ out of a registered wide container
   (Array(SpValue) / Hash(SpValue, SpValue)) also hands back an SpValue, so a
   receiver like `banks[0].n` must dispatch through the runtime seam exactly
   like a poly local does. */
static int cr_ivar_assigned_in_init(CrGen *g, ClassInfo *ci, const char *name);

static int cr_recv_boxed(CrGen *g, int recv) {
  if (recv < 0) return 0;
  /* A pinned container -- a registered local or ivar, or a constant whose own
     initializer is a bare empty container -- is a boxed carrier: for an ivar it
     is the declared Array(SpValue)/Hash(...), agreed between the decl annotation
     and the init literal by the empty-pin scans on both sides. A BARE LITERAL
     receiver is deliberately not claimed here (it is not a slot any declaration
     pins, and claiming it would wrap a container VALUE in a boundary box); the
     store gates ask cr_recv_pin_kind, which does include it. */
  NodeKind rk = nt_kind(g->nt, recv);
  if (rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode ||
      rk == NK_ConstantReadNode) {
    if (cr_recv_pin_kind(g, recv)) return 1;
  }
  if (rk == NK_LocalVariableReadNode) {
    const char *rn = nt_str(g->nt, recv, "name");
    if (rn && cr_pin_has(g, &g->poly_elems, recv, rn))
      return 1;
    return CR_POLY_LOCALS && rn && cr_is_poly(cr_local_type(g, recv, rn));
  }
  /* A poly IVAR the class assigns is declared `SpValue` and reads as a boxed
     value; an ivar it never assigns is `T?` (not an SpValue read). */
  if (rk == NK_InstanceVariableReadNode && CR_POLY_IVARS) {
    const char *rn = nt_str(g->nt, recv, "name");
    Scope *sc0 = comp_scope_of(g->c, recv);
    int cid0 = (sc0 && sc0->class_id >= 0) ? sc0->class_id : g->cur_class;
    if (rn && cid0 >= 0 && cid0 < g->c->nclasses) {
      ClassInfo *ci0 = &g->c->classes[cid0];
      for (int i0 = 0; i0 < ci0->nivars; i0++)
        if (ci0->ivars[i0] && sp_streq(ci0->ivars[i0], rn) &&
            cr_is_poly(ci0->ivar_types[i0]) &&
            cr_ivar_assigned_in_init(g, ci0, ci0->ivars[i0]))
          return 1;
    }
  }
  /* A call whose callee answers a pinned-container ELEMENT is itself an
     SpValue: a call on IT dispatches (`c.bank(2).n`). The scoped key guards
     against a same-named method elsewhere with a different return nature.
     Misses fall through to the aref/empty-literal checks below. */
  if (CR_POLY_CONTAINERS && nt_kind(g->nt, recv) == NK_CallNode) {
    const char *cn = nt_str(g->nt, recv, "name");
    if (cn) {
      int cr0 = nt_ref(g->nt, recv, "receiver");
      Scope *cs = cr_callee_scope(g, cn,
                                  cr0 >= 0 ? comp_ntype(g->c, cr0) : TY_UNKNOWN,
                                  cr0 < 0);
      if (cs) {
        char k[160];
        cr_pin_scope_key(k, sizeof k, cs, cn);
        if (nameset_has(&g->returns_boxed, k)) return 1;
      }
    }
  }
  if (CR_POLY_CONTAINERS && nt_kind(g->nt, recv) == NK_CallNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "[]") && argc_1_index_read(g, recv)) {
    int arecv = nt_ref(g->nt, recv, "receiver");
    return cr_recv_pin_kind(g, arecv) != 0;
  }
  return 0;
}

/* True when `id` is a BOXED, non-nilable SpValue whose Ruby truthiness the
   language's own `||`/`&&` cannot see: a boxed nil is truthy in Crystal, so
   `a || b` would answer the box instead of b. These operands go through the
   runtime's sp_or/sp_and, which ask the box (the same truthiness `if x` uses).
   Excluded: a naked pinned container (Array(SpValue)/Hash(..), always truthy
   and not an SpValue), and an index read of a pinned container -- that read is
   emitted `[]?` under the nil_ok this lowering sets, so Crystal's own nil
   already answers the truthiness. */
static int cr_or_needs_truthy(CrGen *g, int id) {
  if (id < 0 || !cr_node_is_spvalue(g, id)) return 0;
  if (cr_recv_pin_kind(g, id)) return 0;   /* a naked container: truthy, native */
  if (nt_kind(g->nt, id) == NK_CallNode && argc_1_index_read(g, id)) {
    int r = nt_ref(g->nt, id, "receiver");
    TyKind rt = r >= 0 ? comp_ntype(g->c, r) : TY_UNKNOWN;
    if (ty_is_hash(rt) || ty_is_array(rt)) return 0;
  }
  return 1;
}

/* True when `id` emits an SpValue already, so a boundary box must NOT wrap it
   again. That is a boxed local read (CR_POLY_LOCALS) or a boxed ivar read whose
   declared type is poly and is therefore declared SpValue (CR_POLY_IVARS). */
static int cr_node_is_spvalue(CrGen *g, int id) {
  if (id < 0) return 0;
  if (cr_recv_boxed(g, id)) return 1;
  if (CR_POLY_IVARS && nt_kind(g->nt, id) == NK_InstanceVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    return n && cr_is_poly(cr_ivar_type(g, n));
  }
  return 0;
}

/* The declared type of ivar `name` (leading @ included) on the class being
   emitted, or TY_UNKNOWN. */
static TyKind cr_ivar_type(CrGen *g, const char *name) {
  if (g->cur_class < 0 || g->cur_class >= g->c->nclasses) return TY_UNKNOWN;
  ClassInfo *ci = &g->c->classes[g->cur_class];
  for (int i = 0; i < ci->nivars; i++)
    if (ci->ivars[i] && name && sp_streq(ci->ivars[i], name)) return ci->ivar_types[i];
  return TY_UNKNOWN;
}

/* The two contexts Crystal cannot host an instance variable in: a class
   (singleton) method has no instance on which to store it, and top-level main
   has no object at all. Refuse by name instead of emitting `@x` and letting
   Crystal reject it with "instance_vars are not yet allowed in metaclasses" or
   "can't use instance variables at the top level". */
static int cr_refuse_ivar_context(CrGen *g, int id) {
  Scope *sc = comp_scope_of(g->c, id);
  if (sc && sc->is_cmethod) {
    cr_mark_unsupported(g, id,
      "an instance variable in a class method (`def self.…`): Crystal has no metaclass instance storage");
    return 1;
  }
  /* Ruby's top-level `def` is a private method on Object, so an `@x` inside one
     is still main's ivar -- Crystal has no object to hold it, and a top-level
     method cannot declare one ("can't use instance variables at the top
     level"). `class_id == -1` is exactly the free-function/top-level scope, so
     both spellings are named here rather than shipped as invalid Crystal. */
  if (sc && sc->class_id == -1) {
    cr_mark_unsupported(g, id,
      "a top-level instance variable: Crystal's main has no object to hold it");
    return 1;
  }
  return 0;
}

/* The methods a Ruby-mutable SpStr answers. Only reads pinned as SpStr bypass
   the String-immutability refusals; a plain String still refuses them. */
static int cr_spstr_mutator(const char *n) {
  return sp_streq(n, "<<") || sp_streq(n, "concat") ||
         sp_streq(n, "replace") || sp_streq(n, "upcase!") ||
         sp_streq(n, "downcase!") || sp_streq(n, "capitalize!") ||
         sp_streq(n, "strip!") || sp_streq(n, "chomp!") ||
         sp_streq(n, "reverse!") || sp_streq(n, "succ!") ||
         sp_streq(n, "sub!") || sp_streq(n, "gsub!") ||
         sp_streq(n, "insert") || sp_streq(n, "clear") ||
         sp_streq(n, "[]") || sp_streq(n, "[]=");
}

static int cr_value_is_spstr(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_value_is_spstr(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    return n && nameset_has(&g->spstr_locals, n);
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    int recv = nt_ref(g->nt, id, "receiver");
    if (nm && sp_streq(nm, "+@") && recv >= 0) {
      TyKind t = comp_ntype(g->c, recv);
      return t == TY_STRING || t == TY_STRBUF;
    }
    if (nm && recv < 0) {
      Scope *cs = cr_callee_scope(g, nm, TY_UNKNOWN, 1);
      if (cs) {
        char key[192];
        cr_pin_scope_key(key, sizeof key, cs, nm);
        if (nameset_has(&g->spstr_returns, key)) return 1;
      }
    }
  }
  return 0;
}

/* May this expression be an SpStr inside a union? Used by is_a?(String) on a
   mixed container element. */
static int cr_value_may_spstr(CrGen *g, int id) {
  if (id < 0) return 0;
  if (cr_value_is_spstr(g, id)) return 1;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_value_may_spstr(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    return n && nameset_has(&g->spstr_maybe, n);
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    if (nm && (sp_streq(nm, "[]") || sp_streq(nm, "first") || sp_streq(nm, "last")))
      return cr_value_may_spstr(g, nt_ref(g->nt, id, "receiver"));
  }
  if (k == NK_ArrayNode) {
    int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
    for (int i = 0; i < n; i++) if (cr_value_may_spstr(g, els[i])) return 1;
  }
  if (k == NK_HashNode) {
    int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(g->nt, els[i]) == NK_AssocNode &&
          cr_value_may_spstr(g, nt_ref(g->nt, els[i], "value"))) return 1;
  }
  return 0;
}

static int cr_read_may_spstr(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  return n && nameset_has(&g->spstr_maybe, n);
}

/* 1 = an Array whose elements are SpStr, 2 = a Hash whose values are SpStr. */
static int cr_value_mut_container(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_value_mut_container(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    if (!n) return 0;
    if (nameset_has(&g->spstr_arrays, n)) return 1;
    if (nameset_has(&g->spstr_hashes, n)) return 2;
    return 0;
  }
  if (k == NK_ArrayNode) {
    int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
    if (n == 0) return 0;
    for (int i = 0; i < n; i++)
      if (!cr_value_is_spstr(g, els[i])) return 0;
    return 1;
  }
  if (k == NK_HashNode) {
    int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
    if (n == 0) return 0;
    for (int i = 0; i < n; i++) {
      if (nt_kind(g->nt, els[i]) != NK_AssocNode) return 0;
      if (!cr_value_is_spstr(g, nt_ref(g->nt, els[i], "value"))) return 0;
    }
    return 2;
  }
  return 0;
}

static int cr_read_is_spstr(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  return n && nameset_has(&g->spstr_locals, n);
}

/* True when the read is a user METHOD parameter whose analyzer slot is the
   heterogeneous boxed hash. Its emitted type is Hash(SpValue, SpValue), so a
   store must box both operands. A default-hash block parameter has the same
   analyzer kind but is emitted as a concrete Hash(K, V); it is excluded. */
/* True when `node` is a plain String literal, or a local whose ONLY write in its
   scope is one. Crystal interns such literals (two occurrences are one object),
   while Ruby makes each literal a distinct frozen String, so object identity
   between two of these is not the same answer in the two languages. */
static int cr_str_literal_value(CrGen *g, int node) {
  if (node < 0) return 0;
  if (nt_kind(g->nt, node) == NK_StringNode) return 1;
  if (nt_kind(g->nt, node) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, node, "name");
  Scope *sc = comp_scope_of(g->c, node);
  if (!n || !sc) return 0;
  int seen = 0, lit = 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(g->nt, id, "name");
    if (!wn || !sp_streq(wn, n)) continue;
    if (comp_scope_of(g->c, id) != sc) continue;
    seen++;
    int v = nt_ref(g->nt, id, "value");
    if (v >= 0 && nt_kind(g->nt, v) == NK_StringNode) lit = 1;
  }
  return seen == 1 && lit;
}

/* The key/value kinds a typed hash kind holds, or 0 when the kind carries a
   boxed (poly) side or is not a hash at all. */
static int cr_hash_kv(TyKind t, TyKind *k, TyKind *v) {
  switch (t) {
    case TY_STR_INT_HASH: *k = TY_STRING; *v = TY_INT;    return 1;
    case TY_STR_STR_HASH: *k = TY_STRING; *v = TY_STRING; return 1;
    case TY_INT_INT_HASH: *k = TY_INT;    *v = TY_INT;    return 1;
    case TY_INT_STR_HASH: *k = TY_INT;    *v = TY_STRING; return 1;
    default: return 0;
  }
}

/* True when a store of `key`/`val` into a receiver of kind `ht` cannot type
   check: Ruby widens the hash, while the emitted Hash(K, V) rejects the pair.
   A boxed side (the *_POLY_HASH kinds) and a mismatched-kind STRBUF value are
   deliberately NOT claimed -- the runtime helpers box those. */
static int cr_hash_store_mismatch(CrGen *g, TyKind ht, int key, int val) {
  TyKind hk, hv;
  if (!cr_hash_kv(ht, &hk, &hv)) return 0;
  TyKind kt = comp_ntype(g->c, key), vt = comp_ntype(g->c, val);
  if (kt == TY_UNKNOWN || vt == TY_UNKNOWN) return 0;
  int key_ok = (kt == hk);
  int val_ok = (vt == hv) || (hv == TY_STRING && (vt == TY_STRBUF || vt == TY_STRING));
  /* A string-ish key is fine for a String-keyed hash even when the value was
     read out of a mutable slot. */
  if (hk == TY_STRING && (kt == TY_STRBUF || kt == TY_STRING)) key_ok = 1;
  return !(key_ok && val_ok);
}

static int cr_recv_poly_hash_param(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  Scope *sc = comp_scope_of(g->c, recv);
  LocalVar *lv = (n && sc) ? scope_local(sc, n) : NULL;
  return lv && lv->is_param && !lv->is_block_param &&
         lv->type == TY_POLY_POLY_HASH;
}

/* A merge/merge_empty call on a default hash preserves the default Proc, so a
   local bound to its result is a default hash too: its missing-key reads must
   use `[]` as well. */
static int cr_value_default_hash_preserve(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !(sp_streq(nm, "merge") || sp_streq(nm, "merge_empty"))) return 0;
  int recv = nt_ref(g->nt, id, "receiver");
  return recv >= 0 && cr_local_default_hash(g, recv);
}

/* True when the read is a local created by `Hash.new { ... }`: a missing key
   runs the block, so the index read must use `[]`, not `[]?`. */
static int cr_local_default_hash(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  return n && nameset_has(&g->default_hashes, n);
}

/* True when the first push to local `varname` is an SpStr value. */
static int cr_pushed_spstr(CrGen *g, const char *varname) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "<<") || sp_streq(nm, "push") || sp_streq(nm, "unshift"))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    for (int a = 0; a < argc; a++)
      if (cr_value_is_spstr(g, argv[a])) return 1;
  }
  return 0;
}

/* The key kind of an empty Hash whose first store/push carries an SpStr value
   (`h = {}; h.store(:k, +"h")`). Returns 0 when no such store exists. */
static int cr_stored_spstr_key(CrGen *g, const char *varname, TyKind *key) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "store") || sp_streq(nm, "[]="))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc < 2) continue;
    if (!cr_value_is_spstr(g, argv[1])) continue;
    *key = comp_ntype(g->c, argv[0]);
    return 1;
  }
  return 0;
}

/* Does this hash local get a value-mutating block (`h.each_value { |x| x << ... }`)? */
static int cr_hash_values_mutated(CrGen *g, const char *varname) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !(sp_streq(nm, "each") || sp_streq(nm, "each_value") ||
                 sp_streq(nm, "each_pair") || sp_streq(nm, "values"))) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, varname)) continue;
    int blk = nt_ref(g->nt, id, "block");
    if (blk < 0) continue;
    int body = nt_ref(g->nt, blk, "body");
    Scope *bs = body >= 0 ? comp_scope_of(g->c, body) : NULL;
    for (int c = 0; c < g->nt->count; c++) {
      if (nt_kind(g->nt, c) != NK_CallNode) continue;
      if (bs && comp_scope_of(g->c, c) != bs) continue;
      const char *mn = nt_str(g->nt, c, "name");
      if (mn && cr_spstr_mutator(mn)) return 1;
    }
  }
  return 0;
}

static int cr_read_mut_container(CrGen *g, int recv) {
  if (recv < 0) return 0;
  if (nt_kind(g->nt, recv) == NK_LocalVariableReadNode)
    return cr_value_mut_container(g, recv);
  /* `h.values` over a mutable-value Hash answers Array(SpStr). */
  if (nt_kind(g->nt, recv) == NK_CallNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "values")) {
    int h = nt_ref(g->nt, recv, "receiver");
    if (h >= 0 && cr_value_mut_container(g, h) == 2) return 1;
  }
  return 0;
}

/* Pre-emission scan: does this expression evaluate to an SpStr? The scan uses
   its own scope-qualified local set because the emission-time set is built as
   scopes are emitted. */
static int cr_scan_is_spstr(CrGen *g, int id, NameSet *locals) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_scan_is_spstr(g, nt_ref(g->nt, id, "body"), locals);
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    if (!n) return 0;
    char key[192];
    cr_pin_scope_key(key, sizeof key, comp_scope_of(g->c, id), n);
    if (nameset_has(locals, key)) return 1;
    return nameset_has(&g->spstr_params, key);
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    int recv = nt_ref(g->nt, id, "receiver");
    if (nm && recv >= 0) {
      TyKind rt = comp_ntype(g->c, recv);
      if (sp_streq(nm, "+@") && (rt == TY_STRING || rt == TY_STRBUF)) return 1;
      if (sp_streq(nm, "dup") && cr_scan_is_spstr(g, recv, locals)) return 1;
      if (sp_streq(nm, "+") && cr_scan_is_spstr(g, recv, locals)) return 1;
      if (sp_streq(nm, "new") &&
          nt_kind(g->nt, recv) == NK_ConstantReadNode &&
          sp_streq(nt_str(g->nt, recv, "name"), "String")) {
        int argc = 0; const int *argv = call_args(g->nt, id, &argc);
        if (argc == 1 &&
            (comp_ntype(g->c, argv[0]) == TY_STRING ||
             comp_ntype(g->c, argv[0]) == TY_STRBUF)) return 1;
      }
    }
    if (nm && recv < 0) {
      Scope *cs = cr_callee_scope(g, nm, TY_UNKNOWN, 1);
      if (cs) {
        char key[192];
        cr_pin_scope_key(key, sizeof key, cs, nm);
        if (nameset_has(&g->spstr_returns, key)) return 1;
      }
    }
  }
  return 0;
}

/* If a user method receives an SpStr at a String parameter, emit the parameter
   as `String | SpStr` so the call typechecks and the shared identity survives.
   The scan is a small local-write fixpoint plus one call-site walk. */
static void cr_ns_add_key(NameSet *s, const char *key, int *changed) {
  if (nameset_has(s, key)) return;
  char *dup = malloc(strlen(key) + 1);
  if (!dup) return;
  strcpy(dup, key);
  nameset_add(s, dup);
  if (changed) *changed = 1;
}

static Scope *cr_constructor_scope(CrGen *g, const char *name, int recv) {
  if (!name || !sp_streq(name, "new") || recv < 0) return NULL;
  if (nt_kind(g->nt, recv) != NK_ConstantReadNode) return NULL;
  const char *cn = nt_str(g->nt, recv, "name");
  int ci = cn ? comp_class_index(g->c, cn) : -1;
  if (ci < 0) return NULL;
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (sc->class_id == ci && !sc->is_cmethod && sc->def_node >= 0 &&
        sc->name && sp_streq(sc->name, "initialize"))
      return sc;
  }
  return NULL;
}

/* A String|SpStr parameter is ANNOTATED in the emitted signature, so every call
   site has to pass a String-ish value. A call that passes a DEFINITE non-string
   (a user object whose `to_s` the body calls, an Integer, ...) would not build;
   dropping the mark lets the parameter monomorphize per call site, which is
   what the Ruby body needs. An unknown/poly argument may still be a String at
   run time and never unmarks. */
static void cr_spstr_param_prune(CrGen *g) {
  if (g->spstr_params.n == 0) return;
  NameSet drop; memset(&drop, 0, sizeof drop);
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (!sc->pnames || sc->nparams <= 0) continue;
    for (int pi = 0; pi < sc->nparams; pi++) {
      const char *pn = sc->pnames[pi];
      if (!pn) continue;
      char key[192];
      cr_pin_scope_key(key, sizeof key, sc, pn);
      if (!nameset_has(&g->spstr_params, key)) continue;
      for (int id = 0; id < g->nt->count; id++) {
        if (nt_kind(g->nt, id) != NK_CallNode) continue;
        const char *nm = nt_str(g->nt, id, "name");
        if (!nm) continue;
        int recv = nt_ref(g->nt, id, "receiver");
        int argc = 0; const int *argv = call_args(g->nt, id, &argc);
        if (pi >= argc) continue;
        TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
        Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
        if (!callee) callee = cr_constructor_scope(g, nm, recv);
        if (callee != sc) continue;
        TyKind at = comp_ntype(g->c, argv[pi]);
        if (at == TY_STRING || at == TY_STRBUF) continue;
        if (at == TY_UNKNOWN || at == TY_POLY || cr_is_poly(at)) continue;
        if (!ty_is_object(at)) continue;
        /* The parameter is mutated as a mutable String in the body (that is
           what marked it), so its emitted signature is the
           String | SpStr union — and that signature cannot take an object. The
           body would need per-call-site specialization with the mutable-String
           treatment on top, which the representation does not carry. */
        cr_mark_unsupported(g, id,
          "a String parameter that is mutated as a mutable String and also "
          "called with a non-String value (the emitted String | SpStr signature "
          "cannot take the object)");
        nameset_add_copy(&drop, key);
        break;
      }
    }
  }
  if (drop.n == 0) { free(drop.names); return; }
  NameSet kept; memset(&kept, 0, sizeof kept);
  for (int i = 0; i < g->spstr_params.n; i++) {
    const char *k = g->spstr_params.names[i];
    if (!nameset_has(&drop, k)) nameset_add(&kept, k);
  }
  free(g->spstr_params.names);
  g->spstr_params = kept;
  for (int j = 0; j < drop.n; j++) free(drop.names[j]);
  free(drop.names);
}

static void cr_scan_spstr_params(CrGen *g) {
  NameSet locals; memset(&locals, 0, sizeof locals);
  for (int round = 0; round < 4; round++) {
    int changed = 0;
    for (int id = 0; id < g->nt->count; id++) {
      if (nt_kind(g->nt, id) != NK_LocalVariableWriteNode) continue;
      const char *n = nt_str(g->nt, id, "name");
      int val = nt_ref(g->nt, id, "value");
      if (!n || !cr_scan_is_spstr(g, val, &locals)) continue;
      char key[192];
      cr_pin_scope_key(key, sizeof key, comp_scope_of(g->c, id), n);
      if (!nameset_has(&locals, key)) {
        char *dup = malloc(strlen(key) + 1);
        if (dup) { strcpy(dup, key); nameset_add(&locals, dup); changed = 1; }
      }
    }
    if (!changed) break;
  }
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || (nm[0] == '_' && nm[1] == '_')) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
    if (!callee) callee = cr_constructor_scope(g, nm, recv);
    if (!callee) {
      /* A call on a class value/union receiver has no single callee scope in the
         analyzer, but the program-flat name is still the method a String|SpStr
         argument must fit. Mark every same-name scope's String parameter. */
      for (int s = 1; s < g->c->nscopes; s++) {
        Scope *sc = &g->c->scopes[s];
        if (!sc->name || sc->def_node < 0 || !sp_streq(sc->name, nm)) continue;
        for (int aa = 0; aa < argc && aa < sc->nparams; aa++) {
          if (!cr_scan_is_spstr(g, argv[aa], &locals)) continue;
          const char *pn = sc->pnames ? sc->pnames[aa] : NULL;
          LocalVar *lv = pn ? scope_local(sc, pn) : NULL;
          if (!lv || (lv->type != TY_STRING && lv->type != TY_STRBUF)) continue;
          char key[192];
          cr_pin_scope_key(key, sizeof key, sc, pn);
          if (!nameset_has(&g->spstr_params, key)) {
            char *dup = malloc(strlen(key) + 1);
            if (dup) { strcpy(dup, key); nameset_add(&g->spstr_params, dup); }
          }
        }
      }
      continue;
    }
    if (!callee->pnames) continue;
    for (int aa = 0; aa < argc && aa < callee->nparams; aa++) {
      if (!cr_scan_is_spstr(g, argv[aa], &locals)) continue;
      const char *pn = callee->pnames[aa];
      if (!pn) continue;
      char key[192];
      cr_pin_scope_key(key, sizeof key, callee, pn);
      if (!nameset_has(&g->spstr_params, key)) {
        char *dup = malloc(strlen(key) + 1);
        if (dup) { strcpy(dup, key); nameset_add(&g->spstr_params, dup); }
      }
    }
  }
  /* A method whose tail is a parameter or an SpStr-preserving `dup`/`+` answers
     an SpStr; a call to it can seed further parameters and container pins. */
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (!sc->name || sc->def_node < 0 || sc->body < 0) continue;
    int n = 0; const int *a = nt_arr(g->nt, sc->body, "body", &n);
    int last = n > 0 ? a[n - 1] : -1;
    if (last < 0 || !cr_scan_is_spstr(g, last, &locals)) continue;
    char key[192];
    cr_pin_scope_key(key, sizeof key, sc, sc->name);
    if (!nameset_has(&g->spstr_returns, key)) {
      char *dup = malloc(strlen(key) + 1);
      if (dup) { strcpy(dup, key); nameset_add(&g->spstr_returns, dup); }
    }
  }
  /* A String parameter whose own body mutates it may receive an SpStr even when
     the call argument's type is only a union; make the signature a union too. */
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (!sc->def_node || !sc->pnames) continue;
    for (int pi = 0; pi < sc->nparams; pi++) {
      const char *pn = sc->pnames[pi];
      LocalVar *lv = pn ? scope_local(sc, pn) : NULL;
      if (!lv) continue;
      int mutated = 0;
      for (int c = 0; c < g->nt->count && !mutated; c++) {
        if (nt_kind(g->nt, c) != NK_CallNode) continue;
        if (comp_scope_of(g->c, c) != sc) continue;
        const char *mn = nt_str(g->nt, c, "name");
        if (!mn || !sp_streq(mn, "<<")) continue;
        int argc2 = 0; const int *argv2 = call_args(g->nt, c, &argc2);
        if (argc2 < 1) continue;
        TyKind at = comp_ntype(g->c, argv2[0]);
        if (at != TY_STRING && at != TY_STRBUF) continue;
        int r = nt_ref(g->nt, c, "receiver");
        if (r >= 0 && nt_kind(g->nt, r) == NK_LocalVariableReadNode &&
            sp_streq(nt_str(g->nt, r, "name"), pn)) mutated = 1;
      }
      if (!mutated) continue;
      char key[192];
      cr_pin_scope_key(key, sizeof key, sc, pn);
      if (!nameset_has(&g->spstr_params, key)) {
        char *dup = malloc(strlen(key) + 1);
        if (dup) { strcpy(dup, key); nameset_add(&g->spstr_params, dup); }
      }
    }
  }
  for (int round = 0; round < 64; round++) {
    int changed = 0;
    for (int id = 0; id < g->nt->count; id++) {
      if (nt_kind(g->nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(g->nt, id, "name");
      if (!nm || (nm[0] == '_' && nm[1] == '_')) continue;
      int recv = nt_ref(g->nt, id, "receiver");
      int argc = 0; const int *argv = call_args(g->nt, id, &argc);
      TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
      Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
    if (!callee) callee = cr_constructor_scope(g, nm, recv);
      if (!callee || !callee->pnames) continue;
      for (int a = 0; a < argc && a < callee->nparams; a++) {
        const char *cpn = callee->pnames[a];
        if (!cpn) continue;
        char ck[192];
        cr_pin_scope_key(ck, sizeof ck, callee, cpn);
        int callee_spstr = nameset_has(&g->spstr_params, ck);
        int arg_spstr = cr_scan_is_spstr(g, argv[a], &locals);
        if (callee_spstr && nt_kind(g->nt, argv[a]) == NK_LocalVariableReadNode) {
          const char *an = nt_str(g->nt, argv[a], "name");
          if (an) {
            char ak[192];
            cr_pin_scope_key(ak, sizeof ak, comp_scope_of(g->c, argv[a]), an);
            cr_ns_add_key(&g->spstr_params, ak, &changed);
          }
        }
        if (arg_spstr && !callee_spstr)
          cr_ns_add_key(&g->spstr_params, ck, &changed);
      }
    }
    if (!changed) break;
  }
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_InstanceVariableWriteNode) continue;
    const char *iv = nt_str(g->nt, id, "name");
    if (!iv) continue;
    if (!cr_scan_is_spstr(g, nt_ref(g->nt, id, "value"), &locals)) continue;
    Scope *sc = comp_scope_of(g->c, id);
    if (!sc || sc->class_id < 0) continue;
    char key[192];
    snprintf(key, sizeof key, "c%d@%s", sc->class_id, iv);
    cr_ns_add_key(&g->spstr_ivars, key, NULL);
  }
  /* Any mark whose call sites disagree with the annotation is dropped HERE,
     after every marking source has run. */
  cr_spstr_param_prune(g);
  for (int i = 0; i < locals.n; i++) free(locals.names[i]);
  free(locals.names);
}

static int cr_param_is_spstr(CrGen *g, Scope *s, const char *name) {
  if (!s || !name) return 0;
  char key[192];
  cr_pin_scope_key(key, sizeof key, s, name);
  return nameset_has(&g->spstr_params, key);
}

static int cr_param_is_nilable(CrGen *g, Scope *s, const char *name) {
  if (!s || !name) return 0;
  char key[192];
  cr_pin_scope_key(key, sizeof key, s, name);
  return nameset_has(&g->nilable_params, key);
}

/* A Ruby method parameter accepts nil. The Crystal annotation comes from the
   analyzer's inferred parameter type, which is nilable only for the Int/Float
   nil bit (the C backend's representation), so a visible call site that passes
   a literal nil used to emit Crystal that cannot compile ("expected argument #1
   to 'up' to be String, not Nil"). Mark that parameter so its annotation
   becomes `T?`; the Ruby body still decides what nil means there. Only a
   literal nil is a trigger -- a nilable local's flow is the analyzer's
   business, and widening every parameter that could be nil would make the
   Crystal dispatch dynamic for no measured gain. */
static void cr_scan_nilable_params(CrGen *g) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || (nm[0] == '_' && nm[1] == '_')) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (!argv || argc <= 0) continue;
    int any_nil = 0;
    for (int a = 0; a < argc && !any_nil; a++)
      if (nt_kind(g->nt, argv[a]) == NK_NilNode) any_nil = 1;
    if (!any_nil) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
    if (!callee) callee = cr_constructor_scope(g, nm, recv);
    /* A class/module-method call (`M.maybe(nil)`) does not resolve through the
       receiver's inferred type (a constant has no object class), so match the
       scope by the class the constant names. */
    if (!callee && recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode) {
      const char *cn = nt_str(g->nt, recv, "name");
      int ci = cn ? comp_class_index(g->c, cn) : -1;
      for (int si = 1; ci >= 0 && si < g->c->nscopes && !callee; si++) {
        Scope *c2 = &g->c->scopes[si];
        if (c2->class_id == ci && c2->def_node >= 0 && c2->name &&
            sp_streq(c2->name, nm)) callee = c2;
      }
    }
    if (!callee || !callee->pnames) continue;
    for (int a = 0; a < argc && a < callee->nparams; a++) {
      if (nt_kind(g->nt, argv[a]) != NK_NilNode) continue;
      const char *cpn = callee->pnames[a];
      if (!cpn) continue;
      char ck[192];
      cr_pin_scope_key(ck, sizeof ck, callee, cpn);
      cr_ns_add_key(&g->nilable_params, ck, NULL);
    }
  }
}

static int cr_ivar_is_spstr(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name) return 0;
  int cid = (int)(ci - g->c->classes);
  char key[192];
  snprintf(key, sizeof key, "c%d@%s", cid, name);
  return nameset_has(&g->spstr_ivars, key);
}


static int cr_read_is_spstr_param(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  return n && cr_param_is_spstr(g, comp_scope_of(g->c, recv), n);
}

/* Emit `id` as an SpValue, always through `sp_box`. The overloads make this
   correct for every case: a value that is ALREADY an SpValue (a boxed local
   read, a `sp_send` result) hits the identity overload, a scalar or a Crystal
   union of Raw members hits the `Raw -> SpValue` overload, and a user object
   hits its per-class `sp_box` overload.

   It must NOT skip the call for a poly-typed node: a poly-typed *compound*
   expression (`x = if c then 1 else "s" end`) emits a raw `Int64 | String`
   union -- its branches are not boxed -- so assuming "poly means already
   SpValue" left the union assigned to an `SpValue` slot, a Crystal error. Only
   a leaf that is genuinely an SpValue is idempotent here, and the overload
   handles that case. */
static void cr_emit_boxed(CrGen *g, int id, Buf *b) {
  buf_puts(b, "sp_box(");
  cr_emit_expr(g, id, b);
  buf_puts(b, ")");
}

/* The runtime unbox function for a concrete scalar kind, or NULL when the kind
   has no boxed form (a union, a user object, a container). A read of a boxed
   local that the analyzer narrowed to one of these is unboxed through it. */
static const char *cr_unbox_fn(TyKind t) {
  switch (t) {
    case TY_INT:    return "sp_unbox_i";
    case TY_FLOAT:  return "sp_unbox_f";
    case TY_STRING:
    case TY_STRBUF: return "sp_unbox_s";
    case TY_SYMBOL: return "sp_unbox_sym";
    case TY_BOOL:   return "sp_unbox_b";
    default:        return NULL;
  }
}

/* The Crystal spelling of a global's slot. A poly CONTAINER has a real Crystal
   type (Array(SpValue) / Hash(K, SpValue)), so the slot keeps it rather than
   boxing the whole container into SpValue -- a boxed array would need an unbox
   at every push/index/`nil?` use. `cr_map_type` declines these kinds for
   EXPRESSIONS on purpose (a read is unboxed at its use), so the container
   spellings are written here, for the slot only. Returns 0 when the slot has no
   concrete type and so holds the boxed SpValue. */
static int cr_glob_slot_type(CrGen *g, int gi, Buf *b) {
  if (!g || gi < 0 || gi >= g->nglobs) return 0;
  switch (g->glob_types[gi]) {
    case TY_POLY_ARRAY:      buf_puts(b, "Array(SpValue)"); return 1;
    case TY_POLY_POLY_HASH:  buf_puts(b, "Hash(SpValue, SpValue)"); return 1;
    case TY_STR_POLY_HASH:   buf_puts(b, "Hash(String, SpValue)"); return 1;
    case TY_SYM_POLY_HASH:   buf_puts(b, "Hash(Symbol, SpValue)"); return 1;
    default: break;
  }
  return cr_map_type(g, g->glob_types[gi], b);
}

/* True when a global's SpGlob slot holds the boxed SpValue: the analyzer saw a
   poly value, or the recorded kind has no concrete Crystal type at all (nil,
   unknown). The declaration and every read/write must agree on this test -- the
   declaration already falls back to SpValue when `cr_glob_slot_type` declines,
   and a write that did not box for such a kind shipped a raw `nil`/value into
   an `SpValue` setter (a build error). */
static int cr_glob_poly(CrGen *g, int gi) {
  if (!g || gi < 0 || gi >= g->nglobs) return 0;
  if (g->glob_types[gi] == TY_POLY) return 1;
  Buf tb; memset(&tb, 0, sizeof tb);
  int concrete = cr_glob_slot_type(g, gi, &tb);
  free(tb.p);
  return !concrete;
}

/* Emit a predicate in a boolean context. Crystal requires a Bool where Ruby
   accepts any value (only nil and false are falsy), so a widened predicate
   asks its SpValue for truthiness. Used for if/unless/while/until only -- `a ||
   b` is NOT a condition: Ruby's `||` answers the operand VALUE, so rewriting it
   to a boolean would change the result. */
/* The index of a global in the emitted SpGlob module, or -1. */
static int cr_glob_index(CrGen *g, const char *n) {
  if (!n) return -1;
  for (int i = 0; i < g->nglobs; i++)
    if (g->globs[i] && sp_streq(g->globs[i], n)) return i;
  return -1;
}

/* True when `id` is a read of a global whose SpGlob slot is the boxed SpValue. */
static int cr_recv_boxed_global(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_GlobalVariableReadNode) return 0;
  int gi = cr_glob_index(g, nt_str(g->nt, id, "name"));
  return gi >= 0 ? cr_glob_poly(g, gi) : 0;
}

/* True when `id` evaluates to an SpValue whose Ruby truthiness Crystal's own
   conditions cannot see: a boxed local read, or a POLY global (its SpGlob slot
   is an SpValue, and a boxed nil is truthy in Crystal). */
static int cr_cond_boxed(CrGen *g, int id) {
  if (id < 0) return 0;
  if (cr_recv_boxed_global(g, id)) return 1;
  /* A pinned container read is the NAKED Array(SpValue)/Hash(SpValue,SpValue)
     carrier, not an SpValue: `cr_recv_boxed` calls it a boxed carrier because
     its ELEMENTS are boxed, but Crystal's own nil/truthiness already answers
     for the container itself (`picked && picked[idx]` on a nilable Hash). */
  if (cr_recv_pin_kind(g, id)) return 0;
  return cr_recv_boxed(g, id);
}

static void cr_emit_cond(CrGen *g, int id, Buf *b) {
  /* Only a boxed SpValue needs the runtime truthiness: `if x` on a boxed poly
     local. A poly-typed `&&`/comparison emits a `Bool | Nil` union, and Crystal
     accepts that directly AS A CONDITION while narrowing its operands; boxing it
     (`sp_box((m && m[1]...)).truthy?`) both mis-called truthy? on a Bool union
     and lost the nil-narrowing of `m` in the then-branch. */
  if (cr_cond_boxed(g, id)) {
    cr_emit_recv(g, id, b);
    buf_puts(b, ".truthy?");
    return;
  }
  /* A concrete global slot is `T?` and an unset global is nil, which Ruby reads
     as falsy: the condition must NOT assert the read (`$pgid ? -$pgid : ...`
     would raise NilAssertionError instead of taking the else branch). */
  if (nt_kind(g->nt, id) == NK_GlobalVariableReadNode) {
    int sav = g->nil_ok; g->nil_ok = 1;
    cr_emit_expr(g, id, b);
    g->nil_ok = sav;
    return;
  }
  NodeKind ck = nt_kind(g->nt, id);
  /* `(a && b)` parses as a parenthesised STATEMENT list; unwrap a single one so
     the &&/|| arms below see the operands. */
  if (ck == NK_ParenthesesNode) {
    int body = nt_ref(g->nt, id, "body");
    if (body >= 0 && nt_kind(g->nt, body) == NK_StatementsNode) {
      int bn = 0; const int *bst = nt_arr(g->nt, body, "body", &bn);
      body = (bn == 1 && bst) ? bst[0] : -1;
    }
    if (body >= 0 && (nt_kind(g->nt, body) == NK_AndNode ||
                      nt_kind(g->nt, body) == NK_OrNode)) {
      buf_puts(b, "(");
      cr_emit_cond(g, body, b);
      buf_puts(b, ")");
      return;
    }
  }
  /* `a && b` / `a || b` whose VALUE can be one of those boxes: the answer is
     Ruby truthiness, so ask each side. Both sides keep their own spelling (a
     plain local still narrows through Crystal's own condition). */
  if (ck == NK_AndNode || ck == NK_OrNode) {
    int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
    if (cr_cond_boxed(g, l) || cr_cond_boxed(g, r)) {
      buf_puts(b, "(");
      cr_emit_cond(g, l, b);
      buf_puts(b, ck == NK_AndNode ? " && " : " || ");
      cr_emit_cond(g, r, b);
      buf_puts(b, ")");
      return;
    }
  }
  cr_emit_expr(g, id, b);
}

/* The scope of the user method a call resolves to, or NULL. Mirrors
   cr_user_method_ok's resolution (top-level/bare, or the receiver's class). */
static Scope *cr_callee_scope(CrGen *g, const char *name, TyKind rt, int bare) {
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, name)) continue;
    if (bare && (sc->class_id == -1 || sc->class_id == g->cur_class)) return sc;
    if (!bare && ty_is_object(rt) && sc->class_id == ty_object_class(rt)) return sc;
  }
  return NULL;
}

/* The callee of a call NODE, including the class-method call cr_callee_scope
   does not claim: `A.defaults` has a class VALUE as its receiver, which is not
   an object type, and its scope is the one marked is_cmethod on the named class.
   The return-shape pin (returns_cont) has to follow the value through that
   spelling too, or `h = A.defaults` binds a Hash(SpValue, SpValue) no store gate
   knows about and `h["k"] = 1` emits an unboxed key. */
static Scope *cr_callee_scope_of_node(CrGen *g, const char *name, int call) {
  int rrecv = nt_ref(g->nt, call, "receiver");
  Scope *cs = cr_callee_scope(g, name,
                              rrecv >= 0 ? comp_ntype(g->c, rrecv) : TY_UNKNOWN,
                              rrecv < 0);
  if (cs || rrecv < 0 || nt_kind(g->nt, rrecv) != NK_ConstantReadNode) return cs;
  const char *rnm = nt_str(g->nt, rrecv, "name");
  if (!rnm) return NULL;
  for (int i = 0; i < g->c->nclasses; i++) {
    if (!g->c->classes[i].name || !sp_streq(g->c->classes[i].name, rnm)) continue;
    for (int s = 1; s < g->c->nscopes; s++) {
      Scope *sc = &g->c->scopes[s];
      if (sc->class_id == i && sc->is_cmethod && sc->name && sp_streq(sc->name, name))
        return sc;
    }
  }
  return NULL;
}

/* True when the callee's parameter `idx` has a widened (poly) type, so a
   concrete argument at that position must be boxed. */
static int cr_param_poly(Scope *callee, int idx) {
  if (!callee || idx < 0 || idx >= callee->nparams) return 0;
  const char *pn = callee->pnames ? callee->pnames[idx] : NULL;
  LocalVar *lv = pn ? scope_local(callee, pn) : NULL;
  return lv && cr_is_poly(lv->type);
}

/* The scope-composed key for the pin-flow pre-pass's registrations. The decl
   wedges register the BARE name (P21's own shipped policy, which a nested
   block's push must still see), so the pre-pass must NOT -- two callees'
   `memo` parameters are different slots: `def fill(memo)` gets Int pushes and
   `def spread(xs, memo)` a pinned container. The pre-pass therefore registers
   under "<scope>@<name>", where the scope pointer text is stable for one
   compile; every gate checks both forms, so a wedge-backed pin and a
   flow-backed pin can coexist without one widening the other's pushes. */
static void cr_pin_scope_key(char *out, size_t n, Scope *sc, const char *name) {
  snprintf(out, n, "%lu@%s", (unsigned long)(size_t)sc, name ? name : "");
}
static void cr_pin_add_scope(CrGen *g, NameSet *s, Scope *sc, const char *name) {
  if (!sc || !name) return;
  /* NameSet stores the pointer verbatim: the key must outlive the set. */
  char k[160];
  cr_pin_scope_key(k, sizeof k, sc, name);
  nameset_add_copy(s, k);
}
/* Register a local pin under the declaration's scope. Falling back to the bare
   name only when no scope is available keeps the existing behavior for the
   top level while preventing same-named locals in different methods from
   sharing a boxed-container pin. */
static void cr_pin_add_local(CrGen *g, NameSet *s, int node, const char *name) {
  if (!name) return;
  Scope *sc = comp_scope_of(g->c, node);
  if (sc) cr_pin_add_scope(g, s, sc, name);
  else nameset_add(s, name);
}

/* The empty-literal pin for a class's ivar: the first `@x = []` write inside a
   method of THIS class whose value is a bare empty container pins the ivar to
   the boxed spelling. The decl emitter must answer the SAME question the init
   writer answers, or Crystal rejects the class with
   "instance variable '@x' of C must be Array(Rom), not Array(SpValue)" -- the
   decl's own narrowing (an object-array kind from the index stores) and the
   boxed init disagreed exactly there. Writes are attributed by the scope's
   owning class (Scope.class_id), matching every other ivar consult. Returns
   0/1/2 like cr_empty_literal_kind. */
static int cr_ivar_empty_pin(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name) return 0;
  int cidx = (int)(ci - g->c->classes);
  if (cidx < 0 || cidx >= g->c->nclasses) return 0;
  if (g->pin_depth >= 3) return 0;
  g->pin_depth++;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_InstanceVariableWriteNode) continue;
    const char *wn = nt_str(g->nt, id, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    Scope *sc = comp_scope_of(g->c, id);
    if (!sc || sc->class_id != cidx) continue;
    int v = nt_ref(g->nt, id, "value");
    int k = cr_empty_literal_kind(g, v);
    if (!k) k = cr_cond_empty_literal_kind(g, v);
    /* The pin follows the value: `@y = @x` and `@items = items()` carry the
       boxed container the right-hand side already emits, exactly as a literal
       does, so the decl and the writer agree about the spelling. */
    if (!k) k = cr_recv_pin_kind(g, v);
    if (k) { g->pin_depth--; return k; }
  }
  g->pin_depth--;
  return 0;
}

/* The class-scoped key for pinned IVARS: an ivar name repeats across classes,
   so a bare name cannot key one. `cur_class` is the same context every ivar
   write and read resolves through (cr_ivar_type), so the key is stable for one
   compile and does not collide with the "%lu@%s" scope keys above. */
static void cr_pin_ivar_key(char *out, size_t n, CrGen *g, const char *name) {
  snprintf(out, n, "c%d@%s", g->cur_class, name ? name : "");
}
static void cr_pin_add_ivar(CrGen *g, NameSet *s, const char *name) {
  if (g->cur_class < 0 || !name) return;
  char k[160];
  cr_pin_ivar_key(k, sizeof k, g, name);
  nameset_add_copy(s, k);
}
static int cr_pin_has_ivar(CrGen *g, NameSet *s, int node) {
  const char *rn = nt_str(g->nt, node, "name");
  if (!rn) return 0;
  if (g->cur_class >= 0) {
    char k[160];
    cr_pin_ivar_key(k, sizeof k, g, rn);
    if (nameset_has(s, k)) return 1;
  }
  /* A consult before body emission (the pin-flow pre-pass) has no registration
     to read: fall back to the same write-scan the decl emitter uses, and keep
     the set question honest -- an array pin does not answer a hash consult. */
  Scope *sc = comp_scope_of(g->c, node);
  int cid = sc ? sc->class_id : -1;
  if (cid < 0 || cid >= g->c->nclasses) return 0;
  int want = (s == &g->poly_hashes) ? 2 : 1;
  return cr_ivar_empty_pin(g, &g->c->classes[cid], rn) == want;
}

/* The pinned-carrier kind of an ivar of an EXPLICIT class: the registration the
   write path made under its own emit-time class (the key spells that class) plus
   the class's write scan for a consult that runs before the body is emitted.
   Needed when the value crosses classes: an attr getter's `@arr` is what the
   CALLER's store writes into, while `cur_class` at the consult is the caller's. */
static int cr_ivar_pin_kind_in(CrGen *g, int class_id, const char *ivar) {
  if (class_id < 0 || class_id >= g->c->nclasses || !ivar) return 0;
  char k[176];
  snprintf(k, sizeof k, "c%d@%s", class_id, ivar);
  if (nameset_has(&g->poly_arrays, k)) return 1;
  if (nameset_has(&g->poly_hashes, k)) return 2;
  return cr_ivar_empty_pin(g, &g->c->classes[class_id], ivar);
}
/* Gate-side check: the decl wedges' bare name, or a flow-pre-pass's scoped
   key for the node's own scope. */
static int cr_pin_has(CrGen *g, NameSet *s, int node, const char *name) {
  if (!name) return 0;
  if (nameset_has(s, name)) return 1;
  Scope *sc = comp_scope_of(g->c, node);
  if (!sc) return 0;
  char k[160];
  cr_pin_scope_key(k, sizeof k, sc, name);
  return nameset_has(s, k);
}

/* True when every use of a local bound to a literal array tolerates a nil
   element: the value goes to p/puts/print/inspect, or it is the receiver of a
   collection method whose answer is not fed to a concrete operation. Used by
   cr_scan_gap_arrays before widening the element type. */
static int cr_gap_read_ok(CrGen *g, const int *par, int read) {
  const NodeTable *nt = g->nt;
  int p1 = par ? par[read] : -1;
  if (p1 < 0) return 0;
  NodeKind k1 = nt_kind(nt, p1);
  const char *t1 = nt_type(nt, p1);
  /* A read consumed for its TRUTHINESS (an if/unless/while/until predicate, an
     `&&`/`||` operand) or handed back by `return` is nil-tolerant: Ruby's nil
     is falsy there and a returned nil is a legal value. */
  if (k1 == NK_IfNode || k1 == NK_UnlessNode || k1 == NK_WhileNode ||
      k1 == NK_UntilNode) {
    if (nt_ref(nt, p1, "predicate") == read) return 1;
  }
  if (k1 == NK_AndNode || k1 == NK_OrNode) {
    if (nt_ref(nt, p1, "left") == read || nt_ref(nt, p1, "right") == read)
      return 1;
  }
  if (k1 == NK_ReturnNode) return 1;
  /* Prism wraps a call's/return's value in an ArgumentsNode: a read there is
     the value of a `return`, or the predicate/operand of a condition. */
  if (t1 && sp_streq(t1, "ArgumentsNode")) {
    int gp = par ? par[p1] : -1;
    NodeKind gk = gp >= 0 ? nt_kind(nt, gp) : NK_NONE;
    if (gk == NK_ReturnNode || gk == NK_IfNode || gk == NK_UnlessNode ||
        gk == NK_WhileNode || gk == NK_UntilNode || gk == NK_AndNode ||
        gk == NK_OrNode)
      return 1;
  }
  /* A read that is an element of an array LITERAL handed straight to a print or
     inspect is only rendered, so nil is tolerated there too. */
  if (k1 == NK_ArrayNode) {
    int pa = par[p1];
    const char *ta = pa >= 0 ? nt_type(nt, pa) : NULL;
    if (ta && sp_streq(ta, "ArgumentsNode")) {
      int pc = par[pa];
      const char *nc = (pc >= 0 && nt_kind(nt, pc) == NK_CallNode) ? nt_str(nt, pc, "name") : NULL;
      if (nc && (sp_streq(nc, "p") || sp_streq(nc, "puts") || sp_streq(nc, "print") ||
                 sp_streq(nc, "pp") || sp_streq(nc, "inspect")))
        return 1;
    }
    return 0;
  }
  /* The value of a `next` inside a block handed to a PREDICATE iterator is
     consumed for its truthiness (Ruby's select/reject/any?/all?/none?/one?/
     find/detect/count), so a nil there is the answer "false", not a missing
     value: `next v if i.zero?` with `v = nil` must not assert. A `next` under
     map/collect feeds the element type instead and stays unsafe. */
  if (k1 == NK_NextNode || (t1 && sp_streq(t1, "ArgumentsNode"))) {
    int nx = -1;
    if (k1 == NK_NextNode) nx = p1;
    else {
      int pa = par ? par[p1] : -1;
      if (pa >= 0 && nt_kind(nt, pa) == NK_NextNode) nx = pa;
    }
    if (nx >= 0) {
      int b = nx;
      while (b >= 0 && nt_kind(nt, b) != NK_BlockNode) b = par ? par[b] : -1;
      int cb = b >= 0 && par ? par[b] : -1;
      const char *cn = (cb >= 0 && nt_kind(nt, cb) == NK_CallNode) ? nt_str(nt, cb, "name") : NULL;
      if (cn && (sp_streq(cn, "select") || sp_streq(cn, "reject") ||
                 sp_streq(cn, "filter") || sp_streq(cn, "any?") ||
                 sp_streq(cn, "all?") || sp_streq(cn, "none?") ||
                 sp_streq(cn, "one?") || sp_streq(cn, "find") ||
                 sp_streq(cn, "detect") || sp_streq(cn, "count")))
        return 1;
      return 0;
    }
  }
  if (t1 && sp_streq(t1, "ArgumentsNode")) {
    int p2 = par[p1];
    const char *n2 = (p2 >= 0 && nt_kind(nt, p2) == NK_CallNode) ? nt_str(nt, p2, "name") : NULL;
    return n2 && (sp_streq(n2, "p") || sp_streq(n2, "puts") || sp_streq(n2, "print") ||
                  sp_streq(n2, "pp") || sp_streq(n2, "inspect") ||
                  sp_streq(n2, "zip") || sp_streq(n2, "zip?"));
  }
  if (k1 != NK_CallNode) return 0;
  const char *n = nt_str(nt, p1, "name");
  if (!n) return 0;
  int recv = nt_ref(nt, p1, "receiver");
  if (recv == read) {
    static const char *const OK[] = {
      "[]", "at", "first", "last", "fetch", "compact", "size", "length",
      "empty?", "inspect", "to_s", "zip", "zip?", "each", "each_with_index",
      "map", "select", "reject", "sort", "min", "max", "join", "include?",
      "nil?", "dup", "[]=", "<<", "push", "concat", NULL };
    int known = 0;
    for (int i = 0; OK[i]; i++) if (sp_streq(n, OK[i])) { known = 1; break; }
    if (!known) return 0;
    int value_read = sp_streq(n, "[]") || sp_streq(n, "at") || sp_streq(n, "first") ||
                     sp_streq(n, "last") || sp_streq(n, "fetch") || sp_streq(n, "min") ||
                     sp_streq(n, "max");
    if (!value_read) return 1;
    int p2 = par[p1];
    if (p2 < 0) return 0;
    NodeKind k2 = nt_kind(nt, p2);
    if (k2 == NK_StatementsNode) return 1;        /* value discarded */
    const char *t2 = nt_type(nt, p2);
    /* the condition of a `case ... when a[i]`: the subject is compared with
       `===`, so a nil hole is an ordinary value there. */
    if (t2 && sp_streq(t2, "WhenNode")) return 1;
    if (t2 && sp_streq(t2, "ArgumentsNode")) {
      int p3 = par[p2];
      const char *n3 = (p3 >= 0 && nt_kind(nt, p3) == NK_CallNode) ? nt_str(nt, p3, "name") : NULL;
      if (n3 && (sp_streq(n3, "p") || sp_streq(n3, "puts") || sp_streq(n3, "print") ||
                 sp_streq(n3, "pp") || sp_streq(n3, "inspect")))
        return 1;
      /* an OPERAND of a comparison (`nil == a[1]`, and the `===` a case's
         `when a[1]` lowers to): the nil arm is an ordinary value there. */
      if (n3 && (sp_streq(n3, "==") || sp_streq(n3, "!=") || sp_streq(n3, "===") ||
                 sp_streq(n3, "equal?") || sp_streq(n3, "eql?")))
        return 1;
      /* the condition of a `case ... when a[i]`: the subject is compared with
         `===`, so a nil hole is an ordinary value there. */
      return p3 >= 0 && nt_kind(nt, p3) == NK_CaseNode;
    }
    /* A nil hole read into a COMPARISON or a nil test is tolerated: Ruby's
       `a[1] == nil` / `a[1] === Tag.new(1)` answer from the nil arm, and
       Crystal's union `==`/`===` do the same. `a[1].v` is NOT in this set (a
       method call on the element needs the concrete type) and stays unsafe. */
    if (k2 == NK_CallNode) {
      const char *n2b = nt_str(nt, p2, "name");
      if (n2b && (sp_streq(n2b, "==") || sp_streq(n2b, "!=") || sp_streq(n2b, "===") ||
                  sp_streq(n2b, "equal?") || sp_streq(n2b, "eql?") || sp_streq(n2b, "nil?")))
        return 1;
    }
    return 0;
  }
  /* handed to zip as its partner array: nilable elements are exactly what the
     zip padding expects. */
  return sp_streq(n, "zip") || sp_streq(n, "zip?");
}

/* True when every read of `name` in `sc` tolerates nil (or it is never read):
   the target of a multiple assignment may then be emitted as `[i]?`. */
static int cr_target_all_nil_safe(CrGen *g, const int *par, Scope *sc, const char *name) {
  if (!name) return 0;
  for (int x = 0; x < g->nt->count; x++) {
    if (nt_kind(g->nt, x) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, x, "name");
    if (!rn || !sp_streq(rn, name) || comp_scope_of(g->c, x) != sc) continue;
    if (!cr_gap_read_ok(g, par, x)) return 0;
  }
  return 1;
}

/* A local bound to a literal array and stored at a literal index past the
   literal's length: Ruby pads the holes with nil, while Crystal's Array(T)
   cannot hold one. Mark the local (scope@name) when it is the only binding and
   every read tolerates nil, so the declaration can widen to Array(T?) and the
   store can use sp_arr_gap_store. Anything else keeps today's spelling rather
   than risk a nil leaking into a concrete operation. */
static void cr_scan_gap_arrays(CrGen *g) {
  const NodeTable *nt = g->nt;
  const int *par = g->parent;
  for (int w = 0; w < nt->count; w++) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    const char *nm = nt_str(nt, w, "name");
    int val = nt_ref(nt, w, "value");
    if (!nm || val < 0) continue;
    int lit = nt_kind(nt, val) == NK_ArrayNode;
    int en = 0; const int *els = NULL;
    if (lit) {
      els = nt_arr(nt, val, "elements", &en);
      if (en <= 0 || !els) continue;
    }
    /* A literal has a known length, so a store past it proves the hole. A
       binding from a call (`a = s.bytes`, `a = s.split`) has no length, so a
       positive literal index may land past the end and the element type has to
       carry nil. The emitted element type is left to Crystal in that case (it
       may be narrower than the analyzer's Ruby kind, e.g. String#bytes is
       Array(UInt8)); sp_nilable only adds the nil arm. */
    TyKind vt0 = comp_ntype(g->c, val);
    if (!lit && !ty_is_array(vt0)) continue;
    Buf el; memset(&el, 0, sizeof el);
    int conc = cr_array_elem_type(g, vt0, &el);
    free(el.p);
    /* A literal of user-class objects is typed TY_POLY_ARRAY at the NODE while
       the LOCAL carries the narrowed TY_OBJ_ARRAY that names the element class
       (`[Tag.new(1)]` -> Array(Tag)); ask the local when the node has no
       concrete element. */
    if (!conc && lit) {
      TyKind lt = cr_local_type(g, w, nm);
      if (lt != vt0) {
        Buf el2; memset(&el2, 0, sizeof el2);
        if (cr_array_elem_type(g, lt, &el2)) { conc = 1; vt0 = lt; }
        free(el2.p);
      }
    }
    if (!conc) continue;
    int spstr = 0;
    for (int i = 0; lit && i < en && !spstr; i++)
      if (nt_kind(nt, els[i]) == NK_StringNode && cr_value_is_spstr(g, els[i])) spstr = 1;
    if (spstr) continue;
    Scope *sc = comp_scope_of(g->c, w);
    int writes = 0;
    for (int x = 0; x < nt->count; x++) {
      if (nt_kind(nt, x) != NK_LocalVariableWriteNode) continue;
      const char *xn = nt_str(nt, x, "name");
      if (!xn || !sp_streq(xn, nm) || comp_scope_of(g->c, x) != sc) continue;
      writes++;
    }
    if (writes != 1) continue;
    int gap = 0;
    for (int x = 0; x < nt->count && !gap; x++) {
      if (nt_kind(nt, x) != NK_CallNode) continue;
      const char *cn = nt_str(nt, x, "name");
      if (!cn || !sp_streq(cn, "[]=")) continue;
      int r = nt_ref(nt, x, "receiver");
      if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) continue;
      const char *rn = nt_str(nt, r, "name");
      if (!rn || !sp_streq(rn, nm) || comp_scope_of(g->c, r) != sc) continue;
      int an = 0; const int *av = call_args(nt, x, &an);
      if (an != 2 || !av || nt_kind(nt, av[0]) != NK_IntegerNode) continue;
      long long k = nt_int(nt, av[0], "value", 0);
      if (lit ? (k > en) : (k >= 1)) gap = 1;
    }
    if (!gap) continue;
    int ok = 1;
    for (int x = 0; x < nt->count && ok; x++) {
      if (nt_kind(nt, x) != NK_LocalVariableReadNode) continue;
      const char *rn = nt_str(nt, x, "name");
      if (!rn || !sp_streq(rn, nm) || comp_scope_of(g->c, x) != sc) continue;
      if (!cr_gap_read_ok(g, par, x)) ok = 0;
    }
    if (ok) cr_pin_add_local(g, &g->gap_arrays, w, nm);
  }
}

/* True when the receiver node is pinned to the boxed container spelling: the one
   question, in the one place that asks it (cr_recv_pin_kind). */
static int cr_receiver_is_pinned(CrGen *g, int recv) {
  return cr_recv_pin_kind(g, recv) != 0;
}

/* What a bare container literal creates, and therefore what a slot receiving it
   must carry: 0 = not a pinned empty literal, 1 = empty array (emitted as
   Array(SpValue)), 2 = empty hash (emitted as Hash(SpValue, SpValue)). The kind
   consults the analyzer the same way the empty-literal emit site does: an empty
   `[]` whose element kind resolved to a concrete Crystal type emits
   `Array(T).new`, not the boxed form, so it never pins a flow to SpValues.
   Checking the same predicate keeps registration and emission consistent.
   The same question, reached through PARENS and through `&&`/`||`, is what a
   CONSTANT read must answer too (see cr_bare_empty_value): a constant initialized
   from an empty container carries that container, so a store onto the read boxes. */
/* The same question one level further: a read of a constant whose OWN
   initializer is a bare empty container carries the boxed spelling -- `LOG = []`
   inside a module emits `LOG = Array(SpValue).new`, so `LOG << x` is a store onto
   a boxed Array(SpValue) and boxes what it appends, exactly as a pinned local or
   ivar does. The init node is asked through cr_empty_literal_kind, so a constant
   holding a REAL container (`W = [1]`, whose element kind is concrete) answers 0
   and its stores stay native. A constant whose initializer is not resolvable
   (`ENV["X"] || []`) is left unpinned: the pin has to mean the emitted spelling,
   and here nothing pins the analyzer type that chooses it. */
/* The K/V a CONSTANT's first `C[k] = v` store names, or 0 when no store pins
   both. Name-keyed and whole-program (constants are global), matching
   cr_find_stored_kv's rule for locals; the difference is the receiver: here it
   is a constant READ, and the store may sit inside a block, where the analyzer
   does not propagate it to the constant's type. */
static int cr_const_stored_kv(CrGen *g, const char *name, TyKind *k, TyKind *v) {
  if (!name) return 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm || !sp_streq(nm, "[]=")) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0 || nt_kind(g->nt, recv) != NK_ConstantReadNode) continue;
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn || !sp_streq(rn, name)) continue;
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (argc != 2) continue;
    TyKind kt = comp_ntype(g->c, argv[0]);
    TyKind vt = comp_ntype(g->c, argv[1]);
    if (kt == TY_UNKNOWN || vt == TY_UNKNOWN) continue;
    *k = kt; *v = vt;
    return 1;
  }
  return 0;
}

static int cr_bare_empty_value(CrGen *g, int id) {
  if (id < 0 || g->pin_depth >= 3) return 0;
  if (nt_kind(g->nt, id) != NK_ConstantReadNode) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm) return 0;
  g->pin_depth++;
  int found = 0;
  for (int w = 0; w < g->nt->count; w++) {
    if (nt_kind(g->nt, w) != NK_ConstantWriteNode) continue;
    const char *wn = nt_str(g->nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    found = cr_empty_literal_kind(g, nt_ref(g->nt, w, "value"));
    if (found == 2) {
      /* A hash constant whose stores live inside a block gets no analyzer K/V,
         but its first store still names them: the constant-write arm declares
         it `Hash(K, V)`, so the read must NOT box its key either. */
      TyKind kk, vv;
      if (cr_const_stored_kv(g, nm, &kk, &vv)) {
        Buf kb, vb; memset(&kb, 0, sizeof kb); memset(&vb, 0, sizeof vb);
        int ok = cr_map_type(g, kk, &kb) && cr_map_type(g, vv, &vb);
        free(kb.p); free(vb.p);
        if (ok) found = 0;
      }
    }
    if (found) break;
  }
  g->pin_depth--;
  return found;
}

static int cr_empty_literal_kind(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_empty_literal_kind(g, nt_ref(g->nt, id, "body"));
  /* A read of a constant whose OWN initializer is a bare empty container creates
     the same boxed spelling: `LOG = []` emits `LOG = Array(SpValue).new` (the
     constant write runs through this same predicate), so a read of `LOG` IS the
     boxed carrier and every store onto it boxes -- the identical rule the pinned
     local and the pinned ivar already follow, and the reason the constant is
     asked here rather than at each gate. Scan the registered constant rather
     than trust the read's inferred type: a constant that is only ever READ has
     nothing to widen its analyzer type, which is exactly the program this rung
     builds (an accumulator constant whose appends were emitted naked into
     Array(SpValue)). A constant holding a real container is concrete --
     `C = [1]` reads back Array(Int64) -- and answers 0, and the kind is taken
     from the initializer rather than the read, so the answer cannot depend on
     which use asks the question. */
  if (k == NK_ConstantReadNode) return cr_bare_empty_value(g, id);
  int n = 0;
  if (k == NK_ArrayNode) {
    nt_arr(g->nt, id, "elements", &n);
    if (n != 0) return 0;
    Buf el; memset(&el, 0, sizeof el);
    int c = cr_array_elem_type(g, comp_ntype(g->c, id), &el);
    free(el.p);
    return c ? 0 : 1;
  }
  if (k == NK_HashNode) {
    nt_arr(g->nt, id, "elements", &n);
    if (n != 0) return 0;
    Buf ht; memset(&ht, 0, sizeof ht);
    int c = cr_map_type(g, comp_ntype(g->c, id), &ht);
    free(ht.p);
    return c ? 0 : 2;
  }
  /* `Hash.new { |h, k| ... }` whose analyzer type is poly is the same boxed
     carrier: the constructor has to spell Hash(SpValue, SpValue) (Crystal cannot
     infer K/V from a block), and its reads box the key. */
  if (k == NK_CallNode && nt_ref(g->nt, id, "block") >= 0) {
    const char *nm = nt_str(g->nt, id, "name");
    int r = nt_ref(g->nt, id, "receiver");
    int na = 0;
    call_args(g->nt, id, &na);
    if (nm && sp_streq(nm, "new") && na == 0 && r >= 0 &&
        nt_kind(g->nt, r) == NK_ConstantReadNode) {
      const char *rn = nt_str(g->nt, r, "name");
      Buf ht2; memset(&ht2, 0, sizeof ht2);
      int c2 = cr_map_type(g, comp_ntype(g->c, id), &ht2);
      free(ht2.p);
      if (rn && sp_streq(rn, "Hash") && !c2) return 2;
    }
  }
  return 0;
}

/* The boxed-container kind a conditional VALUE carries: `r = flag && []` (or
   `||`, or a parenthesized chain of them) emits its literal arm in the boxed
   spelling, so a local bound to it must carry the boxed container for its later
   pushes to box. Only a `&&`/`||` chain is looked through, and only when the
   OTHER arm is not itself a container value -- a conditional over two real
   containers keeps its own union and is left alone. */
static int cr_cond_empty_literal_kind(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode)
    return cr_cond_empty_literal_kind(g, nt_ref(g->nt, id, "body"));
  if (k != NK_AndNode && k != NK_OrNode) return 0;
  int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
  int kl = cr_empty_literal_kind(g, l);
  int kr = cr_empty_literal_kind(g, r);
  if (kl && kr) return kl == kr ? kl : 0;
  if (kl) {
    TyKind rt = comp_ntype(g->c, r);
    return (ty_is_array(rt) || ty_is_hash(rt)) ? 0 : kl;
  }
  if (kr) {
    TyKind lt = comp_ntype(g->c, l);
    return (ty_is_array(lt) || ty_is_hash(lt)) ? 0 : kr;
  }
  int cl = cr_cond_empty_literal_kind(g, l);
  int cr = cr_cond_empty_literal_kind(g, r);
  if (cl && cr) return cl == cr ? cl : 0;
  return cl ? cl : cr;
}

/* The pinned boxed-container kind of a receiver EXPRESSION: 1 = the emitted form
   is `Array(SpValue)`, 2 = `Hash(SpValue, SpValue)`, 0 = neither. This is THE
   question every store/read gate asks -- a push boxes its value, a `[]=` boxes
   its value (and its key, for a hash), a read boxes its key, an index read out
   of it hands back an SpValue, an iterator over it yields SpValues -- so it is
   asked in one place, and a receiver FORM is honored everywhere or nowhere. The
   forms: a read of a pinned local (a declaration wedge or the flow pre-pass), a
   read of a pinned ivar (cr_ivar_empty_pin's write scan answers the same
   question the class's decl emitter asks the init writer asked), and whatever
   cr_empty_literal_kind calls a bare empty container -- a literal or a read of a
   constant whose own initializer is one (see cr_bare_empty_value).

   Note what this is NOT: cr_recv_boxed asks whether a receiver emits an
   SpValue. A pinned container is the opposite -- a NAKED Array(SpValue) whose
   own methods are Crystal's real ones -- which is exactly why the dispatch seam
   has to subtract it back out (cr_emit_poly_call's container_holder). */
/* A real multiple assignment is a statement, `a, b = ...`; a destructuring
   block parameter (`|(a, b)|`) lowers to the SAME MultiWriteNode but its parent
   is a parameters node. Only the real one may be rewritten (the broad underfill
   change at iteration 39 regressed 22 PASSes by rewriting the parameter form). */
static int cr_masgn_real(CrGen *g, int id) {
  int p = g->parent ? g->parent[id] : -1;
  if (p >= 0) {
    const char *t = nt_type(g->nt, p);
    if (t && (sp_streq(t, "BlockParametersNode") || sp_streq(t, "ParametersNode") ||
              sp_streq(t, "RequiredDestructuredParameterNode") ||
              sp_streq(t, "MultiTargetNode")))
      return 0;
  }
  /* A destructured PARAMETER (`def m((a, b))`, `|(a, *r)|`) is lowered by the
     desugarer into a MultiWriteNode whose value is the synthesized
     `__destr_*` parameter local and whose source line is 0; its parent is an
     ordinary StatementsNode, so the node type alone cannot tell it apart. */
  int val = nt_ref(g->nt, id, "value");
  if (val >= 0 && nt_kind(g->nt, val) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(g->nt, val, "name");
    if (vn && strncmp(vn, "__destr_", 8) == 0) return 0;
  }
  if ((int)nt_int(g->nt, id, "node_line", 0) == 0) return 0;
  return 1;
}

/* The assignable name a multiple-assignment target spells, or NULL. *ivar is
   set when the name needs no local renaming (an ivar already carries `@`). */
static const char *cr_masgn_target(CrGen *g, int t, int *ivar) {
  *ivar = 0;
  if (t < 0) return NULL;
  NodeKind k = nt_kind(g->nt, t);
  if (k == NK_LocalVariableTargetNode) return nt_str(g->nt, t, "name");
  if (k == NK_InstanceVariableTargetNode) { *ivar = 1; return nt_str(g->nt, t, "name"); }
  return NULL;
}

/* True when the receiver is a local cr_scan_gap_arrays widened to Array(T?):
   its store goes through the nil-gap helper. */
static int cr_recv_gap_array(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, recv, "name");
  return n && cr_pin_has(g, &g->gap_arrays, recv, n);
}

/* The ivar name (WITHOUT the `@`) that a zero-argument method answers when its
   whole body is that one ivar read, or NULL. A hand-written getter
   (`def items; @items; end`) has exactly the shape a generated attr_reader is
   emitted in, so every place that asks "what does this reader answer" can ask
   the same question of it. */
static const char *cr_single_ivar_body(CrGen *g, Scope *sc) {
  if (!sc || sc->is_cmethod || sc->body < 0) return NULL;
  int stmt = sc->body;
  const char *bt = nt_type(g->nt, sc->body);
  if (bt && sp_streq(bt, "StatementsNode")) {
    int n = 0; const int *arr = nt_arr(g->nt, sc->body, "body", &n);
    if (n != 1) return NULL;
    stmt = arr[0];
  }
  if (stmt < 0 || nt_kind(g->nt, stmt) != NK_InstanceVariableReadNode) return NULL;
  return nt_str(g->nt, stmt, "name");
}

/* The instance-method scope for `name` on `cid` or an emitted ancestor, or
   NULL. Crystal dispatches a bare call and a receiver call through the same
   chain, so a getter a subclass inherits is found here. */
static Scope *cr_method_scope_in_chain(CrGen *g, const char *name, int cid) {
  if (!name || cid < 0 || cid >= g->c->nclasses) return NULL;
  for (int c = cid; c >= 0 && c < g->c->nclasses;
       c = cr_emitted_parent(g, &g->c->classes[c])) {
    for (int s = 1; s < g->c->nscopes; s++) {
      Scope *q = &g->c->scopes[s];
      if (q->class_id == c && !q->is_cmethod && q->name && sp_streq(q->name, name))
        return q;
    }
  }
  return NULL;
}

static int cr_recv_pin_kind(CrGen *g, int recv) {
  if (recv < 0) return 0;
  NodeKind k = nt_kind(g->nt, recv);
  if (k == NK_LocalVariableReadNode) {
    const char *rn = nt_str(g->nt, recv, "name");
    if (!rn) return 0;
    if (cr_pin_has(g, &g->poly_arrays, recv, rn)) return 1;
    if (cr_pin_has(g, &g->poly_hashes, recv, rn)) return 2;
    if (nameset_has(&g->spstr_hashes, rn)) return 3;
    return 0;
  }
  if (k == NK_InstanceVariableReadNode) {
    if (cr_pin_has_ivar(g, &g->poly_arrays, recv)) return 1;
    if (cr_pin_has_ivar(g, &g->poly_hashes, recv)) return 2;
    return 0;
  }
  /* A global whose SpGlob slot is a poly container holds the naked
     Array(SpValue)/Hash(K, SpValue) spelling (see cr_glob_slot_type), so it is
     the same carrier a pinned local is: an element read of it is an SpValue and
     a store through it boxes. */
  if (k == NK_GlobalVariableReadNode) {
    int gi = cr_glob_index(g, nt_str(g->nt, recv, "name"));
    if (gi < 0) return 0;
    switch (g->glob_types[gi]) {
      case TY_POLY_ARRAY: return 1;
      case TY_POLY_POLY_HASH:
      case TY_STR_POLY_HASH:
      case TY_SYM_POLY_HASH: return 2;
      default: return 0;
    }
  }
  if (CR_POLY_CONTAINERS && k == NK_CallNode) {
    const char *cn = nt_str(g->nt, recv, "name");
    if (!cn) return 0;
    int rrecv = nt_ref(g->nt, recv, "receiver");
    int na = 0;
    call_args(g->nt, recv, &na);
    int blk = nt_ref(g->nt, recv, "block");
    /* A bare `Array.new` / `Hash.new` with nothing to infer from: the value-position
       fallback in cr_emit_call_special emits the boxed empty container for exactly
       this shape, so the emitted receiver IS the naked carrier. A node the analyzer
       resolved concretely keeps its own spelling, and is not one. */
    if (na == 0 && blk < 0 && sp_streq(cn, "new") && rrecv >= 0 &&
        nt_kind(g->nt, rrecv) == NK_ConstantReadNode) {
      const char *rn = nt_str(g->nt, rrecv, "name");
      int is_h = rn && sp_streq(rn, "Hash"), is_a = rn && sp_streq(rn, "Array");
      if (!is_h && !is_a) return 0;
      Buf probe;
      memset(&probe, 0, sizeof probe);
      int concrete = cr_map_type(g, comp_ntype(g->c, recv), &probe);
      free(probe.p);
      return concrete ? 0 : (is_h ? 2 : 1);
    }
    /* A call whose callee ANSWERS the container (`def mix; @mix; end`) is the same
       naked carrier the getter's body reads -- see cr_scan_returns_container. The
       kind rides in the key, so the store gates still know which carrier it is. */
    Scope *cs = cr_callee_scope_of_node(g, cn, recv);
    if (cs) {
      char base[160], ck[176];
      cr_pin_scope_key(base, sizeof base, cs, cn);
      for (int kind = 1; kind <= 2; kind++) {
        snprintf(ck, sizeof ck, "%s#%d", base, kind);
        if (nameset_has(&g->returns_cont, ck)) return kind;
      }
    }
    /* An attr getter (`attr_reader :arr`, `attr_accessor :mix`) is emitted as
       `def arr; @arr; end`, so the call answers exactly what the ivar holds --
       boxed carrier and all (`arr << "a"` in the initializer stores into the
       Array(SpValue) the ivar's pin chose). readers[] is the analyzer's record
       of those names; the chain walks as Crystal inherits, and the ivar is asked
       of the class that OWNS it, since the write lives there. */
    if (na == 0 && blk < 0 && g->pin_depth < 3) {
      int tci = -1;
      if (rrecv < 0) tci = g->cur_class;
      else {
        TyKind rt = comp_ntype(g->c, rrecv);
        if (ty_is_object(rt)) tci = ty_object_class(rt);
      }
      if (tci >= 0) {
        char iv[136];
        snprintf(iv, sizeof iv, "@%s", cn);
        g->pin_depth++;
        for (int c = tci; c >= 0 && c < g->c->nclasses;
             c = cr_emitted_parent(g, &g->c->classes[c])) {
          ClassInfo *cl = &g->c->classes[c];
          for (int i = 0; i < cl->nreaders; i++) {
            if (!cl->readers[i] || !sp_streq(cl->readers[i], cn)) continue;
            int pk = cr_ivar_pin_kind_in(g, c, iv);
            if (pk) { g->pin_depth--; return pk; }
          }
        }
        /* A HAND-WRITTEN getter (`def items; @items; end`) answers the same
           ivar, so a push through it stores into the carrier the ivar's pin
           chose, exactly like an attr_reader -- and an inherited getter is
           found through the chain. */
        for (int c = tci; c >= 0 && c < g->c->nclasses;
             c = cr_emitted_parent(g, &g->c->classes[c])) {
          Scope *gs = cr_method_scope_in_chain(g, cn, c);
          if (!gs || gs->class_id != c) continue;
          const char *giv = cr_single_ivar_body(g, gs);
          if (!giv) continue;
          /* The node's ivar name already carries the `@` (the declaration
             spells it `@items`), which is what cr_ivar_pin_kind_in keys on. */
          int pk = cr_ivar_pin_kind_in(g, c, giv);
          if (pk) { g->pin_depth--; return pk; }
        }
        g->pin_depth--;
      }
    }
    return 0;
  }
  return cr_empty_literal_kind(g, recv);
}

/* The truthiness of a LITERAL operand: 1 truthy, 0 falsy, -1 unknown. Only
   side-effect-free scalar literals fold -- `0`, `0.5`, `""` and `"s"` are all
   truthy in Ruby, unlike C. An array/hash literal is excluded even though it is
   truthy, because its elements can carry side effects the fold would drop.
   Crystal does not narrow a literal left in `&&`/`||` (`true && x` is
   `Bool | typeof(x)`, `nil && x` is `Nil | typeof(x)`), so a statically-known
   arm must be folded for the result to keep the container type -- only
   `nil || x` narrows on its own. */
static int cr_lit_truthiness(CrGen *g, int id) {
  if (id < 0) return -1;
  switch (nt_kind(g->nt, id)) {
    case NK_TrueNode: case NK_IntegerNode: case NK_FloatNode:
    case NK_StringNode: case NK_SymbolNode:
      return 1;
    case NK_FalseNode: case NK_NilNode:
      return 0;
    default:
      return -1;
  }
}

/* What a pinned-container flow binds its target slot to: a bare empty literal
   by kind (the concrete-pinned kinds excluded -- see the emit-site consult), or
   a read of a method PARAMETER whose analyzer slot the pinning already left a
   poly container (TY_POLY_ARRAY / TY_POLY_POLY_HASH). The parameter rule is
   scope-free by instinct but safe: the slot type itself is per-callee scope
   state, so `def fill(memo)` with an Int slot and `def spread(xs, memo)` with a
   poly slot disagree correctly -- a bare-name nameset alone would pin both.
   A poly LOCAL's slot is deliberately skipped: a heterogeneous literal local
   keeps its Crystal union and its pushes must stay unboxed (the P22b pin). */
static int cr_pin_flow_kind(CrGen *g, int id) {
  int k = cr_empty_literal_kind(g, id);
  if (k) return k;
  if (nt_kind(g->nt, id) == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    if (n) {
      Scope *sc = comp_scope_of(g->c, id);
      LocalVar *lv = scope_local(sc, n);
      if (lv && lv->is_param) {
        if (lv->type == TY_POLY_ARRAY) return 1;
        if (lv->type == TY_POLY_POLY_HASH) return 2;
      }
    }
  }
  return 0;
}

/* Pre-pass before emission: a value-position empty container literal is emitted
   in the boxed spelling, so every flow CARRYING it into a callee must hold the
   boxed type there too. The decl wedges register the visible `a = []` binding,
   but a literal passed INTO a call pins the callee's parameter -- `f([])` under
   `def fill(memo); memo << 1; end` must make the pushes onto `memo` box, since
   otherwise Crystal's inference restricts `memo` to concrete element unions and
   the call fails. For each call whose positional argument is a bare empty
   literal, register that parameter's name in the matching nameset; the push and
   index-write gates then box at the boundary.
   Name-only registration (the poly_arrays pattern): a collision between scopes
   boxes a concrete push and fails to build -- an honest BUILDFAIL whose sites
   the corpus fallout identifies, never a silent wrong answer. Calls into the
   "__"-prefixed synthesized methods are skipped with their bodies. */
/* True when `e' (a method-value expression) is a pinned-container ELEMENT:
   the value the caller receives is the SpValue itself, so a call on it must
   dispatch through the seam. cr_recv_boxed answers 1 for both sides of this
   question -- an SpValue element (an aref of a pinned container) AND the naked
   container itself (a read of a pinned local) -- so this asks it only for the
   expression SHAPES whose boxed value is an element: the index read of a
   pinned container, and a call whose callee is already registered (chained
   boundaries). */
static int cr_returns_spvalue(CrGen *g, int e) {
  if (e < 0) return 0;
  if (nt_kind(g->nt, e) == NK_CallNode) {
    if (cr_recv_boxed(g, e) && sp_streq(nt_str(g->nt, e, "name"), "[]")) return 1;
    const char *cn = nt_str(g->nt, e, "name");
    if (cn) {
      Scope *cs = cr_callee_scope(g, cn,
                                  nt_ref(g->nt, e, "receiver") >= 0
                                      ? comp_ntype(g->c, nt_ref(g->nt, e, "receiver"))
                                      : TY_UNKNOWN,
                                  nt_ref(g->nt, e, "receiver") < 0);
      if (cs) {
        char k[160];
        cr_pin_scope_key(k, sizeof k, cs, cn);
        if (nameset_has(&g->returns_boxed, k)) return 1;
      }
    }
  }
  /* A leaf that already emits an SpValue: a boxed local or ivar read. */
  return cr_node_is_spvalue(g, e);
}

/* Whole-method pre-pass: a user method whose EVERY return path answers a
   pinned-container element (explicit `return e` plus the implicit tail) hands
   its caller an SpValue, and the caller's read of the call must dispatch that
   way too (`p c.bank(2).n` -- without the seam the `.n` emits raw on a boxed
   value). Registered under the resolved callee's scope, so a same-named
   method on two classes with different return natures cannot cross-box.
   Rounds run to a fixpoint so a method may return through another. */
static void cr_scan_returns_boxed(CrGen *g) {
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int si = 1; si < g->c->nscopes; si++) {
      Scope *s = &g->c->scopes[si];
      if (s->def_node < 0 || !s->name || s->name[0] == '_') continue;
      if (s->is_proc_form) continue;
      char k[160];
      cr_pin_scope_key(k, sizeof k, s, s->name);
      if (nameset_has(&g->returns_boxed, k)) continue;
      int all_spv = 1, any_path = 0;
      for (int id = 0; id < g->nt->count; id++) {
        if (nt_kind(g->nt, id) != NK_ReturnNode) continue;
        Scope *rs = comp_scope_of(g->c, id);
        if (rs != s) continue;
        any_path = 1;
        int args = nt_ref(g->nt, id, "arguments");
        int aval = -1;
        if (args >= 0 && sp_streq(nt_type(g->nt, args), "ArgumentsNode")) {
          int an = 0;
          const int *av = nt_arr(g->nt, args, "arguments", &an);
          if (an == 1) aval = av[0];
        }
        if (aval < 0 || !cr_returns_spvalue(g, aval)) { all_spv = 0; break; }
      }
      /* the implicit tail: the method body's last statement */
      if (all_spv && s->body >= 0) {
        int bn = 0;
        const int *ba = nt_arr(g->nt, s->body, "body", &bn);
        if (bn > 0) {
          any_path = 1;
          if (!cr_returns_spvalue(g, ba[bn - 1])) all_spv = 0;
        }
      }
      if (all_spv && any_path) {
        nameset_add_copy(&g->returns_boxed, k);
        changed = 1;
      }
    }
  }
}

/* The same pre-pass for a method that answers the BOXED CONTAINER itself instead
   of one of its elements: `def items; []; end` and `def mix; @mix; end` emit a
   naked `Array(SpValue)` / `Hash(SpValue, SpValue)`, so the CALL is a pinned
   receiver and every store onto it boxes (`mix() << v`, `A.defaults()["k"] = 1`).
   Registered as "scope@name#kind" because the write gates need the kind, and a
   method whose paths disagree on it is not registered at all: the honest answer
   to "which carrier?" is then "not one carrier". Fixpoint like the element scan,
   so a getter may answer through a getter. */
static void cr_scan_returns_container(CrGen *g) {
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int si = 1; si < g->c->nscopes; si++) {
      Scope *s = &g->c->scopes[si];
      if (s->def_node < 0 || !s->name || s->name[0] == '_') continue;
      if (s->is_proc_form) continue;
      int kind = 0, conflict = 0, npaths = 0;
      char base[160], k[176];
      cr_pin_scope_key(base, sizeof base, s, s->name);
      for (int id = 0; id < g->nt->count; id++) {
        if (nt_kind(g->nt, id) != NK_ReturnNode) continue;
        if (comp_scope_of(g->c, id) != s) continue;
        int args = nt_ref(g->nt, id, "arguments");
        int aval = -1;
        if (args >= 0 && sp_streq(nt_type(g->nt, args), "ArgumentsNode")) {
          int an = 0;
          const int *av = nt_arr(g->nt, args, "arguments", &an);
          if (an == 1) aval = av[0];
        }
        int pk = cr_recv_pin_kind(g, aval);
        if (!pk || (npaths && pk != kind)) { conflict = 1; break; }
        kind = pk;
        npaths++;
      }
      /* the implicit tail: the method body's last statement */
      if (!conflict && s->body >= 0) {
        int bn = 0;
        const int *ba = nt_arr(g->nt, s->body, "body", &bn);
        if (bn > 0) {
          int pk = cr_recv_pin_kind(g, ba[bn - 1]);
          if (!pk || (npaths && pk != kind)) conflict = 1;
          else { kind = pk; npaths++; }
        }
      }
      if (conflict || !npaths) continue;
      snprintf(k, sizeof k, "%s#%d", base, kind);
      if (!nameset_has(&g->returns_cont, k)) {
        nameset_add_copy(&g->returns_cont, k);
        changed = 1;
      }
    }
  }
}

static void cr_scan_pin_flow(CrGen *g) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    /* The call's block parameters (if any). Extracted up front because the
       builtin accumulator arm below runs BEFORE the callee lookup, and a
       synthesized `__enum_...` callee is skipped there. */
    int blk = nt_ref(g->nt, id, "block");
    int bpn = 0; const int *bpreqs = NULL;
    if (blk >= 0) {
      int params = nt_ref(g->nt, blk, "parameters");
      if (params >= 0 && sp_streq(nt_type(g->nt, params), "BlockParametersNode")) {
        int inner = nt_ref(g->nt, params, "parameters");
        if (inner >= 0) bpreqs = nt_arr(g->nt, inner, "requireds", &bpn);
      } else if (params >= 0 && sp_streq(nt_type(g->nt, params), "ParametersNode")) {
        bpreqs = nt_arr(g->nt, params, "requireds", &bpn);
      }
    }
    /* Builtin ACCUMULATOR flow: `each_with_object(memo)` and a seeded
       `reduce`/`inject` bind the block's accumulator parameter to the seed's
       container spelling. The seed is emitted boxed when it is a bare empty
       literal, so a push or index write onto the accumulator inside the block
       must box too -- these builtins have no user callee body for the scope
       lookup below to reach, so the pin is registered here. Crystal's
       each_with_object yields `(elem, memo)` (accumulator LAST) and its
       reduce/inject yields `(memo, elem)` (accumulator FIRST).

       The analyzer rewrites a builtin Enumerable call into a synthesized
       helper `__enum_<name>__<id>(recv, args) { blk }` (see
       cr_enum_passthrough), which MOVES the receiver to argument 0 -- so for
       the synthesized form the seed is argument 1, not 0. The Ruby name is
       recovered exactly (bare name, or the wrapper's embedded name). */
    char rname[48]; rname[0] = 0;
    if (strncmp(nm, "__enum_", 7) == 0) {
      const char *p = nm + 7;
      const char *sep = strrchr(p, '_');       /* the second '_' of "__<id>" */
      if (sep && sep > p && sep[-1] == '_') {
        size_t ln = (size_t)(sep - 1 - p);
        if (ln > 0 && ln < sizeof rname) { memcpy(rname, p, ln); rname[ln] = 0; }
      }
    } else if (strlen(nm) < sizeof rname) {
      strcpy(rname, nm);
    }
    const char *accm = sp_streq(rname, "each_with_object") ? "each_with_object"
                     : (sp_streq(rname, "reduce") ? "reduce"
                     : (sp_streq(rname, "inject") ? "inject" : NULL));
    if (accm && bpreqs && bpn >= 2) {
      int seedi = strncmp(nm, "__enum_", 7) == 0 ? 1 : 0;
      int kind = seedi < argc ? cr_pin_flow_kind(g, argv[seedi]) : 0;
      int acci = kind ? (sp_streq(accm, "each_with_object") ? bpn - 1 : 0) : -1;
      if (acci >= 0) {
        const char *bn = nt_str(g->nt, bpreqs[acci], "name");
        if (bn) {
          Scope *bs = comp_scope_of(g->c, bpreqs[acci]);
          Scope *bs2 = comp_scope_of(g->c, nt_ref(g->nt, blk, "body"));
          if (bs != bs2) bs = bs2;
          cr_pin_add_scope(g, kind == 1 ? &g->poly_arrays : &g->poly_hashes, bs, bn);
        }
      }
    }
    Scope *callee = cr_callee_scope(g, nm,
                                    recv < 0 ? TY_UNKNOWN : comp_ntype(g->c, recv),
                                    recv < 0);
    if (!callee || !callee->pnames) continue;
    if (callee->name && callee->name[0] == '_' && callee->name[1] == '_') continue;
    for (int a = 0; a < argc && a < callee->nparams; a++) {
      int kind = cr_pin_flow_kind(g, argv[a]);
      if (!kind) continue;
      const char *pn = callee->pnames[a];
      if (!pn) continue;
      cr_pin_add_scope(g, kind == 1 ? &g->poly_arrays : &g->poly_hashes, callee, pn);
    }
    /* Yield flow: a `yield e` in the callee hands its value to the block
       parameter, at the same position, of every call site that passes a block,
       so a pinned container flowing out binds the block parameter to the boxed
       form and pushes onto it box too (`f([]) { |m| m << 3 }`). Non-block call
       sites need nothing: only a block binds parameter names. */
    if (blk < 0 || !bpreqs) continue;
    for (int y = 0; y < g->nt->count; y++) {
      if (nt_kind(g->nt, y) != NK_YieldNode) continue;
      if (comp_scope_of(g->c, y) != callee) continue;
      int yargc = 0; const int *yargs = call_args(g->nt, y, &yargc);
      for (int j = 0; j < yargc && j < bpn; j++) {
        int kind = cr_pin_flow_kind(g, yargs[j]);
        if (!kind) continue;
        const char *bn = nt_str(g->nt, bpreqs[j], "name");
        if (bn) {
          /* Comp_scope_of on the parameters node answers a different scope
             than the body's reads answer; the body is the one the gate sees. */
          Scope *bs = comp_scope_of(g->c, bpreqs[j]);
          Scope *bs2 = comp_scope_of(g->c, nt_ref(g->nt, blk, "body"));
          if (bs != bs2) bs = bs2;
          cr_pin_add_scope(g, kind == 1 ? &g->poly_arrays : &g->poly_hashes, bs, bn);
        }
      }
    }
  }
  /* After the container flows so chained `return f()` boundaries resolve in the
     fixpoint rounds (cr_scan_returns_boxed). */
  cr_scan_returns_boxed(g);
  cr_scan_returns_container(g);
}

/* True when `id` emits as a value that a Crystal operator will try to resolve
   through a raw UNION: a read of a method PARAMETER the analyzer left TY_POLY.
   Such a parameter unifies across call sites (`def less(a, b); a <= b; end`
   called with Int, String, Bool, nil) and emits as one Crystal union; the
   operator then fails when a member lacks the overload (`Int64#<=(String)`).
   Boxing the parameter routes the operator through the runtime comparator.

   Deliberately NARROW: only a parameter read. A poly LOCAL keeps its native
   union, which resolves operators for the members that share them -- boxing a
   local regressed 21 programs in the P22b attempt. A parameter is the boundary
   the call sites write into, so it is the one place boxing is both necessary and
   confined. Any node already emitted as an SpValue (a boxed ivar) is excluded by
   the caller. */
static int cr_is_union_param(CrGen *g, int id) {
  if (id < 0) return 0;
  if (nt_kind(g->nt, id) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(g->nt, id, "name");
  if (!n) return 0;
  Scope *sc = comp_scope_of(g->c, id);
  LocalVar *lv = scope_local(sc, n);
  if (!lv || !lv->is_param) return 0;
  return cr_is_poly(lv->type);
}

/* True when `id` is a read that can answer nil in Ruby -- a `[]` index into a
   Hash or Array, or a parenthesised copy of one. These are the expressions whose
   value is `T?` on the Crystal side, so a local bound from one must be declared
   nilable for later `v.nil?` / `v || d` uses to typecheck. */
static int cr_maybe_missing(CrGen *g, int id) {
  int cur = id;
  for (int hop = 0; hop < 8; hop++) {   /* look through parentheses */
    if (cur < 0) return 0;
    NodeKind k = nt_kind(g->nt, cur);
    if (k == NK_ParenthesesNode) {
      int body = nt_ref(g->nt, cur, "body");
      int inner = cr_single_expr(g->nt, body);
      if (inner < 0) return 0;
      cur = inner;
      continue;
    }
    if (k != NK_CallNode) return 0;
    const char *nm = nt_str(g->nt, cur, "name");
    /* A no-argument `gets` answers nil at EOF, like a missing index read. */
    if (nm && sp_streq(nm, "gets")) {
      int gac = 0; call_args(g->nt, cur, &gac);
      return gac == 0;
    }
    if (!nm || !sp_streq(nm, "[]")) return 0;
    int recv = nt_ref(g->nt, cur, "receiver");
    if (recv < 0) return 0;
    TyKind rt = comp_ntype(g->c, recv);
    return ty_is_hash(rt) || ty_is_array(rt);
  }
  return 0;
}

/* ---- locals asked about as nilable ----
   A local bound from a possibly-missing read should be declared `T?` only when
   something downstream actually asks whether it is nil -- `v.nil?`, `v == nil`,
   `v || d`, or handing `v` to p/puts. When nothing asks, the reads are the
   ordinary "this key is there" reads and the local stays `T`, which is what
   `x = c.last; p x + 1.0` needs. This is the same consumption-site discipline
   the index-read flag uses: nilability is claimed where it is consumed, not
   everywhere a missing key is theoretically possible. */
static void cr_tally_bump(NilUseTally *t, const char *name, int safe) {
  if (!name) return;
  for (int i = 0; i < t->n; i++) {
    if (sp_streq(t->names[i], name)) {
      t->reads[i]++;
      if (safe) t->safe[i]++;
      return;
    }
  }
  if (t->n == t->cap) {
    t->cap = t->cap ? t->cap * 2 : 16;
    t->names = realloc(t->names, sizeof(char *) * t->cap);
    t->reads = realloc(t->reads, sizeof(int) * t->cap);
    t->safe  = realloc(t->safe,  sizeof(int) * t->cap);
  }
  t->names[t->n] = (char *)name; t->reads[t->n] = 1; t->safe[t->n] = safe; t->n++;
}
/* A local may be declared `T?` only when EVERY read of it tolerates nil. One
   plain read (`x + 1.0`) means the program relies on the value being there, and
   claiming `T?` would turn a working translation into a build error. */
static int cr_all_reads_nil_safe(NilUseTally *t, const char *name) {
  if (!name) return 0;
  for (int i = 0; i < t->n; i++)
    if (sp_streq(t->names[i], name)) return t->reads[i] > 0 && t->reads[i] == t->safe[i];
  return 0;
}
/* The node id of the last statement of a body, whose value is the body's result. */
static int cr_tail_stmt(CrGen *g, int body) {
  if (body < 0 || nt_kind(g->nt, body) != NK_StatementsNode) return -1;
  int n = 0; const int *a = nt_arr(g->nt, body, "body", &n);
  return n > 0 ? a[n - 1] : -1;
}
/* Peek through parentheses at `a`; returns the inner expression or -1. */
static int cr_peek(CrGen *g, int a) {
  for (int h = 0; h < 8 && a >= 0 && nt_kind(g->nt, a) == NK_ParenthesesNode; h++) {
    int inner = cr_single_expr(g->nt, nt_ref(g->nt, a, "body"));
    if (inner < 0) return -1;
    a = inner;
  }
  return a;
}
/* Handle one nil-tolerant slot. A bare local read in the slot is a safe read of
   that name; anything else is an ordinary expression whose own subexpressions
   are not in a nil-tolerant position, so recurse with safe=0. In either case
   the child must NOT be walked again by the caller's generic child loop, so the
   id is recorded in `handled` and the caller skips it -- otherwise the same read
   is counted once as safe and once as unsafe and every local looks unsafe. */
/* Mark one read of `name` as nil-safe WITHOUT counting a new read: the normal
   scan already counted the read, this only balances the safe count for a read
   the branch narrowing proves non-nil. */
static void cr_tally_safe_only(NilUseTally *t, const char *name) {
  if (!name) return;
  for (int i = 0; i < t->n; i++)
    if (sp_streq(t->names[i], name)) { t->safe[i]++; return; }
  if (t->n == t->cap) {
    t->cap = t->cap ? t->cap * 2 : 16;
    t->names = realloc(t->names, sizeof(char *) * t->cap);
    t->reads = realloc(t->reads, sizeof(int) * t->cap);
    t->safe  = realloc(t->safe,  sizeof(int) * t->cap);
  }
  t->names[t->n] = (char *)name; t->reads[t->n] = 0; t->safe[t->n] = 1; t->n++;
}

/* `x.nil? ? a : x` (and `if x` / `unless x.nil?` forms) narrow x in one branch:
   a read of x there cannot see nil, so it tolerates the nilable declaration. */
static void cr_mark_narrowed_reads(CrGen *g, int id, NilUseTally *out,
                                   const char *name, int depth) {
  if (id < 0 || !name || depth > 40) return;
  if (nt_kind(g->nt, id) == NK_LocalVariableReadNode) {
    const char *rn = nt_str(g->nt, id, "name");
    if (!rn || !sp_streq(rn, name)) return;
    /* The plain scan ALREADY marks a read safe when it is the receiver of a
       query (nil?/inspect/to_s/to_a), an argument of p/puts/print/pp, or the
       left of `||`; bumping those again would make safe exceed reads, which
       turns a nilable local concrete. Only the remaining reads need the
       narrowing mark. */
    int par = g->parent ? g->parent[id] : -1;
    if (par >= 0) {
      NodeKind pk = nt_kind(g->nt, par);
      if (pk == NK_CallNode && nt_ref(g->nt, par, "receiver") == id) {
        const char *pn = nt_str(g->nt, par, "name");
        if (pn && (sp_streq(pn, "nil?") || sp_streq(pn, "inspect") ||
                   sp_streq(pn, "to_s") || sp_streq(pn, "to_a")))
          return;
      }
      if (pk == NK_OrNode && nt_ref(g->nt, par, "left") == id) return;
      /* an argument of a print: its ArgumentsNode parent names the call */
      int pa = par;
      if (pk == NK_ArrayNode) pa = g->parent[par];   /* element of a printed array */
      if (pa >= 0) {
        const char *pt = nt_type(g->nt, pa);
        if (pt && sp_streq(pt, "ArgumentsNode")) {
          int pc = g->parent[pa];
          const char *pcn = (pc >= 0 && nt_kind(g->nt, pc) == NK_CallNode) ? nt_str(g->nt, pc, "name") : NULL;
          if (pcn && (sp_streq(pcn, "p") || sp_streq(pcn, "puts") || sp_streq(pcn, "print") ||
                      sp_streq(pcn, "pp")))
            return;
        }
      }
    }
    cr_tally_safe_only(out, name);
    return;
  }
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    cr_mark_narrowed_reads(g, nt_ref_at(g->nt, id, i), out, name, depth + 1);
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++)
      cr_mark_narrowed_reads(g, a[j], out, name, depth + 1);
  }
}

static void cr_nil_slot(CrGen *g, int a, NilUseTally *out, int *handled, int *nhandled) {
  int r = cr_peek(g, a);
  handled[(*nhandled)++] = a;
  if (r < 0) return;
  if (nt_kind(g->nt, r) == NK_LocalVariableReadNode)
    cr_tally_bump(out, nt_str(g->nt, r, "name"), 1);
  else
    cr_scan_nil_uses(g, r, out, 0);
}
static int cr_was_handled(const int *handled, int nhandled, int id) {
  for (int i = 0; i < nhandled; i++) if (handled[i] == id) return 1;
  return 0;
}
static void cr_scan_nil_uses(CrGen *g, int id, NilUseTally *out, int safe) {
  if (id < 0) return;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_LocalVariableReadNode) { cr_tally_bump(out, nt_str(g->nt, id, "name"), safe); return; }

  int handled[8]; int nh = 0;   /* children this call already dealt with */
  if (k == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    int recv = nt_ref(g->nt, id, "receiver");
    int is_query = nm && (sp_streq(nm, "nil?") || sp_streq(nm, "inspect") ||
                          sp_streq(nm, "to_s") || sp_streq(nm, "to_a"));
    int is_out  = nm && (sp_streq(nm, "p") || sp_streq(nm, "puts") ||
                         sp_streq(nm, "print") || sp_streq(nm, "pp"));
    if (is_query && recv >= 0) cr_nil_slot(g, recv, out, handled, &nh);
    else if (is_out) {
      int argc = 0; const int *argv = call_args(g->nt, id, &argc);
      for (int i = 0; i < argc && nh < 8; i++) cr_nil_slot(g, argv[i], out, handled, &nh);
    }
  } else if (k == NK_OrNode) {
    cr_nil_slot(g, nt_ref(g->nt, id, "left"), out, handled, &nh);
  } else if (k == NK_IfNode || k == NK_UnlessNode) {
    int pred = cr_peek(g, nt_ref(g->nt, id, "predicate"));
    const char *nn = NULL;
    int then_safe = 0, else_safe = 0;
    if (pred >= 0 && nt_kind(g->nt, pred) == NK_CallNode &&
        sp_streq(nt_str(g->nt, pred, "name"), "nil?")) {
      int r = nt_ref(g->nt, pred, "receiver");
      if (r >= 0 && nt_kind(g->nt, r) == NK_LocalVariableReadNode) {
        nn = nt_str(g->nt, r, "name");
        else_safe = (k == NK_IfNode);      /* `x.nil? ? a : x` */
        then_safe = (k == NK_UnlessNode);  /* `unless x.nil? ... else x` */
      }
    } else if (pred >= 0 && nt_kind(g->nt, pred) == NK_LocalVariableReadNode) {
      nn = nt_str(g->nt, pred, "name");
      then_safe = (k == NK_IfNode);        /* `x ? x.a : b` */
      else_safe = (k == NK_UnlessNode);
    }
    if (nn) {
      if (then_safe)
        cr_mark_narrowed_reads(g, nt_ref(g->nt, id, "statements"), out, nn, 0);
      if (else_safe)
        cr_mark_narrowed_reads(g, nt_ref(g->nt, id,
                              k == NK_IfNode ? "subsequent" : "else_clause"), out, nn, 0);
    }
  }

  for (int i = 0; i < nt_num_refs(g->nt, id); i++) {
    int ch = nt_ref_at(g->nt, id, i);
    if (ch < 0 || cr_was_handled(handled, nh, ch)) continue;
    cr_scan_nil_uses(g, ch, out, 0);
  }
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++) {
      if (cr_was_handled(handled, nh, a[j])) continue;
      cr_scan_nil_uses(g, a[j], out, 0);
    }
  }
}

/* Whole-program pre-pass: does anything read or write `$!`? The last-error slot
   it needs -- and the save/restore around each rescue clause that keeps `$!`
   faithful -- is emitted only when the answer is yes, so a program that never
   spells `$!` keeps byte-identical output. */
/* `$name` shapes this backend can model: a plain identifier after the `$`
   (Ruby also allows `$_`, `$1..$9`, `$-w` and punctuation globals -- those stay
   refused, since Crystal identifiers cannot spell them). An UPPERCASE first
   letter is claimed: the accessor is renamed with a `g_` prefix by
   cr_glob_member, because `def self.DEBUG` would be a parse error there. */
static int cr_glob_spellable(const char *n) {
  if (!n || n[0] != '$' || !n[1]) return 0;
  const char *p = n + 1;
  if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_')) return 0;
  for (p++; *p; p++)
    if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
          (*p >= '0' && *p <= '9') || *p == '_'))
      return 0;
  return 1;
}

/* Record every spellable global the program mentions, with the first concrete
   analyzer type seen; a poly read or write makes the slot poly for good. */
static void cr_scan_globals(CrGen *g, int id) {
  if (id < 0) return;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_GlobalVariableReadNode || k == NK_GlobalVariableWriteNode ||
      k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode ||
      k == NK_GlobalVariableOperatorWriteNode || k == NK_GlobalVariableTargetNode) {
    const char *n = nt_str(g->nt, id, "name");
    /* The three IO globals are Crystal's STDOUT/STDERR/STDIN, not user
       globals: they are constant IO values, not slots in the emitted module. */
    if (n && !sp_streq(n, "$!") && !sp_streq(n, "$stdout") &&
        !sp_streq(n, "$stderr") && !sp_streq(n, "$stdin") &&
        cr_glob_spellable(n)) {
      TyKind t = comp_ntype(g->c, id);
      if (k == NK_GlobalVariableWriteNode || k == NK_GlobalVariableOrWriteNode ||
          k == NK_GlobalVariableAndWriteNode ||
          k == NK_GlobalVariableOperatorWriteNode) {
        int v = nt_ref(g->nt, id, "value");
        if (v >= 0) t = comp_ntype(g->c, v);
        /* A mutable-String value makes the SLOT a String-or-SpStr union: the
           declaration is emitted before the body, so the fact has to be
           collected here (`$g = +"a"` writes an SpStr into a `String?` slot and
           the emitted setter rejects it). */
        if (v >= 0 && (cr_value_is_spstr(g, v) || cr_value_may_spstr(g, v)))
          nameset_add_copy(&g->spstr_globs, n);
      }
      int found = -1;
      for (int i = 0; i < g->nglobs; i++)
        if (sp_streq(g->globs[i], n)) { found = i; break; }
      if (found >= 0) {
        /* Unify every observed write/read kind, not just "first write wins":
           `$n = nil` then `$n = 5` used to keep TY_NIL, so the slot was declared
           SpValue (nil has no concrete Crystal type) while the writes emitted a
           raw `nil`/`5` into it. ty_unify keeps the nullable scalar instead
           (Int64?), which both writes fit. A poly observation still pins the
           slot to SpValue for good. */
        TyKind old = g->glob_types[found];
        if (cr_is_poly(t) || cr_is_poly(old)) g->glob_types[found] = TY_POLY;
        else g->glob_types[found] = ty_unify(old, t);
      } else if (g->nglobs < 24) {
        g->globs[g->nglobs] = (char *)n;
        g->glob_types[g->nglobs] = t;
        g->nglobs++;
      }
    }
  }
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    cr_scan_globals(g, nt_ref_at(g->nt, id, i));
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++) cr_scan_globals(g, a[j]);
  }
}

static int cr_mentions_last_error(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_GlobalVariableReadNode || k == NK_GlobalVariableWriteNode ||
      k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode ||
      k == NK_GlobalVariableOperatorWriteNode || k == NK_GlobalVariableTargetNode) {
    const char *n = nt_str(g->nt, id, "name");
    if (n && sp_streq(n, "$!")) return 1;
  }
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    if (cr_mentions_last_error(g, nt_ref_at(g->nt, id, i))) return 1;
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (cr_mentions_last_error(g, a[j])) return 1;
  }
  return 0;
}

/* ---- string escaping (Crystal double-quoted literal body) ---- */
/* Is this slice valid UTF-8? Crystal SOURCE must be valid UTF-8, so a string
   literal whose bytes are not (a Ruby "\xff", a binary constant) cannot be
   copied through: those bytes are emitted as \xNN escapes instead, which
   Crystal decodes back to the same bytes. */
static int cr_utf8_slice_ok(const unsigned char *p, size_t len) {
  const unsigned char *end = p + len;
  while (p < end) {
    unsigned char c = *p;
    if (c < 0x80) { p++; continue; }
    size_t need;
    if (c >= 0xC2 && c <= 0xDF) need = 1;
    else if (c >= 0xE0 && c <= 0xEF) need = 2;
    else if (c >= 0xF0 && c <= 0xF4) need = 3;
    else return 0;
    if ((size_t)(end - p) < need + 1) return 0;
    for (size_t i = 1; i <= need; i++)
      if ((p[i] & 0xC0) != 0x80) return 0;
    /* overlong / surrogate / out-of-range lead+continuation pairs */
    if (c == 0xE0 && p[1] < 0xA0) return 0;
    if (c == 0xED && p[1] > 0x9F) return 0;
    if (c == 0xF0 && p[1] < 0x90) return 0;
    if (c == 0xF4 && p[1] > 0x8F) return 0;
    p += need + 1;
  }
  return 1;
}

static void cr_emit_escaped_high(Buf *b, const char *s, size_t len, int esc_high) {
  /* The node table stores string values length-preservingly (nt_put_str takes
     pm_string_length, so a literal like "a\0b" carries a NUL inside val with
     val_len > strlen). Walk the explicit length, never strlen: a literal stopped
     at its embedded NUL silently translated "a\0b" into "a". NUL then falls to
     the control-char branch below and reads \x00 in Crystal, same as Ruby's \0. */
  for (const unsigned char *p = (const unsigned char *)s, *end = p + len;
       p < end; p++) {
    /* Crystal interpolates `#{...}` inside a double-quoted string; a Ruby
       string that holds a literal `#{` (from `'\#{x}'` or an escaped
       interpolation) must have the `#` escaped or the Crystal literal is
       unterminated. */
    if (*p == '#' && p[1] == '{') { buf_puts(b, "\\#"); continue; }
    switch (*p) {
      case '\\': buf_puts(b, "\\\\"); break;
      case '"':  buf_puts(b, "\\\""); break;
      case '\n': buf_puts(b, "\\n"); break;
      case '\t': buf_puts(b, "\\t"); break;
      case '\r': buf_puts(b, "\\r"); break;
      default:
        if (*p < 0x20 || (esc_high && *p >= 0x80))
          buf_printf(b, "\\x%02x", (int)*p);
        else buf_putn(b, (const char *)p, 1);
    }
  }
}

/* The escape used by the callers that copy a whole value: a slice that is not
   valid UTF-8 has every high byte escaped (source validity), a valid one is
   copied exactly as before (so the emitted text does not churn). */
static void cr_emit_escaped(Buf *b, const char *s, size_t len) {
  cr_emit_escaped_high(b, s, len,
                       !cr_utf8_slice_ok((const unsigned char *)(s ? s : ""), len));
}

/* CRuby's Time#strftime answers a formatted string; Crystal's
   Time#to_s(format) has almost the same directive language, but not the same
   one. Probed against CRuby 4.0 on UTC, fixed-offset (+09:00, -05:00) and
   single-digit-day instants: the plain directives below agree byte for byte,
   Crystal spells %p/%P the OTHER way round (its %P is CRuby's %p), it has no
   flag but '-' on %m/%d and '^' on %B/%b/%a/%A, no width but 3/6/9 on %N, and
   %Z/%U/%W/%v/%Q/%+ are not implemented at all (Crystal prints the directive
   back). %Z also differs on a fixed-offset Time (CRuby answers "", Crystal the
   offset text), so it stays refused rather than guessed.
   A LITERAL format is rewritten only when every directive in it is one probed
   identical (%p/%P swapped, ':'-prefixed %z kept); any other byte sequence
   answers 0 and the caller keeps the named refusal. That way no format can
   reach Crystal's own formatter unless the two agree on every directive in it. */
static int cr_strftime_rewrite(const char *f, size_t len, Buf *out) {
  for (size_t i = 0; i < len; i++) {
    if (f[i] != '%') { buf_putn(out, f + i, 1); continue; }
    if (i + 1 >= len) return 0;              /* trailing '%' */
    char d = f[++i];
    if (d == '%') { buf_putn(out, "%%", 2); continue; }
    if (d == '-' || d == '^') {
      if (i + 1 >= len) return 0;
      char e = f[++i];
      if (d == '-' ? (e != 'm' && e != 'd')
                   : (e != 'B' && e != 'b' && e != 'a' && e != 'A'))
        return 0;
      buf_putn(out, f + i - 2, 3);
      continue;
    }
    if (d == ':') {                          /* %:z and %::z, but not %:::z */
      size_t j = i;
      while (j < len && f[j] == ':') j++;
      if (j - i > 2 || j >= len || f[j] != 'z') return 0;
      buf_putn(out, f + i - 1, (j - i) + 2);
      i = j;
      continue;
    }
    if (d >= '0' && d <= '9') {              /* only the %N precisions Crystal has */
      size_t j = i;
      while (j < len && f[j] >= '0' && f[j] <= '9') j++;
      if (j != i + 1 || j >= len || f[j] != 'N' ||
          (d != '3' && d != '6' && d != '9')) return 0;
      buf_putn(out, f + i - 1, 3);
      i = j;
      continue;
    }
    switch (d) {
      case 'p': buf_putn(out, "%P", 2); break;   /* Crystal's %p is lowercase */
      case 'P': buf_putn(out, "%p", 2); break;
      case 'Y': case 'y': case 'C': case 'm': case 'B': case 'b': case 'h':
      case 'd': case 'e': case 'j': case 'H': case 'k': case 'I': case 'l':
      case 'M': case 'S': case 'L': case 'N': case 'z': case 'a': case 'A':
      case 's': case 'u': case 'w': case 'G': case 'g': case 'V': case 'D':
      case 'F': case 'T': case 'R': case 'r': case 'n': case 't': case 'x':
      case 'X': case 'c':
        buf_putn(out, "%", 1);
        buf_putn(out, &d, 1);
        break;
      default:
        return 0;
    }
  }
  return 1;
}

/* Emit a Crystal string literal for a Ruby charset argument (the argument of
   tr/delete/count/squeeze). With `expand` set, an `X-Y` run becomes the explicit
   character set: Crystal's delete/count/squeeze parse ranges, but its tr does
   not, so tr needs them spelled out. A backslash escape and every other
   character are copied verbatim, so `\-` stays an escaped hyphen. Only printable
   ASCII endpoints are expanded; anything else is left as written. */
static void cr_emit_charset_literal(Buf *b, const char *s, int expand) {
  buf_puts(b, "\"");
  for (const char *p = s ? s : ""; *p; ) {
    if (*p == '\\' && p[1]) {
      char esc[3] = { '\\', p[1], 0 };
      cr_emit_escaped(b, esc, 2);
      p += 2; continue;
    }
    if (expand && p[1] == '-' && p[2] != 0) {
      unsigned char a = (unsigned char)p[0], z = (unsigned char)p[2];
      if (a >= 32 && a <= 126 && z >= 32 && z <= 126 && a <= z) {
        for (int c = a; c <= z; c++) { char ch[2] = { (char)c, 0 }; cr_emit_escaped(b, ch, 1); }
        p += 3; continue;
      }
    }
    char ch[2] = { *p, 0 };
    cr_emit_escaped(b, ch, 1);
    p++;
  }
  buf_puts(b, "\"");
}

/* Copy a regex pattern into a /.../ literal, escaping only the delimiter. The
   unescaped source resolves \/ and %r{} slashes to a bare /, which would close
   the Crystal literal early; re-escape it. Backslashes are left as-is -- they
   are regex syntax in both Ruby and Crystal, not string escapes. */
static void cr_emit_regex_pat(Buf *b, const char *s) {
  int in_class = 0;
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
    /* Ruby's \h / \H are the hex-digit class [0-9a-fA-F]; PCRE2 reads \h as
       horizontal whitespace and \H as its negation, so translate. Inside a
       character class the members splice in; outside they form a class. */
    if (*p == '\\' && (p[1] == 'h' || p[1] == 'H')) {
      if (in_class) buf_puts(b, p[1] == 'H' ? "^0-9a-fA-F" : "0-9a-fA-F");
      else          buf_puts(b, p[1] == 'H' ? "[^0-9a-fA-F]" : "[0-9a-fA-F]");
      p++;
      continue;
    }
    /* Ruby's \k<1> is a NUMBERED backreference; PCRE2 rejects a digit-leading
       subpattern name, so translate it to the \1 form (the two are the same
       reference). A named \k<name> is accepted by both and stays as it is. */
    if (*p == '\\' && p[1] == 'k' && p[2] == '<') {
      const unsigned char *q = p + 3;
      int digits = 0;
      while (*q >= '0' && *q <= '9') { q++; digits++; }
      if (digits == 0 && *q == '-' ) {
        const unsigned char *r2 = q + 1;
        int rd = 0;
        while (*r2 >= '0' && *r2 <= '9') { r2++; rd++; }
        if (rd > 0 && *r2 == '>') {
          buf_puts(b, "\\g{");
          buf_putn(b, (const char *)(q + 1), (size_t)rd);
          buf_puts(b, "}");
          p = r2;
          continue;
        }
      }
      if (digits > 0 && *q == '>') {
        buf_puts(b, "\\");
        buf_putn(b, (const char *)(p + 3), (size_t)digits);
        p = q;
        continue;
      }
    }
    if (*p == '\\' && p[1]) { buf_putn(b, (const char *)p, 2); p++; continue; }
    if (*p == '[') in_class = 1;
    else if (*p == ']') in_class = 0;
    if (*p == '/') buf_puts(b, "\\/");
    else buf_putn(b, (const char *)p, 1);
  }
}

/* A StatementsNode holding exactly one child -> that child's id, else -1. */
static int cr_single_expr(const NodeTable *nt, int stmts_id) {
  if (stmts_id < 0) return -1;
  const char *ty = nt_type(nt, stmts_id);
  if (!ty || !sp_streq(ty, "StatementsNode")) return stmts_id;
  int n = 0; const int *arr = nt_arr(nt, stmts_id, "body", &n);
  if (n == 1) return arr[0];
  return -1;
}

/* The scope whose def_node is `def_id`, or NULL. */
static Scope *cr_scope_for_def(Compiler *c, int def_id) {
  for (int s = 1; s < c->nscopes; s++)
    if (c->scopes[s].def_node == def_id) return &c->scopes[s];
  return NULL;
}

static int cr_is_binop(const char *n) {
  return sp_streq(n, "+") || sp_streq(n, "-") || sp_streq(n, "*") || sp_streq(n, "/") ||
         sp_streq(n, "%") || sp_streq(n, "**") || sp_streq(n, "==") || sp_streq(n, "!=") ||
         sp_streq(n, "<") || sp_streq(n, ">") || sp_streq(n, "<=") || sp_streq(n, ">=") ||
         sp_streq(n, "<=>") || sp_streq(n, ">>") || sp_streq(n, "&") ||
         sp_streq(n, "|") || sp_streq(n, "^");
}

/* True for a call node that emits as an infix or prefix operator rather than a
   `recv.method` form. Crystal binds `.` (and `[`) tighter than these, so such a
   node must be parenthesized wherever it is used as a receiver or as an operand
   (`(a + b).to_s`, `a * (b + c)`, `(-x).abs`). */
static int cr_needs_parens(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  const char *n = nt_str(g->nt, id, "name");
  if (!n) return 0;
  return cr_is_binop(n) || sp_streq(n, "-@") || sp_streq(n, "+@") || sp_streq(n, "!");
}

/* True for an expression that spells an assignment (`x = v`, `h[k] = v`,
   `recv.attr = v`). Crystal parses `a || b = v` as `(a || b) = v` and rejects
   it, so an assignment on the right of `||`/`&&` needs its own parentheses
   (`a || (b = v)`) -- the shape `recv[k] ||= v` desugars to. */
static int cr_is_assign_expr(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_CallNode) {
    const char *n = nt_str(g->nt, id, "name");
    if (!n) return 0;
    size_t len = strlen(n);
    if (len < 2 || n[len - 1] != '=') return 0;
    return !(sp_streq(n, "==") || sp_streq(n, "!=") || sp_streq(n, "<=") ||
             sp_streq(n, ">=") || sp_streq(n, "===") || sp_streq(n, "<=>") ||
             sp_streq(n, "=~") || sp_streq(n, "!~"));
  }
  switch (k) {
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode:
    case NK_ClassVariableWriteNode: case NK_GlobalVariableWriteNode:
    case NK_ConstantWriteNode: case NK_ConstantPathWriteNode:
    case NK_MultiWriteNode:
      return 1;
    default:
      return 0;
  }
}

/* A call that carries a `do ... end` block ends with `end`; where such a call
   sits in operand or collection-element position, the `end` would swallow the
   following operator, comma or bracket (`arr.map do ... end >= 0.0`,
   `[f do ... end, g]`). Parenthesize it there. This is deliberately NOT folded
   into cr_needs_parens: a receiver/`[i]` position is left alone, because
   parenthesizing a block call used as the receiver of an index (`arr.map do ...
   end[0]`) is the one shape that would newly BUILD a program whose answer then
   diverges (Float#round's sign of zero, test_issue_3235) -- the honesty rule
   prefers it stay a BUILDFAIL over a silently wrong DIFF. */
static int cr_node_is_blockcall(CrGen *g, int id) {
  return id >= 0 && nt_kind(g->nt, id) == NK_CallNode &&
         nt_ref(g->nt, id, "block") >= 0;
}

/* Emit a subexpression in operand or element position: wrap the operator forms
   cr_needs_parens already knew about, plus a block-bearing call. */
static void cr_emit_operand(CrGen *g, int id, Buf *b) {
  int paren = cr_needs_parens(g, id) || cr_node_is_blockcall(g, id);
  if (paren) buf_puts(b, "(");
  cr_emit_expr(g, id, b);
  if (paren) buf_puts(b, ")");
}
static int cr_recv_nilable_ivar(CrGen *g, int recv);
static int cr_value_maybe_nil(CrGen *g, int id);
static int cr_call_named(CrGen *g, int id, const char *n) {
  if (id >= 0 && nt_kind(g->nt, id) == NK_ParenthesesNode)
    id = nt_ref(g->nt, id, "body");
  if (id >= 0 && nt_kind(g->nt, id) == NK_StatementsNode) {
    int n = 0; const int *a = nt_arr(g->nt, id, "body", &n);
    id = (n == 1) ? a[0] : -1;
  }
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  return nm && sp_streq(nm, n);
}

/* An operator operand that is a nilable slot (an ivar declared `T?` or a local
   bound to a maybe-nil call) asserts `.not_nil!`: Ruby fails on a nil receiver
   or operand at exactly that use. */
static void cr_emit_operand_nn(CrGen *g, int id, Buf *b) {
  int paren = cr_needs_parens(g, id) || cr_node_is_blockcall(g, id);
  if (paren) buf_puts(b, "(");
  cr_emit_expr(g, id, b);
  if (paren) buf_puts(b, ")");
  int assert_nil = cr_recv_nilable_ivar(g, id);
  if (!assert_nil && id >= 0 && nt_kind(g->nt, id) == NK_LocalVariableReadNode) {
    const char *rn = nt_str(g->nt, id, "name");
    assert_nil = rn && cr_pin_has(g, &g->nilable_locals, id, rn);
  }
  /* `sum += items.pop` on empty answers nil in Ruby (a raise at the operand), so
     the pop/shift CALL asserts too. */
  if (!assert_nil && (cr_call_named(g, id, "pop") || cr_call_named(g, id, "shift")))
    assert_nil = 1;
  if (assert_nil) buf_puts(b, ".not_nil!");
}

/* `coll.each_cons(n)` / `coll.each_slice(n)` written WITHOUT a block: in Ruby that
   is an Enumerable source whose every step is ONE Array -- the window or the
   slice -- and Crystal spells the same call as its own lazy Iterator over those
   same Arrays. The blockless call is the whole difference between the languages
   here: Ruby runs its steps eagerly, Crystal does not, and ty_block_yield knows
   nothing about the Enumerator kind the analyzer gives the call. */
static int cr_node_blockless_window(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  if (nt_ref(g->nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !(sp_streq(nm, "each_cons") || sp_streq(nm, "each_slice"))) return 0;
  int argc = 0;
  const int *argv = call_args(g->nt, id, &argc);
  return argc == 1 && argv && argv[0] >= 0;
}

/* A blockless window call whose source is an in-memory collection, seen in
   RECEIVER position. Ruby's answer behaves like an eager Array of windows; the
   same chain on Crystal's Iterator answers an Iterator (`map`/`select`/`flat_map`
   stay lazy, so `p` shows the iterator's struct where Ruby shows an Array), and
   a lazy source also cannot drive the Array-shaped rewrites that follow. A plain
   `.to_a` restores Ruby's shape -- these yield Arrays, not Tuples, so a block's
   `|w, x|` still destructures it. A Range or user-enumerable source is left
   lazy: materializing an unbounded one would hang where Ruby's `first(3)` does
   not, and `(1..6).each_slice(2).to_a` is already the eager answer the program
   asked for. */
static int cr_recv_lazy_window(CrGen *g, int recv) {
  if (!cr_node_blockless_window(g, recv)) return 0;
  int src = nt_ref(g->nt, recv, "receiver");
  if (src < 0) return 0;
  TyKind rt = comp_ntype(g->c, src);
  if (!ty_is_array(rt) && !ty_is_hash(rt)) return 0;
  /* A boxed receiver's window call is a shim expression, not a chainable
     collection, so only a receiver this pass spells NAKED can carry the `.to_a`. */
  if (cr_recv_boxed(g, src) && !cr_recv_pin_kind(g, src)) return 0;
  return 1;
}

/* An Enumerable consumer whose Ruby answer is an Array. The list is exactly the
   names verified against Crystal 1.21 to exist on BOTH shapes a window chain
   carries here -- the materialized Array and the lazy Iterator. Crystal has no
   Array#collect/#filter/#drop_while/#filter_map/#take/#drop and no
   Iterator#collect/#filter/#compact-with-a-block/#drop_while, so a name outside
   the intersection would trade Ruby's wrong value for a build error; take/drop
   in particular are Iterator-only in Crystal, which is how a chain that used to
   build lazily can fail once its source is an Array. */
static int cr_eager_enum_consumer(const char *n) {
  return sp_streq(n, "map") || sp_streq(n, "select") || sp_streq(n, "reject") ||
         sp_streq(n, "flat_map") || sp_streq(n, "take_while") ||
         sp_streq(n, "chunk_while") || sp_streq(n, "slice_when");
}

/* A link a window chain carries between the window and its consumer: the pairing
   calls, whose blockless Crystal form is a lazy Iterator of {value, index}
   Tuples whatever the source, and Ruby's `lazy`, which keeps the window's single
   Array per step. (`with_object` answers its memo, not an Enumerable, so it is
   not a link.) */
static int cr_node_window_link(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  if (nt_ref(g->nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  return nm && (sp_streq(nm, "with_index") || sp_streq(nm, "each_with_index") ||
                sp_streq(nm, "lazy"));
}

/* Does this chain bottom out in a blockless window call, through links that do
   not change what one step hands the block? */
/* The window method at the bottom of a blockless window chain (`each_slice(2)`
   under `.map { }`), or NULL. cr_chain_over_window only answers WHETHER the
   chain is a window; the splat lowering needs to know which one. */
static const char *cr_window_chain_name(CrGen *g, int id, int depth) {
  if (depth > 4 || id < 0) return NULL;
  if (cr_node_blockless_window(g, id)) return nt_str(g->nt, id, "name");
  if (!cr_node_window_link(g, id)) return NULL;
  return cr_window_chain_name(g, nt_ref(g->nt, id, "receiver"), depth + 1);
}

static int cr_chain_over_window(CrGen *g, int id, int depth) {
  if (depth > 4) return 0;
  if (cr_node_blockless_window(g, id)) return 1;
  if (!cr_node_window_link(g, id)) return 0;
  return cr_chain_over_window(g, nt_ref(g->nt, id, "receiver"), depth + 1);
}

/* A chain Ruby runs eagerly but Crystal spells lazily: a blockless window over a
   source this pass left lazy (a Range: materializing an unbounded one would hang
   where Ruby's `first(3)` does not), or a pairing, whose Crystal form is an
   Iterator form on any source. `lazy` is deliberately NOT here -- Ruby's answer
   to `.lazy.map { }` is a Lazy enumerator, not an Array, so materializing it
   would answer a different value rather than Ruby's. */
static int cr_recv_lazy_window_chain(CrGen *g, int recv, int depth) {
  if (depth > 4 || recv < 0 || nt_kind(g->nt, recv) != NK_CallNode) return 0;
  if (nt_ref(g->nt, recv, "block") >= 0) return 0;
  const char *nm = nt_str(g->nt, recv, "name");
  if (nm && (sp_streq(nm, "with_index") || sp_streq(nm, "each_with_index")))
    return cr_chain_over_window(g, nt_ref(g->nt, recv, "receiver"), depth + 1);
  return cr_node_blockless_window(g, recv) && !cr_recv_lazy_window(g, recv);
}

/* Emit a subexpression that sits in receiver or operand position, adding the
   parentheses the operator form needs there. */
/* The value a call answers may be nil although the analyzer typed the result
   concrete: Ruby's String#match (no block) and IO/ARGF gets answer nil on a
   miss/EOF, and Crystal's forms are nilable for the same reason. A local bound
   from one is registered in nilable_locals so a receiver read can assert. */
/* The RangeNode a receiver expression denotes when it is one-sided (beginless
   `..5` or endless `1..`), through parentheses; -1 otherwise. */
static int cr_one_sided_range(CrGen *g, int recv, int *beginless, int *endless) {
  int id = recv;
  while (id >= 0 && nt_kind(g->nt, id) == NK_ParenthesesNode)
    id = cr_single_expr(g->nt, nt_ref(g->nt, id, "body"));
  if (id < 0 || nt_kind(g->nt, id) != NK_RangeNode) return -1;
  int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
  *beginless = (l < 0 && r >= 0);
  *endless = (l >= 0 && r < 0);
  return (*beginless || *endless) ? id : -1;
}

/* Is `id` an array literal (or a local bound to one) whose element KINDS
   differ? A multiple assignment from it binds targets whose emitted Crystal
   type is a UNION (`i, text = [0, "hello"]`). */
static int cr_array_literal_mixed(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode) return cr_array_literal_mixed(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    Scope *sc = comp_scope_of(g->c, id);
    int lit = -1, writes = 0;
    for (int w = 0; n && w < g->nt->count; w++) {
      if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(g->nt, w, "name");
      if (!wn || !sp_streq(wn, n) || comp_scope_of(g->c, w) != sc) continue;
      writes++;
      int v = nt_ref(g->nt, w, "value");
      if (v >= 0 && nt_kind(g->nt, v) == NK_ArrayNode) lit = v;
    }
    if (!n || writes != 1 || lit < 0) return 0;
    id = lit;
  }
  if (nt_kind(g->nt, id) != NK_ArrayNode) return 0;
  int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
  TyKind first = TY_UNKNOWN;
  for (int i = 0; i < n; i++) {
    TyKind t = comp_ntype(g->c, els[i]);
    if (i == 0) first = t;
    else if (t != first) return 1;
  }
  return 0;
}

/* Does `val` (an ArrayNode) hold a beginless/endless Range element? */
static int cr_array_has_endless_range(CrGen *g, int val) {
  if (val < 0 || nt_kind(g->nt, val) != NK_ArrayNode) return 0;
  int n = 0; const int *els = nt_arr(g->nt, val, "elements", &n);
  for (int i = 0; i < n; i++) {
    int u = els[i];
    if (nt_kind(g->nt, u) == NK_ParenthesesNode) u = cr_single_expr(g->nt, nt_ref(g->nt, u, "body"));
    if (u < 0 || nt_kind(g->nt, u) != NK_RangeNode) continue;
    if (nt_ref(g->nt, u, "left") < 0 || nt_ref(g->nt, u, "right") < 0) return 1;
  }
  return 0;
}

/* Does this expression come from an array literal one of whose element Ranges
   is beginless or endless (`[(1.5..), ...][0]`)? A step on it must stay LAZY:
   the materialized form would never finish. */
static int cr_value_endless_source(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode) return cr_value_endless_source(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    return n && cr_pin_has(g, &g->endless_sources, id, n);
  }
  if (k == NK_CallNode && sp_streq(nt_str(g->nt, id, "name") ? nt_str(g->nt, id, "name") : "", "[]")) {
    int r = nt_ref(g->nt, id, "receiver");
    if (r >= 0 && nt_kind(g->nt, r) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(g->nt, r, "name");
      if (rn && cr_pin_has(g, &g->endless_sources, r, rn)) return 1;
      return 0;
    }
    if (r >= 0 && nt_kind(g->nt, r) == NK_ArrayNode) {
      int n = 0; const int *els = nt_arr(g->nt, r, "elements", &n);
      for (int i = 0; i < n; i++) {
        int u = els[i];
        if (nt_kind(g->nt, u) == NK_ParenthesesNode) u = cr_single_expr(g->nt, nt_ref(g->nt, u, "body"));
        if (u < 0 || nt_kind(g->nt, u) != NK_RangeNode) continue;
        if (nt_ref(g->nt, u, "left") < 0 || nt_ref(g->nt, u, "right") < 0) return 1;
      }
    }
  }
  return 0;
}

/* Is `name` (in `sc`) used as the receiver of `next` anywhere? Then a step bound
   to it must answer a lazy Iterator, not the materialized Array. */
static int cr_name_uses_next(CrGen *g, Scope *sc, const char *name) {
  if (!name) return 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *cn = nt_str(g->nt, id, "name");
    if (!cn || !sp_streq(cn, "next")) continue;
    int r = nt_ref(g->nt, id, "receiver");
    if (r < 0 || nt_kind(g->nt, r) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(g->nt, r, "name");
    if (rn && sp_streq(rn, name) && comp_scope_of(g->c, r) == sc) return 1;
  }
  return 0;
}

/* Does this expression's EMITTED Crystal type form a union although the
   analyzer gave it one kind? The emitter ships a union for an element read of a
   MIXED array literal (`[(1..10), 5][0]`) and for a local bound from one.
   TyKind cannot answer this; the literal's element kinds can. */
static int cr_value_emitted_union(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode) return cr_value_emitted_union(g, nt_ref(g->nt, id, "body"));
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    return n && cr_pin_has(g, &g->union_locals, id, n);
  }
  if (k == NK_CallNode && sp_streq(nt_str(g->nt, id, "name") ? nt_str(g->nt, id, "name") : "", "[]")) {
    int r = nt_ref(g->nt, id, "receiver");
    if (r >= 0 && nt_kind(g->nt, r) == NK_ArrayNode) {
      int n = 0; const int *els = nt_arr(g->nt, r, "elements", &n);
      TyKind first = TY_UNKNOWN;
      for (int i = 0; i < n; i++) {
        TyKind t = comp_ntype(g->c, els[i]);
        if (i == 0) first = t;
        else if (t != first) return 1;
      }
    }
  }
  return 0;
}

/* A receiver the string helpers can take safely: a definite String/StrBuf.
   That includes a CALL whose analyzer type is String (`Integer#chr`, `+`, an
   index read): the helper's String? overload asserts the value, so a call that
   is nil at run time raises exactly where Ruby's String#chomp/ord/chop raise
   NoMethodError, instead of taking a build error. A call the analyzer leaves
   poly/unknown keeps the name refusal.
   Locals and ivars are fine: cr_emit_recv already asserts a declared-nilable
   slot. */
static int cr_recv_definite_str(CrGen *g, int recv) {
  if (recv < 0) return 0;
  TyKind t = comp_ntype(g->c, recv);
  if (t != TY_STRING && t != TY_STRBUF) return 0;
  /* A call the analyzer types String but that answers nil at run time and
     hides an unrelated gap behind it stays refused: measured on `gets().chomp`
     and `s.lines.first.chomp`, which emit and then DIFF on their own ARGF /
     line-enumerator seams. The index-read and chr calls are the ones this
     predicate is for. */
  int id = recv;
  while (id >= 0 && nt_kind(g->nt, id) == NK_ParenthesesNode)
    id = cr_single_expr(g->nt, nt_ref(g->nt, id, "body"));
  if (id >= 0 && nt_kind(g->nt, id) == NK_CallNode) {
    const char *cn = nt_str(g->nt, id, "name");
    if (cn && (sp_streq(cn, "gets") || sp_streq(cn, "lines") ||
               sp_streq(cn, "first") || sp_streq(cn, "last")))
      return 0;
    /* `s.lines.first` desugars to an index read on the line Array; only an
       index read OF A STRING is the one-character String this helper is for. */
    if (cn && sp_streq(cn, "[]")) {
      int rr = nt_ref(g->nt, id, "receiver");
      TyKind rt = rr >= 0 ? comp_ntype(g->c, rr) : TY_UNKNOWN;
      if (rt != TY_STRING && rt != TY_STRBUF) return 0;
    }
  }
  return 1;
}

/* Is this user-object type a generated Struct class (whose to_s this backend
   emits with Ruby's `#<struct ...>` rendering)? */
static int cr_ty_is_struct_class(CrGen *g, TyKind t) {
  if (!ty_is_object(t)) return 0;
  int cid = ty_object_class(t);
  return cid >= 0 && cid < g->c->nclasses && g->c->classes[cid].is_struct;
}

/* Is this receiver one of the three IO streams? `STDOUT`/`STDERR`/`STDIN` are
   Crystal's IO::FileDescriptor constants, and the three Ruby globals map to
   them (see the `$stdout` read case), so their method surface is known even
   where the analyzer's TyKind is poly. */
static int cr_recv_is_io_const(CrGen *g, int recv) {
  if (recv < 0) return 0;
  int id = recv;
  while (id >= 0 && nt_kind(g->nt, id) == NK_ParenthesesNode)
    id = cr_single_expr(g->nt, nt_ref(g->nt, id, "body"));
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  const char *n = NULL;
  if (k == NK_ConstantReadNode) n = nt_str(g->nt, id, "name");
  else if (k == NK_GlobalVariableReadNode) n = nt_str(g->nt, id, "name");
  if (!n) return 0;
  return sp_streq(n, "STDOUT") || sp_streq(n, "STDERR") || sp_streq(n, "STDIN") ||
         sp_streq(n, "$stdout") || sp_streq(n, "$stderr") || sp_streq(n, "$stdin");
}

static int cr_value_maybe_nil(CrGen *g, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ParenthesesNode) return cr_value_maybe_nil(g, nt_ref(g->nt, id, "body"));
  if (k != NK_CallNode) return 0;
  if (nt_ref(g->nt, id, "block") >= 0) return 0;   /* the block's value answers */
  const char *nm = nt_str(g->nt, id, "name");
  return nm && (sp_streq(nm, "match") || sp_streq(nm, "gets") ||
                sp_streq(nm, "fetch") || sp_streq(nm, "index") ||
                sp_streq(nm, "rindex") || sp_streq(nm, "find_index") ||
                sp_streq(nm, "find") || sp_streq(nm, "detect"));
}

/* Is this ivar's DECLARATION nilable-typed (the class never assigns it in an
   initialize, so the emitter writes `T?`)? Keyed by class index so the same
   name in another class cannot answer. */
static int cr_recv_nilable_ivar(CrGen *g, int recv) {
  if (nt_kind(g->nt, recv) != NK_InstanceVariableReadNode) return 0;
  const char *name = nt_str(g->nt, recv, "name");
  if (!name) return 0;
  int cid = g->cur_class;
  Scope *sc = comp_scope_of(g->c, recv);
  if (sc && sc->class_id >= 0) cid = sc->class_id;
  if (cid < 0 || cid >= g->c->nclasses) return 0;
  char key[176];
  snprintf(key, sizeof key, "c%d@%s", cid, name);
  return nameset_has(&g->nilable_ivars, key);
}

/* A generated attr_reader whose ivar declaration is nilable answers `T?`:
   `c.block.x` must assert at the call site (Ruby raises on a nil receiver). */
static int cr_recv_nilable_reader(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_CallNode) return 0;
  const char *nm = nt_str(g->nt, recv, "name");
  int r = nt_ref(g->nt, recv, "receiver");
  if (!nm || r < 0 || nt_ref(g->nt, recv, "block") >= 0) return 0;
  int an = 0;
  call_args(g->nt, recv, &an);
  if (an != 0) return 0;
  TyKind rt = comp_ntype(g->c, r);
  int tci = ty_is_object(rt) ? ty_object_class(rt) : -1;
  if (tci < 0) return 0;
  char iv[136];
  snprintf(iv, sizeof iv, "@%s", nm);
  for (int c = tci; c >= 0 && c < g->c->nclasses;
       c = cr_emitted_parent(g, &g->c->classes[c])) {
    ClassInfo *cl = &g->c->classes[c];
    for (int i = 0; i < cl->nreaders; i++) {
      if (!cl->readers[i] || !sp_streq(cl->readers[i], nm)) continue;
      char key[176];
      snprintf(key, sizeof key, "c%d@%s", c, iv);
      return nameset_has(&g->nilable_ivars, key);
    }
  }
  return 0;
}

/* True when `recv` is a read of one of the ENCLOSING method's own parameters.
   Such a parameter is emitted with no annotation, so Crystal monomorphizes the
   body per call site and the value is concrete at run time even when the
   analyzer left it poly -- unlike a poly LOCAL, whose emitted value may be a
   boxed SpValue (a Time read out of a container). */
/* Every call to `sc` passes a NON-EMPTY hash literal at positional parameter
   `pi` (and there is at least one). Used by the Hash pair minters: Ruby's
   min_by/max_by/find answer the winning pair, and a non-empty receiver can
   never answer nil, so the emitted answer may be non-nilable — which a caller's
   `pair[0]` needs. A call we cannot resolve, or one that passes anything else,
   answers 0 (the shape keeps its refusal). */
static int cr_all_calls_nonempty_hash(CrGen *g, Scope *sc, int pi) {
  if (!sc || pi < 0) return 0;
  int calls = 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    int argc = 0; const int *argv = call_args(g->nt, id, &argc);
    if (pi >= argc) continue;
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
    if (!callee) callee = cr_constructor_scope(g, nm, recv);
    if (callee != sc) continue;
    calls++;
    int a = argv[pi];
    if (a < 0 || nt_kind(g->nt, a) != NK_HashNode) return 0;
    int n = 0;
    nt_arr(g->nt, a, "elements", &n);
    if (n <= 0) return 0;
  }
  return calls > 0;
}

/* Does some block passed to a call of `sc` answer a Symbol? A method with a
   `yield` receiver is specialized per call site in Crystal, so one Symbol
   answer is enough to require a Symbol arm (which the runtime cannot mint). */
static int cr_yield_answers_symbol(CrGen *g, Scope *sc) {
  if (!sc) return 0;
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm) continue;
    int blk = nt_ref(g->nt, id, "block");
    if (blk < 0) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    Scope *callee = cr_callee_scope(g, nm, rt, recv < 0);
    if (callee != sc) continue;
    int tail = cr_tail_stmt(g, nt_ref(g->nt, blk, "body"));
    if (tail < 0) continue;
    if (nt_kind(g->nt, tail) == NK_SymbolNode) return 1;
    if (comp_ntype(g->c, tail) == TY_SYMBOL) return 1;
  }
  return 0;
}

static int cr_recv_is_poly_param(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(g->nt, recv, "name");
  Scope *sc = comp_scope_of(g->c, recv);
  if (!rn || !sc) return 0;
  for (int i = 0; i < sc->nparams; i++)
    if (sc->pnames[i] && sp_streq(sc->pnames[i], rn)) return 1;
  return 0;
}

/* A HAND-WRITTEN getter (`def items; @items; end`) whose ivar declaration is
   nilable answers `T?` exactly like a generated attr_reader, so a call on its
   result must assert at the use site (Ruby raises NoMethodError on a nil
   receiver). `c.items << x` through such a getter shipped `items().<<(x)` on
   `Array(SpValue) | Nil` and did not build. */
static int cr_recv_nilable_getter(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_CallNode) return 0;
  const char *nm = nt_str(g->nt, recv, "name");
  if (!nm || nt_ref(g->nt, recv, "block") >= 0) return 0;
  int an = 0;
  call_args(g->nt, recv, &an);
  if (an != 0) return 0;
  /* The getter may be INHERITED (`Sub#more` calls the `items` Box defines), so
     the lookup walks the emitted parent chain from the receiver's class (or
     from the enclosing class for a bare call). */
  int r = nt_ref(g->nt, recv, "receiver");
  int cid;
  if (r >= 0) {
    TyKind rt = comp_ntype(g->c, r);
    cid = ty_is_object(rt) ? ty_object_class(rt) : -1;
  } else {
    cid = g->cur_class;
  }
  if (cid < 0 || cid >= g->c->nclasses) return 0;
  Scope *sc = cr_method_scope_in_chain(g, nm, cid);
  if (!sc || sc->class_id < 0) return 0;
  const char *iv = cr_single_ivar_body(g, sc);
  if (!iv) return 0;
  char key[176];
  snprintf(key, sizeof key, "c%d@%s", sc->class_id, iv);
  return nameset_has(&g->nilable_ivars, key);
}

static void cr_emit_recv(CrGen *g, int recv, Buf *b) {
  /* The receiver position's nil-tolerance: 1 for a nil-safe read (`[]`, `min`,
     `max`, `gets`, `nil?`/`inspect`/`to_s`), 0 when the call itself would fail
     on a nil receiver. Captured before cr_emit_expr clears the ambient flag. */
  int nok = g->nil_ok;
  int paren = cr_needs_parens(g, recv);
  if (paren) buf_puts(b, "(");
  cr_emit_expr(g, recv, b);
  if (paren) buf_puts(b, ")");
  if (cr_recv_lazy_window(g, recv)) buf_puts(b, ".to_a");
  if (!nok) {
    int assert_nil = cr_recv_nilable_ivar(g, recv);
    if (!assert_nil) assert_nil = cr_recv_nilable_reader(g, recv);
    if (!assert_nil) assert_nil = cr_recv_nilable_getter(g, recv);
    if (!assert_nil && recv >= 0 && nt_kind(g->nt, recv) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(g->nt, recv, "name");
      assert_nil = rn && cr_pin_has(g, &g->nilable_locals, recv, rn);
    }
    if (assert_nil) buf_puts(b, ".not_nil!");
  }
}

/* Does a Ruby format string use a named reference ("%<name>spec" or "%{name}")?
   `%%` is an escaped percent and is skipped, so a literal "%%<x>" is not one.
   Only the presence matters: the rewrite that follows renames the hash keys for
   every named reference at once, and leaves a purely positional format alone. */
static int cr_str_has_named_format(const char *s) {
  if (!s) return 0;
  for (const char *p = s; *p; p++) {
    if (*p != '%') continue;
    if (p[1] == '%') { p++; continue; }
    if (p[1] == '<' || p[1] == '{') return 1;
  }
  return 0;
}

/* The 1-based directive index of the FIRST %c directive in a literal format
   (0 when there is none). `%%` is the escaped-percent skip as above; the Ruby
   -only directives are screened to refusals elsewhere, so a surviving literal
   holds only plain conversions. Ruby maps directives to arguments in order,
   so a %c at index i consumes the i-th argument. */
static int cr_fmt_c_index(const char *s) {
  if (!s) return 0;
  int n = 0;
  for (const char *p = s; *p; p++) {
    if (*p != '%') continue;
    p++;
    if (!*p) break;
    if (*p == '%') continue;
    n++;
    if (*p == 'c') return n;
  }
  return 0;
}

/* Does a sub/gsub replacement string use a Ruby backreference that Crystal's
   replacement parser answers differently? `\&` is the whole match, `` \` `` the
   pre-match and `\'` the post-match in Ruby but all stay literal in Crystal;
   `\+` is the last matched group, likewise unexpanded; and `\k<name>` expands to
   the empty string in Ruby when the group did not participate while Crystal
   raises IndexError. `\\` is a literal backslash in both and is skipped, so
   "\\\\&" is not a backreference. */
static int cr_str_has_ruby_only_replacement(const char *s) {
  if (!s) return 0;
  for (const char *p = s; *p; p++) {
    if (*p != '\\') continue;
    char c = p[1];
    if (c == '\\') { p++; continue; }
    if (c == '&' || c == '`' || c == '\'' || c == '+') return 1;
    if (c == 'k' && p[2] == '<') return 1;
  }
  return 0;
}

/* Ruby -> Crystal stdlib name divergences for the unambiguous ones in the PoC
   subset. Keyed on the receiver's inferred type where the mapping depends on it:
   `include?` is `includes?` on Array/String but `has_key?` on Hash (Crystal's
   Hash has no `includes?`). A full backend would grow this into a complete
   receiver-type-aware table; for now only the type-sensitive names are keyed. */
/* Ruby's core class name -> Crystal's spelling of the same type. Only the names
   Crystal actually defines are listed; anything else (Module, Data, Comparable
   in a value position, ...) has no Crystal form and is left alone to fail
   loudly rather than be mapped to a guess. */
static const char *cr_core_class_name(CrGen *g, const char *n) {
  for (int i = 0; i < g->c->nclasses; i++)
    if (sp_streq(g->c->classes[i].name, n)) return NULL;   /* a user class wins */
  if (sp_streq(n, "Integer"))       return "Int";
  if (sp_streq(n, "Numeric"))       return "Number";
  if (sp_streq(n, "NilClass"))      return "Nil";
  if (sp_streq(n, "TrueClass"))     return "Bool";
  if (sp_streq(n, "FalseClass"))    return "Bool";
  if (sp_streq(n, "BasicObject"))   return "Object";
  return NULL;
}

/* A Ruby constant that has an exact Crystal spelling with the same value, so it
   is translated rather than refused. Returns 1 and writes the Crystal
   expression when `path::leaf` has one. Only exact-equivalent spellings belong
   here; a value that merely resembles the Ruby one is a refusal, not a guess. */
static int cr_const_remap(const char *path, const char *leaf, Buf *b) {
  if (!leaf) return 0;
  /* Ruby's IO::SEEK_SET/CUR/END are Crystal's IO::Seek::Set/Current/End; the
     File spellings are aliases in Ruby and take the same enum in Crystal. */
  if (path && (sp_streq(path, "IO") || sp_streq(path, "File"))) {
    if (sp_streq(leaf, "SEEK_SET")) { buf_puts(b, "IO::Seek::Set"); return 1; }
    if (sp_streq(leaf, "SEEK_CUR")) { buf_puts(b, "IO::Seek::Current"); return 1; }
    if (sp_streq(leaf, "SEEK_END")) { buf_puts(b, "IO::Seek::End"); return 1; }
  }
  /* Ruby's Float::INFINITY is a constant VALUE, and a positive-zero divisor is
     the Crystal expression with exactly that value (verified: it compiles and
     prints Infinity). Writing the constant name itself would not compile. A bare
     `Float` read has no owner, so `path` is NULL there and must not be compared. */
  if (path && sp_streq(path, "Float") && sp_streq(leaf, "INFINITY")) {
    buf_puts(b, "(1.0 / 0.0)");
    return 1;
  }
  return 0;
}

/* A Ruby name Crystal's stdlib does not define, so emitting one is a guaranteed
   "undefined constant" build error. Returns the refusal reason, or NULL when the
   name is fine. Keyed by full path where the bare name IS defined but the member
   is not: `Float` is a real Crystal class, `Float::INFINITY` is not one of its
   members, so a bare `Float` must keep working.

   Consulted only after cr_core_class_name has already given a user class of the
   same name priority, so a program's own `class Data` still works -- a class it
   defines is a different thing from the stdlib name it shadows. */
static const char *cr_missing_const(const char *path, const char *leaf) {
  if (!leaf) return NULL;
  static const struct { const char *path; const char *leaf; const char *why; } m[] = {
    /* No Crystal stdlib name of that kind at all. */
    { "TCPServer", NULL, "Crystal's sockets are a separate library with no TCPServer" },
    { "Socket", NULL, "Crystal's sockets are a separate library with no Socket" },
    { "Addrinfo", NULL, "Crystal has no Addrinfo; an address is an Addr" },
    { "Data", NULL, "Crystal 1.21 has no Data.define" },
    { "Enumerator", NULL, "Crystal has no Enumerator" },
    { "Encoding", NULL, "Crystal has no Encoding module" },
    { "Module", NULL, "Crystal has no Module type distinct from Class" },
    { "Queue", NULL, "Crystal's channel type is Channel, not Queue" },
    { "ConditionVariable", NULL, "Crystal has no ConditionVariable" },
    { "Regexp", NULL, "Crystal spells the class Regex; there is no Regexp" },
    { "RUBY_ENGINE", NULL, "Crystal has no RUBY_ENGINE constant" },
    { "FileTest", NULL, "Crystal has no FileTest module" },
    { "Interrupt", NULL, "Crystal has no Interrupt exception class" },
    { "NoMethodError", NULL, "Crystal has no NoMethodError exception class" },
    { "FrozenError", NULL, "Crystal has no FrozenError exception class" },
    { "Complex", NULL, "Crystal has no Complex number type" },
    /* Ruby exception classes Crystal's hierarchy has no name for. A `rescue`
       clause maps StandardError -> Exception and ZeroDivisionError ->
       DivisionByZeroError, but a bare reference (constructing one, is_a?, a
       class value) has no Crystal form, so only the VALUE position is refused
       here. */
    { "StandardError", NULL, "Crystal's base is Exception; StandardError has no Crystal name outside a rescue clause" },
    { "TypeError", NULL, "Crystal has no TypeError exception class" },
    { "NameError", NULL, "Crystal has no NameError exception class" },
    { "ZeroDivisionError", NULL, "Crystal spells it DivisionByZeroError (only in a rescue clause)" },
    { "LocalJumpError", NULL, "Crystal has no LocalJumpError exception class" },
    { "SignalException", NULL, "Crystal has no SignalException exception class" },
    { "UncaughtThrowError", NULL, "Crystal has no UncaughtThrowError exception class" },
    { "ScriptError", NULL, "Crystal has no ScriptError exception class" },
    { "LoadError", NULL, "Crystal has no LoadError exception class" },
    { "SyntaxError", NULL, "Crystal has no SyntaxError exception class" },
    { "SystemExit", NULL, "Crystal has no SystemExit exception class" },
    { "SystemStackError", NULL, "Crystal has no SystemStackError exception class" },
    { "ThreadError", NULL, "Crystal has no ThreadError exception class" },
    { "EOFError", NULL, "Crystal has no EOFError exception class" },
    { "IOError", NULL, "Crystal has no IOError exception class" },
    { "RangeError", NULL, "Crystal has no RangeError exception class" },
    { "RegexpError", NULL, "Crystal has no RegexpError exception class" },
    { "SecurityError", NULL, "Crystal has no SecurityError exception class" },
    { "EncodingError", NULL, "Crystal has no EncodingError exception class" },
    { "StopIteration", NULL, "Crystal has no StopIteration exception class" },
    { "FiberError", NULL, "Crystal has no FiberError exception class" },
    { "ClosedQueueError", NULL, "Crystal has no ClosedQueueError exception class" },
    /* The class exists; the member does not. */
    { "Float", "INFINITY", "Crystal has no Float::INFINITY" },
    { "Float", "NAN", "Crystal has no Float::NAN" },
    { "Float", "MAX", "Crystal spells it Float64::MAX; Ruby's Float::MAX is the same value but the constant has no Ruby-spelled Crystal form here" },
    { "Float", "MIN", "Crystal has no Float::MIN" },
    { "Float", "EPSILON", "Crystal spells it Float64::EPSILON" },
    /* No Crystal counterpart at all. */
    { "Marshal", NULL, "Crystal has no Marshal; its serialization format differs" },
    { "MatchData", NULL, "Crystal spells the match type Regex::MatchData, not MatchData" },
    /* Class-level constants with no Crystal name. */
    { "Process", "CLOCK_MONOTONIC", "Crystal's monotonic clock is Time.monotonic, not a Process constant" },
    { "Process", "CLOCK_REALTIME", "Crystal's wall clock is Time.utc, not a Process constant" },
    { "File", "RDONLY", "Crystal opens with a String mode or File::Flags, which has no Ruby-spelled RDONLY" },
    { "File", "WRONLY", "Crystal opens with a String mode or File::Flags" },
    { "File", "RDWR", "Crystal opens with a String mode or File::Flags" },
    { "File", "CREAT", "Crystal opens with a String mode or File::Flags" },
    { "File", "APPEND", "Crystal opens with a String mode or File::Flags" },
    { "File", "EXCL", "Crystal opens with a String mode or File::Flags" },
    { "File", "TRUNC", "Crystal opens with a String mode or File::Flags" },
  };
  for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) {
    if (m[i].leaf) {
      if (path && sp_streq(m[i].path, path) && sp_streq(m[i].leaf, leaf)) return m[i].why;
    } else if (sp_streq(m[i].path, leaf)) {
      return m[i].why;
    }
  }
  return NULL;
}

/* The name cr_emit_class actually writes for class `ci`: the chain of `name`s
   from the enclosing class outward, joined with "::". cr_emit_class nests each
   class in its enclosing one and prints `ci->name`, so this is the qualified
   name a `rescue`/`raise` must spell to reach it. It differs from the C
   backend's class_ruby_name only for a qualify_colliding_classes rename
   ("Mod__Leaf"), which this emitter does not apply to a class header either, so
   the two agree on every class a rescue can actually name. */
static void cr_class_type_name(const char *qname, int nested, char *out, size_t cap);

static const char *cr_emitted_class_name(Compiler *c, int ci, char *buf, size_t n) {
  int chain[16], depth = 0;
  for (int k = ci; k >= 0 && depth < 16; k = c->classes[k].enclosing_class)
    chain[depth++] = k;
  buf[0] = '\0';
  for (int i = depth - 1; i >= 0; i--) {
    const char *seg = c->classes[chain[i]].name;
    if (!seg) continue;
    if (buf[0]) strncat(buf, "::", n - strlen(buf) - 1);
    /* A class emitted under the stdlib-collision spelling (`Box` -> `Sp_Box`)
       is named by its Crystal spelling in a type position (`is_a?(Box)`). */
    if (depth == 1 && (sp_streq(seg, "Value") || sp_streq(seg, "Box"))) {
      char cb[160];
      cr_class_type_name(seg, 1, cb, sizeof cb);
      strncat(buf, cb, n - strlen(buf) - 1);
    } else
      strncat(buf, seg, n - strlen(buf) - 1);
  }
  return buf;
}

/* ---- exception classes ----
   Crystal 1.21 defines only a handful of exception classes (Exception,
   ArgumentError, IndexError, KeyError, RuntimeError, DivisionByZeroError,
   OverflowError, TypeCastError, NotImplementedError, NilAssertionError,
   InvalidByteSequenceError). Ruby has ~40, and the ones the corpus rescues most
   -- NoMethodError, TypeError, FrozenError -- have no counterpart at all.

   Mapping a missing class to a broad one would be wrong, not a compromise:
   `rescue TypeError` becoming `rescue Exception` catches everything, so a clause
   that should fall through would swallow the error and take the handler branch.
   That is a silent semantic change, so an unmapped class is REFUSED at its Ruby
   line instead (same discipline as every other out-of-subset construct).

   The return value distinguishes the two cases that must behave differently:
     NULL  -> refuse; the caller names the offending clause
     ""    -> Crystal's bare `rescue`, which catches Exception (a bare Ruby
              `rescue` catches StandardError, a strict subset, so this is a
              documented widening rather than an exact match) */
static const char *cr_exception_name(CrGen *g, const char *ruby) {
  if (!ruby) return "";
  /* A user class wins. `rescue App::Error` names one by the qualified path its
     header was emitted under; `rescue Error` inside `module App` names it by the
     leaf (.name), which Crystal resolves lexically to the same type. The
     qualified form used to fall through to the stdlib table and be refused as
     "no Crystal equivalent" -- for a class the emitter had just written itself. */
  for (int i = 0; i < g->c->nclasses; i++) {
    if (sp_streq(g->c->classes[i].name, ruby)) return ruby;  /* a user class wins */
    char qb[256];
    if (sp_streq(cr_emitted_class_name(g->c, i, qb, sizeof qb), ruby)) return ruby;
  }
  /* Same name in both languages. These are the whole of Crystal 1.21's
     hierarchy apart from Exception itself, minus the ones with no Ruby
     counterpart (TypeCastError, NilAssertionError, InvalidByteSequenceError are
     Crystal-only and cannot appear in a Ruby rescue clause). */
  if (sp_streq(ruby, "ArgumentError"))  return "ArgumentError";
  if (sp_streq(ruby, "IndexError"))     return "IndexError";
  if (sp_streq(ruby, "KeyError"))       return "KeyError";
  if (sp_streq(ruby, "RuntimeError"))   return "RuntimeError";
  if (sp_streq(ruby, "OverflowError"))  return "OverflowError";
  if (sp_streq(ruby, "NotImplementedError")) return "NotImplementedError";
  if (sp_streq(ruby, "StandardError"))  return "Exception";
  if (sp_streq(ruby, "Exception"))      return "Exception";
  /* Spelled differently, same meaning: CRuby raises ZeroDivisionError for `1/0`
     and Crystal raises DivisionByZeroError. Both catch the same condition. */
  if (sp_streq(ruby, "ZeroDivisionError")) return "DivisionByZeroError";
  if (sp_streq(ruby, "StopIteration")) return "StopIteration";
  return NULL;
}

/* The Crystal superclass to write for a user EXCEPTION class whose Ruby base has
   no emitted Crystal class of its own (`class MyErr < StandardError`, `<
   NoMethodError`, `< FrozenError`, ...). Emitting no parent lost the message
   constructor, so `MyErr.new("boom")` failed to compile ("wrong number of
   arguments for 'MyErr.new' (given 1, expected 0)"). Naming the base through
   cr_exception_name keeps the bases Crystal HAS exact (ArgumentError,
   RuntimeError, ZeroDivisionError->DivisionByZeroError) and falls back to
   Exception when the Ruby base has no Crystal name. That widening is invisible
   in the subset: the ancestor relation is only observable through is_a? /
   superclass / ancestors (all refused), and the one broad rescue (StandardError
   and the bare form) already maps to Exception. NULL for a non-exception class. */
static const char *cr_exception_superclass(CrGen *g, ClassInfo *ci) {
  int cidx = (int)(ci - g->c->classes);
  if (cidx < 0 || cidx >= g->c->nclasses) return NULL;
  if (!class_is_exc_subclass(g->c, cidx)) return NULL;
  int par = ci->parent;
  const char *pn = (par >= 0 && par < g->c->nclasses) ? g->c->classes[par].name : NULL;
  if (pn) {
    const char *cn = cr_exception_name(g, pn);
    if (cn && *cn) return cn;
  }
  return "Exception";
}

/* The dotted/colon name of an exception operand in a rescue clause, e.g.
   "Math::DomainError" or "IO::EAGAINWaitReadable". Returns NULL for a node
   that is not a plain class reference (`rescue *list` is a SplatNode, a
   non-class operand is a TypeError in CRuby) -- the caller refuses those. */
static const char *cr_exception_operand(CrGen *g, int id) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_ConstantReadNode) return nt_str(g->nt, id, "name");
  if (k != NK_ConstantPathNode) return NULL;
  const char *leaf = nt_str(g->nt, id, "name");
  if (!leaf) return NULL;
  /* Build the full A::B::C path by walking the parent chain. `Math::DomainError`
     has parent ConstantReadNode(Math); deeper paths are rare but legal. */
  int cur = nt_ref(g->nt, id, "parent");
  if (cur < 0) return leaf;
  const char *parent = NULL;
  NodeKind pk = nt_kind(g->nt, cur);
  if (pk == NK_ConstantReadNode) parent = nt_str(g->nt, cur, "name");
  else if (pk == NK_ConstantPathNode) {
    const char *pl = nt_str(g->nt, cur, "name");
    int gpar = nt_ref(g->nt, cur, "parent");
    const char *pp = (gpar >= 0 && nt_kind(g->nt, gpar) == NK_ConstantReadNode)
                     ? nt_str(g->nt, gpar, "name") : NULL;
    if (pl && pp) { char buf[128]; snprintf(buf, sizeof buf, "%s::%s", pp, pl); parent = buf; }
    else parent = pl;
  }
  if (!parent) return leaf;
  static char path[128];
  snprintf(path, sizeof path, "%s::%s", parent, leaf);
  return path;
}

/* The list of classes Crystal 1.21 actually has, for the refusal message. Kept
   in one place so it cannot drift from cr_exception_name above. */
#define CR_NO_CRYSTAL_EXC \
  "Crystal 1.21 defines only Exception, ArgumentError, IndexError, KeyError, " \
  "RuntimeError, DivisionByZeroError, OverflowError, NotImplementedError, " \
  "TypeCastError, NilAssertionError and InvalidByteSequenceError"

/* Emit the `rescue` line of one RescueNode.

   Crystal's clause syntax is not Ruby's. The classes are joined with `|` rather
   than `,`, and the bound variable is introduced with ` : ` -- `rescue e` alone
   is a CATCH-ALL that binds e, and `rescue A | B => e` does not parse at all.
   A clause with both a type list and a binding is `rescue e : A | B`. */
static void cr_emit_rescue_head(CrGen *g, int clause, const char *vn, Buf *b, int indent) {
  int nexc = 0; const int *exc = nt_arr(g->nt, clause, "exceptions", &nexc);

  cr_indent(b, indent);
  buf_puts(b, "rescue");
  /* A binding takes `rescue e` when the clause is catch-all and `rescue e : A`
     when it is restricted. The trailing colon is emitted with the list, so a
     catch-all does not produce a dangling `rescue e :`. */
  if (vn) buf_printf(b, " %s", vn);
  if (vn && nexc > 0) buf_puts(b, " :");
  for (int i = 0; i < nexc; i++) {
    const char *nm = cr_exception_operand(g, exc[i]);
    if (!nm) {
      cr_mark_unsupported(g, exc[i],
        "a rescue clause operand that is not a class reference (Crystal rescue "
        "needs an exception class)");
      buf_printf(b, "%sException", i ? " | " : " ");
      continue;
    }
    const char *cn = cr_exception_name(g, nm);
    if (!cn) {
      /* Refuse the CLASS, not the clause, and name it: the message should point
         at the exception the programmer actually has to deal with. */
      char why[300];
      snprintf(why, sizeof why,
               "the exception class '%s' has no Crystal equivalent: "
               CR_NO_CRYSTAL_EXC, nm);
      cr_mark_unsupported(g, exc[i], why);
      buf_printf(b, "%sException", i ? " | " : " ");
      continue;
    }
    buf_printf(b, "%s%s", i ? " | " : " ", cn);
  }
  buf_puts(b, "\n");
}

/* begin/rescue/else/ensure. `indent` is the indentation of the `begin` keyword.
   A BeginNode with no rescue/else/ensure protects nothing, so it is emitted as
   plain statements -- that also keeps the `begin ... end while cond` do-while
   idiom from picking up a handler frame. */
static void cr_emit_rescue(CrGen *g, int id, Buf *b, int indent) {
  int body   = nt_ref(g->nt, id, "statements");
  int clause = nt_ref(g->nt, id, "rescue_clause");
  int else_c = nt_ref(g->nt, id, "else_clause");
  int ens_c  = nt_ref(g->nt, id, "ensure_clause");
  int else_stmts = else_c >= 0 ? nt_ref(g->nt, else_c, "statements") : -1;
  int ens_stmts  = ens_c  >= 0 ? nt_ref(g->nt, ens_c,  "statements") : -1;

  /* An EMPTY else (`begin; 1; rescue; 2; else; end`) has an else_clause but no
     statements node, and Ruby answers nil for it: keep the handler frame so the
     explicit nil below is emitted. */
  if (clause < 0 && else_c < 0 && ens_stmts < 0) {
    cr_emit_stmts(g, body, b, indent);
    return;
  }

  cr_indent(b, indent);
  buf_puts(b, "begin\n");
  cr_emit_stmts(g, body, b, indent + 1);

  /* `rescue`/`else`/`ensure` sit at the `begin` level, their bodies one step in:
     the shape a Crystal reader expects. Crystal does not care about columns, but
     the emitted file is meant to be read. */
  int saw_catchall = 0;
  while (clause >= 0) {
    int ref = nt_ref(g->nt, clause, "reference");
    const char *vn = (ref >= 0) ? nt_str(g->nt, ref, "name") : NULL;
    int nexc = 0; nt_arr(g->nt, clause, "exceptions", &nexc);
    /* A catch-all clause followed by a specific one is meaningful in Ruby and
       inexpressible in Crystal. Ruby's bare `rescue` matches StandardError only,
       so a later `rescue Exception` is still reachable for a ScriptError or a
       bare Exception -- that is the whole point of the idiom. Crystal's bare
       `rescue` already matches everything, so the later clause is dead, and the
       compiler rejects the order outright ("specific rescue must come before
       catch-all rescue"). Reordering it would silently change which clause runs,
       so the program is refused instead. */
    if (saw_catchall && nexc > 0) {
      cr_mark_unsupported(g, clause,
        "a specific rescue clause after a catch-all one (Ruby's bare `rescue` "
        "matches StandardError only, so the later clause is reachable there; "
        "Crystal's catch-all already matches everything)");
      break;
    }
    /* A clause that binds no name still has to re-raise correctly, so when the
       Ruby clause is catch-all with no `=> v` a name is synthesized and emitted
       on the rescue line as well, so that a bare `raise` in the body has
       something to name. A synthesized name cannot collide: Ruby code in that
       body has no handle on the exception (`$!` is the only way in, and this
       body is being translated to Crystal), so nothing else can refer to it. */
    char synth[24];
    if (!vn) {
      snprintf(synth, sizeof synth, "_sp_ex%d", g->unsupported + (int)clause);
      vn = synth;
    }
    cr_emit_rescue_head(g, clause, vn, b, indent);
    if (nexc == 0) saw_catchall = 1;
    const char *save = g->rescue_var;
    g->rescue_var = vn;
    int cl_stmts = nt_ref(g->nt, clause, "statements");
    if (g->uses_last_error) {
      /* `$!` answers this clause's exception while its body runs, and Ruby
         restores the enclosing `$!` when the clause finishes. Set it here and
         restore it in an `ensure`, so the clause's VALUE is still its body's
         last expression (Crystal's begin/ensure is an expression). */
      char prev[32];
      snprintf(prev, sizeof prev, "_sp_err%d", g->tmp_seq++);
      cr_indent(b, indent + 1);
      buf_printf(b, "%s = SpErr.last\n", prev);
      cr_indent(b, indent + 1);
      buf_printf(b, "SpErr.last = %s\n", vn);
      cr_indent(b, indent + 1);
      buf_puts(b, "begin\n");
      cr_emit_stmts(g, cl_stmts, b, indent + 2);
      cr_indent(b, indent + 1);
      buf_puts(b, "ensure\n");
      cr_indent(b, indent + 2);
      buf_printf(b, "SpErr.last = %s\n", prev);
      cr_indent(b, indent + 1);
      buf_puts(b, "end\n");
    } else {
      cr_emit_stmts(g, cl_stmts, b, indent + 1);
    }
    g->rescue_var = save;
    clause = nt_ref(g->nt, clause, "subsequent");
  }
  if (else_c >= 0) {
    cr_indent(b, indent); buf_puts(b, "else\n");
    /* Ruby's `begin ... rescue ... else ... end` answers the ELSE clause's
       value, and an empty else answers nil. Crystal keeps the begin body's
       value when the else branch has no statements, so an explicit nil is
       emitted (the `m`/`n` shapes in begin_else_value.rb). */
    int en = 0;
    if (else_stmts >= 0) {
      const char *ety = nt_type(g->nt, else_stmts);
      if (ety && sp_streq(ety, "StatementsNode"))
        nt_arr(g->nt, else_stmts, "body", &en);
      else
        en = 1;
    }
    if (en == 0) { cr_indent(b, indent + 1); buf_puts(b, "nil\n"); }
    else cr_emit_stmts(g, else_stmts, b, indent + 1);
  }
  if (ens_stmts >= 0) {
    cr_indent(b, indent); buf_puts(b, "ensure\n");
    cr_emit_stmts(g, ens_stmts, b, indent + 1);
  }
  cr_indent(b, indent);
  buf_puts(b, "end\n");
}

/* True when ANY user scope or accessor in the program defines a method named `n`.
   Needed where the receiver's own class is not statically known: `cr_user_method_ok`
   matches on the receiver's class, so it cannot answer for a poly value, yet a remap
   that assumes a builtin stdlib spelling would shadow a user method carrying the
   Ruby name. */
static int cr_any_method_named(CrGen *g, const char *n) {
  if (!n) return 0;
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (sc->name && sp_streq(sc->name, n)) return 1;
  }
  for (int c = 0; c < g->c->nclasses; c++) {
    ClassInfo *cl = &g->c->classes[c];
    for (int i = 0; i < cl->nreaders; i++)
      if (sp_streq(cl->readers[i], n)) return 1;
    for (int i = 0; i < cl->nwriters; i++)
      if (cl->writers[i] && sp_streq(cl->writers[i], n)) return 1;
  }
  return 0;
}

static const char *cr_translate_name(CrGen *g, int id, int recv, const char *n) {
  /* Ruby's Array#prepend IS #unshift (same variadic prepend-and-return-self);
     Crystal spells only unshift. A String receiver keeps `prepend` (a Ruby
     mutator with no Crystal form), so the rewrite is keyed on the receiver. */
  if (sp_streq(n, "prepend")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;

    if ((ty_is_array(rt) || ty_is_obj_array(rt)) && !cr_user_method_ok(g, n, rt, 0))
      return "unshift";
  }
  /* Ruby's kind_of? IS is_a? (the same method; the exact-class question is
     instance_of?), and Crystal spells only is_a?. A program's own kind_of?
     keeps its name. */
  if (sp_streq(n, "kind_of?")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (!cr_user_method_ok(g, n, rt, recv < 0)) return "is_a?";
  }
  /* Ruby's Array#collect! IS #map! (the same in-place transform returning the
     array); Crystal spells only map!. Guarded on the receiver being an Array
     family and not a user method, so a class's own `collect!` keeps its name. */
  if (sp_streq(n, "collect!") && recv >= 0) {
    TyKind rt = comp_ntype(g->c, recv);
    if ((ty_is_array(rt) || ty_is_obj_array(rt)) && !cr_user_method_ok(g, n, rt, 0))
      return "map!";
  }
  /* Ruby's Hash#key? IS has_key? (same key comparison, same answer); Crystal
     spells only the latter. */
  /* A receiver the analyzer leaves unknown is a generic parameter; Ruby's
     key? IS has_key?, and Crystal defines key? on nothing, so the rename can
     only help (a non-Hash receiver answers the same NoMethodError either way). */
  if (sp_streq(n, "key?") && recv >= 0 &&
      (ty_is_hash(comp_ntype(g->c, recv)) ||
       comp_ntype(g->c, recv) == TY_UNKNOWN ||
       comp_ntype(g->c, recv) == TY_POLY))
    return "has_key?";
  /* Ruby's Array#member? and Hash#member? are exact aliases of include? and
     key?. (Range#member? is the String#upto walk, NOT this alias, so a Range
     receiver keeps the Ruby name and its own path.) */
  if (sp_streq(n, "member?") && recv >= 0 &&
      !cr_user_method_ok(g, n, comp_ntype(g->c, recv), 0)) {
    TyKind rt = comp_ntype(g->c, recv);
    if (ty_is_hash(rt)) return "has_key?";
    if (ty_is_array(rt) || ty_is_obj_array(rt)) return "includes?";
    /* A receiver whose class is not statically known can be a Hash (has_key?)
       or an Array (includes?); the union's arms spell it two ways, so no single
       name resolves it. Name the shape instead of shipping a build error. */
    if ((rt == TY_POLY || rt == TY_UNKNOWN) && !cr_any_method_named(g, n))
      cr_mark_unsupported(g, id, "a call to `member?` on a receiver whose class "
                                 "is not statically known (a Hash spells it "
                                 "has_key?, an Array includes?)");
  }
  if (sp_streq(n, "include?")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    /* Hash#include? checks keys; Crystal's Hash answers that as has_key?. */
    if (ty_is_hash(rt)) return "has_key?";
    /* A concrete user object that defines its own `include?` keeps the Ruby name --
       there is nothing to remap to, and Crystal would reject `includes?`. */
    if (cr_user_method_ok(g, n, rt, 0)) return n;
    /* Crystal's Array/Set spell it `includes?`, so a CONCRETE receiver always
       remaps, even in a program that defines its own `include?` somewhere else
       (`@names.include?(x)` on an `Array(String)` is unaffected).
       A receiver whose class is NOT statically known is the hard case: the value can
       be a user class defining `include?` OR an Array, and the two arms spell the
       method DIFFERENTLY, so no single name resolves the union
       (`(Tags | Array(String))#include?` is `undefined method 'include?' for
       Array(String)`, and `includes?` is undefined for Tags). Renaming cannot fix
       that; it needs boxed dispatch. So it is refused HERE, by name, rather than
       emitted as a build error. */
    if (cr_any_method_named(g, n)) {
      Buf probe; memset(&probe, 0, sizeof probe);
      int concrete = cr_map_type(g, rt, &probe);
      free(probe.p);
      if (!concrete)
        cr_mark_unsupported(g, id, "a call to a user-defined method on a receiver "
                                   "whose class is not statically known (the union's "
                                   "arms spell the method differently)");
    }
    return "includes?";
  }
  if (sp_streq(n, "length")) {
    /* A concrete user object that defines its own `length` keeps the Ruby name --
       the rename is for Array/Hash/String, and Crystal has no `length` on a user
       class (it would ship `undefined method 'size'` as a build error). */
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (cr_user_method_ok(g, n, rt, recv < 0)) return n;
    /* A receiver whose class is not statically known can be a user object that
       defines its own `length`; the union's arms then spell the method two
       different ways and no single rename resolves it, so refuse by name rather
       than ship the build error. A widened ARRAY keeps the rename: Ruby's
       Array#length is the container's, whatever the elements are. */
    if (recv >= 0 && (rt == TY_POLY || rt == TY_UNKNOWN) && cr_any_method_named(g, n))
      cr_mark_unsupported(g, id, "a call to `length` on a receiver whose class is "
                                 "not statically known (the union's arms spell the "
                                 "method differently)");
    return "size";
  }
  /* Ruby spells these predicate methods in the third person; Crystal does not.
     A program-defined class/poly method keeps the Ruby name: a class-value
     receiver (the share_strings class tables) has no String arm to rename. */
  if (sp_streq(n, "start_with?")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (rt != TY_STRING && rt != TY_STRBUF &&
        (cr_user_method_ok(g, n, rt, recv < 0) || cr_program_defines_method(g, n)))
      return n;
    return "starts_with?";
  }
  if (sp_streq(n, "end_with?")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (rt != TY_STRING && rt != TY_STRBUF &&
        (cr_user_method_ok(g, n, rt, recv < 0) || cr_program_defines_method(g, n)))
      return n;
    return "ends_with?";
  }
  if (sp_streq(n, "exclude_end?"))  return "excludes_end?";
  /* Ruby's Hash#each_pair is an alias of Hash#each; Crystal spells it `each`
     (a block gets key, value; a blockless call is the pair iterator). */
  if (sp_streq(n, "each_pair") && recv >= 0) {
    TyKind eprt = comp_ntype(g->c, recv);
    if (ty_is_hash(eprt) || cr_recv_pin_kind(g, recv) == 2) return "each";
    /* A receiver whose class is not statically known may be a user class that
       spells the name `each_pair` (Crystal's Hash spells it `each`): no single
       name resolves the union, so refuse by name rather than emit one arm's
       spelling, exactly as `include?` does. */
    if (cr_any_method_named(g, n)) {
      Buf eprobe; memset(&eprobe, 0, sizeof eprobe);
      int epconc = cr_map_type(g, eprt, &eprobe);
      free(eprobe.p);
      if (!epconc)
        cr_mark_unsupported(g, id, "a call to a user-defined method on a receiver "
                                   "whose class is not statically known (the union's "
                                   "arms spell the method differently)");
    }
  }
  /* Ruby's Time#mon / Time#mday are aliases of month / day; Crystal spells the
     full names. */
  if ((sp_streq(n, "mon") || sp_streq(n, "mday")) && recv >= 0 &&
      comp_ntype(g->c, recv) == TY_TIME) {
    if (cr_user_method_ok(g, n, TY_TIME, 0)) return n;
    return sp_streq(n, "mon") ? "month" : "day";
  }
  /* Ruby's `filter`/`filter!` are aliases of `select`/`select!` on the receivers
     Ruby defines them on (Array, Hash, Set); Crystal spells them `select`. A
     user class that defines its own keeps the name. */
  if (sp_streq(n, "filter") || sp_streq(n, "filter!")) {
    TyKind frt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (cr_user_method_ok(g, n, frt, 0)) return n;
    return sp_streq(n, "filter!") ? "select!" : "select";
  }
  /* Ruby's Range#cover?(other_range) walks the other Range's endpoints;
     Crystal's covers? with a Range argument fails to typecheck (its
     implementation compares the Range itself against the endpoints --
     "undefined method '>=' for Range(Int64, Int64)" inside its stdlib), so
     the Range-argument shape is refused at the Ruby line. A scalar argument
     is Crystal's ordinary covers? and rides below. */
  if (sp_streq(n, "cover?")) {
    int cargc = 0;
    const int *cargs = call_args(g->nt, id, &cargc);
    if (cargc == 1) {
      TyKind at = comp_ntype(g->c, cargs[0]);
      if (at == TY_RANGE || at == TY_STR_RANGE) {
        cr_mark_unsupported(g, id, "a Range#cover? with a Range argument "
                                  "(Crystal's covers? cannot type a Range "
                                  "against the endpoints of another Range)");
        return "covers?";
      }
    }
    return "covers?";
  }
  /* Class-level predicates: Crystal spells these in the plural. */
  if (sp_streq(n, "exist?"))        return "exists?";
  if (sp_streq(n, "chdir"))         return "cd";
  /* Time#to_i is epoch seconds, which Crystal names to_unix. Only on a Time:
     Integer#to_i is an identity conversion that Crystal has no need to name. */
  if (sp_streq(n, "to_i") && recv >= 0 && comp_ntype(g->c, recv) == TY_TIME)
    return "to_unix";
  /* Enumerable#inject is Enumerable#reduce; the shared desugarer rewrites the
     symbol/block forms in place but keeps the `inject` name. The operator
     form given BY A VARIABLE (`a.inject(op)` for an op local, which the
     desugarer leaves) has no Crystal spelling: reduce takes only a block, so
     refuse it here rather than ship the build error. */
  if (sp_streq(n, "inject")) {
    int iargc = 0;
    const int *iargs = call_args(g->nt, id, &iargc);
    for (int i = 0; i < iargc; i++)
      if (comp_ntype(g->c, iargs[i]) == TY_SYMBOL) {
        cr_mark_unsupported(g, id, "the operator fold of inject given by a "
                                  "variable (Crystal's reduce takes only a "
                                  "block, and the literal symbol form is "
                                  "already rewritten at cr_emit_call_special)");
        return "reduce";
      }
    return "reduce";
  }
  /* Ruby's Enumerable#entries is an alias of to_a (a fresh Array); Crystal
     spells it to_a on Range/Array/Hash/Set. A user method is emitted verbatim
     (def names are not translated), so it must be kept as-is. A Dir is the
     exception: Crystal has both Dir.entries and Dir#entries and they answer the
     same listing Ruby's do (including "." and ".."), while Dir.to_a is not even
     a method -- the rename would turn a working call into an "undefined method"
     build error. */
  if (sp_streq(n, "entries")) {
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    if (rt == TY_DIR) return n;
    if (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
        sp_streq(nt_str(g->nt, recv, "name"), "Dir")) return n;
    if (cr_user_method_ok(g, n, rt, recv < 0)) return n;
    return "to_a";
  }
  /* Ruby's Dir#to_path is the directory path; Crystal names it Dir#path. */
  if (sp_streq(n, "to_path") && recv >= 0 && comp_ntype(g->c, recv) == TY_DIR)
    return "path";
  return n;
}

/* A method that does not exist on this receiver, so the call is a guaranteed
   "undefined method" build error. Returns the refusal reason, or NULL.

   This is the other half of the honesty gate. cr_builtin_ok is a NAME
   allowlist, so it can only refuse a name it does not know -- it cannot notice
   that `<<` is fine on an Array and undefined on a String, or that a class
   receiver like `Time` is not concrete in this type model and so never reaches
   the concrete-receiver check in cr_emit_call at all. Those names are in
   cr_builtin_ok (or slip past it entirely) and still cannot compile, so they are
   matched here by (receiver, name).

   Keyed by receiver rather than by name alone on purpose: `<<` must keep working
   on Array, `<<` on String is refused, and a program may define either name on
   its own class. User methods are checked first by the caller, so a class the
   program defines is never matched here. */
/* The `pack`/`unpack1` directive subset the Crystal runtime implements. Only a
   LITERAL format is translated, and only when every directive is covered: an
   unsupported one keeps the program's named refusal rather than answering
   wrongly. `m` is accepted as `m0` (strict base64, no line breaks); `Q` only
   with the explicit `<` byte order (the big-endian form can produce a Bignum,
   which the backend does not have). */
static int cr_pack_fmt_ok(const char *fmt, int unpack) {
  if (!fmt) return 0;
  for (const char *p = fmt; *p; ) {
    char d = *p++;
    if (unpack) {
      if (d == 'Q') {
        if (*p != '<') return 0;
        p++;
      } else if (d != 'C') {
        return 0;
      }
    } else {
      if (d == 'm') {
        if (*p != '0') return 0;
        p++;
      } else if (d != 'C' && d != 'n' && d != 'U') {
        return 0;
      }
    }
    while (*p >= '0' && *p <= '9') p++;
    if (*p == '*') p++;
  }
  return 1;
}

static const char *cr_missing_method(CrGen *g, int id, int recv, const char *name) {
  if (!name) return NULL;
  if (recv >= 0 && cr_read_is_spstr(g, recv) && cr_spstr_mutator(name)) return NULL;
  /* Ruby's Array#slice / Hash#slice / String#slice / Symbol#slice have no
     Crystal method at all -- Crystal's Array and Hash have `[]` but not `slice`
     (verified against Crystal 1.21). A user class defining `slice` is matched
     before this table (the caller passes NULL for a user method), so a
     remaining `slice` is a guaranteed "undefined method". Refusing by name also
     covers a union receiver that the container-family checks below cannot name. */
  /* Regexp.union builds a Ruby-flavoured source: a Regexp argument is wrapped
     as `(?-mix:...)`, which Crystal's Regex.union does not do, so the rendered
     pattern differs. The class table's Regexp row cannot fire when the program
     reopens `class Regexp` (the user-class shadow check), so it is named here. */
  if (sp_streq(name, "union") && recv >= 0 &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Regexp"))
    return "Regexp.union builds a Ruby-flavoured source ((?-mix: groups); "
           "Crystal's Regex.union renders differently, and there is no Regexp "
           "class object)";
  /* Crystal's Symbols are compile-time only. A literal String can be spelled as
     a Symbol (`:"foo"`), but a run-time String cannot be interned at all, so
     `to_sym`/`intern` on anything but a Symbol receiver is refused by name
     rather than emitted as an undefined method. */
  if ((sp_streq(name, "to_sym") || sp_streq(name, "intern")) && recv >= 0) {
    TyKind symt = comp_ntype(g->c, recv);
    if (symt != TY_SYMBOL)
      return "Crystal cannot create a Symbol from a run-time String (symbols are compile-time)";
  }

  /* The module or class a call is on, for the table below. A bare constant
     (`GC.start`) names it directly; `Thread.new{...}.value` names it through the
     constructor, so resolve one `new` hop as well. NULL when the receiver is a
     value of some other shape. The type model gives a bare class receiver
     TY_UNKNOWN, so the generic concrete-receiver gate in cr_emit_call cannot see
     these calls at all; that is why the check is by name here. */
  const char *mod = NULL;
  if (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    mod = nt_str(g->nt, recv, "name");
  } else if (recv >= 0 && nt_kind(g->nt, recv) == NK_CallNode) {
    int inner = nt_ref(g->nt, recv, "receiver");
    const char *ctor = nt_str(g->nt, recv, "name");
    if (inner >= 0 && ctor && sp_streq(ctor, "new") &&
        nt_kind(g->nt, inner) == NK_ConstantReadNode)
      mod = nt_str(g->nt, inner, "name");
  }
  struct { const char *recv; const char *meth; const char *why; } const t[] = {
    { "GC",      "start", "Crystal's GC has no start" },
    { "GC",      "stat",  "Crystal's GC has no stat; timing is Process.monotonic_time" },
    { "Thread",  "value", "Crystal's Thread has no value; join then read a field" },
    { "File",    "stat",  "Crystal's File has no class-level stat; use File.info" },
    { "File",    "mtime", "Crystal's File has no class-level mtime; use File.info(path).modification_time" },
    { "Process", "uid",   "Crystal's Process has no uid" },
    { "Process", "euid",  "Crystal's Process has no euid" },
    { "Array",   "allocate", "Crystal cannot allocate a generic Array without its element type" },
    { "Hash",    "allocate", "Crystal cannot allocate a generic Hash without its key/value types" },
    { "File",    "lstat", "Crystal's File has no class-level lstat" },
    { "Time",    "to_a",  "Crystal's Time has no to_a" },
    { "Time",    "mktime", "Crystal spells mktime Time.local" },
    { "Kernel",  "gets",  "Crystal reads stdin with gets, not Kernel.gets" },
    { "Object",  "new",   "Crystal's Object is not instantiable with new" },
    { "Struct",  "new",   "only a top-level S = Struct.new(..) is translated; a Struct factory call has no Crystal form" },
    { "Fiber",   "yield", "Crystal's Fiber.yield takes no value (Ruby's passes one out)" },
    { "Signal",  "trap",  "Crystal has no Signal.trap; a handler is not part of this subset" },
    { "Signal",  "signame", "Crystal has no Signal.signame" },
    { "Random",  "urandom", "Crystal's secure randomness is Random::Secure" },
    { "ENV",     "key?",  "Crystal's ENV has no key?; use has_key?" },
    { "ENV",     "update", "Crystal's ENV has no update" },
    /* File/Dir surface Crystal does not carry. `realdirpath` and `readable_real?`
       and friends answer "the real id", not the effective one, and Crystal's
       File.readable? is the effective test; `realdirpath` also resolves a
       missing file's parent, which Crystal's File.real_path (which raises)
       cannot. `birthtime` has no slot at all -- File::Info stops at
       modification_time. Each would otherwise emit an "undefined method". */
    { "File",    "readable_real?",   "Crystal distinguishes real from effective ids only through File.info; there is no File.readable_real?" },
    { "File",    "writable_real?",   "Crystal has no File.writable_real? (File.writable? is the effective-id test)" },
    { "File",    "executable_real?", "Crystal has no File.executable_real? (File.executable? is the effective-id test)" },
    { "File",    "realdirpath",      "Crystal's File.real_path raises on a missing file; Ruby's realdirpath resolves the parent instead" },
    { "File",    "birthtime",        "Crystal's File::Info has no creation time" },
    { "File",    "mkfifo",           "Crystal's File has no mkfifo" },
    { "File",    "extname",          "Crystal's File.extname answers \"\" where Ruby answers \".\" (a last component ending in a dot); refusing is better than the wrong value" },
    { "Dir",     "for_fd",           "Crystal's Dir cannot be built from a file descriptor" },
  };
  if (mod) {
    /* Class-object reflection -- `Dog.ancestors`, `Dog.method_defined?`,
       `M.const_get`. Ruby's Class/Module query surface has no Crystal form even
       when the class is the program's own, so this is checked BEFORE the
       user-class shadow test (which only protects the *instance* methods a
       program defines). */
    static const char *const refl[] = {
      "ancestors", "superclass", "subclasses", "method_defined?",
      "const_defined?", "const_get", "const_set", "instance_method",
      "singleton_class?", "instance_methods", "public_instance_methods",
      "private_instance_methods", "protected_instance_methods",
      "public_method_defined?", "private_method_defined?", "protected_method_defined?",
      "const_source_location", "define_method", "module_eval", "class_eval",
      "constants", "respond_to?", "include?", "prepend", "include_modules", NULL,
    };
    for (int i = 0; refl[i]; i++)
      if (sp_streq(name, refl[i]))
        return "Ruby's class-object reflection has no Crystal equivalent";
    /* A class the program defines shadows the stdlib name, so a call on it is
       the program's own method and not the missing one. */
    for (int i = 0; i < g->c->nclasses; i++)
      if (sp_streq(g->c->classes[i].name, mod)) return NULL;
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
      if (sp_streq(t[i].recv, mod) && sp_streq(t[i].meth, name)) return t[i].why;
    /* Time.at is translated, not refused -- but only for a single integer
       argument, which is the one shape Crystal's Time.unix matches. Any other
       argument has no equivalent, and saying so is better than emitting the
       rewrite and letting it fail as "expected Int, not Float64". */
    /* Time.utc / Time.gm take at most 6 arguments in Crystal; Ruby's 7th is
       microseconds, for which there is no slot. */
    if (sp_streq(mod, "Time") && (sp_streq(name, "utc") || sp_streq(name, "gm"))) {
      int ac = 0; call_args(g->nt, id, &ac);
      if (ac == 7)
        return "Crystal's Time.utc takes at most 6 arguments; Ruby's 7th "
               "(microseconds) has no Crystal slot";
    }
  }
  /* A receiver with an inferred value type. Match on the Crystal type the
     emitter would have written, so the rule is stated in the same terms as the
     output. */
  TyKind rt = (recv >= 0) ? comp_ntype(g->c, recv) : TY_UNKNOWN;
  struct { TyKind type; const char *meth; const char *why; } const v[] = {
    { TY_STRING, "<<",
      "Crystal's String is immutable and has no <<; a Ruby append-in-place needs a mutable buffer" },
    { TY_RANGE,  "lazy",
      "Crystal's Range has no lazy; there is no lazy enumerator to build" },
    /* Ruby's green Thread / Fiber / Time carry methods Crystal's types do not.
       The name allowlist cannot see a receiver-typed method like `t.value`, so
       without these the call emits Crystal that fails to compile ("undefined
       method") instead of a line-anchored refusal. The class-receiver shapes
       (Thread.value, Time.mktime) are handled by the `mod` table above. */
    { TY_THREAD, "value", "Crystal's Thread has no value; join then read a shared slot" },
    { TY_THREAD, "join",  "Crystal's Thread#join takes no timeout/limit argument" },
    { TY_THREAD, "alive?", "Crystal's Thread has no alive?; test the Fiber state" },
    { TY_THREAD, "status", "Crystal's Thread has no status" },
    { TY_THREAD, "raise", "Crystal's Thread cannot be raised into" },
    { TY_TIME, "strftime", "Crystal formats Time with to_s(format), whose directive set differs" },
    { TY_TIME, "asctime", "Crystal's Time has no asctime; format it" },
    { TY_TIME, "ctime",   "Crystal's Time has no ctime; format it" },
    { TY_TIME, "xmlschema", "Crystal's Time has no xmlschema" },
    { TY_TIME, "deconstruct_keys", "Ruby's pattern-matching protocol has no Crystal form" },
    { TY_TIME, "between?", "Crystal's Time has no between?" },
    { TY_TIME, "eql?",     "Crystal compares Time with ==" },
    { TY_TIME, "tv_sec",   "Crystal spells epoch seconds to_unix" },
    { TY_TIME, "localtime", "Ruby's localtime mutates the receiver; Crystal's Time is immutable" },
    { TY_TIME, "gmtime",   "Ruby's gmtime mutates the receiver; Crystal's Time is immutable" },
    { TY_TIME, "getlocal", "Ruby's getlocal(offset) has no Crystal form (to_local takes none)" },
    { TY_FIBER, "transfer", "Crystal's Fiber cannot transfer to another fiber" },
    { TY_FIBER, "[]=",      "Crystal's Fiber has no fiber-local []=" },
    { TY_REGEX, "match?",  "Crystal spells it on the String (str.matches?(re))" },
    { TY_REGEX, "eql?",    "Crystal compares Regex with ==" },
    { TY_REGEX, "names",   "Crystal exposes named captures lazily, not as a name list" },
    { TY_REGEX, "freeze",  "Crystal has no freeze" },
    { TY_IO,     "winsize", "Crystal exposes the terminal size only through io/console's ioctl; there is no IO#winsize" },
    { TY_STRING, "[]=",    "Crystal's String is immutable and has no []=; a Ruby index-assign needs a mutable buffer" },
    { TY_STRING, "sum",    "Crystal's String has no sum (Ruby's byte checksum)" },
    { TY_FLOAT,  "succ",   "Crystal's Float has no succ" },
    { TY_SYMBOL, "size",   "Crystal's Symbol has no size" },
    /* Crystal's Symbols are compile-time only: there is no run-time interning
       (`String#to_sym` does not exist), so a computed Symbol -- which is what
       Ruby's Symbol case mapping answers -- cannot be produced at all. */
    { TY_SYMBOL, "upcase",     "Crystal cannot create a Symbol at run time (symbols are compile-time)" },
    { TY_SYMBOL, "downcase",   "Crystal cannot create a Symbol at run time (symbols are compile-time)" },
    { TY_SYMBOL, "capitalize", "Crystal cannot create a Symbol at run time (symbols are compile-time)" },
    { TY_SYMBOL, "swapcase",   "Crystal cannot create a Symbol at run time (symbols are compile-time)" },
    { TY_TIME,   "min",    "Crystal spells the minute of the hour `minute`" },
    { TY_TIME,   "to_a",   "Crystal's Time has no to_a" },
    { TY_TIME,   "asctime", "Crystal's Time has no asctime; format it" },
    { TY_RANDOM, "bytes",  "Crystal's Random has next_bytes, not Ruby's bytes(n)" },
    { TY_IO,     "stat",   "Crystal's IO/File has no #stat; use File.info" },
    /* Ruby's MatchData surface beyond what Crystal's Regex::MatchData carries.
       `offset`/`byteoffset` have no equivalent (begin/end and byte_begin/
       byte_end do), `values_at` does not exist, and `names` is not exposed (the
       lazy named-capture index is, through named_captures). */
    { TY_MATCHDATA, "offset",     "Crystal's MatchData has no offset; use begin/end" },
    { TY_MATCHDATA, "values_at",  "Crystal's MatchData has no values_at" },
    { TY_MATCHDATA, "byteoffset", "Crystal's MatchData has byte_begin/byte_end, not byteoffset" },
    { TY_MATCHDATA, "bytebegin",  "Crystal's MatchData spells it byte_begin" },
    { TY_MATCHDATA, "byteend",    "Crystal's MatchData spells it byte_end" },
    { TY_DIR, "fileno", "Crystal's Dir has no fileno" },
  };
  for (size_t i = 0; i < sizeof v / sizeof v[0]; i++)
    if (v[i].type == rt && sp_streq(v[i].meth, name)) return v[i].why;
  /* A Range whose begin is a Float cannot be iterated in Crystal at all: its
     each steps with succ, and Float has no succ. Ruby raises from such a range
     too (a Float begin never iterates), but Crystal's failure is a build error,
     so name it. `max`/`min`/`first`/`last` on an inclusive range are answered
     from the endpoint by the emitter before this runs, so they are not listed. */
  if (rt == TY_FLOAT_RANGE) {
    static const char *const iter[] = {
      "to_a", "sum", "each", "map", "select", "reject", "count", "step",
      "reduce", "inject", "sort", "sort_by", "min_by", "max_by", "find",
      "detect", "any?", "all?", "none?", "one?", "group_by", "flat_map",
      "each_with_index", "each_slice", "each_cons", "each_with_object",
      "partition", "tally", "zip", "take", "drop", "take_while", "drop_while",
      "filter_map", "chunk_while", "slice_when", "minmax", "to_set", NULL,
    };
    for (int i = 0; iter[i]; i++)
      if (sp_streq(name, iter[i]))
        return "Crystal cannot iterate a Range whose endpoint is a Float (its "
               "step uses succ); Ruby raises from a Float begin too";
  }
  /* Container methods Crystal lacks (keyed on the container family, so every
     element type is covered without listing each TyKind). */
  if (ty_is_array(rt)) {
    if (sp_streq(name, "append")) return "Crystal spells Array#append `push`";
  }
  /* Ruby's Enumerable#collect IS #map under another name. Crystal spells only
     `map`, but the emitted prelude reopens Array with a `collect` alias, so an
     Array receiver is exact. A Hash receiver is not: Ruby's collect yields
     [key, value] Arrays and answers an Array, and Crystal has no Hash#collect
     at all. A BLOCKLESS collect is an Enumerator whose inspect carries the
     method label ("#<Enumerator: [1, 2]:collect>"), which Crystal's Iterator
     does not reproduce, so it keeps its refusal. */
  if ((sp_streq(name, "collect") || sp_streq(name, "collect!")) &&
      nt_ref(g->nt, id, "block") < 0)
    return "a blockless collect answers a labelled Enumerator, which Crystal "
           "does not model";
  if (sp_streq(name, "collect") && ty_is_hash(rt))
    return "Crystal has no Hash#collect; Ruby's collect answers an Array of "
           "[key, value] Arrays, so collect the pairs and map those";
  if (ty_is_hash(rt)) {
    if (sp_streq(name, "slice"))    return "Crystal's Hash has no slice; Ruby answers a sub-hash of the given keys";
    if (sp_streq(name, "freeze"))   return "Crystal has no freeze; a Hash is not frozen at runtime";
    if (sp_streq(name, "frozen?"))  return "Crystal has no frozen?";
    if (sp_streq(name, "sort"))     return "Hash has no sort; collect the pairs and sort those";
    if (sp_streq(name, "sort_by"))  return "Hash has no sort_by; collect the pairs and sort those";
    if (sp_streq(name, "default=")) return "Crystal's Hash has no default= (use fetch with a block)";
    if (sp_streq(name, "replace"))  return "Crystal's Hash has no replace";
    if (sp_streq(name, "fetch_values")) return "Crystal's Hash has no fetch_values";
    if (sp_streq(name, "flatten"))  return "Crystal's Hash has no flatten";
    if (sp_streq(name, "value?"))   return "Crystal's Hash has no value?";

  }
  if (rt == TY_MUTEX && sp_streq(name, "locked?"))
    return "Crystal's Mutex has no locked?";
  /* Ruby's raw binary IO calls carry an outbuf protocol Crystal's IO does not
     have: sysread(len, outbuf) replaces outbuf and answers it, syswrite answers
     the byte count, sysseek is the raw-offset form. Named rather than emitted. */
  if (rt == TY_IO && (sp_streq(name, "sysread") || sp_streq(name, "syswrite") ||
                      sp_streq(name, "sysseek")))
    return "Ruby's raw binary IO (sysread/syswrite/sysseek and their outbuf "
           "protocol) has no Crystal form";
  /* Methods Crystal's Object simply has not, whatever the receiver. A concrete
     receiver is already refused by the name allowlist, but a poly/untyped one
     (a Time, a Thread, a container element) reaches dynamic dispatch and then
     fails to compile, so catch them by name here too. */
  {
    static const char *const gone[] = {
      "respond_to?",
      "freeze", "frozen?", "send", "public_send", NULL,
    };
    for (int i = 0; gone[i]; i++)
      if (sp_streq(name, gone[i])) return "Crystal's Object has no such method";
  }
  return NULL;
}

/* A Ruby method whose Crystal equivalent is a DIFFERENT call shape, not just a
   different name, so cr_translate_name cannot express it. Returns 1 and writes
   the whole call (receiver, arguments and all) when it applies.

   Only exact-semantics rewrites belong here. `Time.at` and `Time.unix` agree on
   the instant, but Ruby's Time.at is in LOCAL time while Crystal's Time.unix is
   UTC, so the rewrite carries `.to_local`; without it the value's zone would
   silently differ. `Dir.rmdir` and `Dir.delete` are the same operation. */
/* Ruby's `Time.at(1_600_000_000.123456789)` carries the decimal the programmer
   wrote; a Float64 cannot, so the literal's own text is converted to whole
   nanoseconds at emission time. Returns 1 and fills *ns for a plain decimal
   literal (optionally signed, no exponent). */
static int cr_at_ns_literal(const char *txt, long long *ns) {
  if (!txt || !*txt) return 0;
  const char *p = txt;
  int neg = 0;
  if (*p == '-' || *p == '+') { neg = (*p == '-'); p++; }
  long long ip = 0, fp = 0;
  int nd = 0, digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (ip > 9000000000000000LL) return 0;
    ip = ip * 10 + (*p - '0'); p++; digits++;
  }
  if (*p == '.') {
    p++;
    while (*p >= '0' && *p <= '9') {
      if (nd < 9) { fp = fp * 10 + (*p - '0'); nd++; }
      p++; digits++;
    }
  }
  if (!digits || *p) return 0;                 /* exponent / junk: not claimed */
  while (nd < 9) { fp *= 10; nd++; }
  long long v = ip * 1000000000LL + fp;
  *ns = neg ? -v : v;
  return 1;
}

static int cr_call_remap(CrGen *g, int id, int recv, const char *name, Buf *b) {
  if (!name || recv < 0) return 0;
  if (nt_kind(g->nt, recv) != NK_ConstantReadNode) return 0;
  const char *mod = nt_str(g->nt, recv, "name");
  if (!mod) return 0;
  for (int i = 0; i < g->c->nclasses; i++)
    if (sp_streq(g->c->classes[i].name, mod)) return 0;  /* a user class wins */
  int argc = 0; const int *argv = call_args(g->nt, id, &argc);
  if (sp_streq(mod, "Time") && sp_streq(name, "at")) {
    /* Ruby's Time.at is LOCAL time; Crystal's Time.unix/unix_ns are UTC, so the
       rewrite carries `.to_local`. Crystal's Time.unix takes only an Int, but
       Time.unix_ns covers the sub-second forms:
         - one Integer            -> Time.unix(s)
         - one Float LITERAL      -> exact nanoseconds from the written decimal
         - one Float expression   -> (f * 1e9) nanoseconds
         - (Integer, Integer)     -> seconds + microseconds
       Anything else (a keyword offset, a Rational, a fractional second argument)
       is refused by name. */
    if (argc == 1 && comp_ntype(g->c, argv[0]) == TY_INT) {
      buf_puts(b, "Time.unix(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").to_local");
      return 1;
    }
    if (argc == 1 && nt_kind(g->nt, argv[0]) == NK_FloatNode) {
      long long ns = 0;
      if (cr_at_ns_literal(nt_content(g->nt, argv[0]), &ns)) {
        g->uses_time_at = 1;
        buf_printf(b, "Time.unix_ns(%lld_i64).to_local", ns);
        return 1;
      }
      return 0;
    }
    if (argc == 1 && comp_ntype(g->c, argv[0]) == TY_FLOAT) {
      g->uses_time_at = 1;
      buf_puts(b, "Time.unix_ns((");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, " * 1000000000.0).to_i64).to_local");
      return 1;
    }
    /* Time.at(sec, num, :unit): the third argument scales the second. Only a
       literal unit is taken (a variable Symbol would need a run-time table). */
    if (argc == 3 && nt_kind(g->nt, argv[2]) == NK_SymbolNode) {
      const char *u = nt_str(g->nt, argv[2], "value");
      long long mult = 0;
      if (u) {
        if (sp_streq(u, "millisecond") || sp_streq(u, "msec")) mult = 1000000LL;
        else if (sp_streq(u, "microsecond") || sp_streq(u, "usec")) mult = 1000LL;
        else if (sp_streq(u, "nanosecond") || sp_streq(u, "nsec")) mult = 1LL;
        else if (sp_streq(u, "second") || sp_streq(u, "sec")) mult = 1000000000LL;
      }
      if (mult) {
        g->uses_time_at = 1;
        buf_puts(b, "Time.unix_ns((");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ").to_i64 * 1000000000_i64 + (");
        cr_emit_expr(g, argv[1], b);
        buf_printf(b, ").to_i64 * %lld_i64).to_local", mult);
        return 1;
      }

    }
    if (argc == 2 && comp_ntype(g->c, argv[0]) == TY_INT &&
        comp_ntype(g->c, argv[1]) == TY_INT) {
      g->uses_time_at = 1;
      /* The .to_i64 is required: an Int32 operand times an Int64 literal stays
         Int32 in Crystal and overflows (Time.at(s.size, 5) did). */
      buf_puts(b, "Time.unix_ns((");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").to_i64 * 1000000000_i64 + (");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ").to_i64 * 1000_i64).to_local");
      return 1;
    }
    cr_mark_unsupported(g, id,
      "Time.at in a form this backend does not model (a keyword/in: offset, a "
      "Rational, or a non-literal unit)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Time.now is "the current time in local zone", which is Crystal's
     Time.local with no arguments. Crystal has no Time.now. */
  if (sp_streq(mod, "Time") && sp_streq(name, "now") && argc == 0) {
    buf_puts(b, "Time.local");
    return 1;
  }
  if (sp_streq(mod, "Dir") && sp_streq(name, "rmdir")) {
    buf_printf(b, "Dir.delete(");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's File.unlink is File.delete (the no-path form already answered 0 in
     cr_emit_call_special, so this is the argc >= 1 case). */
  if (sp_streq(mod, "File") && sp_streq(name, "unlink") && argc >= 1) {
    buf_puts(b, "File.delete(");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's File.readlines keeps the line terminators that split('\n') drops;
     Crystal's read_lines strips them, so read the bytes and split with the
     terminators kept -- byte-identical to Ruby, including the empty file ([]). */
  if (sp_streq(mod, "File") && sp_streq(name, "readlines") && argc == 1) {
    buf_puts(b, "File.read(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").lines(chomp: false)");
    return 1;
  }
  /* Ruby's File.binread reads the raw bytes; Crystal's File.read is byte-safe
     (its String carries a byte count), so it is the exact equivalent. */
  if (sp_streq(mod, "File") && sp_streq(name, "binread") && argc == 1) {
    buf_puts(b, "File.read(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's File.absolute_path? is Crystal's Path#absolute? on the same name. */
  if (sp_streq(mod, "File") && sp_streq(name, "absolute_path?") && argc == 1) {
    buf_puts(b, "Path.new(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").absolute?");
    return 1;
  }
  /* Ruby's Dir.pwd is Crystal's Dir.current (both answer the cwd as a String). */
  if (sp_streq(mod, "Dir") && sp_streq(name, "pwd") && argc == 0) {
    buf_puts(b, "Dir.current");
    return 1;
  }
  /* Ruby's Dir.home answers the home directory as a String; Crystal spells it
     Path.home, which is a Path, so `.to_s` restores the String. */
  if (sp_streq(mod, "Dir") && sp_streq(name, "home") && argc == 0) {
    buf_puts(b, "Path.home.to_s");
    return 1;
  }
  /* Ruby's Dir.glob sorts its matches (since 3.0); Crystal's keeps the readdir
     order. Only the bare single-pattern form maps -- Ruby's flag arguments
     (File::FNM_* and base:) have no Crystal shape, so those fall through. */
  /* Ruby's `[!...]` character class is a NEGATION (as is `[^...]`), while
     Crystal's Dir.glob reads `!` as a literal member of the set: `a/[!x]/mid.rs`
     answered the x directory. The helper rewrites a class-opening `[!` to `[^`
     (skipping escaped characters) before delegating, so both languages agree. */
  if (sp_streq(mod, "Dir") && sp_streq(name, "glob") && argc == 1) {
    g->uses_glob = 1;
    buf_puts(b, "sp_glob(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* A method name is emittable only if it is a Crystal stdlib method whose
   semantics match Ruby's on the supported types. This is the honesty gate: an
   unknown name used to pass through verbatim and surface later as a silent
   `undefined method` build error (or, worse, a method that exists in Crystal
   but means something different). Refusing it here names the gap at the Ruby
   line instead. Deliberately conservative -- Phase 2 grows this into a full
   receiver-type-aware table; for now anything not listed is refused. */
static int cr_builtin_ok(const char *n) {
  static const char *const ok[] = {
    /* Kernel / top-level (receiverless) */
    "puts", "print", "p", "warn", "raise", "gets", "exit", "abort", "sleep",
    "loop", "tap",
    /* Array / Enumerable / Range -- each verified present in Crystal 1.21 with
       matching semantics on the supported types (inject/lazy/slice/frozen?/
       equal?/freeze/then/respond_to? are NOT in Crystal and stay refused). */
    "size", "length", "empty?", "first", "last", "each", "map", "select",
    "reject", "sum", "times", "join", "push", "<<", "pop", "shift", "unshift",
    "concat", "reverse", "sort", "sort_by", "flat_map", "reduce", "count",
    "fetch", "each_with_index", "any?", "all?", "include?", "includes?",
    "index", "rindex", "to_a", "uniq", "zip", "values_at", "each_cons",
    "each_slice", "step",
    /* Verified by build-and-run against Ruby, not just by compiling -- each was
       exercised on a realistic receiver and its output diffed byte-for-byte:
          Array/Enumerable: fill, each_index, max, min, map!, slice_when,
                            compact, flatten, chunk_while
          Integer#upto, Object#itself, Hash#dig, String#tr
        (Enumerable-with-block methods the analyzer desugars into a helper --
         take_while, find, each_with_index, ... -- are refused at that helper and
         never reach this table, so they are not listed here.)
        Deliberately NOT added from the same sweep, because Crystal's version is
       not Ruby's: union/divmod/rpartition/partition/minmax return a
       Tuple where Ruby returns an Array (so `p` and `.class` differ; product
       is handled by a cartesian_product rewrite in rung #2), bsearch
       disagrees on a no-match, and union/difference/take/except/default/
       delete_if/pow/ord/casecmp/swapcase/chop/to_sym/intern/delete_suffix/
       ljust/center/then/yield_self do not exist in Crystal at all
       (reverse_each does exist on Array and is gated in rung #2). */
    "fill", "each_index", "max", "min", "map!", "slice_when", "upto",
    "itself", "dig", "tr",
    "compact", "flatten", "chunk_while",
    "slice_before", "slice_after", "each_entry", "repeated_permutation",
    /* Hash -- verified byte-identical: each_key, each_value, transform_values,
       transform_keys, invert, clear (also on Array). to_h was verified on an
       Array of pairs but is NOT listed: it is net-negative in the corpus because
       a name-based allowlist lets it through on a Struct receiver, where Crystal
       fails -- a clear refusal is better than that build error. */
    "keys", "values", "has_key?", "key?", "each_pair", "merge", "delete",
    "each_key", "each_value", "transform_values", "transform_keys", "invert",
    "clear",
    /* String -- verified byte-identical: squeeze. chomp is NOT listed for the
       same reason as to_h: it is correct on a plain String but net-negative once
       allowed on a nilable receiver (`gets.chomp`), where Crystal fails. */
    "upcase", "downcase", "capitalize", "strip", "lstrip", "rstrip", "gsub",
    "sub", "split", "chars", "to_s", "to_i", "to_f", "start_with?", "end_with?",
    "bytes", "bytesize", "squeeze", "scrub",
    /* Each verified present in Crystal 1.21 AND verified to produce the same
       output as Ruby on a build-and-run comparison, not just to compile:
         String#match      -> Regex::MatchData, same indexing and pre_match
         String#=~         -> same integer offset
         Exception#message -> same string
         Class#name        -> same module/class name string
         Kernel#at_exit    -> runs at exit, in order
       Deliberately NOT added, because Crystal's version is not Ruby's:
         Object#class  -> Ruby's `5.class` is Integer, Crystal's is Int32
         String#scan   -> Ruby's yields Strings, Crystal's yields MatchData
         match?/freeze/frozen?/inject/slice/slice!/lazy/send/equal? do not
         exist in Crystal at all. Refusing those is the honest answer; adding
         one would trade a named refusal for a silently wrong value. */
    "match", "=~", "message", "name", "at_exit",
    /* Numeric -- succ verified byte-identical (on Int and String). modulo is NOT
       listed: it is correct for same-type operands but net-negative once allowed
       on mixed Int/Float operands, where Crystal's `%` requires matching types. */
    "abs", "ceil", "floor", "round", "truncate", "div", "gcd", "lcm", "clamp",
    "odd?", "even?", "succ",
    /* Ruby's Kernel#rand exists in Crystal with the same shapes (bare, Int,
       Range) and the same exclusive upper bound; a Float argument is remapped
       (see cr_emit_call_special) because Ruby's rand(3.5) answers an Integer
       while Crystal's answers a Float. downto is Crystal-identical except
       that the block form answers nil where Ruby answers the receiver
       (cr_iter_returns_self's tape restores that). inject translates to
       reduce (cr_translate_name, allowing the block and seed forms); its
       operator-symbol fold is rewritten at cr_emit_call_special, which also
       refuses the Hash-receiver shape whose pair shape differs. */
    "rand", "downto", "inject",
    /* Ruby's Kernel#rand exists in Crystal with the same shapes (bare, Int,
       Range) and the same exclusive upper bound; a Float argument is remapped
       (see cr_emit_call_special) because Ruby's rand(3.5) answes an Integer
       while Crystal's answers a Float. Random#rand and Range#rand are Ruby
       spellings Crystal carries plainly. downto is Crystal-identical except
       that the block form answers nil where Ruby answers the receiver
       (cr_iter_returns_self's tape restores that). */
    "rand", "downto",
    /* Math (called as Math.x) */
    "sqrt", "sin", "cos", "tan", "log", "exp",
    /* Object / constructors */
    "new", "nil?", "inspect", "dup",
    /* E10 ladder rung #2 (2026-10-18). Each of these is receiver-GATED at
       cr_emit_call_special, which lets through only the shapes probed
       byte-identical by a Crystal build-and-run against CRuby and names the
       refusal for every other shape, so the allowlist entry alone never
       decides a call:
         Array   -> sort!, sort_by!, replace, product (rewritten to
                    cartesian_product, whose Tuple answer the rewrite maps
                    back to Ruby's Arrays); uniq! passes only at statement
                    position (Ruby answers nil when nothing was removed)
         String  -> lines (chomp: false rewrite) and each_char (blockless
                    form maps Chars back to one-character Strings, the same
                    spelling as chars above)
         numeric -> zero?
         Array   -> reverse_each, block form or not (the blockless form
                    answers an Enumerator in both languages; refused are the
                    shapes Crystal cannot compile -- beginless, Float- or
                    String-bounded, or a Range held in a value -- and the
                    blockless each_with_index/each_pair chains, whose
                    Enumerator elements are Tuples there, not Arrays)
         any     -> === (Crystal's Object#=== is ==, like Ruby's; class
                    objects ride the constant remap, so `Integer === 5`
                    arrives as `Int64 === 5` -- Ruby's instance test in
                    both; only foreign operands against a Range or Regexp
                    are refused, as compile errors there)
       Deliberately NOT added from the same survey, each verified against
       Crystal 1.21: to_sym, between?, oct, ord, printf
       (%b formats a Bool there), pp, same_object? -- absent or wrong -- and
       to_h/chomp, kept out for the net-negative reasons above. `collect` is
       present because the emitted prelude reopens Array with a `collect` alias
       for exactly this (Ruby's Enumerable#collect IS #map), and `collect!` is
       translated to `map!`. */
    "sort!", "uniq!", "sort_by!", "replace", "product", "reverse_each",
    "lines", "each_char", "zero?", "===", "collect", "collect!", "!~", "one?",
  };
  for (size_t i = 0; i < sizeof ok / sizeof ok[0]; i++)
    if (sp_streq(n, ok[i])) return 1;
  return 0;
}

/* The superclass index that cr_emit_class actually carries into the emitted
   header, or -1 when the parent is not an emitted user class. Every
   inheritance-aware lookup must use this SAME relation: the emitted Crystal
   class only inherits from a parent it can name, so a method, reader or ivar
   further up a chain that was never carried is not reachable in the emitted
   program either. */
static int cr_name_reopened(CrGen *g, const char *name);  /* defined below */
static int cr_emitted_parent(CrGen *g, ClassInfo *ci) {
  if (!ci || ci->parent < 0 || ci->parent >= g->c->nclasses) return -1;
  ClassInfo *p = &g->c->classes[ci->parent];
  if (p->is_native_class || !p->name || p->def_node < 0) return -1;
  /* The header spells the parent by its bare name, which only resolves where
     the child is emitted when the parent sits in the same nesting or at the
     top level. A parent nested in a module cannot be named from a top-level
     child: `class Child < M::Sub` would emit `class Child < Sub` and Crystal
     fails with "undefined constant Sub". Decline the carry there -- the chain
     lookups must decline with it, or they accept calls the emitted program
     cannot resolve. */
  if (p->enclosing_class != -1 && p->enclosing_class != ci->enclosing_class)
    return -1;
  /* A class written at more than one site is emitted from ONE body: the other
     site's defs and nested classes are dropped, so a child that inherited from
     it could call methods that were never emitted. Decline the carry. */
  if (cr_name_reopened(g, p->name)) return -1;
  return ci->parent;
}

/* True when `cls` is `target` or an ancestor of it through emitted superclasses
   -- exactly the classes whose defs the emitted `target` inherits. P22n made
   the relation real in the class header; the call path must consult it too, or
   a method defined only on the superclass is refused as "not in the Crystal
   subset" even though Crystal resolves it fine (P22o). */
static int cr_class_in_chain(CrGen *g, int cls, int target) {
  if (cls < 0 || target < 0) return 0;
  for (int c = target; c >= 0 && c < g->c->nclasses;
       c = cr_emitted_parent(g, &g->c->classes[c]))
    if (c == cls) return 1;
  return 0;
}

/* True when an emitted ancestor of `ci` already answers `name` as an attr
   reader. The analyzer records the inherited reader on every subclass, but
   re-emitting it SHADOWS a module the subclass includes: `class E < A; include
   Tweak; end` with `Tweak#start` and A's `attr_reader :start` must answer
   Tweak's (Ruby inserts the module between the class and its superclass), while
   a copied `def start; @start; end` in E wins over the module. The parent's
   reader reads the same ivar, so inheriting it is exact. */
static int cr_ancestor_has_reader(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name) return 0;
  for (int anc = cr_emitted_parent(g, ci); anc >= 0 && anc < g->c->nclasses;
       anc = cr_emitted_parent(g, &g->c->classes[anc])) {
    ClassInfo *ac = &g->c->classes[anc];
    for (int i = 0; i < ac->nreaders; i++)
      if (ac->readers[i] && sp_streq(ac->readers[i], name)) return 1;
  }
  return 0;
}

/* True when `name` is a method the program itself defines and the call can reach:
   either a top-level def, a def on the receiver's user class or one of its
   emitted ancestors, or (for a receiverless call) a def on the enclosing class
   or its ancestors -- Ruby's implicit self. */
static int cr_user_method_ok(CrGen *g, const char *name, TyKind rt, int bare) {
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, name)) continue;
    if (bare && (sc->class_id == -1 || cr_class_in_chain(g, sc->class_id, g->cur_class))) return 1;
    if (!bare && ty_is_object(rt) && cr_class_in_chain(g, sc->class_id, ty_object_class(rt))) return 1;
  }
  /* attr_accessor/reader/writer and the synthesized Struct methods are recorded in
     the class's readers[]/writers[] (not def scopes), so a call to them must be
     accepted here or it is refused as "not in subset". The target class is the
     receiver's class for a qualified call, or the enclosing class (implicit self)
     for a bare call inside a method body -- Crystal resolves a bare `x` with no
     local of that name to self.x, matching Ruby. */
  int tci = -1;
  if (!bare && ty_is_object(rt)) tci = ty_object_class(rt);
  else if (bare && g->cur_class >= 0) tci = g->cur_class;
  if (tci >= 0 && tci < g->c->nclasses)
    for (int c = tci; c >= 0 && c < g->c->nclasses;
         c = cr_emitted_parent(g, &g->c->classes[c])) {   /* the chain Crystal inherits (P22o) */
      ClassInfo *cl = &g->c->classes[c];
      for (int i = 0; i < cl->nreaders; i++)
        if (sp_streq(cl->readers[i], name)) return 1;
      size_t nl = strlen(name);
      if (nl >= 2 && name[nl - 1] == '=') {   /* setter: "x=" -> base "x" */
        for (int i = 0; i < cl->nwriters; i++) {
          const char *w = cl->writers[i];
          if (strlen(w) == nl - 1 && strncmp(w, name, nl - 1) == 0) return 1;
        }
      }
      /* to_h is a synthesized Struct method not in the name allowlist (which would
         wrongly let it through on non-struct receivers). Accept it only on a struct
         instance so the call reaches the generated method. (to_a/values are already
         allowed; ==/[]/[]= bypass as operators.) */
      if (cl->is_struct && !cl->is_data && sp_streq(name, "to_h")) return 1;
    }
  return 0;
}

/* Emit a constant path (C::CONST, A::B::C) by walking the parent chain. */
/* A Crystal constant must start with an uppercase letter. The analyzer's
   qualified name for a class that shares its Ruby name with another one is a run
   of salt underscores, then each Ruby path segment followed by `__`, then the
   class's own name: `_Foo__Mutex` is `Foo::Mutex` beside a top-level
   `Foo__Mutex`. Such a name is emitted as `Sp<name>`; when the class is written
   at the TOP level but its Ruby name was a path (the source said
   `class Foo::Mutex`), the path is spelled back as a prefix, so the declaration
   (`class Foo::Sp_Foo__Mutex`) and the `Foo::Sp_Foo__Mutex` reads agree. A
   nested class is already inside its namespace and gets the bare mapped name. */
static void cr_class_type_name(const char *qname, int nested, char *out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = 0;
  if (!qname) return;
  /* A user class named exactly like a Crystal stdlib struct (`Value`) has no
     Crystal class to open: `class Value` is "Value is not a class, it's a
     struct". Emit it under the underscore-prefixed spelling instead, with the
     same prefix the `_`-named classes already get. */
  /* A user class named exactly like a Crystal stdlib STRUCT/generic (`Value`,
     `Box`) has no Crystal class to open: `class Box` collides with the stdlib
     `Box(T)` and Crystal rejects it. Emit it under an underscore spelling. */
  if (sp_streq(qname, "Value") || sp_streq(qname, "Box")) {
    snprintf(out, cap, "Sp_%s", qname);
    return;
  }
  if (qname[0] != '_') { snprintf(out, cap, "%s", qname); return; }
  const char *base = qname;
  while (*base == '_') base++;
  const char *last = NULL;
  for (const char *q = base; (q = strstr(q, "__")) != NULL; q += 2) last = q;
  if (last && !nested) {
    for (const char *q = base; q < last; q++) {
      size_t l = strlen(out);
      if (*q == '_' && q + 1 < last && q[1] == '_') {
        if (l + 2 < cap) { out[l] = ':'; out[l + 1] = ':'; out[l + 2] = 0; }
        q++;
      } else if (l + 1 < cap) { out[l] = *q; out[l + 1] = 0; }
    }
    size_t l = strlen(out);
    if (l + 2 < cap) { out[l] = ':'; out[l + 1] = ':'; out[l + 2] = 0; }
  }
  size_t l = strlen(out);
  snprintf(out + l, cap - l, "Sp%s", qname);
}

static void cr_emit_const_path(CrGen *g, int id, Buf *b) {
  int parent = nt_ref(g->nt, id, "parent");
  /* Crystal resolves `::` only when the receiver is itself a constant path; a
     runtime value (`k::CODE` where k is a local, an ivar or a call) has no
     Crystal form -- `k::CODE` is a parse error, not a lookup. Refuse it by name
     rather than ship the unparseable read. */
  if (parent >= 0) {
    NodeKind pk = nt_kind(g->nt, parent);
    if (pk != NK_ConstantReadNode && pk != NK_ConstantPathNode &&
        pk != NK_SelfNode) {
      cr_mark_unsupported(g, id,
          "a `::` constant read on a runtime value (Crystal resolves `::` only "
          "on a constant path, not on a local, ivar or expression)");
      buf_puts(b, "nil");
      return;
    }
  }
  /* `Float::INFINITY` is a constant PATH whose leaf has no Crystal member, so
     the whole path is what decides: remap when the path has an exact Crystal
     spelling, refuse when it names something Crystal does not define. A nested
     path (`A::B::C`) is left to the recursive walk below, since these tables
     only know single-level names. */
  if (parent >= 0 && nt_kind(g->nt, parent) == NK_ConstantReadNode) {
    const char *owner = nt_str(g->nt, parent, "name");
    const char *leaf  = nt_str(g->nt, id, "name");
    if (owner && leaf) {
      int user_class = 0;
      for (int ci = 0; ci < g->c->nclasses; ci++)
        if (sp_streq(g->c->classes[ci].name, owner)) { user_class = 1; break; }
      if (cr_const_remap(owner, leaf, b)) return;
      const char *why = user_class ? NULL : cr_missing_const(owner, leaf);
      if (why) {
        cr_mark_unsupportedf(g, id, "the constant '%s::%s' (%s)", owner, leaf, why);
        buf_puts(b, "nil");
        return;
      }
    }
  }
  if (parent >= 0) {
    if (nt_kind(g->nt, parent) == NK_ConstantPathNode) cr_emit_const_path(g, parent, b);
    else {
      const char *n = nt_str(g->nt, parent, "name");
      if (n && (sp_streq(n, "Value") || sp_streq(n, "Box"))) {
        char cbuf[512];
        cr_class_type_name(n, 1, cbuf, sizeof cbuf);
        buf_puts(b, cbuf);
      } else buf_puts(b, n ? n : "");
    }
  }
  buf_puts(b, "::");
  const char *nm = nt_str(g->nt, id, "name");
  if (nm && nm[0] == '_') {
    char cbuf[512];
    cr_class_type_name(nm, 1, cbuf, sizeof cbuf);
    buf_puts(b, cbuf);
  } else buf_puts(b, nm ? nm : "");
}

/* Parameter shape of a def as cr_emit_method would write it: requireds,
   optionals, and `odd` when the shape is outside the emitted subset (rest,
   keyword, posts). A method that reached emission has !odd; the check matters
   for the SUPERCLASS side of a `super`, whose def may carry a shape the
   subclass call cannot answer positionally. */
static void cr_def_shape(CrGen *g, Scope *s, int *reqn, int *opn, int *odd) {
  *reqn = *opn = 0; *odd = 0;
  if (!s || s->def_node < 0) { *odd = 1; return; }
  int params = nt_ref(g->nt, s->def_node, "parameters");
  if (params < 0) return;
  if (!sp_streq(nt_type(g->nt, params), "ParametersNode")) { *odd = 1; return; }
  nt_arr(g->nt, params, "requireds", reqn);
  nt_arr(g->nt, params, "optionals", opn);
  int kn = 0, pn2 = 0;
  nt_arr(g->nt, params, "keywords", &kn);
  nt_arr(g->nt, params, "posts", &pn2);
  if (kn || pn2 || nt_ref(g->nt, params, "rest") >= 0 ||
      nt_ref(g->nt, params, "keyword_rest") >= 0)
    *odd = 1;
}

/* Does Crystal's *implicit* parent (Reference) define `name` with this arity, so
   that a `super` in a class with no explicit superclass resolves? Probed against
   Crystal 1.21: `initialize`/`to_s`/`inspect`/`hash` take no argument, `==`/`!=`/
   `===` take one. Ruby's Object defines the same names, so the call means the
   same thing in both languages. A name outside this set (`def hi; super; end`)
   is a Ruby NoMethodError and a Crystal compile error -- refused. */
static int cr_super_builtin_parent(const char *name, int fwd) {
  if (!name) return 0;
  if (sp_streq(name, "initialize") || sp_streq(name, "to_s") ||
      sp_streq(name, "inspect") || sp_streq(name, "hash")) return fwd == 0;
  if (sp_streq(name, "==") || sp_streq(name, "!=") ||
      sp_streq(name, "===")) return fwd == 1;
  return 0;
}

/* Check that a `super` in the method being emitted has a Crystal equivalent.
   P22n made the superclass real in the emitted header, so Crystal's own
   `super` resolves the call and the translation is verbatim -- but only under
   these guards, each of which is a case where Ruby raises at RUN time and
   Crystal fails to COMPILE (the honesty discipline: name it, do not trade a
   refusal for a build error):
   - the enclosing method belongs to a class with an emitted superclass;
   - the superclass chain defines the SAME name (Ruby: NoMethodError; probe:
     "undefined method 'm' for Object");
   - the arity lines up (Ruby: ArgumentError; Crystal: compile error);
   - the block lines up: a bare `super` forwards the call's block, so a
     yielding superclass method reached from a non-yielding method has no
     block to forward (probe: "B#m is not expected to be invoked with a
     block" / "expects a block").
   `argc` is the explicit argument count, or -1 for the bare forwarding form,
   which sends the enclosing method's own params. */
static int cr_super_ok(CrGen *g, int id, int argc) {
  if (!g->cur_meth || g->cur_class < 0 || g->cur_class >= g->c->nclasses) {
    cr_mark_unsupported(g, id, "a `super` outside a class method body");
    return 0;
  }
  Scope *me = g->cur_meth;
  ClassInfo *self = &g->c->classes[g->cur_class];
  if (nt_ref(g->nt, id, "block") >= 0) {
    cr_mark_unsupported(g, id, "a `super` with a block argument");
    return 0;
  }
  int my_req = 0, my_opn = 0, my_odd = 0;
  cr_def_shape(g, me, &my_req, &my_opn, &my_odd);   /* emitted, so !my_odd */
  int fwd = argc < 0 ? my_req + my_opn : argc;
  int par = cr_emitted_parent(g, self);
  if (par < 0) {
    /* A class with no explicit superclass still inherits Reference's builtins,
       so a `super` to one of them resolves in Crystal. Probed: `def to_s;
       super; end` and `def ==(o); super; end` build and match Ruby, while
       `def initialize(x); super; end` is "wrong number of arguments for
       Reference#initialize (given 1, expected 0)" -- so the arity must line up
       with Reference's, not the subclass's. */
    if (cr_super_builtin_parent(me->name, fwd)) return 1;
    /* Name WHY the parent is not carried, so the refusal says what to fix. */
    ClassInfo *p = (self->parent >= 0 && self->parent < g->c->nclasses)
                     ? &g->c->classes[self->parent] : NULL;
    const char *why = !p ? "has no superclass"
                  : p->is_native_class ? "is a builtin class"
                  : !p->name || p->def_node < 0 ? "is not an emitted class"
                  : (p->enclosing_class != -1 &&
                     p->enclosing_class != self->enclosing_class)
                    ? "is nested where the header cannot name it"
                    : "is reopened at more than one site";
    cr_mark_unsupportedf(g, id,
        "a `super` in a class whose superclass %s%s%s",
        p && p->name ? "`" : "", p && p->name ? p->name : why,
        p && p->name ? "`" : "");
    return 0;
  }
  for (int c = par; c >= 0; c = cr_emitted_parent(g, &g->c->classes[c])) {
    ClassInfo *pc = &g->c->classes[c];
    Scope *ps = NULL;
    for (int s = 1; s < g->c->nscopes; s++) {
      Scope *sc = &g->c->scopes[s];
      if (!sc->name || !sp_streq(sc->name, me->name)) continue;
      if (sc->class_id != c || sc->is_cmethod != me->is_cmethod) continue;
      if (sc->cs_synth) continue;   /* compiler-synthesized: no emitted Crystal def */
      ps = sc; break;
    }
    if (!ps) {
      /* attr reader/writer on the ancestor is emitted as a real def too:
         a 0-arg getter / 1-arg setter for the arity check. */
      int is_get = 0, is_set = 0;
      for (int i = 0; i < pc->nreaders; i++)
        if (sp_streq(pc->readers[i], me->name)) is_get = 1;
      size_t nl = strlen(me->name);
      if (nl >= 2 && me->name[nl - 1] == '=') {
        for (int i = 0; i < pc->nwriters; i++) {
          const char *w = pc->writers[i];
          if (strlen(w) == nl - 1 && strncmp(w, me->name, nl - 1) == 0) is_set = 1;
        }
      }
      if (is_get && fwd == 0) return 1;
      if (is_set && fwd == 1) return 1;
      continue;   /* this ancestor does not define it; Ruby keeps walking up */
    }
    int pr = 0, po = 0, odd = 0;
    cr_def_shape(g, ps, &pr, &po, &odd);
    if (odd) {
      cr_mark_unsupported(g, id, "a `super` to a method with rest/keyword parameters");
      return 0;
    }
    if (fwd < pr || fwd > pr + po) {
      cr_mark_unsupported(g, id, "a `super` whose argument count does not match the superclass method");
      return 0;
    }
    if (argc >= 0 && ps->yields) {
      /* `super(args)` does NOT forward the block in Ruby either -- the parent's
         yield would LocalJumpError -- and Crystal rejects the blockless call at
         compile time. Refuse rather than emit either failure. */
      cr_mark_unsupported(g, id, "a `super` with explicit arguments to a yielding superclass method");
      return 0;
    }
    if (ps->yields && !me->yields) {
      /* bare super forwards the CALL's block, but the emitter only gives this
         method a block signature when its own body yields; a non-yielding
         method has no guaranteed block to forward. */
      cr_mark_unsupported(g, id, "a `super` to a yielding method from a method that takes no block");
      return 0;
    }
    if (argc < 0 && me->yields && !ps->yields) {
      cr_mark_unsupported(g, id, "a bare `super` forwarding a block to a method that takes none");
      return 0;
    }
    return 1;
  }
  cr_mark_unsupportedf(g, id, "a `super` call: no superclass of '%s' defines '%s'",
                       g->c->classes[g->cur_class].name ? g->c->classes[g->cur_class].name : "?",
                       me->name ? me->name : "?");
  return 0;
}

/* True when `s` (a Ruby symbol's text, no leading colon) can be written as a
   bare Crystal symbol `:name`. Crystal allows a bare symbol only when it is an
   identifier -- an optional trailing `?`/`!`/`=` over letters, digits and `_`,
   not starting with a digit -- plus the operator forms (`:+`, `:[]`, `:<=>`).
   Anything else (a space, a leading digit, most punctuation) has to be quoted:
   `:"a b"`, `:"1a"`. Emitting one unquoted is a parse error, not a refusal. */
static int cr_sym_is_bare(const char *s) {
  if (!s || !s[0]) return 0;
  size_t n = strlen(s);
  /* An operator symbol is always bare in Crystal. */
  /* `+@`/`-@` are Ruby's unary operator symbols, but Crystal has no bare
     symbol spelling for them (`:+@` and `:-@` are lexer errors), so they are
     deliberately NOT in this list -- they fall through to the quoted form
     `:"+@"` / `:"-@"`, which is what makes the symbol literal parse. */
  static const char *ops[] = { "+", "-", "*", "/", "%", "**", "==", "===", "!=",
    "<", ">", "<=", ">=", "<=>", "<<", ">>", "&", "|", "^", "~", "!", "=~",
    "!~", "[]", "[]=" };
  for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
    if (sp_streq(s, ops[i])) return 1;
  size_t end = n;
  if (s[n - 1] == '?' || s[n - 1] == '!' || s[n - 1] == '=') end = n - 1;
  if (end == 0) return 0;
  for (size_t i = 0; i < end; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c >= 0x80) continue;              /* a UTF-8 continuation/lead byte: a letter */
    if (c == '_') continue;
    if (i == 0) { if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return 0; }
    else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9'))) return 0;
  }
  return 1;
}

/* The Crystal spelling of a Ruby method name at a DEF site. Ruby's unary
   operators are `-@` / `+@`; Crystal spells unary minus `-` and defines no
   unary plus at all, so a program-defined `+@` is renamed to a distinct
   identifier (`sp_pos`) that the call sites route to explicitly. Every other
   name passes through unchanged. */
static const char *cr_def_name(const char *name) {
  if (!name) return name;
  if (sp_streq(name, "-@")) return "-";
  if (sp_streq(name, "+@")) return "sp_pos";
  /* `nil?` is a Crystal PSEUDO-method: `def nil?` is a hard build error
     ("'nil?' is a pseudo-method and can't be redefined"). Ruby lets a class own
     the name, so the definition is emitted under a private spelling and every
     `.nil?` in such a program dispatches through sp_nil_pred (see
     cr_emit_call), which answers the user method for its own class, true for
     nil and false for everything else -- exactly Ruby's Object#nil? split. */
  if (sp_streq(name, "nil?")) return "sp_nil_pred_user";
  return name;
}

/* True when the program defines an instance method named `name` anywhere.
   The PoC's name resolution is program-flat, so this is what a call on a
   receiver whose class the analyzer could not pin (the unary `+@` operand,
   mostly a widened value) uses to decide whether the program's own `+@`
   exists and the call must route to `sp_pos`. */
static int cr_program_defines_method(CrGen *g, const char *name) {
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (sc->name && sp_streq(sc->name, name) && !sc->is_cmethod) return 1;
  }
  return 0;
}

/* The classes that define their OWN `nil?`. Ruby lets any object answer the
   predicate, but Crystal's `nil?` is a pseudo-method that cannot be redefined,
   so those definitions are emitted as `sp_nil_pred_user` and the call sites
   dispatch through `sp_nil_pred` (see cr_emit_call). Fills `out` with class
   ids and answers the count (capped at `cap`). */
static int cr_nil_pred_classes(CrGen *g, int *out, int cap) {
  int n = 0;
  for (int i = 0; i < g->c->nclasses; i++) {
    for (int s = 1; s < g->c->nscopes; s++) {
      Scope *sc = &g->c->scopes[s];
      if (sc->class_id != i || sc->is_cmethod || !sc->name) continue;
      if (!sp_streq(sc->name, "nil?")) continue;
      if (n < cap) out[n++] = i;
      break;
    }
  }
  return n;
}

/* ---- expressions ---- */
/* Emit the parts of an InterpolatedStringNode, WITHOUT the surrounding quotes.
   A part may itself be an InterpolatedStringNode: adjacent literal
   concatenation (`"a#{x}" "b#{y}"`) nests them, and Ruby joins all the
   fragments into one string, so a nested part is flattened rather than dropped
   (an unhandled part kind used to emit an empty string for the whole node). */
static void cr_emit_interp_parts(CrGen *g, int id, Buf *b) {
  int n = 0; const int *parts = nt_arr(g->nt, id, "parts", &n);
  for (int i = 0; i < n; i++) {
    NodeKind pk = nt_kind(g->nt, parts[i]);
    if (pk == NK_StringNode) {
      const char *s = nt_str(g->nt, parts[i], "content");
      cr_emit_escaped(b, s ? s : "", nt_str_len(g->nt, parts[i], "content"));
    } else if (pk == NK_InterpolatedStringNode) {
      cr_emit_interp_parts(g, parts[i], b);
    } else if (pk == NK_EmbeddedStatementsNode) {
      int stmts = nt_ref(g->nt, parts[i], "statements");
      buf_puts(b, "#{");
      int e = cr_single_expr(g->nt, stmts);
      if (e >= 0) {
        cr_emit_expr(g, e, b);
      } else {
        /* Several statements (run for side effects; the value is the last).
           Crystal's interpolation holds one expression, so `begin ... end`
           wraps the sequence (`"#{a; b}"` is not valid Crystal). */
        buf_puts(b, "begin\n");
        cr_emit_stmts(g, stmts, b, 0);
        buf_puts(b, "end");
      }
      buf_puts(b, "}");
    } else {
      /* A part kind we do not model (an embedded-variable form, say): record it
         and refuse the run rather than silently drop the fragment and emit a
         wrong string. */
      const char *ty = nt_type(g->nt, parts[i]);
      cr_mark_unsupported(g, parts[i], ty ? ty : "interpolated-string part");
    }
  }
}

/* Emit the `k => v, ...` entries of a hash literal for elements [from, to),
   comma-separated and without the surrounding braces. Shared by the plain
   literal and by the plain runs inside a double-splat merge chain. */
static void cr_emit_hash_entries(CrGen *g, const int *els, int from, int to, Buf *b) {
  for (int i = from; i < to; i++) {
    int key = nt_ref(g->nt, els[i], "key");
    int val = nt_ref(g->nt, els[i], "value");
    if (i > from) buf_puts(b, ", ");
    /* Ruby snapshots a String key (it dups and freezes it), so a mutable SpStr
       key must be stored as its String value, not as the shared handle. */
    if (cr_value_is_spstr(g, key)) {
      cr_emit_expr(g, key, b);
      buf_puts(b, ".to_s");
    } else {
      cr_emit_expr(g, key, b);
    }
    buf_puts(b, " => ");
    cr_emit_operand(g, val, b);
  }
}

/* Emit a hash literal that has at least one double-splat element
   (`{ **h, x: v }`). Crystal has no hash-literal double-splat (`**` inside `{}`
   is a parse error), so each run of plain assocs becomes one `{ k => v }`
   literal and every splat merges in, preserving Ruby's left-to-right override
   order. A lone `{ **h }` copies in Ruby, so it gets `.dup`. */
static void cr_emit_hash_splat_chain(CrGen *g, const int *els, int n, Buf *b) {
  int started = 0, nsplat = 0;
  for (int i = 0; i < n; ) {
    if (nt_kind(g->nt, els[i]) == NK_AssocSplatNode) {
      int v = nt_ref(g->nt, els[i], "value");
      if (started) buf_puts(b, ".merge(");
      cr_emit_operand(g, v, b);
      if (started) buf_puts(b, ")");
      started = 1;
      nsplat++;
      i++;
    } else {
      int end = i;
      while (end < n && nt_kind(g->nt, els[end]) != NK_AssocSplatNode) end++;
      if (started) buf_puts(b, ".merge(");
      buf_puts(b, "{ ");
      cr_emit_hash_entries(g, els, i, end, b);
      buf_puts(b, " }");
      if (started) buf_puts(b, ")");
      started = 1;
      i = end;
    }
  }
  if (n == 1 && nsplat == 1) buf_puts(b, ".dup");
}

/* A human reason for a node kind the walkers do not model, so the diagnostic
   names the construct, not a bare Prism type string. The unsupported long tail
   keeps the Prism kind name: a maintainer greps for it in node_table.h, and a
   kind this file does not model is usually one the parser just named. */
static const char *cr_kind_why(NodeKind k, const char *ty) {
  switch (k) {
    case NK_LambdaNode:
      return "a lambda/proc (`-> {}` / `lambda` / `proc`)";
    case NK_CaseMatchNode:
      return "pattern matching (`case ... in ...`)";
    case NK_ForNode:
      return "a `for ... in` loop";
    case NK_DefinedNode:
      return "`defined?`";
    case NK_RationalNode:
      return "a Rational literal";
    case NK_ImaginaryNode:
      return "a Complex (imaginary) literal";
    case NK_InterpolatedSymbolNode:
      return "an interpolated symbol literal";
    case NK_XStringNode:
      return "a backtick/command string";
    case NK_InterpolatedXStringNode:
      return "an interpolated backtick/command string";
    case NK_NumberedReferenceReadNode:
      return "a numbered regexp back-reference (`$1`..)";
    case NK_BackReferenceReadNode:
      return "a named regexp back-reference (`$&`, `$~`)";
    case NK_RetryNode:
      return "a `retry`";
    case NK_RedoNode:
      return "a `redo`";
    case NK_SingletonClassNode:
      return "`class << obj`";
    case NK_KeywordHashNode:
      return "a keyword-argument hash in a positional position";
    default:
      return ty ? ty : "expression";
  }
}

static void cr_emit_expr(CrGen *g, int id, Buf *b) {
  if (id < 0) { buf_puts(b, "nil"); return; }
  /* Record whether THIS node's value is used (read by a call handler: a
     self-returning iterator, a setter), then reset the ambient flag so the
     node's own children -- always value positions -- see 1. */
  g->cur_ctx = g->ctx;
  g->ctx.value = 1;
  g->ctx.class_render = 0;
  /* nil_ok describes the node being emitted, never a subtree: only an index read
     consults it, and a parent sets it for that one child. Clearing it here means
     `p(h[k] + 1)` cannot reach through the `+` and make its operand a nilable
     read, while `p(h[k])` still gets Ruby's nil. */
  int saved_nil_ok = g->nil_ok;
  g->nil_ok = 0;
  NodeKind k = nt_kind(g->nt, id);
  TyKind t = comp_ntype(g->c, id);
  if (t == TY_POLY || t == TY_UNKNOWN) g->poly_sites++;

  /* An integer the inference promoted past 64 bits. The C backend auto-promotes
     these to Bigint; Crystal's BigInt needs a shard this emitter does not pull in,
     so such a value cannot be represented -- refuse it (a Phase 2 gap). */
  if (t == TY_BIGINT) {
    cr_mark_unsupported(g, id, "an integer that overflows 64 bits");
    buf_puts(b, "nil");
    return;
  }

  switch (k) {
    case NK_IntegerNode: {
      /* TY_INT maps to Int64; Crystal literals default to Int32, so pin the
         width explicitly to keep arithmetic and container element types in
         agreement with the annotated Int64 slots. */
      buf_printf(b, "%lld_i64", nt_int(g->nt, id, "value", 0));
      return;
    }
    case NK_FloatNode: {
      const char *c = nt_content(g->nt, id);
      if (c && c[0]) buf_puts(b, c); else buf_puts(b, "0.0");
      return;
    }
    case NK_StringNode: {
      const char *s = nt_str(g->nt, id, "content");
      buf_puts(b, "\"");
      cr_emit_escaped(b, s ? s : "", nt_str_len(g->nt, id, "content"));
      buf_puts(b, "\"");
      return;
    }
    case NK_SymbolNode: {
      const char *s = nt_str(g->nt, id, "value");
      /* `:"a b"` / `:"1a"` / `:"😀"` are not valid bare symbols; emitting them
         unquoted is a Crystal parse error. Quote exactly the ones that need it,
         so every symbol that already emits stays byte-identical. */
      if (s && cr_sym_is_bare(s)) { buf_printf(b, ":%s", s); return; }
      buf_puts(b, ":\"");
      cr_emit_escaped(b, s ? s : "", nt_str_len(g->nt, id, "value"));
      buf_puts(b, "\"");
      return;
    }
    case NK_TrueNode:  buf_puts(b, "true");  return;
    case NK_FalseNode: buf_puts(b, "false"); return;
    case NK_NilNode:   buf_puts(b, "nil");   return;
    case NK_GlobalVariableReadNode: {
      /* `$!` is the exception the innermost rescue clause is handling; outside
         a clause it is nil in Ruby. A value/receiver position wants the non-nil
         type, while a nil-tolerant position (p/puts/print, a `.nil?` receiver,
         an `||` left arm) keeps the nilable slot so `p $!` still answers nil.
         Every other global is outside the subset. */
      const char *n = nt_str(g->nt, id, "name");
      if (n && sp_streq(n, "$!")) {
        buf_puts(b, saved_nil_ok ? "SpErr.last" : "SpErr.last.not_nil!");
        return;
      }
      /* `$stdout` / `$stderr` / `$stdin` are Ruby's IO globals; Crystal's
         STDOUT/STDERR/STDIN are the same streams, and the method surface below
         (puts/print/write/flush/getc/gets/...) is what the programs use. */
      if (n && sp_streq(n, "$stdout")) { buf_puts(b, "STDOUT"); return; }
      if (n && sp_streq(n, "$stderr")) { buf_puts(b, "STDERR"); return; }
      if (n && sp_streq(n, "$stdin"))  { buf_puts(b, "STDIN");  return; }
      int gi = -1;
      for (int i = 0; i < g->nglobs; i++)
        if (n && sp_streq(g->globs[i], n)) { gi = i; break; }
      if (gi < 0) {
        cr_mark_unsupportedf(g, id, "the global variable '%s'", n ? n : "?");
        buf_puts(b, "nil");
        return;
      }
      /* One class property per global in the emitted SpGlob module. Ruby's
         unset global is nil, so a concrete slot is read as `T?` and asserted
         where the analyzer's concrete use needs it (the same rule `$!` uses). */
      buf_puts(b, "SpGlob.");
      cr_glob_member(n + 1, b);
      if (!saved_nil_ok && !cr_glob_poly(g, gi))
        buf_puts(b, ".not_nil!");
      return;
    }
    case NK_GlobalVariableWriteNode: {
      /* `$!` is read-only in Ruby (`$! = e` raises `NameError: $! is a
         read-only variable`), and every other global is outside the subset --
         so no global assignment is emitted. Refuse, naming which. */
      const char *n = nt_str(g->nt, id, "name");
      if (n && sp_streq(n, "$!")) {
        cr_mark_unsupported(g, id, "an assignment to $! (it is read-only in Ruby)");
        buf_puts(b, "nil");
        return;
      }
      if (n && (sp_streq(n, "$stdout") || sp_streq(n, "$stderr") ||
                sp_streq(n, "$stdin"))) {
        cr_mark_unsupportedf(g, id, "an assignment to '%s' (Ruby redirects the "
                             "IO global; Crystal's STDOUT/STDERR/STDIN are "
                             "constants, so the redirection has no form)", n);
        buf_puts(b, "nil");
        return;
      }
      int gi = -1;
      for (int i = 0; i < g->nglobs; i++)
        if (n && sp_streq(g->globs[i], n)) { gi = i; break; }
      if (gi < 0) {
        cr_mark_unsupportedf(g, id, "an assignment to the global variable '%s'",
                             n ? n : "?");
        buf_puts(b, "nil");
        return;
      }
      buf_puts(b, "SpGlob.");
      cr_glob_member(n + 1, b);
      buf_puts(b, " = ");
      /* A BARE empty container written into a concrete container slot takes
         the slot's element spelling. In value position `{}`/`[]`/`Array.new`/
         `Hash.new` emit their boxed fallback (Hash(SpValue, SpValue)/
         Array(SpValue)), which does not fit a slot the analyzer typed
         Hash(String, SpValue) or Array(Int64). */
      if (!cr_glob_poly(g, gi)) {
        int vn = nt_ref(g->nt, id, "value");
        NodeKind vk = vn >= 0 ? nt_kind(g->nt, vn) : NK_NONE;
        int empty = 0;
        if (vk == NK_ArrayNode || vk == NK_HashNode) {
          int en = 0;
          nt_arr(g->nt, vn, "elements", &en);
          empty = (en == 0);
        } else if (vk == NK_CallNode) {
          const char *cn = nt_str(g->nt, vn, "name");
          int cr = nt_ref(g->nt, vn, "receiver");
          int na = 0;
          call_args(g->nt, vn, &na);
          int blk = nt_ref(g->nt, vn, "block");
          if (cn && sp_streq(cn, "new") && na == 0 && blk < 0 && cr >= 0 &&
              nt_kind(g->nt, cr) == NK_ConstantReadNode) {
            const char *rn = nt_str(g->nt, cr, "name");
            empty = rn && (sp_streq(rn, "Array") || sp_streq(rn, "Hash"));
          }
        }
        if (empty) {
          Buf tb; memset(&tb, 0, sizeof tb);
          if (cr_glob_slot_type(g, gi, &tb)) {
            buf_printf(b, "%s.new", tb.p);
            free(tb.p);
            return;
          }
          free(tb.p);
        }
      }
      if (cr_glob_poly(g, gi)) { buf_puts(b, "sp_box("); }
      cr_emit_expr(g, nt_ref(g->nt, id, "value"), b);
      if (cr_glob_poly(g, gi)) { buf_puts(b, ")"); }
      return;
    }
    case NK_GlobalVariableOrWriteNode: {
      const char *n = nt_str(g->nt, id, "name");
      int gi = -1;
      for (int i = 0; i < g->nglobs; i++)
        if (n && sp_streq(g->globs[i], n)) { gi = i; break; }
      if (gi >= 0 && !cr_glob_poly(g, gi)) {
        buf_puts(b, "(SpGlob.");
        cr_glob_member(n + 1, b);
        buf_puts(b, " || (SpGlob.");
        cr_glob_member(n + 1, b);
        buf_puts(b, " = ");
        cr_emit_expr(g, nt_ref(g->nt, id, "value"), b);
        buf_puts(b, "))");
        return;
      }
      cr_mark_unsupportedf(g, id, "an assignment to the global variable '%s'",
                           n ? n : "?");
      buf_puts(b, "nil");
      return;
    }
    case NK_GlobalVariableOperatorWriteNode: {
      const char *n = nt_str(g->nt, id, "name");
      const char *op = nt_str(g->nt, id, "binary_operator");
      int gi = -1;
      for (int i = 0; i < g->nglobs; i++)
        if (n && sp_streq(g->globs[i], n)) { gi = i; break; }
      if (gi >= 0 && op && !cr_glob_poly(g, gi)) {
        /* Parenthesised: `y = ($n += 3) + 2` must not fold the `+ 2` into the
           assignment's right-hand side (it answered 10 where Ruby says 8). */
        buf_puts(b, "(SpGlob.");
        cr_glob_member(n + 1, b);
        buf_puts(b, " = SpGlob.");
        cr_glob_member(n + 1, b);
        buf_printf(b, ".not_nil! %s ", op);
        cr_emit_expr(g, nt_ref(g->nt, id, "value"), b);
        buf_puts(b, ")");
        return;
      }
      /* A method's TAIL op-assign is refused: `test_gvar_opassign_value` answers
         10 where Ruby says 8 when it is emitted as the method's value (the
         tail/return path needs its own investigation). */
      (void)gi; (void)op;
      cr_mark_unsupportedf(g, id, "an assignment to the global variable '%s'",
                           n ? n : "?");
      buf_puts(b, "nil");
      return;
    }
    case NK_GlobalVariableAndWriteNode: {
      /* `$x &&= …` is not modelled yet; name the global. */
      const char *n = nt_str(g->nt, id, "name");
      cr_mark_unsupportedf(g, id, "an assignment to the global variable '%s'",
                           n ? n : "?");
      buf_puts(b, "nil");
      return;
    }
    case NK_LocalVariableReadNode: {
      const char *n = nt_str(g->nt, id, "name");
      /* A local the analyzer typed as a USER CLASS but whose write emits a boxed
         element: unbox back to the class the reads expect (`x.n` on a boxed hash
         value). */
      if (n && cr_pin_has(g, &g->spvalue_locals, id, n) &&
          ty_is_object(comp_ntype(g->c, id))) {
        Buf cn; memset(&cn, 0, sizeof cn);
        if (cr_map_type(g, comp_ntype(g->c, id), &cn)) {
          buf_printf(b, "sp_unbox_as(%s, %s)", cr_local(n), cn.p);
          free(cn.p);
          return;
        }
        free(cn.p);
      }
      /* A read of a boxed local that the analyzer NARROWED to a concrete type
         (inside `if x.is_a?(String)`, say) is unboxed back to it, so concrete
         code sees the value it expects. A read the analyzer left poly stays an
         SpValue (its own methods answer). */
      if (CR_POLY_LOCALS && n && nameset_has(&g->boxed_locals, n)) {
        const char *uf = cr_unbox_fn(comp_ntype(g->c, id));
        if (uf) { buf_printf(b, "%s(%s)", uf, cr_local(n)); return; }
      }
      buf_puts(b, cr_local(n));
      return;
    }
    case NK_InstanceVariableReadNode: {
      if (cr_refuse_ivar_context(g, id)) { buf_puts(b, "nil"); return; }
      const char *n = nt_str(g->nt, id, "name");   /* includes the leading @ */
      /* A read of a boxed ivar that the analyzer NARROWED to a concrete scalar
         is unboxed back; a read left poly stays the SpValue (its own methods
         answer). Mirrors the boxed-local read in the poly-locals path. */
      if (CR_POLY_IVARS && n && cr_is_poly(cr_ivar_type(g, n))) {
        const char *uf = cr_unbox_fn(comp_ntype(g->c, id));
        if (uf) { buf_printf(b, "%s(%s)", uf, n); return; }
      }
      buf_puts(b, n ? n : "");
      return;
    }
    case NK_ConstantReadNode: {
      const char *n = nt_str(g->nt, id, "name");
      if (n) {
        /* `include Math` exposes PI and E as top-level constants. */
        if (g->includes_math && (sp_streq(n, "PI") || sp_streq(n, "E"))) {
          int user = 0;
          for (int ci = 0; ci < g->c->nclasses && !user; ci++)
            if (sp_streq(g->c->classes[ci].name, n)) user = 1;
          if (!user) { buf_printf(b, "Math::%s", n); return; }
        }
        /* A name Crystal has with the same value, under a different spelling:
           translate it rather than refuse it. Checked first, because a remap is
           the better answer when one exists. */
        if (cr_const_remap(NULL, n, b)) return;
        /* A Ruby stdlib name with no Crystal counterpart. Refusing it here names
           the gap at the Ruby line, instead of shipping `Data` or `RUBY_ENGINE`
           into the output where it becomes an "undefined constant" build error
           with no hint that the name is the problem. Skipped when the program
           defines a class of the same name: that is a different binding, and it
           resolves. */
        int user_class = 0;
        for (int ci = 0; ci < g->c->nclasses; ci++)
          if (sp_streq(g->c->classes[ci].name, n)) { user_class = 1; break; }
        const char *why = user_class ? NULL : cr_missing_const(NULL, n);
        if (why) {
          cr_mark_unsupportedf(g, id, "the constant '%s' (%s)", n, why);
          buf_puts(b, "nil");
          return;
        }
        /* Ruby's core class names are spelled differently in Crystal, and the
           Ruby spellings are not defined there (`is_a?(Integer)` is a
           compile-time "undefined constant"). A user class of the same name
           wins, so this only fires for the names Crystal actually has. */
        const char *m = cr_core_class_name(g, n);
        if (m) buf_puts(b, m);
        else if (n[0] == '_' || sp_streq(n, "Value") || sp_streq(n, "Box")) {
          char cbuf[512];
          cr_class_type_name(n, 1, cbuf, sizeof cbuf);
          buf_puts(b, cbuf);
        } else buf_puts(b, n);
      } else buf_puts(b, "");
      return;
    }
    case NK_ConstantPathNode: {
      /* A Socket constant has no Crystal spelling here (the library spells its
         family/type constants differently), so refuse it by name instead of
         emitting an undefined constant. */
      {
        int sps = nt_ref(g->nt, id, "parent");
        if (sps >= 0 && nt_kind(g->nt, sps) == NK_ConstantReadNode &&
            sp_streq(nt_str(g->nt, sps, "name"), "Socket")) {
          cr_mark_unsupported(g, id,
            "a Socket constant (Crystal's socket library spells its family and "
            "type constants differently)");
          buf_puts(b, "nil");
          return;
        }
      }
      /* Ruby's `File::ALT_SEPARATOR` is nil off Windows, and Crystal has no
         such constant (the C backend emits NULL for the same reason, #2781).
         The target platform is POSIX, so nil is the answer Ruby gives here. */
      int aps = nt_ref(g->nt, id, "parent");
      const char *apn = nt_str(g->nt, id, "name");
      if (aps >= 0 && nt_kind(g->nt, aps) == NK_ConstantReadNode &&
          sp_streq(nt_str(g->nt, aps, "name"), "File") &&
          apn && sp_streq(apn, "ALT_SEPARATOR")) {
        buf_puts(b, "nil");
        return;
      }
      cr_emit_const_path(g, id, b);
      return;
    }
    case NK_SelfNode:
      /* Crystal's self has the same instance/class meaning as Ruby's inside a
         method body. */
      buf_puts(b, "self");
      return;
    case NK_ArrayNode: {
      int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
      if (n == 0) {
        /* Crystal cannot infer an empty literal's element type. `[] of T` is the
           annotation form and only parses as a whole expression, so it is a
           syntax error the moment the array is a method receiver
           (`[] of T.zip()`); `Array(T).new` is the same value in expression
           position. When the analyzer pinned the element kind (a local whose
           pushes resolved it) the concrete spelling is used; otherwise the
           literal answers in the boxed container Array(SpValue), which every
           Ruby value boxes into and renders Ruby-exactly (probed: push with
           sp_box, index store, size/empty?, aref, `p`). A read of it yields an
           SpValue, so an operator use (a[0] + 1) or a concrete-boundary feed is
           an honest BUILDFAIL, not a silent wrong answer -- the corpus fallout
           names those sites for the next rung. */
        Buf el; memset(&el, 0, sizeof el);
        if (cr_array_elem_type(g, comp_ntype(g->c, id), &el)) {
          buf_printf(b, "Array(%s).new", el.p);
          free(el.p);
          return;
        }
        free(el.p);
        buf_puts(b, "Array(SpValue).new");
        return;
      }
      /* A non-empty literal keeps its own element types (Crystal types a
         heterogeneous literal as a union), so reads work and no boxing is
         needed. Only an empty `[]` that a later heterogeneous push widens is
         pinned to Array(SpValue) -- see the local-write path. */
      buf_puts(b, "[");
      for (int i = 0; i < n; i++) {
        if (i) buf_puts(b, ", ");
        /* Ruby's array-literal splat (`[7, *xs]`) is Crystal's own `[7, *xs]`
           (the element types must unify, as they must in Ruby's widening). */
        if (nt_kind(g->nt, els[i]) == NK_SplatNode) {
          int ex = nt_ref(g->nt, els[i], "expression");
          buf_puts(b, "*(");
          if (ex >= 0) cr_emit_expr(g, ex, b);
          buf_puts(b, ")");
          continue;
        }
        cr_emit_operand(g, els[i], b);
      }
      buf_puts(b, "]");
      return;
    }
    case NK_HashNode: {
      int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
      if (n == 0) {
        /* As with an empty array literal, Crystal has no element type to infer
           and its `{} of K => V` spelling is annotation-only, so use the
           expression-position constructor. A first-binding local pins K/V from
           its first store (the Hash.new wedge below); when neither is a
           concrete Crystal type the hash answers in the boxed
           Hash(SpValue, SpValue), whose stores and reads carry SpValues -- a
           raw store or an operator on a boxed read stays an honest BUILDFAIL
           (the corpus fallout names those sites). The Hash#inspect rewrite
           below unboxes keys so rendering stays Ruby-exact for symbol labels. */
        Buf ht; memset(&ht, 0, sizeof ht);
        if (cr_map_type(g, comp_ntype(g->c, id), &ht)) {
          buf_printf(b, "%s.new", ht.p);
          free(ht.p);
          return;
        }
        free(ht.p);
        buf_puts(b, "Hash(SpValue, SpValue).new");
        return;
      }
      /* A non-empty hash literal also keeps its own key/value types (Crystal
         types it as a concrete Hash, union-valued if heterogeneous), so reads
         work and no boxing is needed. The boxed Hash(SpValue, SpValue) form is
         reserved for a later phase. A double-splat element has no Crystal
         literal form, so it is emitted through the merge-chain helper. */
      int has_splat = 0;
      for (int i = 0; i < n; i++)
        if (nt_kind(g->nt, els[i]) == NK_AssocSplatNode) { has_splat = 1; break; }
      if (has_splat) {
        cr_emit_hash_splat_chain(g, els, n, b);
        return;
      }
      buf_puts(b, "{ ");
      cr_emit_hash_entries(g, els, 0, n, b);
      buf_puts(b, " }");
      return;
    }
    case NK_InterpolatedStringNode: {
      buf_puts(b, "\"");
      cr_emit_interp_parts(g, id, b);
      buf_puts(b, "\"");
      return;
    }
    case NK_AndNode: {
      int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
      /* A statically-known left folds (`truthy && x` is x, `falsy && x` is the
         falsy left): Crystal keeps the left's type in the union otherwise. */
      int lt = cr_lit_truthiness(g, l);
      if (lt != -1) {
        buf_puts(b, "(");
        cr_emit_expr(g, lt ? r : l, b);
        buf_puts(b, ")");
        return;
      }
      if (cr_or_needs_truthy(g, l)) {
        buf_puts(b, "(sp_and(");
        cr_emit_expr(g, l, b);
        buf_puts(b, ") do\n");
        cr_emit_expr(g, r, b);
        buf_puts(b, "\nend)");
        return;
      }
      buf_puts(b, "("); cr_emit_expr(g, l, b); buf_puts(b, " && ");
      int wrap = cr_is_assign_expr(g, r); if (wrap) buf_puts(b, "(");
      /* Ruby's `&&` answers the right operand's VALUE, so a read there may be
         nil (an out-of-range index) and must not assert. */
      int savn = g->nil_ok; g->nil_ok = 1;
      cr_emit_expr(g, r, b);
      g->nil_ok = savn;
      if (wrap) buf_puts(b, ")");
      buf_puts(b, ")");
      return;
    }
    case NK_OrNode: {
      int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
      int lt = cr_lit_truthiness(g, l);
      if (lt != -1) {
        buf_puts(b, "(");
        cr_emit_expr(g, lt ? l : r, b);
        buf_puts(b, ")");
        return;
      }
      if (cr_or_needs_truthy(g, l)) {
        buf_puts(b, "(sp_or(");
        cr_emit_expr(g, l, b);
        buf_puts(b, ") do\n");
        cr_emit_expr(g, r, b);
        buf_puts(b, "\nend)");
        return;
      }
      buf_puts(b, "(");
      /* `x || y` is exactly the shape that reads a possibly-missing value. */
      int sav = g->nil_ok; g->nil_ok = 1;
      cr_emit_expr(g, l, b);
      g->nil_ok = sav;
      buf_puts(b, " || ");
      int wrap = cr_is_assign_expr(g, r); if (wrap) buf_puts(b, "(");
      /* The right operand is the answer's value: a read there may be nil. */
      int savr2 = g->nil_ok; g->nil_ok = 1;
      cr_emit_expr(g, r, b);
      g->nil_ok = savr2;
      if (wrap) buf_puts(b, ")");
      buf_puts(b, ")");
      return;
    }
    case NK_RescueModifierNode: {
      /* `expr rescue fallback`. Crystal has no modifier form, so this becomes a
         begin/rescue block -- which is a value, so the parens keep it usable
         anywhere an expression is (including as an argument or a receiver). */
      int e = nt_ref(g->nt, id, "expression");
      int r = nt_ref(g->nt, id, "rescue_expression");
      buf_puts(b, "(begin\n");
      cr_emit_expr(g, e, b);
      /* The block is catch-all, so it needs a name for a bare `raise` in the
         handler; `_sp_rm` is fresh in this body for the same reason as the
         synthesized clause names in cr_emit_rescue. */
      const char *save = g->rescue_var;
      g->rescue_var = "_sp_rm";
      buf_puts(b, "\nrescue _sp_rm\n");
      if (g->uses_last_error) {
        /* `$!` is this exception while the fallback runs; restore it after. */
        char prev[32];
        snprintf(prev, sizeof prev, "_sp_err%d", g->tmp_seq++);
        buf_printf(b, "%s = SpErr.last\n", prev);
        buf_puts(b, "SpErr.last = _sp_rm\n");
        buf_puts(b, "begin\n");
        cr_emit_expr(g, r, b);
        buf_puts(b, "\nensure\n");
        buf_printf(b, "SpErr.last = %s\n", prev);
        buf_puts(b, "end\n");
      } else {
        cr_emit_expr(g, r, b);
      }
      buf_puts(b, "\nend)");
      g->rescue_var = save;
      return;
    }
    case NK_InstanceVariableWriteNode: {
      /* An ivar assignment in VALUE position (`def initialize(x) = (@x = x)`,
         `f(@x = v)`): Ruby's answer is the assigned value, as for a local. Only
         the two shapes the local arm measured are claimed (a parenthesised body
         value, or a call argument); anything else keeps the named refusal. */
      const char *inm = nt_str(g->nt, id, "name");
      int ival = nt_ref(g->nt, id, "value");
      if (!inm || ival < 0) {
        cr_mark_unsupported(g, id, cr_kind_why(k, nt_type(g->nt, id)));
        buf_puts(b, "nil");
        return;
      }
      int *par = an_parent_map(g->nt);
      int shape_ok = 0;
      if (par) {
        int pk = par[id];
        const char *pt = pk >= 0 ? nt_type(g->nt, pk) : NULL;
        if (pt && sp_streq(pt, "ArgumentsNode")) {
          shape_ok = 1;
        } else if (pt && sp_streq(pt, "StatementsNode")) {
          int pp = par[pk];
          const char *ppt = pp >= 0 ? nt_type(g->nt, pp) : NULL;
          if (ppt && sp_streq(ppt, "ParenthesesNode")) {
            int gp = par[pp];
            const char *gpt = gp >= 0 ? nt_type(g->nt, gp) : NULL;
            if (!gpt || sp_streq(gpt, "StatementsNode") ||
                sp_streq(gpt, "LocalVariableWriteNode"))
              shape_ok = 1;
          }
        }
      }
      free(par);
      if (!shape_ok || cr_refuse_ivar_context(g, id)) {
        cr_mark_unsupported(g, id, "an instance-variable assignment in a "
                                  "position other than a parenthesised body "
                                  "value or a call argument");
        buf_puts(b, "nil");
        return;
      }
      buf_puts(b, "(");
      buf_puts(b, inm);
      buf_puts(b, " = ");
      cr_emit_expr(g, ival, b);
      buf_puts(b, ")");
      return;
    }
    case NK_LocalVariableWriteNode: {
      /* A local assignment in VALUE position (`x = (y = v)`, `p(x = v)`,
         `(v = recv) && ...`): Ruby's answer is the assigned value, so emit the
         parenthesised rebinding. The statement emitter owns declarations and
         the empty-container pins; a value-position binding is a rebind or a
         first binding whose type Crystal infers from the value. The
         mutable-string/default-hash trackers still run so a later read takes
         the right representation. */
      const char *name = nt_str(g->nt, id, "name");
      int val = nt_ref(g->nt, id, "value");
      if (!name) {
        cr_mark_unsupported(g, id, cr_kind_why(k, nt_type(g->nt, id)));
        buf_puts(b, "nil");
        return;
      }
      /* Only the shapes measured to translate cleanly: an assignment as a
         call ARGUMENT, or one directly wrapped in parentheses that is itself
         the value of an outer assignment. Everything else (a control
         predicate, a `&&`/`||` operand, a chain) stays the named refusal: those
         are the shapes whose programs expose unrelated gaps behind this one.
         Arguments are their own node kind in the parser but have no enum here,
         so the walk uses the Prism type strings the fallback diagnostic does. */
      int *par = an_parent_map(g->nt);
      int shape_ok = 0;
      if (par && id >= 0) {
        int pk = par[id];
        const char *pt = pk >= 0 ? nt_type(g->nt, pk) : NULL;
        if (pt && sp_streq(pt, "ArgumentsNode")) {
          shape_ok = 1;
        } else if (pt && sp_streq(pt, "StatementsNode")) {
          int pp = par[pk];
          const char *ppt = pp >= 0 ? nt_type(g->nt, pp) : NULL;
          if (ppt && sp_streq(ppt, "ParenthesesNode")) {
            int gp = par[pp];
            const char *gpt = gp >= 0 ? nt_type(g->nt, gp) : NULL;
            if (!gpt || sp_streq(gpt, "StatementsNode") ||
                sp_streq(gpt, "LocalVariableWriteNode"))
              shape_ok = 1;
          }
        }
      }
      free(par);
      if (!shape_ok) {
        cr_mark_unsupported(g, id, cr_kind_why(k, nt_type(g->nt, id)));
        buf_puts(b, "nil");
        return;
      }
      if (cr_value_is_spstr(g, val)) nameset_add(&g->spstr_locals, name);
      if (cr_value_default_hash_preserve(g, val)) nameset_add(&g->default_hashes, name);
      int mk = cr_value_mut_container(g, val);
      if (mk == 1) nameset_add(&g->spstr_arrays, name);
      else if (mk == 2) nameset_add(&g->spstr_hashes, name);
      else if (cr_value_may_spstr(g, val)) nameset_add(&g->spstr_maybe, name);
      buf_puts(b, "(");
      buf_puts(b, cr_local(name));
      buf_puts(b, " = ");
      if (CR_POLY_LOCALS && nameset_has(&g->boxed_locals, name))
        cr_emit_boxed(g, val, b);
      else
        cr_emit_expr(g, val, b);
      buf_puts(b, ")");
      nameset_add(&g->locals, name);
      return;
    }
    case NK_BeginNode: {
      /* A begin/rescue used as a VALUE (`v = begin ... rescue ... end`), which
         is the same node the statement form uses. Emitted at indent 0 inside
         parens so the newlines it introduces cannot run into whatever encloses
         the expression. */
      buf_puts(b, "(");
      cr_emit_rescue(g, id, b, 0);
      buf_puts(b, ")");
      return;
    }
    case NK_ParenthesesNode: {
      /* Prism wraps the parenthesised expression in a StatementsNode under "body". */
      int body = nt_ref(g->nt, id, "body");
      int e = cr_single_expr(g->nt, body);
      buf_puts(b, "(");
      if (e >= 0) cr_emit_expr(g, e, b); else cr_emit_stmts(g, body, b, 0);
      buf_puts(b, ")");
      return;
    }
    case NK_RangeNode: {
      int l = nt_ref(g->nt, id, "left"), r = nt_ref(g->nt, id, "right");
      long long flags = nt_int(g->nt, id, "flags", 0);
      /* parenthesised: `..` binds looser than a method call, so `a..b.each()`
         would otherwise parse as `a .. (b.each())`. A MISSING bound is
         Crystal's own one-sided spelling (`..1`, `9..`): emitting a literal
         `nil` there gave the Range a nilable begin that Crystal's own
         `includes?` asserts on. */
      buf_puts(b, "(");
      if (l >= 0) cr_emit_expr(g, l, b);
      buf_puts(b, (flags & 4) ? "..." : "..");   /* bit 2 = exclusive end */
      if (r >= 0) cr_emit_expr(g, r, b);
      buf_puts(b, ")");
      return;
    }
    case NK_IfNode:
      /* Crystal's if is a valid expression, so the same emitter serves both
         statement and value position. */
      cr_emit_if(g, id, b, 0);
      return;
    case NK_UnlessNode:
      /* Crystal's unless is an expression too (its multiline form). */
      cr_emit_unless(g, id, b, 0);
      return;
    case NK_CaseNode:
      /* A `case` in value position (`p(case x; when ..; end)`) is an expression
         in both languages; the statement emitter at indent 0 drops straight in. */
      cr_emit_case(g, id, b, 0);
      return;
    case NK_WhileNode:
    case NK_UntilNode:
      /* Ruby's while/until answer their `break` value (or nil) in value
         position; Crystal's answer the same, so the statement emitter is exact. */
      if (k == NK_WhileNode) cr_emit_while(g, id, b, 0);
      else                   cr_emit_until(g, id, b, 0);
      return;
    case NK_CallNode: {
      /* Hand the flag to the call emitter ONLY for the reads that consult it --
         an index read, and `min`/`max` (whose `?` form keeps Ruby's nil-on-empty).
         Restoring it for any other call would let it reach the receiver: in
         `p(h[k] + 1)`, p's argument is the `+`, and the `+`'s receiver must not
         become a nilable read. The call emitter clears it again for its own
         receiver, so the hand-off stops at the call it is meant for. */
      const char *cnm = nt_str(g->nt, id, "name");
      int nil_read = cnm && nt_ref(g->nt, id, "receiver") >= 0 &&
                     (sp_streq(cnm, "[]") || sp_streq(cnm, "slice") ||
                      sp_streq(cnm, "slice!") || sp_streq(cnm, "min") ||
                      sp_streq(cnm, "max") || sp_streq(cnm, "gets"));
      if (nil_read) g->nil_ok = saved_nil_ok;
      cr_emit_call(g, id, b);
      g->nil_ok = 0;
      return;
    }
    /* A Ruby /pattern/ literal. Crystal's regex literal is the same syntax --
       trailing option flags (/i /m /x) and inline interpolation included -- so
       the pattern text drops in verbatim (it is regex source, not a Crystal
       string, so it must NOT be string-escaped). The Prism flag bits map to the
       same letters: IGNORE_CASE=4 -> i, MULTI_LINE=16 -> m, EXTENDED=8 -> x. */
    case NK_RegularExpressionNode: {
      const char *pat = nt_str(g->nt, id, "unescaped");
      int flags = nt_int(g->nt, id, "flags", 0);
      buf_puts(b, "/");
      cr_emit_regex_pat(b, pat);
      buf_puts(b, "/");
      if (flags & 4)  buf_puts(b, "i");
      if (flags & 16) buf_puts(b, "m");
      if (flags & 8)  buf_puts(b, "x");
      return;
    }
    case NK_InterpolatedRegularExpressionNode: {
      int n = 0; const int *parts = nt_arr(g->nt, id, "parts", &n);
      int flags = nt_int(g->nt, id, "flags", 0);
      buf_puts(b, "/");
      for (int i = 0; i < n; i++) {
        NodeKind pk = nt_kind(g->nt, parts[i]);
        if (pk == NK_StringNode) {
          const char *s = nt_str(g->nt, parts[i], "content");
          cr_emit_regex_pat(b, s);   /* regex text: escape only the delimiter */
        } else if (pk == NK_EmbeddedStatementsNode) {
          int stmts = nt_ref(g->nt, parts[i], "statements");
          buf_puts(b, "#{");
          int e = cr_single_expr(g->nt, stmts);
          if (e >= 0) cr_emit_expr(g, e, b); else cr_emit_stmts(g, stmts, b, 0);
          buf_puts(b, "}");
        }
      }
      buf_puts(b, "/");
      if (flags & 4)  buf_puts(b, "i");
      if (flags & 16) buf_puts(b, "m");
      if (flags & 8)  buf_puts(b, "x");
      return;
    }
    case NK_YieldNode: {
      /* `yield a, b` invokes the block the method was called with. Crystal's
         `yield` is the same construct, and the signature declares `(&)` when
         the body contains one (see cr_emit_method). Arguments are emitted as a
         comma list; a splat is refused (Crystal's yield takes the same argument
         forms but a Ruby splat's static type is unknown here). */
      if (g->blockcopy == 2) {
        /* In the paired blockless copy of a def, a reached `yield` is the
           no-block case: Ruby raises LocalJumpError("no block given (yield)").
           Crystal has no LocalJumpError constant and this path prints nothing,
           so the raise's class byte-irrelevant on stdout. Not marked
           unsupported: the raise IS the Ruby answer for this copy. */
        buf_puts(b, "raise ArgumentError.new(\"no block given (yield)\")");
        return;
      }
      int argc = 0; const int *argv = call_args(g->nt, id, &argc);
      buf_puts(b, "yield");
      for (int i = 0; i < argc; i++) {
        if (nt_kind(g->nt, argv[i]) == NK_SplatNode) {
          cr_mark_unsupported(g, argv[i], "a splat argument to yield");
          continue;
        }
        buf_puts(b, i ? ", " : "(");
        cr_emit_expr(g, argv[i], b);
      }
      if (argc > 0) buf_puts(b, ")");
      return;
    }
    case NK_SuperNode: {
      /* `super` with explicit parens (possibly empty): Crystal's `super(args)`
         is the same call against the same ancestor chain P22n put in the class
         header, so the translation is verbatim once cr_super_ok vouches for it. */
      int argc = 0; const int *argv = call_args(g->nt, id, &argc);
      if (!cr_super_ok(g, id, argc)) { buf_puts(b, "nil"); return; }
      buf_puts(b, "super(");
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        if (nt_kind(g->nt, argv[i]) == NK_SplatNode) {
          cr_mark_unsupported(g, argv[i], "a splat argument to super");
          buf_puts(b, "nil");
          continue;
        }
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, ")");
      return;
    }
    case NK_ForwardingSuperNode: {
      /* Ruby's bare `super` forwards the enclosing method's params (and the
         call's block); Crystal's bare `super` does the same, so it drops in
         verbatim once cr_super_ok vouches for the name, arity and block. */
      if (!cr_super_ok(g, id, -1)) { buf_puts(b, "nil"); return; }
      buf_puts(b, "super");
      return;
    }
    default: {
      /* An expression node outside the subset (SelfNode, GlobalVariableReadNode,
         LambdaNode, ...). Emit a placeholder and record it; the run is refused at
         the end so this never ships as a silent `nil`. */
      const char *ty = nt_type(g->nt, id);
      cr_mark_unsupported(g, id, cr_kind_why(k, ty));
      buf_puts(b, "nil");
      return;
    }
  }
}

/* ---- if / elsif / else (statement and expression) ---- */
static void cr_emit_if(CrGen *g, int id, Buf *b, int indent) {
  int pred = nt_ref(g->nt, id, "predicate");
  int then = nt_ref(g->nt, id, "statements");
  int sub  = nt_ref(g->nt, id, "subsequent");

  /* `return x if u.nil?` in a program that gives a class its own `nil?` (see
     cr_def_name): Ruby's answer is the class's method for an instance and
     NilClass#nil? for nil, but Crystal narrows a receiver only on `x.nil?`
     itself, and the dispatch cannot be folded into that test (a helper call
     narrows nothing). Split the guard instead: the tag test runs first and
     keeps the flow typing, then the dispatch catches a null object whose own
     `nil?` answers true. Only a body that transfers control is split, so the
     duplicated statements can never run twice. */
  if (sub < 0 && pred >= 0 && nt_kind(g->nt, pred) == NK_CallNode &&
      sp_streq(nt_str(g->nt, pred, "name") ? nt_str(g->nt, pred, "name") : "", "nil?") &&
      nt_ref(g->nt, pred, "block") < 0 && !nt_safe_nav(g->nt, pred)) {
    int na = 0;
    call_args(g->nt, pred, &na);
    int r = nt_ref(g->nt, pred, "receiver");
    NodeKind rk = r >= 0 ? nt_kind(g->nt, r) : NK_NONE;
    int simple = (rk == NK_LocalVariableReadNode ||
                  rk == NK_InstanceVariableReadNode ||
                  rk == NK_GlobalVariableReadNode || rk == NK_SelfNode);
    int jump = 0;
    if (na == 0 && r >= 0 && simple && then >= 0) {
      const char *tt = nt_type(g->nt, then);
      if (tt && sp_streq(tt, "StatementsNode")) {
        int tn = 0; const int *tb = nt_arr(g->nt, then, "body", &tn);
        if (tn == 1) {
          NodeKind tk = nt_kind(g->nt, tb[0]);
          jump = (tk == NK_ReturnNode || tk == NK_NextNode || tk == NK_BreakNode);
        }
      }
    }
    int npc[64];
    if (jump && cr_nil_pred_classes(g, npc, 64) > 0) {
      g->uses_nil_pred = 1;
      cr_indent(b, indent);
      buf_puts(b, "if ");
      cr_emit_recv(g, r, b);
      buf_puts(b, ".nil?\n");
      cr_emit_stmts(g, then, b, indent + 1);
      cr_indent(b, indent);
      buf_puts(b, "end\n");
      cr_indent(b, indent);
      buf_puts(b, "if sp_nil_pred(");
      cr_emit_recv(g, r, b);
      buf_puts(b, ")\n");
      cr_emit_stmts(g, then, b, indent + 1);
      cr_indent(b, indent);
      buf_puts(b, "end\n");
      return;
    }
  }

  cr_indent(b, indent);
  buf_puts(b, "if ");
  cr_emit_cond(g, pred, b);
  buf_puts(b, "\n");
  cr_emit_stmts(g, then, b, indent + 1);

  int cur = sub;
  while (cur >= 0) {
    NodeKind ck = nt_kind(g->nt, cur);
    if (ck == NK_IfNode) {           /* elsif */
      int cp = nt_ref(g->nt, cur, "predicate");
      int ct = nt_ref(g->nt, cur, "statements");
      cr_indent(b, indent);
      buf_puts(b, "elsif ");
      cr_emit_cond(g, cp, b);
      buf_puts(b, "\n");
      cr_emit_stmts(g, ct, b, indent + 1);
      cur = nt_ref(g->nt, cur, "subsequent");
    } else if (ck == NK_ElseNode) {
      int cs = nt_ref(g->nt, cur, "statements");
      cr_indent(b, indent);
      buf_puts(b, "else\n");
      cr_emit_stmts(g, cs, b, indent + 1);
      cur = -1;
    } else break;
  }
   cr_indent(b, indent);
   buf_puts(b, "end\n");
}

/* ---- unless (statement and expression) ----
   Crystal's unless is an expression too, so the same emitter serves both
   positions. */
static void cr_emit_unless(CrGen *g, int id, Buf *b, int indent) {
  int pred = nt_ref(g->nt, id, "predicate");
  int then = nt_ref(g->nt, id, "statements");
  /* Prism stores the else branch of an UnlessNode under `else_clause` (an
     IfNode uses `subsequent`). The old code read `consequent`, found nothing,
     and silently dropped the else -- a wrong answer, not a refusal. */
  int cons = nt_ref(g->nt, id, "else_clause");
  cr_indent(b, indent);
  buf_puts(b, "unless ");
  cr_emit_cond(g, pred, b);
  buf_puts(b, "\n");
  cr_emit_stmts(g, then, b, indent + 1);
  if (cons >= 0 && nt_kind(g->nt, cons) == NK_ElseNode) {
    int cs = nt_ref(g->nt, cons, "statements");
    cr_indent(b, indent); buf_puts(b, "else\n");
    cr_emit_stmts(g, cs, b, indent + 1);
  }
  cr_indent(b, indent); buf_puts(b, "end\n");
}

/* ---- while / until (statement and expression) ----
   Crystal's while/until are valid in value position and answer their `break`
   value (or nil), which is exactly Ruby's rule, so one emitter serves both. */
static void cr_emit_while(CrGen *g, int id, Buf *b, int indent) {
  int pred = nt_ref(g->nt, id, "predicate");
  int body = nt_ref(g->nt, id, "statements");
  cr_indent(b, indent); buf_puts(b, "while ");
  cr_emit_cond(g, pred, b); buf_puts(b, "\n");
  cr_emit_stmts(g, body, b, indent + 1);
  cr_indent(b, indent); buf_puts(b, "end\n");
}
static void cr_emit_until(CrGen *g, int id, Buf *b, int indent) {
  int pred = nt_ref(g->nt, id, "predicate");
  int body = nt_ref(g->nt, id, "statements");
  cr_indent(b, indent); buf_puts(b, "until ");
  cr_emit_cond(g, pred, b); buf_puts(b, "\n");
  cr_emit_stmts(g, body, b, indent + 1);
  cr_indent(b, indent); buf_puts(b, "end\n");
}

/* ---- case / when / else ----
   Crystal's case/when matches with `===` exactly like Ruby's, so literal, range,
   and class conditions translate directly. A condition that is itself unsupported
   is refused by cr_emit_expr. */
static void cr_emit_case(CrGen *g, int id, Buf *b, int indent) {
  int subj = nt_ref(g->nt, id, "predicate");
  int wn = 0; const int *whens = nt_arr(g->nt, id, "conditions", &wn);
  int els = nt_ref(g->nt, id, "else_clause");

  cr_indent(b, indent);
  buf_puts(b, "case ");
  cr_emit_expr(g, subj, b);
  buf_puts(b, "\n");
  for (int i = 0; i < wn; i++) {
    int cn = 0; const int *conds = nt_arr(g->nt, whens[i], "conditions", &cn);
    int body = nt_ref(g->nt, whens[i], "statements");
    cr_indent(b, indent + 1);
    buf_puts(b, "when ");
    for (int j = 0; j < cn; j++) { if (j) buf_puts(b, ", "); cr_emit_expr(g, conds[j], b); }
    buf_puts(b, "\n");
    cr_emit_stmts(g, body, b, indent + 2);
  }
  if (els >= 0 && nt_kind(g->nt, els) == NK_ElseNode) {
    int ebody = nt_ref(g->nt, els, "statements");
    cr_indent(b, indent + 1);
    buf_puts(b, "else\n");
    cr_emit_stmts(g, ebody, b, indent + 2);
  }
  cr_indent(b, indent);
  buf_puts(b, "end\n");
}

/* ---- blocks: recv.<name> do |p| ... end ---- */
/* A Ruby block over a one-value-yielding iterator with 2+ params auto-splats the
   single yielded value: `[[1,2],[3,4]].each { |a, b| }` binds a and b to the
   inner array's elements. Crystal does not: it yields exactly one parameter, so
   `do |a, b|` is "too many block parameters (given 2, expected maximum 1)".

   Crystal's own `|(a, b)|` syntax would be the literal translation, but it is
   wrong for the iterators that really do yield two values -- `Hash#each` and
   `each_with_index` -- which are already correct. So the split is made on the
   yield arity instead: `ty_block_yield` (types.c) is the single source of truth
   for builtin block protocols, and it returns 1 for `each`/`map`/`sort_by`/...
   and 2 for the pair-yielding ones. Only the 1-yield case is desugared.

   The destructure is emitted as an assignment INSIDE the body
   (`do |__cr_elem| ; a, b = __cr_elem ; ...`) rather than as `|(a, b)|`. That
   form is element-shape agnostic -- it binds a Tuple from `zip` and an Array
   from `each_slice(2)` equally well -- so it cannot regress an iterator that was
   already building, and it mirrors what the shared analyzer already does for a
   parenthesized `|(a, b)|` source param (analyze_pass.c, block_destr_params). */
/* Emit the extraction of a possibly-boxed yielded value into a block parameter
   of inferred type `pt`. `src` is the C expression holding the yielded value
   (already `SpValue` when the container is widened). A concrete `pt` unboxes
   through the runtime; a widened `pt` (or an unresolved one) is the identity.
   The types match Crystal's `sp_unbox_*` helpers. */
static void cr_emit_block_unbox(CrGen *g, Buf *b, const char *dst, const char *src, TyKind pt) {
  if (pt == TY_INT)         buf_printf(b, "%s = sp_unbox_i(%s)\n", dst, src);
  else if (pt == TY_FLOAT)  buf_printf(b, "%s = sp_unbox_f(%s)\n", dst, src);
  else if (pt == TY_STRING || pt == TY_STRBUF) buf_printf(b, "%s = sp_unbox_s(%s)\n", dst, src);
  else if (pt == TY_SYMBOL) buf_printf(b, "%s = sp_unbox_sym(%s)\n", dst, src);
  else if (pt == TY_BOOL)   buf_printf(b, "%s = sp_unbox_b(%s)\n", dst, src);
  else if (ty_is_object(pt)) {
    /* A user-class block parameter over a pinned container binds its stored
       object directly, so the call sites keep their concrete methods. */
    int ci = ty_object_class(pt);
    const char *cn = (ci >= 0 && ci < g->c->nclasses) ? g->c->classes[ci].name : NULL;
    if (cn) buf_printf(b, "%s = sp_unbox_as(%s, %s)\n", dst, src, cn);
    else    buf_printf(b, "%s = %s\n", dst, src);
  }
  else                      buf_printf(b, "%s = %s\n", dst, src);
}

/* Could this expression be a MatchData value reached through a container?
   Used only to gate the narrow MatchData poly-index helper; it walks the
   simple provenance forms (container reads, local initializers, array/hash
   literals, match calls). */
static int cr_expr_may_matchdata(CrGen *g, int id, int depth);
static int cr_local_may_matchdata(CrGen *g, int read, const char *name, int depth) {
  if (!name || depth > 8) return 0;
  Scope *sc = comp_scope_of(g->c, read);
  for (int w = 0; w < g->nt->count; w++) {
    if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(g->nt, w, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    if (sc && comp_scope_of(g->c, w) != sc) continue;
    if (cr_expr_may_matchdata(g, nt_ref(g->nt, w, "value"), depth + 1)) return 1;
  }
  return 0;
}
static int cr_expr_may_matchdata(CrGen *g, int id, int depth) {
  if (id < 0 || depth > 8) return 0;
  switch (nt_kind(g->nt, id)) {
    case NK_ParenthesesNode:
      return cr_expr_may_matchdata(g, nt_ref(g->nt, id, "body"), depth + 1);
    case NK_LocalVariableReadNode: {
      const char *n = nt_str(g->nt, id, "name");
      if (cr_local_may_matchdata(g, id, n, depth + 1)) return 1;
      /* A block parameter bound over a MatchData-containing collection:
         `a.map { |m| m[0] }`. Walk to the enclosing BlockNode and ask its
         call's receiver. */
      int *par = an_parent_map(g->nt);
      if (!par) return 0;
      int p = (id >= 0 && id < g->nt->count) ? par[id] : -1;
      while (p >= 0 && nt_kind(g->nt, p) != NK_BlockNode) p = par[p];
      int found = 0;
      if (p >= 0) {
        int call = (p < g->nt->count) ? par[p] : -1;
        if (call >= 0 && nt_kind(g->nt, call) == NK_CallNode) {
          int br = nt_ref(g->nt, call, "receiver");
          if (cr_expr_may_matchdata(g, br, depth + 1)) found = 1;
        }
      }
      free(par);
      return found;
    }
    case NK_CallNode: {
      const char *n = nt_str(g->nt, id, "name");
      if (n && (sp_streq(n, "match") || sp_streq(n, "match?"))) return 1;
      if (n && (sp_streq(n, "[]") || sp_streq(n, "first") || sp_streq(n, "last")))
        return cr_expr_may_matchdata(g, nt_ref(g->nt, id, "receiver"), depth + 1);
      return 0;
    }
    case NK_ArrayNode: {
      int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
      for (int i = 0; i < n; i++)
        if (cr_expr_may_matchdata(g, els[i], depth + 1)) return 1;
      return 0;
    }
    case NK_HashNode: {
      int n = 0; const int *els = nt_arr(g->nt, id, "elements", &n);
      for (int i = 0; i < n; i++)
        if (nt_kind(g->nt, els[i]) == NK_AssocNode &&
            cr_expr_may_matchdata(g, nt_ref(g->nt, els[i], "value"), depth + 1))
          return 1;
      return 0;
    }
    default: return 0;
  }
}

/* A Hash or String value, possibly through one local binding. */
static int cr_expr_is_hash_or_string(CrGen *g, int id, int depth) {
  if (id < 0 || depth > 8) return 0;
  NodeKind k = nt_kind(g->nt, id);
  if (k == NK_HashNode || k == NK_StringNode) return 1;
  if (k == NK_ParenthesesNode)
    return cr_expr_is_hash_or_string(g, nt_ref(g->nt, id, "body"), depth + 1);
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    Scope *sc = comp_scope_of(g->c, id);
    for (int w = 0; w < g->nt->count; w++) {
      if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(g->nt, w, "name");
      if (!n || !wn || !sp_streq(wn, n)) continue;
      if (sc && comp_scope_of(g->c, w) != sc) continue;
      if (cr_expr_is_hash_or_string(g, nt_ref(g->nt, w, "value"), depth + 1)) return 1;
    }
  }
  return 0;
}

/* Does this expression come from a conditional array literal carrying a Hash
   plus a scalar (the `[{ ... }, 0][n]` shape)? Used only to gate the narrow
   Hash|Int/String read dispatcher. */
static int cr_expr_may_hash_scalar(CrGen *g, int id, int depth) {
  if (id < 0 || depth > 8) return 0;
  if (nt_kind(g->nt, id) == NK_ParenthesesNode)
    return cr_expr_may_hash_scalar(g, nt_ref(g->nt, id, "body"), depth + 1);
  if (nt_kind(g->nt, id) == NK_LocalVariableReadNode) {
    const char *n = nt_str(g->nt, id, "name");
    Scope *sc = comp_scope_of(g->c, id);
    for (int w = 0; w < g->nt->count; w++) {
      if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(g->nt, w, "name");
      if (!n || !wn || !sp_streq(wn, n)) continue;
      if (sc && comp_scope_of(g->c, w) != sc) continue;
      if (cr_expr_may_hash_scalar(g, nt_ref(g->nt, w, "value"), depth + 1)) return 1;
    }
    return 0;
  }
  if (nt_kind(g->nt, id) == NK_CallNode &&
      sp_streq(nt_str(g->nt, id, "name") ? nt_str(g->nt, id, "name") : "", "[]")) {
    int r = nt_ref(g->nt, id, "receiver");
    if (r >= 0 && nt_kind(g->nt, r) == NK_ArrayNode) {
      int n = 0; const int *els = nt_arr(g->nt, r, "elements", &n);
      int has_obj = 0, has_scalar = 0;
      for (int i = 0; i < n; i++) {
        if (cr_expr_is_hash_or_string(g, els[i], depth + 1)) has_obj = 1;
        if (nt_kind(g->nt, els[i]) == NK_IntegerNode) has_scalar = 1;
      }
      return has_obj && has_scalar;
    }
  }
  return 0;
}

static void cr_emit_block(Buf *b, CrGen *g, int block, int indent, int recv,
                          const char *meth) {
  int params = nt_ref(g->nt, block, "parameters");
  int body   = nt_ref(g->nt, block, "body");

  ScopeMark saved = cr_push_scope(g);
  const char *pty = params >= 0 ? nt_type(g->nt, params) : NULL;
  int pn = 0; const int *preqs = NULL;
  if (pty && sp_streq(pty, "BlockParametersNode")) {
    int inner = nt_ref(g->nt, params, "parameters");
    if (inner >= 0) {
      preqs = nt_arr(g->nt, inner, "requireds", &pn);
      /* A block with optional (`|a, b=1|`), rest (`|*a|`) or numbered (`_1`)
         parameters has no direct Crystal form here: Crystal block parameters
         take no defaults, and a rest param's element type is unknown. Refuse so
         the shape is named rather than emitted as a wrong-arity block. */
      int on = 0, rn2 = 0;
      nt_arr(g->nt, inner, "optionals", &on);
      nt_arr(g->nt, inner, "posts", &rn2);
      int restp = nt_ref(g->nt, inner, "rest");
      if (on > 0 || rn2 > 0 || restp >= 0)
        cr_mark_unsupported(g, block, "a block with optional or rest parameters");
    }
  } else if (pty && sp_streq(pty, "NumberedParametersNode")) {
    cr_mark_unsupported(g, block, "a block with numbered parameters (_1, _2, ...)");
  } else if (pty && sp_streq(pty, "ParametersNode")) {
    preqs = nt_arr(g->nt, params, "requireds", &pn);
  }

  TyKind recv_ty = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;

  /* The block parameter bound to a mutable-String container element is itself
     an SpStr, so its mutating reads may bypass the String-immutability gate. */
  int rmk = cr_read_mut_container(g, recv);
  if (preqs && pn > 0) {
    int si = -1;
    if (rmk == 1) si = 0;
    else if (rmk == 2) {
      if (meth && (sp_streq(meth, "each_value") || sp_streq(meth, "each_key")))
        si = 0;
      else if (meth && (sp_streq(meth, "each") || sp_streq(meth, "each_pair")) && pn >= 2)
        si = 1;
    }
    if (si >= 0 && si < pn) {
      const char *bn = nt_str(g->nt, preqs[si], "name");
      if (bn) nameset_add(&g->spstr_locals, bn);
    }
    /* A mixed container can hold an SpStr in only some elements/values; the
       block parameter may be one, so is_a?(String) has to accept both. */
    if (rmk == 0 && cr_value_may_spstr(g, recv)) {
      int mi = -1;
      if (meth && (sp_streq(meth, "each_value") || sp_streq(meth, "each_key")))
        mi = 0;
      else if (meth && (sp_streq(meth, "each") || sp_streq(meth, "each_pair")) && pn >= 2)
        mi = 1;
      else mi = 0;
      if (mi >= 0 && mi < pn) {
        const char *bn = nt_str(g->nt, preqs[mi], "name");
        if (bn) nameset_add(&g->spstr_maybe, bn);
      }
    }
  }

  /* A widened array (Array(SpValue)) yields an SpValue per element, so a block
     parameter with a concrete inferred type has to be unboxed. P21 widens only
     arrays -- never Hash -- and only the single-yield iterators (each/map/...);
     each_with_index's second value is a plain Int and its 2-param form falls to
     the auto-splat path below, so the unbox here is always one value. The gate
     is on the receiver being the widened array kind itself, so a future
     Hash(..., SpValue) mapping cannot accidentally enable it. ty_block_yield is
     the source of truth for the yield arity. */
  /* A PINNED wide container yields SpValues even when the analyzer's kind for
     the slot is a narrowed object-array kind (a `banks` local registered by the
     empty-literal rung while its slot narrowed to TY_OBJ_ARRAY): the query runs
     on TY_POLY_ARRAY for those so the yield protocol is found, and the block
     binding follows what will RUN, not the analyzer's kind. */
  int recv_pinned = recv >= 0 && CR_POLY_CONTAINERS && cr_receiver_is_pinned(g, recv);
  int pin_kind = recv_pinned ? cr_recv_pin_kind(g, recv) : 0;
  /* `hash.values.map { |v| ... }`: the map's receiver is a CALL whose result is
     the boxed hash's Array(SpValue), so the block still yields SpValues. The
     values/keys chain over a pinned boxed hash is pinned too, but it is an ARRAY
     of values, so it keeps the array yield row (pin kind 1). */
  if (!recv_pinned && recv >= 0 && nt_kind(g->nt, recv) == NK_CallNode) {
    const char *vn = nt_str(g->nt, recv, "name");
    if (vn && (sp_streq(vn, "values") || sp_streq(vn, "keys"))) {
      int vr = nt_ref(g->nt, recv, "receiver");
      if (vr >= 0 && cr_receiver_is_pinned(g, vr) && cr_recv_pin_kind(g, vr) == 2) {
        recv_pinned = 1;
        pin_kind = 1;
      }
    }
  }
  /* A block over a pinned HASH gets the hash yield row only when it binds the
     value to a CONCRETE class: `@items.each_value { |it| it.describe }` on a
     one-class hash unboxes to Item. A poly-valued hash keeps the array row (no
     unbox: its values stay SpValues and reach the runtime dispatch), which is
     what the earlier blanket hash row regressed. */
  int hash_row = 0;
  if (pin_kind == 2 && pn >= 1) {
    const char *vn = nt_str(g->nt, preqs[pn - 1], "name");
    LocalVar *vl = vn ? scope_local(comp_scope_of(g->c, block), vn) : NULL;
    if (vl && ty_is_object(vl->type)) hash_row = 1;
  }
  TyKind ykind = hash_row ? TY_POLY_POLY_HASH : (recv_pinned ? TY_POLY_ARRAY : recv_ty);
  TyKind yt[4]; memset(yt, 0, sizeof yt);
  int nyield = (recv >= 0 && meth) ? ty_block_yield(ykind, meth, yt, 4) : 0;
  int widen_block = CR_POLY_CONTAINERS && pn == 1 && nyield == 1 &&
                    ((recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) || recv_pinned);

  /* Ruby auto-splats only when the block asks for more values than the iterator
     yields. A parenthesized `|(a, b)|` was already desugared upstream into a
     single param, so seeing 2+ REQUIRED params here is the flat `|a, b|` form
     and the auto-splat is what Ruby would do. A USER method that `yield`s two
     values is the exception: Crystal's `yield a, b` already passes two block
     parameters, so a `|a, b|` block must NOT be desugared into a synthetic
     single param. */
  int user_yarity = 0;
  if (meth) {
    Scope *cs = cr_callee_scope(g, meth, recv_ty, recv < 0);
    if (cs) user_yarity = cr_scope_yield_arity(g, cs);
  }
  TyKind yields[4];
  /* A block sitting on a blockless window call (`w.each_cons(2).map { |a, b| }`)
     is fed that ONE window Array, exactly as Ruby's Enumerator feeds it, so
     `|a, b|` destructures it; ty_block_yield only knows the blockless call's
     Enumerable kind, which carries no yield row. Excluded are the consumers whose
     block is handed more than one step: the pairing iterators (the index or the
     memo), the fold (accumulator and element), the two-argument chunkers and the
     comparators -- Crystal's `sort`/`min`/`max` block takes a key where Ruby's
     takes a pair. `zip` has a wrapper of its own. */
  int window_yield = meth && recv >= 0 && cr_chain_over_window(g, recv, 0) &&
      !(sp_streq(meth, "each_with_index") || sp_streq(meth, "with_index") ||
        sp_streq(meth, "each_with_object") || sp_streq(meth, "with_object") ||
        sp_streq(meth, "each_pair") || sp_streq(meth, "step") ||
        sp_streq(meth, "reduce") || sp_streq(meth, "inject") ||
        sp_streq(meth, "chunk_while") || sp_streq(meth, "slice_when") ||
        sp_streq(meth, "sort") || sp_streq(meth, "min") || sp_streq(meth, "max") ||
        sp_streq(meth, "zip"));
  /* A remap that feeds the block one Ruby-entry value per iteration
     (sp_scan_ruby's scan rewrite) forces the same desugar a ty_block_yield
     row of 1 would: the hint substitutes for its shape-gapped row. */
  int splat = pn >= 2 && user_yarity < 2 &&
      ((recv >= 0 && meth && ty_block_yield(recv_ty, meth, yields, 4) == 1) ||
       window_yield || g->blk_splat_hint);
  char elem[48] = "";
  if (splat) snprintf(elem, sizeof elem, "__cr_elem%d", g->tmp_seq++);
  buf_puts(b, (splat || pn > 0) ? " do |" : " do");
  if (splat) buf_puts(b, elem);
  if (widen_block && !splat) {
    /* one synthetic param for the single yielded SpValue; unboxed in the body */
    snprintf(elem, sizeof elem, "__cr_elem%d", g->tmp_seq++);
    buf_puts(b, elem);
  } else {
    for (int i = 0; i < pn && !splat; i++) {
      const char *rn = nt_str(g->nt, preqs[i], "name");
      if (i) buf_puts(b, ", ");
      buf_puts(b, cr_local(rn));
    }
  }
  /* The real param names are declared by the destructuring assignment below, but
     they must be visible to the nil-safety name set either way: the assignment is
     an ordinary write, and the body reads them exactly as before. */
  for (int i = 0; i < pn; i++)
    nameset_add(&g->locals, nt_str(g->nt, preqs[i], "name"));
  if (pn > 0) buf_puts(b, "|");
  buf_puts(b, "\n");
  if (splat) {
    /* Ruby nil-fills a block parameter the yielded value does not carry -- the
       SHORT TAIL of each_slice(n) is the case that exists at run time (every
       other splat row yields a fixed arity: each_cons always yields n). Crystal's
       `a, b = [5]` RAISES IndexError, so each_slice takes each parameter with
       sp_masgn_at (its `[i]?`) and asserts only where the body needs a non-nil
       value, the same rule the multiple-assignment arm uses. Other rows keep the
       plain destructure, whose Tuple/Array types are what the body expects. */
    const char *wrow = (meth && sp_streq(meth, "each_slice")) ? meth
                       : (window_yield && recv >= 0) ? cr_window_chain_name(g, recv, 0)
                       : NULL;
    int slice_row = wrow != NULL && sp_streq(wrow, "each_slice");
    /* `each_cons(n)` yields a window of n elements. When n is a VALUE (or a
       literal below the block's arity), a 2+ parameter block asks for more than
       the window carries and Ruby nil-fills the rest -- `each_cons(1) { |q, r| }`
       is `q = e, r = nil` -- while the plain destructure raises IndexError. The
       element here is a window ARRAY (never a Tuple row), so sp_masgn_at's `[i]?`
       keeps its element type; a literal n >= the arity keeps the plain form. */
    if (!slice_row && meth && sp_streq(meth, "each_cons") && recv >= 0 &&
        g->parent >= 0 &&
        (ty_is_array(recv_ty) || recv_ty == TY_RANGE ||
         recv_ty == TY_INT_ARRAY_ARRAY || recv_ty == TY_FLOAT_ARRAY_ARRAY ||
         cr_recv_pin_kind(g, recv) == 1)) {
      int na = 0;
      const int *aa = call_args(g->nt, g->parent, &na);
      int nlit = (na == 1 && aa && nt_kind(g->nt, aa[0]) == NK_IntegerNode)
                     ? nt_int(g->nt, aa[0], "value", 0) : -1;
      if (nlit < pn) slice_row = 1;
    }
    if (slice_row) {
      g->uses_masgn_at = 1;
      Scope *bsc = comp_scope_of(g->c, body);
      for (int i = 0; i < pn; i++) {
        const char *rn = nt_str(g->nt, preqs[i], "name");
        int safe = rn ? cr_target_all_nil_safe(g, g->parent, bsc, rn) : 0;
        cr_indent(b, indent + 1);
        buf_printf(b, "%s = sp_masgn_at(%s, %d)%s\n", cr_local(rn), elem, i,
                   safe ? "" : ".not_nil!");
      }
    } else {
      cr_indent(b, indent + 1);
      for (int i = 0; i < pn; i++) {
        if (i) buf_puts(b, ", ");
        buf_puts(b, cr_local(nt_str(g->nt, preqs[i], "name")));
      }
      buf_printf(b, " = %s\n", elem);
    }
  } else if (widen_block) {
    /* Unbox the single yielded SpValue to the parameter's inferred type. A
       parameter the inference itself left poly is bound as the SpValue directly. */
    const char *rn = nt_str(g->nt, preqs[0], "name");
    LocalVar *lv = rn ? scope_local(comp_scope_of(g->c, block), rn) : NULL;
    TyKind pt = lv ? lv->type : TY_UNKNOWN;
    cr_indent(b, indent + 1);
    if (yt[0] == TY_POLY || recv_pinned) {
      /* An unresolved (TY_POLY) block param over a pinned container holds the
         SpValue itself: bind its reads to the dispatch seam. It registers in
         poly_elems, not poly_arrays -- it is an element holder, not a container. */
      if (recv_pinned && pt == TY_POLY)
        cr_pin_add_scope(g, &g->poly_elems, comp_scope_of(g->c, body), rn);
      cr_emit_block_unbox(g, b, cr_local(rn), elem, pt);
    }
    else                  buf_printf(b, "%s = %s\n", cr_local(rn), elem);
  }
  /* The last statement of a block body is the block's return value, not a
     discarded read, so record it: the "value thrown away" rule must not turn its
     trailing index read into a nilable one. */
  int saved_tail = g->tail_value;
  g->tail_value = cr_tail_stmt(g, body);
  cr_emit_stmts(g, body, b, indent + 1);
  g->tail_value = saved_tail;
  cr_indent(b, indent);
  buf_puts(b, "end\n");
  cr_pop_scope(g, saved);
}

/* ---- calls (operators, method calls, blocks) ---- */

/* Ruby's `arr.<stage>.with_index(off) { |x, i| }` drives a blockless stage
   enumerator with an index; the blockless form is a first-class Enumerator over
   [element, index] pairs. Crystal has no blockless Array#map/each (a blockless
   `map` is a build error: "expected to be invoked with a block") and no
   index-taking select/reject/sort_by, so the immediate array/range chain is
   rewritten to the indexed forms Crystal does have:

     map/collect   -> map_with_index(off) { |x, i| ... }
     each          -> tap { |r| r.each_with_index(off) { |x, i| ... } }   (each
                      answers the receiver; Crystal's each_with_index answers Nil)
     select/filter -> each_with_index(off).select { |x, i| ... }.map(&.[0]).to_a
     reject        -> each_with_index(off).reject { |x, i| ... }.map(&.[0]).to_a

   A blockless chain becomes each_with_index(off): a lazy Iterator of
   {element, index} Tuples. .to_a on it converts the Tuples to [element, index]
   Arrays (see cr_emit_call), matching Ruby's Enumerator.

   Only an immediate array/range source is handled here; a stored Enumerator's
   `with_index` goes to the Int32-offset cast in the receiver branch below.
   Returns 1 when handled. */
/* Crystal's `*_with_index` offsets are Int32, but an integer literal is emitted
   as Int64 (`1_i64`); the stdlib then computes `offset + i` as an Int64 and the
   yield fails to typecheck ("argument #2 of yield expected to be Int32"). Cast
   the offset back to Int32 at the call. */
static void cr_emit_wi_offset(CrGen *g, int argc, const int *argv, Buf *b) {
  if (argc >= 1) {
    buf_puts(b, "(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").to_i32");
  }
}

static int cr_emit_with_index(CrGen *g, int id, Buf *b) {
  const char *name = nt_str(g->nt, id, "name");
  if (!name || !sp_streq(name, "with_index")) return 0;
  int recv = nt_ref(g->nt, id, "receiver");
  if (recv < 0) return 0;
  int block = nt_ref(g->nt, id, "block");
  int argc = 0; const int *argv = call_args(g->nt, id, &argc);
  if (nt_kind(g->nt, recv) != NK_CallNode || nt_ref(g->nt, recv, "block") >= 0) {
    /* a stored Enumerator (or any other receiver): Crystal's Iterator#with_index
       takes an Int32 offset, so an Int64 offset literal needs the cast. With no
       offset the generic path is already correct. */
    if (argc < 1) return 0;
    buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".with_index((");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").to_i32)");
    if (block >= 0) cr_emit_block(b, g, block, 0, recv, "with_index");
    buf_puts(b, ")");
    return 1;
  }
  const char *inner = nt_str(g->nt, recv, "name");
  if (!inner) return 0;
  int is_map = sp_streq(inner, "map") || sp_streq(inner, "collect");
  int is_each = sp_streq(inner, "each");
  int is_sel = sp_streq(inner, "select") || sp_streq(inner, "filter");
  int is_rej = sp_streq(inner, "reject");
  /* `w.each_cons(n).with_index(off)`: pairing a window Enumerator. With the
     window materialized (cr_emit_recv) the source is an Array, whose pairing
     Enumerable Crystal spells each_with_index: eager, answering {window, index}
     Tuples that a `{ |pair, i| }` block destructures exactly as Ruby's
     [window, index] pairs (and `.to_a` converts the pairs at the terminal, like
     the stage chain below). Over a source left lazy the pairing is Iterator's
     own `with_index`: Crystal's Iterator#each_with_index insists on a block. */
  if (cr_node_blockless_window(g, recv)) {
    Buf wb; memset(&wb, 0, sizeof wb);
    cr_emit_recv(g, recv, &wb);
    buf_printf(b, "%s.%s(", wb.p ? wb.p : "",
               cr_recv_lazy_window(g, recv) ? "each_with_index" : "with_index");
    cr_emit_wi_offset(g, argc, argv, b);
    buf_puts(b, ")");
    if (block >= 0) cr_emit_block(b, g, block, 0, recv, "each_with_index");
    free(wb.p);
    return 1;
  }
  if (!is_map && !is_each && !is_sel && !is_rej) return 0;
  int arr = nt_ref(g->nt, recv, "receiver");
  if (arr < 0) return 0;
  TyKind at = comp_ntype(g->c, arr);
  if (!ty_is_array(at) && at != TY_RANGE && at != TY_POLY_ARRAY) return 0;

  Buf recvb; memset(&recvb, 0, sizeof recvb);
  cr_emit_recv(g, arr, &recvb);
  const char *r = recvb.p ? recvb.p : "";

  if (block < 0) {
    /* first-class pair Enumerator: Crystal's each_with_index Iterator yields
       {element, index} Tuples. Ruby's yields [element, index] Arrays; a Tuple
       auto-splats in a later block (`|x, i|`) where an Array would not, so the
       pair stays a Tuple here and only the `.to_a` terminal converts it (see
       the to_a case in cr_emit_call). */
    buf_printf(b, "%s.each_with_index(", r);
    cr_emit_wi_offset(g, argc, argv, b);
    buf_puts(b, ")");
    free(recvb.p);
    return 1;
  }
  if (is_map) {
    buf_printf(b, "%s.map_with_index(", r);
    cr_emit_wi_offset(g, argc, argv, b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, arr, "with_index");
  } else if (is_each) {
    buf_printf(b, "%s.tap do |__wi_recv%d|\n  __wi_recv%d.each_with_index(",
               r, g->tmp_seq, g->tmp_seq);
    g->tmp_seq++;
    cr_emit_wi_offset(g, argc, argv, b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 1, arr, "with_index");
    buf_puts(b, "end");
  } else {
    buf_printf(b, "%s.each_with_index(", r);
    cr_emit_wi_offset(g, argc, argv, b);
    buf_puts(b, is_rej ? ").reject" : ").select");
    cr_emit_block(b, g, block, 0, arr, "with_index");
    buf_puts(b, ".map(&.[0]).to_a");
  }
  free(recvb.p);
  return 1;
}

/* True when `id` is a blockless `arr.<stage>.with_index(...)` chain, whose
   Crystal value is an Iterator of {element, index} Tuples (cr_emit_with_index). */
static int cr_is_blockless_wi(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !sp_streq(nm, "with_index") || nt_ref(g->nt, id, "block") >= 0) return 0;
  int recv = nt_ref(g->nt, id, "receiver");
  if (recv < 0 || nt_kind(g->nt, recv) != NK_CallNode) return 0;
  if (nt_ref(g->nt, recv, "block") >= 0) return 0;
  const char *inner = nt_str(g->nt, recv, "name");
  if (!inner || !(sp_streq(inner, "map") || sp_streq(inner, "collect") ||
                  sp_streq(inner, "each") || sp_streq(inner, "select") ||
                  sp_streq(inner, "filter") || sp_streq(inner, "reject") ||
                  cr_node_blockless_window(g, recv))) return 0;
  int arr = nt_ref(g->nt, recv, "receiver");
  if (arr < 0) return 0;
  TyKind at = comp_ntype(g->c, arr);
  return ty_is_array(at) || at == TY_RANGE || at == TY_POLY_ARRAY;
}

/* P22r: a desugared Enumerable builtin call. A program that calls a method from
   builtins/enumerable.rb (flat_map, each_with_object, minmax, ...) has the
   analyzer rewrite `recv.m(args) { blk }` into a bare helper call
   `__enum_m__<id>(recv, args) { blk }` -- the receiver becomes argument 0 and
   the call carries no receiver of its own. Crystal's stdlib has almost all of
   these under the same name, so the emitter reconstructs the original call.
   Returns the Crystal method name and writes the Ruby method name into
   ruby[0..ruby_sz) (the block emitter's yield oracle `ty_block_yield` is keyed
   on Ruby names -- `drop_while`, not `skip_while`), or NULL to keep the
   refusal. Only names whose Crystal answer is verified identical are listed:
   filter_map (Crystal compact_map drops only nil, Ruby drops false too),
   grep/grep_v and each_with_index (Crystal answers nil, Ruby the receiver) are
   deliberately absent. */
static const char *cr_enum_passthrough(const char *name, TyKind recv_ty, char *ruby, size_t ruby_sz) {
  if (!name || strncmp(name, "__enum_", 7) != 0) return NULL;
  const char *p = name + 7;
  const char *sep = strrchr(p, '_');       /* the second '_' of "__<id>" */
  if (!sep || sep <= p || sep[-1] != '_') return NULL;
  for (const char *d = sep + 1; *d; d++)
    if (*d < '0' || *d > '9') return NULL;
  size_t n = (size_t)(sep - 1 - p);
  if (n == 0 || n >= ruby_sz) return NULL;
  memcpy(ruby, p, n); ruby[n] = 0;
#define CR_ENUM_IS(s) (n == strlen(s) && strncmp(p, s, n) == 0)
  /* Only the names whose Crystal stdlib form is verified identical for the
     corpus call shapes are listed. The rest keep the named refusal: measured,
     max_by/min_by reject the `(n)` argument form, Crystal's Hash has no
     filter/partition/minmax_by of the shape Ruby uses, and blockless forms and
     pair-yielding methods (min_by/find/minmax/...) answer Tuples or take a
     different arity, so passing them through traded a refusal for a build
     error or a silently different answer. `none?`/`drop_while` are
     probe-verified but not yet exercised by the corpus. `count`/`none?` with a
     PATTERN argument inherit Crystal's native `==` predicate (Ruby uses `===`),
     which is already a documented DIFF on the native path, so it is not gated
     here -- the mapping is exactly as safe as the native call it mirrors. */
  if (CR_ENUM_IS("inject"))     return "reduce";
  if (CR_ENUM_IS("drop_while")) {
    /* Crystal's Hash#skip_while answers an Array of Tuples where Ruby's
       Hash#drop_while answers an Array of [k, v] Arrays. Only a receiver whose
       element shape the method preserves (an Array or a Range) is safe; a Hash,
       or a widened/uninferred receiver that could be one at run time, keeps the
       refusal. */
    if (!ty_is_array(recv_ty) && recv_ty != TY_RANGE) return NULL;
    return "skip_while";
  }
  if (CR_ENUM_IS("find_index")) {
    /* Crystal's Array#index / Range#index answer Ruby's find_index (the first
       index where the block holds, or of an equal element). A Hash has no such
       form and a widened receiver could be one, so only an Array/Range receiver
       is mapped. */
    if (!ty_is_array(recv_ty) && recv_ty != TY_RANGE) return NULL;
    return "index";
  }
  static const char *const same[] = { "each_with_object", "count", "none?" };
  for (size_t i = 0; i < sizeof same / sizeof same[0]; i++)
    if (CR_ENUM_IS(same[i])) return same[i];
#undef CR_ENUM_IS
  return NULL;
}

/* The special Ruby call forms -- operators, Kernel raise/exit, poly dispatch,
   stdlib method rewrites, index read/write -- that cr_emit_call recognizes
   before the general method call. They are an ORDERED sequence: each case is
   tried in turn, so the extraction preserves the order. Returns 1 when a case
   emitted the call (the caller must return), 0 to fall through to the general
   path. */
/* Ruby/Crystal binary-operator translation: integer `/` -> `//`, the `%`
   named-format key rewrite, and the boxed comparison at a widened boundary.
   Returns 1 when it emitted the call. */
/* Emit a call's arguments comma-separated, each as an expression. Shared by
   every call site so the separator convention lives in one place. */
/* A multiline control-flow form (if/unless/case/while/until) sitting inside an
   argument list has to be parenthesized: each form ends with `end\n`, so the
   comma that introduces the NEXT argument would start a new line, and Crystal's
   parser reads the call as already closed there (`expecting token ')'`, not
   ','`). A surrounding parenthesis keeps the multiline form one parsed unit. */
static int cr_is_multiline_ctl(NodeKind k) {
  return k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode ||
         k == NK_WhileNode || k == NK_UntilNode;
}

/* One argument of a call. Two placement rules live here, both of them about
   how Crystal parses a multi-line argument list:
   - a widened (poly) position boxes the argument for the callee (untyped
     parameters take SpValue), and
   - a multiline control-flow form (if/unless/case/while/until -- see
     cr_is_multiline_ctl) is wrapped in parens, because each of those forms
     ends with `end\n` and the comma of a FOLLOWING argument would otherwise
     start a new line, which Crystal reads as a closed call
     (`expecting token ')', not ','`). The trailing `)` alone is fine, so a
     multiline form as the LAST argument also needs the wrap for uniformity. */
static void cr_emit_arg1(CrGen *g, int a, Scope *callee, int idx, Buf *b) {
  if (CR_POLY_BOXED && callee && cr_param_poly(callee, idx)) {
    cr_emit_boxed(g, a, b);
    return;
  }
  if (callee && idx >= 0 && idx < callee->nparams &&
      callee->pnames && cr_param_is_spstr(g, callee, callee->pnames[idx]) &&
      nt_kind(g->nt, a) == NK_InstanceVariableReadNode) {
    buf_puts(b, "(");
    cr_emit_expr(g, a, b);
    buf_puts(b, ").not_nil!");
    return;
  }
  if (cr_is_multiline_ctl(nt_kind(g->nt, a)) || cr_node_is_blockcall(g, a)) {
    buf_puts(b, "(");
    cr_emit_expr(g, a, b);
    buf_puts(b, ")");
    return;
  }
  cr_emit_expr(g, a, b);
}

static void cr_emit_args(CrGen *g, const int *argv, int argc, Buf *b) {
  for (int i = 0; i < argc; i++) {
    if (i) buf_puts(b, ", ");
    cr_emit_arg1(g, argv[i], NULL, i, b);
  }
}

/* The boxed form, for a call whose arguments sit at widened (poly) positions. */
static void cr_emit_boxed_args(CrGen *g, const int *argv, int argc, Buf *b) {
  for (int i = 0; i < argc; i++) {
    if (i) buf_puts(b, ", ");
    cr_emit_boxed(g, argv[i], b);
  }
}

/* True when `anc` is `cls` or one of its ancestors in the ANALYZER's class
   graph. Used only to fold a comparison of two program-defined class
   constants, whose Ruby ancestry is fully known here. */
static int cr_class_ancestor(CrGen *g, int cls, int anc) {
  int guard = 0;
  for (int c = cls; c >= 0 && c < g->c->nclasses && guard < 1024;
       c = g->c->classes[c].parent, guard++)
    if (c == anc) return 1;
  return 0;
}

/* A side-effect-free scalar literal: the elements an array-literal receiver can
   carry without the fold having to evaluate anything. */
static int cr_node_is_literal(CrGen *g, int id) {
  if (id < 0) return 0;
  switch (nt_kind(g->nt, id)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_SymbolNode: case NK_TrueNode: case NK_FalseNode:
    case NK_NilNode: return 1;
    default: return 0;
  }
}

/* A node whose evaluation has no observable side effect: safe to emit twice
   (the `enum_self_result` wrapper answers the original receiver after the
   rewritten walk, and the receiver is also the walk's first endpoint). */
static int cr_node_is_pure_read(CrGen *g, int id) {
  if (cr_node_is_literal(g, id)) return 1;
  switch (nt_kind(g->nt, id)) {
    case NK_LocalVariableReadNode: case NK_ConstantReadNode:
    case NK_InstanceVariableReadNode: case NK_SelfNode: return 1;
    default: return 0;
  }
}

static int cr_emit_binop_call(CrGen *g, const CrCall *c, Buf *b) {
  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  /* Ruby's NilClass#<=> is 0 for nil <=> nil and nil otherwise, and a boxed
     (poly) operand has no Int-returning <=> in Crystal (the result would escape
     boxed). Refuse both. */
  if (recv >= 0 && argc >= 1 && sp_streq(name, "<=>") &&
      (comp_ntype(g->c, recv) == TY_NIL || cr_is_poly(comp_ntype(g->c, recv)) ||
       comp_ntype(g->c, argv[0]) == TY_NIL || cr_is_poly(comp_ntype(g->c, argv[0])))) {
    cr_mark_unsupported(g, id, "Crystal's Nil has no <=>, and a boxed operand "
                               "has no Int-returning <=>");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's `<=>` answers nil -- it never raises -- when the two operands are not
     comparable: a Symbol against a String, a number against a String, and so on.
     With both kinds known at compile time the pair's answer is static, and
     Crystal would reject the call outright (`Symbol#<=>` takes a Symbol). Pairs
     Crystal does compare (the same scalar kind, two numeric kinds -- Ruby
     compares an Integer with a Float too -- or two arrays) keep the native call. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "<=>") &&
      !cr_is_poly(comp_ntype(g->c, recv)) && !cr_is_poly(comp_ntype(g->c, argv[0])) &&
      comp_ntype(g->c, recv) != TY_UNKNOWN && comp_ntype(g->c, argv[0]) != TY_UNKNOWN &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind a = comp_ntype(g->c, recv), b2 = comp_ntype(g->c, argv[0]);
    int an = (a == TY_INT || a == TY_BIGINT || a == TY_FLOAT);
    int bn = (b2 == TY_INT || b2 == TY_BIGINT || b2 == TY_FLOAT);
    int as = (a == TY_STRING || a == TY_STRBUF);
    int bs = (b2 == TY_STRING || b2 == TY_STRBUF);
    int comparable = (an && bn) || (as && bs) ||
                     (a == TY_SYMBOL && b2 == TY_SYMBOL) ||
                     (a == TY_BOOL && b2 == TY_BOOL) ||
                     (ty_is_array(a) && ty_is_array(b2));
    /* Only the SCALAR matrix folds: an object kind has Ruby's Object#<=> (0 for
       the same object, nil otherwise) and a class kind has Module#<=>'s ancestry
       order, neither of which is statically nil. Those keep the native call. */
    int scalar = (an || as || a == TY_SYMBOL || a == TY_BOOL);
    int scalar2 = (bn || bs || b2 == TY_SYMBOL || b2 == TY_BOOL);
    if (scalar && scalar2 && !comparable) { buf_puts(b, "nil"); return 1; }
  }

  /* binary operator */
  if (recv >= 0 && argc == 1 && cr_is_binop(name)) {
    const char *op = name;
    /* Ruby's Class#< / #<= / #> / #>= is three-valued: it answers nil when
       neither class is an ancestor of the other, where Crystal's two-valued
       answer is false. For two classes the PROGRAM defines, the relation is
       static, so fold it to the literal Ruby gives. A literal is always
       type-correct, and Crystal accepts all three in a condition (nil is
       falsy), so no nilable value widens a later use. A class that defines its
       own singleton `<` is left on the call path: Ruby dispatches to it. */
    if ((sp_streq(name, "<") || sp_streq(name, "<=") ||
         sp_streq(name, ">") || sp_streq(name, ">=")) &&
        nt_kind(g->nt, recv) == NK_ConstantReadNode &&
        nt_kind(g->nt, argv[0]) == NK_ConstantReadNode) {
      int ai = comp_class_index(g->c, nt_str(g->nt, recv, "name"));
      int bi = comp_class_index(g->c, nt_str(g->nt, argv[0], "name"));
      if (ai >= 0 && bi >= 0 &&
          ai < g->c->nclasses && bi < g->c->nclasses &&
          g->c->classes[ai].def_node >= 0 && g->c->classes[bi].def_node >= 0 &&
          nt_kind(g->nt, g->c->classes[ai].def_node) == NK_ClassNode &&
          nt_kind(g->nt, g->c->classes[bi].def_node) == NK_ClassNode &&
          comp_cmethod_in_chain(g->c, ai, name, NULL) < 0) {
        int lt = sp_streq(name, "<") || sp_streq(name, "<=");
        int strict = sp_streq(name, "<") || sp_streq(name, ">");
        int self_c = lt ? ai : bi, other_c = lt ? bi : ai;
        int desc_self = cr_class_ancestor(g, self_c, other_c);
        int desc_other = cr_class_ancestor(g, other_c, self_c);
        int ans;
        if (desc_self && (!strict || self_c != other_c)) ans = 1;
        else if (desc_other) ans = 0;
        else ans = -1;
        buf_puts(b, ans < 0 ? "nil" : ans ? "true" : "false");
        return 1;
      }
    }
    /* `[...] * -n` with a literal, side-effect-free receiver: Ruby evaluates
       the receiver and then raises ArgumentError("negative argument") for the
       negative count, while Crystal raises the same class with its own text
       ("Negative array size: -3"). Fold the guaranteed raise with Ruby's
       message. A receiver that is not an all-literal array keeps the native
       call, since evaluating it is observable. */
    if (sp_streq(name, "*") && nt_kind(g->nt, recv) == NK_ArrayNode &&
        nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
        nt_int(g->nt, argv[0], "value", 0) < 0 &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
      int nel = 0; const int *els = nt_arr(g->nt, recv, "elements", &nel);
      int pure = 1;
      for (int i = 0; i < nel; i++)
        if (!cr_node_is_literal(g, els[i])) pure = 0;
      if (pure) {
        buf_puts(b, "raise ArgumentError.new(\"negative argument\")");
        return 1;
      }
    }
    /* Ruby's `/` on two integers is truncating integer division; Crystal's `/`
       always yields a Float, so the integer case must use `//`. */
    if (sp_streq(name, "/")) {
      TyKind rt = comp_ntype(g->c, recv);
      TyKind at = comp_ntype(g->c, argv[0]);
      int ri = (rt == TY_INT || rt == TY_BIGINT);
      int ai = (at == TY_INT || at == TY_BIGINT);
      if (ri && ai) op = "//";
    }
    /* Ruby's Float#% is floored and keeps the DIVIDEND's sign on a zero result
       (-2.0 % 2.0 is -0.0), where Crystal's Float#% answers +0.0; a mixed
       Integer/Float pair has no Crystal overload at all. Crystal's Int#% is
       already floored, so an all-Integer pair keeps the operator. */
    if (sp_streq(name, "%") && block < 0) {
      TyKind rt = comp_ntype(g->c, recv);
      TyKind at = comp_ntype(g->c, argv[0]);
      int ri = (rt == TY_INT || rt == TY_BIGINT), rf = (rt == TY_FLOAT);
      int ai = (at == TY_INT || at == TY_BIGINT), af = (at == TY_FLOAT);
      if ((ri || rf) && (ai || af) && (rf || af) &&
          !cr_user_method_ok(g, name, rt, 1)) {
        g->uses_flt_mod = 1;
        buf_puts(b, "sp_flt_mod((");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ").to_f64, (");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ").to_f64)");
        return 1;
      }
    }
    /* Crystal's String#% is sprintf, and its named references ("%<name>spec" /
       "%{name}") index the hash with a STRING key (formatter.cr: `arg[index]`).
       Ruby's format reads the symbol-keyed hash we emit, so a plain `%` raises
       KeyError on the first name. Rename the keys back to Strings. Restricted to
       a literal format, as on the C side: a computed format hides its references,
       and a positional format needs no rewrite at all. */
    /* A literal format with a %b/%B directive: Ruby's binary conversion (the
       two's-complement negative form, and %B) has no Crystal equivalent, so it
       is pre-rendered (see cr_emit_bin_fmt). A literal-array argument supplies
       one value per directive. */
    if (sp_streq(name, "%") && block < 0 && nt_kind(g->nt, recv) == NK_StringNode) {
      if (argc == 1 && nt_kind(g->nt, argv[0]) == NK_ArrayNode) {
        int an = 0; const int *av = nt_arr(g->nt, argv[0], "elements", &an);
        if (av && an > 0 && cr_emit_bin_fmt(g, id, recv, av, an, b)) return 1;
      } else if (argc == 1 && cr_emit_bin_fmt(g, id, recv, argv, argc, b)) {
        return 1;
      }
    }
    if (sp_streq(name, "%") && nt_kind(g->nt, recv) == NK_StringNode &&
        ty_is_hash(comp_ntype(g->c, argv[0])) &&
        cr_str_has_named_format(nt_str(g->nt, recv, "content"))) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, " % (");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ".transform_keys(&.to_s))");
      return 1;
    }
    /* Ruby's %c directive takes a codepoint (an Integer) or a String whose
       first character is used ("あ" stays あ, "hello" gives "h"); Crystal's
       formatter raises ArgumentError on a String there ("Expected a char or
       integer"). A single statically-String argument to a format whose first
       directive is %c is rewritten to that first character, which is the
       character Ruby uses; an empty String raises in both (an ArgumentError
       in Ruby, an index error in Crystal, and stdout empty either way).
       Multi-argument forms keep their measured shapes. */
    if (sp_streq(name, "%") && nt_kind(g->nt, recv) == NK_StringNode &&
        argc == 1 && comp_ntype(g->c, argv[0]) == TY_STRING &&
        cr_fmt_c_index(nt_str(g->nt, recv, "content")) == 1) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, " % ((");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")[0])");
      return 1;
    }
    /* A `%` whose value is an SpStr or a union that can hold one needs runtime
       conversion (SpStr is not a String for Crystal's formatter). */
    if (sp_streq(name, "%") && argc == 1 && block < 0 &&
        ((recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN) == TY_STRING ||
         (recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN) == TY_STRBUF)) {
      TyKind at = comp_ntype(g->c, argv[0]);
      if (cr_value_is_spstr(g, argv[0]) || cr_value_may_spstr(g, argv[0]) ||
          cr_read_is_spstr_param(g, argv[0]) ||
          at == TY_POLY || at == TY_UNKNOWN || ty_is_array(at)) {
        /* The receiver can be a multi-line `case`/`if` value. Wrapping it in
           parentheses keeps the following comma outside the control
           expression; without them Crystal parses `case ... end, x` as a
           malformed argument list. */
        buf_puts(b, "sp_percent((");
        cr_emit_recv(g, recv, b);
        buf_puts(b, "), ");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ")");
        return 1;
      }
    }
    /* `x == nil` / `x != nil` is the other spelling of "does this read have a
       value", so the left operand is a nil-tolerant position too. */
    int savb = g->nil_ok;
    if ((sp_streq(name, "==") || sp_streq(name, "!=")) &&
        nt_kind(g->nt, argv[0]) == NK_NilNode)
      g->nil_ok = 1;
    /* Ruby's String#+ needs a String operand and raises TypeError for
       everything else. Crystal's String#+ rejects a union/nil/int operand at
       COMPILE time even when the value is a String at run time
       (`"a" + (Int64 | String)`), so those sites go through sp_str_plus (the
       same helper the `+=` path uses), which concatenates a String (or its
       SpStr form) and raises Ruby's TypeError for every other kind. */
    if (sp_streq(name, "+") && argc == 1 && recv >= 0 &&
        comp_ntype(g->c, recv) == TY_STRING &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
        ((comp_ntype(g->c, argv[0]) != TY_STRING &&
          comp_ntype(g->c, argv[0]) != TY_STRBUF) ||
         /* A method call may emit a nilable result (`def own; @own; end` with
            `@own : String?`) even when the analyzer types it String; the
            helper handles both the String and the nil case. */
         nt_kind(g->nt, argv[0]) == NK_CallNode)) {
      g->uses_str_plus = 1;
      buf_puts(b, "sp_str_plus(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    /* `+` on a POLY/UNION receiver: Crystal cannot add a union (`Int64 |
       String`) even when the operand is a plain number; Ruby answers the
       arithmetic on the numeric arm, concatenates on the String arm, and raises
       TypeError otherwise. A program-defined `+` keeps the call path. */
    if (sp_streq(name, "+") && argc == 1 && block < 0 &&
        (comp_ntype(g->c, recv) == TY_POLY || cr_value_emitted_union(g, recv)) &&
        !cr_program_defines_method(g, "+") &&
        /* A boxed read can arrive through a coalesce (`h[k] || 0`), which the
           SpValue operator path already answers; the node test alone misses it. */
        nt_kind(g->nt, recv) != NK_OrNode &&
        !cr_node_is_spvalue(g, recv) && !cr_node_is_spvalue(g, argv[0]) &&
        comp_ntype(g->c, argv[0]) != TY_NIL &&
        !ty_is_array(comp_ntype(g->c, argv[0])) &&
        !ty_is_hash(comp_ntype(g->c, argv[0]))) {
      g->uses_add_any = 1;
      buf_puts(b, "sp_add_any(");
      /* `h.delete("b") do ... end` as either operand: parenthesize so the
         block's `end` does not swallow the following comma. */
      cr_emit_operand(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_operand(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    /* A concrete receiver against a boxed (poly) operand: box the receiver so
       the SpValue operator runs. `Float64#-(SpValue)` does not exist, but
       `SpValue#-(Raw)` does (the operand overloads). A boxed receiver already
       dispatches through those, so it is left as-is.

       The same reasoning applies to a raw-union operand. A method like
       `def less(a, b); a <= b; end` called with mixed types has params typed
       `Int64 | String | ...`, which emits as a Crystal union; `Int64#<=(String)`
       then fails to resolve. Boxing a union operand turns the operator into
       `SpValue#<=`, whose comparator raises ArgumentError on a Ruby-illegal
       pair instead of failing to compile. Both operands are boxed so the
       SpValue/SpValue overload (not the Raw one) is chosen and the boxed
       receiver is never left comparing against a raw union. */
    int recv_box = CR_POLY_LOCALS && cr_is_poly(comp_ntype(g->c, recv));
    int arg_box  = CR_POLY_LOCALS && cr_is_poly(comp_ntype(g->c, argv[0]));
    if (CR_POLY_BOUNDARY && !cr_node_is_spvalue(g, recv) && cr_is_union_param(g, recv))
      recv_box = 1;
    if (CR_POLY_BOUNDARY && !cr_node_is_spvalue(g, argv[0]) && cr_is_union_param(g, argv[0]))
      arg_box = 1;
    /* Only a COMPARISON is boxed. A comparison answers Bool, so nothing escapes
       the operator and no result unbox is needed -- the box is fully local to
       this expression. An arithmetic operator is NOT: its SpValue result would
       escape into the surrounding code, where an Int-typed slot (`Array.new`,
       `while i < n`) or a chained call (`s.size()`) rejects it. Boxing those cost
       three corpus programs with no gain, so they are left to their native union.
       `%` has no SpValue operator at all, which is the same case from the other
       side. This is what `test_poly_equality_mixed_sites` needs: `a <= b` and
       `a == b` on a parameter the call sites widened to a mixed union. */
    int is_cmp = sp_streq(op, "==") || sp_streq(op, "!=") || sp_streq(op, "<") ||
                 sp_streq(op, ">") || sp_streq(op, "<=") || sp_streq(op, ">=");
    if (!is_cmp) { recv_box = 0; arg_box = 0; }
    /* A union/poly side is boxed; the concrete peer is taken by SpValue's operand
       overload (`SpValue#<=(Raw)`). When only the ARG is a union the receiver is
       concrete, so the receiver is boxed instead -- it must be the SpValue for the
       overload to exist at all. */
    if (arg_box && !recv_box) recv_box = 1;
    /* A boxed comparison answers Bool, so the box stays inside this expression:
       nothing about the enclosing code changes type. */
    /* `x == nil` / `nil == x` (and `<=> nil`) is the nil TEST itself: neither
       side may assert its nilable slot. */
    int cmp_nil = (sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "<=>")) &&
                  ((recv >= 0 && nt_kind(g->nt, recv) == NK_NilNode) ||
                   (argv[0] >= 0 && nt_kind(g->nt, argv[0]) == NK_NilNode));
    /* Equality never raises on a nil operand in Ruby (`nil == x` is false, and
       a nil hole in an array is exactly such an operand), so a nilable slot on
       either side is an ordinary value rather than an asserted one. Only the
       ORDERING operators fail on nil, and they keep the assertion. */
    if (sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "==="))
      cmp_nil = 1;
    if (recv_box) {
      buf_puts(b, "sp_box(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
    } else if (cmp_nil) {
      cr_emit_operand(g, recv, b);
    } else {
      cr_emit_operand_nn(g, recv, b);
    }
    g->nil_ok = savb;
    buf_printf(b, " %s ", op);
    if (arg_box) {
      buf_puts(b, "sp_box(");
      cr_emit_recv(g, argv[0], b);
      buf_puts(b, ")");
    } else if (cmp_nil) {
      cr_emit_operand(g, argv[0], b);
    } else {
      cr_emit_operand_nn(g, argv[0], b);
    }
    return 1;
  }
  return 0;
}

/* A call on a widened (poly) receiver, and the boxed push into a widened
   array: nil?, the sp_send dynamic dispatch with its unbox, and the boxing
   push. Returns 1 when it emitted the call. */
static int cr_emit_poly_call(CrGen *g, const CrCall *c, Buf *b) {
  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  /* A pinned-container holder is a NAKED Array(SpValue) / Hash(...) local, not
     an SpValue: its own methods (size, empty?, min, max, nil?, ...) answer
     through Crystal's real forms, and its pushes/[]=/[] go through the box arms
     below. The SpValue dispatch seam must not claim calls on it -- emitting
     `m.sp_send("<<", ...)` on a raw container is a build error, not a dispatch. */
  int container_holder = 0;
  if (CR_POLY_CONTAINERS && recv >= 0)
    container_holder = cr_recv_pin_kind(g, recv) != 0;
  /* Crystal's `nil?` is a pseudo-method that cannot be redefined, so a widened
     value answers through the runtime's sp_nil? instead. A boxed global is an
     SpValue even when its analyzer kind is a concrete nil/unknown, so it needs
     the runtime test too (`SpValue#nil?` is Object#nil? and answers false). */
  int boxed_recv = (cr_recv_boxed(g, recv) && !container_holder) ||
                   cr_recv_boxed_global(g, recv);
  /* Ruby's Object#object_id is universal and the SpValue dispatch seam has no
     arm for it: unwrap the box here (an SpStr answers its own handle). */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "object_id") &&
      (boxed_recv || cr_node_is_spvalue(g, recv))) {
    g->uses_object_id = 1;
    g->uses_object_id_boxed = 1;
    buf_puts(b, "sp_object_id_boxed(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  if ((CR_POLY_DISPATCH || boxed_recv) && recv >= 0 && argc == 0 &&
      sp_streq(name, "nil?") &&
      (cr_is_poly(comp_ntype(g->c, recv)) || cr_recv_boxed_global(g, recv))) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".sp_nil?");
    return 1;
  }

  /* `x << y` on a boxed value: `sp_scalar_send` answers it for a plain String
     (out of place -- Crystal's String is immutable), but an SpStr read back out
     of a container has no arm at all and raised. Ruby's String#<< mutates, and
     a mutable buffer shared through a container must observe the append, so the
     SpStr arm appends IN PLACE. The String arm is delegated unchanged. */
  if ((CR_POLY_DISPATCH || (cr_recv_boxed(g, recv) && !container_holder)) &&
      recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "<<") &&
      !container_holder && !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_boxed_shovel = 1;
    TyKind nt = comp_ntype(g->c, id);
    if (nt == TY_INT)         buf_puts(b, "sp_unbox_i(");
    else if (nt == TY_FLOAT)  buf_puts(b, "sp_unbox_f(");
    else if (nt == TY_STRING) buf_puts(b, "sp_unbox_s(");
    else if (nt == TY_BOOL)   buf_puts(b, "sp_unbox_b(");
    buf_puts(b, "sp_shovel_boxed(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_boxed(g, argv[0], b);
    buf_puts(b, ")");
    if (nt == TY_INT || nt == TY_FLOAT || nt == TY_STRING || nt == TY_BOOL)
      buf_puts(b, ")");
    return 1;
  }

  /* Ruby's `x.class` on a boxed value: the runtime name shim answers it. The
     dispatch seam has no "class" arm (SpBox knows no such method), so
     `x.class.to_s` on a boxed element raised where the class-render arm already
     answered the `p`-position spelling. The wrapper unboxes the box (and keeps a
     boxed scalar's own name) because SpClassName's renderer sees SpBox otherwise. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "class") &&
      (cr_recv_boxed(g, recv) || cr_recv_boxed_global(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_class_of_boxed = 1;
    buf_puts(b, "sp_class_of_boxed(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }

  /* A call on a widened receiver: the run-time value's own kind decides what
     answers, so it goes through the boxed dispatch. This is the seam that lets
     `x.m` work when x is a poly slot -- an Integer, a String, an Array, a user
     object -- which before was refused. `!` and the operators have their own
     SpValue forms and are handled above. `call` is the block/proc protocol,
     answered by SpValue#call. */
  if ((CR_POLY_DISPATCH || (cr_recv_boxed(g, recv) && !container_holder)) && recv >= 0 &&
      !container_holder && !cr_user_method_ok(g, name, TY_POLY, 0) &&
      !sp_streq(name, "!") && !sp_streq(name, "[]") && !sp_streq(name, "[]=") &&
      !cr_is_binop(name) && !sp_streq(name, "-@") && !sp_streq(name, "+@")) {
    if (block >= 0) {
      cr_mark_unsupported(g, id, "a block passed to a call on a widened (poly) receiver");
      buf_puts(b, "nil");
      return 1;
    }
    /* The result comes back boxed; unbox it to the type this call site expects
       (the node's inferred type) so it flows into concrete code unchanged.
       A node the inference left poly keeps the SpValue. */
    TyKind nt = comp_ntype(g->c, id);
    const char *unbox = sp_streq(name, "call") ? "sp_unbox_call" : "sp_unbox";
    if (nt == TY_INT)         buf_puts(b, "sp_unbox_i(");
    else if (nt == TY_FLOAT)  buf_puts(b, "sp_unbox_f(");
    else if (nt == TY_STRING) buf_puts(b, "sp_unbox_s(");
    else if (nt == TY_BOOL)   buf_puts(b, "sp_unbox_b(");
    (void)unbox;
    if (sp_streq(name, "call")) { cr_emit_recv(g, recv, b); buf_puts(b, ".call("); }
    else { cr_emit_recv(g, recv, b); buf_printf(b, ".sp_send(\"%s\", ", name); }
    /* Crystal cannot infer an empty literal's element type, so the no-argument
       case names it (`[] of SpValue`); a non-empty literal types itself. */
    if (argc == 0) {
      buf_puts(b, "[] of SpValue");
    } else {
      buf_puts(b, "[");
      cr_emit_boxed_args(g, argv, argc, b);
      buf_puts(b, "]");
    }
    buf_puts(b, ")");
    if (nt == TY_INT || nt == TY_FLOAT || nt == TY_STRING || nt == TY_BOOL) buf_puts(b, ")");
    return 1;
  }

  /* Finite Array#cycle(n): a blockless call materializes the repeated
     sequence into the Enumerator wrapper; the block form iterates n rounds and
     answers nil, as Ruby's cycle does. An endless cycle(nil) stays refused. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "cycle") &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    if (block >= 0) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".cycle(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").each");
      cr_emit_block(b, g, block, 0, recv, "cycle");
      return 1;
    } else {
      buf_puts(b, "Enumerator.new(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".cycle(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").to_a)");
      return 1;
    }
  }

  /* Slice-family and combinatorial enumerators. Array receivers only. */
  if (recv >= 0 && ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    if ((sp_streq(name, "slice_before") || sp_streq(name, "slice_after")) &&
        argc == 1) {
      buf_printf(b, "sp_%s(", name);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      if (block >= 0) {
        buf_puts(b, ".each");
        cr_emit_block(b, g, block, 0, recv, name);
      }
      return 1;
    }
    if (sp_streq(name, "each_entry") && argc == 0) {
      if (block >= 0) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".tap { |r| r.each");
        cr_emit_block(b, g, block, 0, recv, "each");
        buf_puts(b, " }");
      } else {
        buf_puts(b, "Enumerator.new(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".to_a)");
      }
      return 1;
    }
    if (sp_streq(name, "repeated_permutation") && argc == 1) {
      if (block >= 0) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".repeated_permutations(");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ").each");
        cr_emit_block(b, g, block, 0, recv, name);
      } else {
        buf_puts(b, "Enumerator.new(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".repeated_permutations(");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ").to_a)");
      }
      return 1;
    }
  }

  /* Blockless each_with_index/each_index answer a materialized external
     Enumerator over [element, index] Arrays (or the indices themselves). */
  if (recv >= 0 && block < 0 && argc == 0 &&
      (sp_streq(name, "each_with_index") || sp_streq(name, "each_index")) &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "Enumerator.new(");
    cr_emit_recv(g, recv, b);
    if (sp_streq(name, "each_index")) {
      buf_puts(b, ".each_index.to_a)");
    } else {
      buf_puts(b, ".each_with_index.map { |pair| [pair[0], pair[1].to_i64] }.to_a)");
    }
    return 1;
  }

  /* Blockless each_slice/each_cons answer a materialized first-class
     Enumerator in Ruby; Crystal's iterators have no next/peek/rewind surface.
     Build the wrapper around the eager window array. */
  if (recv >= 0 && block < 0 && argc == 1 &&
      (sp_streq(name, "each_slice") || sp_streq(name, "each_cons")) &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_printf(b, "sp_%s_enum(",
               sp_streq(name, "each_slice") ? "each_slice" : "each_cons");
    /* A receiver ending in a block (`xs.sort_by { ... }.each_slice(2)`) must
       be parenthesized before the following comma. */
    buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, "), ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's `flatten!` in STATEMENT position on a local: Crystal has `flatten`
     only, so mutate the local in place. The statement's value is discarded, so
     Ruby's nil return (when nothing changed) is not observable here; a value
     position keeps the raw call and its honest BUILDFAIL. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "flatten!") &&
      !g->tail_value && nt_kind(g->nt, recv) == NK_LocalVariableReadNode &&
      (ty_is_array(comp_ntype(g->c, recv)) || ty_is_obj_array(comp_ntype(g->c, recv))) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    const char *fl = nt_str(g->nt, recv, "name");
    buf_printf(b, "(%s = %s.flatten)", cr_local(fl), cr_local(fl));
    return 1;
  }
  /* map!/collect! on a pinned Array(SpValue): the block's result must be BOXED
     before it is stored back into the widened slot. */
  if (recv >= 0 && block >= 0 && argc == 0 &&
      (sp_streq(name, "map!") || sp_streq(name, "collect!")) &&
      cr_recv_pin_kind(g, recv) == 1 &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    g->uses_map_bang = 1;
    /* The block reads the receiver's ORIGINAL element type: the declaration was
       widened to Array(SpValue) for a foreign block answer, so an element read
       is an SpValue and the block's own uses (`s.size`) need the concrete type
       back. The analyzer's array type still names it, so a scalar element kind
       takes the typed fold, which unboxes before yielding and boxes the
       answer. An element kind with no unbox helper keeps the plain fold. */
    const char *suf = NULL;
    Buf el; memset(&el, 0, sizeof el);
    const char *lrn = nt_kind(g->nt, recv) == NK_LocalVariableReadNode
                          ? nt_str(g->nt, recv, "name") : NULL;
    int got = lrn && cr_literal_local_elem(g, lrn, recv, &el);
    if (!got) got = cr_array_elem_type(g, comp_ntype(g->c, recv), &el);
    if (got) {
      if (sp_streq(el.p, "Int64")) { suf = "i"; g->map_bang_mask |= 1; }
      else if (sp_streq(el.p, "String")) { suf = "s"; g->map_bang_mask |= 2; }
      else if (sp_streq(el.p, "Float64")) { suf = "f"; g->map_bang_mask |= 4; }
    }
    free(el.p);
    if (suf) buf_printf(b, "sp_map_bang_boxed_%s(", suf);
    else buf_puts(b, "sp_map_bang_boxed(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }
  /* Ruby's Array#delete(obj) { block } answers the block when obj is not found;
     Crystal's `delete` takes no block. */
  if (recv >= 0 && block >= 0 && argc == 1 && sp_streq(name, "delete") &&
      (ty_is_array(comp_ntype(g->c, recv)) || ty_is_obj_array(comp_ntype(g->c, recv)) ||
       cr_recv_pin_kind(g, recv) == 1) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    g->uses_arr_delete = 1;
    buf_puts(b, "sp_arr_delete(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }
  /* A LITERAL `reduce(:op)` over a BOXED array: the native fold adds an SpValue
     element to the concrete seed (`Int64#+` with an SpValue), which does not
     compile; the runtime operator dispatch performs Ruby's addition. Concrete
     arrays keep their native fold. */
  if (CR_POLY_CONTAINERS && recv >= 0 && block < 0 &&
      (sp_streq(name, "reduce") || sp_streq(name, "inject")) &&
      (argc == 1 || argc == 2) &&
      nt_kind(g->nt, argv[argc - 1]) == NK_SymbolNode &&
      ((cr_recv_pin_kind(g, recv) == 1 && argc == 2) ||
       (cr_empty_literal_kind(g, recv) == 1 && argc == 1) ||
       comp_ntype(g->c, recv) == TY_RANGE || comp_ntype(g->c, recv) == TY_FLOAT_RANGE) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    int rrng2 = comp_ntype(g->c, recv) == TY_RANGE ||
                comp_ntype(g->c, recv) == TY_FLOAT_RANGE;
    buf_puts(b, "sp_reduce_sym(");
    cr_emit_recv(g, recv, b);
    if (rrng2) buf_puts(b, ".to_a");
    if (argc == 2) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
    }
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[argc - 1], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's reduce/inject with an operator that is not a literal: a Symbol or a
     String names the operator, anything else raises TypeError ("5 is not a
     symbol nor a string"). Fold through runtime operator dispatch. Literal
     `reduce(:+)` keeps its native path, so only the dynamic shape changes. */
  if (CR_POLY_CONTAINERS && recv >= 0 && block < 0 &&
      (sp_streq(name, "reduce") || sp_streq(name, "inject")) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
      !ty_is_hash(comp_ntype(g->c, recv)) &&
      (ty_is_array(comp_ntype(g->c, recv)) ||
       ty_is_obj_array(comp_ntype(g->c, recv)) ||
       comp_ntype(g->c, recv) == TY_STR_ARRAY ||
       cr_recv_pin_kind(g, recv) == 1 ||
       comp_ntype(g->c, recv) == TY_POLY_ARRAY ||
       comp_ntype(g->c, recv) == TY_POLY ||
       comp_ntype(g->c, recv) == TY_UNKNOWN) &&
      ((argc == 1 && nt_kind(g->nt, argv[0]) != NK_SymbolNode) ||
       (argc == 2 && nt_kind(g->nt, argv[1]) != NK_SymbolNode))) {
    g->uses_reduce_op = 1;
    buf_puts(b, "sp_reduce_op(");
    cr_emit_recv(g, recv, b);
    if (argc == 2) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
    }
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[argc - 1], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A concat into a pinned Array(SpValue) boxes each source element. The
     source can be a concrete array of a different element type; Crystal's
     native concat then tries to copy Pointer(Int64) into Pointer(SpValue). */
  if (CR_POLY_CONTAINERS && recv >= 0 && argc == 1 && block < 0 &&
      sp_streq(name, "concat") && cr_recv_pin_kind(g, recv) == 1 &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_concat_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A push whose receiver is a CONTAINER-ELEMENT read (`a[0] << x`,
     `h[k] << x`) can be an Array(SpValue) even though no pin names the read
     expression: the element type came from an `Array.new(n, [])` fill or a
     hash literal with empty-array values. The runtime helper boxes only for
     the Array(SpValue) case; a concrete Array(T) takes the generic overload
     and keeps its element type. */
  if (CR_POLY_CONTAINERS && recv >= 0 && argc == 1 && block < 0 &&
      sp_streq(name, "<<") &&
      (ty_is_array(comp_ntype(g->c, recv)) ||
       comp_ntype(g->c, recv) == TY_POLY) &&
      nt_kind(g->nt, recv) == NK_CallNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "", "[]") &&
      comp_ntype(g->c, argv[0]) != TY_STRING &&
      comp_ntype(g->c, argv[0]) != TY_STRBUF &&
      !cr_value_is_spstr(g, argv[0]) && !cr_value_may_spstr(g, argv[0]) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_shovel_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A widened array's elements are SpValue, so a push into it boxes. This is
     the `a = []` then `a << 1; a << "x"` shape, where the empty-literal pin
     made `a` an Array(SpValue); the element is boxed on the way in. Only the
     push names are handled -- an index write (`a[i] = x`) and a
     symbol/string-keyed hash write are left to the general path, because a
     receiver that reads back as TY_POLY_ARRAY / TY_SYM_POLY_HASH need not have
     been pinned to the boxed form, and boxing a concrete container's write is
     the read/write coupling that P22 (read-side unboxing) resolves. */
  if (CR_POLY_CONTAINERS && recv >= 0 &&
      (sp_streq(name, "<<") || sp_streq(name, "push") ||
       sp_streq(name, "unshift") || sp_streq(name, "prepend"))) {
    /* Box only when the receiver IS the boxed carrier -- a registered local or
       ivar pin, a constant whose initializer emitted Array(SpValue) (see
       cr_recv_pin_kind), or an EMPTY literal whose spelling is the boxed
       Array(SpValue).new (the analyzer left it untyped). A concrete array
       (including one the analyzer calls TY_POLY_ARRAY before object-array
       narrowing) keeps its own element type and must not receive a boxed
       value. Ruby's `prepend` is `unshift`. */
    int box_push = cr_recv_pin_kind(g, recv) == 1;
    if (!box_push && nt_kind(g->nt, recv) == NK_ArrayNode) {
      int en = 0;
      nt_arr(g->nt, recv, "elements", &en);
      Buf probe; memset(&probe, 0, sizeof probe);
      int concrete = cr_map_type(g, comp_ntype(g->c, recv), &probe);
      free(probe.p);
      if (en == 0 && !concrete) box_push = 1;
    }
    if (box_push) {
      const char *bm = sp_streq(name, "prepend") ? "unshift" : name;
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".%s(", bm);
      cr_emit_boxed_args(g, argv, argc, b);
      buf_puts(b, ")");
      return 1;
    }
    /* A POLY-ARRAY receiver that no pin names (a parameter whose default is
       `[]`, an ivar, a rescue union, a read-back element) may still be emitted
       as `Array(SpValue)`, and then the element needs boxing. The static type
       cannot say which concrete array Crystal inferred, so dispatch in the
       runtime: the `Array(SpValue)` overload boxes, the generic one keeps a
       concrete element type. */
    TyKind pt = comp_ntype(g->c, recv);
    /* `<<` is shared with String#<<, so a POLY receiver needs the argument to
       tell them apart: a String-ish argument keeps the existing string path
       (`rows[i] << "!"`), any other element type takes the array store. */
    int poly_arrayish = (pt == TY_POLY || cr_is_poly(pt)) && argc == 1 &&
        comp_ntype(g->c, argv[0]) != TY_STRING &&
        comp_ntype(g->c, argv[0]) != TY_STRBUF &&
        !cr_value_is_spstr(g, argv[0]) && !cr_value_may_spstr(g, argv[0]);
    int append_name = sp_streq(name, "<<") || sp_streq(name, "push");
    /* A container-element read (`rows[i] << "!"`) is the String#<< shape unless
       the argument is a non-string element: the arm above already owns it, and
       an `Array(SpStr)` element has no boxing to do. */
    int strish_arg = argc == 1 &&
        (comp_ntype(g->c, argv[0]) == TY_STRING ||
         comp_ntype(g->c, argv[0]) == TY_STRBUF ||
         cr_value_is_spstr(g, argv[0]) || cr_value_may_spstr(g, argv[0]));
    const char *rnm = nt_kind(g->nt, recv) == NK_CallNode
                          ? nt_str(g->nt, recv, "name") : NULL;
    int elem_read = rnm && sp_streq(rnm, "[]");
    if (append_name && !(elem_read && strish_arg) &&
        (pt == TY_POLY_ARRAY || poly_arrayish ||
         cr_value_emitted_union(g, recv))) {
      g->uses_store_any = 1;
      /* `sp_store_any` answers Nil; Ruby's push/`<<` answer the receiver, so
         `b = a.push(x)` must be the array. `tap` evaluates the receiver once and
         answers it, and each argument is stored in order. */
      char tz1[32];
      snprintf(tz1, sizeof tz1, "__spz%d", g->tmp_seq++);
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".tap { |%s| ", tz1);
      for (int i = 0; i < argc; i++) {
        buf_printf(b, "sp_store_any(%s, ", tz1);
        cr_emit_expr(g, argv[i], b);
        buf_puts(b, "); ");
      }
      buf_puts(b, " }");
      return 1;
    }
  }

  /* `Array#insert(index, obj)` stores obj itself; on a boxed carrier the store
     needs the same boxing as a push, and `insert` is not one of the names the
     push arm above covers. A container-element read with a string-ish argument
     is the String/SpStr shape (`rows[i].insert(1, ".")`), answered by the
     container's own mutator, so it is left alone. */
  if (CR_POLY_CONTAINERS && recv >= 0 && argc == 2 && block < 0 &&
      sp_streq(name, "insert") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind yt = comp_ntype(g->c, argv[1]);
    int strish = yt == TY_STRING || yt == TY_STRBUF ||
                 cr_value_is_spstr(g, argv[1]) || cr_value_may_spstr(g, argv[1]);
    const char *rnm = nt_kind(g->nt, recv) == NK_CallNode
                          ? nt_str(g->nt, recv, "name") : NULL;
    int elem_read = rnm && sp_streq(rnm, "[]");
    TyKind it = comp_ntype(g->c, recv);
    int poly_ins = (it == TY_POLY || cr_is_poly(it)) && !strish;
    if (!(elem_read && strish) &&
        (cr_recv_pin_kind(g, recv) == 1 || it == TY_POLY_ARRAY || poly_ins ||
         cr_value_emitted_union(g, recv))) {
      g->uses_store_any = 1;
      buf_puts(b, "sp_store_insert_any(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
      return 1;
    }
  }

  /* Ruby's pop/shift/first/last answer nil on an empty container; Crystal's
     raise instead (Array#pop, Array#first). The helper takes the receiver as an
     argument, so it is evaluated exactly once, and returns the boxed SpValue --
     whose rendering and Ruby-shape arithmetic the runtime guarantees. first/last
     take the nil-answering `?` forms directly (evaluated once, no mutation).
     max/min need no rewrite: Crystal's Enumerable answers nil on empty, same as
     Ruby. */
  if (CR_POLY_CONTAINERS && recv >= 0 && argc == 0 && ty_is_array(comp_ntype(g->c, recv)) &&
      (sp_streq(name, "pop") || sp_streq(name, "shift") ||
       sp_streq(name, "first") || sp_streq(name, "last") ||
       ((sp_streq(name, "min") || sp_streq(name, "max")) && block < 0))) {
    if (sp_streq(name, "first") || sp_streq(name, "last")) {
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".%s?", name);
      return 1;
    }
    /* A CONCRETE, NON-EMPTY typed array takes the `T?` helper: Ruby's pop/shift
       answer nil on empty, Crystal's `pop?`/`shift?` say exactly that, and the
       result keeps the element type. An EMPTY literal has no element type to
       infer (`[] of ?`), and a widened/boxed carrier keeps the unconditional
       SpValue helper. */
    int empty_lit = 0;
    if (nt_kind(g->nt, recv) == NK_ArrayNode) {
      int en0 = 0;
      nt_arr(g->nt, recv, "elements", &en0);
      empty_lit = (en0 == 0);
    }
    Buf at2; memset(&at2, 0, sizeof at2);
    int concrete2 = !empty_lit && cr_map_type(g, comp_ntype(g->c, recv), &at2) &&
                    at2.p && strncmp(at2.p, "Array(", 6) == 0 &&
                    !strstr(at2.p, "SpValue");
    free(at2.p);
    /* Only pop/shift take the `T?` helper: the arm also covers min/max, whose
       `sp_arr_max`/`sp_arr_min` have no `2` form. */
    int pops = sp_streq(name, "pop") || sp_streq(name, "shift");
    if (concrete2 && pops) {
      g->uses_arr_pop2 = 1;
      buf_printf(b, "sp_arr_%s2(", name);
    } else {
      buf_printf(b, "sp_arr_%s(", name);
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's min/max take a COMPARATOR block (a <=> answer: -1/0/1); Crystal's
     min/max take no block at all, and the arm above would silently drop it (the
     answer then came from the default ordering -- measured on
     test_sort_min_max_block_comparator). Fold with the runtime helper, which
     answers the boxed element (nil on empty), the same shape sp_arr_min/max do. */
  if (recv >= 0 && block >= 0 && argc == 0 &&
      (sp_streq(name, "min") || sp_streq(name, "max")) &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    g->uses_min_cmp = 1;
    buf_printf(b, "sp_%s_cmp(", name);
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }
  return 0;
}

/* Kernel call forms with no Crystal equivalent: bare `raise` (re-raise),
   `raise Cls, msg`, `raise Cls`, `exit(true/false)`, and blockless `loop`.
   Returns 1 when it emitted the call. */
static int cr_emit_kernel_call(CrGen *g, const CrCall *c, Buf *b) {
  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  /* Ruby's bare `raise` re-raises `$!`. Crystal has no `$!`: inside a rescue
     block the current exception is the clause's bound name, and re-raising means
     `raise e`. Outside any clause there is nothing to re-raise, and Ruby would
     be raising RuntimeError from nil, so refuse rather than emit a no-arg
     `raise` that fails to compile ("wrong number of arguments, expected 1"). */
  if (recv < 0 && sp_streq(name, "raise") && argc == 0) {
    if (g->rescue_var) { buf_printf(b, "raise(%s)", g->rescue_var); return 1; }
    cr_mark_unsupported(g, id, "a bare `raise` outside a rescue clause "
                                "(Crystal re-raises with `raise e`)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's `raise Class, message` builds and raises the exception in one step;
     Crystal's `raise` takes a single value, so the message has to become the
     constructor argument. Emitting the two-argument call straight through
     produces a valid-looking file that fails with "wrong number of arguments
     for 'raise' (given 2, expected 1)" -- and since `raise` is how most rescue
     clauses get exercised, that would hide the rescue translation's own bugs
     behind a raise bug. */
  if (recv < 0 && sp_streq(name, "raise") && argc == 2) {
    int cls = cr_peek(g, argv[0]);
    /* Only a class reference becomes `Klass.new(msg)`; `raise obj` and
       `raise SomeFactory.call` already pass a value, and `raise SomeClass`
       with no message stays a plain one-argument raise. */
    if (cls >= 0 && (nt_kind(g->nt, cls) == NK_ConstantReadNode ||
                     nt_kind(g->nt, cls) == NK_ConstantPathNode)) {
      const char *nm = cr_exception_operand(g, cls);
      const char *cn = nm ? cr_exception_name(g, nm) : NULL;
      if (cn && *cn) {
        buf_printf(b, "raise(%s.new(", cn);
        cr_emit_expr(g, argv[1], b);
        buf_puts(b, "))");
        return 1;
      }
    }
    /* A class with no Crystal equivalent cannot be constructed; refuse it here
       rather than emitting an undefined constant, and name the class. */
    if (cls >= 0 && (nt_kind(g->nt, cls) == NK_ConstantReadNode ||
                     nt_kind(g->nt, cls) == NK_ConstantPathNode)) {
      const char *nm = cr_exception_operand(g, cls);
      char why[300];
      snprintf(why, sizeof why,
               "the exception class '%s' has no Crystal equivalent: "
               CR_NO_CRYSTAL_EXC, nm ? nm : "?");
      cr_mark_unsupported(g, cls, why);
    }
  }

  /* Ruby's `raise SomeError` with no message raises a new instance of the
     class; Crystal's `raise` needs the instance, so a bare exception-class
     constant becomes `raise(Cls.new)`. A non-class argument (`raise obj`) is
     left alone. */
  if (recv < 0 && sp_streq(name, "raise") && argc == 1) {
    int cls = cr_peek(g, argv[0]);
    if (cls >= 0 && (nt_kind(g->nt, cls) == NK_ConstantReadNode ||
                     nt_kind(g->nt, cls) == NK_ConstantPathNode)) {
      const char *nm = cr_exception_operand(g, cls);
      const char *cn = nm ? cr_exception_name(g, nm) : NULL;
      if (cn && *cn) { buf_printf(b, "raise(%s.new)", cn); return 1; }
    }
    /* Ruby's `raise "message"` raises a RuntimeError; Crystal's raise(String)
       raises a bare Exception. Emitting the String straight through makes
       `rescue RuntimeError` miss the raise and `$!.class` render Exception
       where CRuby renders RuntimeError. A String ARGUMENT is always the
       message, so build the RuntimeError explicitly. */
    if (cls >= 0 && (nt_kind(g->nt, cls) == NK_StringNode ||
                     nt_kind(g->nt, cls) == NK_InterpolatedStringNode)) {
      buf_puts(b, "raise(RuntimeError.new(");
      cr_emit_expr(g, cls, b);
      buf_puts(b, "))");
      return 1;
    }
  }

  /* Ruby's exit(true/false) maps success/failure to a status code; Crystal's
     exit takes an Int or a Process::Status, not a Bool. */
  if (recv < 0 && sp_streq(name, "exit") && argc == 1 &&
      (nt_kind(g->nt, argv[0]) == NK_TrueNode || nt_kind(g->nt, argv[0]) == NK_FalseNode)) {
    buf_printf(b, "exit(%d)", nt_kind(g->nt, argv[0]) == NK_TrueNode ? 0 : 1);
    return 1;
  }

  /* A blockless Kernel#loop is an infinite Enumerator (yielding nil) in Ruby;
     Crystal's loop requires a block and has no equivalent enumerator. */
  if (recv < 0 && sp_streq(name, "loop") && block < 0) {
    cr_mark_unsupported(g, id, "a blockless `loop` (an infinite Enumerator in Ruby "
                              "with no Crystal form)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's `loop` runs until the block raises StopIteration, which it catches and
     turns into loop's own value: `loop { e.next }` ends when the Enumerator runs
     out. Crystal has no StopIteration -- Iterator#next answers a Stop value, so
     the same source never terminates. Refuse the shape instead of emitting a
     hang. `e.next` outside a loop is left alone: there nothing observes the
     raise, and a bounded walk translates exactly. */
  if (recv < 0 && sp_streq(name, "loop") && block >= 0 && cr_subtree_calls_next(g, block)) {
    cr_mark_unsupportedf(g, id, "`loop` around an `Enumerator#next` (Ruby's loop catches the "
                           "StopIteration and answers its result; Crystal's iterator never "
                           "raises, so the emitted loop never ends)");
    buf_puts(b, "nil");
    return 1;
  }
  return 0;
}

/* Does the subtree rooted at `id` contain a node of kind `k`? A generic
   structural walk: ref fields and array-field elements are the children. */
static int cr_subtree_has_kind(CrGen *g, int id, NodeKind k) {
  if (id < 0) return 0;
  if (nt_kind(g->nt, id) == k) return 1;
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    if (cr_subtree_has_kind(g, nt_ref_at(g->nt, id, i), k)) return 1;
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (cr_subtree_has_kind(g, a[j], k)) return 1;
  }
  return 0;
}

/* True when the subtree contains a zero-argument `next` call. Ruby's
   `Enumerator#next` raises StopIteration at the end of the sequence; Crystal's
   iterator answers a Stop value instead, so any shape that relies on the raise
   (the one above all: `loop { e.next }`) cannot be translated. Same walk. */
static int cr_subtree_calls_next(CrGen *g, int id) {
  if (id < 0) return 0;
  if (nt_kind(g->nt, id) == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    int args = nt_ref(g->nt, id, "arguments");
    int n = 0;
    if (nm && sp_streq(nm, "next") && (args < 0 || !nt_arr(g->nt, args, "arguments", &n) || n == 0))
      return 1;
  }
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    if (cr_subtree_calls_next(g, nt_ref_at(g->nt, id, i))) return 1;
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (cr_subtree_calls_next(g, a[j])) return 1;
  }
  return 0;
}

/* A subtree that READS block_given? -- the marker that the def branches on a
   block the caller may or may not have passed. */
static int cr_subtree_reads_block_given(CrGen *g, int id, int depth) {
  if (id < 0 || depth > 400) return 0;
  if (nt_kind(g->nt, id) == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    if (nm && sp_streq(nm, "block_given?")) return 1;
  }
  for (int i = 0; i < nt_num_refs(g->nt, id); i++)
    if (cr_subtree_reads_block_given(g, nt_ref_at(g->nt, id, i), depth + 1)) return 1;
  for (int i = 0; i < nt_num_arrs(g->nt, id); i++) {
    int n = 0; const int *a = nt_arr_at(g->nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (cr_subtree_reads_block_given(g, a[j], depth + 1)) return 1;
  }
  return 0;
}

/* Ruby's element iterators answer the receiver from a block call; Crystal's
   answer nil. `each_with_object` (the memo) and `cycle` (nil) are not here, and
   `step` is owned by the Numeric#step rewrite. */
static int cr_iter_returns_self(const char *n) {
  return sp_streq(n, "each") || sp_streq(n, "each_with_index") ||
         sp_streq(n, "each_slice") || sp_streq(n, "each_cons") ||
         sp_streq(n, "each_entry") || sp_streq(n, "each_index") ||
         sp_streq(n, "each_char") || sp_streq(n, "each_byte") ||
         sp_streq(n, "each_line") || sp_streq(n, "each_key") ||
         sp_streq(n, "each_value") || sp_streq(n, "each_pair") ||
         sp_streq(n, "reverse_each") || sp_streq(n, "upto") ||
         sp_streq(n, "downto") || sp_streq(n, "times") || sp_streq(n, "step");
}

/* A self-returning iterator whose value is used: wrap it as
   `recv.tap { |r| r.m(args) { blk } }`, which answers the receiver after one
   evaluation of it. A `break` in the block makes the iterator answer the break
   value (nil or the value) in BOTH languages, so such a call is left alone.
   Returns 1 when it emitted the call. */
static int cr_emit_self_return_wrap(CrGen *g, const CrCall *c, Buf *b) {
  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  if (g->cur_ctx.value == 0 || recv < 0 || block < 0) return 0;
  if (!cr_iter_returns_self(name)) return 0;
  TyKind rt = comp_ntype(g->c, recv);
  /* Only a receiver emitted verbatim (an Array or Hash): a Range or String
     receiver is rewritten to a materialized Array by the emitter, so `tap`
     would answer the Array rather than Ruby's receiver. `step` on a Range is
     the exception -- the emitter keeps the Range, so `tap` answers it. The
     Integer iterators (`times`/`upto`/`downto`) are emitted on the receiver
     verbatim too, so `tap` answers the same Integer Ruby does. */
  int range_step = (rt == TY_RANGE || rt == TY_STR_RANGE) && sp_streq(name, "step");
  /* A Range receiver that stayed a Range (the analyzer's native path for the
     endless/endpoint-safe walks) answers the same iterators Crystal's Range
     does, so `tap` answers the Range exactly as Ruby does. */
  int range_iter = (rt == TY_RANGE || rt == TY_STR_RANGE || rt == TY_FLOAT_RANGE) &&
                   cr_iter_returns_self(name);
  int int_iter = (rt == TY_INT || rt == TY_BIGINT) &&
                 (sp_streq(name, "downto") || sp_streq(name, "upto") ||
                  sp_streq(name, "times"));
  int str_line = rt == TY_STRING && sp_streq(name, "each_line");
  /* A receiver this pass pinned to a boxed container, or a bare/conditional
     empty literal, spells a NAKED Array(SpValue)/Hash(...) even when its
     analyzer type is not a concrete array (`true && []` types as a poly
     union): `tap` is the container's, so the wrap still applies. */
  int naked_cont = cr_receiver_is_pinned(g, recv) ||
                   cr_empty_literal_kind(g, recv) != 0 ||
                   cr_cond_empty_literal_kind(g, recv) != 0;
  if (!ty_is_array(rt) && !ty_is_hash(rt) && !naked_cont &&
      !range_step && !range_iter && !int_iter && !str_line)
    return 0;
  /* A poly receiver is normally skipped: its spelling may be a BOXED SpValue,
     on which `tap` is not the container's. A pinned container or a bare empty
     literal, though, spells a NAKED Array(SpValue)/Hash(...) -- `r = []; r.each
     { }` used as a value -- and there `tap` answers the container exactly as
     Ruby's `each` does. */
  if (cr_is_poly(rt) && !naked_cont) return 0;
  if (cr_user_method_ok(g, name, rt, 0)) return 0;
  if (nt_safe_nav(g->nt, id)) return 0;       /* safe-nav has its own path */
  if (cr_subtree_has_kind(g, block, NK_BreakNode)) return 0;
  /* The analyzer rewrites a block iterator on a Range or Hash to
     `recv.to_a.<iter>`, but Ruby's answer is the RECEIVER, and Crystal's Range
     and Hash answer the same window iterators directly (the element shape is
     the same Array-of-windows either way). Tap the INNER receiver: tapping the
     materialized array answers the Array, which is the divergence. The block is
     still typed from `recv`, the materialized array. */
  int tap_recv = recv;
  if (nt_kind(g->nt, recv) == NK_CallNode) {
    const char *tn = nt_str(g->nt, recv, "name");
    if (tn && sp_streq(tn, "to_a")) {
      int na = 0;
      call_args(g->nt, recv, &na);
      int inner = nt_ref(g->nt, recv, "receiver");
      TyKind it = inner >= 0 ? comp_ntype(g->c, inner) : TY_UNKNOWN;
      if (na == 0 && nt_ref(g->nt, recv, "block") < 0 && inner >= 0 &&
          nt_int(g->nt, recv, "made_to_a", 0) &&
          (it == TY_RANGE || it == TY_FLOAT_RANGE || it == TY_STR_RANGE ||
           ty_is_hash(it)))
        tap_recv = inner;
    }
  }
  const char *mname = cr_translate_name(g, id, recv, name);
  char tmp[48];
  snprintf(tmp, sizeof tmp, "__cr_ret%d", g->tmp_seq++);
  cr_emit_recv(g, tap_recv, b);
  buf_printf(b, ".tap { |%s| %s.%s(", tmp, tmp, mname);
  cr_emit_args(g, argv, argc, b);
  buf_puts(b, ")");
  cr_emit_block(b, g, block, 0, recv, name);
  buf_puts(b, " }");
  return 1;
}

/* Index read (`a[i]` / `h[k]`, answered nil for a miss) and index write
   (`a[i] = v`). Returns 1 when it emitted the call. */
/* The element count of a top-level `NAME = [ ... ]` constant, or -1 when the
   constant is not a simple array literal, is written more than once, or is
   mutated anywhere in the program (a push/store/fill changes the length, so the
   literal's count would be a lie). */
static int cr_const_array_len(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_ConstantReadNode) return -1;
  const char *nm = nt_str(g->nt, recv, "name");
  if (!nm) return -1;
  int len = -1, writes = 0;
  for (int id = 0; id < g->nt->count; id++) {
    NodeKind k = nt_kind(g->nt, id);
    if (k == NK_ConstantWriteNode) {
      const char *wn = nt_str(g->nt, id, "name");
      if (!wn || !sp_streq(wn, nm)) continue;
      writes++;
      int val = nt_ref(g->nt, id, "value");
      int n = 0;
      if (val >= 0 && nt_kind(g->nt, val) == NK_ArrayNode) {
        nt_arr(g->nt, val, "elements", &n);
        len = n;
      }
      continue;
    }
    if (k != NK_CallNode) continue;
    int r = nt_ref(g->nt, id, "receiver");
    if (r < 0 || nt_kind(g->nt, r) != NK_ConstantReadNode) continue;
    const char *rn = nt_str(g->nt, r, "name");
    if (!rn || !sp_streq(rn, nm)) continue;
    const char *cn = nt_str(g->nt, id, "name");
    if (!cn) continue;
    /* Any bang method and the container mutators that change length or
       contents. A read (`LUT[i]`, `LUT.sum`, `LUT.each`) is not one. */
    size_t cl = strlen(cn);
    if ((cl > 0 && cn[cl - 1] == '!') || sp_streq(cn, "<<") ||
        sp_streq(cn, "push") || sp_streq(cn, "append") || sp_streq(cn, "concat") ||
        sp_streq(cn, "unshift") || sp_streq(cn, "prepend") || sp_streq(cn, "insert") ||
        sp_streq(cn, "[]=") || sp_streq(cn, "fill") || sp_streq(cn, "clear") ||
        sp_streq(cn, "replace") || sp_streq(cn, "pop") || sp_streq(cn, "shift") ||
        sp_streq(cn, "delete") || sp_streq(cn, "delete_at"))
      return -1;
  }
  return (writes == 1) ? len : -1;
}

/* A CONSTANT-index read of a call that returns a FRESH mixed array literal:
   `def two = ["a", 7]; two[0]` is a String in Ruby, while Crystal types every
   read of the array as the element union `Int64 | String`. The literal fixes
   the element at that index, and the array is created by the call and read
   immediately, so no write can intervene -- `.as(T)` states the type Ruby's
   answer has. A homogeneous literal already answers the right type and is left
   alone. Returns 1 and fills `out` with the Crystal type name. */
static int cr_fresh_literal_elem_ty(CrGen *g, int recv, int arg, Buf *out) {
  if (recv < 0 || arg < 0) return 0;
  int arr = -1;
  if (nt_kind(g->nt, recv) == NK_ArrayNode) {
    /* A literal receiver is read the instant it is created, so the same
       reasoning holds: `[s, 0][0]` is exactly `s`'s type. */
    arr = recv;
  } else {
    if (nt_kind(g->nt, recv) != NK_CallNode) return 0;
    if (nt_ref(g->nt, recv, "block") >= 0) return 0;
    const char *nm = nt_str(g->nt, recv, "name");
    if (!nm) return 0;
    int rrecv = nt_ref(g->nt, recv, "receiver");
    if (rrecv >= 0 && nt_kind(g->nt, rrecv) != NK_SelfNode) return 0;
    int argc = 0; call_args(g->nt, recv, &argc);
    if (argc != 0) return 0;
    Scope *callee = cr_callee_scope(g, nm, comp_ntype(g->c, recv), rrecv < 0);
    if (!callee) return 0;
    arr = cr_single_expr(g->nt, callee->body);
  }
  if (arr < 0 || nt_kind(g->nt, arr) != NK_ArrayNode) return 0;
  int n = 0; const int *els = nt_arr(g->nt, arr, "elements", &n);
  if (n == 0) return 0;
  if (nt_kind(g->nt, arg) != NK_IntegerNode) return 0;
  long long v = nt_int(g->nt, arg, "value", 0);
  if (v < 0) v += n;                      /* Ruby counts from the end */
  if (v < 0 || v >= n) return 0;
  int vi = (int)v;
  int mixed = 0;
  for (int i = 0; i < n; i++) {
    if (nt_kind(g->nt, els[i]) == NK_SplatNode) return 0;
    if (i != vi && comp_ntype(g->c, els[i]) != comp_ntype(g->c, els[vi]))
      mixed = 1;
  }
  if (!mixed) return 0;
  TyKind et = comp_ntype(g->c, els[vi]);
  if (!cr_is_scalar_elem(et)) return 0;
  return cr_map_type(g, et, out);
}

/* The inclusive upper bound of a non-negative index expression, or -1 when the
   shape proves nothing. A literal is its own value; `x & k` with a non-negative
   literal mask k is at most k (two's complement: any bit above k is cleared, and
   Ruby/Crystal agree on negative operands). Other shapes are unbounded for this
   purpose. */
static long long cr_index_upper_bound(CrGen *g, int idx) {
  if (idx < 0) return -1;
  if (nt_kind(g->nt, idx) == NK_IntegerNode)
    return nt_int(g->nt, idx, "value", -1);
  if (nt_kind(g->nt, idx) == NK_CallNode && sp_streq(nt_str(g->nt, idx, "name"), "&") &&
      nt_ref(g->nt, idx, "receiver") >= 0) {
    int args = nt_ref(g->nt, idx, "arguments");
    int n = 0;
    const int *av = args >= 0 ? nt_arr(g->nt, args, "arguments", &n) : NULL;
    if (n == 1 && av && nt_kind(g->nt, av[0]) == NK_IntegerNode) {
      long long m = nt_int(g->nt, av[0], "value", -1);
      if (m >= 0) return m;
    }
  }
  return -1;
}

/* True when hash literal `hlit` has a literal key equal to `key` (the three
   key families an assoc list carries here: Integer, Symbol, String). Used to
   take the non-nilable values_at helper when every requested key is statically
   present, so an element read (`values_at(k).each { |v| v << ... }`) keeps the
   concrete element type Ruby's nil-free answer has. */
static int cr_hash_literal_has_key(CrGen *g, int hlit, int key) {
  NodeKind kk = nt_kind(g->nt, key);
  if (kk != NK_IntegerNode && kk != NK_SymbolNode && kk != NK_StringNode)
    return 0;
  int n = 0;
  const int *els = nt_arr(g->nt, hlit, "elements", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(g->nt, els[i]) != NK_AssocNode) continue;
    int lk = nt_ref(g->nt, els[i], "key");
    if (lk < 0 || nt_kind(g->nt, lk) != kk) continue;
    if (kk == NK_IntegerNode) {
      if (nt_int(g->nt, lk, "value", 0) == nt_int(g->nt, key, "value", 0))
        return 1;
    } else {
      const char *field = (kk == NK_StringNode) ? "content" : "value";
      const char *a = nt_str(g->nt, lk, field);
      const char *b2 = nt_str(g->nt, key, field);
      if (a && b2 && sp_streq(a, b2)) return 1;
    }
  }
  return 0;
}

/* The HashNode literal a local is FIRST bound to, when that is its only write
   in the scope, or -1. Used to recover the literal's key/value families at a
   store the analyzer widened to a poly kind. */
static int cr_local_hash_literal(CrGen *g, int recv) {
  if (recv < 0 || nt_kind(g->nt, recv) != NK_LocalVariableReadNode) return -1;
  const char *nm = nt_str(g->nt, recv, "name");
  if (!nm) return -1;
  Scope *sc = comp_scope_of(g->c, recv);
  int lit = -1, writes = 0;
  for (int w = 0; w < g->nt->count; w++) {
    if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(g->nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    if (sc && comp_scope_of(g->c, w) != sc) continue;
    writes++;
    int v = nt_ref(g->nt, w, "value");
    if (v >= 0 && nt_kind(g->nt, v) == NK_HashNode) lit = v;
  }
  return writes == 1 ? lit : -1;
}

/* The single key (kf) and value (vf) family of a hash literal's assocs:
   1 int, 2 float, 3 string, 4 symbol, 0 unknown/mixed. */
static void cr_hash_literal_families(CrGen *g, int hlit, int *kf, int *vf) {
  *kf = 0; *vf = 0;
  int n = 0;
  const int *els = nt_arr(g->nt, hlit, "elements", &n);
  if (n <= 0) return;
  int k0 = -1, v0 = -1;
  for (int i = 0; i < n; i++) {
    if (nt_kind(g->nt, els[i]) != NK_AssocNode) { *kf = 0; *vf = 0; return; }
    int kk = nt_kind(g->nt, nt_ref(g->nt, els[i], "key"));
    int vk = nt_kind(g->nt, nt_ref(g->nt, els[i], "value"));
    int kc = (kk == NK_IntegerNode) ? 1 : (kk == NK_StringNode) ? 3 :
             (kk == NK_SymbolNode) ? 4 : 0;
    int vc = (vk == NK_IntegerNode) ? 1 : (vk == NK_FloatNode) ? 2 :
             (vk == NK_StringNode) ? 3 : 0;
    if (kc == 0 || vc == 0) { *kf = 0; *vf = 0; return; }
    if (i == 0) { k0 = kc; v0 = vc; }
    else if (kc != k0 || vc != v0) { *kf = 0; *vf = 0; return; }
  }
  *kf = k0; *vf = v0;
}

static int cr_emit_index_call(CrGen *g, const CrCall *c, Buf *b) {

  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  /* Poly receiver with a Range index: Symbol slices its name, String/Array
     keep their slice. This is narrower than general poly indexing. */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 1 &&
      comp_ntype(g->c, recv) == TY_POLY &&
      (comp_ntype(g->c, argv[0]) == TY_RANGE ||
       comp_ntype(g->c, argv[0]) == TY_STR_RANGE ||
       nt_kind(g->nt, argv[0]) == NK_RangeNode) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_poly_slice(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's MatchData#names is the ordered group-name list; Crystal's MatchData
     keeps the same order in named_captures. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "names") &&
      comp_ntype(g->c, recv) == TY_MATCHDATA &&
      !cr_user_method_ok(g, name, TY_MATCHDATA, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".named_captures.keys");
    return 1;
  }
  /* Ruby's MatchData#[](name) takes a Symbol or a String; Crystal's takes a
     String only, so a Symbol (literal or value) is spelled as its name. */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 1 &&
      comp_ntype(g->c, recv) == TY_MATCHDATA) {
    /* A named group that did not participate answers nil in Ruby while
       Crystal's `[]` raises KeyError, so the read is the `[]?` form; a value
       position that cannot take nil asserts (Ruby raises at the next call). */
    int mnk = g->nil_ok;
    g->uses_md_name = 1;
    if (nt_kind(g->nt, argv[0]) == NK_SymbolNode) {
      const char *sn = nt_str(g->nt, argv[0], "unescaped");
      if (sn) {
        buf_puts(b, "sp_md_name(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".not_nil!");
        buf_printf(b, ", \"%s\")", sn);
        if (!mnk) buf_puts(b, ".not_nil!");
        return 1;
      }
    }
    if (comp_ntype(g->c, argv[0]) == TY_SYMBOL) {
      buf_puts(b, "sp_md_name(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".not_nil!, ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ".to_s)");
      if (!mnk) buf_puts(b, ".not_nil!");
      return 1;
    }
  }
  /* A MatchData reached through a container is a nilable poly value; its
     Int/String index needs the narrow MatchData helper. Other poly receivers
     keep the ordinary path. */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 1 &&
      comp_ntype(g->c, recv) == TY_POLY &&
      cr_expr_may_matchdata(g, recv, 0) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_matchdata_get(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Hash|Int/String|Int from a conditional array literal. */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 1 &&
      comp_ntype(g->c, recv) == TY_POLY &&
      cr_expr_may_hash_scalar(g, recv, 0) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_poly_hash_index(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* index read: Crystal uses bracket syntax, not a .[]() call.
     Ruby's `h[k]` / `a[i]` answer nil for a missing key or an out-of-range index;
     Crystal's `[]` raises KeyError/IndexError. The `?` form is the translation
     that keeps Ruby's answer. Restricted to a single scalar index on a receiver
     the inference knows is a Hash or Array, so a Range slice (`a[1..2]`) or a
     non-container receiver keeps the raising form rather than a guess. */
  if (recv >= 0 && sp_streq(name, "[]")) {
    TyKind rt = comp_ntype(g->c, recv);
    /* Ruby's Integer#[] is a bit read; Crystal's Int has no []. (`[]` is
       special-cased before the missing-method table, so it needs its own guard.)
       A Symbol#[] slice is likewise rejected below by the plain emission. */
    if (rt == TY_INT || rt == TY_BIGINT) {
      cr_mark_unsupported(g, id, "Ruby's Integer#[] bit read has no Crystal form");
      buf_puts(b, "nil");
      return 1;
    }
    /* A read at a statically out-of-range index of a constant Array literal:
       Ruby answers nil, Crystal's `[]` raises. `[]?` is exactly Ruby here (it
       also counts a negative index from the end). An index expression that is
       only BOUNDED, not literal (`i & 3`), may be out of range too, so a helper
       that returns the table entry can answer nil as Ruby does. An unbounded
       dynamic index keeps the concrete read: widening every table lookup would
       break arithmetic on in-range reads. */
    if (sp_streq(name, "[]") && argc == 1 && ty_is_array(rt)) {
      int clen = cr_const_array_len(g, recv);
      if (clen >= 0) {
        int out;
        if (nt_kind(g->nt, argv[0]) == NK_IntegerNode) {
          long long v = nt_int(g->nt, argv[0], "value", 0);
          out = (v < -clen || v >= clen);
        } else if (nt_kind(g->nt, argv[0]) == NK_RangeNode) {
          /* Ruby's range read answers nil when its START is outside
             [-size, size] (`a[3..]` on three elements is the empty slice, not
             nil); a literal start on a constant-length array proves it. */
          out = 0;
          int rb = nt_ref(g->nt, argv[0], "left");
          if (rb >= 0 && nt_kind(g->nt, rb) == NK_IntegerNode) {
            long long v = nt_int(g->nt, rb, "value", 0);
            long long st = v < 0 ? v + clen : v;
            out = (st < 0 || st > clen);
          }
        } else {
          out = cr_index_upper_bound(g, argv[0]) >= clen;
        }
        if (out) {
          int sv = g->nil_ok; g->nil_ok = 0;
          cr_emit_recv(g, recv, b);
          buf_puts(b, "[");
          cr_emit_expr(g, argv[0], b);
          buf_puts(b, "]?");
          g->nil_ok = sv;
          return 1;
        }
      }
    }
    int nilable = g->nil_ok && argc == 1 &&
                  nt_kind(g->nt, argv[0]) != NK_RangeNode &&
                  (ty_is_hash(rt) || ty_is_array(rt));
    /* Ruby's Array#[range] answers nil when the range starts past the end, and
       Crystal's Array#[]? with a Range does exactly that (probed: [4..], [-9..],
       [4..6], [2..0], [..1], [3..] all agree). */
    if (g->nil_ok && argc == 1 && ty_is_array(rt) &&
        (nt_kind(g->nt, argv[0]) == NK_RangeNode ||
         comp_ntype(g->c, argv[0]) == TY_RANGE ||
         comp_ntype(g->c, argv[0]) == TY_STR_RANGE))
      nilable = 1;
    /* Ruby's Array#[start, len] answers nil when the start is past the end or
       the length is negative; Crystal's []? matches it except for the negative
       count (ArgumentError), so the pair takes a helper. */
    int slice2 = 0;
    if (g->nil_ok && argc == 2 && ty_is_array(rt)) {
      TyKind s0 = comp_ntype(g->c, argv[0]);
      TyKind s1 = comp_ntype(g->c, argv[1]);
      slice2 = (s0 == TY_INT || s0 == TY_BIGINT) &&
               (s1 == TY_INT || s1 == TY_BIGINT);
    }
    /* A nested read on a container ELEMENT the inference left poly: the value
       is a concrete Hash/Array/String at run time and Ruby answers nil for a
       miss, so a nil-tolerant context takes the `?` form. Restricted to an
       index-read receiver (a container element), where the value cannot be a
       user object with its own `[]`. */
    if (!nilable && rt == TY_POLY && g->nil_ok && argc == 1 &&
        nt_kind(g->nt, argv[0]) != NK_RangeNode &&
        nt_kind(g->nt, recv) == NK_CallNode && !cr_node_is_spvalue(g, recv)) {
      const char *rn2 = nt_str(g->nt, recv, "name");
      if (rn2 && sp_streq(rn2, "[]")) nilable = 1;
    }
    /* A Hash.new default block answers a missing key itself; `[]?` would
       bypass it and return nil. */
    if (cr_local_default_hash(g, recv)) nilable = 0;
    /* `s[regexp, name]` is the named-capture read. Ruby answers nil when the
       group did not participate; Crystal's `[]` instead declares a non-nilable
       String and asserts a match, so the nil answer is the `[]?` form. This is
       always correct -- the group may or may not have matched -- so it does not
       depend on the surrounding nil-tolerance. */
    if (argc == 2 && comp_ntype(g->c, argv[0]) == TY_REGEX) nilable = 1;
    /* ENV is a String-keyed Hash in Ruby: a missing key answers nil rather than
       raising. Crystal's `ENV[]?` is that form (and `ENV[]=` already accepts nil
       to delete), so this is always the nil-returning read, not a guess. */
    if (nt_kind(g->nt, recv) == NK_ConstantReadNode &&
        sp_streq(nt_str(g->nt, recv, "name"), "ENV")) nilable = 1;
    /* Ruby's String#[] with an Integer index answers a one-character String;
       Crystal answers a Char (`"abcdef"[0]` is 'a' and prints like one).
       sp_str_at carries the String answer -- `s[i, 1]`, whose out-of-bounds
       nil is Ruby's -- and dispatches at run time over the index forms a
       call site with an unpinned (poly) index can take, the same way a
       pinned array routes its store through a helper. A statically-Range,
       String or Regex index is already exact in the plain form and keeps
       it. A nil-intolerant read answers `.not_nil!`: the same out-of-bounds
       answer it has today (Crystal's Char read raises) and a String result
       type, so downstream chains compile as they did with the Char. */
    if (rt == TY_STRING && argc == 1) {
      TyKind ik = comp_ntype(g->c, argv[0]);
      if (ik == TY_INT || ik == TY_BIGINT || cr_is_poly(ik) || ik == TY_UNKNOWN) {
        int sn = g->nil_ok && nt_kind(g->nt, argv[0]) != NK_RangeNode;
        int sv = g->nil_ok; g->nil_ok = 0;
        buf_puts(b, "sp_str_at(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ")");
        if (!sn) buf_puts(b, ".not_nil!");
        g->nil_ok = sv;
        return 1;
      }
    }
    /* Ruby's `s[i..]` answers nil when i is past the end (and "" exactly at
       it); Crystal's open-Range read raises IndexError. In a nil-tolerant
       context the read goes through the helper, which answers Ruby's nil or
       the tail (char-indexed, so a negative i and multibyte strings agree). */
    if (rt == TY_STRING && argc == 1 && g->nil_ok &&
        nt_kind(g->nt, argv[0]) == NK_RangeNode) {
      int rb = nt_ref(g->nt, argv[0], "left");
      int re = nt_ref(g->nt, argv[0], "right");
      if (rb >= 0 && re < 0) {
        int savt = g->nil_ok;
        g->uses_str_tail = 1;
        buf_puts(b, "sp_str_tail(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ", ");
        cr_emit_expr(g, rb, b);
        buf_puts(b, ")");
        /* Restore the enclosing context's nil tolerance, then keep the String
           type where the read itself is nil-intolerant. */
        g->nil_ok = savt;
        if (!savt) buf_puts(b, ".not_nil!");
        return 1;
      }
    }
    /* A MatchData read: Crystal's `match` answers `MatchData | Nil`, and the
       model already believes the match succeeded (in Ruby too, `[]` on a nil
       match is an error -- a NoMethodError where this answers a
       NilAssertionError), so the nil is consumed at the read. On a
       NIL-TOLERANT consumption site an Int or group-name index further
       takes the `[]?` form -- a group that did not participate answers nil
       and out of range answers nil, exactly Ruby's `[]`, where Crystal's
       `[]` RAISES IndexError for the non-participating group. `[]?` is
       typed String?, so a nil-intolerant read (a chain hanging off it)
       keeps `[]`, which is typed String; the raise there is the honest
       crash of a program Ruby would nil-crash on elsewhere. A Range index
       keeps the plain form -- Crystal defines no `[]?` for it, and Ruby's
       slice semantics there are their own tail. */
    if (rt == TY_MATCHDATA && argc >= 1) {
      TyKind at = comp_ntype(g->c, argv[0]);
      int svm = g->nil_ok;
      int qform = svm && argc == 1 && (at == TY_INT || at == TY_BIGINT ||
                                       at == TY_STRING || at == TY_SYMBOL);
      g->nil_ok = 0;
      /* Ruby's NEGATIVE MatchData index reaches the CAPTURE GROUPS only: with
         n groups, -1..-n are valid and -n-1 (the whole-match slot) is nil.
         Crystal's []? counts from the whole array and answers the whole match
         at -(n+1), so a negative literal index takes the group-aware helper. */
      if (qform && argc == 1 && at == TY_INT &&
          nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
          nt_int(g->nt, argv[0], "value", 0) < 0) {
        buf_puts(b, "sp_matchdata_neg(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".not_nil!, ");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ")");
        g->nil_ok = svm;
        g->uses_md_neg = 1;
        return 1;
      }
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".not_nil![");
      cr_emit_args(g, argv, argc, b);
      buf_puts(b, qform ? "]?" : "]");
      g->nil_ok = svm;
      return 1;
    }
    /* The flag is about THIS read only. Clear it for the receiver and the index
       so a nested read is not silently made nilable: in `t[k][j]`, making the
       inner `t[k]` nilable would change the type of the outer receiver. */
    int savr = g->nil_ok; g->nil_ok = 0;
    /* A widened hash's keys are SpValue, so a read on it boxes the key. The
       array case reads with a concrete index and needs none. A pinned ivar or
       constant hash consults the same pin cr_recv_pin_kind answers. A global's
       slot is K-V typed, so only the fully poly Hash(SpValue, SpValue) boxes its
       keys (a Hash(String, SpValue) takes the String as-is). */
    int box_key = cr_recv_pin_kind(g, recv) == 2;
    if (box_key && nt_kind(g->nt, recv) == NK_GlobalVariableReadNode) {
      int gi = cr_glob_index(g, nt_str(g->nt, recv, "name"));
      box_key = gi >= 0 && g->glob_types[gi] == TY_POLY_POLY_HASH;
    }
    /* Ruby's Hash#[] answers nil for a missing key. A widened hash holds
       SpValue, so a nil-intolerant read -- one whose surrounding context would
       not take a nilable answer -- still has to answer Ruby's nil rather than
       Crystal's raising `[]`: coalesce the miss to the BOXED nil. The result
       stays SpValue, so no downstream type widens. */
    int nilmiss = box_key && !nilable;
    /* A `do ... end` block call used as the index receiver would emit
       `... end[0]`, which Crystal cannot parse. Parenthesizing parses but was
       measured to BUILD programs whose answer then diverges
       (test_issue_3235's Float#round sign, test_string_range_walk_upto's hang),
       so this shape is a named refusal at the one place that emits brackets. */
    if (cr_node_is_blockcall(g, recv)) {
      cr_mark_unsupported(g, id, "an index read on a `do ... end` block call "
                                "(Crystal cannot parse `end[0]`, and "
                                "parenthesizing builds a divergent program)");
      buf_puts(b, "nil");
      return 1;
    }
    if (slice2) {
      g->uses_arr_slice2 = 1;
      buf_puts(b, "sp_arr_slice2(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_args(g, argv, argc, b);
      buf_puts(b, ")");
      g->nil_ok = savr;
      return 1;
    }
    if (nilmiss) buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, "[");
    if (box_key) {
      buf_puts(b, "sp_box(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
    } else {
      cr_emit_args(g, argv, argc, b);
    }
    g->nil_ok = savr;
    buf_puts(b, (nilable || nilmiss) ? "]?" : "]");
    if (nilmiss) buf_puts(b, " || SpValue.new(nil))");
    /* A fresh mixed literal read at a constant index has a statically known
       element type in Ruby; Crystal sees the array's element union. The index
       is proven in range, so the nilable `[]?` form can only answer the
       element and the cast is exact. */
    if (!nilmiss && argc == 1) {
      Buf etb; memset(&etb, 0, sizeof etb);
      if (cr_fresh_literal_elem_ty(g, recv, argv[0], &etb))
        buf_printf(b, ".as(%s)", etb.p);
      free(etb.p);
    }
    return 1;
  }

  /* A store whose key or value kind differs from the receiver's typed hash:
     Ruby widens the hash (`{:a => 1}["b"] = 2` is a mixed-key hash), while the
     emitted Hash(K, V) cannot hold the pair, so Crystal rejects the call. Name
     the shape instead of emitting a call that cannot type check. */
  TyKind hst = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2 &&
      ty_is_hash(hst) && cr_hash_store_mismatch(g, hst, argv[0], argv[1]) &&
      !cr_recv_pin_kind(g, recv) && cr_recv_poly_hash_param(g, recv) == 0 &&
      !cr_user_method_ok(g, name, hst, 0)) {
    cr_mark_unsupported(g, id,
      "a Hash store whose key or value kind differs from the receiver's typed "
      "Hash (Ruby widens the hash; Crystal's Hash(K, V) rejects the pair)");
    buf_puts(b, "nil");
    return 1;
  }

  /* A poly hash parameter is emitted as Hash(SpValue, SpValue): a store boxes
     both operands even when the receiver is not a pinned local. */
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2 &&
      cr_recv_poly_hash_param(g, recv) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_hash_store_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[1], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A poly/unknown receiver's store goes through the runtime dispatcher: its
     emitted static type may be Hash(SpValue, SpValue) or Array(SpValue) even
     when the analyzer only knows TY_POLY. Concrete containers take the generic
     overload and keep their own element type. */
  int poly_store = recv >= 0 &&
      (comp_ntype(g->c, recv) == TY_POLY ||
       comp_ntype(g->c, recv) == TY_UNKNOWN ||
       comp_ntype(g->c, recv) == TY_POLY_POLY_HASH);
  if (!poly_store && recv >= 0 && ty_is_hash(comp_ntype(g->c, recv))) {
    Buf probe; memset(&probe, 0, sizeof probe);
    int concrete = cr_map_type(g, comp_ntype(g->c, recv), &probe);
    free(probe.p);
    if (!concrete) poly_store = 1;
  }
  /* A poly-hash store whose KEY or VALUE family differs from the local's hash
     LITERAL: Ruby mixes key objects and widens value types in one Hash, while
     Crystal's Hash has a single K/V and the runtime helper's generic branch then
     does not type-check. The store's own kind has already widened to
     TY_POLY_POLY_HASH, so the literal is read back through the local's only
     write. A pre-pass-boxed Hash(SpValue, SpValue) (pin kind 2) takes the helper
     fine and is not refused. */
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2 && poly_store &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
      cr_recv_pin_kind(g, recv) != 2) {
    int hlit = cr_local_hash_literal(g, recv);
    if (hlit >= 0) {
      int kf = 0, vf = 0;
      cr_hash_literal_families(g, hlit, &kf, &vf);
      TyKind kt_ = comp_ntype(g->c, argv[0]);
      TyKind vt_ = comp_ntype(g->c, argv[1]);
      int kmis = (kf == 4 && (kt_ == TY_STRING || kt_ == TY_INT || kt_ == TY_FLOAT)) ||
                 (kf == 3 && (kt_ == TY_SYMBOL || kt_ == TY_INT || kt_ == TY_FLOAT)) ||
                 (kf == 1 && (kt_ == TY_STRING || kt_ == TY_SYMBOL));
      int vmis = (vf == 1 && (vt_ == TY_STRING || vt_ == TY_FLOAT || vt_ == TY_SYMBOL)) ||
                 (vf == 2 && (vt_ == TY_INT || vt_ == TY_STRING || vt_ == TY_SYMBOL)) ||
                 (vf == 3 && (vt_ == TY_INT || vt_ == TY_FLOAT || vt_ == TY_SYMBOL));
      if (kmis || vmis) {
        cr_mark_unsupported(g, id, kmis
          ? "a hash store whose key type differs from the hash literal's (Ruby "
            "mixes key types; Crystal's Hash has one key type)"
          : "a hash store whose value type differs from the hash literal's (a "
            "widened value needs the boxed Hash(SpValue, SpValue))");
        buf_puts(b, "nil");
        return 1;
      }
    }
  }
  /* A global whose SpGlob slot is a KNOWN K-V hash (Hash(String, SpValue) etc.)
     takes a typed bracket store: the dispatcher's generic else branch stores the
     raw value into an SpValue slot. Only the statement form is taken -- in value
     position the bracket assignment answers the boxed value, where Ruby's
     assignment answers the raw one. */
  if (!g->cur_ctx.value && recv >= 0 && argc == 2 && poly_store &&
      sp_streq(name, "[]=") && nt_kind(g->nt, recv) == NK_GlobalVariableReadNode) {
    int gi = cr_glob_index(g, nt_str(g->nt, recv, "name"));
    int pk = 0;
    if (gi >= 0 && !cr_glob_poly(g, gi)) {
      switch (g->glob_types[gi]) {
        case TY_STR_POLY_HASH: case TY_SYM_POLY_HASH: pk = 1; break;
        case TY_POLY_POLY_HASH: pk = 2; break;
        default: break;
      }
    }
    if (pk) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, "[");
      if (pk == 2) { buf_puts(b, "sp_box("); cr_emit_expr(g, argv[0], b); buf_puts(b, ")"); }
      else cr_emit_expr(g, argv[0], b);
      buf_puts(b, "] = sp_box(");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
      return 1;
    }
  }
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2 && poly_store &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_hash_store_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[1], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's slice store `a[start, len] = value` (a THREE-argument []=) replaces
     the len elements at start with value -- or with value's elements when it
     is an Array. Crystal's Array#[]= has exactly those overloads (probed, both
     forms and their answer, which is the value), so the store is emitted
     natively. Ruby raises IndexError for a negative length where Crystal
     raises ArgumentError, so the count goes through sp_splice_count. A start
     past the length pads nils in Ruby, which a typed Array cannot hold
     (Crystal raises IndexError); a value of another element kind widens the
     Ruby array, so it is refused here rather than shipped as a build error. */
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 3) {
    TyKind rt = comp_ntype(g->c, recv);
    int pin = cr_recv_pin_kind(g, recv);
    /* A receiver whose type is not statically known may still be an Array: a
       splice with an ARRAY value is Ruby's widening splice (a String would
       raise TypeError), so name it rather than ship the raw []= form. A scalar
       value keeps its path (String#[]= and an in-range Array store both
       compile as spelled). */
    if ((rt == TY_POLY || rt == TY_UNKNOWN)) {
      TyKind vt0 = comp_ntype(g->c, argv[2]);
      if (ty_is_array(vt0) || ty_is_obj_array(vt0)) {
        cr_mark_unsupported(g, id,
          "an Array slice store on a receiver whose element type is not "
          "statically known (Ruby's splice would widen the array)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    if (ty_is_array(rt) || ty_is_obj_array(rt) || pin == 1) {
      /* A boxed Array(SpValue) receiver cannot splice a raw Array(T) value;
         Ruby's splice would widen a typed array. Name it. */
      if (pin == 1) {
        cr_mark_unsupported(g, id,
          "an Array slice store on a widened Array(SpValue) receiver (its "
          "elements are boxed, and Ruby's splice would widen the array)");
        buf_puts(b, "nil");
        return 1;
      }
      TyKind vt = comp_ntype(g->c, argv[2]);
      TyKind et = ty_array_elem(rt);
      int ok;
      int rhs_empty = 0;
      if (nt_kind(g->nt, argv[2]) == NK_ArrayNode) {
        int en = 0;
        nt_arr(g->nt, argv[2], "elements", &en);
        rhs_empty = en == 0;
      }
      if (!cr_node_maybe_nil(g, argv[2])) {
        if (rhs_empty) {
          ok = (rt == TY_POLY_ARRAY) || (et != TY_POLY);
        } else if (ty_is_array(vt) || ty_is_obj_array(vt)) {
          TyKind vet = ty_array_elem(vt);
          ok = (rt == TY_POLY_ARRAY) || (et != TY_POLY && et == vet);
        } else {
          ok = (rt == TY_POLY_ARRAY) ||
               (et != TY_POLY &&
                (vt == et || (et == TY_STRING && vt == TY_STRBUF)));
        }
      } else {
        ok = 0;
      }
      if (ok) {
        g->uses_splice_count = 1;
        cr_emit_recv(g, recv, b);
        buf_puts(b, "[");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ", sp_splice_count(");
        cr_emit_expr(g, argv[1], b);
        buf_puts(b, ")] = ");
        if (rhs_empty) {
          /* Ruby's `a[start, len] = []` is a delete: the native store needs an
             empty array of the RECEIVER's element type, not the boxed literal. */
          Buf eb;
          memset(&eb, 0, sizeof eb);
          if (rt != TY_POLY_ARRAY && cr_array_elem_type(g, et, &eb))
            buf_printf(b, "Array(%s).new", eb.p);
          else
            buf_puts(b, "Array(SpValue).new");
          free(eb.p);
        } else {
          cr_emit_expr(g, argv[2], b);
        }
        return 1;
      }
      cr_mark_unsupported(g, id,
        "an Array slice store whose value would widen the receiver (Crystal's "
        "Array has one element type; Ruby grows the array instead)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* index write: `a[i] = v` reaches the analyzer as a .[]= call. Crystal's
     bracket assignment is an expression that evaluates to the stored value,
     the same as Ruby's, so this holds in statement and value position alike. */
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2) {
    if (cr_recv_gap_array(g, recv)) {
      g->uses_arr_gap = 1;
      buf_puts(b, "sp_arr_gap_store(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", ");
      /* A pinned (boxed) array holds SpValues, so the gap store's value is
         boxed like every other store onto it. */
      if (cr_recv_pin_kind(g, recv) == 1) {
        buf_puts(b, "sp_box(");
        cr_emit_expr(g, argv[1], b);
        buf_puts(b, ")");
      } else {
        cr_emit_expr(g, argv[1], b);
      }
      buf_puts(b, ")");
      return 1;
    }
    /* A gap store the pre-pass did NOT mark as nil-tolerant: Ruby pads the hole
       with nils, but some read of this local cannot carry one, so the element
       type cannot widen and Crystal's []= would raise IndexError. Name it. The
       same holds for an OBJECT array: `[Tag.new(1)]` leaves the local typed
       TY_OBJ_ARRAY, whose element class the analyzer knows but whose hole the
       emitter cannot pad (the widening pre-pass keys on the literal's boxed
       TY_POLY_ARRAY type), so a store past the length crashed at run time
       (`test_user_eq_on_nil_slot`, the inventoried nil-extension DIFF). A
       PINNED (boxed) array is excluded: its store goes through sp_arr_idx_store,
       which already grows and pads. */
    TyKind srt5 = comp_ntype(g->c, recv);
    if (nt_kind(g->nt, recv) == NK_LocalVariableReadNode &&
        nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
        cr_recv_pin_kind(g, recv) == 0 &&
        (srt5 == TY_INT_ARRAY || srt5 == TY_FLOAT_ARRAY ||
         srt5 == TY_STR_ARRAY || ty_is_obj_array(srt5))) {
      const char *rn = nt_str(g->nt, recv, "name");
      Scope *sc = rn ? comp_scope_of(g->c, recv) : NULL;
      int lit = -1, writes = 0;
      for (int w = 0; rn && sc && w < g->nt->count; w++) {
        if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
        if (comp_scope_of(g->c, w) != sc) continue;
        const char *wn = nt_str(g->nt, w, "name");
        if (!wn || !sp_streq(wn, rn)) continue;
        writes++;
        int v = nt_ref(g->nt, w, "value");
        if (v >= 0 && nt_kind(g->nt, v) == NK_ArrayNode) {
          int n = 0; nt_arr(g->nt, v, "elements", &n);
          lit = n;
        }
      }
      long long idx = nt_int(g->nt, argv[0], "value", 0);
      if (writes == 1 && lit >= 0 && idx > lit) {
        cr_mark_unsupported(g, id, "an Array store past the end (`a[i] = v` "
                                  "with i > the literal's length) whose reads "
                                  "cannot carry the nil Ruby pads the gap with");
        buf_puts(b, "nil");
        return 1;
      }
    }
    /* Crystal's String is immutable; Ruby's String#[]= mutates in place. (`[]=`
       is special-cased before the missing-method table, so guard it here.) */
    if (comp_ntype(g->c, recv) == TY_STRING) {
      cr_mark_unsupported(g, id, "Crystal's String is immutable and has no []=; a Ruby index-assign needs a mutable buffer");
      buf_puts(b, "nil");
      return 1;
    }
    /* A widened container holds SpValues: a store onto one boxes what it stores,
       and a hash additionally boxes its key. Keyed off the one receiver-pin
       question (cr_recv_pin_kind), so a concrete container keeps its own element
       type (an unboxed store stays valid there). */
    int box_val = 0, box_key = 0;
    int pin = cr_recv_pin_kind(g, recv);
    if (pin == 1) box_val = 1;
    else if (pin == 2) { box_val = 1; box_key = 1; }
    /* A Ruby index store on a pinned array grows the array with nils and
       counts a negative index from the end, and raises IndexError below -len;
       Crystal's own []= raises on every out-of-bounds index and can hold no nil
       filler (see sp_arr_idx_store). The helper carries those semantics; a
       store that replaces an element in range answers the same value either
       way, so every pinned-array store takes the one honest path. A pinned
       HASH keeps the bracket form: its Crystal []= accepts any key and Ruby
       grows nothing. */
    if (box_val && !box_key) {
      buf_puts(b, "sp_arr_idx_store(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", sp_box(");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, "))");
      return 1;
    }
    /* A store whose value may be nil widens the Ruby array (nil becomes an
       element); a typed Array(T) cannot hold it, and Crystal would reject the
       store. A pinned (boxed) array stores nil as an SpValue and is excluded. */
    if (!box_val && !box_key && cr_node_maybe_nil(g, argv[1]) &&
        (ty_is_array(comp_ntype(g->c, recv)) ||
         ty_is_obj_array(comp_ntype(g->c, recv)))) {
      cr_mark_unsupported(g, id, "an Array store of a value that may be nil "
                                "(Ruby stores nil as an element; a typed Array "
                                "cannot hold it)");
      buf_puts(b, "nil");
      return 1;
    }
    /* A CONCRETE array store at a negative LITERAL index can be too small:
       Ruby's IndexError names the index and the minimum ("index -999 too small
       for array; minimum: -3"), while Crystal's [] = says only "Index out of
       bounds". Check first, then keep the native store (it preserves the
       element type and the assignment's value). The receiver is hoisted so it
       is evaluated once; the index is a literal, so emitting it twice costs
       nothing observable. */
    int idx_check = !box_val && !box_key &&
                    ty_is_array(comp_ntype(g->c, recv)) &&
                    nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
                    nt_int(g->nt, argv[0], "value", 0) < 0;
    char itmp[48];
    if (idx_check) {
      snprintf(itmp, sizeof itmp, "__sp_is%d", g->tmp_seq++);
      buf_printf(b, "(%s = ", itmp);
      cr_emit_recv(g, recv, b);
      buf_puts(b, "\nsp_arr_idx_check(");
      buf_printf(b, "%s, ", itmp);
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")\n");
      g->uses_idx_check = 1;
    }
    if (idx_check) buf_puts(b, itmp); else cr_emit_recv(g, recv, b);
    buf_puts(b, "[");
    if (box_key) {
      buf_puts(b, "sp_box(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
    } else {
      cr_emit_expr(g, argv[0], b);
    }
    buf_puts(b, "] = ");
    if (box_val) {
      buf_puts(b, "sp_box(");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
    } else {
      cr_emit_expr(g, argv[1], b);
    }
    if (idx_check) buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* A plain two-parameter block (`|k, v|`): two required params, no optional,
   post or rest parameter. Used by the Hash#each_pair rewrite, where Crystal's
   Hash#each yields one {K,V} Tuple that auto-splats into exactly two params. */
static int cr_block_is_plain_pair(CrGen *g, int block) {
  int params = nt_ref(g->nt, block, "parameters");
  if (params < 0) return 0;
  const char *pty = nt_type(g->nt, params);
  int inner = -1;
  if (pty && sp_streq(pty, "BlockParametersNode"))
    inner = nt_ref(g->nt, params, "parameters");
  else if (pty && sp_streq(pty, "ParametersNode"))
    inner = params;
  if (inner < 0) return 0;
  int reqn = 0, optn = 0, postn = 0;
  nt_arr(g->nt, inner, "requireds", &reqn);
  nt_arr(g->nt, inner, "optionals", &optn);
  nt_arr(g->nt, inner, "posts", &postn);
  int rest = nt_ref(g->nt, inner, "rest");
  return reqn == 2 && optn == 0 && postn == 0 && rest < 0;
}

/* True when a block takes exactly one required parameter and no optional,
   rest or keyword parameters: the shape that wants Ruby's whole zip pair (a
   block with two or more parameters asks Crystal's auto-splat instead, and a
   default/rest parameter has no direct Crystal form here). */
static int cr_block_single_required_param(CrGen *g, int block) {
  int params = nt_ref(g->nt, block, "parameters");
  if (params < 0) return 0;
  const char *pty = nt_type(g->nt, params);
  int pn = 0; const int *preqs = NULL;
  if (pty && sp_streq(pty, "BlockParametersNode")) {
    int inner = nt_ref(g->nt, params, "parameters");
    if (inner < 0) return 0;
    int on = 0, posts = 0;
    nt_arr(g->nt, inner, "optionals", &on);
    nt_arr(g->nt, inner, "posts", &posts);
    if (on > 0 || posts > 0 || nt_ref(g->nt, inner, "rest") >= 0) return 0;
    preqs = nt_arr(g->nt, inner, "requireds", &pn);
  } else if (pty && sp_streq(pty, "ParametersNode")) {
    preqs = nt_arr(g->nt, params, "requireds", &pn);
  } else {
    return 0;
  }
  return pn == 1 && preqs && nt_str(g->nt, preqs[0], "name") != NULL;
}

/* The sign of a literal `Float::INFINITY` node: +1, -1, or 0 when the node is
   something else. The emitter spells the constant `(1.0 / 0.0)`; a Float
   endpoint conversion through floor/ceil/to_i raises OverflowError on it, so
   the callers that can stay lazy ask this first. */
static int cr_float_inf_sign(CrGen *g, int id) {
  if (id < 0) return 0;
  if (nt_kind(g->nt, id) == NK_CallNode) {
    const char *nm = nt_str(g->nt, id, "name");
    if (nm && sp_streq(nm, "-@"))
      return -cr_float_inf_sign(g, nt_ref(g->nt, id, "receiver"));
    return 0;
  }
  if (nt_kind(g->nt, id) != NK_ConstantPathNode) return 0;
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !sp_streq(nm, "INFINITY")) return 0;
  int par = nt_ref(g->nt, id, "parent");
  const char *pn = (par >= 0 && nt_kind(g->nt, par) == NK_ConstantReadNode)
                       ? nt_str(g->nt, par, "name")
                       : NULL;
  return (pn && sp_streq(pn, "Float")) ? 1 : 0;
}

/* A String literal made only of ASCII digits: Ruby's String#upto and String
   Range walk two such endpoints NUMERICALLY ("9".."11" holds 9,10,11), while
   Crystal compares them lexicographically. */
static int cr_digits_string_node(CrGen *g, int id) {
  if (id < 0 || nt_kind(g->nt, id) != NK_StringNode) return 0;
  const char *c = nt_str(g->nt, id, "content");
  if (!c || !*c) return 0;
  for (const char *p = c; *p; p++)
    if (*p < '0' || *p > '9') return 0;
  return 1;
}

static int cr_numeric_str_range(CrGen *g, int rng) {
  if (rng < 0 || nt_kind(g->nt, rng) != NK_RangeNode) return 0;
  return cr_digits_string_node(g, nt_ref(g->nt, rng, "left")) &&
         cr_digits_string_node(g, nt_ref(g->nt, rng, "right"));
}

/* Rewrite a literal format whose directives include %b/%B. Ruby's binary
   conversion has no Crystal equivalent (Crystal's sprintf rejects %B outright
   and prints a negative as "-101" where Ruby writes the two's-complement form
   "..1011"), so each binary directive becomes %s and its argument is
   pre-rendered by sp_fmt_bin. Every directive must consume exactly one
   positional argument; otherwise nothing is emitted and the caller keeps its
   own path. Returns 1 when the call was written. */
static int cr_emit_bin_fmt(CrGen *g, int id, int fmt_node, const int *argv,
                           int argc, Buf *b) {
  if (fmt_node < 0 || nt_kind(g->nt, fmt_node) != NK_StringNode) return 0;
  const char *fmt = nt_str(g->nt, fmt_node, "content");
  int len = nt_str_len(g->nt, fmt_node, "content");
  if (!fmt) return 0;
  int ndir = 0, nbin = 0, star = 0;
  for (int i = 0; i < len; i++) {
    if (fmt[i] != '%') continue;
    i++;
    if (i >= len) break;
    if (fmt[i] == '%') continue;
    ndir++;
    while (i < len && strchr("-+ 0#", fmt[i])) i++;
    if (i < len && fmt[i] == '*') star = 1;
    while (i < len && (fmt[i] == '*' || (fmt[i] >= '0' && fmt[i] <= '9'))) i++;
    if (i < len && fmt[i] == '.') {
      i++;
      if (i < len && fmt[i] == '*') { star = 1; i++; }
      while (i < len && fmt[i] >= '0' && fmt[i] <= '9') i++;
    }
    if (i >= len) break;
    if (fmt[i] == 'b' || fmt[i] == 'B') nbin++;
  }
  if (nbin == 0) return 0;
  if (star || ndir != argc) return 0;
  for (int i = 0; i < argc; i++)
    if (nt_kind(g->nt, argv[i]) == NK_StringNode) return 0;
  g->uses_fmt_bin = 1;
  buf_puts(b, "sprintf(\"");
  int ai = 0;
  Buf args;
  memset(&args, 0, sizeof args);
  for (int i = 0; i < len; i++) {
    if (fmt[i] != '%') {
      cr_emit_escaped(b, fmt + i, 1);
      continue;
    }
    int dstart = i;
    i++;
    if (i >= len) { cr_emit_escaped(b, "%", 1); break; }
    if (fmt[i] == '%') { buf_puts(b, "%%"); continue; }
    const char *flags = fmt + i;
    int flen = 0;
    while (i < len && strchr("-+ 0#", fmt[i])) { i++; flen++; }
    long long width = 0;
    while (i < len && fmt[i] >= '0' && fmt[i] <= '9') { width = width * 10 + (fmt[i] - '0'); i++; }
    long long prec = -1;
    if (i < len && fmt[i] == '.') {
      i++; prec = 0;
      while (i < len && fmt[i] >= '0' && fmt[i] <= '9') { prec = prec * 10 + (fmt[i] - '0'); i++; }
    }
    if (i >= len) break;
    char conv = fmt[i];
    if (conv == 'b' || conv == 'B') {
      buf_puts(b, "%s");
      char fl[8];
      int fn = flen < 7 ? flen : 7;
      memcpy(fl, flags, fn);
      fl[fn] = 0;
      if (ai) buf_puts(&args, ", ");
      buf_printf(&args, "sp_fmt_bin(sp_to_i(");
      cr_emit_expr(g, argv[ai], &args);
      buf_printf(&args, "), \"%s\", %lld_i64, %lld_i64, %s)", fl, width, prec,
                 conv == 'B' ? "true" : "false");
      ai++;
    } else {
      for (int k = dstart; k <= i; k++) cr_emit_escaped(b, fmt + k, 1);
      if (ai) buf_puts(&args, ", ");
      cr_emit_expr(g, argv[ai], &args);
      ai++;
    }
  }
  buf_puts(b, "\"");
  if (args.p && args.p[0]) { buf_puts(b, ", "); buf_puts(b, args.p); }
  buf_puts(b, ")");
  free(args.p);
  return 1;
}

static int cr_emit_bin_fmt(CrGen *g, int id, int fmt_node, const int *argv, int argc, Buf *b);

/* A nil-tolerant receiver read: Ruby's class tests (`is_a?`, `kind_of?`,
   `instance_of?`) and the identity tests (`equal?`, `eql?`) all answer for a nil
   receiver (false, or NilClass's own), so a nilable slot read there must not
   assert `.not_nil!` -- `@h.is_a?(Hash)` on an ivar still nil answers false. */
static void cr_emit_recv_nilok(CrGen *g, int recv, Buf *b) {
  int sav = g->nil_ok;
  g->nil_ok = 1;
  cr_emit_recv(g, recv, b);
  g->nil_ok = sav;
}

static int cr_emit_call_special(CrGen *g, const CrCall *c, Buf *b) {
  int id = c->id; const char *name = c->name; int recv = c->recv;
  int argc = c->argc; const int *argv = c->argv; int block = c->block;
  TyKind srt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
  /* Ruby's catch/throw: a tag-scoped non-local exit. Crystal has no throw
     primitive, so the tag and the value ride a dedicated exception that
     `catch` rescues; a tag that does not match is re-raised, exactly as Ruby
     propagates it to the next enclosing catch. The helper answers the boxed
     value (Ruby's catch value can be any type), so a scalar destination
     unboxes. */
  if (recv < 0 && sp_streq(name, "catch") && block >= 0 && argc == 1 &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    g->uses_catch = 1;
    const char *uf = cr_unbox_fn(comp_ntype(g->c, id));
    if (uf) buf_printf(b, "%s(", uf);
    buf_puts(b, "sp_catch(");
    cr_emit_boxed(g, argv[0], b);
    buf_puts(b, ") ");
    g->catch_depth++;
    cr_emit_block(b, g, block, 0, -1, "catch");
    g->catch_depth--;
    if (uf) buf_puts(b, ")");
    return 1;
  }
  if (recv < 0 && sp_streq(name, "throw") && block < 0 &&
      (argc == 1 || argc == 2) && !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    if (g->catch_depth == 0) {
      cr_mark_unsupported(g, id,
        "a `throw` with no enclosing `catch` (Ruby answers UncaughtThrowError, "
        "whose class and equality surface the Crystal backend does not model)");
      buf_puts(b, "nil");
      return 1;
    }
    g->uses_catch = 1;
    buf_puts(b, "raise SpThrow.new(");
    cr_emit_boxed(g, argv[0], b);
    buf_puts(b, ", ");
    if (argc == 2) cr_emit_boxed(g, argv[1], b);
    else           buf_puts(b, "SpValue.new(nil)");
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's frozen state has no Crystal counterpart, and the boxed dispatch has
     no `frozen?` arm: the call reached sp_send_any and raised ArgumentError at
     run time (`h["k"].frozen?` where the hash holds SpValues). Name it, the same
     way the per-type table already refuses it for a concrete receiver. */
  if (recv >= 0 && argc == 0 && block < 0 &&
      (sp_streq(name, "frozen?") || sp_streq(name, "freeze")) &&
      cr_node_is_spvalue(g, recv)) {
    cr_mark_unsupportedf(g, id, "%s on a boxed value (Crystal has no frozen "
                               "state to ask about)", name);
    buf_puts(b, "nil");
    return 1;
  }
  /* `key?` on a BOXED value: Crystal spells Hash#key? as has_key? and defines
     `key?` on nothing, and the dispatch seam has no arm for it, so the call
     shipped a build error (`g = options[group]; g.key?(key)`). Refused by name;
     a typed (unboxed) hash still takes the has_key? remap. */
  if (recv >= 0 && sp_streq(name, "key?") && argc == 1 &&
      cr_node_is_spvalue(g, recv) && !cr_user_method_ok(g, name, TY_POLY, 0)) {
    cr_mark_unsupported(g, id, "Hash#key? on a boxed value (Crystal defines only "
                              "has_key?, and the dispatch seam has no arm for it)");
    buf_puts(b, "nil");
    return 1;
  }
  /* A no-argument call on a BOXED value whose class is unknown: dispatch through
     the runtime seam (SpBox#sp_send reaches the per-class arms). A POLY
     PARAMETER is NOT that value: Crystal emits the parameter unannotated and
     specializes it per call site, so the receiver is the concrete call-site
     type (an Array, a Nil, a user class) and `sp_send_any` takes only SpValue.
     The dispatch seam has no container arm and Ruby's nil/TypeError answers
     differ per kind, so the shape is named instead of shipped as a build
     error. */
  if (recv >= 0 && block < 0 && argc == 0 && cr_node_is_spvalue(g, recv) &&
      (srt == TY_POLY || srt == TY_UNKNOWN) && cr_recv_is_poly_param(g, recv) &&
      !nameset_has(&g->boxed_locals, nt_str(g->nt, recv, "name")) &&
      !(sp_streq(name, "to_s") || sp_streq(name, "inspect") ||
        sp_streq(name, "class") || sp_streq(name, "nil?") ||
        sp_streq(name, "==") || sp_streq(name, "!=") ||
        sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") ||
        sp_streq(name, "instance_of?") || sp_streq(name, "object_id") ||
        sp_streq(name, "hash") || sp_streq(name, "equal?") ||
        sp_streq(name, "respond_to?") || sp_streq(name, "!"))) {
    cr_mark_unsupported(g, id, "a call on a polymorphic parameter (Crystal "
                              "specializes the parameter per call site, so the "
                              "boxed dispatch seam cannot take it)");
    buf_puts(b, "nil");
    return 1;
  }
  if (recv >= 0 && block < 0 && argc == 0 && cr_node_is_spvalue(g, recv) &&
      (srt == TY_POLY || srt == TY_UNKNOWN) &&
      !(sp_streq(name, "to_s") || sp_streq(name, "inspect") ||
        sp_streq(name, "class") || sp_streq(name, "nil?") ||
        sp_streq(name, "==") || sp_streq(name, "!=") ||
        sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") ||
        sp_streq(name, "instance_of?") || sp_streq(name, "object_id") ||
        sp_streq(name, "hash") || sp_streq(name, "equal?") ||
        sp_streq(name, "respond_to?") || sp_streq(name, "!"))) {
    g->uses_send_any = 1;
    buf_puts(b, "sp_send_any(");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ", \"%s\")", name);
    return 1;
  }
  /* Ruby's Array#slice and String#slice ARE the index read: `a.slice(i)`,
     `a.slice(i, len)` and `a.slice(range)` answer exactly what `a[i]`,
     `a[i, len]` and `a[range]` answer, including the nil for a start outside
     [-len, len]. Hash#slice is NOT (`h.slice(:a, :b)` is a sub-hash), so only
     STRING receivers only for now: the Array form measured two REFUSED→DIFF
     programs (`array_slice_start_oob_nil`, `array_literal_range_past_end`),
     because `a[start, len]` and `a[range]` with a start past the end raise in
     Crystal where Ruby answers nil -- that belongs to the index path, not to
     `slice`. `slice!` stays refused. */
  if (recv >= 0 && block < 0 && argc >= 1 && sp_streq(name, "slice") &&
      (srt == TY_STRING || srt == TY_STRBUF || ty_is_array(srt) ||
       ty_is_obj_array(srt)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    CrCall ic = { id, "[]", recv, argc, argv, block };
    if (cr_emit_index_call(g, &ic, b)) return 1;
  }

  /* Ruby's String#slice! on a MUTABLE string (SpStr, `+"x"` / String.new):
     removes and answers the part (nil when out of range). A frozen literal
     keeps the refusal, since Ruby would raise FrozenError there. */
  if (recv >= 0 && block < 0 && sp_streq(name, "slice!") &&
      (comp_ntype(g->c, recv) == TY_STRBUF || cr_value_is_spstr(g, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
      (argc == 1 || argc == 2)) {
    int sv4 = g->nil_ok;
    g->uses_str_slice_bang = 1;
    TyKind a0 = comp_ntype(g->c, argv[0]);
    const char *fn = "sp_str_slice_bang2";
    if (argc == 2 &&
        !((a0 == TY_INT || a0 == TY_BIGINT) &&
          (comp_ntype(g->c, argv[1]) == TY_INT ||
           comp_ntype(g->c, argv[1]) == TY_BIGINT))) {
      cr_mark_unsupported(g, id,
        "String#slice! with a non-integer start/length pair");
      buf_puts(b, "nil");
      return 1;
    }
    if (argc == 1) {
      if (nt_kind(g->nt, argv[0]) == NK_RangeNode || a0 == TY_RANGE ||
          a0 == TY_FLOAT_RANGE) fn = "sp_str_slice_bang_r";
      else if (a0 == TY_STRING || a0 == TY_STRBUF) fn = "sp_str_slice_bang_s";
      else if (a0 == TY_INT || a0 == TY_BIGINT) fn = "sp_str_slice_bang_i";
      else {
        cr_mark_unsupported(g, id,
          "String#slice! with a Regexp or other non-integer/non-string argument");
        buf_puts(b, "nil");
        return 1;
      }
    }
    buf_printf(b, "%s(", fn);
    cr_emit_recv(g, recv, b);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    g->nil_ok = sv4;
    if (!sv4) buf_puts(b, ".not_nil!");
    return 1;
  }

  /* Time fields and rounding. Crystal's Time has `nanosecond`, `to_unix` and
     `location` but no `usec`/`nsec`/`to_f`/`round`/`floor`/`ceil`; the sub-second
     answers are derived from the nanosecond field, and the rounding helpers work
     in whole nanoseconds so Ruby's decimal places are exact. */
  if (recv >= 0 && block < 0 && comp_ntype(g->c, recv) == TY_TIME &&
      !cr_user_method_ok(g, name, TY_TIME, 0)) {
    /* Time#strftime: Crystal's Time#to_s(format) is the only spelling, and its
       directive language is close to CRuby's but not identical (see
       cr_strftime_rewrite). A literal format whose every directive was probed
       identical is rewritten; anything else falls through to the table's named
       refusal below, so a differing directive can never be emitted. */
    if (argc == 1 && sp_streq(name, "strftime") &&
        nt_kind(g->nt, argv[0]) == NK_StringNode) {
      Buf rf; memset(&rf, 0, sizeof rf);
      if (cr_strftime_rewrite(nt_str(g->nt, argv[0], "content"),
                              nt_str_len(g->nt, argv[0], "content"), &rf)) {
        buf_puts(b, "(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ").to_s(\"");
        cr_emit_escaped(b, rf.p ? rf.p : "", rf.len);
        buf_puts(b, "\")");
        free(rf.p);
        return 1;
      }
      free(rf.p);
    }
    /* Time#inspect: Crystal's spelling is "…:20Z" / "…:20+09:00" (no space, a
       colon in the offset) and keeps all nine subsecond digits; CRuby writes
       " UTC" for a UTC instant, " +0900" otherwise, and trims trailing zeros
       from the fraction. The helper renders CRuby's form (see the prelude). */
    if (argc == 0 && sp_streq(name, "inspect")) {
      g->uses_time_inspect = 1;
      buf_puts(b, "sp_time_inspect(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* Ruby's Time#iso8601 / #xmlschema (the same text, `time`-gated in CRuby):
       "YYYY-MM-DDTHH:MM:SS" + the requested fraction digits + "Z" for a UTC
       instant or the "±HH:MM" offset. Crystal's to_rfc3339 *converts* the
       instant to UTC, so it cannot render a non-UTC Time; the helper builds the
       text from the probe-verified directives instead. A negative digit count
       means "no fraction" (probed). The argument must be an Integer: Ruby runs
       to_i on anything else, which a String would not survive here. */
    if (!cr_user_method_ok(g, name, TY_TIME, 0) &&
        (sp_streq(name, "iso8601") || sp_streq(name, "xmlschema")) &&
        (argc == 0 || (argc == 1 && (comp_ntype(g->c, argv[0]) == TY_INT ||
                                    comp_ntype(g->c, argv[0]) == TY_BIGINT)))) {
      g->uses_time_iso = 1;
      buf_puts(b, "sp_time_iso(");
      cr_emit_recv(g, recv, b);
      if (argc == 1) { buf_puts(b, ", "); cr_emit_expr(g, argv[0], b); }
      else buf_puts(b, ", 0");
      buf_puts(b, ")");
      return 1;
    }
    /* asctime/ctime are one fixed CRuby layout; every directive in it is in the
       verified set (probed against UTC and +09:00 instants, including the
       space-padded single-digit day). */
    if (argc == 0 && (sp_streq(name, "asctime") || sp_streq(name, "ctime"))) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").to_s(\"%a %b %e %H:%M:%S %Y\")");
      return 1;
    }
    /* HTTP-date is always GMT: Crystal's format is right but it does not
       convert the instant, so `.to_utc` is required (probed on a +09:00
       instance, where Ruby renders the UTC day/hour). */
    if (argc == 0 && sp_streq(name, "httpdate")) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").to_utc.to_s(\"%a, %d %b %Y %H:%M:%S GMT\")");
      return 1;
    }
    /* RFC 2822 says "-0000" for a UTC instant where Crystal's %z answers
       "+0000"; every other offset is the same text. */
    if (argc == 0 && sp_streq(name, "rfc2822")) {
      g->uses_time_iso = 1;
      buf_puts(b, "sp_time_rfc2822(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* The shapes above cover every CRuby form of these six names that has a
       fixed text. Anything else (a non-Integer fraction count, an argument to
       the zero-argument forms) is a named refusal rather than a Crystal call
       Crystal does not have. */
    if (sp_streq(name, "iso8601") || sp_streq(name, "xmlschema") ||
        sp_streq(name, "rfc2822")) {
      cr_mark_unsupportedf(g, id, "Time#%s with an argument that is not a "
                                 "statically Integer fraction count", name);
      buf_puts(b, "nil");
      return 1;
    }
    if (argc == 0 && sp_streq(name, "nsec")) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").nanosecond.to_i64");
      return 1;
    }
    if (argc == 0 && sp_streq(name, "usec")) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").nanosecond.to_i64 // 1000");
      return 1;
    }
    if (argc == 0 && sp_streq(name, "to_f")) {
      buf_puts(b, "((");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").to_unix.to_f + (");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").nanosecond / 1000000000.0)");
      return 1;
    }
    if (argc == 0 && sp_streq(name, "sec")) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").second.to_i64");
      return 1;
    }
    if (argc == 0 && (sp_streq(name, "round") || sp_streq(name, "floor") ||
                      sp_streq(name, "ceil"))) {
      g->uses_time_surface = 1;
      buf_puts(b, "sp_time_round(");
      cr_emit_recv(g, recv, b);
      buf_printf(b, ", 0_i64, %d)", sp_streq(name, "round") ? 0 :
                             sp_streq(name, "floor") ? 1 : 2);
      return 1;
    }
    if (argc >= 1 && (sp_streq(name, "round") || sp_streq(name, "floor") ||
                      sp_streq(name, "ceil")) &&
        (comp_ntype(g->c, argv[0]) == TY_INT ||
         comp_ntype(g->c, argv[0]) == TY_BIGINT)) {
      g->uses_time_surface = 1;
      buf_puts(b, "sp_time_round(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_printf(b, ", %d)", sp_streq(name, "round") ? 0 :
                             sp_streq(name, "floor") ? 1 : 2);
      return 1;
    }
  }

  /* Ruby's Array#slice!(start, len) / (range) removes the slice in place and
     answers it (nil when the start is out of range or the length is negative).
     Crystal's Array has no slice!, so the helpers do both halves. */
  if (recv >= 0 && block < 0 && sp_streq(name, "slice!") &&
      (ty_is_array(srt) || srt == TY_POLY_ARRAY) &&
      !cr_user_method_ok(g, name, srt, 0) &&
      (argc == 2 || (argc == 1 && nt_kind(g->nt, argv[0]) == NK_RangeNode))) {
    int sv3 = g->nil_ok;
    g->uses_slice_bang = 1;
    if (argc == 1) {
      buf_puts(b, "sp_slice_bang_r(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
    } else {
      buf_puts(b, "sp_slice_bang2(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
    }
    g->nil_ok = sv3;
    if (!sv3) buf_puts(b, ".not_nil!");
    return 1;
  }

  /* Ruby's Hash#key? with a RANGE key: Ruby compares hash keys with eql?+hash,
     Crystal's has_key? with ==+hash, and the two disagree for a Range whose
     endpoint classes differ ((1..2).eql?(1..2.0) is false, == is true). Refuse
     that one shape; every other key kind translates (see cr_translate_name). */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "key?") &&
      ty_is_hash(srt) && !cr_user_method_ok(g, name, srt, 0) &&
      (comp_ntype(g->c, argv[0]) == TY_RANGE ||
       comp_ntype(g->c, argv[0]) == TY_FLOAT_RANGE)) {
    cr_mark_unsupported(g, id,
      "Hash#key? with a Range key (Ruby compares keys with eql?, which differs "
      "from Crystal's == when the endpoint classes differ)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's `then` / `yield_self` pass the receiver to the block and answer the
     block's value (Crystal's `tap` answers the receiver), so the helper yields
     it. Without a block the call answers an Enumerator, which has no faithful
     form here: refuse it by name. */
  if (recv >= 0 && argc == 0 && (sp_streq(name, "then") || sp_streq(name, "yield_self")) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    if (block < 0) {
      cr_mark_unsupported(g, id,
        "a blockless `then`/`yield_self` (Ruby answers an Enumerator, which has "
        "no Crystal form here)");
      buf_puts(b, "nil");
      return 1;
    }
    /* A bare empty container literal has no element type of its own: the block
       body is what tells it one (`{}.then { |h| h[[]] }`), and that inference
       does not reach a literal behind the call. Refuse rather than hand Crystal
       an untyped literal. */
    if (cr_empty_literal_kind(g, recv)) {
      cr_mark_unsupported(g, id,
        "`then`/`yield_self` on a bare empty container literal (the block's use "
        "of the receiver cannot type the literal)");
      buf_puts(b, "nil");
      return 1;
    }
    g->uses_then = 1;
    buf_puts(b, "sp_then(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ") ");
    cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }

  /* Ruby's `eql?` is `==` plus class strictness for the numeric kinds
     (`1.eql?(1.0)` is false while `1 == 1.0` is true) and structural for
     containers, which Crystal's `==` already gives. A boxed operand keeps the
     old refusal for the same reason `equal?` does. */
  if (recv >= 0 && sp_streq(name, "eql?") && argc == 1 && block < 0 &&
      srt != TY_POLY && srt != TY_UNKNOWN &&
      !cr_node_is_spvalue(g, recv) && !cr_node_is_spvalue(g, argv[0]) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_eql = 1;
    buf_puts(b, "sp_eql(");
    cr_emit_recv_nilok(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A receiver the analyzer left poly but that is emitted as a GENERIC
     parameter (no annotation, so Crystal monomorphizes it per call site) is a
     concrete value at run time -- `def e(a, b); a.eql?(b); end` called with
     arrays. Crystal has no Array#eql?, and sp_eql is exactly the per-kind
     answer, so the poly-but-unboxed receiver takes the same helper. A boxed
     value and a receiver whose emitted spelling IS a union keep their refusal
     below. */
  if (recv >= 0 && sp_streq(name, "eql?") && argc == 1 && block < 0 &&
      (ty_is_array(srt) || srt == TY_UNKNOWN || cr_recv_is_poly_param(g, recv)) &&
      !cr_node_is_spvalue(g, recv) && !cr_node_is_spvalue(g, argv[0]) &&
      !cr_recv_boxed(g, recv) && !cr_recv_boxed(g, argv[0]) &&
      !cr_value_emitted_union(g, recv) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_eql = 1;
    buf_puts(b, "sp_eql(");
    cr_emit_recv_nilok(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* `eql?`/`equal?` on a receiver whose emitted value is a UNION has no single
     Crystal form (Crystal defines neither on a union of unrelated kinds, e.g.
     `Int64 | Range`), and the arm above only claims a concrete receiver. Name
     the refusal: the sp_eql/sp_ident helpers would answer, but a program that
     then uses `uniq`/a Hash key depends on Ruby's eql?-and-hash semantics,
     which the container model does not reproduce (measured: the range program
     diverges on `[r, f].uniq.size` and `h[(1.0..10.0)]`). */
  if (recv >= 0 && argc == 1 && block < 0 &&
      (sp_streq(name, "eql?") || sp_streq(name, "equal?")) &&
      cr_value_emitted_union(g, recv) &&
      !cr_node_is_spvalue(g, recv) && !cr_node_is_spvalue(g, argv[0]) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupportedf(g, id, "%s on a union receiver (Crystal defines no "
                              "such method on a union of unrelated kinds)", name);
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's `equal?` is object identity: `same?` for references, class and value
     for immediates (so `1.equal?(1.0)` is false, and `1.equal?("a")` cannot
     raise). A BOXED OPERAND is allowed: sp_ident unboxes one boxed side, so a
     shared object read back out of a global container still answers true. A
     boxed RECEIVER keeps the refusal (its static type is poly, excluded above). */
  if (recv >= 0 && sp_streq(name, "equal?") && argc == 1 && block < 0 &&
      srt != TY_POLY && srt != TY_UNKNOWN &&
      !(cr_str_literal_value(g, recv) && cr_str_literal_value(g, argv[0])) &&
      !cr_node_is_spvalue(g, recv) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_ident = 1;
    buf_puts(b, "sp_ident(");
    cr_emit_recv_nilok(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's `File.join` joins with exactly one separator and flattens nested
     Arrays; Crystal's `File.join` keeps empty/duplicate separators and does not
     flatten (`File.join("", "a")` is "a", `File.join("a//", "b")` is "a///b").
     Emit CRuby's rule (the same one lib/sp_cold.c sp_file_join implements for
     the C backend, #2785). */
  if (recv >= 0 && block < 0 && sp_streq(name, "join") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *jrn = nt_str(g->nt, recv, "name");
    /* A boxed (SpValue) component keeps Crystal's own `File.join` and its
       honest BUILDFAIL: the Ruby rule needs a String, and unboxing a value the
       analyzer left poly would be a guess about its class. */
    int all_stringy = 1;
    for (int i = 0; i < argc; i++)
      if (cr_node_is_spvalue(g, argv[i])) all_stringy = 0;
    if (jrn && sp_streq(jrn, "File") && all_stringy) {
      g->uses_file_join = 1;
      buf_puts(b, "sp_file_join(");
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, ")");
      return 1;
    }
  }
  /* Ruby's `Enumerable#sum` starts from Integer 0 and adds each value, but
     Crystal starts from `T.zero`: a block result that is nil/true/false/
     Symbol/String (or an SpValue element) has no zero, so the call does not
     compile. Fold through the boxed `sp_add_any` instead, which reproduces
     both the promotion (0 + Float is a Float) and Ruby's TypeError. */
  if (recv >= 0 && sp_streq(name, "sum") && argc <= 1 &&
      (srt == TY_POLY_ARRAY || cr_recv_pin_kind(g, recv) == 1 || ty_is_array(srt)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    int poly_recv = cr_recv_pin_kind(g, recv) == 1;
    int sized_recv = poly_recv || srt == TY_STR_ARRAY;
    TyKind seedt = argc == 1 ? comp_ntype(g->c, argv[0]) : TY_UNKNOWN;
    int str_seed = seedt == TY_STRING || seedt == TY_STRBUF;
    /* A seed the boxed fold cannot answer: Ruby CONCATENATES an Array seed
       (`[1,2].sum([])` is [1, 2]) and a user object's `+` is its own. Leave
       those on Crystal's call, which is what the corpus already has. */
    int box_seed_ok = argc == 0 || str_seed ||
                      seedt == TY_INT || seedt == TY_BIGINT || seedt == TY_FLOAT ||
                      seedt == TY_NIL;
    if (block < 0 && box_seed_ok && sized_recv) {
      g->uses_add_any = 1;
      g->uses_sum_block = 1;
      if (argc == 1) {
        buf_puts(b, "sp_sum_seed_boxed(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[0], b);
      } else {
        buf_puts(b, "sp_sum_boxed(");
        cr_emit_recv(g, recv, b);
      }
      buf_puts(b, ")");
      return 1;
    }
    if (block >= 0) {
      int sbody = nt_ref(g->nt, block, "body");
      int stail = cr_tail_stmt(g, sbody);
      TyKind stt = stail >= 0 ? comp_ntype(g->c, stail) : TY_UNKNOWN;
      int snum = stt == TY_INT || stt == TY_BIGINT || stt == TY_FLOAT;
      /* Only a result that is one of Ruby's addends but has no Crystal `zero`
         is folded: nil/true/false/Symbol/String, and an unresolved (boxed)
         value. A USER class's `+` is its own and keeps Crystal's call. */
      int zless = stt == TY_NIL || stt == TY_BOOL || stt == TY_STRING ||
                  stt == TY_STRBUF || stt == TY_SYMBOL || stt == TY_POLY;
      /* The block binds a USER class (`vs.sum { |v| v }` over an array of
         objects): its `+` is the class's own, so Crystal's call stays. */
      int obj_elem = 0;
      int bpars = nt_ref(g->nt, block, "parameters");
      if (bpars >= 0 && nt_type(g->nt, bpars) &&
          sp_streq(nt_type(g->nt, bpars), "BlockParametersNode")) {
        int binner = nt_ref(g->nt, bpars, "parameters");
        int bn = 0;
        const int *brq = binner >= 0 ? nt_arr(g->nt, binner, "requireds", &bn) : NULL;
        if (brq && bn >= 1) {
          const char *p0n = nt_str(g->nt, brq[0], "name");
          LocalVar *p0v = p0n ? scope_local(comp_scope_of(g->c, block), p0n) : NULL;
          if (p0v && ty_is_object(p0v->type)) obj_elem = 1;
        }
      }
      if (box_seed_ok && zless && !snum && !obj_elem && !ty_is_obj_array(srt)) {
        g->uses_add_any = 1;
        g->uses_sum_block = 1;
        buf_puts(b, "sp_sum_block(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ")");
        cr_emit_block(b, g, block, 0, recv, name);
        return 1;
      }
    }
  }
  /* Ruby's `Hash#sum` folds the [key, value] PAIRS from an Integer 0: an empty
     hash answers the seed, and a non-empty one raises TypeError because 0 +
     [k, v] is not an addition. Crystal folds the pairs through `Enumerable#sum`,
     which needs `Tuple#zero` and does not compile at all. A scalar seed
     (Integer/Float/String/Symbol/nil/true/false) is the whole corpus shape; any
     other seed could CONCATENATE pairs in Ruby (`h.sum([])` is [1, 2]), which
     this helper does not reproduce, so it is refused by name. */
  if (recv >= 0 && block < 0 && sp_streq(name, "sum") &&
      (ty_is_hash(srt) || cr_recv_pin_kind(g, recv) == 2) && argc <= 1) {
    if (argc == 1) {
      TyKind st = comp_ntype(g->c, argv[0]);
      int scalar = st == TY_INT || st == TY_BIGINT || st == TY_FLOAT ||
                   st == TY_STRING || st == TY_STRBUF || st == TY_SYMBOL ||
                   st == TY_BOOL || st == TY_NIL;
      if (!scalar) {
        cr_mark_unsupported(g, id,
          "Hash#sum with a non-scalar seed (Ruby concatenates the key/value pairs)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    g->uses_hash_sum = 1;
    if (argc == 1) buf_puts(b, "sp_hash_sum(");
    else           buf_puts(b, "sp_hash_sum0(");
    cr_emit_recv(g, recv, b);
    if (argc == 1) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's `File.basename(path, suffix)` treats ".*" as "drop the last
     extension" (and otherwise strips a literal suffix); Crystal's strips only a
     literal suffix, so "c.tar.gz" keeps ".gz" under ".*". Emit Ruby's rule. */
  if (recv >= 0 && block < 0 && argc == 2 && sp_streq(name, "basename") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *brn = nt_str(g->nt, recv, "name");
    if (brn && sp_streq(brn, "File")) {
      g->uses_file_basename2 = 1;
      buf_puts(b, "sp_file_basename2(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* `File.exists?` / `Dir.exists?` were removed in Ruby 4.0: CRuby answers
     NoMethodError at the call, while Crystal still has `exists?` and answers
     true. Raise Ruby's error, after evaluating the argument as the call would. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "exists?") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *xrn = nt_str(g->nt, recv, "name");
    if (xrn && (sp_streq(xrn, "File") || sp_streq(xrn, "Dir"))) {
      g->uses_no_method_error = 1;
      buf_puts(b, "(begin; ");
      cr_emit_expr(g, argv[0], b);
      buf_printf(b, "; raise NoMethodError.new(\"undefined method 'exists?' for class %s\"); end)", xrn);
      return 1;
    }
  }
  /* Ruby's `File.zero?` / `File.empty?` (and FileTest's, which share the
     vocabulary) ask whether the path names a ZERO-LENGTH file. They answer
     false for a path that does not exist, where Crystal's `File.empty?` raises;
     the guarded helper reproduces Ruby. A directory is false in both (its size
     is never 0). */
  if (recv >= 0 && argc == 1 && block < 0 &&
      (sp_streq(name, "zero?") || sp_streq(name, "empty?")) &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *frn = nt_str(g->nt, recv, "name");
    if (frn && (sp_streq(frn, "File") || sp_streq(frn, "FileTest"))) {
      g->uses_file_zero = 1;
      buf_puts(b, "sp_file_zero(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* `each_byte`/`each_codepoint` on a poly/union receiver: Crystal has no such
     method on the non-String arm. Answer the String arm's byte/codepoint Array
     (a blockless Enumerator is used with to_a/sum/reduce/map in the corpus) and
     raise Ruby's NoMethodError otherwise; a block runs over the Array. */
  if (recv >= 0 && argc == 0 &&
      (sp_streq(name, "each_byte") || sp_streq(name, "each_codepoint") ||
       sp_streq(name, "each_char") || sp_streq(name, "each_line")) &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_each_byte = 1;
    g->uses_no_method_error = 1;
    buf_printf(b, "sp_%s(", name);
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    if (block >= 0) {
      buf_puts(b, ".each");
      cr_emit_block(b, g, block, 0, recv, name);
    }
    return 1;
  }
  /* Ruby's `step` on a POLY/UNION receiver (a Range/Integer/Float element of a
     mixed literal): the meaning differs per arm -- Range#step(n) takes the step,
     Integer#step(limit, by) and Float#step(limit, by) take a limit and a step --
     and Crystal's Int#step takes no argument at all. Dispatch in a helper that
     answers an Array (Ruby's Enumerator is only used with to_a/map here) and
     raises Ruby's errors for step 0 and a non-numeric receiver. */
  if (recv >= 0 && (argc == 1 || argc == 2) && sp_streq(name, "step") &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    if (block >= 0) {
      /* The block form must stay LAZY (an endless Range cannot be
         materialized, and `break` must stop the walk): a Range iterator's
         `each` answers both. */
      g->uses_step_iter = 1;
      buf_printf(b, "sp_step%d_i(", argc);
      cr_emit_recv(g, recv, b);
      for (int i = 0; i < argc; i++) {
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, ").each");
      cr_emit_block(b, g, block, 0, recv, "step");
      return 1;
    }
    /* A local that is later `.next`ed needs the lazy iterator; anything else
       takes the materialized Array (Ruby's Enumerator prints/`map`s as an
       Array in the places the corpus uses). */
    int want_iter = cr_value_endless_source(g, recv) ||
                    (g->cur_write_name &&
                     cr_name_uses_next(g, comp_scope_of(g->c, id), g->cur_write_name));
    if (want_iter) g->uses_step_iter = 1; else g->uses_step = 1;
    buf_printf(b, want_iter ? "sp_step%d_i(" : "sp_step%d(", argc);
    cr_emit_recv(g, recv, b);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's to_i(base) on a POLY/UNION receiver: a String parses with the given
     base, a non-String raises ArgumentError ("wrong number of arguments (given
     1, expected 0)"); Crystal's Int#to_i takes no argument, so the union does
     not compile. Dispatch in a helper. */
  if (recv >= 0 && block < 0 && sp_streq(name, "to_i") &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    if (argc == 1) {
      g->uses_to_i_base = 1;
      buf_puts(b, "sp_to_i_base(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (argc == 0) {
      /* Ruby's String#to_i is LENIENT ("ff" -> 0); Crystal's raises. */
      g->uses_to_i_any = 1;
      buf_puts(b, "sp_to_i_any(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* Ruby's String#to_f is a LENIENT scan ("17abc" -> 17.0, "" -> 0.0) and
     NilClass answers 0.0, while a union receiver has no single Crystal #to_f
     and a read-back SpStr has none at all. Dispatch in a helper like to_i. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_f") &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv) ||
       cr_value_may_spstr(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_to_f_any = 1;
    buf_puts(b, "sp_to_f_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* A case-mapping method WITH arguments on a poly/union receiver: Ruby
     evaluates the option arguments in order, then raises ArgumentError for a
     String receiver (too many/invalid options) or NoMethodError for any other
     arm; Crystal would reject the union at compile time without running the
     arguments at all. Dispatch in a helper that takes (and thereby evaluates)
     the arguments and raises the arm's class. */
  if (recv >= 0 && block < 0 && argc >= 1 && argc <= 8 &&
      (sp_streq(name, "upcase") || sp_streq(name, "downcase") ||
       sp_streq(name, "capitalize") || sp_streq(name, "swapcase")) &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_case_op = 1;
    buf_puts(b, "sp_case_op(");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ", \"%s\"", name);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* A ZERO-argument case-mapping call on a poly/union receiver: the String arm
     performs the call (Ruby's Symbol arm would need a new Symbol, impossible in
     Crystal, so a non-String arm raises NoMethodError instead of silently
     answering a String). */
  if (recv >= 0 && block < 0 && argc == 0 &&
      (sp_streq(name, "upcase") || sp_streq(name, "downcase") ||
       sp_streq(name, "capitalize") || sp_streq(name, "swapcase")) &&
      (srt == TY_POLY || srt == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_case_op = 1;
    buf_puts(b, "sp_case_op0(");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ", \"%s\")", name);
    return 1;
  }
  const char *rconst = (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode)
                           ? nt_str(g->nt, recv, "name") : NULL;

  /* Symbol#succ mints a NEW symbol (:a -> :b), which Crystal cannot do at run
     time ("You can't dynamically create symbols"). Refuse by name. A `yield`
     receiver is monomorphized per call site, so the refusal follows the BLOCKS
     passed to the enclosing method: one that answers a Symbol makes the whole
     method untranslatable (Crystal would build a Symbol#succ specialization). */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "succ") &&
      comp_ntype(g->c, recv) == TY_SYMBOL) {
    cr_mark_unsupported(g, id, "Symbol#succ (Crystal cannot create symbols at run time)");
    buf_puts(b, "nil");
    return 1;
  }
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "succ") &&
      nt_kind(g->nt, recv) == NK_YieldNode && g->cur_meth &&
      cr_yield_answers_symbol(g, g->cur_meth)) {
    cr_mark_unsupported(g, id, "succ on a `yield` whose blocks answer a Symbol "
                              "(Crystal cannot create symbols at run time)");
    buf_puts(b, "nil");
    return 1;
  }

  /* A SYMBOL RANGE cannot be enumerated in Crystal: symbols are compile-time
     constants there ("You can't dynamically create symbols"), while Ruby's
     `(:a..:e).to_a` mints :b..:e from Symbol#succ. Refuse the enumerating
     methods by name at the Ruby line instead of shipping the Crystal build
     error (`undefined method 'succ' for Symbol`). `include?`/`cover?` compare
     without creating a symbol and keep their native path. */
  if (recv >= 0 && nt_kind(g->nt, recv) == NK_RangeNode) {
    int rl = nt_ref(g->nt, recv, "left"), rr = nt_ref(g->nt, recv, "right");
    if (rl >= 0 && rr >= 0 && nt_kind(g->nt, rl) == NK_SymbolNode &&
        nt_kind(g->nt, rr) == NK_SymbolNode) {
      static const char *const ENUM[] = {
        "to_a", "each", "map", "collect", "select", "filter", "reject",
        "sort", "sort_by", "min", "max", "minmax", "first", "last", "sum",
        "count", "find", "detect", "each_slice", "each_cons", "step", NULL };
      for (int i = 0; ENUM[i]; i++) {
        if (!sp_streq(name, ENUM[i])) continue;
        cr_mark_unsupported(g, id, "a Symbol range enumerated into new symbols "
                                   "(Crystal cannot create symbols at run time)");
        buf_puts(b, "nil");
        return 1;
      }
    }
  }

  /* Ruby's Array#to_h VALIDATES every element: a non-array raises TypeError
     ("wrong element type Integer at 1 (expected array)"), a non-pair array
     raises ArgumentError ("wrong array length at 0 (expected 2, was 3)"). Crystal
     either drops extras or fails to compile on a heterogeneous element union
     (its stdlib Enumerable#to_h indexes the element type). Route array and
     runtime-typed receivers through the validating helper. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_h") &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_to_h(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    g->uses_to_h = 1;
    return 1;
  }
  /* The RUNTIME-TYPED receiver: it may be an Array (validated), a boxed value,
     or a user object with its own to_h. Dispatch explicitly so each arm picks
     the right shape (Crystal's overloads cannot take the union as one). */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_h") &&
      comp_ntype(g->c, recv) == TY_POLY &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    /* A NILABLE poly receiver needs a `when Nil` arm (Ruby's nil.to_h is an
       empty Hash), but the dispatch's arms already answer two different Hash
       types (`sp_to_h` boxes, a Hash receiver keeps its own), so adding the nil
       answer widens the result past what a following `.merge` accepts. Name the
       shape: the boxed/poly-hash model is the parked rung. */
    if (nt_kind(g->nt, recv) == NK_LocalVariableReadNode) {
      const char *pn0 = nt_str(g->nt, recv, "name");
      Scope *ps0 = comp_scope_of(g->c, recv);
      if (pn0 && ps0 && cr_param_is_nilable(g, ps0, pn0)) {
        cr_mark_unsupported(g, id,
          "Hash#to_h on a nilable poly receiver (Ruby's nil.to_h is an empty "
          "Hash; the boxed dispatch answers two Hash types and a nil arm "
          "widens the result past its use)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    char tv[48];
    snprintf(tv, sizeof tv, "__sp_th%d", g->tmp_seq++);
    buf_printf(b, "(case %s = ", tv);
    cr_emit_recv(g, recv, b);
    buf_printf(b, "\nwhen Array then sp_to_h(%s)\n", tv);
    buf_printf(b, "when SpValue then sp_to_h(%s)\n", tv);
    buf_printf(b, "else %s.to_h\nend)", tv);
    g->uses_to_h = 1;
    return 1;
  }

  /* `gets` answers nil only at EOF; at a nil-intolerant site Ruby would raise
     NoMethodError on that nil, so assert it (Crystal's nilable String? would
     otherwise stop `.size`/`[0]` from compiling). A nil-CHECKED site keeps the
     nilable value (cr_maybe_missing + the nil-use scan make the local `T?`),
     so EOF still reads as nil there. */
  /* ARGF#readlines is Ruby's chomped all-lines read; Crystal's ARGF has
     gets/gets_to_end, and String#lines is chomped like Ruby's readlines. */
  if (block < 0 && argc == 0 && sp_streq(name, "readlines") &&
      recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "ARGF")) {
    buf_puts(b, "ARGF.gets_to_end.lines");
    return 1;
  }
  /* ARGF#filename names the file ARGF is currently walking ("-" for stdin);
     Crystal's IO::ARGF exposes no name at all, and the backend does not track
     the per-file ARGV walk, so this is a named refusal rather than the build
     error the generic emitter ships (`undefined method 'filename' for
     IO::ARGF`). */
  if (block < 0 && argc == 0 && sp_streq(name, "filename") && recv >= 0 &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "ARGF")) {
    cr_mark_unsupported(g, id, "ARGF#filename (the backend does not track the "
                              "per-file ARGV walk and Crystal's ARGF has no "
                              "name to report)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's IO#readlines keeps each line's terminator; Crystal's read_lines
     strips it by default and has no `readlines`, so name the chomp form. */
  if (block < 0 && argc == 0 && sp_streq(name, "readlines") && recv >= 0 &&
      comp_ntype(g->c, recv) == TY_IO &&
      !cr_user_method_ok(g, name, TY_IO, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".each_line(chomp: false).to_a");
    return 1;
  }

  /* A File/IO#gets answers nil at EOF and, unlike Crystal's default, keeps the
     line's terminator in Ruby. Emit the chomp:false form in EVERY position; in
     a nil-intolerant one (`f.gets.size`) Ruby raises on a nil read, so
     `.not_nil!` is the same failure, while a nil-tolerant one (`p f.gets`)
     prints nil. */
  if (block < 0 && argc == 0 && sp_streq(name, "gets") && recv >= 0 &&
      comp_ntype(g->c, recv) == TY_IO &&
      !cr_user_method_ok(g, name, TY_IO, 0)) {
    int nok = g->nil_ok;   /* cr_emit_recv clears it for the receiver */
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".gets(chomp: false)");
    if (!nok) buf_puts(b, ".not_nil!");
    return 1;
  }
  if (block < 0 && argc == 0 && sp_streq(name, "gets") && !g->nil_ok) {
    int is_argf = recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
                  (sp_streq(nt_str(g->nt, recv, "name"), "ARGF") ||
                   sp_streq(nt_str(g->nt, recv, "name"), "STDIN"));
    if (recv < 0 || is_argf) {
      if (recv >= 0) { buf_puts(b, nt_str(g->nt, recv, "name")); buf_puts(b, ".gets().not_nil!"); }
      else buf_puts(b, "gets().not_nil!");
      return 1;
    }
  }

  /* Ruby's Struct#dig is variadic: the first key reads the member like
     `self[key]`, further keys index into the member's value. A missing member /
     out-of-range position answers nil instead of raising (unlike []), and a nil
     intermediate ends the dig as nil. Crystal's structs have no dig, so emit the
     bracketed chain with the miss swallowed. */
  /* A read-only String method called on the MUTABLE wrapper (SpStr): the class
     only carries the mutators, so `String.new("abc").include?(…)` emitted
     `includes?` on the SpStr and failed. The backing String answers it. */
  if (recv >= 0 && block < 0 &&
      (comp_ntype(g->c, recv) == TY_STRBUF || cr_value_is_spstr(g, recv)) &&
      (sp_streq(name, "include?") || sp_streq(name, "index") ||
       sp_streq(name, "rindex")) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ").to_s.");
    buf_puts(b, sp_streq(name, "include?") ? "includes?" : name);
    buf_puts(b, "(");
    cr_emit_args(g, argv, argc, b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's Hash#dig on a WIDENED hash: the keys are SpValue in the emitted
     Hash(SpValue, SpValue), so each key is boxed exactly as an index read boxes
     it (`g.dig(nil)` used to pass a bare nil). */
  if (recv >= 0 && block < 0 && argc >= 1 && sp_streq(name, "dig") &&
      ty_is_hash(comp_ntype(g->c, recv)) && cr_recv_pin_kind(g, recv) == 2 &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".dig(");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      buf_puts(b, "sp_box(");
      cr_emit_expr(g, argv[i], b);
      buf_puts(b, ")");
    }
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's Hash#values_at answers an Array -- nil for a missing key -- where
     Crystal's answers a Tuple and RAISES on a miss; Hash#fetch_values has no
     Crystal form at all, and its missing key raises KeyError carrying that key
     unless a block answers it. Both go through a helper that keeps Ruby's
     shape (values_at pads nil, fetch_values fetches or calls the block).
     The keys must have the receiver's key kind: `h.values_at(nil)` on a
     Hash(Int64, Int64) cannot typecheck, and Ruby's miss there is nil (or a
     KeyError for fetch_values) at run time, so that shape keeps a named
     refusal. A default hash is refused too: Ruby's values_at answers the
     default, which a plain Hash(K, V) helper cannot see. A widened
     (SpValue-keyed) hash boxes each key, like the read path does. */
  if (recv >= 0 && (block < 0 || sp_streq(name, "fetch_values")) &&
      (sp_streq(name, "values_at") || sp_streq(name, "fetch_values")) &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), argc)) {
    int boxed = cr_recv_pin_kind(g, recv) == 2;
    TyKind hk, hv;
    int kv = cr_hash_kv(comp_ntype(g->c, recv), &hk, &hv);
    if (cr_local_default_hash(g, recv)) {
      char why[200];
      snprintf(why, sizeof why,
        "Hash#%s on a hash with a default (Ruby answers the default for a "
        "missing key)", name);
      cr_mark_unsupported(g, id, why);
      buf_puts(b, "nil");
      return 1;
    }
    if (argc == 0) {
      /* `h.values_at` / `h.fetch_values` with no keys answers `[]`; the
         receiver is still evaluated (it may have side effects). */
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, "; Array(SpValue).new)");
      return 1;
    }
    if (!boxed && kv) {
      for (int i = 0; i < argc; i++) {
        TyKind kt = comp_ntype(g->c, argv[i]);
        int ok = (kt == hk) ||
                 (hk == TY_STRING && (kt == TY_STRBUF || kt == TY_STRING));
        if (!ok) {
          char why[220];
          snprintf(why, sizeof why,
            "Hash#%s with a key of a different kind than the receiver's typed "
            "Hash (Ruby answers %s for the missing entry)", name,
            sp_streq(name, "values_at") ? "nil" : "a KeyError");
          cr_mark_unsupported(g, id, why);
          buf_puts(b, "nil");
          return 1;
        }
      }
    }
    const char *helper = sp_streq(name, "values_at") ? "sp_hash_values_at"
                                                     : "sp_hash_fetch_values";
    if (sp_streq(name, "values_at")) {
      g->uses_hash_values_at = 1;
      /* Every requested key is a literal key of the receiver's only hash
         literal, so Ruby's answer has no nil: taking the non-nilable helper
         keeps the element type an element read can bind (`values_at(k).each {
         |v| v << ... }`). */
      int hlit = cr_local_hash_literal(g, recv), present = hlit >= 0;
      for (int i = 0; present && i < argc; i++)
        if (!cr_hash_literal_has_key(g, hlit, argv[i])) present = 0;
      if (present) helper = "sp_hash_values_at_present";
    } else {
      g->uses_hash_fetch_values = 1;
      g->uses_key_error_key = 1;
    }
    buf_printf(b, "(%s(", helper);
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", [");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      if (boxed) buf_puts(b, "sp_box(");
      cr_emit_expr(g, argv[i], b);
      if (boxed) buf_puts(b, ")");
    }
    buf_puts(b, "])");
    if (block >= 0) cr_emit_block(b, g, block, 0, recv, "fetch_values");
    buf_puts(b, ")");
    return 1;
  }

  if (recv >= 0 && block < 0 && argc >= 1 && sp_streq(name, "dig")) {
    TyKind rt = comp_ntype(g->c, recv);
    int ci = ty_is_object(rt) ? ty_object_class(rt) : -1;
    if (ci >= 0 && ci < g->c->nclasses && g->c->classes[ci].is_struct) {
      buf_puts(b, "(begin\n");
      cr_emit_recv(g, recv, b);
      for (int i = 0; i < argc; i++) {
        buf_puts(b, "[");
        cr_emit_expr(g, argv[i], b);
        buf_puts(b, "]");
      }
      buf_puts(b, "\nrescue\nnil\nend)");
      g->uses_class_render_name_error = 1;
      return 1;
    }
  }

  /* A Struct's `values_at` is Ruby's member read: no arguments answer [], and a
     non-Integer argument raises TypeError ("no implicit conversion of Symbol
     into Integer"). Crystal's structs have no values_at. Only the statically
     decidable shapes are taken; an Integer/Range index list keeps the native
     path (a build error) until the member-value lowering exists. */
  /* Ruby's Array#values_at truncates a Float index, accepts a Range, and pads
     an out-of-range index with nil; Crystal's takes Ints only and raises. */
  if (recv >= 0 && block < 0 && sp_streq(name, "values_at") &&
      (ty_is_array(comp_ntype(g->c, recv)) || cr_recv_pin_kind(g, recv) == 1) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), argc)) {
    g->uses_values_at = 1;
    buf_puts(b, "sp_arr_values_at(");
    cr_emit_recv(g, recv, b);
    if (argc) { buf_puts(b, ", "); cr_emit_args(g, argv, argc, b); }
    buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0 && block < 0 && sp_streq(name, "values_at")) {
    TyKind rt = comp_ntype(g->c, recv);
    int ci = ty_is_object(rt) ? ty_object_class(rt) : -1;
    if (ci >= 0 && ci < g->c->nclasses && g->c->classes[ci].is_struct) {
      if (argc == 0) { buf_puts(b, "([] of SpValue)"); return 1; }
      int bad = 0;
      for (int i = 0; i < argc; i++) {
        TyKind at = comp_ntype(g->c, argv[i]);
        if (at == TY_SYMBOL || at == TY_STRING) bad = 1;
      }
      if (bad) {
        buf_puts(b, "(raise TypeError.new(\"no implicit conversion of Symbol into Integer\"))");
        g->uses_class_render_type_error = 1;
        return 1;
      }
    }
  }

  /* Ruby's Kernel#at_exit answers the Proc it registered (and runs it at
     exit); Crystal's at_exit answers nil. Register the block through a helper
     that returns it as a Proc. */
  if (recv < 0 && block >= 0 && argc == 0 && sp_streq(name, "at_exit") &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    buf_puts(b, "sp_at_exit_register");
    cr_emit_block(b, g, block, 0, -1, NULL);
    g->uses_at_exit_proc = 1;
    return 1;
  }

  /* Ruby's Kernel#puts FLATTENS an Array argument and prints each element on
     its own line (recursively); Crystal's puts prints the Array's inspect on
     one line. A statically-Array argument goes through the flattening helper
     (a nil element prints an empty line, as Ruby does). */
  if (recv < 0 && block < 0 && argc == 1 && sp_streq(name, "puts") &&
      (ty_is_array(comp_ntype(g->c, argv[0])) ||
       nt_kind(g->nt, argv[0]) == NK_ArrayNode) &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    buf_puts(b, "sp_puts(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    g->uses_puts_array = 1;
    return 1;
  }

  /* A String Range whose BOTH endpoints are literal digit strings walks
     numerically in Ruby ("9".."11" is 9,10,11); Crystal compares
     lexicographically and answers nothing. The literal all-digit shape is
     decidable here, so `to_a` and `each` (block or blockless -- the latter is
     the desugared `String#upto`) take the numeric helper. */
  if (recv >= 0 && cr_numeric_str_range(g, recv) &&
      ((block < 0 && argc == 0 && sp_streq(name, "to_a")) ||
       sp_streq(name, "each"))) {
    buf_puts(b, "sp_str_upto_digits(");
    cr_emit_expr(g, nt_ref(g->nt, recv, "left"), b);
    buf_puts(b, ", ");
    cr_emit_expr(g, nt_ref(g->nt, recv, "right"), b);
    buf_puts(b, ", ");
    buf_puts(b, nt_range_excl(g->nt, recv) ? "true" : "false");
    buf_puts(b, ")");
    g->uses_str_digits = 1;
    if (sp_streq(name, "each")) {
      if (block >= 0) { buf_puts(b, ".each"); cr_emit_block(b, g, block, 0, recv, "each"); }
      else buf_puts(b, ".each()");
    }
    return 1;
  }

  /* Shapes the target deliberately does not model. Refusing them at the Ruby
     line is the honest state; emitting them produced a Crystal build error with
     no indication that the feature is out of subset. */
  if (rconst && sp_streq(rconst, "ENV") && sp_streq(name, "delete") && block >= 0) {
    cr_mark_unsupported(g, id,
      "ENV.delete with a block (Crystal's ENV.delete takes no block)");
    buf_puts(b, "nil");
    return 1;
  }
  if (rconst && (sp_streq(rconst, "Thread") || sp_streq(rconst, "Fiber")) &&
      sp_streq(name, "new") && comp_class_index(g->c, rconst) < 0) {
    cr_mark_unsupportedf(g, id,
      "%s.new (Thread/Fiber are outside the Crystal subset)", rconst);
    buf_puts(b, "nil");
    return 1;
  }
  if (rconst && sp_streq(rconst, "Fiber") && comp_class_index(g->c, rconst) < 0 &&
      (sp_streq(name, "[]") || sp_streq(name, "[]="))) {
    cr_mark_unsupported(g, id,
      "Fiber storage access (Fiber is outside the Crystal subset)");
    buf_puts(b, "nil");
    return 1;
  }

  if (rconst && sp_streq(rconst, "File") && sp_streq(name, "join")) {
    buf_puts(b, "File.join(");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
      buf_puts(b, ".to_s");
    }
    buf_puts(b, ")");
    return 1;
  }

  /* A LITERAL receiver concatenated with an array that may hold nil (or a
     foreign element kind) needs the widened element spelling: Crystal's
     `Array(Int64)#concat(Array(Int64?))` does not build, while Ruby simply
     grows the array. `([2] of Int64?).concat([1, nil])` is exact (probed for
     Int64?, String? and Float64?, single- and multi-argument). A non-literal
     receiver keeps its declaration and the old spelling. */
  if (recv >= 0 && argc >= 1 && block < 0 && sp_streq(name, "concat") &&
      nt_kind(g->nt, recv) == NK_ArrayNode &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind rt = comp_ntype(g->c, recv);
    const char *el = NULL;
    if (rt == TY_INT_ARRAY) el = "Int64";
    else if (rt == TY_FLOAT_ARRAY) el = "Float64";
    else if (rt == TY_STR_ARRAY) el = "String";
    int widen = 0;
    for (int i = 0; el && i < argc; i++) {
      TyKind at = comp_ntype(g->c, argv[i]);
      if (at != rt) widen = 1;
    }
    if (widen) {
      if (argc >= 2) {
        g->uses_concat_n = 1;
        buf_puts(b, "sp_concat_n((");
      } else {
        buf_puts(b, "((");
      }
      cr_emit_recv(g, recv, b);
      buf_printf(b, " of %s?)", el);
      for (int i = 0; i < argc; i++) {
        buf_puts(b, argc >= 2 ? ", " : ".concat(");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, argc >= 2 ? ")" : "))");
      return 1;
    }
  }

  /* `concat` onto the BOXED carrier (a widened literal or pinned empty array):
     Crystal's Array(SpValue)#concat needs an Array(SpValue), so a concrete
     argument's elements are boxed through the helper. Ruby answers the
     receiver, which the helper preserves. A multi-argument call keeps the
     sp_concat_n path above (it takes tuples); this arm is the measured
     one-argument widening shape. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "concat") &&
      cr_recv_pin_kind(g, recv) == 1 &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    g->uses_concat_any = 1;
    buf_puts(b, "sp_concat_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A Struct constructor that does not pass every member: Ruby leaves the
     omitted ones nil (`Rec.new` on `Struct.new(:id, :name)` answers a Rec whose
     members are nil), which needs every member declared `T?` -- a change to the
     struct value model. Name the shape instead of shipping Crystal's
     "wrong number of arguments". */
  if (recv >= 0 && block < 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *rn = nt_str(g->nt, recv, "name");
    int sci = rn ? comp_class_index(g->c, rn) : -1;
    if (sci >= 0 && sci < g->c->nclasses && g->c->classes[sci].is_struct &&
        !g->c->classes[sci].is_data && argc != g->c->classes[sci].nivars) {
      cr_mark_unsupported(g, id,
        "a Struct constructor that does not pass every member (Ruby leaves the "
        "omitted ones nil; Crystal's synthesized constructor requires them)");
      buf_puts(b, "nil");
      return 1;
    }
  }

  /* Crystal's `Hash.new` with a default BLOCK cannot infer K/V. For a hash the
     analyzer left poly the boxed carrier is the honest spelling (its reads box
     the key, its stores go through sp_hash_store_any); a concrete hash spells
     its own type. */
  if (block >= 0 && recv >= 0 && argc == 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "", "Hash") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    Buf ht; memset(&ht, 0, sizeof ht);
    if (cr_map_type(g, comp_ntype(g->c, id), &ht) && ht.p &&
        strncmp(ht.p, "Hash(", 5) == 0) {
      buf_printf(b, "%s.new", ht.p);
    } else {
      buf_puts(b, "Hash(SpValue, SpValue).new");
    }
    free(ht.p);
    cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }

  /* A SETTER on a POLY receiver: only some classes in the union have the
     writer, and Ruby raises NoMethodError on the others (`obj.x = v` with
     `obj : Foo | Bar`, Bar having no `x`). A bare call is a build error in
     Crystal, so dispatch per class; the else arm raises Ruby's error. The
     receiver must be a side-effect-free read (it is emitted more than once). */
  if (recv >= 0 && argc == 1 && block < 0 && srt == TY_POLY &&
      name && strlen(name) > 1 && name[strlen(name) - 1] == '=' &&
      /* a comparison operator (`==`, `===`, `!=`, `<=`, `>=`) is not a setter */
      strchr("=!<>", name[strlen(name) - 2]) == NULL &&
      nt_kind(g->nt, recv) == NK_LocalVariableReadNode &&
      !cr_node_is_spvalue(g, recv)) {
    char wn[128];
    snprintf(wn, sizeof wn, "%s", name);
    wn[strlen(wn) - 1] = 0;
    /* A class answers the writer either through `attr_writer`/`attr_accessor`
       (recorded in writers[]) or through its own `def x=(v)`. */
    char wf[136];
    snprintf(wf, sizeof wf, "%s=", wn);
    int any = 0;
    for (int i = 0; i < g->c->nclasses && !any; i++) {
      ClassInfo *cl = &g->c->classes[i];
      for (int k = 0; k < cl->nwriters; k++)
        if (cl->writers[k] && sp_streq(cl->writers[k], wn)) { any = 1; break; }
      for (int q = 1; !any && q < g->c->nscopes; q++) {
        Scope *qs = &g->c->scopes[q];
        if (qs->class_id == i && !qs->is_cmethod && qs->name && sp_streq(qs->name, wf))
          any = 1;
      }
    }
    if (any) {
      g->uses_no_method_error = 1;
      buf_puts(b, "(case ");
      cr_emit_recv(g, recv, b);
      for (int i = 0; i < g->c->nclasses; i++) {
        ClassInfo *cl = &g->c->classes[i];
        int has = 0;
        for (int k = 0; k < cl->nwriters; k++)
          if (cl->writers[k] && sp_streq(cl->writers[k], wn)) { has = 1; break; }
        for (int q = 1; !has && q < g->c->nscopes; q++) {
          Scope *qs = &g->c->scopes[q];
          if (qs->class_id == i && !qs->is_cmethod && qs->name && sp_streq(qs->name, wf))
            has = 1;
        }
        if (!has) continue;
        char cb[256];
        cr_class_type_name(cl->name, 0, cb, sizeof cb);
        buf_printf(b, " when %s then ", cb);
        cr_emit_recv(g, recv, b);
        buf_printf(b, ".%s = ", wn);
        cr_emit_expr(g, argv[0], b);
      }
      buf_printf(b, " else raise NoMethodError.new(\"undefined method '%s=' for an "
                    "instance of \" + ", wn);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".class.to_s) end)");
      return 1;
    }
  }

  /* Ruby's `concat` takes any number of arguments (String#concat appends each,
     Array#concat appends each array) and answers the receiver; Crystal's
     SpStr#concat and Array#concat take ONE. Fold the multi-argument form into a
     chain of one-argument calls, which is exact in both languages. */
  if (recv >= 0 && argc >= 2 && block < 0 && sp_streq(name, "concat") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    /* Each argument is snapshotted BEFORE any append: `a.concat(a, a)` appends
       the receiver's contents twice (6 elements), while a plain chain would
       append the grown receiver (8). sp_concat_n dups every argument first.
       A PINNED (boxed) array receiver needs the boxing overload: its declared
       element is SpValue, so a concrete argument's elements must be boxed. */
    int pinned = cr_recv_pin_kind(g, recv) == 1;
    if (pinned) g->uses_concat_n_any = 1;
    else g->uses_concat_n = 1;
    buf_puts(b, pinned ? "sp_concat_n_any(" : "sp_concat_n(");
    cr_emit_recv(g, recv, b);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }

  /* A String|SpStr parameter's append dispatches on the runtime arm. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "<<") &&
      cr_read_is_spstr_param(g, recv)) {
    buf_puts(b, "sp_str_shovel(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "[]") &&
      !cr_user_method_ok(g, name, srt, 0) &&
      !cr_value_is_spstr(g, recv) && !cr_read_is_spstr(g, recv) &&
      (cr_read_may_spstr(g, recv) || cr_value_may_spstr(g, recv))) {
    buf_puts(b, "sp_mut_index(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* A value that may be an SpStr in a mixed union needs runtime dispatch for
     these mutators; a plain array/poly receiver must not take this path. */
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      (cr_read_may_spstr(g, recv) || cr_value_may_spstr(g, recv))) {
    if (sp_streq(name, "<<") && argc == 1 && block < 0) {
      buf_puts(b, "sp_mut_shovel(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "concat") && argc == 1 && block < 0) {
      buf_puts(b, "sp_mut_concat(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (sp_streq(name, "upcase!") && argc == 0 && block < 0) {
      buf_puts(b, "sp_mut_upcase(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
  }

  /* A mutable SpStr local/block parameter answers the Ruby in-place mutators
     directly. This runs before the String immutability and index specials so
     `s << x`, `s[i] = x`, `s.upcase!` reach SpStr's methods. */
  if (recv >= 0 && cr_read_is_spstr(g, recv) && cr_spstr_mutator(name) &&
      (block < 0 || sp_streq(name, "sub!") || sp_streq(name, "gsub!"))) {
    if (sp_streq(name, "[]") && argc == 1) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, "[");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, "]");
      return 1;
    }
    if (sp_streq(name, "[]=") && argc == 2) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, "[");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, "] = ");
      cr_emit_expr(g, argv[1], b);
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s(", name);
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }

  /* Remaining name/arity gaps where Crystal's pair/enumeration model has no
     exact equivalent. Each is a named refusal rather than a build error; a
     later value-model rung can turn the individual shape back on. */
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      (ty_is_array(srt) || ty_is_obj_array(srt)) &&
      (sp_streq(name, "assoc") || sp_streq(name, "rassoc"))) {
    cr_mark_unsupportedf(g, id,
      "Array#%s (Crystal has no pair-search; the pair element shape differs)",
      name);
    buf_puts(b, "nil");
    return 1;
  }
  /* Struct#values_at is Ruby's member-index surface: Float offsets truncate
     toward zero, a Range expands, an out-of-range offset raises IndexError with
     Ruby's text ("offset 3 too large for struct(size:3)") and a non-integer
     raises TypeError. The synthesized struct class has none of it and Crystal's
     argument model cannot take a Float index, so name the shape. */
  if (recv >= 0 && block < 0 && sp_streq(name, "values_at") &&
      cr_ty_is_struct_class(g, srt) && !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupported(g, id, "Struct#values_at (Ruby's member-index surface — "
                              "Float offsets truncated, Range expansion and its "
                              "exact IndexError/TypeError text — is not modeled)");
    buf_puts(b, "nil");
    return 1;
  }
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      (srt == TY_RANGE || srt == TY_STR_RANGE || srt == TY_FLOAT_RANGE) &&
      sp_streq(name, "overlap?")) {
    cr_mark_unsupported(g, id,
      "Range#overlap? (Crystal 1.21 has no Range overlap predicate)");
    buf_puts(b, "nil");
    return 1;
  }
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      ty_is_hash(srt) && sp_streq(name, "sort")) {
    cr_mark_unsupported(g, id,
      "Hash#sort (Crystal's Hash has no sort; its pairs are Tuples, not Ruby's Arrays)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's Range#include?/#member? on a STRING range is the succ walk, not
     `cover?`: `("a".."c").include?("bb")` is false while cover? is true, and
     `("A".."c").include?("_")` is true through the walk's `[`..`_` steps. The
     walk's stepping is Ruby's own (it does not match String#succ for an
     uppercase letter: "Z" steps to "[" in the walk but String#succ gives "AA"),
     so it cannot be reproduced with Crystal's succ; Crystal's Range has only
     `includes?` (= cover?), which would answer differently. Name the shape. */
  if (recv >= 0 && block < 0 && argc == 1 && srt == TY_STR_RANGE &&
      sp_streq(name, "member?") &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupported(g, id, "Range#include?/#member? on a String range "
                              "(Ruby walks the String#upto chain; its stepping "
                              "differs from String#succ and Crystal's Range has "
                              "only cover? semantics)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's Hash#sort / #min / #max / #sort_by answer the hash's PAIRS as two-element
     Arrays (sorted/compared element-wise), while Crystal's Hash has none of
     them and enumerates Tuples (which render as `{k, v}`). The pairs are
     materialized as Arrays. The RECEIVER's analyzer type is often poly (a hash
     read out of a container), so the arm also asks the fresh-literal probe: a
     constant-index read of an array literal whose element is a hash IS a hash.
     `min?`/`max?` match Ruby's nil on an empty hash; `sort_by` must run on the
     Tuple array (a two-parameter block auto-splats a Tuple) and maps to Arrays
     afterwards. */
  {
    int hashish = ty_is_hash(srt);
    /* Follow a local bound to a constant-index read of an array literal: the
       analyzer types such a binding poly (the literal's elements differ), but
       the element at that index IS the hash this call runs on. */
    int probe = recv;
    for (int hop = 0; !hashish && probe >= 0 && hop < 2; hop++) {
      if (nt_kind(g->nt, probe) == NK_LocalVariableReadNode) {
        const char *ln = nt_str(g->nt, probe, "name");
        Scope *ls = comp_scope_of(g->c, probe);
        int next = -1;
        for (int w = 0; ln && w < g->nt->count && next < 0; w++) {
          if (nt_kind(g->nt, w) != NK_LocalVariableWriteNode) continue;
          const char *wn = nt_str(g->nt, w, "name");
          if (!wn || !sp_streq(wn, ln)) continue;
          if (ls && comp_scope_of(g->c, w) != ls) continue;
          next = nt_ref(g->nt, w, "value");
        }
        probe = next;
        continue;
      }
      const char *rn0 = nt_kind(g->nt, probe) == NK_CallNode
                            ? nt_str(g->nt, probe, "name") : NULL;
      int arecv = rn0 && sp_streq(rn0, "[]") ? nt_ref(g->nt, probe, "receiver") : -1;
      int ai = 0;
      const int *aargs = arecv >= 0 ? call_args(g->nt, probe, &ai) : NULL;
      if (arecv < 0 || ai != 1 || nt_kind(g->nt, arecv) != NK_ArrayNode ||
          nt_kind(g->nt, aargs[0]) != NK_IntegerNode) break;
      int n0 = 0; const int *els0 = nt_arr(g->nt, arecv, "elements", &n0);
      long long v0 = nt_int(g->nt, aargs[0], "value", 0);
      if (v0 < 0) v0 += n0;
      if (v0 < 0 || v0 >= n0 || nt_kind(g->nt, els0[v0]) != NK_HashNode) break;
      hashish = 1;
    }
    if (hashish && recv >= 0 && !cr_user_method_ok(g, name, srt, 0) && argc == 0 &&
        (block < 0 ? (sp_streq(name, "sort") || sp_streq(name, "min") ||
                      sp_streq(name, "max"))
                   : sp_streq(name, "sort_by"))) {
      char tz[32];
      snprintf(tz, sizeof tz, "__spkv%d", g->tmp_seq++);
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      if (sp_streq(name, "sort_by")) {
        buf_puts(b, ").to_a.sort_by");
        cr_emit_block(b, g, block, 0, recv, "sort_by");
        buf_printf(b, ".map { |%s| [%s[0], %s[1]] }", tz, tz, tz);
        return 1;
      }
      buf_printf(b, ").to_a.map { |%s| [%s[0], %s[1]] }", tz, tz, tz);
      if (sp_streq(name, "min")) buf_puts(b, ".min?");
      else if (sp_streq(name, "max")) buf_puts(b, ".max?");
      else buf_puts(b, ".sort");
      return 1;
    }
  }
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      ty_is_array(srt) && sp_streq(name, "concat") && argc > 1) {
    cr_mark_unsupported(g, id,
      "Array#concat with several arguments (Crystal's concat takes one; Ruby snapshots aliases)");
    buf_puts(b, "nil");
    return 1;
  }
  if (recv >= 0 && !cr_user_method_ok(g, name, srt, 0) &&
      ty_is_array(srt) && sp_streq(name, "fetch") && argc == 1 &&
      comp_ntype(g->c, argv[0]) == TY_BOOL) {
    cr_mark_unsupported(g, id,
      "Array#fetch with a Bool index (Ruby raises TypeError; Crystal's fetch takes an Int and a default)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Pure spelling gaps in the Crystal stdlib. Each has a direct equivalent
     whose Ruby semantics are identical for the shape gated here; a shape
     outside the gate falls through to the existing allowlist/refusal path. */

  /* Hash#each_pair is Hash#each's alias in Ruby. Crystal's Hash has no
     each_pair, but Hash#each yields the same {K,V} pair, so a plain two-param
     block auto-splats exactly as Ruby's pair yield does. A one-param block
     would receive a Tuple rather than Ruby's Array, and a blockless call would
     answer an Iterator rather than an Enumerator, so those stay for the
     Enumerator/refusal work. */
  if (recv >= 0 && block >= 0 && sp_streq(name, "each_pair") &&
      ty_is_hash(srt) && !cr_user_method_ok(g, name, srt, 0) &&
      cr_block_is_plain_pair(g, block)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".each");
    cr_emit_block(b, g, block, 0, recv, "each_pair");
    return 1;
  }

  /* Crystal's blockless Int#upto/#downto builds an iterator whose stop test is
     `current == to`; with a Float endpoint that equality never holds, so the
     iterator runs until overflow (the test hangs). Ruby floors an upto Float
     limit and ceils a downto limit, which is exactly the integer endpoint the
     iterator wants. The block forms compare with < / > and already terminate.

     `Float::INFINITY` is the exception: floor/ceil/to_i raises OverflowError
     before the iterator is even built. Ruby's `n.upto(Float::INFINITY)` is an
     endless ascending enumerator and `n.downto(-Float::INFINITY)` an endless
     descending one; emit a lazy form (Crystal's endless Range, or a downto to
     Int64::MIN) that zip?/first consume only as far as needed. The opposite
     infinities are empty in Ruby and keep the existing path (they raise here,
     as before). */
  if (recv >= 0 && block < 0 && argc == 1 &&
      (sp_streq(name, "upto") || sp_streq(name, "downto")) &&
      srt == TY_INT && comp_ntype(g->c, argv[0]) == TY_FLOAT) {
    int isign = cr_float_inf_sign(g, argv[0]);
    if (isign > 0 && sp_streq(name, "upto")) {
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, "..nil)");
      return 1;
    }
    if (isign < 0 && sp_streq(name, "downto")) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".downto(Int64::MIN)");
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s((", name);
    cr_emit_expr(g, argv[0], b);
    buf_printf(b, ").%s.to_i)", sp_streq(name, "upto") ? "floor" : "ceil");
    return 1;
  }

  if (recv >= 0 && argc == 2 && sp_streq(name, "store") &&
      ty_is_hash(srt) && !cr_user_method_ok(g, name, srt, 0)) {
    int pk = cr_recv_pin_kind(g, recv);
    cr_emit_recv(g, recv, b);
    buf_puts(b, "[");
    if (pk == 2) cr_emit_boxed(g, argv[0], b);
    else         cr_emit_expr(g, argv[0], b);
    buf_puts(b, "] = ");
    if (pk == 2) cr_emit_boxed(g, argv[1], b);
    else         cr_emit_expr(g, argv[1], b);
    return 1;
  }

  /* An empty hash argument to merge!/update has no inferred K/V in a
     value-position argument, so the generic emitter spells the boxed
     Hash(SpValue, SpValue).new -- which cannot merge into a concrete
     Hash(Symbol, Int64). sp_merge_empty keeps the receiver's own concrete type. */
  if (recv >= 0 && argc == 1 && block < 0 &&
      (sp_streq(name, "merge!") || sp_streq(name, "update")) &&
      !cr_user_method_ok(g, name, srt, 0) &&
      nt_kind(g->nt, argv[0]) == NK_HashNode) {
    int en = 0;
    nt_arr(g->nt, argv[0], "elements", &en);
    if (en == 0) {
      buf_puts(b, "sp_merge_empty(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
  }

  /* A poly-hash PARAMETER's key/value kinds are a union: Ruby widens the hash
     on `merge!`, while Crystal's Hash(K, V) is invariant, so merging a literal
     of a different kind cannot type check. Name it (the empty literal case is
     handled above by sp_merge_empty). */
  if (recv >= 0 && block < 0 && argc >= 1 &&
      (sp_streq(name, "merge!") || sp_streq(name, "update")) &&
      (cr_recv_poly_hash_param(g, recv) ||
       comp_ntype(g->c, recv) == TY_POLY_POLY_HASH)) {
    int any_lit = 0;
    for (int i = 0; i < argc && !any_lit; i++) {
      if (nt_kind(g->nt, argv[i]) != NK_HashNode) continue;
      int en = 0;
      nt_arr(g->nt, argv[i], "elements", &en);
      if (en > 0) any_lit = 1;
    }
    if (any_lit) {
      cr_mark_unsupported(g, id, "a merge!/update of a hash literal into a "
                                "widened hash parameter (Ruby widens the kinds; "
                                "Crystal's Hash(K, V) is invariant)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* Ruby's Hash#update without a block is merge! (both answer self and merge
     the argument's entries in argument order). The block form's callback is
     Ruby's |key, old, new| while Crystal's update yields only the old value, so
     that shape is left to the ordinary gate. */
  if (recv >= 0 && argc >= 1 && block < 0 && sp_streq(name, "update") &&
      ty_is_hash(srt) && !cr_user_method_ok(g, name, srt, 0)) {
    /* Ruby's update takes several hashes (3.x) and folds them in argument
       order; merge! answers self, so a chain is the same fold. */
    for (int i = 0; i < argc; i++) {
      if (i == 0) cr_emit_recv(g, recv, b);
      buf_puts(b, ".merge!(");
      cr_emit_expr(g, argv[i], b);
      buf_puts(b, ")");
    }
    return 1;
  }

  /* Kernel#warn has no Crystal top-level method. Ruby renders each argument
     like puts, recursively flattening Arrays (an empty Array prints nothing)
     and printing nil as an empty line; sp_warn reproduces that. A user-defined
     warn still wins. */
  if (recv < 0 && sp_streq(name, "warn") &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    if (argc == 0) {
      buf_puts(b, "sp_warn(nil)");
      return 1;
    }
    if (argc == 1) {
      buf_puts(b, "sp_warn(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    buf_puts(b, "begin ");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, "; ");
      buf_puts(b, "sp_warn(");
      cr_emit_expr(g, argv[i], b);
      buf_puts(b, ")");
    }
    buf_puts(b, "; nil end");
    return 1;
  }

  /* Integer#truncate with no precision is self in Ruby; Crystal has no
     Integer#truncate at all. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "truncate") &&
      (srt == TY_INT || srt == TY_BIGINT) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_expr(g, recv, b);
    return 1;
  }

  /* Ruby's String.new(str) is a mutable copy of str. Crystal's String.new
     takes a Pointer and rejects a String argument, so the mutable SpStr copy
     carries Ruby's String mutability. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "String") &&
      (comp_ntype(g->c, argv[0]) == TY_STRING ||
       comp_ntype(g->c, argv[0]) == TY_STRBUF)) {
    buf_puts(b, "SpStr.new(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's Array.new(array) is a shallow copy of that array, of whatever
     element kind. Crystal's Array.new takes a size (and a bare `Array` has no
     element type to instantiate), so the copy is `dup` -- same elements, new
     array, which is the identity Ruby gives it. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Array") &&
      (ty_is_array(comp_ntype(g->c, argv[0])) ||
       ty_is_obj_array(comp_ntype(g->c, argv[0])) ||
       comp_ntype(g->c, argv[0]) == TY_POLY_ARRAY ||
       cr_recv_pin_kind(g, argv[0]) == 1)) {
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ".dup");
    return 1;
  }

  /* Array.new(arg) whose argument kind is not known at compile time: Ruby takes
     the array-copy form for an Array and the size form for an Integer, and the
     two spellings differ, so a union cannot be emitted without a run-time
     dispatch. Name it instead of emitting a call that cannot compile. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "new") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Array") &&
      (comp_ntype(g->c, argv[0]) == TY_POLY ||
       comp_ntype(g->c, argv[0]) == TY_UNKNOWN)) {
    cr_mark_unsupported(g, id,
      "Array.new with an argument whose kind is unknown at compile time (Ruby "
      "copies an Array and counts an Integer; the two spellings differ)");
    buf_puts(b, "Array(SpValue).new");
    return 1;
  }

  /* sort / sort! over a POLY array: its element type is a union (or the boxed
     SpValue), so Crystal's `<=>` has no single definition and `sort` does not
     compile. Ruby compares the values and raises ArgumentError when two of them
     cannot be compared; sp_cmp_any is exactly that comparator. The sorted array
     itself keeps its type, so the call's result is unchanged. (Ruby's blockless
     min/max are NOT routed here: the faithful empty answer is nil, and a nilable
     result breaks the concrete use sites these programs already have.) */
  if (recv >= 0 && block < 0 && argc == 0 && srt == TY_POLY_ARRAY &&
      (sp_streq(name, "sort") || sp_streq(name, "sort!") ||
       ((sp_streq(name, "min") || sp_streq(name, "max")) &&
        g->cur_ctx.value == 0)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_cmp_any = 1;
    cr_emit_recv(g, recv, b);
    buf_puts(b, sp_streq(name, "sort!") ? ".sort!" : ".sort");
    buf_puts(b, " { |__spcx, __spcy| sp_cmp_any(__spcx, __spcy) }");
    /* A DISCARDED min/max only has to raise like Ruby when two elements cannot
       be compared, so the sorted end with the nilable empty answer is enough;
       a USED min/max keeps its old emission, because Ruby's nil-for-empty
       answer would make every concrete use site nilable. */
    if (sp_streq(name, "min"))      buf_puts(b, ".first?");
    else if (sp_streq(name, "max")) buf_puts(b, ".last?");
    return 1;
  }

  /* `sort_by` with a block over a POLY array: Crystal's sort_by compares its
     keys with `<=>`, which a union key type has no single definition for (the
     failure lands inside Crystal's own Number#<=>). Ruby's sort_by is a stable
     Schwartzian transform that calls the key block once per element in input
     order; sp_sort_by_any spells exactly that with the Ruby comparator, so an
     incomparable key pair raises ArgumentError as it does in Ruby. */
  if (recv >= 0 && argc == 0 && block >= 0 &&
      (ty_is_array(srt) || ty_is_obj_array(srt) || srt == TY_POLY_ARRAY) &&
      sp_streq(name, "sort_by") && !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_cmp_any = 1;
    g->uses_sort_by_any = 1;
    buf_puts(b, "sp_sort_by_any(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ") ");
    cr_emit_block(b, g, block, 0, recv, "sort_by");
    return 1;
  }

  /* A blockless `map` on a concrete Array answers a lazy Enumerator in Ruby.
     Crystal's Array#map requires a block, and the Enumerator the backend models
     is eager (it materializes), so the lazy chain this call starts has no
     faithful spelling: name it instead of emitting a call that cannot compile. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "map") &&
      (ty_is_array(srt) || ty_is_obj_array(srt) || srt == TY_POLY_ARRAY) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupported(g, id,
      "a blockless `map` (Ruby answers a lazy Enumerator; Crystal's Array#map "
      "requires a block and the backend's Enumerator is eager)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's Array#zip with no arguments puts each element in its own
     one-element Array; Crystal's zip requires at least one other enumerable. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "zip") &&
      (ty_is_array(srt) || ty_is_obj_array(srt)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    char z[32];
    snprintf(z, sizeof z, "__cr_z%d", g->tmp_seq++);
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".map { |%s| [%s] }", z, z);
    return 1;
  }

  /* A one-sided Range answers Ruby's rules, not Crystal's: `(..5).max` is 5,
     counting one is Infinity, but `first`/`min` on a beginless range and
     `last`/`max` on an endless one raise RangeError, and `to_a` on a beginless
     one raises TypeError ("can't iterate from NilClass"). */
  if (recv >= 0 && block < 0 && argc == 0) {
    int rbl = 0, rel = 0;
    int rng = cr_one_sided_range(g, recv, &rbl, &rel);
    if (rng >= 0) {
      const char *rerr = NULL;
      int rtype = 0;
      if (sp_streq(name, "max")) {
        if (rbl) { cr_emit_expr(g, nt_ref(g->nt, rng, "right"), b); return 1; }
        if (rel) rerr = "cannot get the maximum of endless range";
      } else if (sp_streq(name, "min")) {
        if (rbl) rerr = "cannot get the minimum of beginless range";
      } else if (sp_streq(name, "first")) {
        if (rbl) rerr = "cannot get the first element of beginless range";
      } else if (sp_streq(name, "last")) {
        if (rel) rerr = "cannot get the last element of endless range";
      } else if (sp_streq(name, "minmax")) {
        if (rbl) rerr = "cannot get the minimum of beginless range";
        else if (rel) rerr = "cannot get the maximum of endless range";
      } else if (sp_streq(name, "to_a")) {
        if (rbl) rtype = 1;
      } else if (sp_streq(name, "count")) {
        buf_puts(b, "Float64::INFINITY");
        return 1;
      }
      if (rerr) {
        g->uses_range_error = 1;
        buf_printf(b, "(raise RangeError.new(\"%s\"))", rerr);
        return 1;
      }
      if (rtype) {
        g->uses_range_error = 1;
        buf_puts(b, "(raise TypeError.new(\"can't iterate from NilClass\"))");
        return 1;
      }
    }
  }
  /* Ruby's Range#size counts an infinite or endless end as Float::INFINITY;
     Crystal's `size` converts the end to Int64 and raises Arithmetic overflow
     for `(1..Float::INFINITY)`. Answer Ruby's value. */
  if (recv >= 0 && argc == 0 && block < 0 &&
      (sp_streq(name, "size") || sp_streq(name, "length")) &&
      (srt == TY_RANGE || srt == TY_FLOAT_RANGE) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_range_size = 1;
    buf_puts(b, "sp_range_size(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Enumerable#take(n) on a blockless each_line/each_char/each_byte
     enumerator is an ARRAY of the first n; Crystal's iterator `first(n)` is a
     lazy iterator, so materialize it. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "take") &&
      nt_kind(g->nt, recv) == NK_CallNode && nt_ref(g->nt, recv, "block") < 0) {
    const char *ern = nt_str(g->nt, recv, "name");
    if (ern && (sp_streq(ern, "each_line") || sp_streq(ern, "each_char") ||
                sp_streq(ern, "each_byte"))) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".first(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").to_a");
      return 1;
    }
  }
  /* Ruby's `x.to_s(base)` on a boxed value: Integer renders in that base, every
     other receiver raises ArgumentError (Integer#to_s is the only one taking a
     base). Crystal's SpValue#to_s takes an IO, so the call does not compile. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "to_s") &&
      (comp_ntype(g->c, recv) == TY_POLY || cr_node_is_spvalue(g, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    g->uses_to_s_base = 1;
    buf_puts(b, "sp_to_s_base(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* An equality SCAN (`include?`/`index`/`rindex`) whose argument is a boxed
     (poly) value needs Ruby's equality between a boxed value and the element;
     the emitted comparison answers false instead. Refuse by name. */
  if (recv >= 0 && block < 0 && argc == 1 &&
      (sp_streq(name, "include?") || sp_streq(name, "index") ||
       sp_streq(name, "rindex")) &&
      comp_ntype(g->c, argv[0]) == TY_POLY &&
      comp_ntype(g->c, recv) == TY_STR_ARRAY &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    cr_mark_unsupported(g, id,
      "include?/index with a boxed (poly) argument on an array: Ruby's equality "
      "against a boxed value has no Crystal form here");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's Array#take(n) is Crystal's first(n). A negative count raises
     ArgumentError in both; Crystal's message differs (the ledger's
     error-message-text family), but the shape is no longer a build error. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "take") &&
      (ty_is_array(srt) || ty_is_obj_array(srt) ||
       srt == TY_RANGE || srt == TY_FLOAT_RANGE) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".first(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's IO#print with no arguments prints nothing and answers nil; Crystal's
     IO#print requires at least one argument. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "print") &&
      srt == TY_IO && !cr_user_method_ok(g, name, srt, 0)) {
    buf_puts(b, "nil");
    return 1;
  }
  if (recv < 0 && argc == 0 && block < 0 && sp_streq(name, "print") &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's String#start_with? / #end_with? accept several candidate Strings
     and OR them; Crystal's take exactly one. Zero candidates answer false. */
  if (recv >= 0 && block < 0 && argc != 1 &&
      (srt == TY_STRING || srt == TY_STRBUF || srt == TY_POLY ||
       srt == TY_UNKNOWN) &&
      (sp_streq(name, "start_with?") || sp_streq(name, "end_with?")) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    if (argc == 0) {
      buf_puts(b, "false");
      return 1;
    }
    int all_str = 1;
    for (int i = 0; i < argc; i++)
      if (comp_ntype(g->c, argv[i]) != TY_STRING &&
          comp_ntype(g->c, argv[i]) != TY_STRBUF) all_str = 0;
    if (all_str) {
      buf_printf(b, "%s(", sp_streq(name, "start_with?")
                            ? "sp_str_starts_with_any"
                            : "sp_str_ends_with_any");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", [");
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, "])");
      return 1;
    }
  }

  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "read") &&
      srt == TY_IO && !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".gets_to_end");
    return 1;
  }

  /* Ruby's IO#read(n) answers up to n bytes as a String, or nil at EOF;
     Crystal's IO#read takes a Slice and answers the byte count. sp_io_read
     keeps Ruby's nil/empty-string distinction. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "read") &&
      srt == TY_IO && !cr_user_method_ok(g, name, srt, 0)) {
    buf_puts(b, "sp_io_read(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's IO#write(String) answers the number of bytes written; Crystal's
     IO#write takes a Slice and answers Nil. sp_io_write bridges both. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "write") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    /* Ruby's IO#write takes ANY object and writes its to_s (`$stdout.write(99)`
       writes "99"); Crystal's takes a Slice or our SpStr, so a non-String
       argument goes through to_s first. */
    buf_puts(b, "sp_io_write(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    TyKind wat = comp_ntype(g->c, argv[0]);
    if (wat == TY_STRING || wat == TY_STRBUF) {
      cr_emit_expr(g, argv[0], b);
    } else {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").to_s");
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's IO#write accepts SEVERAL arguments, writing each in order and
     answering the total byte count; Crystal's takes exactly one. */
  if (recv >= 0 && argc >= 2 && block < 0 && sp_streq(name, "write") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_io_write_many = 1;
    buf_puts(b, "sp_io_write_many(");
    cr_emit_recv(g, recv, b);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's IO#pid answers the child's pid for a pipe opened by popen and nil
     for a regular file; on a CLOSED stream it raises IOError "closed stream".
     Crystal has no `pid`, and the model carries no child pids, so the answer is
     Ruby's nil — after Ruby's own closed-stream check. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "pid") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    g->uses_io_pid = 1;
    buf_puts(b, "sp_io_pid(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's IO#fileno answers the descriptor number; Crystal spells it `fd`. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "fileno") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".fd.to_i64");
    return 1;
  }
  /* Ruby's IO#sync reads the mode; Crystal spells the getter `sync?`. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "sync") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".sync?");
    return 1;
  }
  /* Ruby's IO#sync= takes ANY value: only its truthiness sets the mode, and
     Crystal's setter takes a Bool. A statically known non-nil, non-false kind
     is always true; nil is false; a Bool (or nilable Bool) compares to true. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "sync=") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".sync = ");
    TyKind sat = comp_ntype(g->c, argv[0]);
    if (sat == TY_BOOL) {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, " == true)");
    } else if (sat == TY_NIL) {
      buf_puts(b, "false");
    } else {
      buf_puts(b, "true");
    }
    return 1;
  }
  /* Ruby's IO#eof? answers whether the next read would hit EOF. Crystal's
     IO::FileDescriptor has no eof? (a peek-based test would consume or block on
     a pipe), so name the refusal rather than ship a build error. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "eof?") &&
      (srt == TY_IO || cr_recv_is_io_const(g, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupported(g, id, "IO#eof? (Crystal's IO has no non-consuming EOF "
                              "test for a pipe or terminal)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's Range#min(n)/max(n): the n smallest ascending / n largest
     descending, a beginless min and an endless max raise RangeError, and a
     Float-bounded range cannot be iterated (TypeError). Crystal has no such
     form, and its Enumerable fold compares a nil bound. */
  if (recv >= 0 && block < 0 && argc == 1 &&
      (sp_streq(name, "min") || sp_streq(name, "max")) &&
      (comp_ntype(g->c, recv) == TY_RANGE || comp_ntype(g->c, recv) == TY_FLOAT_RANGE ||
       comp_ntype(g->c, recv) == TY_STR_RANGE) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    g->uses_range_error = 1;
    g->uses_range_minmax = 1;
    buf_printf(b, "sp_range_%s_n(", name);
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Time.parse runs Date._parse, which accepts free-form dates ("Oct 9
     2026", "Fri, 09 Oct 2026 10:23:24 +0200", "10:23"). Crystal's Time.parse
     needs an explicit format, and the corpus oracle is live CRuby, so the call
     is refused by name rather than answered for a subset. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "parse") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Time")) {
    cr_mark_unsupported(g, id,
      "Time.parse (Ruby's Date._parse reads free-form dates; Crystal needs an "
      "explicit format)");
    buf_puts(b, "nil");
    return 1;
  }
  /* A Time compared with a non-Time object: Ruby answers false for `==`/`!=`,
     nil for `<=>`, and raises ArgumentError ("comparison of Time with 5
     failed") for the ordering operators. Crystal's Time#<=> takes only a Time,
     so the call does not compile. */
  if (recv >= 0 && block < 0 && argc == 1 && comp_ntype(g->c, recv) == TY_TIME &&
      comp_ntype(g->c, argv[0]) != TY_TIME &&
      comp_ntype(g->c, argv[0]) != TY_POLY &&
      comp_ntype(g->c, argv[0]) != TY_UNKNOWN &&
      (sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "<=>") ||
       sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") ||
       sp_streq(name, ">=")) &&
      !cr_user_method_ok(g, name, TY_TIME, 1)) {
    g->uses_time_cmp = 1;
    if (sp_streq(name, "!=")) buf_puts(b, "!");
    if (sp_streq(name, "==") || sp_streq(name, "!="))
      buf_puts(b, "sp_time_eq_other(");
    else if (sp_streq(name, "<=>"))
      buf_puts(b, "sp_time_cmp_nil(");
    else
      buf_puts(b, "sp_time_cmp_fail(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Time.utc / Time.local / Time.new validate their fields: an
     out-of-range month/day/hour/minute/second raises ArgumentError, while a
     valid but impossible day (Feb 30) normalizes and a 60th second rolls into
     the next minute. Crystal's Time.utc silently normalizes every field. */
  if (recv >= 0 && block < 0 && argc >= 2 && argc <= 6 &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Time") &&
      (sp_streq(name, "utc") || sp_streq(name, "local") || sp_streq(name, "new"))) {
    g->uses_time_ctor = 1;
    buf_printf(b, "sp_time_%s(", sp_streq(name, "utc") ? "utc" : "local");
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* `include Math` at the top level: a bare module function maps to Crystal's
     Math.<fn> (a user method of the name wins). */
  if (g->includes_math && recv < 0 && block < 0 && argc >= 1 &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    static const char *const math_fns[] = {
      "acos", "acosh", "asin", "asinh", "atan", "atan2", "atanh", "cbrt",
      "cos", "cosh", "erf", "erfc", "exp", "frexp", "gamma", "hypot",
      "ldexp", "lgamma", "log", "log10", "log2", "sin", "sinh", "sqrt",
      "tan", "tanh", NULL };
    for (int i = 0; math_fns[i]; i++)
      if (sp_streq(name, math_fns[i])) {
        buf_printf(b, "Math.%s(", name);
        for (int a = 0; a < argc; a++) {
          if (a) buf_puts(b, ", ");
          cr_emit_expr(g, argv[a], b);
        }
        buf_puts(b, ")");
        return 1;
      }
  }
  /* Ruby's Math.lgamma answers [log|Gamma(x)|, sign]; Crystal's answers the log
     alone. The sign helper is always emitted, so pair them, evaluating the
     argument once. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "lgamma") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Math")) {
    g->uses_math_f = 1;
    buf_puts(b, "(begin\n");
    buf_puts(b, "__sp_lg = sp_math_f(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")\n");
    buf_puts(b, "[Math.lgamma(__sp_lg), sp_lgamma_sign(__sp_lg)]\n");
    buf_puts(b, "end)");
    return 1;
  }
  /* Ruby's Math.<fn> accepts only a real Numeric: nil, a String, a Symbol or any
     other object raises TypeError ("can't convert nil into Float"). Crystal's
     Math casts with to_f64, which does not compile for a union. */
  if (recv >= 0 && block < 0 && argc >= 1 &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Math")) {
    TyKind mt = comp_ntype(g->c, argv[0]);
    if (mt != TY_INT && mt != TY_BIGINT && mt != TY_FLOAT) {
      g->uses_math_f = 1;
      buf_printf(b, "Math.%s(sp_math_f(", name);
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      for (int i = 1; i < argc; i++) {
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, ")");
      return 1;
    }
  }
  /* Ruby's IO#read(length, outbuf) / IO#pread(length, offset, outbuf) write
     into a caller-supplied String; with Ruby 4.0's frozen literals that raises
     FrozenError, a class Crystal has no counterpart for. Refuse by name. */
  if (recv >= 0 && block < 0 && comp_ntype(g->c, recv) == TY_IO &&
      (sp_streq(name, "read") || sp_streq(name, "pread")) && argc >= 2) {
    cr_mark_unsupported(g, id,
      "IO#read/#pread into a caller's outbuf (Ruby raises FrozenError for a "
      "frozen buffer, which Crystal has no exception for)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's Array#fill(value, start[, length]) coerces its START: nil means 0, a
     String raises TypeError, and a Range with a length raises too. Crystal's
     fill takes Ints only, and a pinned Array(SpValue) needs the value boxed. */
  /* A one-argument fill whose value is of a different element kind: Ruby
     replaces every element, so the array becomes heterogeneous, which a typed
     Crystal Array cannot represent (and the analyzer's poly_array receiver is
     still emitted with its concrete element type). Refuse at the call rather
     than emit `fill` and let Crystal reject it. */
  if (recv >= 0 && block < 0 && sp_streq(name, "fill") && argc == 1 &&
      cr_recv_pin_kind(g, recv) != 1 &&
      (srt == TY_INT_ARRAY || srt == TY_FLOAT_ARRAY || srt == TY_STR_ARRAY ||
       srt == TY_POLY_ARRAY) &&
      !cr_user_method_ok(g, name, srt, 1)) {
    TyKind vlt = comp_ntype(g->c, argv[0]);
    int same = (srt == TY_INT_ARRAY && vlt == TY_INT) ||
               (srt == TY_FLOAT_ARRAY && vlt == TY_FLOAT) ||
               (srt == TY_STR_ARRAY && (vlt == TY_STRING || vlt == TY_STRBUF)) ||
               (srt == TY_POLY_ARRAY && (vlt == TY_INT || vlt == TY_FLOAT ||
                                         vlt == TY_BIGINT));
    if (!same) {
      cr_mark_unsupported(g, id,
        "Array#fill with a value of a different element kind (Ruby widens the "
        "array; Crystal's typed Array cannot hold it)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  if (recv >= 0 && block < 0 && sp_streq(name, "fill") && argc >= 1 && argc <= 3 &&
      (ty_is_array(comp_ntype(g->c, recv)) || cr_recv_pin_kind(g, recv) == 1) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), argc)) {
    int pinned_fill = cr_recv_pin_kind(g, recv) == 1;
    TyKind flt = argc >= 2 ? comp_ntype(g->c, argv[1]) : TY_UNKNOWN;
    TyKind lnt = argc == 3 ? comp_ntype(g->c, argv[2]) : TY_UNKNOWN;
    int odd_fill = (argc == 2 &&
                    (flt == TY_NIL || flt == TY_STRING || flt == TY_STRBUF ||
                     flt == TY_POLY || flt == TY_RANGE || flt == TY_FLOAT_RANGE)) ||
                   (argc == 3 &&
                    (flt == TY_NIL || flt == TY_STRING || flt == TY_STRBUF ||
                     flt == TY_POLY || flt == TY_RANGE || flt == TY_FLOAT_RANGE ||
                     lnt == TY_NIL || lnt == TY_POLY));
    if (pinned_fill || odd_fill) {
      g->uses_arr_fill = 1;
      buf_puts(b, "sp_arr_fill(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      for (int i = 1; i < argc; i++) {
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, ")");
      return 1;
    }
  }
  /* Ruby's Array#fill with a block answers the block's result for each index;
     Crystal's fill block must return the element type, but it yields the index
     as an Int32, so `a.fill(..) { |i| i }` on an Array(Int64) is a type error. */
  if (recv >= 0 && block >= 0 && sp_streq(name, "fill") &&
      ty_is_array(comp_ntype(g->c, recv))) {
    cr_mark_unsupported(g, id, "Array#fill with a block (Crystal's fill block yields an Int32 index)");
    buf_puts(b, "nil");
    return 1;
  }
  /* unary - / + : no receiver, one argument */
  if (recv < 0 && argc == 1 && (sp_streq(name, "-") || sp_streq(name, "+"))) {
    buf_printf(b, "%c(", name[0]); cr_emit_expr(g, argv[0], b); buf_puts(b, ")");
    return 1;
  }
  /* unary ! : receiver present, no arguments. Ruby's ! answers a Bool (the
     truthiness negation), so a widened operand asks its SpValue. */
  if (recv >= 0 && argc == 0 && sp_streq(name, "!")) {
    buf_puts(b, "!("); cr_emit_cond(g, recv, b); buf_puts(b, ")");
    return 1;
  }
  /* unary -x / +x on a value: Prism names these "-@" / "+@" with the operand as
     the receiver. Crystal has unary minus on numerics; it defines NO unary
     plus at all (`+("x")` parses as a `+` call with zero arguments). Ruby's
     `+@` is Object identity — returns self, frozen or not, String or user
     object — so `+x` translates to plain `x`, which also keeps the value's
     own type rather than Crystal's numeric answer. */
  if (recv >= 0 && argc == 0 && (sp_streq(name, "-@") || sp_streq(name, "+@"))) {
    if (name[0] == '+') {
      /* Crystal defines no unary plus at all (`+("x")` parses as a `+` call
         with zero arguments). Ruby's `+@` is Object identity unless the
         program defines it; a program-defined `+@` is emitted under the name
         `sp_pos` (see cr_def_name), so the call routes there when the
         receiver's class owns one, and every other receiver is the operand
         itself -- Ruby's default identity, which also keeps the value's own
         type rather than Crystal's numeric answer. */
      TyKind urt = comp_ntype(g->c, recv);
      int route = cr_user_method_ok(g, "+@", urt, 0) ||
                  ((urt == TY_UNKNOWN || cr_is_poly(urt)) &&
                   cr_program_defines_method(g, "+@"));
      if (route) {
        buf_puts(b, "(");
        cr_emit_expr(g, recv, b);
        buf_puts(b, ").sp_pos");
        return 1;
      }
      /* Ruby's `+s` is the mutable-String marker: a String value becomes a
         mutable copy (identity for a mutable SpStr). Crystal's String is
         immutable, so this is where a Ruby-mutable string is born. */
      if (urt == TY_STRING || urt == TY_STRBUF) {
        buf_puts(b, "SpStr.wrap(");
        cr_emit_expr(g, recv, b);
        buf_puts(b, ")");
        return 1;
      }
      /* Every other `+x` is Ruby's identity. */
      cr_emit_expr(g, recv, b);
      return 1;
    }
    buf_printf(b, "%c(", name[0]); cr_emit_expr(g, recv, b); buf_puts(b, ")");
    return 1;
  }
  /* `arr.<stage>.with_index(...)` chains (map/each/select/reject) and their
     blockless pair-Enumerator form. */
  if (cr_emit_with_index(g, id, b)) return 1;
  /* `arr.<stage>.with_index(...).to_a`: Ruby's Enumerator yields [element,
     index] Arrays; the Crystal chain yields {element, index} Tuples. Convert at
     the terminal so the rendering matches -- a Tuple auto-splats in a block and
     an Array does not, so the conversion cannot be pushed any earlier. */
  if (recv >= 0 && block < 0 && sp_streq(name, "to_a") && cr_is_blockless_wi(g, recv)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".map(&.to_a).to_a");
    return 1;
  }
  /* `<window chain>.<eager Enumerable method> { }`: Ruby's Enumerator runs its
     steps eagerly, so `map`/`select`/`flat_map` answer an Array. Driven by
     Crystal's lazy Iterator the same call answers an Iterator, and `p` shows the
     iterator's struct -- so materialize the CONSUMER's answer rather than the
     source, which is what keeps a Range source's `first(3)` from being asked to
     finish. An endless source hangs here exactly as Ruby's own eager Enumerable
     method does. */
  if (recv >= 0 && block >= 0 && cr_recv_lazy_window_chain(g, recv, 0) &&
      cr_eager_enum_consumer(name) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s(", name);
    for (int i = 0; i < argc; i++) {
      if (i) buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, recv, name);
    buf_puts(b, ".to_a");
    return 1;
  }
  /* A blockless each_with_index/each_index whose RESULT is itself the
     Enumerator (a method tail or a first-class binding) keeps the external
     wrapper. Chains whose result is consumed as an array fall through to the
     existing .to_a materialization below. */
  if (recv >= 0 && block < 0 && argc == 0 &&
      (sp_streq(name, "each_with_index") || sp_streq(name, "each_index")) &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      id == g->tail_value &&
      comp_ntype(g->c, id) == TY_ENUMERATOR &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "Enumerator.new(");
    cr_emit_recv(g, recv, b);
    if (sp_streq(name, "each_index")) {
      buf_puts(b, ".each_index.to_a)");
    } else {
      buf_puts(b, ".each_with_index.map { |pair| [pair[0], pair[1].to_i64] }.to_a)");
    }
    return 1;
  }

  /* `arr.each_with_index.to_a` is an Array of [element, index] Arrays in
     Ruby; the blockless branch below materializes Tuples for the sort_by/to_h
     chains. Rewrite this one consumer to the Ruby pair shape. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_a") &&
      nt_kind(g->nt, recv) == NK_CallNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "",
               "each_with_index")) {
    int inner = nt_ref(g->nt, recv, "receiver");
    if (inner >= 0 && ty_is_array(comp_ntype(g->c, inner))) {
      cr_emit_recv(g, inner, b);
      buf_puts(b, ".each_with_index.map { |pair| [pair[0], pair[1].to_i64] }.to_a");
      return 1;
    }
  }

  /* A blockless each_with_index is a pair Enumerator in Ruby. Crystal's is a
     lazy Iterator with no sort_by/size and without Ruby's Enumerable shape, so
     materialize it to an Array of {element, index} Tuples -- what the
     sort_by.with_index desugar and the to_a/to_h/reduce chains expect. */
  if (recv >= 0 && block < 0 && sp_streq(name, "each_with_index") &&
      ty_is_array(comp_ntype(g->c, recv))) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".each_with_index().to_a");
    return 1;
  }
  if (cr_emit_kernel_call(g, c, b)) return 1;

  /* Crystal's is_a? / kind_of? / instance_of? take a TYPE, so a variable holding
     a class has no Crystal form (a constant is emitted as-is). A constant naming
     a MODULE is also refused: Crystal's `is_a?` against a mixin is not Ruby's
     `is_a?` against the module (a value whose class merely includes it answers
     false), so the two are not interchangeable. */
  if ((recv >= 0 || sp_streq(name, "instance_of?")) &&
      (sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") || sp_streq(name, "instance_of?"))) {
    int is_const_arg = argc == 1 &&
                       (nt_kind(g->nt, argv[0]) == NK_ConstantReadNode ||
                        nt_kind(g->nt, argv[0]) == NK_ConstantPathNode);
    int bad = !is_const_arg;   /* a runtime class value has no type form */
    if (is_const_arg) {
      const char *cn = nt_str(g->nt, argv[0], "name");
      if (recv >= 0 && cn && sp_streq(cn, "String") &&
          comp_class_index(g->c, cn) < 0 &&
          (cr_read_is_spstr(g, recv) || cr_read_may_spstr(g, recv))) {
        if (nt_kind(g->nt, recv) == NK_LocalVariableReadNode) {
          cr_emit_recv_nilok(g, recv, b);
          buf_puts(b, ".is_a?(String) || ");
          cr_emit_recv_nilok(g, recv, b);
          buf_puts(b, ".is_a?(SpStr)");
          /* Parenthesized by the caller's condition context; the direct spelling
             lets Crystal narrow the union in the then-arm. */
          return 1;
        }
        char t[32];
        snprintf(t, sizeof t, "__cr_s%d", g->tmp_seq++);
        buf_puts(b, "(begin ");
        buf_printf(b, "%s = ", t);
        cr_emit_recv_nilok(g, recv, b);
        buf_printf(b, "; %s.is_a?(String) || %s.is_a?(SpStr) end)", t, t);
        return 1;
      }
      /* Ruby's instance_of? is the EXACT-class question, while Crystal's is_a?
         follows the hierarchy. It is exact for the value types (the subset has
         no subclasses of them) but not for a user class: an inherited method
         still sees `self` as the base class while the object is a subclass
         instance, so a user class takes a runtime `.class == C`. A module and
         an ancestor class are never an instance's exact class, and a boxed
         scalar keeps its refusal (`.class` is the wrapper's). */
      if (sp_streq(name, "instance_of?")) {
        int ici = cn ? comp_class_index(g->c, cn) : -1;
        if (ici >= 0) {
          if (comp_class_is_module(g->c, &g->c->classes[ici])) {
            buf_puts(b, "false");
            return 1;
          }
          if (recv < 0 || !cr_node_is_spvalue(g, recv)) {
            char cbuf[256];
            cr_emitted_class_name(g->c, ici, cbuf, sizeof cbuf);
            buf_puts(b, "(");
            if (recv < 0) buf_puts(b, "self");
            else cr_emit_recv_nilok(g, recv, b);
            buf_printf(b, ".class == %s)", cbuf);
            return 1;
          }
        } else if (recv >= 0 && cn) {
          static const char *const ancestors[] = {
            "Object", "BasicObject", "Numeric", "Comparable", "Kernel", NULL };
          for (int i = 0; ancestors[i]; i++)
            if (sp_streq(cn, ancestors[i])) { buf_puts(b, "false"); return 1; }
          static const char *const exact[][2] = {
            { "Integer", "Int" }, { "Float", "Float64" },
            { "String", "String" }, { "Symbol", "Symbol" },
            { "Array", "Array" }, { "Hash", "Hash" },
            { "Range", "Range" }, { "NilClass", "Nil" },
            { "Time", "Time" },
          };
          for (size_t i = 0; i < sizeof exact / sizeof exact[0]; i++)
            if (sp_streq(cn, exact[i][0])) {
              if (cr_node_is_spvalue(g, recv)) break;  /* boxed: refuse */
              cr_emit_recv_nilok(g, recv, b);
              buf_printf(b, ".is_a?(%s)", exact[i][1]);
              return 1;
            }
        }
      }
      /* Ruby's Regexp IS Crystal's Regex (the class names differ); the type
         test takes Crystal's spelling. */
      if (cn && sp_streq(cn, "Regexp") && comp_class_index(g->c, "Regexp") < 0) {
        buf_puts(b, "(");
        cr_emit_recv_nilok(g, recv, b);
        buf_puts(b, ".is_a?(Regex))");
        return 1;
      }
      int ci = cn ? comp_class_index(g->c, cn) : -1;
      if (ci >= 0 && comp_class_is_module(g->c, &g->c->classes[ci])) bad = 1;
      const char *why = (ci < 0 && cn) ? cr_missing_const(NULL, cn) : NULL;
      if (why) {
        cr_mark_unsupportedf(g, id,
          "is_a?/kind_of?/instance_of? with the constant '%s' (%s)", cn, why);
        buf_puts(b, "nil");
        return 1;
      }
    }
    if (bad) {
      cr_mark_unsupported(g, id, "is_a?/kind_of?/instance_of? with a runtime class "
                                "value or a module (Crystal takes a type)");
      buf_puts(b, "nil");
      return 1;
    }
    /* Crystal has one Bool for Ruby's two classes and no Object superclass for
       its value types, so the type test would answer the wrong Bool. Ruby's
       answers are exact folds: every value is an Object, and TrueClass /
       FalseClass ask the value itself. The receiver may be nil without Ruby
       complaining (`nil.is_a?(TrueClass)` is false), so it is not asserted. */
    if (is_const_arg && argc == 1) {
      const char *fn = nt_str(g->nt, argv[0], "name");
      if (fn && (sp_streq(fn, "Object") || sp_streq(fn, "BasicObject") ||
                 sp_streq(fn, "Kernel"))) {
        buf_puts(b, "true");
        return 1;
      }
      if (fn && (sp_streq(fn, "TrueClass") || sp_streq(fn, "FalseClass"))) {
        int sv = g->nil_ok;
        g->nil_ok = 1;
        buf_puts(b, "(");
        cr_emit_recv_nilok(g, recv, b);
        buf_printf(b, " == %s)", sp_streq(fn, "TrueClass") ? "true" : "false");
        g->nil_ok = sv;
        return 1;
      }
    }
  }

  /* Ruby's bare `Hash.new` / `Array.new` answer an empty container. A
     first-binding local is pinned from its first store by the decl wedge; in
     any other position (a conditional arm, an argument, a return) there is no
     store to read the element type from, so emit the boxed empty container --
     the same spelling a bare `{}` / `[]` emits, whose reads and stores carry
     SpValues. A node whose type the analyzer DID resolve concretely keeps its
     own spelling (Crystal infers it from the surrounding annotation). */
  if (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(name, "new") && argc == 0 && block < 0) {
    const char *cn = nt_str(g->nt, recv, "name");
    int is_h = cn && sp_streq(cn, "Hash");
    int is_a = cn && sp_streq(cn, "Array");
    if (is_h || is_a) {
      Buf probe; memset(&probe, 0, sizeof probe);
      int concrete = cr_map_type(g, comp_ntype(g->c, id), &probe);
      free(probe.p);
      if (!concrete) {
        buf_puts(b, is_h ? "Hash(SpValue, SpValue).new" : "Array(SpValue).new");
        return 1;
      }
    }
  }

  /* Ruby's Hash.new(default): a default-valued hash taking ANY key type.
     Crystal's Hash.new(d) infers only V from the default -- K has no source --
     but a first-binding local is pinned concretely by the decl wedge (it reads
     K from the first store), so the raw spelling only ever reaches here for
     value-position defaults the analyzer could not back-propagate. Leave those
     with their pre-existing (Crystal-checker) failure rather than widen the
     hash silently: a defaulted `Hash.new("")` that flows into an unboxed store
     would need store plumbing the rung does not ship. */
  if (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Hash") &&
      sp_streq(name, "new") && argc == 1) {
    cr_mark_unsupported(g, id,
      "Hash.new(default) in value position (Crystal cannot infer the key type; "
      "only a first-binding local is pinned concretely)");
    buf_puts(b, "{} of String => String");
    return 1;
  }

  if (cr_emit_poly_call(g, c, b)) return 1;

  /* Ruby's `Regexp.new(pattern)` / `Regexp.compile(pattern)` build a regexp
     from a String; Crystal spells the class Regex (there is no Regexp). The
     one-argument String forms are the same construction. */
  if (recv >= 0 && block < 0 && argc == 1 &&
      (sp_streq(name, "new") || sp_streq(name, "compile")) &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "", "Regexp") &&
      comp_class_index(g->c, "Regexp") < 0) {
    buf_puts(b, "Regex.new(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Array#at is `[]` with a nil sentinel out of range; Crystal's `at`
     raises IndexError, so it maps onto the `[]?` form. */
  if (recv >= 0 && sp_streq(name, "at") && argc == 1 && ty_is_array(comp_ntype(g->c, recv))) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, "[");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, "]?");
    return 1;
  }

  /* Ruby's String#chars yields an array of one-character Strings; Crystal's
     String#chars yields Chars. The analyzer models the result as a string array
     (a String read out of a container during the poly pass, and TY_STR_ARRAY on
     the concrete pass), so a later use of an element as a String -- a hash
     lookup, `==` against a literal, string concatenation -- would take the Char
     path and raise at runtime (issue 2903). Map each Char back to a String for
     the blockless form. The block form cannot be rewritten without changing what
     the block parameter is, so it is refused rather than silently Char-typed.
     A receiver the analyzer could not pin (a union of Strings and user objects
     that both answer `chars`) follows the model through `sp_chars_str`, which
     converts the Chars the String arm answers and leaves a user class's own
     elements as they came -- keyed on each arm's array type, because a union
     map compiles one block whose return type must unify across every arm.
     A block form on such a receiver is emitted as it has always been, refusal
     being no more honest than the model's own answer. */
  /* Ruby's Array#combination(n); Crystal spells it combinations(n) and answers
     the combinations eagerly (Ruby's blockless form is an Enumerator used with
     select/size/to_a). A block runs over that Array. */
  {
    int comb = sp_streq(name, "combination") || sp_streq(name, "permutation") ||
               sp_streq(name, "repeated_combination") ||
               sp_streq(name, "repeated_permutation");
    if (recv >= 0 && argc == 1 && comb &&
        (ty_is_array(comp_ntype(g->c, recv)) || comp_ntype(g->c, recv) == TY_POLY ||
         comp_ntype(g->c, recv) == TY_UNKNOWN || cr_value_emitted_union(g, recv)) &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
        !cr_any_method_named(g, name)) {
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".%ss(", name);
      /* Crystal's combinatorics take an `Int` but index with Int32 internally
         (`indices.fill(i, size - i)`), so an Int64 size instantiates a
         `fill(Int64, Int64)` on an Array(Int32) and fails to build
         ("argument #1 of yield expected to be Int32, not Int64"). Ruby's size
         is unbounded; the emitted count is narrowed, which is exact for every
         representable corpus size. */
      cr_emit_expr(g, argv[0], b);
      if (comp_ntype(g->c, argv[0]) == TY_INT) buf_puts(b, ".to_i32");
      buf_puts(b, ")");
      if (block >= 0) {
        buf_puts(b, ".each");
        cr_emit_block(b, g, block, 0, recv, name);
      }
      return 1;
    }
  }
  /* The class of a blockless combination/permutation: Ruby answers an
     Enumerator, while the eager Array has no Enumerator class. Refuse by name
     rather than ship `Array` where Ruby prints `Enumerator`. */
  if (recv >= 0 && sp_streq(name, "class") && block < 0 && argc == 0 &&
      nt_kind(g->nt, recv) == NK_CallNode) {
    const char *rn = nt_str(g->nt, recv, "name");
    if (rn && (sp_streq(rn, "combination") || sp_streq(rn, "permutation") ||
               sp_streq(rn, "repeated_combination") ||
               sp_streq(rn, "repeated_permutation"))) {
      cr_mark_unsupported(g, id, "the class of a blockless combination/permutation "
                                "(Ruby answers Enumerator; the eager Array has no "
                                "Enumerator class)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* `size`/`length` on a mixed-literal element (a union of String and a
     non-collection): Crystal's `.size` does not exist on the other arm. Ruby's
     String/Array/Hash answer their count, Integer#size a machine word, and
     Integer#length/most others raise NoMethodError. */
  if (recv >= 0 && argc == 0 && block < 0 &&
      (sp_streq(name, "size") || sp_streq(name, "length")) &&
      cr_value_emitted_union(g, recv) &&
      !cr_user_method_ok(g, name, TY_POLY, 0)) {
    g->uses_len_any = 1;
    buf_puts(b, "sp_len_any(");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ", \"%s\")", name);
    return 1;
  }
  if (recv >= 0 && sp_streq(name, "chars") && argc == 0 &&
      (comp_ntype(g->c, recv) == TY_STRING || cr_is_poly(comp_ntype(g->c, recv)) ||
       comp_ntype(g->c, recv) == TY_UNKNOWN) &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    if (block >= 0 && comp_ntype(g->c, recv) == TY_STRING) {
      cr_mark_unsupported(g, id, "String#chars with a block (Crystal's chars "
                                "yields Char; Ruby's yields one-character Strings)");
      buf_puts(b, "nil");
      return 1;
    }
    if (block >= 0) return 0;  /* poly receiver, block form: as emitted before */
    if (comp_ntype(g->c, recv) == TY_STRING) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".chars.map(&.to_s)");
    } else if (cr_value_emitted_union(g, recv)) {
      /* A mixed-literal element known to be a union: the String arm answers
         one-character Strings, any other arm raises Ruby's NoMethodError.
         `sp_chars_any` dispatches at compile time over the union (calling
         `.chars` on the receiver itself does not compile on a non-String arm).
         A general poly receiver keeps `sp_chars_str`, whose model also answers a
         user class's own chars (replacing it regressed three PASSes). */
      g->uses_chars_any = 1;
      buf_puts(b, "sp_chars_any(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
    } else {
      buf_puts(b, "sp_chars_str(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".chars)");
    }
    return 1;
  }

  /* Ruby's Comparable#clamp RAISES ArgumentError when min > max; Crystal's
     simply answers one of the bounds, so `"b".clamp("c", "a")` returned "a"
     where Ruby raises. Route the two-bound String form through a helper that
     keeps the range check (`String#clamp(Range)` already agrees). */
  if (recv >= 0 && block < 0 && argc == 2 && sp_streq(name, "clamp") &&
      comp_ntype(g->c, recv) == TY_STRING &&
      comp_ntype(g->c, argv[0]) == TY_STRING &&
      comp_ntype(g->c, argv[1]) == TY_STRING &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    buf_puts(b, "sp_clamp_str(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[1], b);
    buf_puts(b, ")");
    g->uses_clamp_str = 1;
    return 1;
  }

  /* Ruby raises "cannot clamp with an exclusive range" for an exclusive Range
     WITH an end; Crystal raises the same class with "Can't clamp an exclusive
     range". The message is printed by the test, so the String range form goes
     through a helper that names Ruby's text and otherwise delegates to
     Crystal's clamp (which already agrees for inclusive, beginless and endless
     ranges). */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "clamp") &&
      comp_ntype(g->c, recv) == TY_STRING &&
      comp_ntype(g->c, argv[0]) == TY_STR_RANGE &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    buf_puts(b, "sp_clamp_str_range(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    g->uses_clamp_str_range = 1;
    return 1;
  }

  /* Ruby's String#to_i auto-detects a base prefix for base 0, treats a leading
     zero as octal only there, accepts `_` digit separators, honours a prefix
     that matches an explicit base (`"0d19".to_i(10)` is 19, `"0x1f".to_i(16)`
     is 31) and never raises (it answers 0 when no digits parse). Crystal's
     to_i defaults to strict:true and knows only the 0x/0b/0o prefixes, and its
     `prefix:` option also overrides the requested base (`"017".to_i(16)` came
     back 17 where Ruby answers 23). Route both the plain and the base form
     through the shared parser: `to_i64`, not `to_i`, because Crystal's to_i
     answers an Int32 (Ruby's Integer values past 2**31 fell into the no-digits
     fallback and answered 0). */
  if (recv >= 0 && sp_streq(name, "to_i") && argc <= 1 &&
      comp_ntype(g->c, recv) == TY_STRING &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    if (argc == 1) {
      g->uses_int_conv = 1;
      buf_puts(b, "sp_to_i_arg(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    g->uses_int_conv = 1;
    buf_puts(b, "sp_to_i_arg(");
    cr_emit_recv(g, recv, b);
    if (argc == 1) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
    } else {
      buf_puts(b, ", 10_i64");
    }
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's String#to_f is a LENIENT scan ("17abc" -> 17.0, "abc" -> 0.0) while
     Crystal's String#to_f raises ArgumentError, and a mutable read-back (SpStr)
     has no #to_f at all. The helper overloads both, so the same emission covers
     a plain String and an SpStr whose static type is String. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_f") &&
      (comp_ntype(g->c, recv) == TY_STRING || comp_ntype(g->c, recv) == TY_STRBUF) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    g->uses_float_conv = 1;
    buf_puts(b, "sp_to_f_arg(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Crystal's Float#to_i returns an Int32 and raises once the value passes
     2**31; Ruby's returns a full Integer. Crystal's Float#to_i64 keeps Ruby's
     value across the whole Int64 range, so use it. Past Int64 the two still
     differ -- Ruby yields a Bignum, Crystal raises OverflowError -- so a float
     literal outside the range is refused rather than shipped as a crash. */
  if (recv >= 0 && sp_streq(name, "to_i") && argc == 0 &&
      comp_ntype(g->c, recv) == TY_FLOAT &&
      !cr_user_method_ok(g, name, TY_FLOAT, 0)) {
    if (nt_kind(g->nt, recv) == NK_FloatNode) {
      const char *c = nt_content(g->nt, recv);
      double d = c ? strtod(c, NULL) : 0.0;
      if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) {
        cr_mark_unsupported(g, id, "Float#to_i outside the Int64 range (Ruby "
                                  "returns a Bignum; Crystal raises OverflowError)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".to_i64");
    return 1;
  }

  /* Integer#round/ceil/floor/truncate(ndigits): n >= 0 is self; n < 0 rounds to
     10**(-n) exactly. A literal past 10**18 needs a Bignum, so refuse. */
  if (recv >= 0 && argc == 1 && comp_ntype(g->c, recv) == TY_INT &&
      (sp_streq(name, "round") || sp_streq(name, "ceil") ||
       sp_streq(name, "floor") || sp_streq(name, "truncate"))) {
    int lit = nt_kind(g->nt, argv[0]) == NK_IntegerNode;
    long long n = lit ? nt_int(g->nt, argv[0], "value", 0) : 0;
    if (lit && n <= -19) {
      cr_mark_unsupported(g, id, "Integer#round/ceil/floor/truncate with an "
                                "ndigits below 0 (modulus past 10**18; Ruby "
                                "returns a Bignum)");
      buf_puts(b, "nil");
      return 1;
    }
    if (lit && n >= 0) { cr_emit_recv(g, recv, b); return 1; }   /* ndigits >= 0: self */
    buf_printf(b, "sp_int_%s(", name);
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's Float#round(ndigits <= 0) answers an INTEGER; the statically-Float
     arm below appends `.to_i`, but a POLY receiver (a sum over floats divided
     by a Float) falls to the generic call and keeps Crystal's Float answer.
     Route the non-positive literal ndigits on a poly receiver through a
     tag-dispatching helper. Ruby rounds ties away from zero, while Crystal's
     `round(n)` defaults to ties-EVEN, so the helper passes `mode: :ties_away`. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "round") &&
      (comp_ntype(g->c, recv) == TY_POLY || comp_ntype(g->c, recv) == TY_UNKNOWN) &&
      nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
      nt_int(g->nt, argv[0], "value", 1) <= 0 &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "sp_round_neg(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    g->uses_round_neg = 1;
    return 1;
  }

  /* Float#round/ceil/floor/truncate(ndigits): Crystal has Float#round(n) but no
     digit-taking ceil/floor/truncate, so the scaling helpers. CRuby returns an
     Integer for a literal ndigits <= 0, so append .to_i there. */
  if (recv >= 0 && argc == 1 && comp_ntype(g->c, recv) == TY_FLOAT &&
      (sp_streq(name, "round") || sp_streq(name, "ceil") ||
       sp_streq(name, "floor") || sp_streq(name, "truncate"))) {
    int lit = nt_kind(g->nt, argv[0]) == NK_IntegerNode;
    long long n = lit ? nt_int(g->nt, argv[0], "value", 0) : 0;
    int want_int = lit && n <= 0;
    if (!lit) {
      /* A runtime ndigits still picks the class by value (Integer when <= 0,
         Float when > 0), so the answer is a union. The helper also clamps the
         scale: 10.0 ** 400 is Inf, which would turn the scaling form into NaN
         where CRuby leaves the value alone (n > 0) or answers 0 (n < 0). */
      buf_printf(b, "sp_flt_nd_%s(", name);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      g->uses_flt_nd = 1;
      return 1;
    }
    if (sp_streq(name, "round")) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".round(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
    } else {
      buf_printf(b, "sp_flt_%s(", name);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
    }
    if (want_int) buf_puts(b, ".to_i");
    return 1;
  }

  /* Ruby's Float#round/ceil/floor/truncate with no argument answer an Integer;
     Crystal's round/ceil/floor answer a Float64 and it has no truncate. */
  if (recv >= 0 && argc == 0 && comp_ntype(g->c, recv) == TY_FLOAT &&
      (sp_streq(name, "round") || sp_streq(name, "ceil") ||
       sp_streq(name, "floor") || sp_streq(name, "truncate"))) {
    cr_emit_recv(g, recv, b);
    if (!sp_streq(name, "truncate")) buf_printf(b, ".%s", name);
    buf_puts(b, ".to_i");
    return 1;
  }

  /* Ruby's Range#last (no argument) answers the end value, exclusive or not,
     and Crystal's Range has no last at all. A Range whose endpoint is a Float
     cannot even be iterated in Crystal (Range#each steps with succ, which a
     Float endpoint has not), so its max/min/first would fail to build too,
     while Ruby answers an inclusive range's endpoint without iterating. Emit
     the endpoint directly. `last(n)` on a literal range with both bounds is the
     same materialization Ruby performs; an endless, beginless, Float, or
     value-held range is refused instead of handed to an iterator that would
     never finish. */
  if (recv >= 0 && block < 0 && argc <= 1) {
    TyKind rrt = comp_ntype(g->c, recv);
    int is_range = (rrt == TY_RANGE || rrt == TY_FLOAT_RANGE ||
                    rrt == TY_STR_RANGE);
    int flt = (rrt == TY_FLOAT_RANGE), incl = 1;
    if (is_range && nt_kind(g->nt, recv) == NK_RangeNode) {
      int rl = nt_ref(g->nt, recv, "left"), rr = nt_ref(g->nt, recv, "right");
      if ((rl >= 0 && comp_ntype(g->c, rl) == TY_FLOAT) ||
          (rr >= 0 && comp_ntype(g->c, rr) == TY_FLOAT)) flt = 1;
      incl = !(nt_int(g->nt, recv, "flags", 0) & 4);
    }
    if (is_range && sp_streq(name, "last")) {
      if (argc == 0) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".end");
        return 1;
      }
      int rl = nt_ref(g->nt, recv, "left"), rr = nt_ref(g->nt, recv, "right");
      if (nt_kind(g->nt, recv) != NK_RangeNode || rl < 0 || rr < 0 || flt) {
        cr_mark_unsupported(g, id,
          "Range#last(n) on an endless, beginless, Float, or value-held range "
          "(Crystal cannot materialize it; Ruby may raise RangeError)");
        buf_puts(b, "nil");
        return 1;
      }
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".to_a.last(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (is_range && flt && (sp_streq(name, "first") ||
                            (incl && (sp_streq(name, "max") || sp_streq(name, "min"))))) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, (sp_streq(name, "min") || sp_streq(name, "first")) ? ".begin" : ".end");
      return 1;
    }
  }

  /* Ruby's min/max answer nil on an empty collection; Crystal's min/max raise
     Enumerable::EmptyError. The `?` form returns the nilable counterpart, so it
     is used only where the surrounding context already tolerates nil -- the same
     gate the `[]` read uses -- to avoid widening an element type that a later
     non-nil use depends on. */
  if (recv >= 0 && (sp_streq(name, "min") || sp_streq(name, "max")) &&
      argc == 0 && block < 0 && g->nil_ok &&
      (ty_is_array(comp_ntype(g->c, recv)) || comp_ntype(g->c, recv) == TY_RANGE)) {
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s?()", name);
    return 1;
  }

  /* Ruby's String#split differs from Crystal's on all three of whitespace (awk)
     mode for a single-space separator, trailing-empty dropping under the default
     limit, and the positive-cap / negative-keep limit rule. Route a String (or
     nil, or no) separator through the sp_ruby_split helpers. A Regexp or Char
     separator keeps the plain path. A block yields each field (split's own
     return value is the receiver, which the corpus does not use). */
  int str_sep = argc == 0 || nt_kind(g->nt, argv[0]) == NK_NilNode ||
                (recv >= 0 && comp_ntype(g->c, argv[0]) == TY_STRING);
  if (recv >= 0 && sp_streq(name, "split") && comp_ntype(g->c, recv) == TY_STRING &&
      argc <= 2 && str_sep) {
    buf_puts(b, "sp_ruby_split(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    if (argc >= 1) cr_emit_expr(g, argv[0], b); else buf_puts(b, "nil");
    if (argc == 2) { buf_puts(b, ", "); cr_emit_expr(g, argv[1], b); }
    buf_puts(b, ")");
    if (block >= 0) { buf_puts(b, ".each"); cr_emit_block(b, g, block, 0, recv, "each"); }
    return 1;
  }

  /* `cr_value_emitted_union` recognises a local pinned to a union, a paren and
     a mixed array literal, but not a CALL result the analyzer types poly — and
     that is where most of the union-receiver build errors come from
     (`options.fetch(:protocol, "http").sub(...)`, whose Crystal result is a
     union of the hash's value kinds). For the strings-only methods below, a
     poly-typed call result is the same hazard: one arm has no such method. */
  int recv_unionish = 0;
  if (recv >= 0) {
    recv_unionish = cr_value_emitted_union(g, recv);
    if (!recv_unionish && nt_kind(g->nt, recv) == NK_CallNode) {
      const char *rn2 = nt_str(g->nt, recv, "name");
      int rrecv = nt_ref(g->nt, recv, "receiver");
      TyKind rrt = rrecv >= 0 ? comp_ntype(g->c, rrecv) : TY_UNKNOWN;
      /* A read of a hash whose VALUE kind is a union answers a union in
         Crystal whatever the analyzer pinned (`options.fetch(:k, "d")` is
         typed by its default, but the stored value may be an Integer), and
         `Exception#message` is `String?` in Crystal where Ruby's is a String. */
      int hash_generic = rn2 && (sp_streq(rn2, "fetch") || sp_streq(rn2, "[]") ||
                                 sp_streq(rn2, "dig")) &&
                         (rrt == TY_SYM_POLY_HASH || rrt == TY_STR_POLY_HASH ||
                          rrt == TY_POLY_POLY_HASH);
      int msg = rn2 && sp_streq(rn2, "message") && rrt == TY_EXCEPTION;
      recv_unionish = hash_generic || msg || srt == TY_POLY || srt == TY_UNKNOWN;
    }
  }
  /* The same shape for the other String methods whose union arm has no Crystal
     form: `sub`/`gsub` on `(Int64 | String)` or `(String | Nil)` (Ruby raises
     NoMethodError on the non-String arm), and `slice` on `(Array | Hash)` (an
     Array slice is an index read, a Hash slice is a key subset, and Crystal has
     no single method for both). */
  if (recv >= 0 && recv_unionish &&
      (sp_streq(name, "sub") || sp_streq(name, "gsub") || sp_streq(name, "slice")) &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    cr_mark_unsupportedf(g, id, "%s on a union receiver whose other arm has no "
                              "Crystal form (Crystal has no single method for "
                              "both arms)", name);
    buf_puts(b, "nil");
    return 1;
  }
  /* A `split` on a union/poly receiver has no single Crystal form: String's
     split does not exist on the other arm (the analyzer's union here is
     `Int64 | String`), and Ruby would raise NoMethodError there at run time.
     Name it instead of shipping the Crystal build error. */
  if (recv >= 0 && sp_streq(name, "split") &&
      cr_value_emitted_union(g, recv) &&
      !cr_any_method_named(g, "split") && !cr_user_method_ok(g, name, srt, 0)) {
    cr_mark_unsupported(g, id, "String#split on a union receiver that can hold a "
                              "non-String value (Crystal's String#split has no "
                              "form on that arm)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's zip pads every argument with nil to the RECEIVER's length, and its
     block sees the whole pair as an ARRAY; Crystal's zip raises when an Array
     argument is shorter than the receiver and its block sees a Tuple. With a
     single block parameter (Ruby's whole pair), pad each Array argument to the
     receiver's length and convert each yielded Tuple to an Array. Crystal's
     `each` answers nil, which is Ruby's zip-with-block value, and a `break`
     still escapes with its value in both. A two-parameter block keeps the
     native auto-splat, and a Range argument keeps its own arm (the lazy-zip
     item); the receiver is hoisted so it is evaluated once, as in Ruby. */
  if (recv >= 0 && block >= 0 && argc >= 1 && sp_streq(name, "zip") &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
      cr_block_single_required_param(g, block)) {
    int all_arr = 1;
    for (int i = 0; i < argc; i++)
      if (!ty_is_array(comp_ntype(g->c, argv[i]))) all_arr = 0;
    if (all_arr) {
      char rtmp[48];
      snprintf(rtmp, sizeof rtmp, "__sp_zip_r%d", g->tmp_seq++);
      buf_printf(b, "(%s = ", rtmp);
      cr_emit_recv(g, recv, b);
      buf_printf(b, "\n%s.zip(", rtmp);
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        buf_puts(b, "sp_zip_pad(");
        cr_emit_expr(g, argv[i], b);
        buf_printf(b, ", %s.size)", rtmp);
      }
      buf_puts(b, ").map(&.to_a).each");
      cr_emit_block(b, g, block, 0, -1, NULL);
      buf_puts(b, ")");
      g->uses_zip_pad = 1;
      return 1;
    }
  }

  /* Ruby's Hash quantifiers with a pattern (`all?(pattern)` and its siblings)
     compare the pattern with each [key, value] PAIR: `pattern === [k, v]`.
     Crystal's Hash yields a `{k, v}` Tuple, so its native `all?(pattern)`
     compares against the Tuple and answers false wherever Ruby answers true.
     Emit the block form with the pair converted to an Array; the pattern is
     hoisted so it is evaluated once, as in Ruby (and `===`, not `==`, keeps
     Regexp/Range/Class patterns working). */
  if (recv >= 0 && block < 0 && argc == 1 &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      (sp_streq(name, "all?") || sp_streq(name, "any?") ||
       sp_streq(name, "none?") || sp_streq(name, "one?")) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    char pv[48], kv[48];
    snprintf(pv, sizeof pv, "__sp_hq%d_p", g->tmp_seq);
    snprintf(kv, sizeof kv, "__sp_hq%d_kv", g->tmp_seq);
    g->tmp_seq++;
    buf_printf(b, "(%s = ", pv);
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, "\n");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s { |%s| %s === %s.to_a })", name, kv, pv, kv);
    return 1;
  }

  /* Crystal's values_at answers a Tuple, and zip an Array of Tuples, where Ruby
     answers a plain Array (of Arrays for zip). `.to_a` / `.map(&.to_a)`
     restores Ruby's shape; a later `|a, b|` destructuring still works on an
     Array, so this is safe when the result is consumed either way.

     `zip` PADS a short argument with nil in Ruby; Crystal's `zip` raises
     IndexError instead, while its `zip?` pads (and reads a Range/iterator with
     `[i]?` / `Iterator#next`, stopping at the receiver). Use `zip?` when an
     argument is not an Array (a Range or an upto/downto iterator -- the shapes
     whose length Ruby may exceed the receiver's); an all-Array call keeps the
     concrete `zip`, since `zip?` would widen every element to nilable. */
  if (recv >= 0 && block < 0 &&
      (sp_streq(name, "values_at") || sp_streq(name, "zip")) &&
      ty_is_array(comp_ntype(g->c, recv))) {
    /* `arr.values_at` with no index answers []; Crystal's values_at needs at
       least one. `first(0)` is an empty Array of the right element type. */
    if (sp_streq(name, "values_at") && argc == 0) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".first(0)");
      return 1;
    }
    const char *m = name;
    if (sp_streq(name, "zip")) {
      /* Only an argument whose Crystal spelling is a Range or an iterator
         (a shapes whose length Ruby may exceed the receiver's) asks for the
         padding form; an Array keeps concrete `zip`, and an unknown/user
         argument keeps its existing path (Ruby's to_ary conversion is a
         separate gap). */
      for (int i = 0; i < argc; i++) {
        TyKind at = comp_ntype(g->c, argv[i]);
        if (at == TY_RANGE || at == TY_STR_RANGE || at == TY_ENUMERATOR) {
          m = "zip?";
          break;
        }
      }
    }
    cr_emit_recv(g, recv, b);
    buf_printf(b, ".%s(", m);
    cr_emit_args(g, argv, argc, b);
    buf_puts(b, sp_streq(name, "zip") ? ").map(&.to_a)" : ").to_a");
    return 1;
  }

  /* Ruby's Enumerable#count with no argument and no block is the size; Crystal's
     requires an item or a block (there is no 0-argument count). */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "count")) {
    TyKind rt = comp_ntype(g->c, recv);
    if (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".size");
      return 1;
    }
  }

  /* `default_hash.merge({})`: the empty literal would otherwise be emitted as
     Hash(SpValue, SpValue), which cannot merge into the wrapper's concrete K/V.
     Copy the receiver (including its default Proc) instead. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "merge") &&
      cr_local_default_hash(g, recv) &&
      nt_kind(g->nt, argv[0]) == NK_HashNode) {
    int en = 0;
    nt_arr(g->nt, argv[0], "elements", &en);
    if (en == 0) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".merge_empty");
      return 1;
    }
  }

  /* Ruby's Hash#default_proc: nil for an ordinary hash, the stored Proc for
     one built by Hash.new { ... }. Default-hash locals are wrappers that own
     the Proc; ordinary hashes answer nil. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "default_proc")) {
    if (cr_local_default_hash(g, recv)) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".default_proc");
      return 1;
    }
    if (ty_is_hash(srt) || nt_kind(g->nt, recv) == NK_HashNode) {
      buf_puts(b, "nil");
      return 1;
    }
  }

  /* Ruby's Hash#first answers a [key, value] Array, or nil when empty;
     Crystal's Hash#first answers a Tuple. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "first") &&
      ty_is_hash(srt) && !cr_user_method_ok(g, name, srt, 0)) {
    buf_puts(b, "sp_hash_first(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }

  /* `regexp.match(str).captures` reaches a `MatchData | Nil` in Crystal,
     while Ruby treats a successful match as the receiver and only raises if it
     is nil. The corpus shape is a successful match; assert it so the capture
     Array is usable, matching the index-read path's `.not_nil!`. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "captures") &&
      nt_kind(g->nt, recv) == NK_CallNode &&
      sp_streq(nt_str(g->nt, recv, "name") ? nt_str(g->nt, recv, "name") : "", "match") &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".not_nil!.captures");
    return 1;
  }

  /* Ruby's ENV.fetch(key) with no default answers "key not found: <inspect>"
     and carries the key in the KeyError; Crystal's ENV[] raises its own
     KeyError with neither. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "fetch") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "ENV") &&
      comp_ntype(g->c, argv[0]) == TY_STRING) {
    g->uses_key_error_key = 1;
    buf_puts(b, "sp_env_fetch(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Hash#fetch(key) with no default raises KeyError on a miss, which is
     exactly Crystal's `h[key]`; Crystal's own fetch() requires a default.
     Ruby's KeyError carries the missing key (`e.key`) and answers
     "key not found: <inspect>"; Crystal's has neither, so a SCALAR key goes
     through sp_hash_fetch, which raises Crystal's KeyError with both set (the
     KeyError reopen is appended only when used). A non-scalar key keeps the
     plain read: the carry field is a scalar union. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "fetch") &&
      ty_is_hash(comp_ntype(g->c, recv))) {
    TyKind kt = argv[0] >= 0 ? comp_ntype(g->c, argv[0]) : TY_UNKNOWN;
    int kscalar = (kt == TY_INT || kt == TY_FLOAT || kt == TY_STRING ||
                   kt == TY_STRBUF || kt == TY_SYMBOL || kt == TY_BOOL);
    if (kscalar) {
      g->uses_key_error_key = 1;
      buf_puts(b, "sp_hash_fetch(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, "[");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, "]");
    return 1;
  }

  /* Ruby's one-argument Array#fetch, with or without a block. The no-block
     form raises with Ruby's exact bounds message; the block form yields the
     index for every out-of-range read, including negative indexes, where
     Crystal's own block form can raise. A poly receiver is included for the
     no-block form: `yield.fetch(i)` reaches here with the inlined array's
     element type but an analyzer type of poly. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "fetch") &&
      !cr_user_method_ok(g, name, srt, 0)) {
    TyKind rt = comp_ntype(g->c, recv);
    /* A poly receiver can be a user object with its own fetch; only claim it
       for Array when the program defines no user `fetch` at all. */
    int arrish = ty_is_array(rt) ||
                 (block < 0 && rt == TY_POLY &&
                  !cr_program_defines_method(g, "fetch"));
    if (arrish && block < 0) {
      buf_puts(b, "sp_arr_fetch(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (ty_is_array(rt) && block >= 0) {
      buf_puts(b, "sp_arr_fetch_block(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      cr_emit_block(b, g, block, 0, recv, name);
      return 1;
    }
  }
  /* `a.fetch(i, default)` evaluates its default only on a miss, and Ruby's
     out-of-range array read inside that default answers nil. The general call
     path leaves the default nil-intolerant, so `a.fetch(4, [3][n])` crashed on
     the out-of-range `[3][n]` instead of passing nil as the default. */
  if (recv >= 0 && block < 0 && argc == 2 && sp_streq(name, "fetch") &&
      ty_is_array(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, srt, 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".fetch(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ", ");
    int sv = g->nil_ok;
    g->nil_ok = 1;
    cr_emit_expr(g, argv[1], b);
    g->nil_ok = sv;
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's `f.reopen(g)` raises IOError("closed stream") when EITHER handle is
     closed; Crystal's File#reopen raises IO::Error("Closed"), whose class also
     PRINTS as `IO::Error` where Ruby prints `IOError`. Route the File-to-File
     form through a helper that keeps Ruby's class display and message (the
     helper's class subclasses IO::Error, so `rescue IOError` -- emitted as
     IO::Error -- still catches it). A path argument keeps the native form. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "reopen") &&
      comp_ntype(g->c, recv) == TY_IO &&
      comp_ntype(g->c, argv[0]) == TY_IO) {
    buf_puts(b, "sp_file_reopen(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    g->uses_file_reopen = 1;
    return 1;
  }

  /* Ruby's File.delete / File.unlink takes any number of paths and answers the
     count; Crystal's takes exactly one. */
  if (recv >= 0 && argc > 1 && (sp_streq(name, "delete") || sp_streq(name, "unlink")) &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "File")) {
    int all_str = 1;
    for (int i = 0; i < argc; i++)
      if (comp_ntype(g->c, argv[i]) != TY_STRING &&
          comp_ntype(g->c, argv[i]) != TY_STRBUF) all_str = 0;
    if (all_str) {
      buf_puts(b, "sp_file_delete_many([");
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        cr_emit_expr(g, argv[i], b);
      }
      buf_puts(b, "])");
      return 1;
    }
  }

  /* Ruby's File.delete / File.unlink with no path delete nothing and answer 0;
     Crystal's require at least one path. */
  if (recv >= 0 && argc == 0 && (sp_streq(name, "delete") || sp_streq(name, "unlink")) &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "File")) {
    buf_puts(b, "0");
    return 1;
  }

  /* Ruby's Float Range#bsearch: CRuby maps the endpoints to their IEEE-754 bit
     patterns and bisects those integers (range.c BSEARCH), which is why a
     find-any/any-mode search can hit 2.0 for one block and miss it for another;
     Crystal's bsearch only implements find-minimum. Emit the faithful helper
     for a Float range with a block. */
  /* Ruby's Range#bsearch over an INTEGER range: a one-sided range spans most of
     Int64, so the midpoint (hi - lo) overflows; CRuby searches the sequence in
     unsigned arithmetic. Emit the faithful helper (Int128 bounds). */
  if (recv >= 0 && block >= 0 && argc == 0 && sp_streq(name, "bsearch") &&
      (comp_ntype(g->c, recv) == TY_RANGE ||
       comp_ntype(g->c, recv) == TY_UNKNOWN) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    char rt2[48];
    snprintf(rt2, sizeof rt2, "__sp_bsi%d", g->tmp_seq++);
    buf_printf(b, "(%s = ", rt2);
    cr_emit_recv(g, recv, b);
    buf_printf(b, "\nsp_bsearch_range(%s.begin, %s.end, %s.excludes_end?)", rt2, rt2, rt2);
    cr_emit_block(b, g, block, 0, recv, "bsearch");
    buf_puts(b, ")");
    g->uses_bsearch_range = 1;
    return 1;
  }
  if (recv >= 0 && block >= 0 && argc == 0 && sp_streq(name, "bsearch") &&
      comp_ntype(g->c, recv) == TY_FLOAT_RANGE &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    char rt[48];
    snprintf(rt, sizeof rt, "__sp_bs%d", g->tmp_seq++);
    buf_printf(b, "(%s = ", rt);
    cr_emit_recv(g, recv, b);
    buf_printf(b, "\nsp_bsearch_float(%s.begin, %s.end, %s.exclusive?)", rt, rt, rt);
    cr_emit_block(b, g, block, 0, recv, "bsearch");
    buf_puts(b, ")");
    g->uses_bsearch_float = 1;
    return 1;
  }

  /* CRuby 4.0's String-range `step(n) { }` with a non-positive n: a negative
     count yields nothing, a ZERO count yields the begin once and stops (both
     answer the range). Crystal's Range#step(0) loops until the block breaks.
     A positive count keeps the native step, which already agrees. */
  if (recv >= 0 && block >= 0 && argc == 1 && sp_streq(name, "step") &&
      comp_ntype(g->c, recv) == TY_STR_RANGE &&
      nt_kind(g->nt, argv[0]) == NK_IntegerNode &&
      nt_int(g->nt, argv[0], "value", 1) <= 0) {
    buf_puts(b, "sp_str_range_step0(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    cr_emit_block(b, g, block, 0, recv, "step");
    g->uses_str_step0 = 1;
    return 1;
  }

  /* Ruby's Numeric#step(limit, step) takes positional bounds; Crystal's step
     takes named `to:` / `by:`. */
  if (recv >= 0 && sp_streq(name, "step") && (argc == 1 || argc == 2)) {
    TyKind rt = comp_ntype(g->c, recv);
    /* Ruby's Integer#step(limit) with no explicit step defaults to +1 and
       yields NOTHING when limit < self; Crystal's step infers the direction
       from the limit and descends (5.step(1) walked 5,4,3,2,1). Bind both
       operands once and pick an empty iterator on the descending side. The
       block form keeps the native step (its direction bug is separate). */
    if (rt == TY_INT && argc == 1 && block < 0) {
      char ra[48], rb[48];
      int t = g->tmp_seq++;
      snprintf(ra, sizeof ra, "__sp_st%d_a", t);
      snprintf(rb, sizeof rb, "__sp_st%d_b", t);
      buf_printf(b, "(%s = ", ra);
      cr_emit_recv(g, recv, b);
      buf_printf(b, "\n%s = ", rb);
      cr_emit_expr(g, argv[0], b);
      buf_printf(b, "\n%s > %s ? %s.downto(%s + 1_i64) : %s.step(to: %s))",
                 ra, rb, ra, ra, ra, rb);
      return 1;
    }
    if (rt == TY_INT || rt == TY_FLOAT) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".step(to: ");
      if (argc == 2) { cr_emit_expr(g, argv[0], b); buf_puts(b, ", by: "); cr_emit_expr(g, argv[1], b); }
      else cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
      return 1;
    }
  }

  /* A blockless each_index / each_cons / each_slice is a lazy Iterator in
     Crystal, so a following map/first/sum runs lazily (or yields an iterator)
     where Ruby materializes an Array. These yield Arrays, not Tuples, so a plain
     .to_a restores Ruby's shape -- and a following block destructuring (`|k, v|`)
     still works on the Array. */
  if (recv >= 0 && block < 0 && sp_streq(name, "each_index")) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".each_index().to_a");
    return 1;
  }

  /* Ruby's Enumerable#first(n) answers an Array; Crystal's Array#first(n) does
     too, but an Iterator's first(n) answers a lazy iterator (so `p` would show
     the iterator). Append .to_a: identity for an Array, materializing for an
     iterator's first n. */
  if (recv >= 0 && sp_streq(name, "first") && argc == 1) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".first(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").to_a");
    return 1;
  }





  /* `reduce(:op)` / `inject(seed, :op)` names the fold by an OPERATOR symbol.
     The shared desugarer rewrites only identifier-named symbols to a block
     (desugar_reduce_method_symbol); operator symbols ride the C backend's typed
     fold emitters, which the Crystal emitter does not have -- so it emitted
     `reduce(:+)`, which Crystal rejects. Spell the fold as a block here.

     The block-argument spelling `inject(&:op)` / `reduce(seed, &:op)` is the
     same fold: the parser keeps an OPERATOR symbol-to-proc as a raw
     BlockArgumentNode (its `&:sym` -> block lowering deliberately leaves
     operators for this path), so the block IS the operator argument. A real
     block, or a non-operator symbol (already lowered to a real block), is not
     this shape and keeps the existing emission. */
  int sym_block = -1;
  if (recv >= 0 && block >= 0 && argc <= 1 &&
      (sp_streq(name, "reduce") || sp_streq(name, "inject")) &&
      nt_kind(g->nt, block) == NK_BlockArgumentNode) {
    int bex = nt_ref(g->nt, block, "expression");
    if (bex >= 0 && nt_kind(g->nt, bex) == NK_SymbolNode) sym_block = bex;
  }
  if (recv >= 0 && (block < 0 || sym_block >= 0) &&
      (argc >= 1 || sym_block >= 0) &&
      (sp_streq(name, "reduce") || sp_streq(name, "inject"))) {
    int last = sym_block >= 0 ? sym_block : argv[argc - 1];
    const char *sym = nt_kind(g->nt, last) == NK_SymbolNode
                      ? nt_str(g->nt, last, "value") : NULL;
    if (sym && cr_is_binop(sym)) {
      /* A symbol fold over a Hash folds Ruby's [k, v] pair Arrays; Crystal's
         Hash#reduce yields {k, v} Tuples, so the fold is a different type (and
         a growing Tuple at that). Refuse rather than ship it. */
      if (ty_is_hash(comp_ntype(g->c, recv))) {
        cr_mark_unsupported(g, id, "a symbol fold over a Hash (Ruby folds [k, v] pairs)");
        buf_puts(b, "nil");
        return 1;
      }
      char ra[32], rb[32];
      int t = g->tmp_seq++;
      snprintf(ra, sizeof ra, "__sp_rd%d_a", t);
      snprintf(rb, sizeof rb, "__sp_rd%d_b", t);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".reduce(");
      int nseed = sym_block >= 0 ? argc : argc - 1;
      for (int i = 0; i < nseed; i++) { if (i) buf_puts(b, ", "); cr_emit_expr(g, argv[i], b); }
      buf_printf(b, ") do |%s, %s|\n  %s %s %s\nend", ra, rb, ra, sym, rb);
      return 1;
    }
  }

  /* Ruby's Array#join flattens nested Arrays recursively before joining, with
     the separator between every element; Crystal's join renders a nested Array
     with its inspect form. `flatten` recurses through Arrays only -- the same
     set Ruby's join flattens -- and leaves scalar elements alone. */
  if (recv >= 0 && sp_streq(name, "join") && block < 0 &&
      ty_is_array(comp_ntype(g->c, recv))) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".flatten.join(");
    cr_emit_args(g, argv, argc, b);
    buf_puts(b, ")");
    return 1;
  }

  /* Ruby's charset arguments use range notation, and a lone "^" is a literal
     caret. Crystal's delete/count/squeeze parse both the same way EXCEPT the
     lone "^" (there it negates the empty set and matches every character), and
     Crystal's tr expands no ranges at all. Rewrite the literal charset(s). */
  if (recv >= 0 && comp_ntype(g->c, recv) == TY_STRING) {
    if (sp_streq(name, "tr") && argc == 2 &&
        nt_kind(g->nt, argv[0]) == NK_StringNode && nt_kind(g->nt, argv[1]) == NK_StringNode) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".tr(");
      cr_emit_charset_literal(b, nt_str(g->nt, argv[0], "content"), 1);
      buf_puts(b, ", ");
      cr_emit_charset_literal(b, nt_str(g->nt, argv[1], "content"), 1);
      buf_puts(b, ")");
      return 1;
    }
    const char *cs = argc == 1 && nt_kind(g->nt, argv[0]) == NK_StringNode
                     ? nt_str(g->nt, argv[0], "content") : NULL;
    if (cs && sp_streq(cs, "^") &&
        (sp_streq(name, "delete") || sp_streq(name, "count") || sp_streq(name, "squeeze"))) {
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".%s(", name);
      cr_emit_charset_literal(b, "\\^", 0);
      buf_puts(b, ")");
      return 1;
    }
  }

  /* Regexp#options in Ruby is an Integer bitmask (1=IGNORECASE, 2=EXTENDED,
     4=MULTILINE); Crystal's `options` returns its own Options enum, which the
     stdlib uses internally, so it cannot be overridden. Answer through the
     shim's ruby_options helper instead. */
  if (recv >= 0 && sp_streq(name, "options") && argc == 0 &&
      comp_ntype(g->c, recv) == TY_REGEX) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".ruby_options");
    return 1;
  }

  /* Ruby's Time#utc / #getlocal (no argument) answer a Time in the UTC / local
     zone; Crystal spells those to_utc / to_local. The argument-taking
     getlocal(offset) and the in-place gmtime/localtime are refused by the
     receiver-typed table below. */
  if (recv >= 0 && argc == 0 && comp_ntype(g->c, recv) == TY_TIME &&
      (sp_streq(name, "utc") || sp_streq(name, "getlocal"))) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, sp_streq(name, "utc") ? ".to_utc" : ".to_local");
    return 1;
  }

  /* Ruby's Math.lgamma answers [log|Gamma(x)|, sign]; Crystal's answers the log
     alone. Pair it with the computed sign; the argument is bound to a temp so a
     side-effecting expression is evaluated once. */
  if (recv >= 0 && sp_streq(name, "lgamma") && argc == 1 &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "Math")) {
    char tmp[32];
    snprintf(tmp, sizeof tmp, "__sp_lg%d", g->tmp_seq++);
    buf_printf(b, "(begin %s = ", tmp);
    cr_emit_expr(g, argv[0], b);
    buf_printf(b, "; [Math.lgamma(%s), sp_lgamma_sign(%s)] end)", tmp, tmp);
    return 1;
  }

  /* Ruby's sub/gsub replacement strings expand `\&` (the whole match) and
     `\k<name>` (empty when the group did not participate); Crystal's replacement
     parser leaves `\&` literal and raises IndexError for a non-participating
     `\k<name>`. The two languages are not interchangeable, and a computed
     replacement hides its contents, so only a literal one is inspected. */
  if (recv >= 0 && (sp_streq(name, "sub") || sp_streq(name, "gsub")) &&
      argc == 2 && nt_kind(g->nt, argv[1]) == NK_StringNode &&
      cr_str_has_ruby_only_replacement(nt_str(g->nt, argv[1], "content"))) {
    cr_mark_unsupported(g, id, "a sub/gsub replacement using a Ruby-only "
                              "backreference (whole match, pre/post match, "
                              "last group, or named group)");
    buf_puts(b, "nil");
    return 1;
  }

  /* Ruby's Class#name / #to_s / #inspect on a class VALUE is the constant's
     Ruby path; Crystal's metaclass carries the emitter's flattened name
     (`Brainfuck::Brainfuck__Array`), so route it through the de-mangler. Only a
     constant (a statically known class) is claimed; a class read from a
     variable keeps its existing path. */
  if (recv >= 0 && block < 0 && argc == 0 &&
      (sp_streq(name, "name") || sp_streq(name, "to_s") ||
       sp_streq(name, "inspect")) &&
      comp_ntype(g->c, recv) == TY_CLASS &&
      (nt_kind(g->nt, recv) == NK_ConstantReadNode ||
       nt_kind(g->nt, recv) == NK_ConstantPathNode)) {
    /* The constant's own singleton method wins (`def self.name` on a module
       answers its custom string), exactly as the Ruby call would. */
    int ci = comp_class_index(g->c, nt_str(g->nt, recv, "name"));
    if (ci < 0 || comp_cmethod_in_chain(g->c, ci, name, NULL) >= 0) {
      /* not a user class with its own spelling -- keep the native path */
    } else {
    g->uses_demangle_class = 1;
    buf_puts(b, "sp_demangle_class_name((");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ").name)");
    return 1;
    }
  }
  /* The same for a bare `name` inside a `def self.` body: self is the class
     (a subclass calling it answers its own name, exactly as Crystal's `name`
     does); only the mangled spelling needs repairing. The enclosing class's
     own `def self.name` wins, as it does in Ruby. */
  if (recv < 0 && block < 0 && argc == 0 && sp_streq(name, "name") &&
      g->cur_meth && g->cur_meth->is_cmethod) {
    int iscm = 0;
    int cc = comp_scope_own_class(g->c, (int)(g->cur_meth - g->c->scopes), &iscm);
    if (cc >= 0 && iscm && comp_cmethod_in_chain(g->c, cc, "name", NULL) < 0) {
      g->uses_demangle_class = 1;
      buf_puts(b, "sp_demangle_class_name(name)");
      return 1;
    }
  }
  /* Ruby's `x.class` renders the bare class name (and Ruby's scalar names
     Integer / Float / TrueClass / FalseClass); Crystal's carries the generic
     type arguments (Range(Int64, Int64)) and spells Int64 / Float64 / Bool.
     Route it through the runtime name shim so `p x.class` and `x.class.name`
     match CRuby. A user-defined `class` method is kept. The same shim answers a
     `.class` whose value is then rendered through `to_s`/`name`/`inspect`; it
     also maps Crystal's DivisionByZeroError to Ruby's ZeroDivisionError, the
     one exception class whose name the two runtimes spell differently. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "class") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    int render = g->cur_ctx.class_render;
    /* `$!.class` is Ruby lands on the exception class, whose Crystal spelling
       differs for several classes (`IO::Error` prints "IO::Error" where Ruby
       prints "IOError"); it always renders, never compares. */
    if (!render && recv >= 0 &&
        nt_kind(g->nt, recv) == NK_GlobalVariableReadNode) {
      const char *gn = nt_str(g->nt, recv, "name");
      if (gn && (sp_streq(gn, "!") || sp_streq(gn, "$!"))) render = 1;
    }
    if (!render && g->parent) {
      int par = g->parent[id];
      if (par >= 0 && nt_kind(g->nt, par) == NK_CallNode &&
          nt_ref(g->nt, par, "receiver") == id) {
        const char *pn = nt_str(g->nt, par, "name");
        int pn_argc = 0;
        call_args(g->nt, par, &pn_argc);
        if (pn && pn_argc == 0 && nt_ref(g->nt, par, "block") < 0 &&
            (sp_streq(pn, "to_s") || sp_streq(pn, "name") ||
             sp_streq(pn, "inspect")))
          render = 1;
      }
    }
    if (render) {
      g->uses_class_of_exc = 1;
      buf_puts(b, "sp_class_of_exc(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* Ruby's Integer#div is floor division under another name; Crystal has no
     `div` (its `//` floors). Only the all-Integer pair is claimed: a Float
     receiver answers an Integer from Ruby's floored division, which needs the
     divmod model. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "div")) {
    TyKind rt = comp_ntype(g->c, recv);
    TyKind at = comp_ntype(g->c, argv[0]);
    int ri = (rt == TY_INT || rt == TY_BIGINT);
    int ai = (at == TY_INT || at == TY_BIGINT);
    if (ri && ai && !cr_user_method_ok(g, name, rt, 1)) {
      buf_puts(b, "((");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ") // (");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, "))");
      return 1;
    }
  }
  /* Ruby's Numeric#modulo is the `%` algorithm under another name: Crystal's
     Int#modulo already floors, but Float#modulo answers +0.0 for a zero result
     where Ruby keeps the DIVIDEND's sign, and a mixed Integer/Float pair needs
     the float helper (see the `%` arm above). */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "modulo")) {
    TyKind rt = comp_ntype(g->c, recv);
    TyKind at = comp_ntype(g->c, argv[0]);
    int ri = (rt == TY_INT || rt == TY_BIGINT), rf = (rt == TY_FLOAT);
    int ai = (at == TY_INT || at == TY_BIGINT), af = (at == TY_FLOAT);
    if ((ri || rf) && (ai || af) && !cr_user_method_ok(g, name, rt, 1)) {
      if (ri && ai) {
        buf_puts(b, "((");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ") % (");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, "))");
      } else {
        g->uses_flt_mod = 1;
        buf_puts(b, "sp_flt_mod((");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ").to_f64, (");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ").to_f64)");
      }
      return 1;
    }
  }
  /* Ruby's Range#% is an alias for Range#step (`(1..10) % 3`); Crystal's Range
     has no `%`, so emit the step call. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "%") &&
      (comp_ntype(g->c, recv) == TY_RANGE || comp_ntype(g->c, recv) == TY_STR_RANGE)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".step(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Inside a paired optional-block method (cr_emit_method's def pair for a
     body that reads block_given?), the answer is static: the `&` copy was
     called with a block, the blockless copy was not. Outside a pair the name
     is not allowlisted and stays refused by the generic gate. */
  if (recv < 0 && argc == 0 && block < 0 && sp_streq(name, "block_given?") &&
      g->blockcopy) {
    buf_puts(b, g->blockcopy == 1 ? "true" : "false");
    return 1;
  }
  /* Ruby's `x.match?(p[, pos])`: a Bool probe that leaves $~ untouched.
     Crystal has no match?, so the sp_match_p helpers answer it without any
     MatchData side effect. String and Regex receivers swap argument order, so
     each shape is its own overload; a String pattern is converted verbatim,
     Ruby-style (its metachars stay active). The two-argument form carries the
     byte offset Ruby matches from, which Crystal's Regex#match takes the same
     way. A pattern or receiver of any other static kind has no overload to
     land on and stays refused by the name allowlist. */
  if (sp_streq(name, "match?") && (argc == 1 || argc == 2)) {
    TyKind rt2 = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    TyKind pt = comp_ntype(g->c, argv[0]);
    int sok = (rt2 == TY_STRING || rt2 == TY_REGEX) &&
              (pt == TY_STRING || pt == TY_REGEX);
    int posok = argc == 1 || comp_ntype(g->c, argv[1]) == TY_INT;
    if (sok && posok) {
      buf_puts(b, "sp_match_p(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      if (argc == 2) { buf_puts(b, ", "); cr_emit_expr(g, argv[1], b); }
      buf_puts(b, ")");
      return 1;
    }
    if (!(pt == TY_STRING || pt == TY_REGEX)) {
      char why[160];
      snprintf(why, sizeof why, "a match? pattern that is not statically a "
                                "String or a Regex (only String and Regex "
                                "patterns have a Crystal overload)");
      cr_mark_unsupported(g, id, why);
      buf_puts(b, "nil");
      return 1;
    }
    if (argc == 2 && comp_ntype(g->c, argv[1]) != TY_INT) {
      cr_mark_unsupported(g, id, "a match? offset argument that is not an Integer");
      buf_puts(b, "nil");
      return 1;
    }
    /* The receiver is of an unknown/poly kind: no Crystal overload can be
       picked and the name is refused honestly by the generic gates. */
  }
  /* Ruby's Kernel#format is Kernel#sprintf -- identical argument semantics.
     Crystal has only sprintf, and its Ruby-compat overload EATS an Array-typed
     argument as the argument list itself (sprintf("%s", arr) answers "1"), so
     an Array-typed argument is wrapped in a one-element tuple, which restores
     the verbatim to_s/inspect rendering Ruby's %s does. A literal format
     carrying a Ruby-only directive -- the named %<name>s / %{name} forms, or
     the positional %1$s numbering -- has no Crystal spelling and stays refused
     at the Ruby line rather than in an overload error; a non-literal format
     cannot be screened for those, so it is refused the same way. */
  if (recv < 0 && argc >= 1 &&
      (sp_streq(name, "format") || sp_streq(name, "sprintf"))) {
    if (cr_emit_bin_fmt(g, id, argv[0], argc > 1 ? argv + 1 : argv, argc - 1, b))
      return 1;
    if (nt_kind(g->nt, argv[0]) != NK_StringNode) {
      cr_mark_unsupported(g, id, "a format string that is not a literal (the "
                                 "Ruby-only named/positional directives cannot "
                                 "be screened)");
      buf_puts(b, "nil");
      return 1;
    }
    const char *fmt = nt_str(g->nt, argv[0], "content");
    const char *bad = NULL;
    for (const char *p = fmt; *p && !bad; p++) {
      if (*p != '%') continue;
      p++;
      if (!*p) break;
      if (*p == '<' || *p == '{') { bad = "a Ruby-only named format directive (%<name> / %{name})"; break; }
      const char *d = p;
      while (*d >= '0' && *d <= '9') d++;
      if (d != p && *d == '$') { bad = "a Ruby-only positional format directive (%1$s)"; break; }
      /* Skip the rest of this directive: flags, width, precision. */
      if (*d == '+' || *d == '-' || *d == ' ' || *d == '#' || *d == '0') d++;
      while ((*d >= '0' && *d <= '9') || *d == '*') d++;
      if (*d == '.') d += (*d && *(d + 1) == '*') ? 2 : 1;
    }
    if (bad) {
      cr_mark_unsupportedf(g, id, "%s (Crystal's sprintf has no equivalent)", bad);
      buf_puts(b, "nil");
      return 1;
    }
    /* Ruby's %p is "inspect the argument"; Crystal's sprintf has no %p
       directive (it raises "Malformed format string"). The exact one-directive
       form is the common `format("%p", x)`, whose value is x.inspect; a width
       or flag around %p is not modeled and keeps the raising path. */
    if (argc == 2 && fmt && sp_streq(fmt, "%p")) {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ").inspect");
      return 1;
    }
    buf_puts(b, "sprintf(\"");
    cr_emit_escaped(b, fmt ? fmt : "", fmt ? nt_str_len(g->nt, argv[0], "content") : 0);
    buf_puts(b, "\"");
    int carg = cr_fmt_c_index(fmt);
    for (int i = 1; i < argc; i++) {
      buf_puts(b, ", ");
      if (ty_is_array(comp_ntype(g->c, argv[i])))
        buf_puts(b, "{("), cr_emit_expr(g, argv[i], b), buf_puts(b, ")}");
      else if (i == carg && comp_ntype(g->c, argv[i]) == TY_STRING)
        /* %c's Ruby semantics take the first character of a String argument;
           the argument-list rewrite happens here, one arm above the sugar. */
        buf_puts(b, "(("), cr_emit_expr(g, argv[i], b), buf_puts(b, ")[0])");
      else
        cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Integer#divmod answers [quotient, modulus] with floor division;
     Crystal's Int#divmod answers the same pair as a Tuple, whose inspect is
     `{q, r}` rather than Ruby's `[q, r]` (and whose masgn would be a tuple
     target). `.to_a` restores Ruby's Array shape. Only an Integer divisor:
     Float#divmod is CRuby's flodivmod pair (a different rounding rule) and
     keeps its refusal. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "divmod") &&
      (comp_ntype(g->c, recv) == TY_INT || comp_ntype(g->c, recv) == TY_BIGINT) &&
      comp_ntype(g->c, argv[0]) == TY_INT &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".divmod(");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ").to_a");
    return 1;
  }
  /* Ruby's Integer#chr answers a String; Crystal's Int#chr answers a Char, so
     `.to_s` restores Ruby's value shape. Ruby's bare form admits 0..255 and
     raises RangeError for anything larger; Crystal's accepts the whole
     codepoint range, so a >255 codepoint is a named divergence (Ruby raises,
     this prints the UTF-8 char). A Float receiver is NoMethodError-free in
     Ruby terms (Float has no chr) and has no Crystal form either, so it stays
     with the allowlist refusal. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "chr") &&
      (comp_ntype(g->c, recv) == TY_INT || comp_ntype(g->c, recv) == TY_BIGINT)) {
    g->uses_int_chr = 1;
    g->uses_range_error = 1;
    buf_puts(b, "sp_int_chr_b(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Hash#to_h with no block is the identity (a Hash answers itself, a
     defaulted Hash keeps its default); Crystal has no Hash#to_h. Emit the
     receiver, which is the same object Ruby answers. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_h") &&
      ty_is_hash(comp_ntype(g->c, recv)) && !cr_recv_boxed(g, recv) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    cr_emit_recv(g, recv, b);
    return 1;
  }
  /* Ruby's Hash#to_hash answers the RECEIVER itself (`h.to_hash.equal?(h)` is
     true, and a write through the answer is visible in `h`), so it is the
     receiver, not a copy. Crystal has no Hash#to_hash at all. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_hash") &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    cr_emit_recv(g, recv, b);
    return 1;
  }
  /* Ruby's Hash#merge with NO argument answers a shallow copy of the hash;
     Crystal's merge requires the other hash ("given 0, expected 1"). */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "merge") &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".dup");
    return 1;
  }
  /* Enumerable#count(item) on a HASH counts ENTRIES: Ruby compares each
     `[key, value]` Array with `==`, while Crystal yields a Tuple, so
     `{a: 1}.count([:a, 1])` answered 0 where Ruby answers 1. */
  if (recv >= 0 && block < 0 && argc == 1 && sp_streq(name, "count") &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 1)) {
    g->uses_hash_count = 1;
    buf_puts(b, "sp_hash_count(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby's Hash#slice / #except build a new hash from a key list (slice keeps
     the listed keys in ARGUMENT order, except keeps the receiver's order without
     them; both compare keys with eql?+hash, so `{1 => "i"}.slice(1.0)` is empty).
     Crystal has neither, so the helpers below do the pick. */
  if (recv >= 0 && block < 0 &&
      (sp_streq(name, "slice") || sp_streq(name, "except")) &&
      ty_is_hash(comp_ntype(g->c, recv)) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    int keep = sp_streq(name, "slice");
    g->uses_hash_slice |= keep;
    g->uses_hash_except |= !keep;
    g->uses_eql = 1;
    buf_printf(b, "%s(", keep ? "sp_hash_slice" : "sp_hash_except");
    cr_emit_recv(g, recv, b);
    for (int i = 0; i < argc; i++) {
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[i], b);
    }
    buf_puts(b, ")");
    return 1;
  }
  /* A receiver whose class is not statically known can be an Integer (chr is
     that codepoint) or a String (its first character); the two Crystal forms
     differ, and a union has neither, so name the refusal rather than ship the
     build error. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "chr") &&
      (comp_ntype(g->c, recv) == TY_POLY ||
       comp_ntype(g->c, recv) == TY_UNKNOWN)) {
    cr_mark_unsupported(g, id, "String#chr/Integer#chr on a receiver whose class "
                              "is not statically known (the two Crystal forms "
                              "differ)");
    buf_puts(b, "nil");
    return 1;
  }
  /* Ruby's String#chr is a different construct: the first CHARACTER of the
     string ("あいう".chr is "あ", "".chr is ""). Crystal has no String#chr, but
     the spelling s[0, 1] is exact -- String#[] counts characters in both
     languages, so a multibyte first char and the empty receiver are
     reproduced byte for byte and no divergence is pinned beyond it. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "chr") &&
      comp_ntype(g->c, recv) == TY_STRING) {
    buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ")[0, 1]");
    return 1;
  }
  /* Ruby's rand(3.5) answers an Integer in 0...floor(n) (rand(3.5) is
     rand(3)); Crystal's rand carries the Float through and answers a Float.
     A receiverless call with a statically-Float argument is rewritten through
     to_i (Ruby floors). Bare, Int, and Range arguments are Crystal-identical
     and ride the allowlist entry; any other static argument kind (a poly or
     symbol-typed box) has no Crystal overload and is refused here. */
  if (recv < 0 && argc == 1 && sp_streq(name, "rand")) {
    TyKind at = comp_ntype(g->c, argv[0]);
    if (at == TY_FLOAT) {
      buf_puts(b, "rand(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ".to_i)");
      return 1;
    }
    if (at != TY_INT && at != TY_RANGE && at != TY_STR_RANGE) {
      cr_mark_unsupported(g, id, "a rand argument whose type is not statically "
                                "an Integer, a Float, or a Range (Crystal's "
                                "rand has no overload for the union)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* Ruby's String#scan answers one entry per match: the whole-match String
     when the pattern has no captures, otherwise the Array of captures
     (non-participating groups stay nil). Crystal's scan yields MatchData, so
     the entry shape is rebuilt by the runtime helper, whose block form also
     answers the receiver -- Ruby's scan with a block does. The pattern must
     be statically a String (Ruby converts it to a regex verbatim, metachars
     and all) or a Regex; anything else has no overload to land on. A
     two-value Ruby block (`|a, b|`) auto-splats the entry, which needs the
     same desugar ty_block_yield would give -- its scan row is shape-gapped,
     so the remap sets blk_splat_hint around it. */
  if (recv >= 0 && argc == 1 && comp_ntype(g->c, recv) == TY_STRING &&
      sp_streq(name, "scan")) {
    TyKind pt = comp_ntype(g->c, argv[0]);
    if (pt != TY_STRING && pt != TY_REGEX) {
      cr_mark_unsupported(g, id, "a String#scan pattern whose type is not "
                                 "statically a String or a Regex (only String "
                                 "and Regex patterns have a Crystal overload)");
      buf_puts(b, "nil");
      return 1;
    }
    buf_puts(b, "sp_scan_ruby(");
    cr_emit_recv(g, recv, b);
    buf_puts(b, ", ");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    if (block >= 0) {
      g->blk_splat_hint = 1;
      cr_emit_block(b, g, block, 0, recv, name);
      g->blk_splat_hint = 0;
    }
    return 1;
  }
  /* Ruby's String#each_line yields each line WITH its trailing terminator;
     Crystal's chomps by default (lines(["a","b"]-style both ways exist),
     chomp: false restores CRuby's exact answer, and the block form answers
     the receiver. Ruby's separator-argument form shown as
     `each_line(sep)` splits and KEEPS the separator; Crystal's each_line
     takes no separator, so that shape stays refused. */
  if (recv >= 0 && comp_ntype(g->c, recv) == TY_STRING && sp_streq(name, "each_line")) {
    if (argc > 0) {
      cr_mark_unsupported(g, id, "a String#each_line with a separator argument "
                                 "(Crystal's each_line has no separator form)");
      buf_puts(b, "nil");
      return 1;
    }
    /* Block + used value: Ruby's each_line answers the receiver; Crystal's
       answers nil. The tape (cr_emit_self_return_wrap) handles exactly this
       shape but is keyed on the plain iterator emission, which would answer
       with Crystal's chomped lines. Wrap here with the same tap spelling,
       chomp: false inside. A `break` in the block would not survive the tap
       (Ruby answers the break value), so such a call is refused at the Ruby
       line instead. */
    if (block >= 0 && g->cur_ctx.value) {
      if (cr_subtree_has_kind(g, block, NK_BreakNode)) {
        cr_mark_unsupported(g, block, "a break in a used String#each_line (the tap wrap would lose the break value)");
        buf_puts(b, "nil");
        return 1;
      }
      char tmp[48];
      snprintf(tmp, sizeof tmp, "__cr_ret%d", g->tmp_seq++);
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".tap { |%s| %s.each_line(chomp: false) ", tmp, tmp);
      cr_emit_block(b, g, block, 0, recv, name);
      buf_puts(b, " }");
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".each_line(chomp: false)");
    if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
    return 1;
  }

  /* Ruby's Enumerable#minmax answers a 2-element Array (nil-padded when empty);
     Crystal's minmax raises on an empty collection and answers a Tuple.
     `minmax?` answers a nil-padded Tuple for the same value, and `.to_a`
     restores Ruby's Array shape and the [nil, nil] empty answer. Array/Range
     only -- a Hash's minmax folds [k, v] pairs (a different shape). */
  if (recv >= 0 && block < 0 && sp_streq(name, "minmax") &&
      (ty_is_array(comp_ntype(g->c, recv)) || comp_ntype(g->c, recv) == TY_RANGE)) {
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".minmax?.to_a");
    return 1;
  }

  /* ---- rung #2 (2026-10-18): the second cheap per-name batch. Every name
     below was probed by building and running Crystal 1.21 against CRuby; the
     gates let through exactly the probed shapes and name every other. ---- */
  /* Bare calls: Ruby defines all of these on a receiver, never on Kernel, so
     a receiverless spelling would emit a call Crystal cannot resolve. */
  if (recv < 0 && !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) {
    static const char *const need_recv[] = {
      "zero?", "sort!", "uniq!", "sort_by!", "reverse_each", "replace",
      "lines", "each_char", "product", NULL };
    for (int i = 0; need_recv[i]; i++)
      if (sp_streq(name, need_recv[i])) {
        cr_mark_unsupported(g, id, "a bare call to a method Ruby defines on a receiver");
        buf_puts(b, "nil");
        return 1;
      }
  }
  /* GC.start: Crystal has no GC.start, but GC.collect is the same "run a
     collection now" request and neither is observable on stdout, so the
     statement form is rewritten. A used value still falls into the named
     refusal below (Ruby answers the GC module), as does every call when the
     program defines its own GC. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "start") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      sp_streq(nt_str(g->nt, recv, "name"), "GC")) {
    int user_gc = 0;
    for (int i = 0; i < g->c->nclasses; i++)
      if (g->c->classes[i].name && sp_streq(g->c->classes[i].name, "GC")) user_gc = 1;
    if (!user_gc && g->cur_ctx.value == 0) { buf_puts(b, "GC.collect"); return 1; }
  }
  /* String#lines: Crystal's lines chomps by default, Ruby's keeps the
     terminators; chomp: false restores Ruby's exact answer (probed). Crystal
     1.21 knows only the chomp form, so the separator forms (lines(sep), the
     paragraph-mode lines("")) and the block form (Crystal rejects a block on
     lines at compile time) are named. */
  if (recv >= 0 && comp_ntype(g->c, recv) == TY_STRING && sp_streq(name, "lines") &&
      !cr_user_method_ok(g, name, TY_STRING, 0)) {
    if (argc > 0 || block >= 0) {
      cr_mark_unsupported(g, id, "a String#lines with a separator or block (Crystal's "
                                 "lines has only a chomp option)");
      buf_puts(b, "nil");
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".lines(chomp: false)");
    return 1;
  }
  /* String#each_char mirrors chars above: the blockless chained form maps each
     Char back to a one-character String; a block form is refused rather than
     silently Char-typing the block parameter. */
  if (recv >= 0 && argc == 0 && comp_ntype(g->c, recv) == TY_STRING &&
      sp_streq(name, "each_char") && !cr_user_method_ok(g, name, TY_STRING, 0)) {
    if (block >= 0) {
      cr_mark_unsupported(g, id, "String#each_char with a block (Crystal's each_char "
                                 "yields Char; Ruby's yields one-character Strings)");
      buf_puts(b, "nil");
      return 1;
    }
    cr_emit_recv(g, recv, b);
    buf_puts(b, ".chars.map(&.to_s)");
    return 1;
  }
  /* zero? is numeric in Ruby and Number-side in Crystal, so the concrete
     numeric receivers pass through to Crystal's own zero?. Widened receivers
     keep the dynamic-dispatch model's answer; everything else is named. */
  if (recv >= 0 && argc == 0 && block < 0 && sp_streq(name, "zero?") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind zt = comp_ntype(g->c, recv);
    if (zt != TY_INT && zt != TY_BIGINT && zt != TY_FLOAT &&
        zt != TY_POLY && zt != TY_UNKNOWN) {
      cr_mark_unsupported(g, id, "Ruby's zero? is numeric; this receiver has no zero?");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* Ruby's uniq/uniq! dedupe with hash+eql?; Crystal's with ==, so `[2.0, 2]`
     keeps both elements in Ruby and collapses to `[2.0]` in Crystal. A
     receiver the analyzer left poly is monomorphized per call site, so its
     element kinds are known only at Crystal's own compile time -- the eql?
     helper pair answers Ruby's rule for any of them. A boxed/pinned carrier
     keeps its own path (its elements are SpValues, whose eql? is the parked
     container rung). */
  if (recv >= 0 && block < 0 && argc == 0 &&
      (sp_streq(name, "uniq") || sp_streq(name, "uniq!")) &&
      (srt == TY_POLY || srt == TY_UNKNOWN || srt == TY_POLY_ARRAY) &&
      !cr_node_is_spvalue(g, recv) && cr_recv_pin_kind(g, recv) == 0 &&
      !cr_user_method_ok(g, name, srt, 0) &&
      (sp_streq(name, "uniq") || !g->cur_ctx.value)) {
    g->uses_eql = 1;
    g->uses_uniq_eql = 1;
    if (sp_streq(name, "uniq!")) {
      /* In place: Ruby's uniq! mutates the receiver (its nil-when-unchanged
         VALUE is refused in value position, so a statement is the only use). */
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".replace(sp_uniq_eql(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, "))");
    } else {
      buf_puts(b, "sp_uniq_eql(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
    }
    return 1;
  }
  /* sort!/sort_by!/replace: Crystal's Array spells them identically, and all
     three answer the receiver in both languages (probed, with the block
     comparator). Only Array receivers; sort_by! needs its block in both
     languages. uniq! is NOT rewritten here: Ruby answers nil when nothing was
     removed while Crystal answers the receiver, so its used value diverges --
     it passes at statement position and is named otherwise. */
  if (recv >= 0 && (sp_streq(name, "sort!") || sp_streq(name, "uniq!") ||
                    sp_streq(name, "sort_by!") || sp_streq(name, "replace")) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind bt = comp_ntype(g->c, recv);
    if (!ty_is_array(bt)) {
      /* leave other receivers to the receiver-typed tables (Hash#replace is
         named there); name the shapes no table covers. */
      if (bt == TY_STRING || bt == TY_STRBUF) {
        if (sp_streq(name, "replace"))
          cr_mark_unsupported(g, id, "Ruby's String mutators have no Crystal form "
                                     "(Crystal's String is immutable)");
        else
          cr_mark_unsupportedf(g, id, "Ruby's %s is an Array mutator; this receiver "
                                      "has no Crystal form", name);
        buf_puts(b, "nil");
        return 1;
      }
      if (bt != TY_UNKNOWN && bt != TY_POLY &&
          !(ty_is_hash(bt) && sp_streq(name, "replace"))) {
        cr_mark_unsupportedf(g, id, "Ruby's %s is an Array mutator; this receiver "
                                    "has no Crystal form", name);
        buf_puts(b, "nil");
        return 1;
      }
    } else if (sp_streq(name, "sort_by!") && block < 0) {
      cr_mark_unsupported(g, id, "sort_by! without a block");
      buf_puts(b, "nil");
      return 1;
    } else if (sp_streq(name, "uniq!") && g->cur_ctx.value) {
      cr_mark_unsupported(g, id, "the value of a uniq! (Ruby answers nil when "
                                 "nothing was removed; Crystal answers the receiver)");
      buf_puts(b, "nil");
      return 1;
    } else if (sp_streq(name, "replace")) {
      if (argc != 1) {
        cr_mark_unsupported(g, id, "Array#replace with another arity than one argument");
        buf_puts(b, "nil");
        return 1;
      }
      TyKind at = comp_ntype(g->c, argv[0]);
      if (at != bt) {
        cr_mark_unsupported(g, id, "Array#replace with a widened or foreign-typed "
                                   "operand (Crystal's replace requires the same "
                                   "element type)");
        buf_puts(b, "nil");
        return 1;
      }
    }
  }
  /* reverse_each: Crystal answers it on Array and on a Range, block form or
     not (a blockless one answers an Enumerator in both languages, and the
     block form's self-answer is already wrapped by cr_iter_returns_self's
     tape). Only Range shapes that cannot compile there are refused: a
     beginless Range (its expansion reads the nil endpoint -- probed), a
     Float- or String-bounded Range (the same succ/step gap as every other
     iteration on those), and a Range that arrives as a value, where the type
     model cannot see whether it has a begin at all. */
  if (recv >= 0 && sp_streq(name, "reverse_each") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind rt2 = comp_ntype(g->c, recv);
    /* Blockless Enumerable chains arrive here as `...each_with_index().to_a`;
       Crystal's each_with_index/each_pair Enumerators carry their elements as
       Tuples, so the chain materializes [{20, 1}] where Ruby answers [[20, 1]]. */
    if (block < 0 && nt_kind(g->nt, recv) == NK_CallNode) {
      int inner = recv;
      const char *inn = nt_str(g->nt, inner, "name");
      if (inn && sp_streq(inn, "to_a")) {
        inner = nt_ref(g->nt, inner, "receiver");
        inn = inner >= 0 ? nt_str(g->nt, inner, "name") : NULL;
      }
      if (inn && (sp_streq(inn, "each_with_index") || sp_streq(inn, "each_pair")) &&
          inner >= 0 && nt_ref(g->nt, inner, "block") < 0) {
        cr_mark_unsupported(g, id, "reverse_each after a blockless each_with_index/"
                                   "each_pair (Crystal's Enumerator carries those "
                                   "elements as Tuples)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    if (rt2 == TY_STR_RANGE || rt2 == TY_FLOAT_RANGE ||
        (rt2 == TY_RANGE && nt_kind(g->nt, recv) != NK_RangeNode) ||
        (nt_kind(g->nt, recv) == NK_RangeNode && nt_ref(g->nt, recv, "left") < 0)) {
      cr_mark_unsupported(g, id, "reverse_each on this Range (Crystal's expansion "
                                 "needs a begin and steppable endpoints)");
      buf_puts(b, "nil");
      return 1;
    }
  }
  /* Array#product: Ruby answers an Array of 2-element Arrays; Crystal's own
     product is deprecated and answers Tuples, but cartesian_product answers
     those same pairs in Ruby's order, and `.map(&.to_a)` restores Array
     elements -- probed byte-identical. The rewrite calls a Crystal method on
     BOTH sides, so both must carry a static Crystal array type (the gate's
     own test): a receiver the emitter keeps as a raw SpValue handle has no
     cartesian_product to call. Every other product shape (block, several
     operands, non-Array or widened operand) is named. */
  if (recv >= 0 && sp_streq(name, "product") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind pt = argc == 1 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    TyKind at = argc == 1 ? comp_ntype(g->c, argv[0]) : TY_UNKNOWN;
    int conc = 0;
    if (argc == 1 && block < 0 && ty_is_array(pt) && ty_is_array(at)) {
      /* A side may keep the analyzer's widened kind if the NODE is a literal
         array: those emit as a real Crystal `Array(SpValue)` value. Only a
         widened local or call result stays a raw SpValue handle. */
      int pok = nt_kind(g->nt, recv) == NK_ArrayNode, aok = nt_kind(g->nt, argv[0]) == NK_ArrayNode;
      Buf pr;
      conc = 1;
      memset(&pr, 0, sizeof pr);
      if (!pok && !cr_map_type(g, pt, &pr)) conc = 0;
      free(pr.p);
      memset(&pr, 0, sizeof pr);
      if (!aok && !cr_map_type(g, at, &pr)) conc = 0;
      free(pr.p);
    }
    if (conc) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".cartesian_product(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ").map(&.to_a)");
      return 1;
    }
    cr_mark_unsupported(g, id, "a product other than `a.product(b)` on Crystal-typed "
                               "arrays (Crystal spells it cartesian_product, whose "
                               "answer is Tuples)");
    buf_puts(b, "nil");
    return 1;
  }
  /* case equality: Crystal's Object#=== is ==, exactly Ruby's (probed on Bool,
     Array, Hash, String and user-class receivers, cross-type included), so the
     name rides the generic emitter like `==` does. Class-object receivers need
     nothing extra here: a constant emits through cr_const_remap/cr_core_class_name
     first, so `Integer === 5` arrives at Crystal as `Int64 === 5` -- Module#===,
     Ruby's instance test, in both languages. Two operand shapes are refused
     because Crystal cannot compile them, not because they mean something
     different: Range#=== expands into endpoint comparisons (a foreign-typed
     operand is a build error inside range.cr, while Ruby answers false), and
     Regex#=== takes a String. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "===") &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    TyKind et = comp_ntype(g->c, recv);
    if (et == TY_REGEX) {
      TyKind aty = comp_ntype(g->c, argv[0]);
      if (aty != TY_STRING && aty != TY_STRBUF) {
        cr_mark_unsupported(g, id, "=== against a Regexp with a non-String operand "
                                   "(Crystal's Regex#=== takes a String)");
        buf_puts(b, "nil");
        return 1;
      }
    }
    if (et == TY_RANGE || et == TY_STR_RANGE) {
      TyKind aty = comp_ntype(g->c, argv[0]);
      int ok = et == TY_RANGE ? (aty == TY_INT || aty == TY_FLOAT || aty == TY_BIGINT)
                              : (aty == TY_STRING || aty == TY_STRBUF);
      if (!ok) {
        cr_mark_unsupported(g, id, "=== against a Range with a foreign-typed operand "
                                   "(Crystal compares it to the endpoints)");
        buf_puts(b, "nil");
        return 1;
      }
    }
  }

  /* Ruby's `Klass === x` is Module#===, i.e. `x.is_a?(Klass)`. Crystal's
     `Class#===` answers the same at RUN time but does not narrow the operand,
     so `unless String === s; return; end; s.size` kept `s` nilable and did not
     build ("undefined method 'size' for Nil"). Emitting the instance test in
     the narrowing direction is exact and fixes the flow. Only a definite class
     takes it: a module (Crystal's `is_a?` on a mixin is not Ruby's), the
     ancestor folds (Object/BasicObject/Numeric/Comparable/Kernel), a runtime
     class value and the mutable-String union keep the old spelling. */
  if (recv >= 0 && argc == 1 && block < 0 && sp_streq(name, "===") &&
      nt_kind(g->nt, recv) == NK_ConstantReadNode &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    const char *cn = nt_str(g->nt, recv, "name");
    /* `===` never raises on a nil operand (Ruby answers false, and the module
       folds answer true), so the operand is a nil-tolerant read: `String ===
       h[:b]` on a missing key must answer false, not raise KeyError. */
    int sav_nok = g->nil_ok;
    g->nil_ok = 1;
    static const char *const cr_eqq_exact[][2] = {
      { "Integer", "Int" }, { "Float", "Float64" }, { "String", "String" },
      { "Symbol", "Symbol" }, { "Array", "Array" }, { "Hash", "Hash" },
      { "Range", "Range" }, { "NilClass", "Nil" }, { "Time", "Time" },
    };
    const char *dst = NULL;
    char cbuf[256];
    /* Ruby's `Object`/`BasicObject`/`Kernel` answer true for every value, but
       the operand still runs (Ruby reads it once), so fold to a begin/end that
       evaluates it. `Numeric` is Crystal's Number. `Comparable` is Crystal's
       Comparable for the scalar kinds Ruby mixes in; an Array answers true in
       Crystal where Ruby answers false, so an array/hash operand keeps the old
       spelling. */
    if (cn && (sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") ||
               sp_streq(cn, "Kernel"))) {
      buf_puts(b, "(begin ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, "; true end)");
      g->nil_ok = sav_nok;
      return 1;
    }
    if (cn && sp_streq(cn, "Numeric") && !cr_node_is_spvalue(g, argv[0])) {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ".is_a?(Number))");
      g->nil_ok = sav_nok;
      return 1;
    }
    if (cn && sp_streq(cn, "Comparable") && !cr_node_is_spvalue(g, argv[0]) &&
        !ty_is_array(comp_ntype(g->c, argv[0])) &&
        !ty_is_hash(comp_ntype(g->c, argv[0]))) {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ".is_a?(Comparable))");
      g->nil_ok = sav_nok;
      return 1;
    }
    if (cn) {
      for (size_t i = 0; i < sizeof cr_eqq_exact / sizeof cr_eqq_exact[0]; i++)
        if (sp_streq(cn, cr_eqq_exact[i][0])) { dst = cr_eqq_exact[i][1]; break; }
      if (!dst) {
        int ci = comp_class_index(g->c, cn);
        if (ci >= 0 && !comp_class_is_module(g->c, &g->c->classes[ci])) {
          cr_class_type_name(cn, 0, cbuf, sizeof cbuf);
          dst = cbuf;
        }
      }
      /* A mutable-String receiver may be an SpStr: the is_a? arm's String case
         tests both, so leave that shape to it. */
      if (dst && sp_streq(cn, "String") &&
          (cr_read_is_spstr(g, argv[0]) || cr_read_may_spstr(g, argv[0])))
        dst = NULL;
    }
    if (dst && !cr_node_is_spvalue(g, argv[0])) {
      buf_puts(b, "(");
      cr_emit_expr(g, argv[0], b);
      buf_printf(b, ".is_a?(%s))", dst);
      g->nil_ok = sav_nok;
      return 1;
    }
  }

  if (cr_emit_binop_call(g, c, b)) return 1;

  if (cr_emit_index_call(g, c, b)) return 1;
  /* A call on a CLASS VALUE (`AddTest.select()`, `Foo.bar`) has no Crystal
     form: a class is a type, not a value, so the emitted `AddTest.select()` is
     "undefined method 'select' for AddTest.class". When the program's own class
     has no class method of that name (walked through its emitted ancestors) the
     shape is named; `new` and the builtin remaps are handled elsewhere. */
  if (recv >= 0 && block < 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode) {
    const char *cn0 = nt_str(g->nt, recv, "name");
    int ci0 = cn0 ? comp_class_index(g->c, cn0) : -1;
    /* A MODULE constant keeps its own path: `Mod === x` and the mixin tests
       are handled by the `===` arm, and Crystal spells a module test through
       `is_a?`. */
    /* A Struct's class surface (`S.members`, `S.keyword_init?`) is SYNTHESIZED,
       not a DefNode scope, so it never reaches this arm. */
    if (ci0 >= 0 && ci0 < g->c->nclasses && !sp_streq(name, "new") &&
        !g->c->classes[ci0].is_struct &&
        !comp_class_is_module(g->c, &g->c->classes[ci0]) &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
      int has = 0;
      for (int c = ci0; c >= 0 && c < g->c->nclasses && !has;
           c = cr_emitted_parent(g, &g->c->classes[c]))
        for (int q = 1; q < g->c->nscopes; q++) {
          Scope *qs = &g->c->scopes[q];
          if (qs->class_id == c && qs->is_cmethod && qs->name &&
              sp_streq(qs->name, name)) { has = 1; break; }
        }
      if (!has) {
        cr_mark_unsupportedf(g, id,
          "a call on a class value ('%s.%s'): Crystal has no class objects",
          cn0, name);
        buf_puts(b, "nil");
        return 1;
      }
    }
  }

  return 0;
}

/* Does any node under `id` have kind `want`? Used to ask whether a block body
   contains a `yield` (Crystal expands exactly those blocks at the call site). */
static int cr_node_has_kind(const NodeTable *nt, int id, NodeKind want, int depth) {
  if (id < 0 || depth > 48) return 0;
  if (nt_kind(nt, id) == want) return 1;
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (cr_node_has_kind(nt, nt_ref_at(nt, id, i), want, depth + 1)) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *a = nt_arr_at(nt, id, i, &n);
    for (int k = 0; k < n; k++)
      if (cr_node_has_kind(nt, a[k], want, depth + 1)) return 1;
  }
  return 0;
}

static void cr_emit_call(CrGen *g, int id, Buf *b) {
  const char *name = nt_str(g->nt, id, "name");
  int recv  = nt_ref(g->nt, id, "receiver");
  int argc  = 0; const int *argv = call_args(g->nt, id, &argc);
  int block = nt_ref(g->nt, id, "block");
  if (!name) { g->unsupported++; buf_puts(b, "nil"); return; }
  /* Crystal inlines a block that itself contains a `yield` into the callee at
     every call site. Handing such a block back to the SAME self-recursive
     yielding method (which the analyzer already marks is_lowered_yield) makes
     that expansion run forever: "recursive block expansion". There is no
     finite Crystal form for the recursive step, so refuse it by name instead of
     shipping a file the compiler rejects with an internal-sounding message. */
  if (block >= 0 && recv < 0 && g->cur_meth && g->cur_meth->name &&
      sp_streq(name, g->cur_meth->name)) {
    Scope *cs = cr_callee_scope_of_node(g, name, id);
    if (cs && cs->is_lowered_yield) {
      int blkbody = nt_ref(g->nt, block, "body");
      if (blkbody >= 0 && cr_node_has_kind(g->nt, blkbody, NK_YieldNode, 0)) {
        cr_mark_unsupported(g, id,
          "a block that itself yields, passed back into the same self-recursive "
          "yielding method (Crystal expands such a block at every call site, so "
          "the recursion never ends)");
        buf_puts(b, "nil");
        return;
      }
    }
  }
  /* A desugared iterator whose RUBY call answers its receiver
     (`enum_self_result`): `recv.upto(limit) { }` became `range.each { }`, but
     Ruby's value is recv. Evaluate the walk, then answer the receiver. Only a
     side-effect-free receiver is re-emitted; anything else would be evaluated
     twice, so it keeps the native (nil) value instead. */
  int selfres = nt_int(g->nt, id, "enum_self_result", -1);
  if (selfres >= 0 && cr_selfres_active != id && cr_node_is_pure_read(g, selfres)) {
    int prev = cr_selfres_active;
    cr_selfres_active = id;
    buf_puts(b, "(");
    cr_emit_call(g, id, b);
    buf_puts(b, "\n");
    cr_emit_expr(g, selfres, b);
    buf_puts(b, ")");
    cr_selfres_active = prev;
    return;
  }
  /* `obj.x = v` (the ASSIGNMENT spelling) evaluates to v, while the writer's
     own return value can be anything; `obj.send(:x=, v)` keeps the writer's
     value. The analyzer marks the assignment-origin node (call_is_setter_assign)
     but emits both through the same call, so wrap the assignment form to answer
     the argument. The argument is re-emitted as the value, which is exact only
     when it is side-effect-free; a call-valued RHS keeps the writer's value. */
  if (recv >= 0 && block < 0 && argc == 1 &&
      cr_setter_val_active != id && call_is_setter_assign(g->nt, id) &&
      cr_node_is_pure_read(g, argv[0])) {
    cr_setter_val_active = id;
    buf_puts(b, "(");
    cr_emit_call(g, id, b);
    buf_puts(b, "\n");
    cr_emit_expr(g, argv[0], b);
    buf_puts(b, ")");
    cr_setter_val_active = -1;
    return;
  }
  /* Ruby's `fail` IS Kernel#raise under another name, with the same three
     shapes (`fail`, `fail "msg"`, `fail Class, "msg"`); normalise the name
     before the call is built so every raise arm -- and the generic spelling --
     applies unchanged. A receiverless call only: `x.fail` is a user method. */
  if (recv < 0 && sp_streq(name, "fail") &&
      !cr_user_method_ok(g, name, TY_UNKNOWN, 1)) name = "raise";
  CrCall c = { id, name, recv, argc, argv, block };
  if (cr_emit_call_special(g, &c, b)) return;
  /* Ruby's self-returning element iterators (each, times, upto, ...) answer the
     receiver; Crystal's answer nil. When the value is used, wrap in `tap`. */
  if (cr_emit_self_return_wrap(g, &c, b)) return;
  /* method call: refuse a name we cannot verify, so an unknown method never
     ships as a silent build error. A nil placeholder keeps emission going; the
     run is refused at the end (codegen_program_crystal). */
  Scope *callee = NULL;
  {
    /* A call into a compiler-synthesized "__" helper: the analyzer desugars some
       Ruby methods (between?, <=>, Enumerable#sum, ...) into __cmp_/__enumw_/
       __bam_ wrappers that the C backend emits but this one deliberately skips
       (Crystal's stdlib answers them). We never emit those bodies, so a call to
       one would dangle -- refuse it rather than ship a reference to nothing. */
    if (name[0] == '_' && name[1] == '_') {
      /* The counting-iterator desugar splices `str.each_char.with_index(off)
         { blk }` into `__enumw_str_chars_with_index(str, off) { blk }` (see
         the string-iterator rewrite in analyze.c): it fires when the block
         breaks or the source is no variable to read again. Rebuild the walk
         over `tap`, the one spelling that answers the String the Ruby call
         answers without re-evaluating the source. Ruby yields String pieces
         where Crystal's iterator spells them Char, so the walk is the Array
         of Strings -- `chars.map(&.to_s)` / `lines(chomp: false)`, the same
         remap the block form of each_char already uses, lines asked not to
         chomp because Ruby's each_line keeps the newline. A block that
         BREAKS stays refused: the helper answers the break's value through
         the call's break wrapper, which `tap` cannot answer. */
      const char *witer =
          sp_streq(name, "__enumw_str_chars_with_index") ? "chars.map(&.to_s)" :
          sp_streq(name, "__enumw_str_lines_with_index") ? "lines(chomp: false)" : NULL;
      if (witer && recv < 0 && block >= 0 && argc >= 1 && argc <= 2 &&
          nt_kind(g->nt, block) == NK_BlockNode &&
          !cr_subtree_has_kind(g, block, NK_BreakNode)) {
        char tp[48];
        snprintf(tp, sizeof tp, "__cr_ew%d", g->tmp_seq++);
        buf_puts(b, "(");
        cr_emit_expr(g, argv[0], b);
        buf_printf(b, ").tap { |%s| %s.%s.each_with_index(", tp, tp, witer);
        cr_emit_wi_offset(g, argc - 1, argv + 1, b);
        buf_puts(b, ")");
        cr_emit_block(b, g, block, 0, argv[0], "each_with_index");
        buf_puts(b, " }");
        return;
      }
      /* P22r: a desugared Enumerable call whose Crystal stdlib form is
         identical. The helper is `__enum_m(recv, args)`, the receiver first;
         reconstruct `recv.m(args) { blk }`. A `reduce`/`inject` op-symbol
         argument (`arr.inject(:+)`) has no Crystal form, so it stays refused.
         The block is emitted with the RUBY name (the yield oracle is keyed on
         Ruby names), the call with the Crystal name. */
      /* Finite Array#cycle(n) is synthesized as __enum_cycle__<id>(recv, n). */
      if (strncmp(name, "__enum_cycle__", 14) == 0 && recv < 0 && argc == 2 &&
          ty_is_array(comp_ntype(g->c, argv[0]))) {
        if (block >= 0) {
          cr_emit_expr(g, argv[0], b);
          buf_puts(b, ".cycle(");
          cr_emit_expr(g, argv[1], b);
          buf_puts(b, ").each");
          cr_emit_block(b, g, block, 0, argv[0], "cycle");
        } else {
          buf_puts(b, "Enumerator.new(");
          cr_emit_expr(g, argv[0], b);
          buf_puts(b, ".cycle(");
          cr_emit_expr(g, argv[1], b);
          buf_puts(b, ").to_a)");
        }
        return;
      }

      char ruby[32];
      TyKind erty = argc >= 1 ? comp_ntype(g->c, argv[0]) : TY_UNKNOWN;
      /* Ruby's Hash#min_by/#max_by/#find answer the winning [k, v] PAIR (or
         nil); the analyzer lowers them to a synthesized helper whose argv[0] is
         the hash and whose block yields |k, v|. Crystal's Hash has none of
         them and enumerates Tuples, so the pairs are materialized (the block's
         two parameters auto-splat a Tuple) and the Tuple answer is mapped back
         to Ruby's two-element Array. The nil arm is dropped when the receiver
         provably never answers one: a non-empty hash literal, or a parameter
         every call site passes one of. */
      if (recv < 0 && block >= 0 && argc >= 1 &&
          ty_is_hash(comp_ntype(g->c, argv[0])) &&
          (strncmp(name, "__enum_min_by__", 15) == 0 ||
           strncmp(name, "__enum_max_by__", 15) == 0 ||
           strncmp(name, "__enum_find__", 13) == 0 ||
           strncmp(name, "__enum_detect__", 15) == 0)) {
        int nonempty = 0;
        if (nt_kind(g->nt, argv[0]) == NK_HashNode) {
          int hn2 = 0;
          nt_arr(g->nt, argv[0], "elements", &hn2);
          nonempty = hn2 > 0;
        } else if (nt_kind(g->nt, argv[0]) == NK_LocalVariableReadNode) {
          const char *rn = nt_str(g->nt, argv[0], "name");
          Scope *ps = comp_scope_of(g->c, argv[0]);
          if (rn && ps) {
            for (int pi2 = 0; pi2 < ps->nparams && !nonempty; pi2++)
              if (ps->pnames[pi2] && sp_streq(ps->pnames[pi2], rn) &&
                  cr_all_calls_nonempty_hash(g, ps, pi2))
                nonempty = 1;
          }
        }
        if (!nonempty) {
          cr_mark_unsupportedf(g, id, "a compiler-synthesized helper call (`%s`)",
                               name);
          buf_puts(b, "nil");
          return;
        }
        int is_min = strncmp(name, "__enum_min_by__", 15) == 0;
        int is_max = strncmp(name, "__enum_max_by__", 15) == 0;
        char tz[32];
        snprintf(tz, sizeof tz, "__spkf%d", g->tmp_seq++);
        buf_puts(b, "(");
        cr_emit_recv(g, argv[0], b);
        buf_puts(b, ").to_a.");
        buf_puts(b, is_min ? "min_by" : is_max ? "max_by" : "find");
        cr_emit_block(b, g, block, 0, argv[0],
                      is_min ? "min_by" : is_max ? "max_by" : "find");
        /* min_by/max_by over a non-empty hash ALWAYS answer a pair; find/detect
           answer nil when nothing matches, which Ruby also does. */
        if (is_min || is_max)
          buf_printf(b, ".try { |%s| [%s[0], %s[1]] }.not_nil!", tz, tz, tz);
        else
          buf_printf(b, ".try { |%s| [%s[0], %s[1]] }", tz, tz, tz);
        return;
      }
      const char *real = cr_enum_passthrough(name, erty, ruby, sizeof ruby);
      int sym_op = 0;
      for (int i = 1; i < argc; i++)
        if (nt_kind(g->nt, argv[i]) == NK_SymbolNode) sym_op = 1;
      if (real && !(sym_op && sp_streq(real, "reduce")) && recv < 0 && argc >= 1) {
        cr_emit_recv(g, argv[0], b);
        buf_printf(b, ".%s(", real);
        for (int i = 1; i < argc; i++) {
          if (i > 1) buf_puts(b, ", ");
          cr_emit_expr(g, argv[i], b);
        }
        buf_puts(b, ")");
        if (block >= 0) cr_emit_block(b, g, block, 0, argv[0], ruby);
        return;
      }
      cr_mark_unsupportedf(g, id, "a compiler-synthesized helper call (`%s`)", name);
      buf_puts(b, "nil");
      return;
    }
    TyKind rt = recv >= 0 ? comp_ntype(g->c, recv) : TY_UNKNOWN;
    int bare = (recv < 0);
    /* is_a?(Const): Crystal's is_a? takes a TYPE, so a constant argument (a
       builtin or user class name) is valid and emitted as-is. A non-constant
       argument (a variable holding a class) has no Crystal form -- refused. */
    int isa_const = (sp_streq(name, "is_a?") || sp_streq(name, "kind_of?")) &&
                    argc == 1 &&
                    (nt_kind(g->nt, argv[0]) == NK_ConstantReadNode ||
                     nt_kind(g->nt, argv[0]) == NK_ConstantPathNode);
    int user_meth = cr_user_method_ok(g, name, rt, bare);
    /* The callee's scope, so an argument at a widened parameter position can be
       boxed to match its SpValue parameter type. */
    if (user_meth) callee = cr_callee_scope(g, name, rt, bare);
    /* Ruby raises ArgumentError at RUN TIME when a statically visible call omits
       a required argument, where Crystal rejects the call at compile time. Emit
       that raise (Ruby's text) for a plain required-parameter method; a call with
       keywords or a splat keeps its own path. */
    {
      Scope *acal = callee ? callee : cr_callee_scope_of_node(g, name, id);
      int kw = 0;
      if (id >= 0) {
        int an = nt_ref(g->nt, id, "arguments");
        if (an >= 0) {
          int kn = 0; nt_arr(g->nt, an, "keywords", &kn);
          kw = kn > 0;
        }
      }
      /* A splat argument can supply the missing ones, so it is not an
         omission: without this a fixed-arity callee called as `f(*[1, 2])`
         folded to Ruby's ArgumentError raise. */
      int any_splat = 0;
      for (int i = 0; i < argc; i++)
        if (nt_kind(g->nt, argv[i]) == NK_SplatNode) any_splat = 1;
      if (acal && acal->body >= 0 && !kw && !any_splat &&
          acal->nparams == acal->nrequired &&
          acal->nrequired > 0 && argc < acal->nrequired &&
          acal->rest_idx < 0 && acal->npost_rest == 0) {
        buf_printf(b, "raise ArgumentError.new(\"wrong number of arguments "
                      "(given %d, expected %d)\")", argc, acal->nrequired);
        return;
      }
    }
    /* A mutable-string read-back (SpStr) inherits its static String type, but
       SpStr has no #to_f; Ruby's String#to_f is the LENIENT scan (0.0 for no
       digits, trailing garbage ignored), so route it through the helper. */
    if (block < 0 && argc == 0 && recv >= 0 && sp_streq(name, "to_f") &&
        cr_read_is_spstr(g, recv)) {
      g->uses_float_conv = 1;
      buf_puts(b, "sp_to_f_arg(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ".to_s)");
      return;
    }
    /* Ruby's String#strip also removes the NUL byte; Crystal's `strip` only
       knows whitespace, so binary data (a String built by `pack("C*")`, a
       socket read) came back with its NULs intact. Route the three trims
       through the runtime's Ruby-conformant set "\0\t\n\v\f\r ". */
    if (block < 0 && argc == 0 && !user_meth && recv >= 0 &&
        (sp_streq(name, "strip") || sp_streq(name, "lstrip") ||
         sp_streq(name, "rstrip")) &&
        (comp_ntype(g->c, recv) == TY_STRING ||
         comp_ntype(g->c, recv) == TY_STRBUF)) {
      g->uses_str_strip = 1;
      buf_printf(b, "sp_str_%s(", name);
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
  /* Ruby's String#chomp/ord/chop have no Crystal form that answers the same
       values. Crystal's own `chomp` leaves a lone trailing "\r" in place where
       Ruby removes it, has no paragraph mode (`chomp("")` removes ALL trailing
       "\n"/"\r\n") and disagrees on `chomp("\n")`; String#ord and String#chop
       do not exist at all. So these route through the runtime's helpers, which
       reproduce CRuby case by case (no-arg, "", "\n", "\r\n", a general
       separator, NUL bytes, multi-byte characters). Ruby's chomp argument must
       be a String or nil (nil is a no-op), so any other static kind keeps its
       name refusal rather than coercing to one of those answers. */
    if (block < 0 && !user_meth && recv >= 0 && cr_recv_definite_str(g, recv)) {
      const char *helper = NULL;
      if (argc == 0 && sp_streq(name, "chomp")) {
        helper = "sp_str_chomp";
        g->uses_str_chomp = 1;
      } else if (argc == 0 && sp_streq(name, "ord")) {
        helper = "sp_str_ord";
        g->uses_str_ord = 1;
      } else if (argc == 0 && sp_streq(name, "chop")) {
        helper = "sp_str_chop";
        g->uses_str_chomp = 1;
        g->uses_str_chop = 1;
      } else if (argc == 1 && sp_streq(name, "chomp") &&
                 (comp_ntype(g->c, argv[0]) == TY_STRING ||
                  comp_ntype(g->c, argv[0]) == TY_STRBUF ||
                  comp_ntype(g->c, argv[0]) == TY_NIL)) {
        helper = "sp_str_chomp";
        g->uses_str_chomp = 1;
      }
      if (helper) {
        if (nt_safe_nav(g->nt, id)) {
          /* `x&.chomp` answers nil when x is nil, so the helper must sit inside
             the `try` (the same rewrite the generic path uses). */
          char tmp[48];
          snprintf(tmp, sizeof tmp, "__cr_sn%d", g->tmp_seq++);
          int sav = g->nil_ok;
          g->nil_ok = 1;
          cr_emit_recv(g, recv, b);
          g->nil_ok = sav;
          buf_printf(b, ".try { |%s| %s(%s", tmp, helper, tmp);
          for (int i = 0; i < argc; i++) {
            buf_puts(b, ", ");
            cr_emit_expr(g, argv[i], b);
          }
          buf_puts(b, ") }");
        } else {
          buf_printf(b, "%s(", helper);
          cr_emit_recv(g, recv, b);
          for (int i = 0; i < argc; i++) {
            buf_puts(b, ", ");
            cr_emit_expr(g, argv[i], b);
          }
          buf_puts(b, ")");
        }
        return;
      }
    }
    /* Ruby's String#delete_prefix/#delete_suffix are Crystal's lchop/rchop
       (probed: a non-matching affix, an empty affix and an empty receiver all
       agree). The argument must be a String in Ruby too. */
    if (block < 0 && argc == 1 && recv >= 0 && !user_meth &&
        (sp_streq(name, "delete_prefix") || sp_streq(name, "delete_suffix")) &&
        (comp_ntype(g->c, recv) == TY_STRING ||
         comp_ntype(g->c, recv) == TY_STRBUF) &&
        (comp_ntype(g->c, argv[0]) == TY_STRING ||
         comp_ntype(g->c, argv[0]) == TY_STRBUF)) {
      cr_emit_recv(g, recv, b);
      buf_printf(b, ".%s(", sp_streq(name, "delete_prefix") ? "lchop" : "rchop");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Object#object_id: a stable Integer per value. Crystal defines
       `object_id` only for reference types, so the scalars need the helper
       (CRuby's tagged formula for an Integer, its fixed ids for nil/true/false).
       A receiver whose class is not statically known keeps its refusal. */
    /* A BOXED receiver: Ruby's object_id is universal, and the boxed dispatch
       seam has no arm for it, so the read is unwrapped here (an SpStr answers
       its own handle, the carrier's identity is the value's). */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        sp_streq(name, "object_id") && cr_node_is_spvalue(g, recv)) {
      g->uses_object_id = 1;
      g->uses_object_id_boxed = 1;
      buf_puts(b, "sp_object_id_boxed(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        sp_streq(name, "object_id") &&
        !(comp_ntype(g->c, recv) == TY_POLY ||
          comp_ntype(g->c, recv) == TY_UNKNOWN)) {
      g->uses_object_id = 1;
      buf_puts(b, "sp_object_id(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's String#oct: a lenient Integer(str, 8) parse with prefix
       auto-detection (0x/0b/0o/0d, or a leading 0 = octal), an optional sign
       before the prefix, underscore separators between digits, and 0 for no
       digits. Crystal has no String#oct. */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        sp_streq(name, "oct") &&
        (comp_ntype(g->c, recv) == TY_STRING ||
         comp_ntype(g->c, recv) == TY_STRBUF)) {
      g->uses_str_oct = 1;
      buf_puts(b, "sp_str_oct(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Comparable#clamp RAISES when min > max ("min argument must be less
       than or equal to max argument"); Crystal's returns a bound silently. A
       Symbol receiver with Symbol bounds is the comparable, non-numeric shape
       the corpus exercises, so it gets a helper; anything else keeps the
       existing path. */
    if (recv >= 0 && block < 0 && argc == 2 && !user_meth &&
        sp_streq(name, "clamp") && comp_ntype(g->c, recv) == TY_SYMBOL &&
        comp_ntype(g->c, argv[0]) == TY_SYMBOL &&
        comp_ntype(g->c, argv[1]) == TY_SYMBOL) {
      g->uses_between = 1;
      buf_puts(b, "sp_sym_clamp(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[1], b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Array#insert with NO values is a no-op that answers the receiver
       (it does not even validate the index); Crystal's insert requires a value.
       The padding form (`insert(i, v)` past the end) needs nil elements and
       keeps its refusal. */
    if (block < 0 && argc == 1 && recv >= 0 && !user_meth &&
        sp_streq(name, "insert") && ty_is_array(comp_ntype(g->c, recv)) &&
        comp_ntype(g->c, argv[0]) == TY_INT) {
      cr_emit_recv(g, recv, b);
      return;
    }
    /* Ruby's Array#insert(i, v) on a LITERAL receiver with a LITERAL index in
       range is exactly Crystal's insert (probed for every negative index down
       to -len-1 and for index == len). Past the end Ruby pads with nil, which a
       typed Array cannot hold, and a dynamic index is undecidable, so both stay
       refused. The value kind must match the literal's (homogeneous) element
       kind or the store would be a build error. */
    if (block < 0 && argc == 2 && recv >= 0 && !user_meth &&
        sp_streq(name, "insert") && nt_kind(g->nt, recv) == NK_ArrayNode &&
        nt_kind(g->nt, argv[0]) == NK_IntegerNode) {
      int n = 0; const int *els = nt_arr(g->nt, recv, "elements", &n);
      int static_len = 1;
      TyKind et = n > 0 ? comp_ntype(g->c, els[0]) : TY_UNKNOWN;
      for (int i = 0; i < n; i++) {
        if (nt_kind(g->nt, els[i]) == NK_SplatNode) static_len = 0;
        if (comp_ntype(g->c, els[i]) != et) static_len = 0;
      }
      long long idx = nt_int(g->nt, argv[0], "value", 0);
      TyKind vt = comp_ntype(g->c, argv[1]);
      if (static_len && n > 0 && idx >= -(long long)n - 1 &&
          idx <= (long long)n && (et == TY_POLY || vt == et)) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".insert(");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[1], b);
        buf_puts(b, ")");
        return;
      }
    }
    /* Ruby's Array#sample with no argument on an EMPTY array answers nil;
       Crystal's `sample` raises IndexError ("Can't sample empty collection").
       Only a literal empty receiver is decided here (the answer is a constant);
       a non-empty sample stays on its existing path. This arm is what lets a
       program with `[].sample` through the set-operation refusal below without
       turning into a crash. */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        sp_streq(name, "sample") && nt_kind(g->nt, recv) == NK_ArrayNode) {
      int sn = 0;
      nt_arr(g->nt, recv, "elements", &sn);
      if (sn == 0) {
        buf_puts(b, "nil");
        return;
      }
    }
    /* Ruby's ZERO-ARGUMENT Array set operations. `difference` and
       `intersection` with no other array answer a shallow copy of the receiver
       (duplicates preserved -- `[1, 1, 2].intersection` is `[1, 1, 2]`), and
       `fetch_values` with no keys answers an empty Array. Crystal has no such
       names. `union` with no argument DEDUPES, and Ruby dedupes with hash/eql?
       where Crystal's `uniq` compares with `==`: 2 and 2.0 are the same element
       to `==` but different to `eql?`, so only a homogeneous scalar receiver
       (whose `==` and `eql?` agree) takes the `uniq` spelling; a poly or nested
       receiver keeps its refusal. */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth) {
      TyKind zt = comp_ntype(g->c, recv);
      if ((sp_streq(name, "difference") || sp_streq(name, "intersection")) &&
          ty_is_array(zt)) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".dup");
        return;
      }
      if (sp_streq(name, "union") &&
          (zt == TY_INT_ARRAY || zt == TY_FLOAT_ARRAY || zt == TY_STR_ARRAY)) {
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".uniq");
        return;
      }
      if (sp_streq(name, "fetch_values") && ty_is_array(zt)) {
        buf_puts(b, "Array(SpValue).new");
        return;
      }
    }
    /* Ruby's Array#fetch_values(*indexes) answers the values at those indexes;
       a missing index raises IndexError unless a block is given, in which case
       the block is called afresh with the ORIGINAL index (negative included).
       Crystal has no such name. The result is boxed (Array(SpValue)) so the
       array's element kind and the block's return kind may differ, exactly as
       Ruby's Array holds them; every element is integer-indexed. */
    if (argc >= 1 && recv >= 0 && !user_meth &&
        sp_streq(name, "fetch_values") && ty_is_array(comp_ntype(g->c, recv)) &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), argc)) {
      int all_int = 1;
      for (int i = 0; i < argc; i++)
        if (comp_ntype(g->c, argv[i]) != TY_INT) all_int = 0;
      if (all_int) {
        g->uses_arr_fetch_values = 1;
        buf_puts(b, "(sp_arr_fetch_values(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ", [");
        for (int i = 0; i < argc; i++) {
          if (i) buf_puts(b, ", ");
          cr_emit_expr(g, argv[i], b);
        }
        buf_puts(b, "])");
        if (block >= 0) cr_emit_block(b, g, block, 0, recv, "fetch_values");
        buf_puts(b, ")");
        return;
      }
    }
    /* Ruby's Array#rotate!/#reverse! mutate the receiver and answer it; Crystal's
       own rotate!/reverse! do exactly that (probed for the negative,
       out-of-range, empty and per-element-kind cases), so the call is native. */
    if (recv >= 0 && block < 0 && !user_meth &&
        (sp_streq(name, "rotate!") || sp_streq(name, "reverse!")) &&
        (ty_is_array(comp_ntype(g->c, recv)) ||
         ty_is_obj_array(comp_ntype(g->c, recv)) ||
         cr_recv_pin_kind(g, recv) == 1) &&
        (sp_streq(name, "reverse!") ? argc == 0 : argc <= 1) &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), argc)) {
      cr_emit_recv(g, recv, b);
      buf_puts(b, sp_streq(name, "rotate!") ? ".rotate!(" : ".reverse!(");
      if (argc == 1) cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Array#delete_at answers nil for an out-of-range index; Crystal's
       raises IndexError and has no nil form, so the helper clamps to nil. A use
       that needs the element (never nil-tolerant) keeps the build error. */
    if (block < 0 && argc == 1 && recv >= 0 && !user_meth &&
        sp_streq(name, "delete_at") && ty_is_array(comp_ntype(g->c, recv)) &&
        comp_ntype(g->c, argv[0]) == TY_INT) {
      g->uses_arr_delete_at = 1;
      buf_puts(b, "sp_arr_delete_at(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ", ");
      cr_emit_expr(g, argv[0], b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Kernel#display writes the receiver's `to_s` to stdout and answers
       nil; Crystal has no display. A user-defined `display` keeps its own path
       (the user-method guard). */
    if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "display") &&
        !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
        (!ty_is_object(comp_ntype(g->c, recv)) ||
         cr_ty_is_struct_class(g, comp_ntype(g->c, recv)))) {
      g->uses_display = 1;
      buf_puts(b, "sp_display(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's Enumerable#chunk answers an Enumerator of [key, members] Arrays,
     omitting elements whose block answer is nil; the corpus materializes it
     with `.to_a`. Crystal has no chunk (chunk_while differs), so the gated
     helper builds the Array of {key, members} Tuples -- the runtime renders a
     Tuple like Ruby's Array, so printing and |k, members| destructuring both
     agree. Only the `.to_a` shape is translated; a bare chunk keeps its
     Enumerator refusal. */
  if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "to_a") &&
      nt_kind(g->nt, recv) == NK_CallNode) {
    const char *cn = nt_str(g->nt, recv, "name");
    int crecv = nt_ref(g->nt, recv, "receiver");
    int cblk = nt_ref(g->nt, recv, "block");
    int cargc = 0;
    call_args(g->nt, recv, &cargc);
    if (cn && sp_streq(cn, "chunk") && crecv >= 0 && cblk >= 0 && cargc == 0 &&
        ty_is_array(comp_ntype(g->c, crecv)) &&
        !cr_user_method_ok(g, cn, comp_ntype(g->c, crecv), 0)) {
      g->uses_chunk = 1;
      buf_puts(b, "sp_chunk(");
      cr_emit_recv(g, crecv, b);
      buf_puts(b, ")");
      cr_emit_block(b, g, cblk, 0, crecv, cn);
      return;
    }
  }
  /* Ruby's Comparable#between? is `(self <=> min) >= 0 && (self <=> max) <= 0`
       with a short circuit, and a bound of the wrong class raises CRuby's
       "comparison of X with Y failed". Crystal has no between? at all, so String
       and Symbol get a gated helper; a bound whose static type is a union (it
       may be a comparable String at run time) keeps the refusal rather than
       raise for it. */
    if (recv >= 0 && block < 0 && argc == 2 && !user_meth &&
        sp_streq(name, "between?")) {
      TyKind rt = comp_ntype(g->c, recv);
      TyKind lo = comp_ntype(g->c, argv[0]), hi = comp_ntype(g->c, argv[1]);
      int s_recv = rt == TY_STRING || rt == TY_STRBUF;
      int sym_recv = rt == TY_SYMBOL;
      int s_bounds = (lo == TY_STRING || lo == TY_STRBUF || lo == TY_NIL) &&
                     (hi == TY_STRING || hi == TY_STRBUF || hi == TY_NIL);
      int sym_bounds = (lo == TY_SYMBOL || lo == TY_NIL) &&
                       (hi == TY_SYMBOL || hi == TY_NIL);
      if ((s_recv && s_bounds) || (sym_recv && sym_bounds)) {
        g->uses_between = 1;
        buf_puts(b, s_recv ? "sp_str_between(" : "sp_sym_between(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[0], b);
        buf_puts(b, ", ");
        cr_emit_expr(g, argv[1], b);
        buf_puts(b, ")");
        return;
      }
    }
    /* Ruby's String#partition/#rpartition answer a THREE-element ARRAY;
       Crystal's answer the same values as a Tuple, which is enough for
       destructuring and `p` but not for `.inspect`, `puts` (Ruby's puts flattens
       an Array) or `.class`. `.to_a` restores Ruby's container. String receivers
       take a String or Regexp separator; an Array receiver takes a block and
       answers the [truthy, falsy] pair. A receiver whose class is not statically
       known keeps its refusal. */
    if (recv >= 0 && !user_meth &&
        (sp_streq(name, "partition") || sp_streq(name, "rpartition")) &&
        !(comp_ntype(g->c, recv) == TY_POLY ||
          comp_ntype(g->c, recv) == TY_UNKNOWN)) {
      int is_str = comp_ntype(g->c, recv) == TY_STRING ||
                   comp_ntype(g->c, recv) == TY_STRBUF;
      int ok = (is_str && block < 0 && argc == 1 &&
                (comp_ntype(g->c, argv[0]) == TY_STRING ||
                 comp_ntype(g->c, argv[0]) == TY_STRBUF ||
                 comp_ntype(g->c, argv[0]) == TY_REGEX)) ||
               (!is_str && ty_is_array(comp_ntype(g->c, recv)) &&
                block >= 0 && argc == 0 && sp_streq(name, "partition"));
      if (ok) {
        cr_emit_recv(g, recv, b);
        buf_printf(b, ".%s(", name);
        for (int i = 0; i < argc; i++) {
          if (i) buf_puts(b, ", ");
          cr_emit_expr(g, argv[i], b);
        }
        buf_puts(b, ")");
        if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
        buf_puts(b, ".to_a");
        return;
      }
    }
    /* Ruby's String#swapcase flips each character's case and leaves everything
       else alone; Crystal has no swapcase (its Char case predicates are
       Unicode-aware, so the helper matches Ruby for ASCII, Latin-1 and Latin
       Extended-A). The option forms (`swapcase(:turkic, ...)`) stay refused. */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        sp_streq(name, "swapcase") &&
        (comp_ntype(g->c, recv) == TY_STRING ||
         comp_ntype(g->c, recv) == TY_STRBUF)) {
      g->uses_str_swapcase = 1;
      buf_puts(b, "sp_str_swapcase(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ")");
      return;
    }
    /* Ruby's NilClass#to_a / #to_h answer an empty container; Crystal's Nil
       has neither. The boxed empty container is what a bare `[]`/`{}` emits in
       a position whose element types are unknown. */
    if (block < 0 && argc == 0 && recv >= 0 && !user_meth &&
        comp_ntype(g->c, recv) == TY_NIL &&
        (sp_streq(name, "to_a") || sp_streq(name, "to_h"))) {
      buf_puts(b, sp_streq(name, "to_h") ? "Hash(SpValue, SpValue).new"
                                         : "Array(SpValue).new");
      return;
    }
    /* Ruby's NilClass#to_i / #to_f answer 0 / 0.0; Crystal's Nil has neither,
       so a literal `nil.to_i` in a rescue-checked conversion was a build error. */
    if (block < 0 && argc == 0 && recv >= 0 &&
        comp_ntype(g->c, recv) == TY_NIL &&
        (sp_streq(name, "to_i") || sp_streq(name, "to_f"))) {
      buf_puts(b, sp_streq(name, "to_i") ? "0_i64" : "0.0");
      return;
    }
    /* Array#pack / String#unpack1: Crystal has neither. Only a LITERAL format
       whose every directive the runtime covers is translated (see
       cr_pack_fmt_ok); anything else keeps its named refusal. */
    if (block < 0 && !user_meth && recv >= 0 && argc == 1 &&
        (sp_streq(name, "pack") || sp_streq(name, "unpack1")) &&
        nt_kind(g->nt, argv[0]) == NK_StringNode) {
      int unp = sp_streq(name, "unpack1");
      const char *pf = nt_str(g->nt, argv[0], "content");
      TyKind prt = comp_ntype(g->c, recv);
      int recv_ok = unp ? (prt == TY_STRING || prt == TY_STRBUF)
                        : (ty_is_array(prt) || prt == TY_POLY_ARRAY);
      int pk_kw = 0;
      int pk_an = nt_ref(g->nt, id, "arguments");
      if (pk_an >= 0) {
        int kn = 0;
        nt_arr(g->nt, pk_an, "keywords", &kn);
        pk_kw = kn > 0;
      }
      if (pf && recv_ok && !pk_kw && cr_pack_fmt_ok(pf, unp)) {
        if (unp) { g->uses_unpack = 1; buf_puts(b, "sp_unpack1("); }
        else     { g->uses_pack = 1;   buf_puts(b, "sp_pack("); }
        cr_emit_recv(g, recv, b);
        buf_printf(b, ", \"%s\")", pf);
        return;
      }
      /* An uncovered directive (or a non-literal format) is refused BY NAME:
         a poly-array receiver otherwise slipped past the concrete-receiver
         gate and emitted Crystal's non-existent `pack`, a build error with no
         clue. */
      cr_mark_unsupported(g, id,
        "Array#pack / String#unpack1: only a literal format whose directives the "
        "backend implements is translated (pack 'C' 'n' 'U' 'm0', unpack 'C')");
      buf_puts(b, "nil");
      return;
    }
    /* Kernel#Integer / Kernel#Float. Crystal has `String#to_i` and `#to_f`,
       but they are LENIENT ("12abc" -> 12, nil -> 0) where Ruby's conversions
       are STRICT: an unparseable String raises ArgumentError (with Ruby's
       "invalid value for Integer(): ..." text), nil/true/a container raises
       TypeError, `Float` with a base arg is an ArgumentError, and `Integer`
       honours 0x/0b/0o/0d prefixes, a leading-zero octal and underscores.
       `Integer` also accepts a base, which Crystal has no form of at all.
       Emit the runtime helper, which reproduces CRuby's answers and messages.
       A user object argument is refused (it may define to_int/to_f, which the
       helper cannot call); a base that is not statically an Integer keeps the
       refusal, because Ruby raises TypeError for it. */
    if (block < 0 && !user_meth && argc >= 1 &&
        (bare || (recv >= 0 && nt_kind(g->nt, recv) == NK_ConstantReadNode &&
                  sp_streq(nt_str(g->nt, recv, "name"), "Kernel")))) {
      int conv_int = sp_streq(name, "Integer");
      int conv_flt = sp_streq(name, "Float");
      TyKind at = comp_ntype(g->c, argv[0]);
      /* `Integer(s, exception: false)` answers nil instead of raising; that
         needs a nilable result type, so the keyword form keeps its refusal. */
      int conv_kw = 0;
      int conv_an = nt_ref(g->nt, id, "arguments");
      if (conv_an >= 0) {
        int kn = 0;
        nt_arr(g->nt, conv_an, "keywords", &kn);
        conv_kw = kn > 0;
      }
      if ((conv_int || conv_flt) && !conv_kw && !ty_is_object(at) &&
          ((conv_int && (argc == 1 || argc == 2)) || (conv_flt && argc == 1)) &&
          (argc == 1 || comp_ntype(g->c, argv[1]) == TY_INT)) {
        g->uses_int_conv |= conv_int;
        g->uses_float_conv |= conv_flt;
        buf_printf(b, "%s(", conv_int ? "sp_int_conv" : "sp_float_conv");
        for (int i = 0; i < argc; i++) {
          if (i) buf_puts(b, ", ");
          cr_emit_expr(g, argv[i], b);
        }
        buf_puts(b, ")");
        return;
      }
    }
    /* A method Crystal does not have on THIS receiver, whatever its name is in
       the allowlist. Checked after the user-method test, so a method the program
       defines always wins, and before the allowlist gate, which cannot see a
       receiver-dependent difference like String#<< versus Array#<<. */
    const char *missing = user_meth ? NULL : cr_missing_method(g, id, recv, name);
    if (missing) {
      char why[176];
      snprintf(why, sizeof why, "method '%s' is not available on this receiver (%s)",
               name, missing);
      cr_mark_unsupported(g, id, why);
      buf_puts(b, "nil");
      return;
    }
    /* A name Crystal spells differently (`prepend` is `unshift`, `kind_of?` is
       `is_a?`, ...) is a KNOWN method: the translation below rewrites it, so the
       allowlist asks about the Crystal spelling. */
    const char *tname0 = cr_translate_name(g, id, recv, name);
    int translated = tname0 && !sp_streq(tname0, name);
    if (!cr_builtin_ok(name) && !translated && !isa_const && !user_meth &&
        !(recv >= 0 && cr_read_is_spstr(g, recv) && cr_spstr_mutator(name))) {
      /* A receiverless call, or a call on a CONCRETE type, is verifiable: an
         unknown method there would be a Crystal build error, so refuse it. A call
         on an untyped (poly/unknown) receiver defers to Crystal's dynamic dispatch
         -- neither we nor Crystal can verify it statically, so allow it through. */
      int concrete = 0;
      /* With the poly runtime on, a widened receiver is not concrete for this
         gate: its methods are answered by the runtime's SpValue, and an unknown
         one is a gap the value's own dispatch reports. With it off, a widened
         receiver keeps the baseline behaviour (refuse an unknown name). */
      if (!bare && !(CR_POLY_DISPATCH && cr_is_poly(rt))) {
        Buf probe; memset(&probe, 0, sizeof probe);
        concrete = cr_map_type(g, rt, &probe); free(probe.p);
      }
      if (bare || concrete) {
        char why[128];
        snprintf(why, sizeof why, "method '%s' is not in the Crystal subset", name);
        cr_mark_unsupported(g, id, why);
        buf_puts(b, "nil");
        return;
      }
    }
  }
  /* A call whose Crystal equivalent has a different shape, not just a different
     name (`Time.at` -> `Time.unix(..).to_local`). Emitted whole, so it runs
     before the generic receiver/method/argument form below. */
  if (block < 0 && cr_call_remap(g, id, recv, name, b)) return;
  const char *mname = cr_translate_name(g, id, recv, name);
  /* Ruby's `str.match(re) { |m| ... }` / `re.match(str) { |m| ... }` yields the
     MatchData to the block and answers the BLOCK's value, or nil when the
     pattern does not match (the block never runs). Crystal's `match` takes no
     block at all ("'String#match' is not expected to be invoked with a block"),
     but its answer is already the `MatchData?`, so `.try` is the exact rewrite:
     it skips the block on a miss and answers nil. The receiver is
     parenthesised because Crystal binds `do ... end` to the LEFTMOST call in
     the expression, which would hand the block back to `match`. */
  if (block >= 0 && recv >= 0 && argc == 1 && sp_streq(name, "match") &&
      (comp_ntype(g->c, recv) == TY_STRING || comp_ntype(g->c, recv) == TY_REGEX) &&
      !nt_safe_nav(g->nt, id) &&
      !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0)) {
    buf_puts(b, "(");
    cr_emit_recv(g, recv, b);
    buf_printf(b, ").%s(", mname);
    cr_emit_args(g, argv, argc, b);
    buf_puts(b, ").try");
    cr_emit_block(b, g, block, 0, recv, name);
    return;
  }
  /* A program that gives a class its own `nil?` (emitted as sp_nil_pred_user,
     see cr_def_name) cannot use Crystal's pseudo-method at the call site: Ruby
     answers the class's method for an instance of it and NilClass#nil? for nil,
     which is the sp_nil_pred overload set. The boxed/poly receiver paths below
     keep their own `sp_nil?` tag test, so a value the analyzer widened is not
     routed here. */
  if (block < 0 && argc == 0 && recv >= 0 && sp_streq(name, "nil?") &&
      !nt_safe_nav(g->nt, id) &&
      !cr_node_is_spvalue(g, recv) && !cr_recv_boxed(g, recv) &&
      !cr_recv_boxed_global(g, recv)) {
    int npc[64];
    if (cr_nil_pred_classes(g, npc, 64) > 0) {
      g->uses_nil_pred = 1;
      /* A simple read is emitted twice as `sp_nil_pred(x) || x.nil?`: the
         dispatch answers the user class's own method (or Nil/other), and the
         trailing tag test keeps Crystal's FLOW typing, so `return if u.nil?`
         still narrows `u` for the code after it (a bare helper call does not).
         The helper comes FIRST because `x.nil? || sp_nil_pred(x)` with a
         statically-Nil receiver crashes the Crystal compiler (a NoReturn
         downcast in an unreachable short-circuit arm). A receiver with side
         effects is emitted once, through the helper only. */
      NodeKind rk = nt_kind(g->nt, recv);
      int simple = (rk == NK_LocalVariableReadNode ||
                    rk == NK_InstanceVariableReadNode ||
                    rk == NK_GlobalVariableReadNode || rk == NK_SelfNode);
      if (simple) {
        buf_puts(b, "(sp_nil_pred(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ") || ");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ".nil?)");
      } else {
        buf_puts(b, "sp_nil_pred(");
        cr_emit_recv(g, recv, b);
        buf_puts(b, ")");
      }
      return;
    }
  }
  if (recv >= 0) {
    /* `x.nil?` asks whether x is nil, and `x.inspect` / `x.to_s` are defined on
       Nil in Crystal, so all three want Ruby's nilable read rather than one that
       raises before the question can be asked. The CLASS TESTS and the identity
       tests are the same: Ruby's nil answers false to `is_a?`/`kind_of?`/
       `instance_of?` and `Klass === nil`, and NilClass defines `equal?`/`eql?`,
       so a nilable slot read there must not assert. */
    int sav = g->nil_ok;
    if (sp_streq(name, "nil?") || sp_streq(name, "inspect") || sp_streq(name, "to_s") ||
        sp_streq(name, "=~") || sp_streq(name, "!~") ||
        sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") ||
        sp_streq(name, "instance_of?") || sp_streq(name, "equal?") ||
        sp_streq(name, "eql?"))
      g->nil_ok = 1;   /* a nil receiver is valid for every one of these */
    int safe_nav = 0;
    {
      /* Safe navigation is a node FLAG (`nt_safe_nav`), not the call operator
         string it used to be: an emitter that read `call_operator` saw `.` and
         turned every `&.` into a plain call, which is right only when the
         receiver cannot be nil. Rewrite it below as `try`, which is Ruby's `&.`
         on a nilable AND a plain call on a non-nilable, so no nilability
         knowledge is needed -- Spinel's TyKind carries none. */
      safe_nav = nt_safe_nav(g->nt, id);
    }
    if (safe_nav) {
      /* `x&.m` as a parenthesised ARGUMENT cannot use `&.` -- `p(x&.m())` is
         `unterminated call`, because `&.` binds looser than the call's own parens.
         `try` is the exact rewrite: it evaluates the receiver once, skips the block
         when it is nil, and answers nil -- which is Ruby's `&.`. (A nil test in a
         ternary does NOT narrow in Crystal, so `(x.nil? ? nil : x.m)` still
         reported `undefined method 'm' for Nil`.) */
      char tmp[48];
      snprintf(tmp, sizeof tmp, "__cr_sn%d", g->tmp_seq++);
      /* `x&.m` tolerates a nil receiver by definition: the read must not assert
         its nilable slot. */
      int savsn = g->nil_ok;
      g->nil_ok = 1;
      cr_emit_recv(g, recv, b);
      g->nil_ok = savsn;
      buf_printf(b, ".try { |%s| %s.%s(", tmp, tmp, mname);
      int sav2 = g->nil_ok;
      int savcr = g->ctx.class_render;
      if (sp_streq(name, "p") || sp_streq(name, "puts") || sp_streq(name, "print") ||
          sp_streq(name, "pp")) {
        g->nil_ok = 1;
        g->ctx.class_render = 1;
      }
      for (int i = 0; i < argc; i++) {
        if (i) buf_puts(b, ", ");
        cr_emit_arg1(g, argv[i], callee, i, b);
      }
      g->nil_ok = sav2;
      g->ctx.class_render = savcr;
      buf_puts(b, ")");
      /* The block belongs INSIDE the `try` braces: `x&.m { }` is a call of `m`
         with a block, so it must read `try { |t| t.m() { ... } }`. Appending it
         after the closing brace gave `try { |t| t.m() } do ... end`, which is a
         parse error (`expecting identifier 'end', not 'do'`). */
      if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
      buf_puts(b, " }");
      return;
    }
    cr_emit_recv(g, recv, b);
    g->nil_ok = sav;
    buf_printf(b, ".%s", mname);
  }
  else buf_puts(b, mname);
  buf_puts(b, "(");
  /* Ruby's output helpers all accept nil (p prints it, puts/print skip it), and
     Crystal's do too, so a possibly-missing read must not raise before the print. */
  int sav2 = g->nil_ok;
  int savcr = g->ctx.class_render;
  if (sp_streq(name, "p") || sp_streq(name, "puts") || sp_streq(name, "print") ||
      sp_streq(name, "pp")) {
    g->nil_ok = 1;
    g->ctx.class_render = 1;
  }
  for (int i = 0; i < argc; i++) {
    if (i) buf_puts(b, ", ");
    cr_emit_arg1(g, argv[i], callee, i, b);
  }
  g->nil_ok = sav2;
  g->ctx.class_render = savcr;
  buf_puts(b, ")");

  if (block >= 0) cr_emit_block(b, g, block, 0, recv, name);
}

/* ---- statements ---- */
static void cr_emit_stmts(CrGen *g, int body_id, Buf *b, int indent) {
  if (body_id < 0) return;
  const char *ty = nt_type(g->nt, body_id);
  if (!ty || !sp_streq(ty, "StatementsNode")) { cr_emit_stmt(g, body_id, b, indent); return; }
  int n = 0; const int *arr = nt_arr(g->nt, body_id, "body", &n);
  for (int i = 0; i < n; i++) cr_emit_stmt(g, arr[i], b, indent);
}

/* Emit the value tail of a `return`/`next`/`break` node. Prism stores even a
   single operand inside an ArgumentsNode, and the expression walker has no case
   for ArgumentsNode -- so handing it the wrapper refused EVERY valued
   return/next/break as the bare node kind "ArgumentsNode", the wrong construct.
   Unwrap it here: no operand is a bare keyword, one operand emits directly, and
   two or more (Ruby answers an Array, Crystal a Tuple) is refused by name. */
static void cr_emit_ctl_value(CrGen *g, int id, Buf *b) {
  int args = nt_ref(g->nt, id, "arguments");
  if (args < 0) return;
  const char *aty = nt_type(g->nt, args);
  if (!aty || !sp_streq(aty, "ArgumentsNode")) return;
  int n = 0;
  const int *av = nt_arr(g->nt, args, "arguments", &n);
  if (!av || n == 0) return;
  if (n > 1) {
    cr_mark_unsupported(g, id, "a return/next/break with multiple values "
                       "(Ruby answers an Array, Crystal a Tuple)");
    return;
  }
  buf_puts(b, " ");
  if (nt_kind(g->nt, av[0]) == NK_SplatNode) {
    cr_mark_unsupported(g, av[0], "a splat in a return/next/break value");
    buf_puts(b, "nil");
    return;
  }
  /* An if/unless/case used as the value is a MULTI-LINE expression. Written
     bare after `return`, Crystal parses `return if cond` as the modifier form
     and the branches do not belong to it (`else` is then a syntax error);
     parentheses make it one expression again. Ruby's ternary is an if node, so
     `return a ? b : c` takes this path too. */
  NodeKind vk = nt_kind(g->nt, av[0]);
  int wrap = (vk == NK_IfNode || vk == NK_UnlessNode || vk == NK_CaseNode);
  if (wrap) buf_puts(b, "(");
  cr_emit_expr(g, av[0], b);
  if (wrap) buf_puts(b, ")");
}

/* Emit a declaration for one local bound to a bare empty array literal.
   Used by the multi-assign fast path, where the literal has no declaration
   node of its own to consult; the push scan is keyed by the target name, the
   same question a single `a = []` binding asks. Returns 0 when no precise
   spelling is available and the caller should use its general path. */
static int cr_emit_empty_array_local(CrGen *g, const char *name, int val,
                                     Buf *b, int indent) {
  if (!name || nameset_has(&g->locals, name)) return 0;
  if (cr_pushed_spstr(g, name)) {
    cr_indent(b, indent);
    buf_printf(b, "%s : Array(SpStr) = Array(SpStr).new\n", cr_local(name));
    nameset_add(&g->locals, name);
    nameset_add(&g->spstr_arrays, name);
    return 1;
  }
  TyKind et; int widen = 0, refuse_id = -1; TyKind refuse_kind = TY_UNKNOWN;
  const char *refuse_why = NULL; int all_arrays = 0;
  cr_find_pushed_elem(g, name, comp_scope_of(g->c, val), &et, &widen,
                      &refuse_id, &refuse_kind, &refuse_why, &all_arrays);
  if (refuse_id >= 0) return 0;
  if (widen) {
    cr_indent(b, indent);
    buf_printf(b, "%s : Array(SpValue) = Array(SpValue).new\n", cr_local(name));
    nameset_add(&g->locals, name);
    cr_pin_add_local(g, &g->poly_arrays, val, name);
    return 1;
  }
  if (et != TY_UNKNOWN && et != TY_POLY) {
    Buf el; memset(&el, 0, sizeof el);
    int elok = all_arrays ? cr_map_type(g, et, &el)
                          : cr_array_elem_type(g, et, &el);
    if (elok) {
      cr_indent(b, indent);
      buf_printf(b, "%s : Array(%s) = [] of %s\n", cr_local(name), el.p, el.p);
      free(el.p);
      nameset_add(&g->locals, name);
      return 1;
    }
    free(el.p);
  }
  /* No push pins the element type: the same boxed carrier the generic empty
     literal emits, registered so later stores box their values. */
  cr_indent(b, indent);
  buf_printf(b, "%s : Array(SpValue) = Array(SpValue).new\n", cr_local(name));
  nameset_add(&g->locals, name);
  cr_pin_add_local(g, &g->poly_arrays, val, name);
  (void)val;
  return 1;
}

static void cr_emit_stmt(CrGen *g, int id, Buf *b, int indent) {
  NodeKind k = nt_kind(g->nt, id);
  switch (k) {
    case NK_ConstantWriteNode: {
      /* FOO = value: Crystal constants have the same top-level / class scope. */
      const char *name = nt_str(g->nt, id, "name");
      int val = nt_ref(g->nt, id, "value");
      cr_indent(b, indent);
      /* An empty hash constant whose stores all live inside a BLOCK (a memo /
         lookup table filled by `each_char { |ch| TBL[ch] = i }`) gets no
         analyzer K/V from the literal, so it would emit the boxed carrier and
         every read would answer SpValue. Pin K/V from the first store, exactly
         as the local first-binding wedge does; the read side follows through
         cr_bare_empty_value, so the declaration and the accesses agree. */
      if (name && val >= 0 && nt_kind(g->nt, val) == NK_HashNode) {
        int hn = 0; nt_arr(g->nt, val, "elements", &hn);
        Buf probe; memset(&probe, 0, sizeof probe);
        int conc = hn == 0 && cr_map_type(g, comp_ntype(g->c, val), &probe);
        free(probe.p);
        if (!conc && hn == 0) {
          TyKind kk, vv;
          if (cr_const_stored_kv(g, name, &kk, &vv)) {
            Buf kb, vb; memset(&kb, 0, sizeof kb); memset(&vb, 0, sizeof vb);
            if (cr_map_type(g, kk, &kb) && cr_map_type(g, vv, &vb)) {
              /* Crystal constants take no type annotation; the constructor
                 spells K/V, which is the same declaration. */
              buf_printf(b, "%s = Hash(%s, %s).new\n",
                         name, kb.p, vb.p);
              free(kb.p); free(vb.p);
              return;
            }
            free(kb.p); free(vb.p);
          }
        }
      }
      buf_printf(b, "%s = ", name ? name : "");
      cr_emit_expr(g, val, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_MultiWriteNode: {
      /* a, b = 1, 2 : Crystal destructures the same way. Only simple local
         targets are supported; a nested/ivar target is refused. */
      int tn = 0; const int *targets = nt_arr(g->nt, id, "lefts", &tn);
      int val = nt_ref(g->nt, id, "value");
      /* A multiple assignment from a MIXED array literal binds each target to a
         union element type (`i, text = [0, "hello"]`); record the targets so a
         receiver use (`text.each_char`) takes the union dispatch. */
      /* The same for a call whose analyzer type is the heterogeneous array
         (`h, err = pair(x)` where pair answers [nil, 3] / ["ab", nil]): each
         target is bound to the union element type, so a receiver use takes the
         union dispatch (`h.size` is sp_len_any, not String?#size). */
      int mixed_src = val >= 0 &&
                      (cr_array_literal_mixed(g, val) ||
                       (nt_kind(g->nt, val) == NK_CallNode &&
                        comp_ntype(g->c, val) == TY_POLY_ARRAY));
      if (mixed_src) {
        for (int i = 0; i < tn; i++) {
          const char *nm = nt_str(g->nt, targets[i], "name");
          if (nm) cr_pin_add_local(g, &g->union_locals, id, nm);
        }
        int rn2 = 0; const int *rights2 = nt_arr(g->nt, id, "rights", &rn2);
        for (int i = 0; i < rn2; i++) {
          const char *nm = nt_str(g->nt, rights2[i], "name");
          if (nm) cr_pin_add_local(g, &g->union_locals, id, nm);
        }
        int rest2 = nt_ref(g->nt, id, "rest");
        if (rest2 >= 0) {
          int rt = nt_ref(g->nt, rest2, "expression");
          const char *nm = rt >= 0 ? nt_str(g->nt, rt, "name") : NULL;
          if (nm) cr_pin_add_local(g, &g->union_locals, id, nm);
        }
      }
      int ok = (tn > 0);
      int all_ivar = (tn > 0);
      for (int i = 0; i < tn && (ok || all_ivar); i++) {
        if (nt_kind(g->nt, targets[i]) != NK_LocalVariableTargetNode) ok = 0;
        if (nt_kind(g->nt, targets[i]) != NK_InstanceVariableTargetNode) all_ivar = 0;
      }
      /* Ruby's `@a, @b = rhs` destructures the same way: Crystal's own
         multi-assignment takes ivar targets and, for an Array RHS, indexes it
         (an underfull RHS answers nil in both languages for a nilable slot).
         Only the plain positional shape is claimed -- a rest/post target or a
         class variable keeps the refusal. */
      int mrest = nt_ref(g->nt, id, "rest");
      int mpost = 0; nt_arr(g->nt, id, "rights", &mpost);
      int mkind_ok = val >= 0 && (nt_kind(g->nt, val) == NK_CallNode ||
                                  nt_kind(g->nt, val) == NK_ArrayNode);
      if (all_ivar && mrest < 0 && mpost == 0 && mkind_ok) {
        cr_indent(b, indent);
        for (int i = 0; i < tn; i++) {
          if (i) buf_puts(b, ", ");
          const char *nm = nt_str(g->nt, targets[i], "name");
          buf_puts(b, nm ? nm : "@?");
        }
        buf_puts(b, " = ");
        cr_emit_expr(g, val, b);
        buf_puts(b, "\n");
        return;
      }
      if (!ok) { cr_mark_unsupported(g, id, "a multi-assign with a non-local target"); return; }
      /* `a, b = [], []` has no local-write node for either empty literal, so
         the general tuple path emits both as Array(SpValue).new and later
         scalar pushes fail to compile. When every RHS element is a bare empty
         array and every target is a fresh local, type each target from its own
         later pushes and emit one declaration per target. Restricting it to
         all-empty literals keeps Ruby's left-to-right evaluation observable
         only through the (side-effect-free) literals themselves. */
      int rn = 0;
      const int *rels = (val >= 0 && nt_kind(g->nt, val) == NK_ArrayNode)
                            ? nt_arr(g->nt, val, "elements", &rn) : NULL;
      int all_empty = (tn > 1 && rn == tn);
      for (int i = 0; i < tn && all_empty; i++) {
        const char *nm = nt_str(g->nt, targets[i], "name");
        int en = 0;
        if (!nm || nameset_has(&g->locals, nm) ||
            nt_kind(g->nt, rels[i]) != NK_ArrayNode)
          all_empty = 0;
        else {
          nt_arr(g->nt, rels[i], "elements", &en);
          if (en != 0) all_empty = 0;
        }
      }
      if (all_empty) {
        int emitted = 1;
        for (int i = 0; i < tn && emitted; i++) {
          const char *nm = nt_str(g->nt, targets[i], "name");
          emitted = cr_emit_empty_array_local(g, nm, rels[i], b, indent);
        }
        if (emitted) return;
        /* A refusal in the push scan means the general path below handles the
           shape (and reports it) as before. */
      }
      /* A REAL multiple assignment whose RHS is an array LITERAL has a known
         length, so Ruby's underfill (missing targets answer nil) and the splat
         split can be emitted exactly. The literal is evaluated once into a
         temp, in order; each target then reads its element. The post-splat
         targets take the elements from max(len - post, pre), never the ones a
         pre target already took, which is CRuby's rule. A destructuring BLOCK
         parameter is the same node kind but not real (cr_masgn_real), so it
         keeps the old lowering. */
      if (cr_masgn_real(g, id) && val >= 0 && nt_kind(g->nt, val) == NK_ArrayNode) {
        int rest_n = nt_ref(g->nt, id, "rest");
        int post_n = 0; const int *rights = nt_arr(g->nt, id, "rights", &post_n);
        int tgt_ok = 1, rest_tgt = -1;
        for (int i = 0; i < tn && tgt_ok; i++) {
          int iv; if (!cr_masgn_target(g, targets[i], &iv)) tgt_ok = 0;
        }
        for (int i = 0; i < post_n && tgt_ok; i++) {
          int iv; if (!cr_masgn_target(g, rights[i], &iv)) tgt_ok = 0;
        }
        if (rest_n >= 0) {
          rest_tgt = nt_ref(g->nt, rest_n, "expression");
          int iv;
          if (!cr_masgn_target(g, rest_tgt, &iv)) tgt_ok = 0;
        }
        if (tgt_ok && rn == 0 && rest_n >= 0) {
          cr_mark_unsupported(g, id, "a splat multiple assignment of an empty literal (the splat has no element type)");
          return;
        }
        if (tgt_ok && rn == 0) {
          for (int i = 0; i < tn; i++) {
            int iv; const char *nm = cr_masgn_target(g, targets[i], &iv);
            cr_indent(b, indent);
            buf_printf(b, "%s = nil\n", iv ? nm : cr_local(nm));
          }
          for (int i = 0; i < post_n; i++) {
            int iv; const char *nm = cr_masgn_target(g, rights[i], &iv);
            cr_indent(b, indent);
            buf_printf(b, "%s = nil\n", iv ? nm : cr_local(nm));
          }
          return;
        }
        if (tgt_ok) {
          int tmp = g->tmp_seq++;
          cr_indent(b, indent);
          buf_printf(b, "__sp_mw%d = ", tmp);
          cr_emit_expr(g, val, b);
          buf_puts(b, "\n");
          int start = rn - post_n;
          if (start < tn) start = tn;
          if (start < 0) start = 0;
          for (int i = 0; i < tn; i++) {
            int iv; const char *nm = cr_masgn_target(g, targets[i], &iv);
            cr_indent(b, indent);
            buf_printf(b, "%s = ", iv ? nm : cr_local(nm));
            if (i < rn) buf_printf(b, "__sp_mw%d[%d]", tmp, i);
            else buf_puts(b, "nil");
            buf_puts(b, "\n");
          }
          if (rest_n >= 0) {
            int iv; const char *nm = cr_masgn_target(g, rest_tgt, &iv);
            int cnt = start - tn;
            if (cnt < 0) cnt = 0;
            int from = cnt > 0 ? tn : 0;
            cr_indent(b, indent);
            buf_printf(b, "%s = __sp_mw%d[%d, %d]\n",
                       iv ? nm : cr_local(nm), tmp, from, cnt);
          }
          for (int k = 0; k < post_n; k++) {
            int iv; const char *nm = cr_masgn_target(g, rights[k], &iv);
            int idx = start + k;
            cr_indent(b, indent);
            buf_printf(b, "%s = ", iv ? nm : cr_local(nm));
            if (idx >= tn && idx >= 0 && idx < rn) buf_printf(b, "__sp_mw%d[%d]", tmp, idx);
            else buf_puts(b, "nil");
            buf_puts(b, "\n");
          }
          return;
        }
      }
      /* A REAL splat masgn with a non-literal RHS: the split is only known at
         run time, and the old general path silently dropped the splat and post
         targets (it emitted only the pre-splat `lefts`). Refuse rather than
         emit a partial assignment. */
      {
        int rest_n = nt_ref(g->nt, id, "rest");
        int post_n = 0; nt_arr(g->nt, id, "rights", &post_n);
        if (cr_masgn_real(g, id) && (rest_n >= 0 || post_n > 0)) {
          cr_mark_unsupported(g, id, "a splat multiple assignment whose right side is not a literal (the split is only known at run time)");
          return;
        }
      }
      /* A REAL multiple assignment with a NON-LITERAL array RHS and no splat:
         Ruby nil-fills targets past the array's length, while Crystal's tuple
         destructuring raises. Read each target from the hoisted array instead.
         A target whose every read tolerates nil takes `[i]?` (the nil is
         carried); one used concretely takes `[i]`, which raises exactly where
         the whole destructuring raises today. Fresh locals only: a target that
         already has a concrete Crystal type must not silently widen. */
      {
        int rest_n = nt_ref(g->nt, id, "rest");
        int post_n = 0; nt_arr(g->nt, id, "rights", &post_n);
        TyKind rt = val >= 0 ? comp_ntype(g->c, val) : TY_UNKNOWN;
        int scalarish = !(ty_is_array(rt) || rt == TY_POLY || rt == TY_UNKNOWN);
        if (cr_masgn_real(g, id) && rest_n < 0 && post_n == 0 &&
            val >= 0 && nt_kind(g->nt, val) != NK_ArrayNode && !scalarish) {
          int all_fresh = 1;
          for (int i = 0; i < tn && all_fresh; i++) {
            const char *nm = nt_str(g->nt, targets[i], "name");
            if (!nm || nameset_has(&g->locals, nm)) all_fresh = 0;
          }
          if (all_fresh) {
            int tmp = g->tmp_seq++;
            Scope *sc = comp_scope_of(g->c, id);
            cr_indent(b, indent);
            buf_printf(b, "__sp_mw%d = ", tmp);
            cr_emit_expr(g, val, b);
            buf_puts(b, "\n");
            g->uses_masgn_at = 1;
            for (int i = 0; i < tn; i++) {
              const char *nm = nt_str(g->nt, targets[i], "name");
              int safe = cr_target_all_nil_safe(g, g->parent, sc, nm);
              cr_indent(b, indent);
              buf_printf(b, "%s = sp_masgn_at(__sp_mw%d, %d)%s\n",
                         cr_local(nm), tmp, i, safe ? "" : ".not_nil!");
            }
            for (int i = 0; i < tn; i++)
              nameset_add(&g->locals, nt_str(g->nt, targets[i], "name"));
            return;
          }
        }
      }
      /* A statically NON-ARRAY RHS: Ruby's multiple assignment treats it as a
         one-element array (the first target takes the value, the rest are nil),
         while a Crystal `a, b = 1` indexes the scalar and fails to build. A
         Range is scalar too (it has no to_ary). POLY/UNKNOWN RHSs and array
         literals are left alone (the tuple path; the former may be an array at
         run time). Only fresh locals are taken. */
      {
        TyKind vt = val >= 0 ? comp_ntype(g->c, val) : TY_UNKNOWN;
        int scalar = !(ty_is_array(vt) || vt == TY_POLY || vt == TY_UNKNOWN);
        int fresh = 1;
        for (int i = 0; i < tn && fresh; i++) {
          const char *nm = nt_str(g->nt, targets[i], "name");
          if (!nm || nameset_has(&g->locals, nm)) fresh = 0;
        }
        if (scalar && fresh && tn > 0) {
          for (int i = 0; i < tn; i++) {
            const char *nm = nt_str(g->nt, targets[i], "name");
            cr_indent(b, indent);
            buf_printf(b, "%s = ", cr_local(nm));
            if (i == 0) cr_emit_expr(g, val, b);
            else buf_puts(b, "nil");
            buf_puts(b, "\n");
            nameset_add(&g->locals, nm);
          }
          return;
        }
      }
      cr_indent(b, indent);
      for (int i = 0; i < tn; i++) {
        const char *nm = nt_str(g->nt, targets[i], "name");
        if (i) buf_puts(b, ", ");
        buf_puts(b, cr_local(nm));
        nameset_add(&g->locals, nm);
      }
      buf_puts(b, " = ");
      cr_emit_expr(g, val, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_LocalVariableWriteNode: {
      const char *name = nt_str(g->nt, id, "name");
      int val = nt_ref(g->nt, id, "value");
      /* Track the Ruby-mutable String shapes so a later read can use SpStr's
         mutation methods without tripping the String-immutability gate. */
      if (name) {
        if (cr_value_is_spstr(g, val)) nameset_add(&g->spstr_locals, name);
        if (cr_value_default_hash_preserve(g, val)) nameset_add(&g->default_hashes, name);
        int mk = cr_value_mut_container(g, val);
        if (mk == 1) nameset_add(&g->spstr_arrays, name);
        else if (mk == 2) nameset_add(&g->spstr_hashes, name);
        else if (cr_value_may_spstr(g, val)) nameset_add(&g->spstr_maybe, name);
      }
      /* A bare `Hash.new` -- or, identically, a bare `{}` literal -- bound to a
         new local: Crystal cannot infer K/V for either empty hash spelling, so
         pin them from the first `h[k] = v` store and emit an explicitly
         parameterized local. A `{}` literal the analyzer left untyped rides the
         same pin; when no first store resolves both K/V the generic assignment
         keeps the boxed spelling the literal itself emitted. */
      if (name && nt_kind(g->nt, val) == NK_HashNode &&
          cr_hash_values_mutated(g, name)) {
        int n = 0; const int *els = nt_arr(g->nt, val, "elements", &n);
        if (n > 0) {
          cr_indent(b, indent);
          buf_printf(b, "%s = { ", cr_local(name));
          for (int i = 0; i < n; i++) {
            int key = nt_ref(g->nt, els[i], "key");
            int hv = nt_ref(g->nt, els[i], "value");
            if (i) buf_puts(b, ", ");
            cr_emit_expr(g, key, b);
            buf_puts(b, " => ");
            if (nt_kind(g->nt, hv) == NK_InterpolatedStringNode ||
                cr_value_is_spstr(g, hv) ||
                comp_ntype(g->c, hv) == TY_STRING ||
                comp_ntype(g->c, hv) == TY_STRBUF) {
              buf_puts(b, "SpStr.wrap(");
              cr_emit_expr(g, hv, b);
              buf_puts(b, ")");
            } else {
              cr_emit_operand(g, hv, b);
            }
          }
          buf_puts(b, " }\n");
          nameset_add(&g->locals, name);
          nameset_add(&g->spstr_hashes, name);
          return;
        }
      }
      int hempty = nt_kind(g->nt, val) == NK_HashNode;
      int hnew = 0;
      int hdefarg = -1;
      int hblock = -1;
      if (nt_kind(g->nt, val) == NK_CallNode) {
        const char *cn = nt_str(g->nt, val, "name");
        int recv = nt_ref(g->nt, val, "receiver");
        int argc0 = 0; const int *cargs0 = call_args(g->nt, val, &argc0);
        if (cn && sp_streq(cn, "new") && recv >= 0 &&
            nt_kind(g->nt, recv) == NK_ConstantReadNode) {
          const char *cn2 = nt_str(g->nt, recv, "name");
          if (cn2 && sp_streq(cn2, "Hash")) {
            /* `Hash.new` with no args: K/V from the first store. `Hash.new(d)`:
               Ruby's default-value hash -- Crystal also infers V from the
               default, but K has no source, so K still comes from the first
               store and V is the default's type (the stored values may differ
               from the default in Ruby, unlike `Hash(K, V).new(d)`'s constraint
               where they agree). */
            hnew = 1;
            if (argc0 == 1) hdefarg = cargs0[0];
            hblock = nt_ref(g->nt, val, "block");
          }
        }
      }
      if (hempty) {
        int en = 0;
        nt_arr(g->nt, val, "elements", &en);
        if (en != 0) hempty = 0;   /* a non-empty `{...}` keeps its own types */
      }
      if (!nameset_has(&g->locals, name) && name && (hempty || hnew)) {
        /* The wedge answers only what the ANALYZER left unresolved: a local
           the passes pinned (str_str_hash for THIS h) must keep its own
           annotation. Without this gate the first-store scan below keyed by
           bare name lifted the first `h[...]=v` in the whole program onto every
           same-named local, and the analyzer's precise per-method types were
           thrown away (test_empty_hash_int_int_no_widen regressed exactly
           there). */
        TyKind lt = cr_local_type(g, id, name);
        /* A `Hash.new { ... }` local the analyzer left as the heterogeneous
           boxed hash still has concrete K/V evidence in its reads and block
           tail; pin it explicitly. A store-only hash keeps the old rule. */
        int wedge_ok = lt == TY_UNKNOWN ||
                       (hblock >= 0 && lt == TY_POLY_POLY_HASH);
        TyKind kt, vt;
        Buf kb, vb; memset(&kb, 0, sizeof kb); memset(&vb, 0, sizeof vb);
        {
          TyKind sk = TY_UNKNOWN;
          if (cr_stored_spstr_key(g, name, &sk) && cr_map_type(g, sk, &kb)) {
            cr_indent(b, indent);
            buf_printf(b, "%s : Hash(%s, SpStr) = Hash(%s, SpStr).new",
                       cr_local(name), kb.p, kb.p);
            free(kb.p);
            nameset_add(&g->locals, name);
            nameset_add(&g->spstr_hashes, name);
            buf_puts(b, "\n");
            return;
          }
          free(kb.p); memset(&kb, 0, sizeof kb);
        }
        int have_kv = cr_find_stored_kv(g, name, &kt, &vt);
        int from_block = 0;
        if (!have_kv && hblock >= 0 && hnew &&
            (cr_find_hash_read_key(g, name, &kt) ||
             cr_find_hash_merge_key(g, name, &kt)) &&
            cr_hash_block_ret(g, hblock, &vt)) {
          have_kv = 1;
          from_block = 1;
        }
        int vok = 0;
        if (hdefarg >= 0) {
          vok = cr_map_type(g, comp_ntype(g->c, hdefarg), &vb);
        } else if (from_block && vt == TY_INT && cr_hash_block_int32(g, hblock)) {
          buf_puts(&vb, "Int32");
          vok = 1;
        } else if (vt == TY_POLY_ARRAY &&
                   ((hblock >= 0 && cr_default_hash_array_v(g, hblock, &vb)) ||
                    cr_stored_array_v(g, name, &vb))) {
          vok = 1;
        } else {
          vok = cr_map_type(g, vt, &vb);
        }
        if (wedge_ok && have_kv &&
            cr_map_type(g, kt, &kb) && vok) {
          cr_indent(b, indent);
          const char *ht = hblock >= 0 ? "SpDefaultHash" : "Hash";
          buf_printf(b, "%s : %s(%s, %s) = %s(%s, %s).new",
                     cr_local(name), ht, kb.p, vb.p, ht, kb.p, vb.p);
          if (hdefarg >= 0) {
            buf_puts(b, "(");
            cr_emit_expr(g, hdefarg, b);
            buf_puts(b, ")");
          }
          free(kb.p); free(vb.p);
          nameset_add(&g->locals, name);
          if (hblock >= 0) {
            nameset_add(&g->default_hashes, name);
            cr_emit_block(b, g, hblock, 0, val, "new");
          }
          buf_puts(b, "\n");
          return;
        }
        free(kb.p); free(vb.p);
      }
      /* Empty array literal whose element type the inference left poly: pin it
         from the first push so Crystal can form `[] of T`. */
      if (!nameset_has(&g->locals, name) && name &&
          nt_kind(g->nt, val) == NK_ArrayNode) {
        int en = 0; nt_arr(g->nt, val, "elements", &en);
        if (en == 0) {
          if (cr_pushed_spstr(g, name)) {
            cr_indent(b, indent);
            buf_printf(b, "%s : Array(SpStr) = Array(SpStr).new", cr_local(name));
            nameset_add(&g->locals, name);
            nameset_add(&g->spstr_arrays, name);
            buf_puts(b, "\n");
            return;
          }
          Buf probe; memset(&probe, 0, sizeof probe);
          int concrete = cr_map_type(g, comp_ntype(g->c, val), &probe);
          free(probe.p);
          if (!concrete) {
            TyKind et; int widen = 0, refuse_id = -1; TyKind refuse_kind = TY_UNKNOWN;
            const char *refuse_why = NULL; int all_arrays = 0;
            cr_find_pushed_elem(g, name, comp_scope_of(g->c, id), &et, &widen,
                                &refuse_id, &refuse_kind, &refuse_why, &all_arrays);
            /* A non-scalar element (or an unsafe index write) cannot ride the
               P21 scalar-array representation: refuse at the offending write
               rather than emit code that fails to build. */
            if (refuse_id >= 0) {
              const char *kn = ty_is_object(refuse_kind) &&
                               ty_object_class(refuse_kind) < g->c->nclasses
                                ? g->c->classes[ty_object_class(refuse_kind)].name
                                : ty_name(refuse_kind);
              char msg[208];
              snprintf(msg, sizeof msg, "%s (%s)", refuse_why ? refuse_why : "unsupported array write", kn);
              cr_mark_unsupported(g, refuse_id, msg);
            } else if (widen) {
              /* Disagreeing scalar pushes widen the element to SpValue (P21). */
              cr_indent(b, indent);
              buf_printf(b, "%s : Array(SpValue) = Array(SpValue).new", cr_local(name));
              nameset_add(&g->locals, name);
              cr_pin_add_local(g, &g->poly_arrays, id, name);
              buf_puts(b, "\n");
              return;
            } else if (et != TY_UNKNOWN && et != TY_POLY) {
              Buf el; memset(&el, 0, sizeof el);
              int elok = all_arrays ? cr_map_type(g, et, &el)
                                    : cr_array_elem_type(g, et, &el);
              if (elok) {
                cr_indent(b, indent);
                buf_printf(b, "%s : Array(%s) = [] of %s", cr_local(name), el.p, el.p);
                free(el.p);
                nameset_add(&g->locals, name);
                buf_puts(b, "\n");
                return;
              }
              free(el.p);
              cr_mark_unsupported(g, val, "poly array: the pushed element type has no "
                                          "Crystal 1.21 type (it has no untyped type)");
            }
          }
        } else if (cr_literal_store_widens(g, val, name, id)) {
          /* A NON-EMPTY literal that a later store widens (Ruby's in-place
             widening): box the carrier exactly as the empty-literal P21 rule
             does, so the store arm's `sp_store_any` has an Array(SpValue) to
             hit. Each element is boxed explicitly -- Crystal does not widen a
             literal to a union annotation ("type must be Array(SpValue), not
             Array(Int64)"). */
          int en2 = 0; const int *els2 = nt_arr(g->nt, val, "elements", &en2);
          /* A nil-GAP array (a store past the end pads with nil) additionally
             needs the nil arm in its element type: `sp_arr_gap_store` pushes
             nil into the holes, which a plain Array(SpValue) rejects. */
          int gappin = cr_pin_has(g, &g->gap_arrays, id, name) != 0;
          cr_indent(b, indent);
          buf_printf(b, "%s : Array(SpValue%s) = [", cr_local(name),
                     gappin ? " | Nil" : "");
          for (int i = 0; i < en2; i++) {
            if (i) buf_puts(b, ", ");
            cr_emit_boxed(g, els2[i], b);
          }
          buf_printf(b, "] of SpValue%s\n", gappin ? "?" : "");
          nameset_add(&g->locals, name);
          cr_pin_add_local(g, &g->poly_arrays, id, name);
          return;
        }
      }
      cr_indent(b, indent);
      /* A first binding whose value is a bare empty literal falls through here
         only when no wedge pinned it, so the literal emits the boxed spelling
         and the variable carries the boxed container: register it so its later
         pushes and index writes box. A wedge-backed concrete/widened pin already
         returned above, never reaching this. The pin also follows a VALUE that
         already emits the boxed carrier -- an alias of a pinned local, a read of
         a pinned constant, a getter that answers one -- since the binding the
         emitted line creates holds exactly that type. */
      if (name) {
        /* Register the pin on a REASSIGNMENT too. A local can be concrete
           (`words = split(...)`) and later rebound to `[]`, which emits the
           boxed carrier; the declaration wedge does not run again, so without
           this the later pushes into it stay raw and fail to compile. A
           concrete empty literal answers 0 here and is left alone. */
        int klit = cr_empty_literal_kind(g, val);
        if (!klit) klit = cr_cond_empty_literal_kind(g, val);
        if (!klit) klit = cr_recv_pin_kind(g, val);
        if (klit == 1) cr_pin_add_local(g, &g->poly_arrays, id, name);
        else if (klit == 2) cr_pin_add_local(g, &g->poly_hashes, id, name);
      }
      /* A local the inference widened to poly is the boxed runtime type when
         the poly runtime is active. Every write is boxed and the binding is
         declared, so the local is an SpValue at every read (P22 flips this on
         together with the method-boundary boxing it depends on). */
      TyKind lt = cr_local_type(g, id, name);
      if (CR_POLY_LOCALS && cr_is_poly(lt) && !nameset_has(&g->locals, name)) {
        buf_printf(b, "%s : SpValue = ", cr_local(name));
        nameset_add(&g->locals, name);
        nameset_add(&g->boxed_locals, name);
        cr_emit_boxed(g, val, b);
        buf_puts(b, "\n");
        return;
      }
      if (!nameset_has(&g->locals, name)) {
        /* Deliberately NO type annotation in the general case. Spinel's TyKind
           carries no nilability, so an annotation like `a : String` is a claim
           Crystal cannot honour: `a = f.gets` is `String?` there, and the
           annotation turns a correct program into a build error. Leaving it off
           lets Crystal's own inference flow nilability through, which is the same
           answer Ruby gives. Integer/float/string literals already pin their own
           type (`1_i64`, `0.5`, `"s"`), so the annotation is not what keeps
           arithmetic monomorphic.

           The one case that DOES need an annotation is a binding from a
           possibly-missing read: `v = h[k]` is `T?` in Crystal, and without a
           declared type the local is pinned to non-nil and every later `v.nil?`
           becomes a build error. Declaring `T?` states what the read actually
           produces, so nilability reaches the uses that ask about it. */
        if (name && cr_pin_has(g, &g->gap_arrays, id, name) &&
            nt_kind(g->nt, val) == NK_ArrayNode) {
          Buf gel; memset(&gel, 0, sizeof gel);
          TyKind gelt = comp_ntype(g->c, val);
          int gok = cr_array_elem_type(g, gelt, &gel);
          if (!gok) {
            TyKind lt2 = cr_local_type(g, id, name);
            free(gel.p);
            memset(&gel, 0, sizeof gel);
            gok = lt2 != gelt && cr_array_elem_type(g, lt2, &gel);
          }
          if (gok) {
            int gen = 0; const int *gels = nt_arr(g->nt, val, "elements", &gen);
            buf_printf(b, "%s = ", cr_local(name));
            buf_puts(b, "[");
            for (int gi = 0; gi < gen; gi++) {
              if (gi) buf_puts(b, ", ");
              cr_emit_operand(g, gels[gi], b);
            }
            buf_printf(b, "] of %s?", gel.p);
            free(gel.p);
            nameset_add(&g->locals, name);
            buf_puts(b, "\n");
            return;
          }
          free(gel.p);
        } else if (name && cr_pin_has(g, &g->gap_arrays, id, name)) {
          /* The binding is not a literal: Crystal owns the concrete element
             type (`s.bytes` is Array(UInt8)), so only add the nil arm. */
          buf_printf(b, "%s = sp_nilable(", cr_local(name));
          cr_emit_expr(g, val, b);
          buf_puts(b, ")");
          g->uses_nilable = 1;
          nameset_add(&g->locals, name);
          buf_puts(b, "\n");
          return;
        }
        TyKind vt = comp_ntype(g->c, val);
        Buf ann; memset(&ann, 0, sizeof ann);
        /* Declare `T?` only when a later expression asks whether this local is
           nil. Otherwise the reads are ordinary present-key reads and `T` is the
           honest type; that is what keeps `x = c.last; p x + 1.0` monomorphic. */
        int missing = cr_maybe_missing(g, val) && cr_all_reads_nil_safe(&g->nil_uses, name);
        if (missing && cr_map_type(g, vt, &ann)) {
          buf_printf(b, "%s : %s? = ", cr_local(name), ann.p);
        } else {
          buf_printf(b, "%s = ", cr_local(name));
        }
        free(ann.p);
        nameset_add(&g->locals, name);
        int savv = g->nil_ok;
        if (missing) g->nil_ok = 1;   /* the RHS read is itself a maybe-missing read */
        const char *saved_wn = g->cur_write_name;
        g->cur_write_name = name;
        cr_emit_expr(g, val, b);
        g->cur_write_name = saved_wn;
        g->nil_ok = savv;
        if (name && cr_value_emitted_union(g, val))
          cr_pin_add_local(g, &g->union_locals, id, name);
        /* A FIRST BINDING from a pop/shift is nilable exactly like a rebind, but
           only when a later read needs the assertion: a program that only prints
           the value (or asks `nil?`) keeps the plain binding. */
        if (name && (cr_call_named(g, val, "pop") || cr_call_named(g, val, "shift")) &&
            !cr_all_reads_nil_safe(&g->nil_uses, name))
          cr_pin_add_local(g, &g->nilable_locals, id, name);
        /* Ruby's IO#read answers nil at EOF while Crystal's `read(n)` is
           `String?`: a use that would raise NoMethodError on nil (a receiver
           read) asserts, exactly as Ruby does; a nil-safe use keeps the plain
           binding. */
        if (name && cr_call_named(g, val, "read") &&
            !cr_all_reads_nil_safe(&g->nil_uses, name))
          cr_pin_add_local(g, &g->nilable_locals, id, name);
        if (name && cr_array_has_endless_range(g, val))
          cr_pin_add_local(g, &g->endless_sources, id, name);
        /* A local the analyzer typed as a user class but whose write emits a
           BOXED element (a hash whose values were widened): reads unbox. Only a
           single write keeps the fact unambiguous. */
        if (name && val >= 0 && cr_node_is_spvalue(g, val) &&
            ty_is_object(comp_ntype(g->c, val))) {
          int wn = 0;
          Scope *wsc = comp_scope_of(g->c, id);
          for (int x = 0; x < g->nt->count; x++) {
            if (nt_kind(g->nt, x) != NK_LocalVariableWriteNode) continue;
            const char *xn = nt_str(g->nt, x, "name");
            if (xn && sp_streq(xn, name) && comp_scope_of(g->c, x) == wsc) wn++;
          }
          if (wn == 1) cr_pin_add_local(g, &g->spvalue_locals, id, name);
        }
        if (name && !missing &&
            (cr_value_maybe_nil(g, val) || nt_kind(g->nt, val) == NK_NilNode)) {
          /* The analyzer typed the result concretely (MatchData, String); the
             emitted call is nilable, so a receiver read must assert. A local
             bound to a bare `nil` is nilable by construction. */
          TyKind vt = comp_ntype(g->c, val);
          if (nt_kind(g->nt, val) == NK_NilNode ||
              (vt != TY_UNKNOWN && vt != TY_POLY && vt != TY_NIL))
            cr_pin_add_local(g, &g->nilable_locals, id, name);
        }
        buf_puts(b, "\n");
        return;
      } else {
        buf_printf(b, "%s = ", cr_local(name));
        if (CR_POLY_LOCALS && cr_is_poly(lt)) { cr_emit_boxed(g, val, b); buf_puts(b, "\n"); return; }
      }
      cr_emit_expr(g, val, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_InstanceVariableWriteNode: {
      /* an Int64 ivar fed a zero-argument size/length/bytesize, which Crystal
         answers as Int32 */
      if (cr_refuse_ivar_context(g, id)) { buf_puts(b, "\n"); return; }
      const char *name = nt_str(g->nt, id, "name");   /* includes the leading @ */
      int val = nt_ref(g->nt, id, "value");
      /* A bare empty literal pins the ivar to the boxed container, the same
         first-binding policy the local wedges follow: register the class-keyed
         ivar name so reads, stores and index writes box. The decl emitter asks
         the same question (cr_ivar_empty_pin) so the two spellings agree -- and
         both follow the value, so `@y = @x` and `@items = items()` pin too. */
      int klit = cr_empty_literal_kind(g, val);
      if (!klit) klit = cr_cond_empty_literal_kind(g, val);
      if (!klit) klit = cr_recv_pin_kind(g, val);
      if (klit == 1) cr_pin_add_ivar(g, &g->poly_arrays, name);
      else if (klit == 2) cr_pin_add_ivar(g, &g->poly_hashes, name);
      cr_indent(b, indent);
      buf_printf(b, "%s = ", name ? name : "");
      if ((CR_POLY_BOXED || CR_POLY_IVARS) && cr_is_poly(cr_ivar_type(g, name)))
        cr_emit_boxed(g, val, b);
      else {
        cr_emit_expr(g, val, b);
        TyKind it0 = cr_ivar_type(g, name);
        if ((it0 == TY_INT || it0 == TY_BIGINT) && val >= 0 &&
            nt_kind(g->nt, val) == NK_CallNode &&
            nt_ref(g->nt, val, "block") < 0) {
          const char *vn0 = nt_str(g->nt, val, "name");
          int van0 = 0;
          call_args(g->nt, val, &van0);
          if (vn0 && van0 == 0 &&
              (sp_streq(vn0, "size") || sp_streq(vn0, "length") ||
               sp_streq(vn0, "bytesize")))
            buf_puts(b, ".to_i64");
        }
      }
      buf_puts(b, "\n");
      return;
    }
    case NK_InstanceVariableOperatorWriteNode: {
      if (cr_refuse_ivar_context(g, id)) { buf_puts(b, "\n"); return; }
      /* `@x op= v`. A CONCRETE SCALAR ivar needs no boxing at all -- Crystal carries
         the compound forms natively -- so it emits exactly like the local case
         below. This node used to be refused outright unless the whole-slot
         `CR_POLY_BOXED` was on, which refused a plain `@pos += 4` on an Int64 ivar
         for no reason at all. Two shapes stay refused, each by name. */
      const char *name = nt_str(g->nt, id, "name");
      const char *op   = nt_str(g->nt, id, "binary_operator");
      int val = nt_ref(g->nt, id, "value");
      TyKind vt = cr_ivar_type(g, name);
      cr_indent(b, indent);
      /* Only the ARITHMETIC operators, where Crystal carries the compound form and
         the operand needs no nil guard. `**=`, `<<=`, `|=`, `&&=`, `||=` are
         refused rather than expanded: `<<` against a nilable Array slot, `|` against
         a nilable Integer slot and `||` against an unset ivar each need a guard the
         expansion does not carry. The old refusal said only the node kind
         (`InstanceVariableOperatorWriteNode`); this one names the construct. */
      int arith = op && (sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*") ||
                         sp_streq(op, "/") || sp_streq(op, "%"));
      if (!arith) {
        cr_mark_unsupported(g, id, op && *op
          ? "a compound assignment with an operator Crystal has no compound form for"
          : "a compound assignment to an instance variable with no operator");
        buf_puts(b, "\n");
        return;
      }
      /* Only a CONCRETE SCALAR slot. A WIDENED ivar is declared `SpValue`, so the
         compound form would need an `SpValue#op=` that does not exist, and the
         arithmetic RESULT would have to be unboxed before it could land in the slot
         -- the escape P22h had to avoid. A CONTAINER slot (`@a *= 2` on
         `Array(Int64)?`) needs a nil guard the compound form does not carry; emitted
         as-is it was `expected argument #1 to 'Array(T)#*' to be Int, not String`. */
      int scalar = vt == TY_INT || vt == TY_BIGINT || vt == TY_FLOAT ||
                   vt == TY_STRING || vt == TY_STRBUF || vt == TY_SYMBOL || vt == TY_BOOL;
      if (!scalar) {
        cr_mark_unsupported(g, id, cr_is_poly(vt)
          ? "a compound assignment to a widened instance variable (the boxed form "
            "has no compound operator)"
          : "a compound assignment to an instance variable whose type is not a "
            "concrete scalar (Crystal's compound form needs a non-nil receiver)");
        buf_puts(b, "\n");
        return;
      }
      buf_printf(b, "%s %s= ", name ? name : "", op);
      cr_emit_expr(g, val, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_LocalVariableOperatorWriteNode: {
      const char *name = nt_str(g->nt, id, "name");
      const char *op   = nt_str(g->nt, id, "binary_operator");
      int val = nt_ref(g->nt, id, "value");
      /* `out += v` is `out = out + v`. Ruby's String#+ needs a String operand
         and raises TypeError otherwise, while Crystal's String#+ rejects a
         union operand at compile time even when it is a String at run time
         (`out += sym` where sym is `Int64 | String`). Route the non-String
         operand through sp_str_plus, which concatenates a String (or its SpStr
         form) and raises Ruby's TypeError for every other kind. */
      if (name && op && sp_streq(op, "+") && val >= 0 &&
          cr_local_type(g, id, name) == TY_STRING &&
          comp_ntype(g->c, val) != TY_STRING &&
          comp_ntype(g->c, val) != TY_STRBUF) {
        g->uses_str_plus = 1;
        cr_indent(b, indent);
        buf_printf(b, "%s = sp_str_plus(%s, ", cr_local(name), cr_local(name));
        cr_emit_expr(g, val, b);
        buf_puts(b, ")\n");
        return;
      }
      cr_indent(b, indent);
      if (op && (sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*") ||
                 sp_streq(op, "/") || sp_streq(op, "%"))) {
        /* Ruby's Integer#/ is floor division, so `x = -13; x /= 4` stays an
           Integer (-4); Crystal's `/` yields a Float. `//` floors. */
        const char *sp = op;
        if (sp_streq(op, "/") && val >= 0) {
          TyKind lt = cr_local_type(g, id, name);
          TyKind vt = comp_ntype(g->c, val);
          if ((lt == TY_INT || lt == TY_BIGINT) &&
              (vt == TY_INT || vt == TY_BIGINT))
            sp = "//";
        }
        buf_printf(b, "%s %s= ", cr_local(name), sp);
        cr_emit_operand_nn(g, val, b);
      } else {
        /* no compound form in Crystal (e.g. **=): expand to a plain assignment */
        buf_printf(b, "%s = %s", cr_local(name), cr_local(name));
        if (op) buf_printf(b, " %s ", op);
        cr_emit_operand_nn(g, val, b);
      }
      buf_puts(b, "\n");
      return;
    }
    case NK_IndexOperatorWriteNode: {
      /* `a[i] op= v`: Crystal's own compound index assignment, for a CONCRETE
         container and a single index (a pinned/widened carrier needs the boxed
         store, and a slice/range form has its own path -- both keep the
         refusal). The assignment's value is the stored one, as in Ruby. */
      int irecv = nt_ref(g->nt, id, "receiver");
      const char *iop = nt_str(g->nt, id, "binary_operator");
      int ival = nt_ref(g->nt, id, "value");
      int iargs = nt_ref(g->nt, id, "arguments");
      int in = 0;
      const int *iav = iargs >= 0 ? nt_arr(g->nt, iargs, "arguments", &in) : NULL;
      TyKind irt = irecv >= 0 ? comp_ntype(g->c, irecv) : TY_UNKNOWN;
      int concrete_ct = ty_is_hash(irt) ||
                        irt == TY_INT_ARRAY || irt == TY_FLOAT_ARRAY ||
                        irt == TY_STR_ARRAY || irt == TY_INT_ARRAY_ARRAY ||
                        irt == TY_FLOAT_ARRAY_ARRAY;
      if (irecv >= 0 && iop && ival >= 0 && in == 1 && iav && concrete_ct &&
          cr_recv_pin_kind(g, irecv) == 0 &&
          (sp_streq(iop, "+") || sp_streq(iop, "-") || sp_streq(iop, "*") ||
           sp_streq(iop, "/") || sp_streq(iop, "%"))) {
        cr_indent(b, indent);
        cr_emit_recv(g, irecv, b);
        buf_puts(b, "[");
        cr_emit_expr(g, iav[0], b);
        buf_printf(b, "] %s= ", iop);
        cr_emit_expr(g, ival, b);
        buf_puts(b, "\n");
        return;
      }
      cr_mark_unsupported(g, id, "an index compound assignment whose receiver or "
                                "index shape is outside the concrete single-index form");
      buf_puts(b, "\n");
      return;
    }
    case NK_IfNode:
      cr_emit_if(g, id, b, indent);
      return;
    case NK_CaseNode:
      cr_emit_case(g, id, b, indent);
      return;
    case NK_UnlessNode:
      cr_emit_unless(g, id, b, indent);
      return;
    case NK_WhileNode:
      cr_emit_while(g, id, b, indent);
      return;
    case NK_UntilNode:
      cr_emit_until(g, id, b, indent);
      return;
    case NK_ReturnNode: {
      if (!g->cur_meth) {
        cr_mark_unsupported(g, id,
          "a return at the top level (Crystal's main is not a method)");
        return;
      }
      cr_indent(b, indent); buf_puts(b, "return");
      cr_emit_ctl_value(g, id, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_NextNode: {
      cr_indent(b, indent); buf_puts(b, "next");
      cr_emit_ctl_value(g, id, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_BreakNode: {
      cr_indent(b, indent); buf_puts(b, "break");
      cr_emit_ctl_value(g, id, b);
      buf_puts(b, "\n");
      return;
    }
    case NK_BeginNode: {
      /* `begin/rescue/else/ensure`, and the implicit form a method body gets
         when it has bare `rescue`/`ensure` clauses of its own. */
      cr_emit_rescue(g, id, b, indent);
      return;
    }
    case NK_StatementsNode:
      cr_emit_stmts(g, id, b, indent);
      return;
    case NK_PostExecutionNode:
    case NK_PreExecutionNode:
      /* BEGIN/END blocks run before/after all top-level code regardless of their
         position -- no Crystal equivalent at an arbitrary site. Refuse rather than
         silently drop the body (which would change the program's output). */
      cr_mark_unsupported(g, id, "a BEGIN/END block");
      return;
    default: {
      /* A bare expression used as a statement (a call for its side effect, an
         assignment-shaped node we don't special-case, ...). Emit it as an
         expression; if it is not one, count it unsupported.

         An index read here has its value discarded, so nothing can observe the
         difference between "found" and "missing" -- except the raise itself.
         `a[-100]` on its own line answers nil in Ruby and must not abort the
         program in Crystal, so this is a nil-tolerant position. */
      cr_indent(b, indent);
      const char *snm = (nt_kind(g->nt, id) == NK_CallNode)
                        ? nt_str(g->nt, id, "name") : NULL;
      int savs = g->nil_ok;
      if (snm && sp_streq(snm, "[]") && nt_ref(g->nt, id, "receiver") >= 0 &&
          id != g->tail_value)
        g->nil_ok = 1;
      /* A discarded expression statement's value is unused -- unless it is the
         body's tail, whose value is the method/block return. */
      g->ctx.value = (id == g->tail_value) ? 1 : 0;
      cr_emit_expr(g, id, b);
      g->nil_ok = savs;
      buf_puts(b, "\n");
      return;
    }
  }
}

/* ---- methods ---- */
static void cr_emit_method(CrGen *g, Scope *s, Buf *b) {
  /* The analyzer splices in compiler-internal wrapper methods under the
     reserved "__" prefix (__enumw_*, __int_/__flt_/__cmp_*, __enum_to_a,
     __bam_*, ...) to build the C backend's Enumerable/Integer surface. Their
     bodies lower through constructs this PoC does not model, so emitting them
     verbatim would inject broken Crystal. Crystal's stdlib already provides
     map/select/each/gcd natively, so skip every "__"-prefixed synthesized
     method and let the stdlib answer. (A program-authored `def __foo` would be
     dropped too; the PoC subset never uses one.) */
   if (s->name && s->name[0] == '_' && s->name[1] == '_') return;
  /* Crystal's `!` is a pseudo-method the compiler refuses to let a program
     redefine, so a Ruby `def !` has no equivalent. Refuse it (and do not emit a
     body, which would itself be a Crystal error). */
  if (s->name && sp_streq(s->name, "!")) {
    cr_mark_unsupported(g, s->def_node,
      "a user-defined `!` (Crystal's ! is a pseudo-method that cannot be redefined)");
    return;
  }
  /* Crystal's method names are lowercase: an uppercase name is a CONSTANT
     there, and `def Foo` is a parse error ("expecting any of these tokens ...
     (not 'Foo')"). Ruby has no such restriction (`def Integer(m)`), so name the
     refusal rather than ship the parse error. */
  if (s->name && s->name[0] >= 'A' && s->name[0] <= 'Z') {
    cr_mark_unsupportedf(g, s->def_node,
      "a method named `%s` (Crystal reads an uppercase name as a constant and "
      "rejects `def %s`)", s->name, s->name);
    return;
  }
  if (s->name && (sp_streq(s->name, "is_a?") || sp_streq(s->name, "kind_of?") ||
                  sp_streq(s->name, "instance_of?"))) {
    cr_mark_unsupportedf(g, s->def_node,
      "a user-defined `%s` (Crystal's type-query predicates are pseudo-methods "
      "that cannot be redefined)", s->name);
    return;
  }
  g->nmethods++;

  /* Read the parameter list straight from the DefNode. Required and optional
     positional params have a direct Crystal form (`a : T`, `b : T = dflt`);
     keyword, rest, post-rest params do not (Crystal's named/positional model
     differs), so their presence is still a refusal. An optional that precedes a
     required one (legal Ruby: `def f(a = 1, b)`) would be reordered by emitting
     requireds-first, so that shape is refused too. */
  int reqn = 0, opn = 0; const int *reqs = NULL, *opts = NULL;
  int params = nt_ref(g->nt, s->def_node, "parameters");
  if (params >= 0 && sp_streq(nt_type(g->nt, params), "ParametersNode")) {
    reqs = nt_arr(g->nt, params, "requireds", &reqn);
    opts = nt_arr(g->nt, params, "optionals", &opn);
    int kn = 0, pn2 = 0;
    nt_arr(g->nt, params, "keywords", &kn);
    nt_arr(g->nt, params, "posts", &pn2);
    if (kn || pn2 || nt_ref(g->nt, params, "rest") >= 0 ||
        nt_ref(g->nt, params, "keyword_rest") >= 0)
      cr_mark_unsupported(g, s->def_node, "keyword/rest parameters");
    else if (s->nrequired != reqn)
      cr_mark_unsupported(g, s->def_node, "an optional parameter before a required one");
  }

  /* E10: a body that READS `block_given?` branches on a block the caller may
     or may not have passed. Crystal has no `block_given?`; its optional-block
     idiom is an overload pair on block presence (`def f(&)` + `def f`, the
     File.open precedent). For such a def the emitter writes both copies of
     the body: the `&` copy answers block_given? `true`, the blockless copy
     answers `false`, and the blockless copy's `yield` becomes a raise -- the
     LocalJumpError path Ruby answers there, with stdout empty from
     that line in both languages. Pairing is off when the shape already
     refuses (a named block parameter, keyword/rest params, non-uniform yield
     arity, an unverified poly call): the refusal stays the honest answer. */
  int bgreads = cr_subtree_reads_block_given(g, s->body, 0);
  int blkparam0 = params >= 0 ? nt_ref(g->nt, params, "block") : -1;
  int uniform_yrd = !s->yields || cr_scope_yield_arity_uniform(g, s);
  int poly_ok = !s->yields || !cr_has_unverified_poly_call(g);
  int pair = bgreads && blkparam0 < 0 && uniform_yrd && poly_ok;
  /* The optional-nil-default check marks once; the loop below only reads. */
  int opt_nil_omit = -1;
  {
    for (int i = 0; i < opn && opt_nil_omit < 0; i++) {
      int dflt = nt_ref(g->nt, opts[i], "value");
      if (dflt >= 0 && nt_kind(g->nt, dflt) == NK_NilNode &&
          cr_param_omitted_anywhere(g, s, reqn + i)) {
        LocalVar *lv = scope_local(s, nt_str(g->nt, opts[i], "name"));
        TyKind pt = lv ? lv->type : TY_UNKNOWN;
        Buf probe; memset(&probe, 0, sizeof probe);
        int concrete = cr_map_type(g, pt, &probe);
        free(probe.p);
        if (concrete) opt_nil_omit = reqn + i;
      }
    }
  }

  int bcopies = pair ? 2 : 1;
  for (int bc = 0; bc < bcopies; bc++) {
    g->blockcopy = pair ? (bc == 0 ? 1 : 2) : 0;
    buf_printf(b, "def %s%s(", s->is_cmethod ? "self." : "", cr_def_name(s->name));
    int first = 1;
    for (int i = 0; i < reqn; i++) {
      const char *pn = nt_str(g->nt, reqs[i], "name");
      LocalVar *lv = scope_local(s, pn);
      TyKind pt = lv ? lv->type : TY_UNKNOWN;
      if (!first) buf_puts(b, ", "); first = 0;
      buf_printf(b, "%s", cr_local(pn));
      cr_emit_param_ann(g, s, pn, lv, pt, b);
    }
    for (int i = 0; i < opn; i++) {
      const char *pn = nt_str(g->nt, opts[i], "name");
      int dflt = nt_ref(g->nt, opts[i], "value");
      LocalVar *lv = scope_local(s, pn);
      TyKind pt = lv ? lv->type : TY_UNKNOWN;
      if (reqn + i == opt_nil_omit) {
        cr_mark_unsupported(g, s->def_node, "an optional parameter with a nil "
                           "default that a call site omits, whose type is "
                           "inferred non-nilable (Crystal cannot restrict the "
                           "default to that type)");
      }
      if (!first) buf_puts(b, ", "); first = 0;
      buf_printf(b, "%s", cr_local(pn));
      cr_emit_param_ann(g, s, pn, lv, pt, b);
      buf_puts(b, " = ");
      cr_emit_expr(g, dflt, b);
    }
    /* Block parameter: Ruby treats a captured block as fully dynamic, and Crystal
       cannot. Declaring `&b` untyped looks plausible but is a trap -- Crystal
       infers the proc type from the *declaration*, so `block.call` on a block
       passed at the call site silently evaluates to nil instead of invoking it.
       Spelling it properly needs the block's arity and parameter types, which is
       the receiver-type-aware work that has not landed yet. Refuse it, so a block
       parameter is never shipped as a silently wrong answer. */
    int blkparam = params >= 0 ? nt_ref(g->nt, params, "block") : -1;
    if (blkparam >= 0) {
      const char *bn = nt_str(g->nt, blkparam, "name");
      char why[96];
      if (!bn || !bn[0]) snprintf(why, sizeof why, "an anonymous block parameter (&)");
      else snprintf(why, sizeof why, "a block parameter (&%s)", bn);
      cr_mark_unsupported(g, blkparam, why);
    } else if (s->yields || pair) {
      /* The body contains a `yield` (or the def is a block_given? pair whose
         &-copy must accept the block). Crystal requires it named in the
         signature (`def f(&)`), and the anonymous form is enough because the
         body reaches it via `yield`, never a name. A method with an explicit
         `&b` parameter is refused above (Crystal infers the proc type from the
         declaration, which would silently answer nil), so the anonymous block
         is the only shape handled. A body whose `yield` calls disagree on
         arity is refused too: Ruby nil-fills the missing block parameters,
         Crystal rejects the second arity outright. */
      if (!uniform_yrd) {
        cr_mark_unsupported(g, s->def_node,
                            "a method whose `yield` calls take different numbers of "
                            "arguments (Ruby nil-fills; Crystal infers one block arity)");
      } else if (!poly_ok) {
        cr_mark_unsupported(g, s->def_node,
                            "a yielding method in a program with a call on a poly "
                            "(union) receiver that has no Crystal form");
      } else if (pair ? bc == 0 : 1) {
        if (!first) buf_puts(b, ", ");
        first = 0;
        buf_puts(b, "&");
      }
    }
    buf_puts(b, ")\n");

    ScopeMark saved = cr_push_scope(g);
    for (int i = 0; i < reqn; i++) nameset_add(&g->locals, nt_str(g->nt, reqs[i], "name"));
    for (int i = 0; i < opn; i++) nameset_add(&g->locals, nt_str(g->nt, opts[i], "name"));
    int saved_class = g->cur_class;
    Scope *saved_meth = g->cur_meth;
    g->cur_class = s->class_id;   /* receiverless calls resolve against this class */
    g->cur_meth = s;              /* `super` checks itself against this method */
    int saved_uses = g->nil_uses.n;   /* pre-pass: which locals are only read nil-safely */
    cr_scan_nil_uses(g, s->body, &g->nil_uses, 0);
    int saved_tail = g->tail_value;
    g->tail_value = cr_tail_stmt(g, s->body);
    cr_emit_stmts(g, s->body, b, 1);
    g->tail_value = saved_tail;
    g->cur_meth = saved_meth;
    g->cur_class = saved_class;
    g->nil_uses.n = saved_uses;
    cr_pop_scope(g, saved);

    buf_puts(b, "end\n");
  }
  g->blockcopy = 0;
  /* Crystal renders an object through `to_s(io : IO)` / `inspect(io : IO)`; a
     no-arg override (every Ruby `to_s`/`inspect` is no-arg) is what Ruby's
     interpolation and `puts` call, but Crystal's own formatters never reach it,
     so `puts obj` / `"#{obj}"` / `p obj` would use the default. Emit a delegating
     IO form so the program's method is the one they actually use. */
  if (!s->is_cmethod && reqn == 0 && opn == 0 && blkparam0 < 0 &&
      (sp_streq(s->name, "to_s") || sp_streq(s->name, "inspect")))
    buf_printf(b, "def %s(io : IO) : Nil\n  io << %s\nend\n", s->name, s->name);
}

/* True when every READ of instance variable `@name` is a shape the boxed
   SpValue answers correctly for the value's run-time kind, so widening it to
   SpValue cannot turn a working program into an "undefined method" build error.

   The conservative rule: a read is UNSAFE iff it is the receiver of a call that
   resolves to a concrete Crystal method on the value (not an operator, not a
   name SpValue/SpObject answers, not a user method on a poly receiver). Every
   other position -- returned, passed as an argument, indexed, compared, put,
   interpolated, unboxed to the analyzer's narrowed kind -- lets the SpValue
   travel or render, which the runtime handles. This refuses exactly the shapes
   that would otherwise build-fail (`@units.abs` on an Integer, `@obj.foo`). */
static int cr_call_on_concrete_value(CrGen *g, const char *pn) {
  if (!pn) return 1;
  if (sp_streq(pn, "to_s") || sp_streq(pn, "inspect") || sp_streq(pn, "nil?") ||
      sp_streq(pn, "is_a?") || sp_streq(pn, "kind_of?") || sp_streq(pn, "instance_of?") ||
      sp_streq(pn, "==") || sp_streq(pn, "!=") || sp_streq(pn, "!") ||
      sp_streq(pn, "equal?") || sp_streq(pn, "hash") || sp_streq(pn, "class"))
    return 0;                                   /* SpValue/SpObject answers these */
  if (cr_is_binop(pn)) return 0;
  if (sp_streq(pn, "[]")) return 0;   /* SpValue#[] has no arm for a container kind */
  if (cr_user_method_ok(g, pn, TY_POLY, 0)) return 0;   /* sp_send arm */
  return 1;                                     /* a concrete method: unsafe */
}

/* True when `id` appears as a `receiver` of some CallNode, and returns that
   call's name via *out_name (only when it is a single such call). */
static int cr_ivar_receiver_call(CrGen *g, int id, const char **out_name) {
  for (int p = 0; p < g->nt->count; p++) {
    if (nt_kind(g->nt, p) != NK_CallNode) continue;
    if (nt_ref(g->nt, p, "receiver") != id) continue;
    *out_name = nt_str(g->nt, p, "name");
    return 1;
  }
  return 0;
}

static int cr_ivar_reads_safe(CrGen *g, ClassInfo *ci, const char *name) {
  /* A generated/attr writer (`def b=(v); @b = v; end`) assigns the widened ivar
     directly, bypassing the boxing write path, so the slot would receive a raw
     value and build-fail. Refuse the ivar if the class exposes such a writer. */
  const char *base = name && name[0] == '@' ? name + 1 : name;
  for (int w = 0; w < ci->nwriters; w++)
    if (ci->writers[w] && base && sp_streq(ci->writers[w], base)) return 0;
  /* Refuse if any POLY value in the program -- this ivar's read, or a poly
     parameter/local -- is the receiver of a concrete method Crystal cannot
     resolve. Widening the ivar can be the first thing that lets such a program
     emit, and then that unrelated gap becomes a BUILDFAIL in place of the honest
     ivar refusal. Refusing here keeps the diagnostic at the real cause. */
  for (int id = 0; id < g->nt->count; id++) {
    NodeKind k = nt_kind(g->nt, id);
    if (k == NK_InstanceVariableReadNode) {
      const char *rn = nt_str(g->nt, id, "name");
      if (!rn || !sp_streq(rn, name)) continue;
      if (cr_unbox_fn(comp_ntype(g->c, id))) continue;   /* narrows -> unboxed */
    } else if (k != NK_LocalVariableReadNode) {
      continue;
    }
    TyKind t = comp_ntype(g->c, id);
    if (!cr_is_poly(t)) continue;
    if (cr_unbox_fn(t)) continue;
    const char *pn = NULL;
    if (cr_ivar_receiver_call(g, id, &pn) && cr_call_on_concrete_value(g, pn))
      return 0;
    /* A boxed value as the SUBJECT of a `case`, or as the argument of an
       equality scan (`include?`/`index`/`rindex`), needs Ruby's comparison
       semantics; the emitter answers the else arm / false instead. */
    if (nt_kind(g->nt, id) == NK_InstanceVariableReadNode) {
      for (int c3 = 0; c3 < g->nt->count; c3++) {
        NodeKind k3 = nt_kind(g->nt, c3);
        if (k3 == NK_CaseNode && nt_ref(g->nt, c3, "predicate") == id) return 0;
        if (k3 != NK_CallNode) continue;
        const char *n3 = nt_str(g->nt, c3, "name");
        if (!n3 || !(sp_streq(n3, "include?") || sp_streq(n3, "index") ||
                     sp_streq(n3, "rindex") || sp_streq(n3, "member?"))) continue;
        int an3 = 0;
        const int *av3 = call_args(g->nt, c3, &an3);
        for (int k4 = 0; k4 < an3; k4++)
          if (av3[k4] == id) return 0;
      }
    }
  }
  return 1;
}

/* `module_function`, `private`/`public`/`protected`, and `extend`: declaration-
   only class/module-body statements. Bare, or with symbol arguments (a named
   method list); the modifier forms (`private def m`, `module_function def m`) are
   separate DefNodes the analyzer has already marked. Anything with a non-symbol,
   non-`self` argument is NOT a plain marker and is refused by the caller. */
static int cr_visibility_decl(CrGen *g, int id) {
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm) return 0;
  int is_vis = sp_streq(nm, "module_function") || sp_streq(nm, "private") ||
               sp_streq(nm, "public") || sp_streq(nm, "protected") ||
               sp_streq(nm, "extend");
  if (!is_vis) return 0;
  if (nt_ref(g->nt, id, "receiver") >= 0) return 0;
  int argc = 0; const int *argv = call_args(g->nt, id, &argc);
  if (argc == 0) return 1;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(g->nt, argv[i]);
    /* `module_function :named` / `private :x, :y` list method names. */
    if (k == NK_SymbolNode) continue;
    /* `extend self` names the receiver itself. */
    if (sp_streq(nm, "extend") && k == NK_SelfNode) continue;
    return 0;
  }
  return 1;
}

/* True when a top-level/module `module M` or `class M` body for the same
   constant name appears more than once in the program. Crystal resolves an
   `include M` at the point it is written, so a module whose methods are added
   by a LATER reopen is not seen by an earlier includer -- the include would
   silently drop those methods. Such an include is refused rather than
   mistranslated. */
static int cr_name_reopened(CrGen *g, const char *name) {
  if (!name) return 0;
  int seen = 0;
  for (int id = 0; id < g->nt->count; id++) {
    NodeKind k = nt_kind(g->nt, id);
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    int cp = nt_ref(g->nt, id, "constant_path");
    if (cp < 0) continue;
    const char *cn = nt_str(g->nt, cp, "name");
    if (cn && sp_streq(cn, name)) { if (++seen > 1) return 1; }
  }
  return 0;
}

/* `include M` where M is a module the program defines: emit it so Crystal's own
   mixin makes the module's methods available to the includer (the emitter does
   NOT transplant them). A builtin mixin (`Comparable`, `Enumerable`, `Kernel`,
   `Math`, `Forwardable`, ...) is skipped instead: Crystal's versions need a type
   argument or have a different method surface, and the analyzer has already
   resolved the calls. Returns 1 when the statement was consumed. */
static int cr_include_decl(CrGen *g, int id, Buf *b) {
  const char *nm = nt_str(g->nt, id, "name");
  if (!nm || !sp_streq(nm, "include")) return 0;
  if (nt_ref(g->nt, id, "receiver") >= 0) return 0;
  int argc = 0; const int *argv = call_args(g->nt, id, &argc);
  if (argc == 0) return 0;
  int emitted = 0;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(g->nt, argv[i]);
    if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
    /* A constant-path include (`include A::B`) names the module through a
       parent chain; the leaf alone is ambiguous with a same-named top-level
       module, and the analyzer's transplant used the flat `A_B` name. Emitting
       the leaf would include the wrong type (or none), so refuse it rather than
       mistranslate. */
    if (k == NK_ConstantPathNode) return 0;
    const char *mn = nt_str(g->nt, argv[i], "name");
    int mod = mn ? comp_class_index(g->c, mn) : -1;
    /* a user module: emit the include so Crystal mixes its methods in. Its
       methods must all be defined before the include textually; a module the
       program reopens later would lose them, so refuse that (see above). */
    if (mod >= 0) {
      if (cr_name_reopened(g, g->c->classes[mod].name)) {
        if (emitted) buf_puts(b, "\n");
        return 0;
      }
      if (!emitted) { cr_indent(b, 1); buf_puts(b, "include "); emitted = 1; }
      else buf_puts(b, ", ");
      buf_puts(b, g->c->classes[mod].name);
      continue;
    }
    /* `Kernel`/`Math` are always present in Crystal and the analyzer resolved
       their calls, so the marker is a no-op; skip it. Any OTHER builtin has a
       Crystal surface that differs from Ruby's, so refuse rather than emit or
       drop it silently. */
    if (mn && (sp_streq(mn, "Kernel") || sp_streq(mn, "Math"))) continue;
    if (emitted) buf_puts(b, "\n");
    return 0;
  }
  if (emitted) buf_puts(b, "\n");
  return 1;
}

/* True when module `ci` has a `module_function` method whose body reads or
   writes an instance variable, and the module is included by some class. CRuby
   runs such a method on the INCLUDER's instance, so `@x` is the instance's ivar
   and `self` is the instance; Spinel registers the method class-level, so
   emitting it would read a module-owned slot instead. Crystal rejects the ivar
   in a module method outright ("@instance_vars are not yet allowed in
   metaclasses"), so this is refused rather than mistranslated. */
static int cr_module_function_self_dependent(CrGen *g, ClassInfo *ci, int is_module) {
  if (!ci || !is_module) return 0;
  int mod = (int)(ci - g->c->classes);
  int included = 0;
  for (int k = 0; k < g->c->nclasses && !included; k++)
    for (int m = 0; m < g->c->classes[k].nincluded_mods; m++)
      if (g->c->classes[k].included_mods[m] == mod) { included = 1; break; }
  if (!included) return 0;
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (sc->class_id != mod || !sc->is_module_function || sc->def_node < 0) continue;
    for (int id = 0; id < g->nt->count; id++) {
      NodeKind k = nt_kind(g->nt, id);
      if (k != NK_InstanceVariableReadNode && k != NK_InstanceVariableWriteNode &&
          k != NK_InstanceVariableOperatorWriteNode) continue;
      if (comp_scope_of(g->c, id) == sc) return 1;
    }
  }
  return 0;
}

/* True when the program contains a method call on a POLY (union) receiver whose
   name is neither a user method on a poly receiver, nor a name the emitter's
   builtin allowlist / receiver-typed table resolves. Such a call currently slips
   through the "a poly receiver defers to dynamic dispatch" rule and build-fails
   (`String#each` on `(Range | String)`). A program that has one is left refused
   where it was, instead of being unblocked by an unrelated feature (a `yield`
   method) and then failing to build. */
static int cr_has_unverified_poly_call(CrGen *g) {
  for (int id = 0; id < g->nt->count; id++) {
    if (nt_kind(g->nt, id) != NK_CallNode) continue;
    int recv = nt_ref(g->nt, id, "receiver");
    if (recv < 0) continue;
    TyKind rt = comp_ntype(g->c, recv);
    /* A true UNION (a branch result like `[0..2, "x"][0]`, typed `(Range |
       String)`) reaches Crystal's static union dispatch, which fails when one
       arm lacks the method. TY_POLY is different: it is the boxed SpValue, whose
       `sp_send` answers the method (or raises NoMethodError like Ruby), so it is
       left alone. Only a non-poly type with no concrete spelling is gated. */
    if (rt == TY_POLY) continue;
    Buf probe; memset(&probe, 0, sizeof probe);
    int concrete = cr_map_type(g, rt, &probe);
    free(probe.p);
    if (concrete) continue;
    const char *nm = nt_str(g->nt, id, "name");
    if (!nm) continue;
    if (sp_streq(nm, "[]") || sp_streq(nm, "[]=") || sp_streq(nm, "!") ||
        cr_is_binop(nm)) continue;
    if (sp_streq(nm, "to_s") || sp_streq(nm, "inspect") || sp_streq(nm, "nil?") ||
        sp_streq(nm, "==") || sp_streq(nm, "!=") || sp_streq(nm, "hash") ||
        sp_streq(nm, "class")) continue;
    if (cr_user_method_ok(g, nm, TY_POLY, 0)) continue;
    /* Only the BUILTIN-CONTAINER iterators/predicates fail on a mixed union
       (`(Range | String)#each`, `(Array | String)#join`). Restrict the gate to
       those names so a union of USER classes (`(A | B)#id`, which Crystal
       dispatches fine) is not refused. */
    static const char *const container_meths[] = {
      "each", "each_with_index", "each_pair", "each_index", "map", "flat_map",
      "select", "reject", "filter", "join", "zip", "values_at", "values",
      "members", "sum", "reduce", "inject", "count", "min", "max", "sort",
      "sort_by", "find", "detect", "any?", "all?", "first", "last", "index",
      "include?", "to_h", "to_a", "group_by", "each_slice", "each_cons", NULL };
    for (int i = 0; container_meths[i]; i++)
      if (sp_streq(nm, container_meths[i])) return 1;
  }
  return 0;
}

/* True when a superclass in `ci`'s chain already declares `name`. Now that the
   emitted header carries the superclass, a subclass does NOT re-declare an
   inherited instance variable: Crystal rejects a re-declaration at a different type
   ("instance variable '@tag' of Node, with Sub < Node, is already declared as
   Int64"). This matters for the nilable seeding in cr_emit_class -- a subclass with
   no `initialize` of its own never assigns the ivar, so the seeding would widen an
   INHERITED declaration to `T?`. Before the superclass was emitted the subclass was
   an unrelated class, so the re-declaration was harmless and the bug was invisible. */
static int cr_class_inherits_ivar(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name) return 0;
  for (int p = cr_emitted_parent(g, ci); p >= 0;
       p = cr_emitted_parent(g, &g->c->classes[p])) {
    ClassInfo *pc = &g->c->classes[p];
    for (int i = 0; i < pc->nivars; i++)
      if (sp_streq(pc->ivars[i], name)) return 1;
  }
  return 0;
}

/* True when the class body itself defines `initialize` (the scan cr_emit_class
   did inline, factored out so the inherited-constructor check can run it per
   ancestor). */
static int cr_class_init_in_body(CrGen *g, ClassInfo *ci) {
  if (!ci || ci->def_node < 0) return 0;
  const char *cty = nt_type(g->nt, ci->def_node);
  if (!cty || !(sp_streq(cty, "ClassNode") || sp_streq(cty, "ModuleNode"))) return 0;
  int cbody0 = nt_ref(g->nt, ci->def_node, "body");
  if (cbody0 < 0) return 0;
  int nn = 0; const int *aa = nt_arr(g->nt, cbody0, "body", &nn);
  for (int i = 0; i < nn; i++)
    if (nt_kind(g->nt, aa[i]) == NK_DefNode &&
        sp_streq(nt_str(g->nt, aa[i], "name") ? nt_str(g->nt, aa[i], "name") : "", "initialize"))
      return 1;
  return 0;
}

/* True when `initialize` assigns `@name` on EVERY path, i.e. a top-level
   statement of its body is a plain write to that ivar. A write nested inside an
   if/unless/while/case/rescue/begin does not count: Ruby leaves the ivar nil on
   the paths that skip it, so the Crystal declaration must be nilable or the class
   is rejected ("must be Combat, not Nil"). A class with no `initialize` at all
   assigns nothing here; the caller covers that with the synthesized seed. */
static int cr_ivar_assigned_in_init(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name || ci->def_node < 0) return 0;
  const char *cty = nt_type(g->nt, ci->def_node);
  if (!cty || !(sp_streq(cty, "ClassNode") || sp_streq(cty, "ModuleNode"))) return 0;
  int cbody = nt_ref(g->nt, ci->def_node, "body");
  if (cbody < 0) return 0;
  int nn = 0; const int *aa = nt_arr(g->nt, cbody, "body", &nn);
  int init = -1;
  for (int i = 0; i < nn; i++)
    if (nt_kind(g->nt, aa[i]) == NK_DefNode &&
        sp_streq(nt_str(g->nt, aa[i], "name") ? nt_str(g->nt, aa[i], "name") : "", "initialize"))
      init = aa[i];
  if (init < 0) return 0;
  int body = nt_ref(g->nt, init, "body");
  if (body < 0) return 0;
  int bn = 0; const int *bb = nt_arr(g->nt, body, "body", &bn);
  for (int i = 0; i < bn; i++) {
    if (nt_kind(g->nt, bb[i]) != NK_InstanceVariableWriteNode) continue;
    const char *w = nt_str(g->nt, bb[i], "name");
    if (w && sp_streq(w, name)) return 1;
  }
  return 0;
}

/* True when `initialize` assigns `@name` straight from a parameter a call site
   passes a literal nil to (the parameter is emitted `T?`), so the ivar itself
   can hold nil: `def initialize(pickup) = @item_pickup = pickup` with
   `Game.new(nil)` must declare `@item_pickup : Pickup?`. */
static int cr_ivar_gets_nilable_param(CrGen *g, ClassInfo *ci, const char *name) {
  if (!ci || !name || ci->def_node < 0) return 0;
  int cbody = nt_ref(g->nt, ci->def_node, "body");
  if (cbody < 0) return 0;
  int nn = 0; const int *aa = nt_arr(g->nt, cbody, "body", &nn);
  int init = -1;
  for (int i = 0; i < nn; i++)
    if (nt_kind(g->nt, aa[i]) == NK_DefNode &&
        sp_streq(nt_str(g->nt, aa[i], "name") ? nt_str(g->nt, aa[i], "name") : "",
                 "initialize"))
      init = aa[i];
  if (init < 0) return 0;
  Scope *s = cr_scope_for_def(g->c, init);
  if (!s) return 0;
  int body = nt_ref(g->nt, init, "body");
  if (body < 0) return 0;
  int bn = 0; const int *bb = nt_arr(g->nt, body, "body", &bn);
  for (int i = 0; i < bn; i++) {
    if (nt_kind(g->nt, bb[i]) != NK_InstanceVariableWriteNode) continue;
    const char *w = nt_str(g->nt, bb[i], "name");
    if (!w || !sp_streq(w, name)) continue;
    int val = nt_ref(g->nt, bb[i], "value");
    /* A literal nil written in `initialize` is the same fact as a nil-passed
       parameter: the slot holds nil, so the declaration must say `T?`
       (`def initialize = @v = nil` on an ivar the inference typed String
       otherwise declares `@v : String` and the class does not build). */
    if (val >= 0 && nt_kind(g->nt, val) == NK_NilNode) return 1;
    if (val >= 0 && nt_kind(g->nt, val) == NK_LocalVariableReadNode) {
      const char *pn = nt_str(g->nt, val, "name");
      if (pn && cr_param_is_nilable(g, s, pn)) return 1;
    }
  }
  return 0;
}

/* True when some visible call site of scope `s` OMITS positional parameter `pi`,
   so a `= nil` default there is really instantiated. `initialize` is reached
   through `K.new` on a constant naming the class or a subclass under it -- the
   same reachability rule the analyzer's param-supplied scan uses; a `new` on a
   dynamic receiver (a class value) is invisible here, which is the documented
   class-value limitation, not a refusal this guard can see. Crystal only
   rejects a nil default against a concrete restriction when the default is
   instantiated, so a param every call site supplies stays emittable. */
static int cr_param_omitted_anywhere(CrGen *g, Scope *s, int pi) {
  const NodeTable *nt = g->nt;
  if (!s->name) return 0;
  int is_init = sp_streq(s->name, "initialize");
  for (int id = 0; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (!sp_streq(nm, s->name) && !(is_init && sp_streq(nm, "new"))) continue;
    if (is_init && sp_streq(nm, "new")) {
      int recv = nt_ref(nt, id, "receiver");
      NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_CallNode;
      if (rk != NK_ConstantReadNode && rk != NK_ConstantPathNode) continue;
      const char *rn = nt_str(nt, recv, "name");
      int rci = rn ? comp_class_index(g->c, rn) : -1;
      if (rci < 0 || s->class_id < 0) continue;
      int under = 0;
      for (int k = rci; k >= 0 && k < g->c->nclasses; k = g->c->classes[k].parent)
        if (k == s->class_id) { under = 1; break; }
      if (!under) continue;
    }
    int args = nt_ref(nt, id, "arguments");
    int n = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &n) : NULL;
    int pos = 0, unknown = 0;
    for (int k = 0; k < n; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      if (ak == NK_SplatNode) { unknown = 1; break; }
      const char *aty = nt_type(nt, av[k]);
      if (aty && sp_streq(aty, "ForwardingArgumentsNode")) { unknown = 1; break; }
      if (ak == NK_BlockArgumentNode) continue;
      pos++;
    }
    if (unknown) continue;   /* a spread could supply it -- do not claim omission */
    if (pos <= pi) return 1;
  }
  return 0;
}

/* The index of the LAST statement in a class body that (re)defines method
   `name` (writers spelled "x="): a DefNode with that name, or an
   attr_reader/attr_writer/attr_accessor call declaring it. Ruby's rule is
   last-definition-wins, but the emitter writes the body's defs first and the
   attr defs after, so each side must check it is the winner before emitting:
   `attr_reader :x` followed by a later `def x` must run the DEF, not the
   reader (and the reverse order must run the reader). Returns -1 when this
   body defines `name` nowhere (an inherited accessor copy the analyzer put in
   readers[]/writers[] is not a body statement). */
static int cr_body_last_defines(const NodeTable *nt, const int *arr, int n,
                                const char *name) {
  if (!name) return -1;
  size_t nl = strlen(name);
  int last = -1;
  for (int i = 0; i < n; i++) {
    NodeKind kk = nt_kind(nt, arr[i]);
    if (kk == NK_DefNode) {
      /* `def self.x` has a receiver: it defines a CLASS method, which no attr
         call ever replaces, so it is not part of the instance-name contest. */
      if (nt_ref(nt, arr[i], "receiver") >= 0) continue;
      const char *dn = nt_str(nt, arr[i], "name");
      if (dn && sp_streq(dn, name)) last = i;
    } else if (kk == NK_CallNode) {
      const char *cn = nt_str(nt, arr[i], "name");
      if (!cn) continue;
      int reader = sp_streq(cn, "attr_reader") || sp_streq(cn, "attr_accessor") ||
                   sp_streq(cn, "attr") || sp_streq(cn, "attribute") ||
                   sp_streq(cn, "attributes");
      int writer = sp_streq(cn, "attr_writer") || sp_streq(cn, "attr_accessor");
      if (!reader && !writer) continue;
      int args = nt_ref(nt, arr[i], "arguments");
      int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
      for (int a = 0; a < an; a++) {
        if (nt_kind(nt, av[a]) != NK_SymbolNode) continue;
        const char *base = nt_str(nt, av[a], "value");
        if (!base) continue;
        if (reader && sp_streq(base, name)) last = i;
        if (writer && nl >= 2 && name[nl - 1] == '=' &&
            strlen(base) == nl - 1 && strncmp(base, name, nl - 1) == 0) last = i;
      }
    }
  }
  return last;
}

/* ---- classes ---- */
/* A user `class String; def kind; ...; end; end` is emitted as a Crystal String
   reopen. A mutable SpStr must answer the same methods with the underlying
   String as self; delegate each simple, fully-required method to @s. */
static void cr_emit_spstr_string_reopen(CrGen *g, int ci, Buf *b) {
  if (ci < 0 || ci >= g->c->nclasses || g->spstr_string_wrapped) return;
  ClassInfo *cls = &g->c->classes[ci];
  if (!cls->name || !sp_streq(cls->name, "String") ||
      comp_class_is_module(g->c, cls)) return;
  int any = 0;
  for (int s = 1; s < g->c->nscopes; s++) {
    Scope *sc = &g->c->scopes[s];
    if (sc->class_id != ci || sc->is_cmethod || sc->def_node < 0) continue;
    if (!sc->name || !sc->name[0] || (sc->name[0] == '_' && sc->name[1] == '_')) continue;
    if (sp_streq(sc->name, "initialize") || sp_streq(sc->name, "to_s") ||
        sp_streq(sc->name, "inspect") || sp_streq(sc->name, "==") ||
        sp_streq(sc->name, "!=") || sp_streq(sc->name, "<=>") ||
        sp_streq(sc->name, "hash") || sp_streq(sc->name, "new") ||
        cr_is_binop(sc->name)) continue;
    if (sc->rest_idx >= 0 || sc->kwrest_idx >= 0 || sc->npost_rest > 0 ||
        sc->blk_param || sc->yields) continue;
    int ok = (sc->nparams == 0) || (sc->pnames != NULL);
    for (int i = 0; i < sc->nparams && ok; i++)
      if (!sc->pnames[i] || !sc->pdefault || sc->pdefault[i] >= 0) ok = 0;
    if (!ok) continue;
    if (!any) { buf_puts(b, "class SpStr\n"); any = 1; }
    buf_printf(b, "  def %s(", sc->name);
    for (int i = 0; i < sc->nparams; i++) {
      if (i) buf_puts(b, ", ");
      buf_puts(b, cr_local(sc->pnames[i]));
    }
    buf_puts(b, ")\n    to_s.");
    buf_puts(b, sc->name);
    buf_puts(b, "(");
    for (int i = 0; i < sc->nparams; i++) {
      if (i) buf_puts(b, ", ");
      buf_puts(b, cr_local(sc->pnames[i]));
    }
    buf_puts(b, ")\n  end\n");
  }
  if (any) { buf_puts(b, "end\n"); g->spstr_string_wrapped = 1; }
}

static void cr_emit_class(CrGen *g, ClassInfo *ci, Buf *b, int is_module,
                          int depth, int node) {
  g->nclasses++;
  /* No user class inherits SpObject in P21: a widened array holds only scalars,
     which live in SpValue's Raw union directly, so nothing needs the object base.
     Giving every class `< SpObject` widens its type to `SpObject+`, which broke
     inference on value-in-collection dispatch (test_poly_return_value_class /
     test_cls_value_in_collection_dispatch). P22 reintroduces it together with the
     callee-body work that makes a boxed object actually dispatch. */
  /* A user class whose name is a Crystal stdlib generic (`Box`, `Tuple`,
     `Array`, `Set`, `Range`, `Proc`, ...) collides: Crystal auto-parameterizes
     the reference or rejects the definition outright ("Tuple is not a class"),
     and the emitted file fails with a message about the stdlib type. Name the
     collision at the class so the diagnostic points here rather than there. A
     module name is safe (`module Box` is a plain module). */
  if (!is_module) {
    static const char *const CR_STDLIB_GENERICS[] = {
      "Tuple", "StaticArray", "Pointer", "Slice", "Array", "Hash",
      "Set", "Deque", "Channel", "Proc", "Iterator", "Range", "Comparable",
      "Enumerable", "Indexable", "Iterable", "Union", "NamedTuple", "Regex",
      "Time", "Mutex", "Fiber", "Thread", "Exception", NULL };
    for (int i = 0; CR_STDLIB_GENERICS[i]; i++)
      if (sp_streq(ci->name, CR_STDLIB_GENERICS[i])) {
        char why[160];
        snprintf(why, sizeof why, "a class named '%s' (a Crystal stdlib type of "
                 "the same name is a generic and cannot be reopened)", ci->name);
        cr_mark_unsupported(g, ci->def_node, why);
      }
  }
  /* Carry the superclass into the emitted header. `ClassInfo.parent` is the
     superclass index the compiler already tracks, but the Crystal emitter never
     wrote it, so `class B < A` emitted as a bare `class B` -- B did not inherit A's
     methods, so every program that called one through a child was a BUILDFAIL that
     no amount of dynamic dispatch could have fixed (the receiver is statically
     concrete; there is no runtime union to dispatch over). Only a parent that is
     itself an emitted user class is carried: a builtin/native parent is left off,
     since `< Object` would drag in a superclass the emitter does not model. */
  {
    /* A BasicObject subclass cannot be reproduced: Crystal's root is
       Object/Reference, so `dup`, `object_id`, `is_a?` answer on the instance
       where Ruby's blank slate raises NoMethodError. Name the refusal at the
       class header rather than ship a program whose blank-slate answers differ. */
    if (!is_module && node >= 0) {
      int supn = nt_ref(g->nt, node, "superclass");
      const char *supname = (supn >= 0 && nt_kind(g->nt, supn) == NK_ConstantReadNode)
                              ? nt_str(g->nt, supn, "name") : NULL;
      if (supname && sp_streq(supname, "BasicObject"))
        cr_mark_unsupported(g, node,
          "a BasicObject subclass (Crystal's root is Object/Reference, whose "
          "dup/object_id/is_a? answer where Ruby's blank slate raises "
          "NoMethodError)");
    }
    int par = is_module ? -1 : cr_emitted_parent(g, ci);
    const char *sup = NULL;
    char supbuf[512];
    /* The parent's name is the one the DECLARATION used, not the Ruby one: a
       user class named like a stdlib generic is emitted as `Sp_Box`, so
       `class BigBox < Box` must read `class BigBox < Sp_Box` or Crystal
       inherits the stdlib `Box(T)` ("generic type arguments must be
       specified"). cr_emitted_parent only carries a parent in the same
       nesting, so the bare spelling resolves here. */
    if (par >= 0) {
      cr_class_type_name(g->c->classes[par].name, depth > 0, supbuf, sizeof supbuf);
      sup = supbuf;
    }
    /* A user exception class whose Ruby base is not an emitted user class
       (StandardError, NoMethodError, FrozenError, ...) still needs a Crystal
       superclass that carries the message constructor; see
       cr_exception_superclass. */
    else if (!is_module) sup = cr_exception_superclass(g, ci);
    /* A reopen of Ruby's `Integer` (the program's own `def digits` etc.) must
       attach to Crystal's NATIVE integer type: `class Integer` only defines an
       unrelated class, so `5.digits` kept dispatching to Int#digits. Crystal's
       Int is a struct, and redefining a stdlib method in a `struct Int` reopen
       overrides it (verified with `digits`). */
    char cbuf[512];
    cr_class_type_name(ci->name, depth > 0, cbuf, sizeof cbuf);
    if (!is_module && ci->name && sp_streq(ci->name, "Integer"))
      buf_puts(b, "struct Int\n");
    else if (sup)     buf_printf(b, "%s %s < %s\n", "class", cbuf, sup);
    else         buf_printf(b, "%s %s\n", is_module ? "module" : "class", cbuf);
  }
  /* typed ivar declarations (classes only; modules carry none). Crystal needs the
     annotation: a bare `@d` in a class body parses as a read, not a declaration,
     and is rejected as an instance variable at the top level. An ivar whose type
     the inference left poly has no annotation to write, so refuse it. */
  /* Crystal requires every declared ivar to be assigned directly in each
     `initialize`, else the class fails to compile ("not initialized in all of
     the 'initialize' methods, rendering it nilable"). A class whose ivar is
     assigned only outside `initialize` -- or a class with no `initialize` -- has
     no such assignment, so emit a synthesized `initialize` that seeds each ivar
     to nil and declare it nilable (`T?`). `uninitialized T` would compile but
     leave a reference ivar unreadable (a later read that Ruby answers nil
     segfaults), so nil is the only safe seed. */
  int has_init = cr_class_init_in_body(g, ci);
  /* A subclass with no `initialize` of its own INHERITS the superclass's -- the
     emitted header carries it (P22n), so Crystal resolves `.new(args)` onto it.
     Synthesizing a no-arg seed here would SHADOW that inherited constructor:
     `Derived.new(9)` build-fails "given 1 argument, expected 0" (the P22m
     follow-on, P22o). Only when no class in the emitted chain defines
     `initialize` is the seed needed: Ruby's default constructor takes no args
     and leaves every ivar nil. */
  int inh_init = 0;
  for (int p = cr_emitted_parent(g, ci); p >= 0;
       p = cr_emitted_parent(g, &g->c->classes[p])) {
    ClassInfo *pc = &g->c->classes[p];
    /* a Struct ancestor gets the synthesized positional constructor emitted
       below; its "body" is the Struct.new ConstantWriteNode, which the body
       scan cannot see. (has_init for the struct ITSELF deliberately stays a
       body-only scan: it gates the poly-member boxing path, which must not
       change.) */
    if (cr_class_init_in_body(g, pc) || (pc->is_struct && !pc->is_data)) { inh_init = 1; break; }
  }
  int synth_init = !is_module && !ci->is_struct && !has_init && !inh_init && ci->nivars > 0;

  int all_ivars_typed = 1;
  if (!is_module)
    for (int i = 0; i < ci->nivars; i++) {
      /* A declared ivar is nilable unless `initialize` assigns it
         UNCONDITIONALLY. A class with no initialize is covered by the synthesized
         seed; a class with one that assigns the ivar only inside a conditional
         (`@combat = Combat.new if armed`) leaves it nil on the other path, which
         is exactly Ruby's behaviour -- and Ruby reads such an ivar as nil, so the
         declaration must be `T?` or Crystal rejects the class:
         "instance variable '@combat' of Player must be Combat, not Nil". Declaring
         it `Combat` was P22e's gap. Only TOP-LEVEL statements of the initialize
         body count: a write nested in an if/unless/while/case/rescue does not
         cover every path. */
      int inherited = cr_class_inherits_ivar(g, ci, ci->ivars[i]);
      /* A poly ivar is the boxed SpValue slot; its nil handling belongs to the
         boxing path (`sp_or(@msg)` requires an SpValue), so the nil-argument
         widening applies only to a concrete-type ivar. */
      int nilparam = !cr_is_poly(ci->ivar_types[i]) &&
                     cr_ivar_gets_nilable_param(g, ci, ci->ivars[i]);
      int nilable = synth_init || nilparam ||
                    (!ci->is_struct && !inherited &&
                     !cr_ivar_assigned_in_init(g, ci, ci->ivars[i]));
      /* The empty-literal pin overrides the narrowing-based annotation: the
         init writer emits the boxed spelling, so the decl must say Array(SpValue)
         / Hash(SpValue, SpValue) too. Before the pin, this exact shape mapped
         the decl to Array(Rom) while `@roml = []` emitted Array(SpValue).new,
         and Crystal rejected the class on the mismatch. */
      int epin = cr_ivar_empty_pin(g, ci, ci->ivars[i]);
      if (cr_ivar_is_spstr(g, ci, ci->ivars[i]) &&
          (ci->ivar_types[i] == TY_STRING || ci->ivar_types[i] == TY_STRBUF)) {
        if (inherited) continue;
        buf_printf(b, "  %s : String | SpStr%s\n", ci->ivars[i], nilable ? "?" : "");
        continue;
      }
      if (nilable) {
        char ik[176];
        snprintf(ik, sizeof ik, "c%d@%s", (int)(ci - g->c->classes), ci->ivars[i]);
        nameset_add_copy(&g->nilable_ivars, ik);
      }
      Buf tmp; memset(&tmp, 0, sizeof tmp);
      if (epin == 1 || epin == 2) {
        if (inherited) continue;   /* the superclass already declares it */
        Buf depin; memset(&depin, 0, sizeof depin);
        buf_puts(&depin, epin == 1 ? "Array(SpValue)" : "Hash(SpValue, SpValue)");
        buf_printf(b, "  %s : %s%s\n", ci->ivars[i], depin.p, nilable ? "?" : "");
        free(depin.p);
      } else if (cr_map_type(g, ci->ivar_types[i], &tmp)) {
        if (inherited) continue;   /* the superclass already declares it */
        buf_printf(b, "  %s : %s%s\n", ci->ivars[i], tmp.p, nilable ? "?" : "");
        free(tmp.p);
      } else if (CR_POLY_IVARS && cr_is_poly(ci->ivar_types[i]) &&
                 cr_ivar_reads_safe(g, ci, ci->ivars[i])) {
        /* A widened ivar is the boxed runtime value; every write boxes through
           `sp_box` (see the ivar-write path) and a concrete read unboxes back
           (the ivar-read path). The value flows boxed everywhere it is only
           forwarded, which is the dominant shape. */
        buf_printf(b, "  %s : SpValue%s\n", ci->ivars[i], nilable ? "?" : "");
        free(tmp.p);
      } else {
        free(tmp.p);
        all_ivars_typed = 0;
        cr_mark_unsupported(g, ci->def_node,
                            "an instance variable with a poly/unknown type: Crystal "
                            "requires a declared ivar type and has no untyped type");
        continue;
      }
    }

  if (synth_init) {
    int any = 0;
    for (int i = 0; i < ci->nivars; i++) {
      Buf tmp; memset(&tmp, 0, sizeof tmp);
      int concrete = cr_map_type(g, ci->ivar_types[i], &tmp);
      free(tmp.p);
      if (concrete || (CR_POLY_IVARS && cr_is_poly(ci->ivar_types[i]))) any = 1;
    }
    if (any) {
      buf_puts(b, "  def initialize\n");
      for (int i = 0; i < ci->nivars; i++) {
        Buf tmp; memset(&tmp, 0, sizeof tmp);
        int concrete = cr_map_type(g, ci->ivar_types[i], &tmp);
        free(tmp.p);
        if (concrete || (CR_POLY_IVARS && cr_is_poly(ci->ivar_types[i])))
          buf_printf(b, "    %s = nil\n", ci->ivars[i]);
      }
      buf_puts(b, "  end\n");
    }
  }

  /* A Struct.new(:a, :b) has no user `initialize`: the constructor takes the
     members positionally and assigns them. Emit it as a Crystal
     `def initialize(@a : T, @b : T)` whose ivar-params assign on entry. Only when
     every member type is concrete (a poly member already refused above). Data is
     excluded (is_data): it is a value type needing member-wise ==, not this ctor. */
  if (ci->is_struct && !ci->is_data && !is_module && all_ivars_typed) {
    Buf sig; memset(&sig, 0, sizeof sig);
    for (int i = 0; i < ci->nivars; i++) {
      if (i) buf_puts(&sig, ", ");
      Buf tmp; memset(&tmp, 0, sizeof tmp);
      cr_map_type(g, ci->ivar_types[i], &tmp);   /* known to succeed */
      buf_printf(&sig, "@%s : %s", ci->ivars[i] + 1, tmp.p);  /* skip leading '@' */
      free(tmp.p);
    }
    buf_printf(b, "  def initialize(%s)\n  end\n", sig.p ? sig.p : "");
    free(sig.p);

    /* Struct feature surface: to_a/values gather the member values in declaration
       order; .members lists them as symbols; to_h pairs each symbol with its value
       (the => form, so it is a real Hash, not a NamedTuple). Emitted for every pure
       Struct with at least one typed member so any of them can be called. Data is
       excluded (a value type with a different API). */
    if (ci->nivars > 0) {
      for (int which = 0; which < 2; which++) {
        buf_printf(b, "  def %s\n    [", which == 0 ? "to_a" : "values");
        for (int i = 0; i < ci->nivars; i++)
          buf_printf(b, "%s%s", i ? ", " : "", ci->ivars[i]);
        buf_puts(b, "]\n  end\n");
      }
      buf_puts(b, "  def self.members\n    [");
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "%s:%s", i ? ", " : "", ci->ivars[i] + 1);
      buf_puts(b, "]\n  end\n");
      buf_puts(b, "  def to_h\n    { ");
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "%s:%s => %s", i ? ", " : "", ci->ivars[i] + 1, ci->ivars[i]);
      buf_puts(b, " }\n  end\n");

      /* Ruby renders a Struct as `#<struct Point x=1, y=2>`, with each member
         through its own inspect; Crystal's default is `#<Point:0x... @x=1>`,
         which every `p`, `puts`, `to_s` and `inspect` of a struct would print.
         The anonymous and subclass cases use the same textual class name Ruby
         does (the receiver's class). */
      {
        buf_puts(b, "  def inspect(io : IO) : Nil\n    io << \"#<struct ");
        for (const char *q = ci->name; q && *q; q++) {
          if (q[0] == '_' && q[1] == '_') { buf_puts(b, "::"); q++; }
          else { char ch[2] = { *q, 0 }; buf_puts(b, ch); }
        }
        buf_puts(b, "\"\n");
        for (int i = 0; i < ci->nivars; i++) {
          buf_printf(b, "    io << \"%s%s=\"\n", i ? ", " : " ", ci->ivars[i] + 1);
          buf_printf(b, "    %s.inspect(io)\n", ci->ivars[i]);
        }
        buf_puts(b, "    io << \">\"\n  end\n");
        buf_puts(b, "  def to_s(io : IO) : Nil\n    inspect(io)\n  end\n");
      }

      /* == is member-wise (Ruby Struct equality), not Crystal's default identity.
         Typed to the class so `a == b` dispatches here while `a == nil` / a foreign
         type still falls through to Object#== (identity) -- matching Ruby's answer. */
      { char cb2[512];
        cr_class_type_name(ci->name, 0, cb2, sizeof cb2);
        buf_printf(b, "  def ==(other : %s)\n", cb2); }
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "    return false unless %s == other.%s\n", ci->ivars[i], ci->ivars[i] + 1);
      buf_puts(b, "    true\n  end\n");

      /* An unknown member name raises Ruby's NameError; the class for it is
         appended once per program (Crystal has none). */
      g->uses_class_render_name_error = 1;
      /* [] reads a member by symbol, string name, or integer position (negative
         counts from the end). Emitted as bracket syntax at the call site, so no
         allowlist entry is needed. The result is the union of the member types. */
      buf_puts(b, "  def [](key : Symbol)\n    case key\n");
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "    when %s:%s then %s\n", "", ci->ivars[i] + 1, ci->ivars[i]);
      buf_puts(b, "    else raise NameError.new(\"no member\")\n    end\n  end\n");
      buf_puts(b, "  def [](key : String)\n    case key\n");
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "    when \"%s\" then %s\n", ci->ivars[i] + 1, ci->ivars[i]);
      buf_puts(b, "    else raise NameError.new(\"no member\")\n    end\n  end\n");
      buf_printf(b, "  def [](key : Int64)\n    i = key < 0 ? key + %d : key\n", ci->nivars);
      buf_printf(b, "    if i < 0 || i >= %d; raise IndexError.new(\"bad index\"); end\n", ci->nivars);
      buf_puts(b, "    case i\n");
      for (int i = 0; i < ci->nivars; i++)
        buf_printf(b, "    when %d then %s\n", i, ci->ivars[i]);
      buf_puts(b, "    else raise IndexError.new(\"bad index\")\n    end\n  end\n");

      /* []= writes a member. One overload set per DISTINCT member type, whose case
         arms list only that type's members, so a heterogeneous struct still gets a
         cast-free signature (no union, no .as): `s[:n] = "x"` fails to resolve when
         :n is an Int member and the program build-fails rather than storing a value
         of the wrong type. Members are grouped by their MAPPED Crystal spelling so
         Int32 and Int64 members share one overload. Each arm ends in the assignment,
         so the setter answers the stored value (Ruby's `s[k] = v` value). */
      for (int gi = 0; gi < ci->nivars; gi++) {
        Buf t; memset(&t, 0, sizeof t);
        cr_map_type(g, ci->ivar_types[gi], &t);         /* known to succeed */
        int seen = 0;
        for (int k = 0; k < gi; k++) {
          Buf p; memset(&p, 0, sizeof p);
          cr_map_type(g, ci->ivar_types[k], &p);
          if (sp_streq(p.p, t.p)) seen = 1;
          free(p.p);
        }
        if (seen) { free(t.p); continue; }               /* already emitted */

        buf_printf(b, "  def []=(key : Symbol, value : %s)\n    case key\n", t.p);
        for (int i = 0; i < ci->nivars; i++) {
          Buf m; memset(&m, 0, sizeof m);
          cr_map_type(g, ci->ivar_types[i], &m);
          if (sp_streq(m.p, t.p))
            buf_printf(b, "    when :%s then %s = value\n", ci->ivars[i] + 1, ci->ivars[i]);
          free(m.p);
        }
        buf_puts(b, "    else raise NameError.new(\"no member\")\n    end\n  end\n");

        buf_printf(b, "  def []=(key : String, value : %s)\n    case key\n", t.p);
        for (int i = 0; i < ci->nivars; i++) {
          Buf m; memset(&m, 0, sizeof m);
          cr_map_type(g, ci->ivar_types[i], &m);
          if (sp_streq(m.p, t.p))
            buf_printf(b, "    when \"%s\" then %s = value\n", ci->ivars[i] + 1, ci->ivars[i]);
          free(m.p);
        }
        buf_puts(b, "    else raise NameError.new(\"no member\")\n    end\n  end\n");

        buf_printf(b, "  def []=(key : Int64, value : %s)\n", t.p);
        buf_printf(b, "    i = key < 0 ? key + %d : key\n", ci->nivars);
        buf_printf(b, "    if i < 0 || i >= %d; raise IndexError.new(\"bad index\"); end\n", ci->nivars);
        buf_puts(b, "    case i\n");
        for (int i = 0; i < ci->nivars; i++) {
          Buf m; memset(&m, 0, sizeof m);
          cr_map_type(g, ci->ivar_types[i], &m);
          if (sp_streq(m.p, t.p))
            buf_printf(b, "    when %d then %s = value\n", i, ci->ivars[i]);
          free(m.p);
        }
        buf_puts(b, "    else raise IndexError.new(\"bad index\")\n    end\n  end\n");
        free(t.p);
      }
    }
  }

  /* The class's own instance methods, gathered for the dynamic-dispatch method
     emitted below (only when the poly runtime is on). */
  Scope *dmeth[256]; int ndmeth = 0;

  /* methods: walk the body's DefNodes (and class-level constants) */
  /* The node being emitted, not necessarily ci->def_node: a class or module can
     be REOPENED (`module NS; class Base; ...` again). The analyzer keeps one
     ClassInfo, so using its first def_node would re-emit the FIRST body at every
     reopening and silently drop the methods added later ("undefined method
     'transaction' for NS::Base.class"). Emit the body of the node that spelling
     resolved to; Pass 1 calls this once per ClassNode/ModuleNode. */
  int cdef = node >= 0 ? node : ci->def_node;
  int cbody = -1;
  if (cdef >= 0) {
    const char *cty = nt_type(g->nt, cdef);
    if (cty && (sp_streq(cty, "ClassNode") || sp_streq(cty, "ModuleNode")))
      cbody = nt_ref(g->nt, cdef, "body");
    else if (ci->is_struct && !ci->is_data && cty && sp_streq(cty, "ConstantWriteNode")) {
      /* block-form: Point = Struct.new(:x) do def m; end end -- the methods live
         in the call's block body (the analyzer fixes their class_id to this one). */
      int val = nt_ref(g->nt, ci->def_node, "value");
      int blk = (val >= 0 && nt_kind(g->nt, val) == NK_CallNode) ? nt_ref(g->nt, val, "block") : -1;
      if (blk >= 0) {
        int bb = nt_ref(g->nt, blk, "body");
        if (bb >= 0 && sp_streq(nt_type(g->nt, bb), "StatementsNode")) cbody = bb;
      }
    }
  }
  int bn = 0; const int *barr = NULL;
  if (cbody >= 0) {
    int n = 0; const int *arr = nt_arr(g->nt, cbody, "body", &n);
    bn = n; barr = arr;
    for (int i = 0; i < n; i++) {
      NodeKind kk = nt_kind(g->nt, arr[i]);
      if (kk == NK_DefNode) {
        Scope *s = cr_scope_for_def(g->c, arr[i]);
        /* Ruby: last definition wins. An attr declared LATER in this same body
           replaces an earlier def of the same name, so the def is skipped (the
           attr's def is emitted after the body and takes the win). A `def
           self.x` cmethod is not in that contest -- attrs only ever define
           instance methods -- so it always emits. */
        int win = (s && s->name && !s->is_cmethod) ? cr_body_last_defines(g->nt, arr, n, s->name) : i;
        if (s && win == i) {
          cr_emit_method(g, s, b);
          if ((CR_POLY_DISPATCH || CR_POLY_LOCALS) && !s->is_cmethod && s->name && ndmeth < 256) dmeth[ndmeth++] = s;
        }
      } else if (kk == NK_ClassNode || kk == NK_ModuleNode) {
        /* nested class/module: emit recursively (Crystal is lenient about the
           indentation of nested type bodies). */
        const char *nm = NULL;
        int cp = nt_ref(g->nt, arr[i], "constant_path");
        if (cp >= 0) nm = nt_str(g->nt, cp, "name");
        int ci = nm ? comp_class_index(g->c, nm) : -1;
        if (ci >= 0) cr_emit_class(g, &g->c->classes[ci], b, kk == NK_ModuleNode,
                                   depth + 1, arr[i]);
        else cr_mark_unsupported(g, arr[i], "a nested class/module");
      } else if (kk == NK_ConstantWriteNode) {
        cr_emit_stmt(g, arr[i], b, 1);   /* pure declaration; hoists safely */
      } else if (kk == NK_CallNode &&
                 (sp_streq(nt_str(g->nt, arr[i], "name"), "attr_reader") ||
                  sp_streq(nt_str(g->nt, arr[i], "name"), "attr_writer") ||
                  sp_streq(nt_str(g->nt, arr[i], "name"), "attr_accessor"))) {
        continue;   /* resolved into ci->readers/writers, emitted below */
      } else if (kk == NK_CallNode && cr_visibility_decl(g, arr[i])) {
        /* `module_function`, `private`/`public`/`protected` (bare or listing
           symbols), and `extend self`/`extend M`: declaration-only statements
           whose effect the analyzer already captured (is_module_function,
           include membership, method resolution). Crystal does not need the
           marker for a method to be callable, and its own `private`/`module_function`
           have different scoping, so skip the statement rather than mistranslate
           it. A `private_constant`/`protected` with a non-symbol argument, or any
           other call, is still refused below. */
        if (is_module && cr_module_function_self_dependent(g, ci, is_module))
          cr_mark_unsupported(g, arr[i],
                              "a module_function method that reads or writes an "
                              "instance variable on a module an includer mixes in "
                              "(CRuby runs it on the instance, Crystal on the module)");
        continue;
      } else if (kk == NK_CallNode && cr_include_decl(g, arr[i], b)) {
        /* `include M` / `include M, N`: Crystal's own `include` mixin needs the
           module's methods to already be Crystal type members, and a builtin
           mixin like Comparable needs a type argument (`Comparable(T)`) that
           changes its method surface. The analyzer has already transplanted the
           module's methods into this class, so the statement itself is skipped
           -- the marker was the analysis input, not an emitted behaviour. */
        continue;
      } else {
        /* Any other statement (a call with side effects, a local write, ...) runs
           at definition time in Ruby. The two-pass emission hoists types before
           top-level code, so it would run out of order -- refuse rather than
           silently reorder the program's output. */
        cr_mark_unsupported(g, arr[i], "a side-effecting statement in a class/module body");
      }
    }
  }

  /* attr readers / writers (resolved by the analyzer into ci->readers/writers).
     A same-named def LATER in this body wins in Ruby, so check which side is
     the last definition before emitting the attr's def. */
  for (int i = 0; i < ci->nreaders; i++) {
    int win = cr_body_last_defines(g->nt, barr, bn, ci->readers[i]);
    if (win >= 0 && nt_kind(g->nt, barr[win]) == NK_DefNode) continue;
    /* The analyzer repeats an inherited attr reader on the subclass; the
       parent's own reader already answers it (and reads the same ivar), so
       re-emitting it would shadow a module this class includes. */
    if (cr_ancestor_has_reader(g, ci, ci->readers[i])) continue;
    buf_printf(b, "  def %s\n    @%s\n  end\n", ci->readers[i], ci->readers[i]);
  }
  for (int i = 0; i < ci->nwriters; i++) {
    char wname[128];
    snprintf(wname, sizeof wname, "%s=", ci->writers[i]);
    int win = cr_body_last_defines(g->nt, barr, bn, wname);
    if (win >= 0 && nt_kind(g->nt, barr[win]) == NK_DefNode) continue;
    buf_printf(b, "  def %s=(v)\n    @%s = v\n  end\n", ci->writers[i], ci->writers[i]);
  }

  /* Dynamic dispatch: a widened value whose run-time kind is this class answers
     a call through SpObject#sp_send. Each user instance method gets an arm that
     unboxes its positional arguments and boxes the result, so a boxed caller
     sees the same value a typed call would. Staged with the poly runtime. */
  if ((CR_POLY_DISPATCH || CR_POLY_LOCALS) && !is_module && !ci->is_struct &&
      (ndmeth > 0 || ci->nreaders > 0 || ci->nwriters > 0)) {
    buf_puts(b, "  def sp_send(name : String, args : Array(SpValue)) : SpValue\n    case name\n");
    for (int i = 0; i < ndmeth; i++) {
      Scope *s = dmeth[i];
      int params = s->def_node >= 0 ? nt_ref(g->nt, s->def_node, "parameters") : -1;
      int reqn = 0; const int *reqs = NULL;
      if (params >= 0 && sp_streq(nt_type(g->nt, params), "ParametersNode"))
        reqs = nt_arr(g->nt, params, "requireds", &reqn);
      if (params >= 0 && nt_ref(g->nt, params, "block") >= 0) continue;
      if (sp_streq(s->name, "to_s") || sp_streq(s->name, "inspect")) continue;
      /* `self.` is required for an operator method: a bare `==(args[0])` is
         parsed as the start of a call and rejected as "unterminated call". */
      buf_printf(b, "    when \"%s\"\n      sp_box(self.%s(", s->name, cr_def_name(s->name));
      for (int a = 0; a < reqn; a++) {
        const char *pn = nt_str(g->nt, reqs[a], "name");
        LocalVar *lv = pn ? scope_local(s, pn) : NULL;
        TyKind pt = lv ? lv->type : TY_UNKNOWN;
        if (a) buf_puts(b, ", ");
        buf_printf(b, "args[%d]", a);
        if (pt == TY_INT)         buf_puts(b, ".to_i");
        else if (pt == TY_FLOAT)  buf_puts(b, ".to_f");
        else if (pt == TY_STRING || pt == TY_STRBUF) buf_puts(b, ".to_s");
      }
      buf_puts(b, "))\n");
    }
    for (int i = 0; i < ci->nreaders; i++)
      buf_printf(b, "    when \"%s\"\n      sp_box(%s)\n", ci->readers[i], ci->readers[i]);
    for (int i = 0; i < ci->nwriters; i++) {
      buf_printf(b, "    when \"%s=\"\n      %s = ", ci->writers[i], ci->writers[i]);
      TyKind wt = TY_UNKNOWN;
      for (int v = 0; v < ci->nivars; v++)
        if (ci->ivars[v] && sp_streq(ci->ivars[v] + 1, ci->writers[i])) wt = ci->ivar_types[v];
      if (wt == TY_INT) buf_puts(b, "args[0].to_i");
      else if (wt == TY_FLOAT) buf_puts(b, "args[0].to_f");
      else if (wt == TY_STRING) buf_puts(b, "args[0].to_s");
      else buf_puts(b, "args[0]");
      buf_puts(b, "\n      sp_box(nil)\n");
    }
    buf_puts(b, "    else raise ArgumentError.new(\"undefined method '#{name}'\")\n    end\n  end\n");
  }

  buf_puts(b, "end\n");
}

/* A top-level `Name = Struct.new(...)` / `Data.define(...)` definition. The
   analyzer models it as a user class (is_struct/is_data) whose members are the
   positional ivars; we emit it as a Crystal reference-type `class` in Pass 1 and
   suppress the verbatim write in Pass 2. Returns the class index, or -1 if the
   node is not such a definition. */
static int cr_struct_def_ci(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, node) != NK_ConstantWriteNode) return -1;
  const char *nm = nt_str(nt, node, "name");
  int val = nt_ref(nt, node, "value");
  if (!nm || !is_struct_call(c, val)) return -1;
  int ci = comp_class_index(c, nm);
  if (ci < 0) return -1;
  ClassInfo *cls = &c->classes[ci];
  /* Struct is a reference type, so a Crystal `class` matches it. Data sets BOTH
     is_struct and is_data (register_struct_members); it is a VALUE type with
     member-wise ==, which a plain class answers by identity -- silently wrong.
     So only a pure Struct (is_struct && !is_data) is emitted here; Data stays
     refused until value semantics land. */
  return (cls->is_struct && !cls->is_data) ? ci : -1;
}

/* P22a: the per-class `sp_box` overload. A user object is boxed into the value
   union through SpBox rather than by the object's class inheriting SpObject
   (which widened a union of classes to `SpObject+` and erased the dispatch arms
   -- see P22). Emitted only for a class Pass 1 actually emits as a Crystal type,
   and only for a top-level one (a nested class's name is qualified); a module,
   native class or builtin reopen has no single Crystal type to name. Additive:
   nothing calls these until the boxing sites land. */
static void cr_emit_sp_box_overload(ClassInfo *ci, Buf *b, int is_module) {
  if (is_module || ci->enclosing_class != -1 || ci->is_native_class ||
      is_builtin_reopen(ci->name)) return;
  { char cb3[512];
    cr_class_type_name(ci->name, 0, cb3, sizeof cb3);
    buf_printf(b, "def sp_box(v : %s) : SpValue\n  SpValue.new(SpBox.new(v))\nend\n\n", cb3); }
}

/* One `sp_box_send` arm per top-level user class: the dynamic-dispatch answer for a
   BOXED receiver, reached from `SpBox#sp_send`. The box does not know T's methods, so
   it hands off here, and overload resolution picks the concrete `SpBox(Foo)` at each
   instantiation. That is what lets two arms of ONE union spell the method differently
   and still both resolve -- the `(Tags | Array(String))#include?` shape that no single
   renamed call could ever reach (P22k refuses it for exactly that reason).

   Only ZERO-argument PUBLIC instance methods get an arm. A method with parameters
   would need its arguments boxed and unboxed per arm, and getting that wrong yields a
   silent wrong answer rather than a build error, so it is left to the fallback, which
   refuses the way Ruby's NoMethodError-shaped raise would. A private method is also
   left out: `recv.private_m` is a NoMethodError in Ruby.

   Corpus note: this arm set is currently INERT -- no emitted program routes a receiver
   through `sp_send` (that gate needs CR_POLY_DISPATCH or a boxed local, and both are
   off), and a stdlib container boxed in the union has no arm either. It is emitted to
   close a footgun rather than to move the corpus: before it, `sp_box(obj).sp_send(..)`
   compiled and then raised at RUN time, which cost P22l three PASS programs. */
static void cr_emit_sp_box_send_overload(Compiler *c, ClassInfo *ci, Buf *b,
                                        int is_module) {
  if (is_module || ci->enclosing_class != -1 || ci->is_native_class ||
      is_builtin_reopen(ci->name)) return;
  int cidx = -1;
  for (int i = 0; i < c->nclasses; i++)
    if (&c->classes[i] == ci) { cidx = i; break; }
  if (cidx < 0) return;

  const char *arms[64];
  int narms = 0;
  /* Walk `ci` AND its superclass chain: the arm is keyed on the box's CONCRETE type,
     so a `SpBox(Derived)` must answer a method `Derived` only INHERITS from `Base`.
     Collecting only the class's own scopes gave a subclass no arm at all -- the same
     missing-relation trap P22n removed for the class header. A nearer definition
     wins, so an inherited name already collected is not repeated. */
  for (int anc = cidx; anc >= 0 && anc < c->nclasses; ) {
    ClassInfo *ac = &c->classes[anc];
    for (int s = 1; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      if (sc->class_id != anc || sc->is_cmethod) continue;
      if (!sc->name || !sc->name[0]) continue;
      if (strncmp(sc->name, "__prep_", 7) == 0) continue;   /* compiler shadow helper */
      if (strncmp(sc->name, "__", 2) == 0) continue;        /* internal helper, no Ruby name */
      if (sc->cs_synth) continue;                           /* synthesized method */
      /* A Struct's `each`/`each_pair`/`each_with_index` come from the analyzer's
         Struct model, not from the emitter (whose Struct surface is
         to_a/values/members/to_h/[]/dig/values_at/==). An arm that calls one
         does not compile even though the arm is never dispatched. */
      if (ci->is_struct &&
          (sp_streq(sc->name, "each") || sp_streq(sc->name, "each_pair") ||
           sp_streq(sc->name, "each_with_index")))
        continue;
      /* Zero-argument only: no positional params, no rest, no post-rest, no keywords,
         and no block parameter (a block-taking method needs the proc protocol). */
      if (sc->nparams != 0 || sc->rest_idx >= 0 || sc->npost_rest > 0 ||
          sc->kwrest_idx >= 0 || sc->blk_param) continue;
      /* Operators and the constructor have their own spellings; a dynamic name must
         not reach them. */
      if (cr_is_binop(sc->name) || sp_streq(sc->name, "==") ||
          sp_streq(sc->name, "!") || sp_streq(sc->name, "initialize")) continue;
      int dup = 0;
      for (int k = 0; k < narms; k++) if (sp_streq(sc->name, arms[k])) { dup = 1; break; }
      if (dup) continue;
      if (narms >= (int)(sizeof arms / sizeof arms[0])) break;
      arms[narms++] = sc->name;
    }
    anc = ac->parent;
  }
  /* Struct members and attr_* readers are emitted as zero-argument methods but
     are not DefNode scopes, so the loop above misses them; a dynamic dispatch
     to `row.name` needs the arm. A writer takes an argument and cannot be one. */
  for (int anc = cidx; anc >= 0 && anc < c->nclasses; anc = c->classes[anc].parent) {
    ClassInfo *ac = &c->classes[anc];
    for (int i = 0; i < ac->nreaders; i++) {
      const char *rn = ac->readers[i];
      if (!rn || !rn[0]) continue;
      if (cr_is_binop(rn) || sp_streq(rn, "==") || sp_streq(rn, "initialize")) continue;
      int dup = 0;
      for (int k = 0; k < narms; k++) if (sp_streq(rn, arms[k])) { dup = 1; break; }
      if (dup) continue;
      if (narms >= (int)(sizeof arms / sizeof arms[0])) break;
      arms[narms++] = rn;
    }
  }
  if (!narms) return;

  Buf body; memset(&body, 0, sizeof body);
  for (int k = 0; k < narms; k++)
    buf_printf(&body, "    when \"%s\" then sp_box(v.val.%s())\n", arms[k], cr_def_name(arms[k]));

  { char cb4[512];
    cr_class_type_name(ci->name, 0, cb4, sizeof cb4);
    buf_printf(b, "def sp_box_send(v : SpBox(%s), name : String, args : Array(SpValue)) : SpValue\n",
               cb4); }
  buf_puts(b, "  unless args.empty?\n");
  /* The `#{}` belong to the GENERATED Crystal, so they go through a format specifier:
     writing them into a printf format would interpolate the spinel-side `name` at
     generation time and bake in whatever it happened to be. */
  buf_printf(b, "    raise ArgumentError.new(\"%%s() given %%d arguments, expected 0\" %% "
                "{name, args.size})\n");
  buf_puts(b, "  end\n");
  buf_puts(b, "  case name\n");
  buf_puts(b, body.p);
  buf_puts(b, "    else raise ArgumentError.new(sp_box_undefined(v, name))\n"
              "  end\n"
              "end\n\n");
  free(body.p);
}

/* ---- entry point ---- */
char *codegen_program_crystal(const NodeTable *nt) {
  Compiler *c = comp_new(nt);
  analyze_program(c);

  CrGen g; memset(&g, 0, sizeof g);
  g.c = c; g.nt = nt;
  g.first_unsup = -1;
  g.ctx.value = 1;
  g.cur_class = -1;
  /* Pre-pass over the whole program for `$!`: its slot and the save/restore
     around each rescue clause are emitted only when it is actually mentioned. */
  g.uses_last_error = cr_mentions_last_error(&g, c->scopes[0].body);
  cr_scan_globals(&g, c->scopes[0].body);

  Buf b; memset(&b, 0, sizeof b);
  buf_puts(&b, "# Generated by Spinel (Crystal proof-of-concept backend)\n");
  buf_puts(&b, "# This file is machine-generated; do not edit.\n\n");
  /* The boxed poly-value runtime: SpValue + its scalar operations. Emitted
     before every user class so SpObject is a visible base and sp_box is in
     scope at every boxing site. */
  buf_puts(&b, CR_RUNTIME);
  /* `$!` answers the exception of the innermost rescue clause in flight.
     Crystal has no per-thread error variable, so the slot is a module class
     variable that each rescue clause sets on entry and restores on exit (see
     cr_emit_rescue); a program that never mentions `$!` does not get it. */
  if (g.uses_last_error) buf_puts(&b,
    "module SpErr\n"
    "  @@last : Exception? = nil\n"
    "  def self.last : Exception?\n"
    "    @@last\n"
    "  end\n"
    "  def self.last=(v : Exception?)\n"
    "    @@last = v\n"
    "  end\n"
    "end\n\n");
  /* User globals: one class property each, typed from the analyzer (a poly
     global holds the boxed value). Ruby's unset global is nil, so a concrete
     slot is `T?` and the read site decides whether to assert it. */
  if (g.nglobs > 0) {
    buf_puts(&b, "module SpGlob\n");
    for (int i = 0; i < g.nglobs; i++) {
      const char *idn = g.globs[i] + 1;
      Buf tb; memset(&tb, 0, sizeof tb);
      /* Ruby's own $DEBUG and $VERBOSE start as FALSE, not nil (an unset
         user global starts nil); `p(false || $VERBOSE)` answers false. */
      int builtin_false = sp_streq(idn, "DEBUG") || sp_streq(idn, "VERBOSE");
      int glob_spstr = nameset_has(&g.spstr_globs, g.globs[i]);
      if (!cr_glob_poly(&g, i) && cr_glob_slot_type(&g, i, &tb)) {
        if (glob_spstr && tb.p && sp_streq(tb.p, "String")) {
          free(tb.p);
          memset(&tb, 0, sizeof tb);
          buf_puts(&tb, "(String | SpStr)");
        }
        buf_printf(&b, "  @@%s : %s? = %s\n", idn, tb.p,
                   builtin_false ? "false" : "nil");
        buf_puts(&b, "  def self."); cr_glob_member(idn, &b);
        buf_printf(&b, " : %s?\n    @@%s\n  end\n", tb.p, idn);
        buf_puts(&b, "  def self."); cr_glob_member(idn, &b);
        buf_printf(&b, "=(v : %s?)\n    @@%s = v\n  end\n", tb.p, idn);
        free(tb.p);
      } else {
        buf_printf(&b, "  @@%s : SpValue = SpValue.new(%s)\n", idn,
                   builtin_false ? "false" : "nil");
        buf_puts(&b, "  def self."); cr_glob_member(idn, &b);
        buf_printf(&b, " : SpValue\n    @@%s\n  end\n", idn);
        buf_puts(&b, "  def self."); cr_glob_member(idn, &b);
        buf_printf(&b, "=(v : SpValue)\n    @@%s = v\n  end\n", idn);
      }
    }
    buf_puts(&b, "end\n\n");
  }
  /* ---- Ruby-semantics helpers for the per-name method rung ----
     Each helper spells what Ruby answers where Crystal's own method has a
     different static shape. They are emitted once per program; a program that
     uses none of the remapped names still compiles them (dead but harmless),
     and the overload forms resolve by argument type at compile time. */
  /* String#scan: Ruby answers one entry per match -- the whole-match String
     when the pattern has no capture groups, otherwise the Array of captures
     with non-participating groups left nil; MatchData#to_a is [whole, c1, ..],
     so to_a.size == 1 identifies the capture-less shape for EVERY match of
     that pattern at runtime, with no static group counting. A String pattern
     is Ruby-converted verbatim (its metachars stay active), so Regex.new
     without escaping is exact. The block form answers the receiver, per
     CRuby's scan-with-block. */
  buf_puts(&b,
    "alias SpScanEnt = String | Array(String | Nil)\n"
    "def sp_scan_ruby(s : String, re : Regex) : Array(SpScanEnt)\n"
    "  entries = [] of SpScanEnt\n"
    "  s.scan(re) { |m| a = m.to_a\n"
    "    entries << (a.size == 1 ? a[0].not_nil! : a[1..]) }\n"
    "  entries\n"
    "end\n"
    "def sp_scan_ruby(s : String, re : Regex, &)\n"
    "  s.scan(re) { |m| a = m.to_a\n"
    "    yield(a.size == 1 ? a[0].not_nil! : a[1..]) }\n"
    "  s\n"
    "end\n"
    "def sp_scan_ruby(s : String, pat : String) : Array(SpScanEnt)\n"
    "  sp_scan_ruby_scanstr(s, pat)\n"
    "end\n"
    "def sp_scan_ruby(s : String, pat : String, &)\n"
    "  sp_scan_ruby_scanstr(s, pat) { |e| yield e }\n"
    "  s\n"
    "end\n"
    "def sp_scan_ruby_scanstr(s : String, pat : String) : Array(SpScanEnt)\n"
    "  entries = [] of SpScanEnt\n"
    "  s.scan(Regex.new(pat)) { |m| a = m.to_a\n"
    "    entries << (a.size == 1 ? a[0].not_nil! : a[1..]) }\n"
    "  entries\n"
    "end\n"
    "def sp_scan_ruby_scanstr(s : String, pat : String, &)\n"
    "  ents = [] of SpScanEnt\n"
    "  s.scan(Regex.new(pat)) { |m| a = m.to_a\n"
    "    ents << (a.size == 1 ? a[0].not_nil! : a[1..]) }\n"
    "  ents\n"
    "end\n\n");
  /* match?: Ruby answers a Bool and leaves $~ untouched. The four overloads
     cover the String/Regex receiver swap and the pos offset (a byte offset,
     which Regex#match's pos parameter means the same way). A String pattern
     is Ruby-converted verbatim to a regex source. Calling re.match leaves no
     MatchData global in Silver (Crystal has none), so the $~ discipline holds. */
  buf_puts(&b,
    "def sp_match_p(s : String, p : Regex) : Bool\n"
    "  !p.match(s).nil?\n"
    "end\n"
    "def sp_match_p(s : String, p : String) : Bool\n"
    "  !Regex.new(p).match(s).nil?\n"
    "end\n"
    "def sp_match_p(s : String, p : Regex, pos : Int) : Bool\n"
    "  pos = s.bytesize + pos if pos < 0\n"
    "  !p.match(s, pos.to_i32).nil?\n"
    "end\n"
    "def sp_match_p(s : String, p : String, pos : Int) : Bool\n"
    "  pos = s.bytesize + pos if pos < 0\n"
    "  !Regex.new(p).match(s, pos.to_i32).nil?\n"
    "end\n"
    "def sp_match_p(re : Regex, s : String) : Bool\n"
    "  !re.match(s).nil?\n"
    "end\n"
    "def sp_match_p(re : Regex, s : String, pos : Int) : Bool\n"
    "  pos = s.bytesize + pos if pos < 0\n"
    "  !re.match(s, pos.to_i32).nil?\n"
    "end\n\n");
  /* Integer#chr's original spelling, kept byte-identical so a program that
     does not use chr keeps its emitted hash: the chr arm now emits the
     corrected post-body `sp_int_chr_b` (below) instead. */
  buf_puts(&b,
    "def sp_int_chr(n : Int) : String\n"
    "  n.chr.to_s\n"
    "end\n\n");
  /* CRuby's Hash#inspect / #to_s spelling. Crystal prints symbol keys as
     `{:a => 1}`; CRuby (4.0) prints `{a: 1}` for a plain-label key and
     `{"a-b": 1}` for one that is not, and `p` / `puts` / interpolation all go
     through these. The C backend already reproduces CRuby's spelling, so the
     Crystal form must too. A key counts as a label when it is a letter or `_`
     (or any non-ASCII codepoint) followed by letters/digits/`_`, with an
     optional trailing `?`/`!` -- operators, `@x`, `$y` and `1abc` stay quoted. */
  buf_puts(&b,
    "def sp_hash_label?(s : String) : Bool\n"
    "  return false if s.empty?\n"
    "  cs = s.chars\n"
    "  if cs.last == '?' || cs.last == '!'\n"
    "    return false if cs.size == 1\n"
    "    cs = cs[0...-1]\n"
    "  end\n"
    "  return false if cs.empty?\n"
    "  c0 = cs[0]\n"
    "  return false unless c0.ascii_letter? || c0 == '_' || c0.ord > 127\n"
    "  cs[1..].each do |c|\n"
    "    return false unless c.ascii_letter? || c.ascii_number? || c == '_' || c.ord > 127\n"
    "  end\n"
    "  true\n"
    "end\n"
    "class Hash\n"
    "  def inspect(io : IO) : Nil\n"
    "    io << '{'\n"
    "    first = true\n"
    "    each do |k, v|\n"
    "      io << \", \" unless first\n"
    "      first = false\n"
    "      if k.is_a?(SpValue)\n"
    "        r = k.raw\n"
    "        if r.is_a?(Symbol) && sp_hash_label?(r.to_s)\n"
    "          io << r.to_s << \": \"\n"
    "        elsif r.is_a?(Symbol)\n"
    "          r.to_s.inspect(io); io << \": \"\n"
    "        else\n"
    "          r.inspect(io); io << \" => \"\n"
    "        end\n"
    "      elsif k.is_a?(Symbol) && sp_hash_label?(k.to_s)\n"
    "        io << k.to_s << \": \"\n"
    "      elsif k.is_a?(Symbol)\n"
    "        k.to_s.inspect(io); io << \": \"\n"
    "      else\n"
    "        k.inspect(io); io << \" => \"\n"
    "      end\n"
    "      v.inspect(io)\n"
    "    end\n"
    "    io << '}'\n"
    "  end\n"
    "  def to_s(io : IO) : Nil\n"
    "    inspect(io)\n"
    "  end\n"
    "end\n\n"
    /* Ruby's Symbol#inspect prints a bare `:name` for an identifier, a
       variable-sigil name (`@x`, `@@x`, `$x`), a constant, a name with an
       optional trailing `?`/`!`/`=`, and every operator method name -- incl.
       the unary `+@`/`-@` and the backtick, which Crystal's own inspect quotes.
       Everything else (`:"a b"`, `:"1x"`, `:""`) is quoted-and-escaped exactly
       like a String, which is what `n.inspect` produces, so the shim only has
       to decide bare vs quoted and reuse String#inspect for the quotes. */
    "def sp_sym_bare?(s : String) : Bool\n"
    "  return false if s.empty?\n"
    "  ops = [\"+\", \"-\", \"*\", \"/\", \"%\", \"**\", \"==\", \"===\", \"!=\", \"=~\",\n"
    "         \"!~\", \"<\", \"<=\", \">\", \">=\", \"<=>\", \"<<\", \">>\", \"&\", \"|\", \"^\",\n"
    "         \"~\", \"!\", \"+@\", \"-@\", \"[]\", \"[]=\", \"`\"]\n"
    "  return true if ops.includes?(s)\n"
    "  body = s\n"
    "  if body.ends_with?('?') || body.ends_with?('!') || body.ends_with?('=')\n"
    "    body = body[0...-1]\n"
    "  end\n"
    "  return false if body.empty?\n"
    "  cs = body.chars\n"
    "  i = 0\n"
    "  if cs[0] == '@'\n"
    "    i = (cs.size > 1 && cs[1] == '@') ? 2 : 1\n"
    "  elsif cs[0] == '$'\n"
    "    i = 1\n"
    "  end\n"
    "  return false if i >= cs.size\n"
    "  c0 = cs[i]\n"
    "  return false unless c0.ascii_letter? || c0 == '_' || c0.ord > 127\n"
    "  cs[(i + 1)..].each do |c|\n"
    "    return false unless c.ascii_letter? || c.ascii_number? || c == '_' || c.ord > 127\n"
    "  end\n"
    "  true\n"
    "end\n"
    "struct Symbol\n"
    "  def inspect(io : IO) : Nil\n"
    "    n = to_s\n"
    "    if sp_sym_bare?(n)\n"
    "      io << ':' << n\n"
    "    else\n"
    "      io << ':' << n.inspect\n"
    "    end\n"
    "  end\n"
    "end\n\n");
  /* CRuby renders a Regexp as `(?<on>[-]<off>:source)` from #to_s (and
     `"#{/re/}"`), in the flag order m,i,x with the enabled letters first, then
     `-`, then the disabled ones. Crystal prints `(?-imsx:...)` (its own flag set
     and order) and its slash-escaping differs. #inspect already matches
     (`/source/flags`), so only #to_s is replaced. #options answers the CRuby
     Integer bitmask (1=IGNORECASE, 2=EXTENDED, 4=MULTILINE) via ruby_options;
     the emitter rewrites `.options` to it, since Crystal's own `options` returns
     its Options enum and is used internally. */
  buf_puts(&b,
    "class Regex\n"
    "  def to_s(io : IO) : Nil\n"
    "    o = options\n"
    "    io << \"(?\"\n"
    "    io << 'm' if o.multiline?\n"
    "    io << 'i' if o.ignore_case?\n"
    "    io << 'x' if o.extended?\n"
    "    io << '-'\n"
    "    io << 'm' unless o.multiline?\n"
    "    io << 'i' unless o.ignore_case?\n"
    "    io << 'x' unless o.extended?\n"
    "    io << ':'\n"
    "    sp_regex_source(io)\n"
    "    io << ')'\n"
    "  end\n"
    "  def inspect(io : IO) : Nil\n"
    "    io << '/'\n"
    "    sp_regex_source(io)\n"
    "    io << '/'\n"
    "    o = options\n"
    "    io << 'm' if o.multiline?\n"
    "    io << 'i' if o.ignore_case?\n"
    "    io << 'x' if o.extended?\n"
    "  end\n"
    "  private def sp_regex_source(io : IO) : Nil\n"
    "    source.each_char do |c|\n"
    "      if c == '/'\n"
    "        io << '\\\\' << '/'\n"
    "      else\n"
    "        io << c\n"
    "      end\n"
    "    end\n"
    "  end\n"
    "  def ruby_options : Int32\n"
    "    o = options\n"
    "    (o.ignore_case? ? 1 : 0) | (o.extended? ? 2 : 0) | (o.multiline? ? 4 : 0)\n"
    "  end\n"
    "end\n\n");
  /* Ruby's `obj.class` renders the bare class name and Ruby's scalar names
     (Integer, Float, TrueClass, FalseClass); Crystal's `obj.class` carries the
     generic type arguments (Range(Int64, Int64)) and spells scalars Int64 /
     Float64 / Bool. This shim renders the CRuby name for p/puts/inspect and
     for `.name`. */
  buf_puts(&b,
    "class SpClassName\n"
    "  getter name : String\n"
    "  def initialize(@name : String)\n"
    "  end\n"
    "  def inspect(io : IO) : Nil\n"
    "    io << @name\n"
    "  end\n"
    "  def to_s(io : IO) : Nil\n"
    "    io << @name\n"
    "  end\n"
    "  def ==(other : SpClassName) : Bool\n"
    "    @name == other.@name\n"
    "  end\n"
    "end\n"
    "def sp_class_of(x) : SpClassName\n"
    "  SpClassName.new(sp_ruby_class_name(x))\n"
    "end\n"
    "def sp_ruby_class_name(x) : String\n"
    "  return x ? \"TrueClass\" : \"FalseClass\" if x.is_a?(Bool)\n"
    "  n = x.class.name\n"
    "  b = n.index('(')\n"
    "  n = n[0, b] if b\n"
    "  return \"Enumerator\" if n.includes?(\"Iterator\")\n"
    "  case n\n"
    "  when \"Int8\", \"Int16\", \"Int32\", \"Int64\", \"Int128\", \"UInt8\", \"UInt16\", \"UInt32\", \"UInt64\", \"UInt128\", \"BigInt\"\n"
    "    \"Integer\"\n"
    "  when \"Float32\", \"Float64\"\n"
    "    \"Float\"\n"
    "  when \"Nil\"\n"
    "    \"NilClass\"\n"
    "  when \"Regex::MatchData\"\n"
    "    \"MatchData\"\n"
    "  when \"IO::FileDescriptor\"\n"
    "    \"IO\"\n"
    "  when \"File::NotFoundError\"\n"
    "    \"Errno::ENOENT\"\n"
    "  when \"File::AlreadyExistsError\"\n"
    "    \"Errno::EEXIST\"\n"
    "  when \"File::AccessDeniedError\"\n"
    "    \"Errno::EACCES\"\n"
    "  when \"File::Error\"\n"
    "    \"IOError\"\n"
    "  when \"IO::Error\"\n"
    "    \"IOError\"\n"
    "  else\n"
    "    n\n"
    "  end\n"
    "end\n\n");
  /* Ruby's Math.lgamma answers [log|Gamma(x)|, sign]; Crystal's answers the log
     alone (and has no lgamma_r). The sign is +1 for x > 0, -1 for x < 0 in the
     interval floor(x) odd (the sign of Gamma flips each unit interval), and +1
     at the non-positive integer poles (CRuby's convention); -0.0 is -1. */
  buf_puts(&b,
    "def sp_lgamma_sign(x : Float64) : Int32\n"
    "  return -1 if x == 0 && (1.0 / x) < 0\n"
    "  return 1 if x >= 0\n"
    "  f = x.floor\n"
    "  return 1 if f == x\n"
    "  (f.to_i % 2 == 0) ? 1 : -1\n"
    "end\n\n");
  /* Ruby's Integer#round/ceil/floor/truncate(ndigits): n >= 0 is self, n < 0
     rounds to 10**(-n) with EXACT integer arithmetic (a float form loses
     precision above 2**53, and round-half is away from zero). */
  buf_puts(&b,
    "def sp_int_round(x : Int64, n : Int64) : Int64\n"
    "  return x if n >= 0\n"
    "  d = 10_i64 ** (-n)\n"
    "  s = x < 0 ? -1_i64 : 1_i64\n"
    "  ((x.abs + d // 2) // d) * d * s\n"
    "end\n"
    "def sp_int_ceil(x : Int64, n : Int64) : Int64\n"
    "  return x if n >= 0\n"
    "  d = 10_i64 ** (-n)\n"
    "  -((-x) // d) * d\n"
    "end\n"
    "def sp_int_floor(x : Int64, n : Int64) : Int64\n"
    "  return x if n >= 0\n"
    "  d = 10_i64 ** (-n)\n"
    "  (x // d) * d\n"
    "end\n"
    "def sp_int_truncate(x : Int64, n : Int64) : Int64\n"
    "  return x if n >= 0\n"
    "  d = 10_i64 ** (-n)\n"
    "  x.tdiv(d) * d\n"
    "end\n\n");
  /* Ruby's Float#ceil/floor/truncate(ndigits). Crystal has Float#round(n) (which
     handles negative n) but no digit-taking ceil/floor/truncate, so scale,
     round, and scale back. The result is Float64; the emitter appends .to_i when
     CRuby returns Integer (a literal ndigits <= 0). */
  buf_puts(&b,
    "def sp_flt_ceil(x : Float64, n : Int64) : Float64\n"
    "  if n >= 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).ceil / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    (x / f).ceil * f\n"
    "  end\n"
    "end\n"
    "def sp_flt_floor(x : Float64, n : Int64) : Float64\n"
    "  if n >= 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).floor / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    (x / f).floor * f\n"
    "  end\n"
    "end\n"
    "def sp_flt_truncate(x : Float64, n : Int64) : Float64\n"
    "  if n >= 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).to_i / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    (x / f).to_i * f\n"
    "  end\n"
    "end\n\n");
  /* CRuby's String#split, ported from the C backend's sp_str_split_*: a
     single-space (or nil) separator is whitespace (awk) mode -- leading
     whitespace stripped, runs collapsed; the limit drops trailing empties
     (nil/0), caps fields with the unsplit remainder last (positive), or keeps
     trailing empties (negative). Crystal's own split differs on all three. */
  buf_puts(&b,
    "def sp_ws_char?(c : Char) : Bool\n"
    "  c == ' ' || c == '\\t' || c == '\\n' || c == '\\r' || c == '\\f' || c == '\\v'\n"
    "end\n"
    "def sp_split_all(s : String, sep : String) : Array(String)\n"
    "  return [] of String if s.empty?\n"
    "  return s.chars.map(&.to_s) if sep.empty?\n"
    "  s.split(sep)\n"
    "end\n"
    "def sp_split_ws(s : String) : Array(String)\n"
    "  return [] of String if s.empty?\n"
    "  s.split\n"
    "end\n"
    "def sp_split_drop_trailing(s : String, sep : String) : Array(String)\n"
    "  return sp_split_ws(s) if sep == \" \"\n"
    "  a = sp_split_all(s, sep)\n"
    "  while !a.empty? && a.last.empty?\n"
    "    a.pop\n"
    "  end\n"
    "  a\n"
    "end\n"
    "def sp_split_ws_limit(s : String, n : Int32) : Array(String)\n"
    "  return sp_split_ws(s) if n == 0\n"
    "  a = [] of String\n"
    "  return a if s.empty?\n"
    "  return [s] if n == 1\n"
    "  cs = s.chars\n"
    "  i = 0\n"
    "  while i < cs.size && sp_ws_char?(cs[i])\n"
    "    i += 1\n"
    "  end\n"
    "  if i >= cs.size\n"
    "    a << \"\"\n"
    "    return a\n"
    "  end\n"
    "  k = 0\n"
    "  while i < cs.size\n"
    "    start = i\n"
    "    while i < cs.size && !sp_ws_char?(cs[i])\n"
    "      i += 1\n"
    "    end\n"
    "    a << cs[start...i].join\n"
    "    k += 1\n"
    "    sep_start = i\n"
    "    while i < cs.size && sp_ws_char?(cs[i])\n"
    "      i += 1\n"
    "    end\n"
    "    if i >= cs.size\n"
    "      a << \"\" if i > sep_start && (n < 0 || (n > 0 && k < n))\n"
    "      break\n"
    "    end\n"
    "    if n > 0 && k == n - 1\n"
    "      a << cs[i..].join\n"
    "      break\n"
    "    end\n"
    "  end\n"
    "  a\n"
    "end\n"
    "def sp_ruby_split(s : String, sep : String?, limit : Int64? = nil) : Array(String)\n"
    "  if sep.nil? || sep == \" \"\n"
    "    return limit.nil? ? sp_split_ws(s) : sp_split_ws_limit(s, limit.to_i32)\n"
    "  end\n"
    "  if limit.nil? || limit == 0\n"
    "    sp_split_drop_trailing(s, sep)\n"
    "  elsif limit < 0\n"
    "    sp_split_all(s, sep)\n"
    "  else\n"
    "    s.split(sep, limit.to_i32)\n"
    "  end\n"
    "end\n\n");

  int top_body = c->scopes[0].body;
  const int *tstmts = NULL; int tn = 0;
  if (top_body >= 0 && nt_kind(nt, top_body) == NK_StatementsNode)
    tstmts = nt_arr(nt, top_body, "body", &tn);

  /* A top-level `include Math` makes Math's module functions and constants
     visible as bare names. Crystal has no such mixin, so record the marker and
     map the bare forms to Math.<fn> / Math::PI / Math::E. */
  if (top_body >= 0 && nt_kind(nt, top_body) == NK_StatementsNode) {
    int sn = 0; const int *sb = nt_arr(nt, top_body, "body", &sn);
    for (int i = 0; i < sn; i++) {
      if (nt_kind(nt, sb[i]) != NK_CallNode) continue;
      const char *cn = nt_str(nt, sb[i], "name");
      if (!cn || !sp_streq(cn, "include") || nt_ref(nt, sb[i], "receiver") >= 0) continue;
      int an = 0; const int *av = call_args(nt, sb[i], &an);
      if (an != 1 || !av) continue;
      if (nt_kind(nt, av[0]) == NK_ConstantReadNode &&
          sp_streq(nt_str(nt, av[0], "name") ? nt_str(nt, av[0], "name") : "", "Math"))
        g.includes_math = 1;
    }
  }

  /* The pin-flow pre-pass must run before ANY declaration body is emitted: a
     call site whose argument is a bare empty literal pins that callee's
     parameter, and the def's pushes onto the parameter box in response. */
  g.parent = an_parent_map(nt);
  cr_scan_pin_flow(&g);
  cr_scan_gap_arrays(&g);
  cr_scan_spstr_params(&g);
  cr_scan_nilable_params(&g);

  /* Pass 1: declarations (classes, modules and top-level defs), so they are
     available to the executable statements that follow -- matching Ruby, where a
     def/class/module is visible throughout regardless of its position. */
  if (tstmts) {
    for (int k = 0; k < tn; k++) {
      NodeKind kk = nt_kind(nt, tstmts[k]);
      if (kk == NK_ClassNode || kk == NK_ModuleNode) {
        const char *nm = NULL;
        int cp = nt_ref(nt, tstmts[k], "constant_path");
        if (cp >= 0) nm = nt_str(nt, cp, "name");
        int ci = nm ? comp_class_index(c, nm) : -1;
        if (ci >= 0) {
          cr_emit_class(&g, &c->classes[ci], &b, kk == NK_ModuleNode, 0, tstmts[k]);
          cr_emit_sp_box_overload(&c->classes[ci], &b, kk == NK_ModuleNode);
          cr_emit_sp_box_send_overload(c, &c->classes[ci], &b, kk == NK_ModuleNode);
          if (c->classes[ci].name && sp_streq(c->classes[ci].name, "String"))
            cr_emit_spstr_string_reopen(&g, ci, &b);
        }
      } else if (kk == NK_DefNode) {
        Scope *s = cr_scope_for_def(c, tstmts[k]);
        if (s) cr_emit_method(&g, s, &b);
      } else if (kk == NK_ConstantWriteNode) {
        int sci = cr_struct_def_ci(c, tstmts[k]);
        if (sci >= 0) {
          cr_emit_class(&g, &c->classes[sci], &b, 0, 0, -1);
          cr_emit_sp_box_overload(&c->classes[sci], &b, 0);
          cr_emit_sp_box_send_overload(c, &c->classes[sci], &b, 0);
        }
      }
    }
  }

  /* Pass 2: executable top-level statements, in source order. */
  ScopeMark saved = cr_push_scope(&g);
  cr_scan_nil_uses(&g, top_body, &g.nil_uses, 0);
  if (tstmts) {
    for (int k = 0; k < tn; k++) {
      NodeKind kk = nt_kind(nt, tstmts[k]);
      if (kk == NK_ClassNode || kk == NK_ModuleNode || kk == NK_DefNode) continue;
      /* A top-level `include Math` is a marker (see the pre-scan); Crystal has
         no top-level mixin, and the bare calls are mapped at their sites. */
      if (kk == NK_CallNode && g.includes_math) {
        const char *incn = nt_str(nt, tstmts[k], "name");
        if (incn && sp_streq(incn, "include") &&
            nt_ref(nt, tstmts[k], "receiver") < 0) {
          int ian = 0; const int *iav = call_args(nt, tstmts[k], &ian);
          if (ian == 1 && iav && nt_kind(nt, iav[0]) == NK_ConstantReadNode &&
              sp_streq(nt_str(nt, iav[0], "name") ? nt_str(nt, iav[0], "name") : "", "Math"))
            continue;
        }
      }
      if (cr_struct_def_ci(c, tstmts[k]) >= 0) continue;   /* emitted as a class in Pass 1 */
      cr_emit_stmt(&g, tstmts[k], &b, 0);
    }
  }
  cr_pop_scope(&g, saved);

  /* The lazy step form (block or a local later `.next`ed): Crystal's Range
     iterators match Ruby's Enumerator for endless ranges, float steps, `next`
     and `break`. Appended only when used. */
  if (g.uses_step_iter) buf_puts(&b,
    "def sp_step1_i(x : Range, a)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if a == 0\n"
    "  x.step(a)\n"
    "end\n"
    "def sp_step1_i(x : Int, a)\n"
    "  (x..a).step(1)\n"
    "end\n"
    "def sp_step1_i(x : Float, a)\n"
    "  (x..a).step(1)\n"
    "end\n"
    "def sp_step1_i(x, a)\n"
    "  raise NoMethodError.new(\"undefined method 'step' for an instance of #{x.class}\")\n"
    "end\n"
    "def sp_step2_i(x : Int, limit, by)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if by == 0\n"
    "  (x..limit).step(by)\n"
    "end\n"
    "def sp_step2_i(x : Float, limit, by)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if by == 0\n"
    "  (x..limit.to_f).step(by)\n"
    "end\n"
    "def sp_step2_i(x, limit, by)\n"
    "  raise NoMethodError.new(\"undefined method 'step' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* `+` on a poly/union receiver. Appended only when used. */
  if (g.uses_add_any && !g.uses_str_plus) buf_puts(&b,
    "class TypeError < Exception\n"
    "end\n");
  /* `+` on a poly/union receiver. Appended only when used. */
  if (g.uses_add_any) buf_puts(&b,
    "def sp_add_any(x : Int, y : Int) : Int64\n"
    "  x.to_i64 + y.to_i64\n"
    "end\n"
    "def sp_add_any(x : Float, y : Int) : Float64\n"
    "  x + y.to_f\n"
    "end\n"
    "def sp_add_any(x : Int, y : Float) : Float64\n"
    "  x.to_f + y\n"
    "end\n"
    "def sp_add_any(x : Float, y : Float) : Float64\n"
    "  x + y\n"
    "end\n"
    "def sp_add_any(x : String, y : String) : String\n"
    "  x + y\n"
    "end\n"
    "def sp_add_any(x : SpStr, y : String) : String\n"
    "  x.to_s + y\n"
    "end\n"
    "def sp_add_any(x, y)\n"
    "  raise TypeError.new(\"no implicit conversion of #{y.class} into #{x.class}\")\n"
    "end\n"
    /* Ruby's `sum` starts at Integer 0 and adds each value; with a BOXED
       accumulator (the block-sum fold) both operands are SpValues. Ruby's
       message names `true`/`false`/`nil`/a Symbol by inspect and everything
       else by class. */
    "def sp_coerce_name(v : SpValue) : String\n"
    "  r = v.raw\n"
    "  return (r ? \"true\" : \"false\") if r.is_a?(Bool)\n"
    "  return \"nil\" if r.nil?\n"
    "  return \":#{r}\" if r.is_a?(Symbol)\n"
    "  sp_ruby_class_name(r)\n"
    "end\n"
    "def sp_add_any(x : SpValue, y : SpValue) : SpValue\n"
    "  a = x.raw\n"
    "  b = y.raw\n"
    "  if a.is_a?(Int)\n"
    "    return sp_box(a.to_i64 + b.to_i64) if b.is_a?(Int)\n"
    "    return sp_box(a.to_f + b) if b.is_a?(Float)\n"
    "    raise TypeError.new(\"#{sp_coerce_name(y)} can't be coerced into Integer\")\n"
    "  elsif a.is_a?(Float)\n"
    "    return sp_box(a + b.to_f) if b.is_a?(Int)\n"
    "    return sp_box(a + b) if b.is_a?(Float)\n"
    "    raise TypeError.new(\"#{sp_coerce_name(y)} can't be coerced into Float\")\n"
    "  elsif a.is_a?(String)\n"
    "    return sp_box(a + b) if b.is_a?(String)\n"
    "    raise TypeError.new(\"no implicit conversion of #{sp_coerce_name(y)} into String\")\n"
    "  else\n"
    "    raise TypeError.new(\"#{sp_coerce_name(y)} can't be coerced into #{sp_coerce_name(x)}\")\n"
    "  end\n"
    "end\n\n");

  /* size/length on a union-emitted local. Appended only when used. */
  if (g.uses_len_any) buf_puts(&b,
    "def sp_len_any(x : String, name : String) : Int64\n"
    "  x.size.to_i64\n"
    "end\n"
    "def sp_len_any(x : SpStr, name : String) : Int64\n"
    "  x.size.to_i64\n"
    "end\n"
    "def sp_len_any(x : Array, name : String) : Int64\n"
    "  x.size.to_i64\n"
    "end\n"
    "def sp_len_any(x : Hash, name : String) : Int64\n"
    "  x.size.to_i64\n"
    "end\n"
    "def sp_len_any(x : Int, name : String) : Int64\n"
    "  name == \"size\" ? 8_i64 : raise NoMethodError.new(\"undefined method '#{name}' for an instance of Int64\")\n"
    "end\n"
    "def sp_len_any(x, name : String) : Int64\n"
    "  raise NoMethodError.new(\"undefined method '#{name}' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* A user class's own `nil?`. Crystal forbids redefining the pseudo-method, so
     the definition is emitted as sp_nil_pred_user and each call dispatches
     here: NilClass answers true, a class that owns the name answers its own
     method, and everything else answers Ruby's Object#nil? (false). Crystal
     resolves a union receiver across these overloads, so `x : A | Nil` reaches
     the A arm for an instance and the Nil arm for nil. */
  if (g.uses_nil_pred) {
    int npc[64];
    int npn = cr_nil_pred_classes(&g, npc, 64);
    buf_puts(&b,
      "def sp_nil_pred(x : Nil) : Bool\n"
      "  true\n"
      "end\n"
      "def sp_nil_pred(x) : Bool\n"
      "  false\n"
      "end\n");
    for (int i = 0; i < npn; i++) {
      char cn[256];
      cr_class_type_name(c->classes[npc[i]].name, 0, cn, sizeof cn);
      buf_printf(&b, "def sp_nil_pred(x : %s) : Bool\n  x.sp_nil_pred_user()\nend\n", cn);
    }
    buf_puts(&b, "\n");
  }

  /* chars on a poly/union receiver. Appended only when used. */
  if (g.uses_chars_any) buf_puts(&b,
    "def sp_chars_any(x : String) : Array(String)\n"
    "  x.chars.map(&.to_s)\n"
    "end\n"
    "def sp_chars_any(x : SpStr) : Array(String)\n"
    "  x.to_s.chars.map(&.to_s)\n"
    "end\n"
    "def sp_chars_any(x)\n"
    "  raise NoMethodError.new(\"undefined method 'chars' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* each_byte/each_codepoint on a poly/union receiver. Appended only when used. */
  if (g.uses_each_byte) buf_puts(&b,
    "def sp_each_byte(x : String) : Array(Int64)\n"
    "  x.bytes.map(&.to_i64)\n"
    "end\n"
    "def sp_each_byte(x)\n"
    "  raise NoMethodError.new(\"undefined method 'each_byte' for an instance of #{x.class}\")\n"
    "end\n"
    "def sp_each_codepoint(x : String) : Array(Int64)\n"
    "  x.codepoints.to_a.map(&.to_i64)\n"
    "end\n"
    "def sp_each_codepoint(x)\n"
    "  raise NoMethodError.new(\"undefined method 'each_codepoint' for an instance of #{x.class}\")\n"
    "end\n"
    "def sp_each_char(x : String) : Array(String)\n"
    "  x.chars.map(&.to_s)\n"
    "end\n"
    "def sp_each_char(x)\n"
    "  raise NoMethodError.new(\"undefined method 'each_char' for an instance of #{x.class}\")\n"
    "end\n"
    "def sp_each_line(x : String) : Array(String)\n"
    "  x.lines(chomp: false)\n"
    "end\n"
    "def sp_each_line(x)\n"
    "  raise NoMethodError.new(\"undefined method 'each_line' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* A case-mapping call with arguments on a poly/union receiver. Appended only
     when used. */
  if (g.uses_case_op) {
    buf_puts(&b,
    "def sp_case_op0(x : String, name : String) : String\n"
    "  case name\n"
    "  when \"upcase\" then x.upcase\n"
    "  when \"downcase\" then x.downcase\n"
    "  when \"capitalize\" then x.capitalize\n"
    "  when \"swapcase\" then x.chars.map { |c| c.uppercase? ? c.downcase : c.upcase }.join\n"
    "  else raise NoMethodError.new(\"undefined method '#{name}' for an instance of String\")\n"
    "  end\n"
    "end\n"
    "def sp_case_op0(x : SpStr, name : String) : String\n"
    "  sp_case_op0(x.to_s, name)\n"
    "end\n");
    /* A user class that defines one of these names must keep it: the generic
       fallback below raises for every non-String receiver, so the class answers
       through its own overload. Crystal monomorphizes an unannotated parameter
       per call site, so even a union receiver reaches this overload with its
       concrete class. Only names the class itself defines get an arm; anything
       else raises exactly as the String arm's miss does. */
    for (int ci2 = 0; ci2 < g.c->nclasses; ci2++) {
      ClassInfo *cl = &g.c->classes[ci2];
      if (!cl->name || comp_class_is_module(g.c, cl)) continue;
      int has[4] = { 0, 0, 0, 0 };
      for (int si = 1; si < g.c->nscopes; si++) {
        Scope *sc = &g.c->scopes[si];
        if (sc->class_id != ci2 || !sc->name || sc->def_node < 0 || sc->is_cmethod) continue;
        if (sp_streq(sc->name, "upcase")) has[0] = 1;
        else if (sp_streq(sc->name, "downcase")) has[1] = 1;
        else if (sp_streq(sc->name, "capitalize")) has[2] = 1;
        else if (sp_streq(sc->name, "swapcase")) has[3] = 1;
      }
      if (!(has[0] | has[1] | has[2] | has[3])) continue;
      char cname[256];
      if (!cr_emitted_class_name(g.c, ci2, cname, sizeof cname) || !cname[0]) continue;
      buf_printf(&b, "def sp_case_op0(x : %s, name : String) : String\n  case name\n", cname);
      if (has[0]) buf_puts(&b, "  when \"upcase\" then x.upcase\n");
      if (has[1]) buf_puts(&b, "  when \"downcase\" then x.downcase\n");
      if (has[2]) buf_puts(&b, "  when \"capitalize\" then x.capitalize\n");
      if (has[3]) buf_puts(&b, "  when \"swapcase\" then x.swapcase\n");
      buf_printf(&b, "  else raise NoMethodError.new(\"undefined method '#{name}' for an instance of %s\")\n  end\nend\n", cname);
    }
    buf_puts(&b,
    "def sp_case_op0(x, name : String)\n"
    "  raise NoMethodError.new(\"undefined method '#{name}' for an instance of #{x.class}\")\n"
    "end\n");
  }
  if (g.uses_case_op) buf_puts(&b,
    "def sp_case_op(x : String, name : String, *opts)\n"
    "  raise ArgumentError.new(\"invalid option\")\n"
    "end\n"
    "def sp_case_op(x : Symbol, name : String, *opts)\n"
    "  raise ArgumentError.new(\"invalid option\")\n"
    "end\n"
    "def sp_case_op(x, name : String, *opts)\n"
    "  raise NoMethodError.new(\"undefined method '#{name}' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* to_i(base) on a poly/union receiver. Appended only when used. */
  if (g.uses_to_i_base) buf_puts(&b,
    "def sp_to_i_base(x : String, base)\n"
    "  sp_to_i_arg(x, base)\n"
    "end\n"
    "def sp_to_i_base(x : SpStr, base)\n"
    "  sp_to_i_arg(x.to_s, base)\n"
    "end\n"
    "def sp_to_i_base(x, base)\n"
    "  raise ArgumentError.new(\"wrong number of arguments (given 1, expected 0)\")\n"
    "end\n\n");
  if (g.uses_to_i_any) buf_puts(&b,
    "def sp_to_i_any(x : String) : Int64\n"
    "  x.to_i64(strict: false) { 0_i64 }\n"
    "end\n"
    "def sp_to_i_any(x : SpStr) : Int64\n"
    "  x.to_s.to_i64(strict: false) { 0_i64 }\n"
    "end\n"
    "def sp_to_i_any(x : Int) : Int64\n"
    "  x.to_i64\n"
    "end\n"
    "def sp_to_i_any(x : Float) : Int64\n"
    "  x.to_i64\n"
    "end\n"
    "def sp_to_i_any(x)\n"
    "  raise NoMethodError.new(\"undefined method 'to_i' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* step on a poly/union receiver. Appended only when used. */
  if (g.uses_step || g.uses_step_iter || g.uses_to_i_any || g.uses_case_op ||
      g.uses_len_any || g.uses_no_method_error) buf_puts(&b,
    "class NoMethodError < Exception\n"
    "end\n");
  if (g.uses_step) buf_puts(&b,
    "def sp_step1(x : Range, a)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if a == 0\n"
    "  x.step(a).to_a\n"
    "end\n"
    "def sp_step1(x : Int, a)\n"
    "  (x..a).step(1).to_a\n"
    "end\n"
    "def sp_step1(x : Float, a)\n"
    "  (x..a).step(1).to_a\n"
    "end\n"
    "def sp_step1(x, a)\n"
    "  raise NoMethodError.new(\"undefined method 'step' for an instance of #{x.class}\")\n"
    "end\n"
    "def sp_step2(x : Int, limit, by)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if by == 0\n"
    "  (x..limit).step(by).to_a\n"
    "end\n"
    "def sp_step2(x : Float, limit, by)\n"
    "  raise ArgumentError.new(\"step can't be 0\") if by == 0\n"
    "  (x..limit.to_f).step(by).to_a\n"
    "end\n"
    "def sp_step2(x, limit, by)\n"
    "  raise NoMethodError.new(\"undefined method 'step' for an instance of #{x.class}\")\n"
    "end\n\n");

  /* Ruby's KeyError#key (and its "key not found" message) for a one-argument
     Hash#fetch/ENV.fetch miss. Appended only when used. */
  if (g.uses_key_error_key) buf_puts(&b,
    "class KeyError\n"
    "  property sp_key : String | Int64 | Float64 | Symbol | Bool | Nil = nil\n"
    "  def key; sp_key; end\n"
    "end\n"
    "def sp_hash_fetch(h : Hash(K, V), k : K) : V forall K, V\n"
    "  h.fetch(k) do\n"
    "    e = KeyError.new(\"key not found: #{k.inspect}\")\n"
    "    e.sp_key = k\n"
    "    raise e\n"
    "  end\n"
    "end\n"
    "def sp_hash_fetch(h : Hash(SpValue, SpValue), k : K) : SpValue forall K\n"
    "  h.fetch(sp_box(k)) do\n"
    "    e = KeyError.new(\"key not found: #{k.inspect}\")\n"
    "    e.sp_key = k\n"
    "    raise e\n"
    "  end\n"
    "end\n"
    "def sp_env_fetch(k : String) : String\n"
    "  ENV.fetch(k) do\n"
    "    e = KeyError.new(\"key not found: #{k.inspect}\")\n"
    "    e.sp_key = k\n"
    "    raise e\n"
    "  end\n"
    "end\n\n");

  /* A String `+=` whose operand is not statically a String (see
     NK_LocalVariableOperatorWriteNode). Appended only when used. */
  if (g.uses_str_plus) buf_puts(&b,
    "class TypeError < Exception\n"
    "end\n"
    "def sp_str_plus(a : String, v) : String\n"
    "  case v\n"
    "  when String then a + v\n"
    "  when SpStr then a + v.to_s\n"
    "  when Nil then raise TypeError.new(\"no implicit conversion of nil into String\")\n"
    "  when Int then raise TypeError.new(\"no implicit conversion of Integer into String\")\n"
    "  when Float then raise TypeError.new(\"no implicit conversion of Float into String\")\n"
    "  when Symbol then raise TypeError.new(\"no implicit conversion of Symbol into String\")\n"
    "  when Bool then raise TypeError.new(\"no implicit conversion of #{v} into String\")\n"
    "  else raise TypeError.new(\"no implicit conversion of #{v.class} into String\")\n"
    "  end\n"
    "end\n"
    "def sp_str_plus(a : SpStr, v) : String\n"
    "  sp_str_plus(a.to_s, v)\n"
    "end\n\n");

  /* A multiple assignment from a non-literal value (see the MultiWriteNode
     arm). Ruby destructures an Array and treats anything else as one scalar;
     this pair keeps both answers, with `[i]?` nil-fill for an Array. The RHS is
     often an `if`/`case` whose branches are array literals of DIFFERENT element
     types; Crystal then types it as a union of array types, which matches
     neither generic overload, so the scalar fallback answered nil for every
     index but 0 (test ewi_map_next_boxed_value lost its whole tuple). An
     Indexable is still an Array at run time; String/Hash/Range are not
     Indexable in Crystal, so Ruby's "anything else is one scalar" half is
     unchanged (probed). */
  if (g.uses_masgn_at) buf_puts(&b,
    "def sp_masgn_at(x : Tuple(*T), i : Int32) forall T\n"
    "  x[i]?\n"
    "end\n"
    "def sp_masgn_at(x : Array(T), i : Int32) : T? forall T\n"
    "  x[i]?\n"
    "end\n"
    "def sp_masgn_at(x, i : Int32)\n"
    "  return x[i]? if x.is_a?(Indexable)\n"
    "  i == 0 ? x : nil\n"
    "end\n\n");

  /* A call-bound array widened for nil holes (see cr_scan_gap_arrays).
     Appended only when used. */
  if (g.uses_nilable) buf_puts(&b,
    "def sp_nilable(a : Array(T)) : Array(T?) forall T\n"
    "  a.map { |x| x.as(T?) }\n"
    "end\n\n");

  /* A nil-gap array store fills Ruby's holes (see cr_scan_gap_arrays).
     Appended only when used. */
  if (g.uses_arr_gap) buf_puts(&b,
    "def sp_arr_gap_store(a : Array(T?), i : Int64, v : T?) : T? forall T\n"
    "  len = a.size\n"
    "  j = i < 0 ? len + i : i\n"
    "  if j < 0\n"
    "    raise IndexError.new(\"index #{i} too small for array; minimum: #{len > 0 ? -len : 0}\")\n"
    "  end\n"
    "  if j >= len\n"
    "    k = len\n"
    "    while k < j\n"
    "      a << nil\n"
    "      k += 1\n"
    "    end\n"
    "    a << v\n"
    "  else\n"
    "    a[j] = v\n"
    "  end\n"
    "  v\n"
    "end\n\n");

  /* A negative-literal concrete-array store checks Ruby's lower bound first
     (see the [] = arm). Appended only when used. */
  if (g.uses_idx_check) buf_puts(&b,
    "def sp_arr_idx_check(a : Array(T), i : Int) : Nil forall T\n"
    "  if i < 0 && i < -a.size\n"
    "    raise IndexError.new(\"index #{i} too small for array; minimum: #{a.size > 0 ? -a.size : 0}\")\n"
    "  end\n"
    "end\n\n");

  /* Kernel#at_exit answers the registered Proc (see cr_emit_call_special).
     Appended only when used. */
  if (g.uses_at_exit_proc) buf_puts(&b,
    "def sp_at_exit_register(&block : -> T) : Proc(T) forall T\n"
    "  at_exit { block.call; nil }\n"
    "  block\n"
    "end\n\n");

  /* Array#to_h with Ruby's element validation (see cr_emit_call_special).
     Appended only when used. */
  /* Ruby's TypeError has no Crystal counterpart; define it once for whichever
     helper raises it. */
  if (g.uses_range_error)
    buf_puts(&b, "class RangeError < Exception\nend\n\n");
  /* Ruby's bare Integer#chr answers ONE BINARY BYTE for 0..255 (200.chr is
     "\xC8", one byte in ASCII-8BIT) and raises RangeError outside the range.
     Crystal's Int#chr UTF-8-encodes the codepoint, so 128..255 would be two
     bytes and >255 would be a character instead of Ruby's raise. The byte form
     is exact: Crystal keeps invalid UTF-8 byte strings whose `size`, `byte_at`,
     `s[i, 1]?` and `bytesize` agree with CRuby's byte semantics (probed).
     Appended only for programs that emit a chr (post-body, where the flag is
     known). */
  if (g.uses_int_chr) buf_puts(&b,
    "def sp_int_chr_b(n : Int) : String\n"
    "  raise RangeError.new(\"#{n} out of char range\") if n < 0 || n > 255\n"
    "  String.new(Bytes[n.to_u8])\n"
    "end\n\n");
  if (g.uses_range_error && !g.uses_to_h && !g.uses_class_render_type_error &&
      !g.uses_file_join && !g.uses_hash_sum)
    buf_puts(&b, "class TypeError < Exception\nend\n\n");
  if (g.uses_to_h || g.uses_class_render_type_error || g.uses_file_join ||
      g.uses_hash_sum || g.uses_arr_fill || g.uses_math_f ||
      g.uses_values_at || g.uses_reduce_op) buf_puts(&b,
    "class TypeError < Exception\n"
    "end\n\n");
  if (g.uses_class_render_name_error) buf_puts(&b,
    "class NameError < Exception\n"
    "end\n\n");
  if (g.uses_to_h) buf_puts(&b,
    "def sp_to_h_class(e) : String\n"
    "  case e\n"
    "  when Int    then \"Integer\"\n"
    "  when Float  then \"Float\"\n"
    "  when String then \"String\"\n"
    "  when Symbol then \"Symbol\"\n"
    "  when Nil    then \"NilClass\"\n"
    "  when Bool   then e ? \"TrueClass\" : \"FalseClass\"\n"
    "  else e.class.name\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_to_h(a : Array) : Hash(SpValue, SpValue)\n"
    "  h = Hash(SpValue, SpValue).new\n"
    "  i = 0\n"
    "  a.each do |e|\n"
    "    if e.is_a?(Array)\n"
    "      if e.size != 2\n"
    "        raise ArgumentError.new(\"wrong array length at #{i} (expected 2, was #{e.size})\")\n"
    "      end\n"
    "      h[sp_box(e[0])] = sp_box(e[1])\n"
    "    else\n"
    "      raise TypeError.new(\"wrong element type #{sp_to_h_class(e)} at #{i} (expected array)\")\n"
    "    end\n"
    "    i += 1\n"
    "  end\n"
    "  h\n"
    "end\n"
    "\n"
    "def sp_to_h(x : SpValue) : SpValue\n"
    "  raw = x.raw\n"
    "  if raw.is_a?(Array)\n"
    "    sp_box(sp_to_h(raw))\n"
    "  elsif raw.is_a?(SpBox)\n"
    "    sp_box(raw.val.to_h)\n"
    "  else\n"
    "    raise TypeError.new(\"wrong element type #{sp_to_h_class(raw)} (expected array)\")\n"
    "  end\n"
    "end\n\n");

  /* Ruby's Float Range#bsearch (see cr_emit_call_special). Appended only when
     used. */
  if (g.uses_bsearch_float) buf_puts(&b,
    "def sp_double_bits(d : Float64) : Int64\n"
    "  bits = d.abs.unsafe_as(Int64)\n"
    "  d < 0 ? -bits : bits\n"
    "end\n"
    "\n"
    "def sp_bits_double(i : Int64) : Float64\n"
    "  if i < 0\n"
    "    -((-i).unsafe_as(Float64))\n"
    "  else\n"
    "    i.unsafe_as(Float64)\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_bsearch_float(lo : Float64, hi : Float64, excl : Bool,\n"
    "                     &block : Float64 -> T) : Float64? forall T\n"
    "  low = sp_double_bits(lo)\n"
    "  high = sp_double_bits(hi)\n"
    "  high += 1 unless excl\n"
    "  low -= 1\n"
    "  satisfied : Float64? = nil\n"
    "  while low + 1 < high\n"
    "    mid = ((high < 0) == (low < 0)) ? low + (high - low) // 2 : (low + high) // 2\n"
    "    val = sp_bits_double(mid)\n"
    "    v = block.call(val)\n"
    "    smaller = false\n"
    "    case v\n"
    "    when Bool\n"
    "      if v\n"
    "        satisfied = val\n"
    "        smaller = true\n"
    "      end\n"
    "    when Nil\n"
    "    when Number\n"
    "      n = v.to_f\n"
    "      return val if n == 0\n"
    "      smaller = n < 0\n"
    "    else\n"
    "      raise ArgumentError.new(\"wrong argument type (must be numeric, true, false or nil)\")\n"
    "    end\n"
    "    if smaller\n"
    "      high = mid\n"
    "    else\n"
    "      low = mid\n"
    "    end\n"
    "  end\n"
    "  satisfied\n"
    "end\n\n");

  /* A poly `.round(<=0)` dispatches on the runtime tag (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_round_neg) buf_puts(&b,
    "def sp_round_neg(x : Int64, n : Int64) : Int64\n"
    "  sp_int_round(x, n)\n"
    "end\n"
    "\n"
    "def sp_round_neg(x : Float64, n : Int64) : Int64\n"
    "  x.round(n, mode: :ties_away).to_i64\n"
    "end\n"
    "\n"
    "def sp_round_neg(x : SpValue, n : Int64) : Int64\n"
    "  case v = x.raw\n"
    "  when Int64   then sp_int_round(v, n)\n"
    "  when Float64 then v.round(n, mode: :ties_away).to_i64\n"
    "  else raise ArgumentError.new(\"undefined method 'round'\")\n"
    "  end\n"
    "end\n\n");

  /* A Float rounding call with a runtime ndigits answers Integer when the
     value is <= 0 and Float when > 0, exactly like CRuby, so the helpers
     return a union. The scale is clamped because 10.0 ** 400 is Inf; Ruby
     leaves the value alone for a huge positive ndigits and answers 0 for a
     huge negative one. A nonzero ceil at a scale past Int64 is a Bignum in
     Ruby, which this backend cannot represent, so it raises rather than
     answering a wrong 0. Appended only when used. */
  if (g.uses_splice_count) buf_puts(&b,
    "def sp_splice_count(n : Int) : Int64\n"
    "  raise IndexError.new(\"negative length (#{n})\") if n < 0\n"
    "  n.to_i64\n"
    "end\n\n");
  if (g.uses_class_of_exc || g.uses_demangle_class) buf_puts(&b,
    "def sp_demangle_class_name(n : String) : String\n"
    "  return n unless n.includes?(\"__\")\n"
    "  parts = n.split(\"::\")\n"
    "  out = [] of String\n"
    "  parts.each_with_index do |seg, i|\n"
    "    if i > 0 && seg.starts_with?(parts[i - 1] + \"__\")\n"
    "      out << seg[(parts[i - 1].size + 2)..]\n"
    "    else\n"
    "      out << seg\n"
    "    end\n"
    "  end\n"
    "  out.join(\"::\")\n"
    "end\n\n");
  if (g.uses_class_of_exc) buf_puts(&b,
    "def sp_class_of_exc(x) : SpClassName\n"
    "  n = sp_demangle_class_name(sp_ruby_class_name(x))\n"
    "  SpClassName.new(n == \"DivisionByZeroError\" ? \"ZeroDivisionError\" : n)\n"
    "end\n\n");
  if (g.uses_flt_mod) buf_puts(&b,
    "def sp_flt_mod(x : Float64, y : Float64) : Float64\n"
    "  if y.infinite? && x.finite?\n"
    "    return x if x == 0.0 || ((y < 0) == (x < 0))\n"
    "    return y\n"
    "  end\n"
    "  m = x % y\n"
    "  m == 0.0 ? ((1.0 / x) < 0 ? -0.0 : 0.0) : m\n"
    "end\n\n");
  if (g.uses_flt_nd) buf_puts(&b,
    "def sp_flt_nd_round(x : Float64, n : Int64) : Float64 | Int64\n"
    "  return x if n > 308\n"
    "  return 0_i64 if n < -308\n"
    "  return x.round(n, mode: :ties_away).to_i64 if n <= 0\n"
    "  x.round(n, mode: :ties_away)\n"
    "end\n"
    "def sp_flt_nd_ceil(x : Float64, n : Int64) : Float64 | Int64\n"
    "  return x if n > 308\n"
    "  if n < -308\n"
    "    return 0_i64 if x <= 0\n"
    "    raise OverflowError.new(\"Float#ceil result exceeds 64 bits\")\n"
    "  end\n"
    "  if n > 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).ceil / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    ((x / f).ceil * f).to_i64\n"
    "  end\n"
    "end\n"
    "def sp_flt_nd_floor(x : Float64, n : Int64) : Float64 | Int64\n"
    "  return x if n > 308\n"
    "  return 0_i64 if n < -308\n"
    "  if n > 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).floor / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    ((x / f).floor * f).to_i64\n"
    "  end\n"
    "end\n"
    "def sp_flt_nd_truncate(x : Float64, n : Int64) : Float64 | Int64\n"
    "  return x if n > 308\n"
    "  return 0_i64 if n < -308\n"
    "  if n > 0\n"
    "    f = 10.0 ** n\n"
    "    (x * f).trunc / f\n"
    "  else\n"
    "    f = 10.0 ** (-n)\n"
    "    ((x / f).trunc * f).to_i64\n"
    "  end\n"
    "end\n\n");

  /* A negative MatchData index reaches capture groups only (see the index
     arm). Appended only when used. */
  if (g.uses_md_neg) buf_puts(&b,
    "def sp_matchdata_neg(m : Regex::MatchData, i : Int64) : String?\n"
    "  return nil if i < -(m.size - 1)\n"
    "  m[i]?\n"
    "end\n\n");

  /* Kernel#puts on an Array flattens (see cr_emit_call_special). Appended only
     when used. */
  if (g.uses_puts_array) buf_puts(&b,
    "def sp_puts(a : Array) : Nil\n"
    "  a.each do |e|\n"
    "    if e.is_a?(Array)\n"
    "      sp_puts(e)\n"
    "    elsif e.nil?\n"
    "      puts\n"
    "    else\n"
    "      puts e\n"
    "    end\n"
    "  end\n"
    "end\n\n");

  /* Range#min(n)/max(n) (see cr_emit_call_special). */
  if (g.uses_range_minmax) buf_puts(&b,
    "def sp_range_min_n(r : Range, n : Int) : Array\n"
    "  b = r.begin\n"
    "  raise RangeError.new(\"cannot get the minimum of beginless range\") if b.nil?\n"
    "  raise TypeError.new(\"can't iterate from Float\") if b.is_a?(Float)\n"
    "  r.first(n)\n"
    "end\n"
    "def sp_range_min_n(r : Range(Float64, Float64), n : Int) : Array(Int64)\n"
    "  raise TypeError.new(\"can't iterate from Float\")\n"
    "end\n"
    "def sp_range_max_n(r : Range(Float64, Float64), n : Int) : Array(Int64)\n"
    "  raise TypeError.new(\"can't iterate from Float\")\n"
    "end\n"
    "def sp_range_min_n(r : Range(Int64, Float64), n : Int) : Array(Int64)\n"
    "  b = r.begin.to_i64\n"
    "  out = Array(Int64).new\n"
    "  i = 0_i64\n"
    "  while i < n\n"
    "    out << (b + i)\n"
    "    i += 1\n"
    "  end\n"
    "  out\n"
    "end\n"
    "def sp_range_max_n(r : Range, n : Int) : Array\n"
    "  e = r.end\n"
    "  raise RangeError.new(\"cannot get the maximum of endless range\") if e.nil?\n"
    "  raise TypeError.new(\"can't iterate from Float\") if e.is_a?(Float) && r.begin.is_a?(Float)\n"
    "  r.to_a.last(n).reverse\n"
    "end\n"
    "def sp_range_max_n(r : Range(Nil, Int), n : Int) : Array(Int64)\n"
    "  e = r.end.not_nil!.to_i64\n"
    "  out = Array(Int64).new\n"
    "  i = 0_i64\n"
    "  while i < n\n"
    "    out << (e - i)\n"
    "    i += 1\n"
    "  end\n"
    "  out\n"
    "end\n\n");

  /* Range#bsearch over an Integer range (see cr_emit_call_special). */
  if (g.uses_bsearch_range) buf_puts(&b,
    "def sp_bsearch_range(lo, hi, excl) : Int64?\n"
    "  l : Int128 = lo.nil? ? Int64::MIN.to_i128 : lo.to_i64.to_i128\n"
    "  h : Int128 = hi.nil? ? Int64::MAX.to_i128 : hi.to_i64.to_i128\n"
    "  h -= 1 if excl && !hi.nil?\n"
    "  top = h\n"
    "  return nil if l > h\n"
    "  mode = 0\n"
    "  while l <= h\n"
    "    mid = (l + h) // 2\n"
    "    v = yield mid.to_i64\n"
    "    mode = v.is_a?(Int) ? 2 : 1 if mode == 0\n"
    "    if mode == 1\n"
    "      if v == true\n"
    "        h = mid - 1\n"
    "      else\n"
    "        l = mid + 1\n"
    "      end\n"
    "    else\n"
    "      return nil unless v.is_a?(Int)   # a nil answer stops the search\n"
    "      iv = v\n"
    "      return mid.to_i64 if iv == 0\n"
    "      if iv < 0\n"
    "        h = mid - 1\n"
    "      else\n"
    "        l = mid + 1\n"
    "      end\n"
    "    end\n"
    "  end\n"
    "  return nil if mode != 1\n"
    "  return nil if l > top\n"
    "  l.to_i64\n"
    "end\n\n");

  /* Kernel#Integer / Kernel#Float, and Ruby's String#to_i(base) prefix
     table (see the arms in cr_emit_call). Ruby's conversions are strict
     and base-aware; Crystal's to_i/to_f are lenient and know only the
     0x/0b/0o prefixes, so the runtime reproduces CRuby's answers and
     messages. Appended only when one of them was emitted. */
  if (g.uses_int_conv || g.uses_float_conv || g.uses_to_i_base ||
      g.uses_to_f_any) buf_puts(&b,
    "class TypeError < Exception\n"
    "end\n"
    "class RangeError < Exception\n"
    "end\n"
    "class FloatDomainError < RangeError\n"
    "end\n"
    "def sp_conv_name(v) : String\n"
    "  case v\n"
    "  when Nil     then \"nil\"\n"
    "  when Bool    then v ? \"true\" : \"false\"\n"
    "  when SpStr   then \"String\"\n"
    "  when SpValue then sp_conv_name(v.raw)\n"
    "  else              sp_ruby_class_name(v)\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_conv_bad(kind : String, s : String) : NoReturn\n"
    "  raise ArgumentError.new(\"invalid value for #{kind}(): #{s.inspect}\")\n"
    "end\n"
    "\n"
    "def sp_int_digit(ch : Char) : Int32\n"
    "  if ch >= '0' && ch <= '9'\n"
    "    ch.ord - 48\n"
    "  elsif ch >= 'a' && ch <= 'z'\n"
    "    ch.ord - 87\n"
    "  elsif ch >= 'A' && ch <= 'Z'\n"
    "    ch.ord - 55\n"
    "  else\n"
    "    -1\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_conv_base(b) : Int64\n"
    "  case b\n"
    "  when Int then b.to_i64\n"
    "  when Nil then raise TypeError.new(\"no implicit conversion from nil to integer\")\n"
    "  else          raise TypeError.new(\"no implicit conversion of #{sp_conv_name(b)} into Integer\")\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_int_scan(s : String, b : Int64, strict : Bool, kind : String) : Int64\n"
    "  unless b == 0 || (2 <= b && b <= 36)\n"
    "    raise ArgumentError.new(\"invalid radix #{b}\")\n"
    "  end\n"
    "  ws = \" \\t\\n\\v\\f\\r\"\n"
    "  n = s.bytesize\n"
    "  i = 0\n"
    "  while i < n && ws.includes?(s.byte_at(i).unsafe_chr)\n"
    "    i += 1\n"
    "  end\n"
    "  neg = false\n"
    "  if i < n\n"
    "    c = s.byte_at(i).unsafe_chr\n"
    "    if c == '-' || c == '+'\n"
    "      neg = c == '-'\n"
    "      i += 1\n"
    "    end\n"
    "  end\n"
    "  j = n\n"
    "  if strict\n"
    "    j = n\n"
    "    while j > i && ws.includes?(s.byte_at(j - 1).unsafe_chr)\n"
    "      j -= 1\n"
    "    end\n"
    "  end\n"
    "  if b == 0\n"
    "    b = 10\n"
    "    if i + 1 < j && s.byte_at(i) == 48_u8\n"
    "      case s.byte_at(i + 1).unsafe_chr\n"
    "      when 'x', 'X' then b = 16; i += 2\n"
    "      when 'b', 'B' then b = 2;  i += 2\n"
    "      when 'o', 'O' then b = 8;  i += 2\n"
    "      when 'd', 'D' then b = 10; i += 2\n"
    "      else                b = 8\n"
    "      end\n"
    "    end\n"
    "  elsif i + 1 < j && s.byte_at(i) == 48_u8\n"
    "    c2 = s.byte_at(i + 1).unsafe_chr\n"
    "    if (b == 16 && (c2 == 'x' || c2 == 'X')) ||\n"
    "       (b == 2  && (c2 == 'b' || c2 == 'B')) ||\n"
    "       (b == 8  && (c2 == 'o' || c2 == 'O')) ||\n"
    "       (b == 10 && (c2 == 'd' || c2 == 'D'))\n"
    "      i += 2\n"
    "    end\n"
    "  end\n"
    "  acc = 0_i128\n"
    "  ndig = 0\n"
    "  prev_digit = false\n"
    "  while i < j\n"
    "    ch = s.byte_at(i).unsafe_chr\n"
    "    if ch == '_'\n"
    "      ok = prev_digit && i + 1 < j && sp_int_digit(s.byte_at(i + 1).unsafe_chr) >= 0 &&\n"
    "           sp_int_digit(s.byte_at(i + 1).unsafe_chr) < b\n"
    "      break unless ok\n"
    "      prev_digit = false\n"
    "      i += 1\n"
    "      next\n"
    "    end\n"
    "    d = sp_int_digit(ch)\n"
    "    break if d < 0 || d >= b\n"
    "    acc = acc * b + (neg ? -d : d)\n"
    "    prev_digit = true\n"
    "    ndig += 1\n"
    "    i += 1\n"
    "  end\n"
    "  if strict\n"
    "    sp_conv_bad(kind, s) if ndig == 0 || !prev_digit || i != j\n"
    "    raise RangeError.new(\"integer out of Int64 range\") if acc > Int64::MAX || acc < Int64::MIN\n"
    "  end\n"
    "  return 0_i64 if ndig == 0\n"
    "  raise RangeError.new(\"integer out of Int64 range\") if acc > Int64::MAX || acc < Int64::MIN\n"
    "  acc.to_i64\n"
    "end\n"
    "\n"
    "def sp_int_parse(s : String, base) : Int64\n"
    "  sp_int_scan(s, base.nil? ? 0_i64 : sp_conv_base(base), true, \"Integer\")\n"
    "end\n"
    "\n"
    "def sp_to_i_arg(s : String, base) : Int64\n"
    "  sp_int_scan(s, sp_conv_base(base), false, \"Integer\")\n"
    "end\n"
    "def sp_to_i_arg(s : SpStr, base) : Int64\n"
    "  sp_int_scan(s.to_s, sp_conv_base(base), false, \"Integer\")\n"
    "end\n"
    "\n"
    "def sp_to_f_arg(s : String) : Float64\n"
    "  s.delete('_').to_f64(strict: false)\n"
    "rescue\n"
    "  0.0\n"
    "end\n"
    "def sp_to_f_arg(s : SpStr) : Float64\n"
    "  sp_to_f_arg(s.to_s)\n"
    "end\n"
    "def sp_to_f_any(x : String) : Float64\n"
    "  sp_to_f_arg(x)\n"
    "end\n"
    "def sp_to_f_any(x : SpStr) : Float64\n"
    "  sp_to_f_arg(x.to_s)\n"
    "end\n"
    "def sp_to_f_any(x : Int) : Float64\n"
    "  x.to_f64\n"
    "end\n"
    "def sp_to_f_any(x : Float) : Float64\n"
    "  x.to_f64\n"
    "end\n"
    "def sp_to_f_any(x : Nil) : Float64\n"
    "  0.0\n"
    "end\n"
    "def sp_to_f_any(x)\n"
    "  raise NoMethodError.new(\"undefined method 'to_f' for an instance of #{sp_conv_name(x)}\")\n"
    "end\n"
    "\n"
    "def sp_float_clean(s : String) : String\n"
    "  out = String::Builder.new\n"
    "  prev_digit = false\n"
    "  prev_underscore = false\n"
    "  i = 0\n"
    "  while i < s.bytesize\n"
    "    ch = s.byte_at(i).unsafe_chr\n"
    "    if ch == '_'\n"
    "      sp_conv_bad(\"Float\", s) unless prev_digit && i + 1 < s.bytesize &&\n"
    "                                     s.byte_at(i + 1).unsafe_chr >= '0' &&\n"
    "                                     s.byte_at(i + 1).unsafe_chr <= '9'\n"
    "      prev_digit = false\n"
    "      prev_underscore = true\n"
    "      i += 1\n"
    "      next\n"
    "    end\n"
    "    out << ch\n"
    "    prev_digit = ch >= '0' && ch <= '9'\n"
    "    prev_underscore = false\n"
    "    i += 1\n"
    "  end\n"
    "  sp_conv_bad(\"Float\", s) if prev_underscore\n"
    "  out.to_s\n"
    "end\n"
    "\n"
    "def sp_float_hex(t : String) : Float64?\n"
    "  i = 0\n"
    "  neg = false\n"
    "  if i < t.size && (t[i] == '+' || t[i] == '-')\n"
    "    neg = t[i] == '-'\n"
    "    i += 1\n"
    "  end\n"
    "  return nil unless i + 1 < t.size && t[i] == '0' && (t[i + 1] == 'x' || t[i + 1] == 'X')\n"
    "  i += 2\n"
    "  mant = 0.0\n"
    "  ndig = 0\n"
    "  while i < t.size && sp_int_digit(t[i]) >= 0 && sp_int_digit(t[i]) < 16\n"
    "    mant = mant * 16 + sp_int_digit(t[i])\n"
    "    ndig += 1\n"
    "    i += 1\n"
    "  end\n"
    "  frac = 0\n"
    "  if i < t.size && t[i] == '.'\n"
    "    i += 1\n"
    "    while i < t.size && sp_int_digit(t[i]) >= 0 && sp_int_digit(t[i]) < 16\n"
    "      mant = mant * 16 + sp_int_digit(t[i])\n"
    "      ndig += 1\n"
    "      frac += 1\n"
    "      i += 1\n"
    "    end\n"
    "  end\n"
    "  return nil if ndig == 0\n"
    "  exp = 0\n"
    "  if i < t.size && (t[i] == 'p' || t[i] == 'P')\n"
    "    i += 1\n"
    "    esign = 1\n"
    "    if i < t.size && (t[i] == '+' || t[i] == '-')\n"
    "      esign = -1 if t[i] == '-'\n"
    "      i += 1\n"
    "    end\n"
    "    en = 0\n"
    "    nd = 0\n"
    "    while i < t.size && t[i] >= '0' && t[i] <= '9'\n"
    "      en = en * 10 + (t[i].ord - 48)\n"
    "      nd += 1\n"
    "      i += 1\n"
    "    end\n"
    "    return nil if nd == 0\n"
    "    exp = esign * en\n"
    "  end\n"
    "  return nil if i != t.size\n"
    "  v = mant * (2.0 ** (exp - 4 * frac))\n"
    "  neg ? -v : v\n"
    "end\n"
    "\n"
    "def sp_float_parse(s : String) : Float64\n"
    "  t = sp_float_clean(s.strip)\n"
    "  low = t.downcase\n"
    "  if low == \"infinity\" || low == \"+infinity\" || low == \"-infinity\" ||\n"
    "     low == \"inf\" || low == \"+inf\" || low == \"-inf\" ||\n"
    "     low == \"nan\" || low == \"+nan\" || low == \"-nan\"\n"
    "    sp_conv_bad(\"Float\", s)\n"
    "  end\n"
    "  if v = sp_float_hex(t)\n"
    "    return v\n"
    "  end\n"
    "  r = t.to_f64?\n"
    "  if r.nil?\n"
    "    unless t.matches?(/\\A[+-]?(?:\\d+(?:\\.\\d*)?|\\.\\d+)(?:[eE][+-]?\\d+)?\\z/)\n"
    "      sp_conv_bad(\"Float\", s)\n"
    "    end\n"
    "    neg = t[0] == '-'\n"
    "    inf = neg ? -Float64::INFINITY : Float64::INFINITY\n"
    "    zero = neg ? -0.0 : 0.0\n"
    "    if (ei = t.index('e') || t.index('E'))\n"
    "      return zero if t[ei + 1] == '-'\n"
    "      return inf\n"
    "    end\n"
    "    return inf\n"
    "  end\n"
    "  r.not_nil!\n"
    "end\n"
    "\n"
    "def sp_int_conv(v, base = nil) : Int64\n"
    "  case v\n"
    "  when SpStr\n"
    "    return sp_int_parse(v.to_s, base)\n"
    "  when String\n"
    "    return sp_int_parse(v, base)\n"
    "  else\n"
    "    raise ArgumentError.new(\"base specified for non string value\") unless base.nil? || base == 0\n"
    "  end\n"
    "  case v\n"
    "  when Nil\n"
    "    raise TypeError.new(\"can't convert nil into Integer\")\n"
    "  when Bool\n"
    "    raise TypeError.new(\"can't convert #{v} into Integer\")\n"
    "  when Int\n"
    "    v.to_i64\n"
    "  when Float\n"
    "    raise FloatDomainError.new(v.to_s) unless v.finite?\n"
    "    v.to_i64\n"
    "  else\n"
    "    raise TypeError.new(\"can't convert #{sp_conv_name(v)} into Integer\")\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_float_conv(v) : Float64\n"
    "  case v\n"
    "  when Nil\n"
    "    raise TypeError.new(\"can't convert nil into Float\")\n"
    "  when Bool\n"
    "    raise TypeError.new(\"can't convert #{v} into Float\")\n"
    "  when Int\n"
    "    v.to_f64\n"
    "  when Float\n"
    "    v.to_f64\n"
    "  when SpStr\n"
    "    sp_float_parse(v.to_s)\n"
    "  when String\n"
    "    sp_float_parse(v)\n"
    "  else\n"
    "    raise TypeError.new(\"can't convert #{sp_conv_name(v)} into Float\")\n"
    "  end\n"
    "end\n");

  /* Array#pack / String#unpack1 for the covered literal directives (see
     cr_pack_fmt_ok and the call-site arm). Appended only when used. */
  if (g.uses_pack || g.uses_unpack) buf_puts(&b,
    "class TypeError < Exception\n"
    "end\n"
    "def sp_pack_nilable(v : SpValue) : Int64\n"
    "  case r = v.raw\n"
    "  when Int    then r.to_i64\n"
    "  when Float  then r.to_i64\n"
    "  when Bool   then r ? 1_i64 : 0_i64\n"
    "  when Nil    then 0_i64\n"
    "  when String then r.to_i64(strict: false) { 0_i64 }\n"
    "  else             0_i64\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_pack_flt(v : SpValue) : Float64\n"
    "  case r = v.raw\n"
    "  when Int    then r.to_f64\n"
    "  when Float  then r\n"
    "  when String then r.to_f64(strict: false)\n"
    "  else             0.0\n"
    "  end\n"
    "end\n"
    "\n"
    "def sp_b64_strict(s : String) : String\n"
    "  tbl = \"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/\"\n"
    "  b = s.to_slice\n"
    "  out = String::Builder.new\n"
    "  i = 0\n"
    "  while i + 2 < b.size\n"
    "    n = (b[i].to_i << 16) | (b[i + 1].to_i << 8) | b[i + 2].to_i\n"
    "    out << tbl[(n >> 18) & 63] << tbl[(n >> 12) & 63] << tbl[(n >> 6) & 63] << tbl[n & 63]\n"
    "    i += 3\n"
    "  end\n"
    "  if i + 1 == b.size\n"
    "    n = b[i].to_i << 16\n"
    "    out << tbl[(n >> 18) & 63] << tbl[(n >> 12) & 63] << \"==\"\n"
    "  elsif i + 2 == b.size\n"
    "    n = (b[i].to_i << 16) | (b[i + 1].to_i << 8)\n"
    "    out << tbl[(n >> 18) & 63] << tbl[(n >> 12) & 63] << tbl[(n >> 6) & 63] << \"=\"\n"
    "  end\n"
    "  out.to_s\n"
    "end\n"
    "\n"
    "def sp_pack(a, fmt : String) : String\n"
    "  vals = a.map { |x| sp_box(x) }\n"
    "  buf = String::Builder.new\n"
    "  idx = 0\n"
    "  i = 0\n"
    "  while i < fmt.size\n"
    "    ch = fmt[i]\n"
    "    i += 1\n"
    "    cnt = 0\n"
    "    all = false\n"
    "    while i < fmt.size && fmt[i] >= '0' && fmt[i] <= '9'\n"
    "      cnt = cnt * 10 + (fmt[i].ord - 48)\n"
    "      i += 1\n"
    "    end\n"
    "    if i < fmt.size && fmt[i] == '*'\n"
    "      all = true\n"
    "      i += 1\n"
    "    end\n"
    "    n = all ? vals.size - idx : (cnt == 0 ? 1 : cnt)\n"
    "    case ch\n"
    "    when 'C'\n"
    "      n.times { buf.write_byte(sp_pack_nilable(vals[idx]).to_u8); idx += 1 }\n"
    "    when 'n'\n"
    "      n.times { IO::ByteFormat::BigEndian.encode(sp_pack_nilable(vals[idx]).to_u16!, buf); idx += 1 }\n"
    "    when 'U'\n"
    "      n.times { buf << sp_pack_nilable(vals[idx]).to_i32.chr; idx += 1 }\n"
    "    when 'm'\n"
    "      s = String.build do |sb|\n"
    "        n.times { sb << vals[idx].raw.to_s; idx += 1 }\n"
    "      end\n"
    "      buf << sp_b64_strict(s)\n"
    "    when 'E'\n"
    "      n.times { IO::ByteFormat::LittleEndian.encode(sp_pack_flt(vals[idx]), buf); idx += 1 }\n"
    "    end\n"
    "  end\n"
    "  buf.to_s\n"
    "end\n"
    "\n"
    "def sp_unpack1(s : String, fmt : String) : SpValue\n"
    "  bytes = s.to_slice\n"
    "  pos = 0\n"
    "  i = 0\n"
    "  out = [] of SpValue\n"
    "  while i < fmt.size\n"
    "    ch = fmt[i]\n"
    "    i += 1\n"
    "    cnt = 0\n"
    "    all = false\n"
    "    while i < fmt.size && fmt[i] >= '0' && fmt[i] <= '9'\n"
    "      cnt = cnt * 10 + (fmt[i].ord - 48)\n"
    "      i += 1\n"
    "    end\n"
    "    if i < fmt.size && fmt[i] == '*'\n"
    "      all = true\n"
    "      i += 1\n"
    "    end\n"
    "    n = all ? -1 : (cnt == 0 ? 1 : cnt)\n"
    "    case ch\n"
    "    when 'C'\n"
    "      n = bytes.size - pos if n < 0\n"
    "      n.times do\n"
    "        break if pos >= bytes.size\n"
    "        out << sp_box(bytes[pos].to_i64)\n"
    "        pos += 1\n"
    "      end\n"
    "    when 'Q'\n"
    "      i += 1 if i < fmt.size && fmt[i] == '<'\n"
    "      n = (bytes.size - pos) // 8 if n < 0\n"
    "      n.times do\n"
    "        break if pos + 8 > bytes.size\n"
    "        out << sp_box(IO::ByteFormat::LittleEndian.decode(UInt64, bytes[pos, 8]).to_i64)\n"
    "        pos += 8\n"
    "      end\n"
    "    when 'B'\n"
    "      n = (bytes.size - pos) * 8 if n < 0\n"
    "      acc = String::Builder.new\n"
    "      n.times do |bi|\n"
    "        break if pos + bi // 8 >= bytes.size\n"
    "        acc << (((bytes[pos + bi // 8] >> (7 - (bi % 8))) & 1) == 1 ? '1' : '0')\n"
    "      end\n"
    "      out << sp_box(acc.to_s)\n"
    "      pos += (n + 7) // 8\n"
    "    when 'H'\n"
    "      n = (bytes.size - pos) * 2 if n < 0\n"
    "      acc = String::Builder.new\n"
    "      n.times do |bi|\n"
    "        break if pos + bi // 2 >= bytes.size\n"
    "        byte = bytes[pos + bi // 2]\n"
    "        nib = (bi % 2 == 0) ? (byte >> 4) : (byte & 0x0F)\n"
    "        acc << \"0123456789abcdef\"[nib]\n"
    "      end\n"
    "      out << sp_box(acc.to_s)\n"
    "      pos += (n + 1) // 2\n"
    "    end\n"
    "  end\n"
    "  out.empty? ? sp_box(nil) : out[0]\n"
    "end\n"
    "\n"
    "def sp_unpack1(s : SpStr, fmt : String) : SpValue\n"
    "  sp_unpack1(s.to_s, fmt)\n"
    "end\n");

  /* Ruby's nil-answering `s[i..]` (see the endless-Range arm in cr_emit_call):
     a start past the end is nil, and the index is by CHARACTER, so a negative
     start and a multibyte string agree with CRuby. Appended only when used. */
  if (g.uses_str_tail) buf_puts(&b,
    "def sp_str_tail(s : String, i : Int) : String?\n"
    "  n = s.size.to_i64\n"
    "  j = i.to_i64 < 0 ? n + i.to_i64 : i.to_i64\n"
    "  return nil if j < 0 || j > n\n"
    "  s[j.to_i, (n - j).to_i]\n"
    "end\n"
    "def sp_str_tail(s : SpStr, i : Int) : String?\n"
    "  sp_str_tail(s.to_s, i)\n"
    "end\n\n");

  /* Ruby-conformant String trims (see the strip arm in cr_emit_call). Ruby
     strips "\0\t\n\v\f\r "; Crystal's String#strip knows only whitespace, so a
     NUL byte survived at either end. Appended only when used. */
  if (g.uses_str_strip) buf_puts(&b,
    "def sp_str_ws?(b : UInt8) : Bool\n"
    "  b == 0_u8 || b == 9_u8 || b == 10_u8 || b == 11_u8 || b == 12_u8 ||\n"
    "    b == 13_u8 || b == 32_u8\n"
    "end\n"
    "def sp_str_strip(s : String) : String\n"
    "  i = 0\n"
    "  j = s.bytesize\n"
    "  while i < j && sp_str_ws?(s.byte_at(i))\n"
    "    i += 1\n"
    "  end\n"
    "  while j > i && sp_str_ws?(s.byte_at(j - 1))\n"
    "    j -= 1\n"
    "  end\n"
    "  s.byte_slice(i, j - i)\n"
    "end\n"
    "def sp_str_lstrip(s : String) : String\n"
    "  i = 0\n"
    "  j = s.bytesize\n"
    "  while i < j && sp_str_ws?(s.byte_at(i))\n"
    "    i += 1\n"
    "  end\n"
    "  s.byte_slice(i, j - i)\n"
    "end\n"
    "def sp_str_rstrip(s : String) : String\n"
    "  i = 0\n"
    "  j = s.bytesize\n"
    "  while j > i && sp_str_ws?(s.byte_at(j - 1))\n"
    "    j -= 1\n"
    "  end\n"
    "  s.byte_slice(i, j - i)\n"
    "end\n"
    "def sp_str_strip(s : SpStr) : String; sp_str_strip(s.to_s); end\n"
    "def sp_str_lstrip(s : SpStr) : String; sp_str_lstrip(s.to_s); end\n"
    "def sp_str_rstrip(s : SpStr) : String; sp_str_rstrip(s.to_s); end\n\n");

  /* IO#write with several arguments (see the multi-arg write arm). */
  if (g.uses_io_write_many) buf_puts(&b,
    "def sp_io_write_many(io : IO, *args) : Int64\n"
    "  n = 0_i64\n"
    "  args.each { |a| n += sp_io_write(io, a.to_s) }\n"
    "  n\n"
    "end\n\n");

  /* Ruby's Array#delete_at (see the delete_at arm): nil past either end. */
  /* Array#fetch_values. A negative index counts from the end; a missing index
     is the block's answer (called with the ORIGINAL index) or IndexError. The
     result is boxed so the block and the array may answer different kinds. */
  if (g.uses_arr_fetch_values) buf_puts(&b,
    "def sp_arr_fetch_values(a : Array(T), idxs : Array(Int64)) : Array(SpValue) forall T\n"
    "  out = Array(SpValue).new\n"
    "  idxs.each do |i|\n"
    "    j = i\n"
    "    j += a.size if j < 0\n"
    "    raise IndexError.new(\"index #{i} outside of array bounds: #{-a.size}...#{a.size}\") if j < 0 || j >= a.size\n"
    "    out << sp_box(a[j])\n"
    "  end\n"
    "  out\n"
    "end\n"
    "def sp_arr_fetch_values(a : Array(T), idxs : Array(Int64), &block : Int64 -> U) : Array(SpValue) forall T, U\n"
    "  out = Array(SpValue).new\n"
    "  idxs.each do |i|\n"
    "    j = i\n"
    "    j += a.size if j < 0\n"
    "    out << (j >= 0 && j < a.size ? sp_box(a[j]) : sp_box(block.call(i)))\n"
    "  end\n"
    "  out\n"
    "end\n\n");
  if (g.uses_fmt_bin) buf_puts(&b,
    "def sp_fmt_bin(v : Int64, flags : String, width : Int64, prec : Int64, upper : Bool) : String\n"
    "  neg = v < 0\n"
    "  plus = flags.includes?('+')\n"
    "  space = flags.includes?(' ')\n"
    "  alt = flags.includes?('#')\n"
    "  zero = flags.includes?('0') && prec < 0\n"
    "  left = flags.includes?('-')\n"
    "  body = \"\"\n"
    "  if neg && (plus || space)\n"
    "    mag = v == Int64::MIN ? 9223372036854775808_u64 : (-v).to_u64\n"
    "    digits = mag.to_s(2)\n"
    "    digits = \"0\" * (prec - digits.size) + digits if prec > digits.size\n"
    "    pre = alt ? \"0b\" : \"\"\n"
    "    if zero && !left && width > (digits.size + 1 + pre.size)\n"
    "      digits = \"0\" * (width - digits.size - 1 - pre.size) + digits\n"
    "    end\n"
    "    body = \"-\" + pre + digits\n"
    "  elsif neg\n"
    "    w = 1\n"
    "    while w < 64 && v < -(1_i64 << (w - 1))\n"
    "      w += 1\n"
    "    end\n"
    "    pat = if w >= 64\n"
    "            v.to_u64.to_s(2)\n"
    "          else\n"
    "            u = (v + (1_i64 << w)) & ((1_i64 << w) - 1)\n"
    "            u.to_s(2)\n"
    "          end\n"
    "    pat = \"0\" * (w - pat.size) + pat\n"
    "    if prec > 0 && prec > pat.size + 2\n"
    "      pat = \"1\" * (prec - 2 - pat.size) + pat\n"
    "    end\n"
    "    if zero && !left && width > pat.size + 2 + (alt ? 2 : 0)\n"
    "      pat = \"1\" * (width - 2 - (alt ? 2 : 0) - pat.size) + pat\n"
    "    end\n"
    "    body = (alt ? \"0b\" : \"\") + \"..\" + pat\n"
    "  else\n"
    "    digits = v.to_s(2)\n"
    "    digits = \"0\" * (prec - digits.size) + digits if prec > digits.size\n"
    "    digits = \"\" if v == 0 && prec == 0\n"
    "    pre = (alt && v != 0) ? \"0b\" : \"\"\n"
    "    sign = plus ? \"+\" : (space ? \" \" : \"\")\n"
    "    if zero && !left && width > (sign.size + pre.size + digits.size)\n"
    "      digits = \"0\" * (width - sign.size - pre.size - digits.size) + digits\n"
    "    end\n"
    "    body = sign + pre + digits\n"
    "  end\n"
    "  if width > body.size\n"
    "    body = left ? body + \" \" * (width - body.size) : \" \" * (width - body.size) + body\n"
    "  end\n"
    "  upper ? body.upcase : body\n"
    "end\n\n");
  if (g.uses_arr_slice2) buf_puts(&b,
    "def sp_arr_slice2(a : Array(T), start : Int, len : Int) : Array(T)? forall T\n"
    "  return nil if len < 0\n"
    "  a[start, len]?\n"
    "end\n\n");
  if (g.uses_arr_delete_at) buf_puts(&b,
    "def sp_arr_delete_at(a : Array(T), i : Int) : T? forall T\n"
    "  j = i < 0 ? a.size + i : i\n"
    "  return nil if j < 0 || j >= a.size\n"
    "  a.delete_at(j)\n"
    "end\n\n");

  /* Ruby's Enumerable#chunk (see the chunk/.to_a arm): consecutive elements
     under the same block answer group together, a nil answer drops the element,
     and each group is a {key, members} Tuple (rendered like Ruby's Array). */
  if (g.uses_chunk) buf_puts(&b,
    "def sp_chunk(a : Array(T), &block : T -> U) : Array(Tuple(U, Array(T))) forall T, U\n"
    "  out = Array(Tuple(U, Array(T))).new\n"
    "  cur = nil.as(U?)\n"
    "  bucket = [] of T\n"
    "  a.each do |x|\n"
    "    k = yield x\n"
    "    if cur.nil?\n"
    "      next if k.nil?\n"
    "      cur = k\n"
    "      bucket = [x]\n"
    "    elsif k == cur\n"
    "      bucket << x\n"
    "    else\n"
    "      out << {cur.not_nil!, bucket}\n"
    "      cur = k\n"
    "      bucket = k.nil? ? ([] of T) : [x]\n"
    "    end\n"
    "  end\n"
    "  out << {cur.not_nil!, bucket} unless cur.nil?\n"
    "  out\n"
    "end\n\n");

  /* Kernel#display (see the display arm): to_s to stdout, answering nil. */
  if (g.uses_display) buf_puts(&b,
    "def sp_display(x) : Nil\n"
    "  print x.to_s\n"
    "  nil\n"
    "end\n\n");

  /* Ruby's Comparable#between? for String and Symbol (see the between? arm):
     the comparison short-circuits and a wrong-class bound raises CRuby's
     "comparison of String with 99 failed". */
  if (g.uses_between) buf_puts(&b,
    "def sp_str_cmp_bound(s : String, o : String) : Int32; s <=> o; end\n"
    "def sp_str_cmp_bound(s : String, o : Nil) : Int32\n"
    "  raise ArgumentError.new(\"comparison of String with nil failed\")\n"
    "end\n"
    "def sp_str_cmp_bound(s : String, o) : Int32\n"
    "  raise ArgumentError.new(\"comparison of String with #{o.inspect} failed\")\n"
    "end\n"
    "def sp_str_between(s : String?, lo : String?, hi : String?) : Bool\n"
    "  s = s.not_nil!\n"
    "  return false if sp_str_cmp_bound(s, lo) < 0\n"
    "  sp_str_cmp_bound(s, hi) <= 0\n"
    "end\n"
    "def sp_sym_cmp_bound(s : Symbol, o : Symbol) : Int32; s <=> o; end\n"
    "def sp_sym_cmp_bound(s : Symbol, o : Nil) : Int32\n"
    "  raise ArgumentError.new(\"comparison of Symbol with nil failed\")\n"
    "end\n"
    "def sp_sym_cmp_bound(s : Symbol, o) : Int32\n"
    "  raise ArgumentError.new(\"comparison of Symbol with #{o.inspect} failed\")\n"
    "end\n"
    "def sp_sym_between(s : Symbol, lo : Symbol?, hi : Symbol?) : Bool\n"
    "  return false if sp_sym_cmp_bound(s, lo) < 0\n"
    "  sp_sym_cmp_bound(s, hi) <= 0\n"
    "end\n"
    "def sp_sym_clamp(s : Symbol, lo : Symbol, hi : Symbol) : Symbol\n"
    "  if (lo <=> hi) > 0\n"
    "    raise ArgumentError.new(\"min argument must be less than or equal to \" +\n"
    "                            \"max argument\")\n"
    "  end\n"
    "  return lo if (s <=> lo) < 0\n"
    "  return hi if (s <=> hi) > 0\n"
    "  s\n"
    "end\n\n");

  /* Ruby's String#oct (see the oct arm): lenient base-8 with prefix
     auto-detection, sign, and underscore separators. Probed against CRuby over
     "08"/"09" (0), "010" (8), "0X1F" (31), "0D9" (9), "1_000" (512), "1__0"
     (1), "1_" (1), "_7" (0), "0x" (0) and " 12 " (10). */
  if (g.uses_str_oct) buf_puts(&b,
    "def sp_oct_digit(b : UInt8, base : Int32) : Int32\n"
    "  d = case b\n"
    "      when 0x30_u8..0x39_u8 then (b - 0x30).to_i\n"
    "      when 0x61_u8..0x7a_u8 then (b - 0x61 + 10).to_i\n"
    "      when 0x41_u8..0x5a_u8 then (b - 0x41 + 10).to_i\n"
    "      else -1\n"
    "      end\n"
    "  d < base ? d : -1\n"
    "end\n"
    "def sp_str_oct(s : String?) : Int64\n"
    "  s = s.not_nil!\n"
    "  n = s.bytesize\n"
    "  i = 0\n"
    "  while i < n && (s.byte_at(i) <= 0x20_u8)\n"
    "    i += 1\n"
    "  end\n"
    "  neg = false\n"
    "  if i < n && (s.byte_at(i) == 0x2b_u8 || s.byte_at(i) == 0x2d_u8)\n"
    "    neg = s.byte_at(i) == 0x2d_u8\n"
    "    i += 1\n"
    "  end\n"
    "  base = 8\n"
    "  if i + 1 < n && s.byte_at(i) == 0x30_u8\n"
    "    case s.byte_at(i + 1)\n"
    "    when 0x78_u8, 0x58_u8 then base = 16; i += 2\n"
    "    when 0x62_u8, 0x42_u8 then base = 2; i += 2\n"
    "    when 0x6f_u8, 0x4f_u8 then base = 8; i += 2\n"
    "    when 0x64_u8, 0x44_u8 then base = 10; i += 2\n"
    "    end\n"
    "  end\n"
    "  v = 0_i128\n"
    "  digits = 0\n"
    "  while i < n\n"
    "    b = s.byte_at(i)\n"
    "    if b == 0x5f_u8\n"
    "      break if digits == 0\n"
    "      i += 1\n"
    "      break if i >= n || sp_oct_digit(s.byte_at(i), base) < 0\n"
    "      next\n"
    "    end\n"
    "    d = sp_oct_digit(b, base)\n"
    "    break if d < 0\n"
    "    v = v * base + d\n"
    "    digits += 1\n"
    "    i += 1\n"
    "  end\n"
    "  neg ? -v.to_i64! : v.to_i64!\n"
    "end\n"
    "def sp_str_oct(s : SpStr) : Int64; sp_str_oct(s.to_s); end\n\n");

  /* Ruby's Object#object_id (see the object_id arm). CRuby's ids: nil/true/
     false are the fixed 4/20/0, an Integer is the tagged 2n+1, and every other
     value is its object's identity; a Symbol and a Float answer a stable hash
     (CRuby's own values are interned/bit-derived, and only stability and
     distinctness are observable). */
  if (g.uses_object_id_boxed) buf_puts(&b,
    "def sp_object_id_boxed(v : SpStr) : Int64; v.object_id.to_i64; end\n"
    "def sp_object_id_boxed(v : String) : Int64; v.object_id.to_i64; end\n"
    "def sp_object_id_boxed(v : SpValue) : Int64\n"
    "  r = v.raw\n"
    "  case r\n"
    "  when SpStr then r.object_id.to_i64\n"
    "  when SpBox then r.val.object_id.to_i64\n"
    "  else sp_object_id(r)\n"
    "  end\n"
    "end\n\n");
  if (g.uses_object_id) buf_puts(&b,
    "def sp_object_id(x : Nil) : Int64; 4_i64; end\n"
    "def sp_object_id(x : Bool) : Int64; x ? 20_i64 : 0_i64; end\n"
    "def sp_object_id(x : Int) : Int64; 2_i64 * x.to_i64 + 1; end\n"
    "def sp_object_id(x : Float) : Int64; x.hash.to_i64!; end\n"
    "def sp_object_id(x : Symbol) : Int64; x.hash.to_i64!; end\n"
    "def sp_object_id(x) : Int64; x.object_id.to_i64; end\n\n");

  /* Ruby's String#swapcase (see the swapcase arm). */
  if (g.uses_str_swapcase) buf_puts(&b,
    "def sp_str_swapcase(s : String?) : String\n"
    "  s = s.not_nil!\n"
    "  String.build do |io|\n"
    "    s.each_char { |c| io << (c.uppercase? ? c.downcase : c.upcase) }\n"
    "  end\n"
    "end\n"
    "def sp_str_swapcase(s : SpStr) : String; sp_str_swapcase(s.to_s); end\n\n");

  /* Ruby-conformant String#chomp (see the chomp/ord/chop arm in cr_emit_call).
     Crystal's own chomp keeps a lone trailing "\r", has no paragraph mode and
     disagrees on `chomp("\n")`; these follow CRuby byte for byte: the no-arg
     form (and the "\n" separator) removes "\r\n", "\n" or a lone "\r"; the
     empty separator removes every trailing "\n"/"\r\n" pair; nil never
     removes anything; any other separator removes exactly itself. Appended
     only when used, and re-verified against CRuby over a 95-case matrix. */
  if (g.uses_str_chomp) buf_puts(&b,
    "def sp_str_chomp(s : String?) : String\n"
    "  s = s.not_nil!\n"
    "  n = s.bytesize\n"
    "  return s if n == 0\n"
    "  if n >= 2 && s.byte_at(n - 1) == 10_u8 && s.byte_at(n - 2) == 13_u8\n"
    "    return s.byte_slice(0, n - 2)\n"
    "  end\n"
    "  b = s.byte_at(n - 1)\n"
    "  return s.byte_slice(0, n - 1) if b == 10_u8 || b == 13_u8\n"
    "  s\n"
    "end\n"
    "def sp_str_chomp(s : String?, sep : String?) : String\n"
    "  s = s.not_nil!\n"
    "  return s if sep.nil?\n"
    "  sep = sep.not_nil!\n"
    "  if sep.bytesize == 0\n"
    "    n = s.bytesize\n"
    "    while n > 0\n"
    "      if n >= 2 && s.byte_at(n - 1) == 10_u8 && s.byte_at(n - 2) == 13_u8\n"
    "        n -= 2\n"
    "      elsif s.byte_at(n - 1) == 10_u8\n"
    "        n -= 1\n"
    "      else\n"
    "        break\n"
    "      end\n"
    "    end\n"
    "    return s.byte_slice(0, n)\n"
    "  end\n"
    "  return sp_str_chomp(s) if sep == \"\\n\"\n"
    "  n = s.bytesize\n"
    "  m = sep.bytesize\n"
    "  return s if m > n\n"
    "  s.byte_slice(n - m, m) == sep ? s.byte_slice(0, n - m) : s\n"
    "end\n"
    "def sp_str_chomp(s : SpStr) : String; sp_str_chomp(s.to_s); end\n"
    "def sp_str_chomp(s : SpStr, sep : String?) : String; sp_str_chomp(s.to_s, sep); end\n"
    "def sp_str_chomp(s : String | SpStr) : String; sp_str_chomp(s.to_s); end\n"
    "def sp_str_chomp(s : String | SpStr, sep : String?) : String; sp_str_chomp(s.to_s, sep); end\n\n");

  /* Ruby's String#ord: the first CHARACTER's codepoint and an ArgumentError
     with CRuby's "empty string" text on an empty receiver. Crystal has no
     String#ord, and its `codepoint_at` answers U+FFFD for a malformed lead
     byte where CRuby answers the byte itself for a BINARY string (the C
     backend's sp_utf8_decode rule). Decode exactly as sp_utf8_decode does --
     a malformed sequence yields its leading byte -- and answer an Int64 so
     the value has the backend's Integer type. */
  if (g.uses_str_ord) buf_puts(&b,
    "def sp_str_ord(s : String?) : Int64\n"
    "  s = s.not_nil!\n"
    "  raise ArgumentError.new(\"empty string\") if s.empty?\n"
    "  n = s.bytesize\n"
    "  b0 = s.byte_at(0).to_i64\n"
    "  return b0 if b0 < 0xC0\n"
    "  c1 = (n > 1 ? s.byte_at(1).to_i64 : 0_i64)\n"
    "  return b0 if (c1 & 0xC0) != 0x80\n"
    "  return ((b0 & 0x1F) << 6) | (c1 & 0x3F) if b0 < 0xE0\n"
    "  c2 = (n > 2 ? s.byte_at(2).to_i64 : 0_i64)\n"
    "  return b0 if (c2 & 0xC0) != 0x80\n"
    "  return ((b0 & 0x0F) << 12) | ((c1 & 0x3F) << 6) | (c2 & 0x3F) if b0 < 0xF0\n"
    "  c3 = (n > 3 ? s.byte_at(3).to_i64 : 0_i64)\n"
    "  return b0 if (c3 & 0xC0) != 0x80\n"
    "  ((b0 & 0x07) << 18) | ((c1 & 0x3F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F)\n"
    "end\n"
    "def sp_str_ord(s : SpStr) : Int64; sp_str_ord(s.to_s); end\n"
    "def sp_str_ord(s : String | SpStr) : Int64; sp_str_ord(s.to_s); end\n\n");

  /* Ruby's String#chop removes ONE character, except that a trailing "\r\n"
     goes as a pair -- which is exactly chomp's separator rule, then a
     character removed. Depends on sp_str_chomp, emitted alongside. */
  if (g.uses_str_chop) buf_puts(&b,
    "def sp_str_chop(s : String?) : String\n"
    "  s = s.not_nil!\n"
    "  return \"\" if s.bytesize == 0\n"
    "  t = sp_str_chomp(s)\n"
    "  return t if t.bytesize != s.bytesize\n"
    "  s.rchop\n"
    "end\n"
    "def sp_str_chop(s : SpStr) : String; sp_str_chop(s.to_s); end\n"
    "def sp_str_chop(s : String | SpStr) : String; sp_str_chop(s.to_s); end\n\n");

  /* `<<` on a boxed value (see cr_emit_poly_call): the String arm is the one
     sp_scalar_send already had; the SpStr arm appends in place, as Ruby's
     String#<< does for a mutable buffer shared through a container. */
  if (g.uses_boxed_shovel) buf_puts(&b,
    "def sp_shovel_boxed(v : SpValue, x : SpValue) : SpValue\n"
    "  r = v.raw\n"
    "  if r.is_a?(SpStr)\n"
    "    r << sp_unbox_s(x)\n"
    "    sp_box(r)\n"
    "  elsif r.is_a?(SpBox)\n"
    "    # A boxed Array(SpValue) is a container held in a widened slot: Ruby's\n"
    "    # `<<` appends to THAT array (the slot sees it), so append in place. Any\n"
    "    # other boxed value keeps the scalar dispatch.\n"
    "    case av = r.val\n"
    "    when Array(SpValue)\n"
    "      av << x\n"
    "      sp_box(av)\n"
    "    else\n"
    "      sp_scalar_send(r, \"<<\", [x])\n"
    "    end\n"
    "  else\n"
    "    sp_scalar_send(r, \"<<\", [x])\n"
    "  end\n"
    "end\n"
    "def sp_shovel_boxed(v : SpStr, x : SpValue) : SpValue\n"
    "  v << sp_unbox_s(x)\n"
    "  sp_box(v)\n"
    "end\n\n");

  /* Element stores into a receiver whose emitted array type is not statically
     known (see the push/insert arms in cr_emit_call). Crystal's overload
     resolution keeps a concrete element type and boxes only for the boxed
     carrier, so no static element-type guess is needed. */
  /* Ruby's sort_by: the key block runs once per element in input order, the sort
     is stable, and an incomparable key pair raises ArgumentError. The index is
     the stability tiebreak. */
  if (g.uses_sort_by_any) buf_puts(&b,
    "def sp_sort_by_any(a : Array(E), &block : E -> K) : Array(E) forall E, K\n"
    "  a.map_with_index { |e, i| {block.call(e), i, e} }\n"
    "   .sort { |x, y| r = sp_cmp_any(x[0], y[0]); r != 0 ? r : (x[1] <=> y[1]) }\n"
    "   .map { |t| t[2] }\n"
    "end\n\n");

  /* The comparator sort/min/max over a poly array use: Ruby's `<=>` semantics,
     with the ArgumentError Ruby raises for two incomparable values. */
  if (g.uses_cmp_any) buf_puts(&b,
    "def sp_cmp_any(x, y) : Int32\n"
    "  if x.is_a?(Array) && y.is_a?(Array)\n"
    "    n = x.size < y.size ? x.size : y.size\n"
    "    i = 0\n"
    "    while i < n\n"
    "      r = sp_cmp_any(x[i], y[i])\n"
    "      return r unless r == 0\n"
    "      i += 1\n"
    "    end\n"
    "    return x.size <=> y.size\n"
    "  elsif x.is_a?(Time) && y.is_a?(Time)\n"
    "    # Ruby's Time#<=> is the instant comparison; Crystal's is the same.\n"
    "    return x <=> y\n"
    "  elsif x.is_a?(String) && y.is_a?(String)\n"
    "    return x <=> y\n"
    "  elsif x.is_a?(Symbol) && y.is_a?(Symbol)\n"
    "    return x <=> y\n"
    "  elsif (x.is_a?(Int) || x.is_a?(Float)) && (y.is_a?(Int) || y.is_a?(Float))\n"
    "    xi = x.is_a?(Int) ? x.to_i64 : x.to_f64\n"
    "    yi = y.is_a?(Int) ? y.to_i64 : y.to_f64\n"
    "    return xi <=> yi if xi.is_a?(Int64) && yi.is_a?(Int64)\n"
    "    r = xi.to_f64 <=> yi.to_f64\n"
    "    return r unless r.nil?\n"
    "  end\n"
    "  raise ArgumentError.new(\"comparison of #{sp_ruby_class_name(x)} with #{sp_ruby_class_name(y)} failed\")\n"
    "end\n\n");

  /* `equal?`: identity. Crystal's `same?` is reference identity and its `==`
     on a value type is the value comparison, so one helper covers both and the
     class check keeps `1.equal?(1.0)` false, as Ruby answers. */
  /* Ruby's String#slice!: cut [i, n) out of the mutable buffer and answer it. */
  if (g.uses_str_slice_bang) buf_puts(&b,
    "def sp_str_bang_cut(s : SpStr, i : Int64, n : Int64) : String?\n"
    "  str = s.to_s\n"
    "  return nil if n < 0 || i < 0 || i > str.size\n"
    "  m = str.size - i\n"
    "  n = m if n > m\n"
    "  out = str[i, n]\n"
    "  s.replace(str[0, i] + str[(i + n)..])\n"
    "  out\n"
    "end\n"
    "def sp_str_slice_bang_i(s : SpStr, idx) : String?\n"
    "  str = s.to_s\n"
    "  i = idx.to_i64\n"
    "  i += str.size if i < 0\n"
    "  sp_str_bang_cut(s, i, 1_i64)\n"
    "end\n"
    "def sp_str_slice_bang2(s : SpStr, start, len) : String?\n"
    "  str = s.to_s\n"
    "  i = start.to_i64\n"
    "  i += str.size if i < 0\n"
    "  sp_str_bang_cut(s, i, len.to_i64)\n"
    "end\n"
    "def sp_str_slice_bang_s(s : SpStr, sub : String) : String?\n"
    "  str = s.to_s\n"
    "  i = str.index(sub)\n"
    "  return nil if i.nil?\n"
    "  sp_str_bang_cut(s, i.to_i64, sub.size.to_i64)\n"
    "end\n"
    "def sp_str_slice_bang_r(s : SpStr, r : Range) : String?\n"
    "  str = s.to_s\n"
    "  from = r.begin.try(&.to_i64) || 0_i64\n"
    "  from += str.size if from < 0\n"
    "  te = r.end.try(&.to_i64)\n"
    "  to = te.nil? ? str.size.to_i64 : te\n"
    "  to += str.size if to < 0\n"
    "  to -= 1 if r.excludes_end? && !te.nil?\n"
    "  sp_str_bang_cut(s, from, to - from + 1)\n"
    "end\n\n");

  /* Ruby's Array#slice!: remove the slice in place and answer it (nil when the
     start is out of range or the length is negative). */
  if (g.uses_slice_bang) buf_puts(&b,
    "def sp_slice_bang2(a : Array(T), start, len) : Array(T)? forall T\n"
    "  i = start.to_i64\n"
    "  i += a.size if i < 0\n"
    "  n = len.to_i64\n"
    "  return nil if n < 0 || i < 0 || i > a.size\n"
    "  m = a.size - i\n"
    "  n = m if n > m\n"
    "  r = Array(T).new(n)\n"
    "  k = 0_i64\n"
    "  while k < n\n"
    "    r << a[i + k]\n"
    "    k += 1\n"
    "  end\n"
    "  k = 0_i64\n"
    "  while k < n\n"
    "    a.delete_at(i)\n"
    "    k += 1\n"
    "  end\n"
    "  r\n"
    "end\n"
    "def sp_slice_bang_r(a : Array(T), r : Range) : Array(T)? forall T\n"
    "  from = r.begin.try(&.to_i64) || 0_i64\n"
    "  from += a.size if from < 0\n"
    "  te = r.end.try(&.to_i64)\n"
    "  to = te.nil? ? a.size.to_i64 : te\n"
    "  to += a.size if to < 0\n"
    "  to -= 1 if r.excludes_end? && !te.nil?\n"
    "  n = to - from + 1\n"
    "  return nil if n < 0 || from < 0 || from > a.size\n"
    "  m = a.size - from\n"
    "  n = m if n > m\n"
    "  r2 = Array(T).new(n)\n"
    "  k = 0_i64\n"
    "  while k < n\n"
    "    r2 << a[from + k]\n"
    "    k += 1\n"
    "  end\n"
    "  k = 0_i64\n"
    "  while k < n\n"
    "    a.delete_at(from)\n"
    "    k += 1\n"
    "  end\n"
    "  r2\n"
    "end\n\n");

  /* `then`/`yield_self`: yield the receiver, answer the block's value. */
  if (g.uses_then) buf_puts(&b,
    "def sp_then(x : T, &block : T -> U) : U forall T, U\n"
    "  yield x\n"
    "end\n\n");

  /* `eql?`: `==` with Ruby's numeric class strictness. */
  if (g.uses_eql) buf_puts(&b,
    "def sp_eql(a, b) : Bool\n"
    "  if (a.is_a?(Int) || a.is_a?(Float)) && (b.is_a?(Int) || b.is_a?(Float))\n"
    "    a.class == b.class && a == b\n"
    "  elsif a.is_a?(Range) && b.is_a?(Range)\n"
    "    # Ruby's Range#eql? compares the endpoints with eql? and the end\n"
    "    # exclusivity, so (0..1.0).eql?(0..1) is false while == answers true.\n"
    "    sp_eql(a.begin, b.begin) && sp_eql(a.end, b.end) &&\n"
    "      a.excludes_end? == b.excludes_end?\n"
    "  else\n"
    "    a == b\n"
    "  end\n"
    "end\n"
    /* Ruby's Array#eql? compares element-wise with eql? (class-strict: 1 is
       == to 1.0 but not eql?), while Crystal's Array#== compares with ==. A
       non-Array operand answers false -- Array#eql? does NOT defer to to_ary
       the way Array#== does. */
    "def sp_eql(a : Array, b : Array) : Bool\n"
    "  return false unless a.size == b.size\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    return false unless sp_eql(a[i], b[i])\n"
    "    i += 1\n"
    "  end\n"
    "  true\n"
    "end\n"
    "def sp_eql(a : Array, b) : Bool\n"
    "  false\n"
    "end\n\n");

  /* pop/shift on a concrete non-empty array: Ruby answers nil on empty,
     Crystal's `pop?`/`shift?` say the same with the element type kept. */
  if (g.uses_arr_pop2) buf_puts(&b,
    "def sp_arr_pop2(a : Array(T)) : T? forall T\n"
    "  a.pop?\n"
    "end\n"
    "def sp_arr_shift2(a : Array(T)) : T? forall T\n"
    "  a.shift?\n"
    "end\n\n");

  /* A multi-argument `concat`: Ruby snapshots every argument before appending,
     so an argument that aliases the receiver contributes its OLD contents. */
  if (g.uses_concat_n) buf_puts(&b,
    "def sp_concat_n(r, *args)\n"
    "  d = args.map { |x| x.dup }\n"
    "  d.each { |x| r.concat(x) }\n"
    "  r\n"
    "end\n\n");

  /* `concat` onto the boxed carrier: the argument's elements are boxed into
     the Array(SpValue) the receiver already is. Ruby answers the receiver. */
  /* IO#pid: Ruby raises IOError on a closed stream and answers nil for a
     regular file (child pids are not modelled). */
  if (g.uses_io_pid) buf_puts(&b,
    "# Ruby's IOError: Crystal spells the class IO::Error, which RENDERS as\n"
    "# \"IO::Error\" where Ruby prints \"IOError\" (a `$!.class` read prints the\n"
    "# Crystal name directly). A program-local subclass keeps the Ruby name.\n"
    "class IOError < IO::Error\n"
    "end\n"
    "def sp_io_pid(io) : Int64?\n"
    "  raise IOError.new(\"closed stream\") if io.closed?\n"
    "  nil\n"
    "end\n\n");

  if (g.uses_concat_any) buf_puts(&b,
    "def sp_concat_any(a : Array(SpValue), other : Array(T)) : Array(SpValue) forall T\n"
    "  other.each { |x| a << sp_box(x) }\n"
    "  a\n"
    "end\n"
    "# A byte source (String#bytes is Array(UInt8)) has no exact sp_box overload:\n"
    "# UInt8 implicitly casts to BOTH Int64 and Float64, which Crystal rejects as\n"
    "# ambiguous. The exact overload wins, and Ruby renders the byte as an\n"
    "# Integer, so it boxes through Int64.\n"
    "def sp_concat_any(a : Array(SpValue), other : Array(UInt8)) : Array(SpValue)\n"
    "  other.each { |x| a << sp_box(x.to_i64) }\n"
    "  a\n"
    "end\n\n");

  /* The multi-argument form onto the boxed carrier: same snapshot rule as
     sp_concat_n, and each source's elements are boxed. */
  if (g.uses_concat_n_any) buf_puts(&b,
    "def sp_concat_n_any(r : Array(SpValue), *args)\n"
    "  d = args.map { |x| x.dup }\n"
    "  d.each { |x| x.each { |e| r << sp_box(e) } }\n"
    "  r\n"
    "end\n\n");

  /* Ruby's Array#uniq/uniq! dedupe with hash+eql? (see the uniq arm). */
  if (g.uses_uniq_eql) buf_puts(&b,
    "def sp_uniq_eql(a : Array) : Array\n"
    "  r = Array(typeof(a[0])).new\n"
    "  a.each do |x|\n"
    "    hit = false\n"
    "    r.each do |y|\n"
    "      if sp_eql(x, y)\n"
    "        hit = true\n"
    "        break\n"
    "      end\n"
    "    end\n"
    "    r << x unless hit\n"
    "  end\n"
    "  r\n"
    "end\n\n");

  /* Dir.glob (see the Dir arm): Ruby's `[!...]` is a negated class, Crystal's
     glob reads `!` literally. Rewrite the class opener, keeping escapes. */
  if (g.uses_glob) buf_puts(&b,
    "def sp_glob_fix(p : String) : String\n"
    "  out = String::Builder.new\n"
    "  cs = p.chars\n"
    "  i = 0\n"
    "  while i < cs.size\n"
    "    c = cs[i]\n"
    "    if c == '\\\\' && i + 1 < cs.size\n"
    "      out << c << cs[i + 1]; i += 2; next\n"
    "    end\n"
    "    if c == '[' && i + 1 < cs.size && cs[i + 1] == '!'\n"
    "      out << \"[^\"; i += 2; next\n"
    "    end\n"
    "    out << c; i += 1\n"
    "  end\n"
    "  out.to_s\n"
    "end\n"
    "def sp_glob(pattern : String) : Array(String)\n"
    "  Dir.glob(sp_glob_fix(pattern)).sort\n"
    "end\n\n");

  /* Hash#count(item) (see cr_emit_call_special): Ruby counts entries whose
     [key, value] Array == the argument; Crystal's own count compares its
     Tuple entries, which never equal an Array. */
  if (g.uses_hash_count) buf_puts(&b,
    "def sp_array_eq(a : Array, x : Array) : Bool\n"
    "  a == x\n"
    "end\n"
    "def sp_array_eq(a : Array, x) : Bool\n"
    "  false\n"
    "end\n"
    "def sp_hash_count(h : Hash(K, V), x) : Int64 forall K, V\n"
    "  n = 0_i64\n"
    "  h.each { |k, v| n += 1 if sp_array_eq([k, v], x) }\n"
    "  n\n"
    "end\n\n");

  /* Ruby's Hash#slice / #except (see cr_emit_call_special). Keys are compared
     with sp_eql, Ruby's eql?+hash lookup, so a Float does not match an Integer
     key; slice answers the keys in ARGUMENT order (a repeated key lands once),
     except keeps the receiver's order. */
  if (g.uses_hash_slice) buf_puts(&b,
    "def sp_hash_slice(h : Hash(K, V), *keys) : Hash(K, V) forall K, V\n"
    "  r = Hash(K, V).new\n"
    "  keys.each do |k|\n"
    "    h.each { |hk, hv| r[hk] = hv if sp_eql(hk, k) }\n"
    "  end\n"
    "  r\n"
    "end\n\n");
  if (g.uses_hash_except) buf_puts(&b,
    "def sp_hash_except(h : Hash(K, V), *keys) : Hash(K, V) forall K, V\n"
    "  r = Hash(K, V).new\n"
    "  h.each { |hk, hv| r[hk] = hv unless keys.any? { |k| sp_eql(hk, k) } }\n"
    "  r\n"
    "end\n\n");
  if (g.uses_min_cmp) buf_puts(&b,
    "def sp_min_cmp(a : Array(T), &block : (T, T) -> Int32) : SpValue forall T\n"
    "  return SpValue.new(nil) if a.empty?\n"
    "  m = a[0]\n"
    "  a.each { |x| m = x if yield(x, m) < 0 }\n"
    "  sp_box(m)\n"
    "end\n"
    "def sp_max_cmp(a : Array(T), &block : (T, T) -> Int32) : SpValue forall T\n"
    "  return SpValue.new(nil) if a.empty?\n"
    "  m = a[0]\n"
    "  a.each { |x| m = x if yield(x, m) > 0 }\n"
    "  sp_box(m)\n"
    "end\n\n");
  if (g.uses_class_of_boxed) buf_puts(&b,
    "def sp_class_of_boxed(v : SpValue) : SpClassName\n"
    "  r = v.raw\n"
    "  r.is_a?(SpBox) ? sp_class_of(r.val) : sp_class_of(r)\n"
    "end\n\n");
  if (g.uses_ident) buf_puts(&b,
    "def sp_ident(a, b) : Bool\n"
    "  # A boxed operand carries the value; Ruby's equal? sees through the box\n"
    "  # (a global Array(SpValue) element read back is the same object).\n"
    "  if a.is_a?(SpValue) && !b.is_a?(SpValue)\n"
    "    return sp_ident(a.raw, b)\n"
    "  elsif b.is_a?(SpValue) && !a.is_a?(SpValue)\n"
    "    return sp_ident(a, b.raw)\n"
    "  end\n"
    "  if a.is_a?(Reference)\n"
    "    b.is_a?(Reference) ? a.same?(b) : false\n"
    "  else\n"
    "    b.is_a?(Reference) ? false : (a.class == b.class && a == b)\n"
    "  end\n"
    "end\n\n");

  /* catch/throw: the tag and value are boxed so one exception class serves
     every throw site. `catch` answers the block's value or the thrown value;
     a non-matching tag is re-raised to the next enclosing catch. */
  if (g.uses_catch) buf_puts(&b,
    "class SpThrow < Exception\n"
    "  getter tag : SpValue\n"
    "  getter val : SpValue\n"
    "  def initialize(@tag : SpValue, @val : SpValue)\n"
    "    super(\"uncaught throw\")\n"
    "  end\n"
    "end\n"
    "def sp_catch(tag : SpValue, &block : -> T) : SpValue forall T\n"
    "  begin\n"
    "    sp_box(yield)\n"
    "  rescue t : SpThrow\n"
    "    raise t unless t.tag == tag\n"
    "    t.val\n"
    "  end\n"
    "end\n\n");

  if (g.uses_store_any) buf_puts(&b,
    "def sp_store_any(a : Array(SpValue), x) : Nil\n"
    "  a << sp_box(x)\n"
    "end\n"
    "def sp_store_any(a : Array(T), x : T) : Nil forall T\n"
    "  a << x\n"
    "end\n"
    "def sp_store_insert_any(a : Array(SpValue), i, x)\n"
    "  a.insert(i, sp_box(x))\n"
    "  a\n"
    "end\n"
    "def sp_store_insert_any(a : Array(T), i, x : T) forall T\n"
    "  a.insert(i, x)\n"
    "  a\n"
    "end\n\n");

  /* No-argument dispatch on a boxed value (see cr_emit_call_special). */
  if (g.uses_send_any) buf_puts(&b,
    "def sp_send_any(v : SpValue, name : String) : SpValue\n"
    "  r = v.raw\n"
    "  return r.sp_send(name, [] of SpValue) if r.is_a?(SpObject)\n"
    "  raise ArgumentError.new(\"undefined method '#{name}' for #{sp_ruby_class_name(r)}\")\n"
    "end\n\n");

  /* to_s(base) on a boxed value (see cr_emit_call_special). */
  if (g.uses_to_s_base) buf_puts(&b,
    "def sp_to_s_base(x : SpValue, base) : String\n"
    "  r = x.raw\n"
    "  return r.to_s(base.to_i) if r.is_a?(Int)\n"
    "  raise ArgumentError.new(\"wrong number of arguments (given 1, expected 0)\")\n"
    "end\n\n");

  /* MatchData named-group read (see cr_emit_call_special). */
  if (g.uses_md_name) buf_puts(&b,
    "def sp_md_name(m : Regex::MatchData, name : String) : String?\n"
    "  raise IndexError.new(\"undefined group name reference: #{name}\") unless m.named_captures.has_key?(name)\n"
    "  m[name]?\n"
    "end\n\n");

  /* inject/reduce with a run-time operator name (see cr_emit_call_special). */
  if (g.uses_reduce_op) buf_puts(&b,
    "def sp_op_sym(v) : Symbol\n"
    "  case v\n"
    "  when Symbol then v\n"
    "  when String\n"
    "    case v\n"
    "    when \"+\" then :+\n"
    "    when \"-\" then :-\n"
    "    when \"*\" then :*\n"
    "    when \"/\" then :/\n"
    "    when \"&\" then :&\n"
    "    when \"|\" then :|\n"
    "    else raise TypeError.new(\"#{v.inspect} is not a symbol nor a string\")\n"
    "    end\n"
    "  else\n"
    "    raise TypeError.new(\"#{v.inspect} is not a symbol nor a string\")\n"
    "  end\n"
    "end\n"
    "def sp_reduce_op(a : Array(T), op) : SpValue forall T\n"
    "  sp_reduce_sym(a, sp_op_sym(op))\n"
    "end\n"
    "def sp_reduce_op(a : Array(T), init, op) : SpValue forall T\n"
    "  sp_reduce_sym(a, init, sp_op_sym(op))\n"
    "end\n"
    "def sp_reduce_op(h : Hash, op) : SpValue\n"
    "  sp_reduce_sym(h.to_a, sp_op_sym(op))\n"
    "end\n"
    "def sp_reduce_op(h : Hash, init, op) : SpValue\n"
    "  sp_reduce_sym(h.to_a, init, sp_op_sym(op))\n"
    "end\n\n");

  /* Array#values_at with Ruby's coercion (see cr_emit_call_special). */
  if (g.uses_values_at) buf_puts(&b,
    "def sp_values_at_i(v) : Int64\n"
    "  case v\n"
    "  when Int then v.to_i64\n"
    "  when Float then v.to_i64\n"
    "  when Nil then 0_i64\n"
    "  else raise TypeError.new(\"no implicit conversion of #{sp_ruby_class_name(v)} into Integer\")\n"
    "  end\n"
    "end\n"
    "def sp_values_at_one(a, v : Int, acc)\n"
    "  i = v.to_i64\n"
    "  i += a.size if i < 0\n"
    "  acc << (i >= 0 && i < a.size ? a[i] : nil)\n"
    "end\n"
    "def sp_values_at_one(a, v : Float, acc)\n"
    "  i = sp_values_at_i(v)\n"
    "  i += a.size if i < 0\n"
    "  acc << (i >= 0 && i < a.size ? a[i] : nil)\n"
    "end\n"
    "def sp_values_at_one(a, v : Range, acc)\n"
    "  from = v.begin.nil? ? 0_i64 : sp_values_at_i(v.begin)\n"
    "  to = v.end.nil? ? (a.size - 1).to_i64 : sp_values_at_i(v.end)\n"
    "  to -= 1 if v.excludes_end? && !v.end.nil?\n"
    "  from += a.size if from < 0\n"
    "  to += a.size if to < 0\n"
    "  i = from\n"
    "  while i <= to\n"
    "    acc << (i >= 0 && i < a.size ? a[i] : nil)\n"
    "    i += 1\n"
    "  end\n"
    "end\n"
    "def sp_values_at_one(a, v, acc)\n"
    "  raise TypeError.new(\"no implicit conversion of #{sp_ruby_class_name(v)} into Integer\")\n"
    "end\n"
    "def sp_arr_values_at(a : Array(T), *idx) : Array(T?) forall T\n"
    "  acc = Array(T?).new\n"
    "  idx.each { |v| sp_values_at_one(a, v, acc) }\n"
    "  acc\n"
    "end\n\n");

  /* Hash#values_at pads a missing key with nil (Crystal's answers a Tuple and
     raises), and Hash#fetch_values has no Crystal form: a missing key raises
     KeyError carrying that key unless a block answers it. Appended only when
     emitted (see cr_emit_call_special). */
  if (g.uses_hash_values_at) buf_puts(&b,
    "def sp_hash_values_at(h : Hash(K, V), ks : Array(K)) : Array(V?) forall K, V\n"
    "  acc = Array(V?).new\n"
    "  ks.each { |k| acc << (h.has_key?(k) ? h[k] : nil) }\n"
    "  acc\n"
    "end\n"
    "def sp_hash_values_at_present(h : Hash(K, V), ks : Array(K)) : Array(V) forall K, V\n"
    "  ks.map { |k| h[k] }\n"
    "end\n\n");
  if (g.uses_hash_fetch_values) buf_puts(&b,
    "def sp_hash_fetch_values(h : Hash(K, V), ks : Array(K)) : Array(V) forall K, V\n"
    "  acc = Array(V).new\n"
    "  ks.each { |k| acc << sp_hash_fetch(h, k) }\n"
    "  acc\n"
    "end\n"
    "def sp_hash_fetch_values(h : Hash(K, V), ks : Array(K), &block : K -> U) : Array(SpValue) forall K, V, U\n"
    "  acc = Array(SpValue).new\n"
    "  ks.each { |k| acc << (h.has_key?(k) ? sp_box(h[k]) : sp_box(block.call(k))) }\n"
    "  acc\n"
    "end\n\n");

  /* Time#round/floor/ceil to n decimal places of the second, in whole
     nanoseconds (Ruby rounds half away from zero). */
  /* CRuby's Time#iso8601 / #xmlschema / #rfc2822 (see cr_emit_call_special).
     Crystal's to_rfc3339 converts the instant to UTC and its %z answers
     "+0000" where RFC 2822 wants "-0000"; these build the CRuby text from the
     directives the strftime probe verified. Fraction digits truncate
     ("…123456789" with 3 → "123") and a count above nine appends zeros, as
     CRuby does (both probed). */
  if (g.uses_time_iso) buf_puts(&b,
    "def sp_time_iso(t : Time, digits : Int) : String\n"
    "  s = t.to_s(\"%Y-%m-%dT%H:%M:%S\")\n"
    "  n = digits.to_i\n"
    "  if n > 0\n"
    "    f = t.nanosecond.to_s.rjust(9, '0')\n"
    "    f += \"0\" * (n - 9) if n > 9\n"
    "    s += \".\" + f[0, n]\n"
    "  end\n"
    "  s += t.utc? ? \"Z\" : t.to_s(\"%:z\")\n"
    "  s\n"
    "end\n"
    "def sp_time_rfc2822(t : Time) : String\n"
    "  s = t.to_s(\"%a, %d %b %Y %H:%M:%S \")\n"
    "  s + (t.utc? ? \"-0000\" : t.to_s(\"%z\"))\n"
    "end\n\n");

  /* CRuby's Time#inspect (see cr_emit_call_special). Crystal's inspect ends a
     UTC instant with "Z" and a local one with "+09:00" and always prints nine
     subsecond digits; CRuby writes " UTC", " +0900", and trims trailing zeros.
     Probed against CRuby over utc / +09:00 / -05:00 / +05:30 / +00:00 instants
     and subsecond values from 1ns to 123456789ns. */
  if (g.uses_time_inspect) buf_puts(&b,
    "def sp_time_inspect(t : Time) : String\n"
    "  s = t.to_s(\"%Y-%m-%d %H:%M:%S\")\n"
    "  ns = t.nanosecond\n"
    "  if ns != 0\n"
    "    s += \".\" + ns.to_s.rjust(9, '0').rstrip('0')\n"
    "  end\n"
    "  if t.utc?\n"
    "    s += \" UTC\"\n"
    "  else\n"
    "    off = t.offset\n"
    "    a = off.abs\n"
    "    s += \" \" + (off < 0 ? \"-\" : \"+\") + (a // 3600).to_s.rjust(2, '0') + ((a % 3600) // 60).to_s.rjust(2, '0')\n"
    "  end\n"
    "  s\n"
    "end\n\n");

  if (g.uses_time_surface) buf_puts(&b,
    "def sp_time_round(t : Time, n : Int, mode : Int) : Time\n"
    "  nd = n.to_i64\n"
    "  return t if nd >= 9\n"
    "  unit = 10_i64 ** (9_i64 - nd)\n"
    "  total = t.to_unix * 1000000000_i64 + t.nanosecond\n"
    "  q = total // unit\n"
    "  r = total - q * unit\n"
    "  v = q * unit\n"
    "  if mode == 0\n"
    "    v += unit if r * 2 >= unit\n"
    "  elsif mode == 2\n"
    "    v += unit if r > 0\n"
    "  end\n"
    "  Time.unix_ns(v).in(t.location)\n"
    "end\n\n");

  /* Time compared with a non-Time object (see cr_emit_call_special). */
  if (g.uses_time_cmp) buf_puts(&b,
    "def sp_time_eq_other(t : Time, v) : Bool\n"
    "  false\n"
    "end\n"
    "def sp_time_cmp_nil(t : Time, v)\n"
    "  nil\n"
    "end\n"
    "def sp_time_cmp_fail(t : Time, v) : NoReturn\n"
    "  raise ArgumentError.new(\"comparison of Time with #{v.inspect} failed\")\n"
    "end\n\n");

  /* Time.utc/local/new field validation (see cr_emit_call_special). */
  if (g.uses_time_ctor) buf_puts(&b,
    "def sp_time_int(v) : Int64\n"
    "  case v\n"
    "  when Int then v.to_i64\n"
    "  when String\n"
    "    x = v.strip.to_i64?\n"
    "    raise ArgumentError.new(\"not a number\") if x.nil?\n"
    "    x\n"
    "  when Nil then 0_i64\n"
    "  else raise ArgumentError.new(\"not a number\")\n"
    "  end\n"
    "end\n"
    "def sp_time_month(v) : Int64\n"
    "  if v.is_a?(String) && v.size == 3\n"
    "    idx = %w(jan feb mar apr may jun jul aug sep oct nov dec).index(v.downcase)\n"
    "    return (idx + 1).to_i64 if idx\n"
    "  end\n"
    "  sp_time_int(v)\n"
    "end\n"
    "def sp_time_fields(m : Int, d : Int, h : Int, mi : Int, s : Int) : Nil\n"
    "  raise ArgumentError.new(\"mon out of range\") unless 1 <= m <= 12\n"
    "  raise ArgumentError.new(\"mday out of range\") unless 1 <= d <= 31\n"
    "  raise ArgumentError.new(\"hour out of range\") unless 0 <= h <= 23\n"
    "  raise ArgumentError.new(\"min out of range\") unless 0 <= mi <= 59\n"
    "  raise ArgumentError.new(\"sec out of range\") unless 0 <= s <= 60\n"
    "end\n"
    "def sp_time_utc(y, m, d = 1, h = 0, mi = 0, s = 0) : Time\n"
    "  yy = sp_time_int(y)\n"
    "  mm = sp_time_month(m)\n"
    "  dd = sp_time_int(d)\n"
    "  hh = sp_time_int(h)\n"
    "  ni = sp_time_int(mi)\n"
    "  ss = sp_time_int(s)\n"
    "  sp_time_fields(mm, dd, hh, ni, ss)\n"
    "  Time.utc(yy.to_i32, mm.to_i32, 1) + ((dd - 1) * 86400 + hh * 3600 + ni * 60 + ss).seconds\n"
    "end\n"
    "def sp_time_local(y, m, d = 1, h = 0, mi = 0, s = 0) : Time\n"
    "  yy = sp_time_int(y)\n"
    "  mm = sp_time_month(m)\n"
    "  dd = sp_time_int(d)\n"
    "  hh = sp_time_int(h)\n"
    "  ni = sp_time_int(mi)\n"
    "  ss = sp_time_int(s)\n"
    "  sp_time_fields(mm, dd, hh, ni, ss)\n"
    "  Time.local(yy.to_i32, mm.to_i32, 1) + ((dd - 1) * 86400 + hh * 3600 + ni * 60 + ss).seconds\n"
    "end\n\n");

  /* Math.<fn> argument coercion (see cr_emit_call_special). */
  if (g.uses_math_f) buf_puts(&b,
    "def sp_math_name(x) : String\n"
    "  return \"nil\" if x.nil?\n"
    "  sp_ruby_class_name(x)\n"
    "end\n"
    "def sp_math_f(x) : Float64\n"
    "  case x\n"
    "  when Int then x.to_f64\n"
    "  when Float then x\n"
    "  else raise TypeError.new(\"can't convert #{sp_math_name(x)} into Float\")\n"
    "  end\n"
    "end\n\n");

  /* Array#fill with Ruby's start coercion (see cr_emit_call_special). */
  if (g.uses_arr_fill) buf_puts(&b,
    "def sp_arr_fill_start(start) : Int64\n"
    "  case start\n"
    "  when Nil then 0_i64\n"
    "  when Int then start.to_i64\n"
    "  else raise TypeError.new(\"no implicit conversion of #{sp_ruby_class_name(start)} into Integer\")\n"
    "  end\n"
    "end\n"
    "def sp_fill_elem(a : Array(SpValue), v) : SpValue\n"
    "  sp_box(v)\n"
    "end\n"
    "def sp_fill_elem(a, v)\n"
    "  v\n"
    "end\n"
    "def sp_arr_fill(a : Array, value) : Array\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    a[i] = sp_fill_elem(a, value)\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n"
    "def sp_arr_fill(a : Array, value, start) : Array\n"
    "  s = sp_arr_fill_start(start)\n"
    "  s += a.size if s < 0\n"
    "  raise IndexError.new(\"index #{s} outside of array bounds\") if a.size > 0 && s > a.size\n"
    "  i = s\n"
    "  while i < a.size\n"
    "    a[i] = sp_fill_elem(a, value)\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n"
    /* Ruby's fill(value, range) fills every index IN the range, growing the
       array when the end is past it (`[1,2,3].fill(9, 0..9)` is ten 9s). A
       start past the end pads the gap with nil, which only a nilable element
       type can hold -- that overload is below; the general one raises rather
       than silently truncate. */
    "def sp_arr_fill(a : Array, value, start : Range) : Array\n"
    "  from = start.begin.nil? ? 0_i64 : sp_arr_fill_start(start.begin)\n"
    "  to = start.end.nil? ? (a.size - 1).to_i64 : sp_arr_fill_start(start.end)\n"
    "  to -= 1 if start.excludes_end? && !start.end.nil?\n"
    "  from += a.size if from < 0\n"
    "  to += a.size if to < 0\n"
    "  return a if to < 0 || from > to\n"
    "  if from > a.size\n"
    "    raise IndexError.new(\"fill start #{from} past the end of a #{a.size}-element array (Ruby pads the gap with nil)\") if from > a.size\n"
    "  end\n"
    "  i = from\n"
    "  while i <= to\n"
    "    if i < a.size\n"
    "      a[i] = sp_fill_elem(a, value)\n"
    "    else\n"
    "      a << sp_fill_elem(a, value)\n"
    "    end\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n"
    "def sp_arr_fill(a : Array, value, start, len) : Array\n"
    "  if start.is_a?(Range)\n"
    "    raise TypeError.new(\"no implicit conversion of Range into Integer\")\n"
    "  end\n"
    "  s = sp_arr_fill_start(start)\n"
    "  s += a.size if s < 0\n"
    "  raise IndexError.new(\"index #{s} outside of array bounds\") if a.size > 0 && s > a.size\n"
    "  n = len.nil? ? a.size - s : sp_arr_fill_start(len)\n"
    "  i = s\n"
    "  j = 0_i64\n"
    "  while i < a.size && j < n\n"
    "    a[i] = sp_fill_elem(a, value)\n"
    "    i += 1\n"
    "    j += 1\n"
    "  end\n"
    "  a\n"
    "end\n\n");

  /* map!/collect! writing back into an Array(SpValue) (see
     cr_emit_call_special). The scalar-element variants unbox the element the
     block reads (the declaration was widened for the block's foreign answer,
     but the block's own uses still need the original type). */
  if (g.uses_map_bang) buf_puts(&b,
    "def sp_map_bang_boxed(a : Array(SpValue)) : Array(SpValue)\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    a[i] = sp_box(yield a[i])\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n\n");
  if (g.map_bang_mask & 1) buf_puts(&b,
    "def sp_map_bang_boxed_i(a : Array(SpValue), &block : Int64 -> U) : Array(SpValue) forall U\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    a[i] = sp_box(yield sp_unbox_i(a[i]))\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n\n");
  if (g.map_bang_mask & 2) buf_puts(&b,
    "def sp_map_bang_boxed_s(a : Array(SpValue), &block : String -> U) : Array(SpValue) forall U\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    a[i] = sp_box(yield sp_unbox_s(a[i]))\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n\n");
  if (g.map_bang_mask & 4) buf_puts(&b,
    "def sp_map_bang_boxed_f(a : Array(SpValue), &block : Float64 -> U) : Array(SpValue) forall U\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    a[i] = sp_box(yield sp_unbox_f(a[i]))\n"
    "    i += 1\n"
    "  end\n"
    "  a\n"
    "end\n\n");

  /* Array#delete with a not-found block: Ruby deletes EVERY equal element and
     answers the last one, or the block's value (see cr_emit_call_special). */
  if (g.uses_arr_delete) buf_puts(&b,
    "def sp_arr_delete(a : Array, obj)\n"
    "  last = nil\n"
    "  found = false\n"
    "  i = 0\n"
    "  while i < a.size\n"
    "    if a[i] == obj\n"
    "      last = a[i]\n"
    "      found = true\n"
    "      a.delete_at(i)\n"
    "    else\n"
    "      i += 1\n"
    "    end\n"
    "  end\n"
    "  found ? last : yield obj\n"
    "end\n\n");

  /* Range#size with an infinite/endless end answers Float::INFINITY (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_range_size) buf_puts(&b,
    "def sp_range_size(r : Range) : Int64 | Float64\n"
    "  e = r.end\n"
    "  return Float64::INFINITY if e.nil?\n"
    "  return Float64::INFINITY if e.is_a?(Float) && e.infinite?\n"
    "  r.size.to_i64\n"
    "end\n\n");

  /* `sum` folded through the boxed add, for a block result (or element) that has
     no Crystal `zero` (see cr_emit_call_special). Appended only when used. */
  if (g.uses_sum_block) buf_puts(&b,
    "def sp_sum_boxed(xs) : SpValue\n"
    "  acc = sp_box(0)\n"
    "  xs.each do |x|\n"
    "    acc = sp_add_any(acc, sp_box(x))\n"
    "  end\n"
    "  acc\n"
    "end\n"
    "def sp_sum_seed_boxed(xs, init) : SpValue\n"
    "  acc = sp_box(init)\n"
    "  xs.each do |x|\n"
    "    acc = sp_add_any(acc, sp_box(x))\n"
    "  end\n"
    "  acc\n"
    "end\n"
    "def sp_sum_block(xs) : SpValue\n"
    "  acc = sp_box(0)\n"
    "  xs.each do |x|\n"
    "    acc = sp_add_any(acc, sp_box(yield x))\n"
    "  end\n"
    "  acc\n"
    "end\n\n");

  /* Hash#sum: Ruby folds [key, value] pairs from an Integer 0, so only an empty
     hash answers (see cr_emit_call_special). Appended only when used. */
  if (g.uses_hash_sum) buf_puts(&b,
    "def sp_hash_sum0(h : Hash) : SpValue\n"
    "  sp_hash_sum(h, 0)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : Int) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into Integer\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : Float) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into Float\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : String) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into String\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : SpStr) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into String\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : Symbol) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into Symbol\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : Bool) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into #{init ? \"TrueClass\" : \"FalseClass\"}\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n"
    "def sp_hash_sum(h : Hash, init : Nil) : SpValue\n"
    "  raise TypeError.new(\"Array can't be coerced into NilClass\") unless h.empty?\n"
    "  sp_box(init)\n"
    "end\n\n");

  /* File.basename(path, suffix): Ruby drops the last extension for ".*" and
     strips a literal suffix otherwise (see cr_emit_call_special). Appended only
     when used. */
  if (g.uses_file_basename2) buf_puts(&b,
    "def sp_file_basename2(path : String, suffix : String) : String\n"
    "  base = File.basename(path)\n"
    "  n = base.size\n"
    "  if suffix == \".*\"\n"
    "    dot = base.rindex('.')\n"
    "    n = dot if dot && dot > 0\n"
    "  elsif !suffix.empty? && n > suffix.size && base.ends_with?(suffix)\n"
    "    n -= suffix.size\n"
    "  end\n"
    "  n == base.size ? base : base[0, n]\n"
    "end\n\n");

  /* File.join: CRuby's one-separator rule plus Array flattening (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_file_join) buf_puts(&b,
    "def sp_file_join(parts : Array(String)) : String\n"
    "  out = \"\"\n"
    "  parts.each_with_index do |p, i|\n"
    "    if i > 0\n"
    "      if !out.empty? && out.ends_with?('/')\n"
    "        p = p.lstrip('/')\n"
    "      elsif !p.starts_with?('/')\n"
    "        out += \"/\"\n"
    "      end\n"
    "    end\n"
    "    out += p\n"
    "  end\n"
    "  out\n"
    "end\n"
    "def sp_file_join(*parts) : String\n"
    "  flat = Array(String).new\n"
    "  parts.each { |p| sp_file_join_add(flat, p) }\n"
    "  sp_file_join(flat)\n"
    "end\n"
    "def sp_file_join_add(flat : Array(String), p : String)\n"
    "  flat << p\n"
    "end\n"
    "def sp_file_join_add(flat : Array(String), p : Array)\n"
    "  p.each { |e| sp_file_join_add(flat, e) }\n"
    "end\n"
    "def sp_file_join_add(flat : Array(String), p)\n"
    "  if p.is_a?(String)\n"
    "    flat << p\n"
    "  else\n"
    "    raise TypeError.new(\"no implicit conversion of #{p.class} into String\")\n"
    "  end\n"
    "end\n\n");

  /* File.zero?/File.empty? answer false for a path that is not there, where
     Crystal's File.size raises (see cr_emit_call_special). Appended only when
     used. */
  if (g.uses_file_zero) buf_puts(&b,
    "def sp_file_zero(path : String) : Bool\n"
    "  File.size(path) == 0\n"
    "rescue\n"
    "  false\n"
    "end\n\n");

  /* File#reopen(File) with Ruby's IOError class/message (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_file_reopen) buf_puts(&b,
    "class IOError < IO::Error\n"
    "end\n"
    "\n"
    "def sp_file_reopen(f : File, g : File) : File\n"
    "  raise IOError.new(\"closed stream\") if f.closed? || g.closed?\n"
    "  f.reopen(g)\n"
    "end\n\n");

  /* The numeric walk for an all-digit String Range (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_str_digits) buf_puts(&b,
    "def sp_str_succ_digits(s : String) : String\n"
    "  chars = s.chars\n"
    "  i = chars.size - 1\n"
    "  while i >= 0\n"
    "    c = chars[i]\n"
    "    if c >= '0' && c < '9'\n"
    "      chars[i] = (c.ord + 1).chr\n"
    "      return chars.join\n"
    "    elsif c == '9'\n"
    "      chars[i] = '0'\n"
    "      i -= 1\n"
    "    else\n"
    "      return s\n"
    "    end\n"
    "  end\n"
    "  \"1\" + chars.join\n"
    "end\n"
    "\n"
    "def sp_str_upto_digits(lo : String, hi : String, excl : Bool) : Array(String)\n"
    "  out = [] of String\n"
    "  lim = hi.to_i64\n"
    "  s = lo\n"
    "  loop do\n"
    "    v = s.to_i64\n"
    "    break if excl ? v >= lim : v > lim\n"
    "    out << s\n"
    "    break if v == lim\n"
    "    s = sp_str_succ_digits(s)\n"
    "  end\n"
    "  out\n"
    "end\n\n");

  /* A String-range step with a literal non-positive count uses CRuby's rule
     (see cr_emit_call_special). Appended only when used. */
  if (g.uses_str_step0) buf_puts(&b,
    "def sp_str_range_step0(r : Range, by : Int, &) : Range\n"
    "  return r if by < 0 || r.begin.nil?\n"
    "  b = r.begin.not_nil!\n"
    "  e = r.end\n"
    "  if e.nil? || (r.exclusive? ? b < e : b <= e)\n"
    "    yield b\n"
    "  end\n"
    "  r\n"
    "end\n\n");

  /* A String#clamp(Range) names Ruby's exclusive-range error (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_clamp_str_range) buf_puts(&b,
    "def sp_clamp_str_range(s : String, r : Range) : String\n"
    "  if r.exclusive? && !r.end.nil?\n"
    "    raise ArgumentError.new(\"cannot clamp with an exclusive range\")\n"
    "  end\n"
    "  s.clamp(r)\n"
    "end\n\n");

  /* A two-bound String#clamp checks its bounds; Crystal's does not (see
     cr_emit_call_special). Appended only when used. */
  if (g.uses_clamp_str) buf_puts(&b,
    "def sp_clamp_str(s : String, lo : String, hi : String) : String\n"
    "  if lo > hi\n"
    "    raise ArgumentError.new(\"min argument must be less than or equal to max argument\")\n"
    "  end\n"
    "  s < lo ? lo : (s > hi ? hi : s)\n"
    "end\n\n");

  /* The nil-padding helper a zip-with-block emission needs (see
     cr_emit_call_special). Emitted only when such a call exists, so every other
     program's output stays byte-identical. Crystal resolves a top-level method
     regardless of its position, so appending it after the body is safe. */
  if (g.uses_zip_pad) buf_puts(&b,
    "def sp_zip_pad(a : Array(T), n : Int) : Array(T?) forall T\n"
    "  out = Array(T?).new(n, nil)\n"
    "  i = 0\n"
    "  while i < n && i < a.size\n"
    "    out[i] = a[i]\n"
    "    i += 1\n"
    "  end\n"
    "  out\n"
    "end\n\n");

  fprintf(stderr, "[spinel-crystal] classes=%d methods=%d poly_sites=%d unsupported=%d\n",
          g.nclasses, g.nmethods, g.poly_sites, g.unsupported);

  /* A construct outside the subset was seen: refuse rather than ship a binary
     whose `nil` placeholders stand in for real code. Anchored to the first
     offending node's Ruby line, matching the C backend's rejection discipline. */
  if (g.unsupported > 0) {
    char msg[256];
    snprintf(msg, sizeof msg, "%s (%d total outside the subset)", g.first_why, g.unsupported);
    unsupported_feature(c, g.first_unsup, msg);
  }

  free(g.locals.names);
  free(g.poly_arrays.names);
  free(g.poly_hashes.names);
  free(g.boxed_locals.names);
  free(g.spstr_locals.names);
  free(g.spstr_arrays.names);
  free(g.spstr_hashes.names);
  free(g.default_hashes.names);
  free(g.spstr_params.names);
  free(g.spstr_returns.names);
  free(g.spstr_maybe.names);
  free(g.spstr_ivars.names);
  free((void *)g.parent);
  comp_free(c);
  return b.p;
}
