# n143 MatchData#values_at — re-application kit (iteration 118 RECONCILIATION)

WHAT THIS FILE IS. Iteration 117 wrote a working `MatchData#values_at` rung (an
emitter arm plus a gated prelude block); the sandbox restored the tree to HEAD
mid-turn and the ~150 lines of C were LOST — only two small edits survived (the
`uses_md_values_at` flag and the removal of the
`{ TY_MATCHDATA, "values_at", ... }` row of `cr_missing_method`). Iteration 118
is a reconciliation turn: that half-state is **not committable** and was
**reverted**. This file is the archive for the next turn to rebuild from, so the
semantics do not have to be re-derived. The measured semantics are in
`2026-11-27-matchdata-values-at.md`; the PROVEN Crystal text is inlined below.

MEASURED THIS TURN (why the half-state cannot be committed). With the refusal
row removed and no arm, `bin/spinel` emits the call unchanged and the C-level
refusal silently disappears:

    bin/spinel --target crystal test/matchdata_values_at_range.rb -S
      -> rc 0, "unsupported=0", line 1866:
         p(sp_nil_recv(m, "values_at").values_at((1_i64..2_i64)))
    crystal build --release ... -> rc 1
      Error: undefined method 'values_at' for Regex::MatchData

So the row must be deleted in the SAME commit as the arm that claims every
`values_at` on a `TY_MATCHDATA` receiver (translate, or `cr_mark_unsupported` +
emit + `return 1`), never before it.

## Block 1 — the emitter arm

Insert in `cr_emit_call_special`, immediately before its final `return 0;`
(at HEAD `c6ea01a01` that is line ~46948; the arm just above it is the
`Integer.sqrt` one, ~46934–46946, which is the shape to imitate).

The API names that actually exist (an earlier draft of this note invented
`cr_sb_*` and a `needs_str` field on a buffer — there is no such API):

- `Buf` build idiom: `Buf keys; memset(&keys, 0, sizeof keys);` … `buf_puts(&keys, …)`
  / `buf_printf(&keys, …)` … `free(keys.p);` (see e.g. `cr_struct_elem_types`).
- emit an expression: `cr_emit_expr(g, argv[i], b)` (writes into the SAME `Buf`),
  receiver: `cr_emit_recv(g, recv, b)`.
- receiver kind: `comp_ntype(g->c, recv)`; argument kind: `comp_ntype(g->c, argv[i])`.
- refusal: `cr_mark_unsupported(g, id, "<reason naming the construct>")`, then
  emit a harmless `nil` (`buf_puts(b, "nil")`) and `return 1` so the call is
  CLAIMED and nothing falls through to the native spelling.
- a program method of that name on this receiver: `cr_user_method_ok(g, name, TY_MATCHDATA, 0)`.
- flag: `g->uses_md_values_at = 1;` (add the `int` field beside `uses_md_neg`,
  line ~1446 — that edit is what survived).

Gate (unchanged from iteration 117's design, which measured correct):

    recv >= 0 && name && sp_streq(name, "values_at") &&
    comp_ntype(g->c, recv) == TY_MATCHDATA &&
    !cr_user_method_ok(g, name, TY_MATCHDATA, 0)

Behaviour inside the arm:

- `argc == 0` → `Array(String | Nil).new`.
- Keys are emitted as ONE array literal — `(<recv>).sp_rb_values_at([k0, k1, …])`
  — because Ruby evaluates the whole argument list before resolving anything
  (`test/matchdata_values_at_arg_order` pins that with its `mark` side effects).
- Claimed key kinds: Integer, Float, Range, String, Symbol, a literal nil (it
  reaches the helper's conversion error), and a `TY_STRBUF` key spelled
  `(<expr>).to_s`. **Poly/unknown keys are ACCEPTED** — `test_matchdata_values_at_named`
  has `k = byname ? :y : 1`, whose union the helper's run-time `case` resolves.
- Refused BY NAME: a block on the call, a `splat` / `block_arg` / `forward_arg`
  / `forward_all` argument (`nt_flag(g->nt, argv[i], "splat")` etc.), a boxed key
  (`cr_node_is_spvalue(g, argv[i])` — the TypeError text needs Ruby's class name,
  which `SpValue` does not carry).
- The array literal's element type is widened with `String` / `Symbol` / `Int64`
  / `Float64` / `Range` only when a key of that kind is present, so a plain
  integer call stays `Array(Int64)` and Crystal can still type the call.
- If the receiver read may be a Tuple (a mixed-literal element select), append
  `.as(Regex::MatchData)` after the receiver — iteration 117's measured need.

## Block 2 — the gated prelude

Insert after the `if (g.uses_md_neg) buf_puts(&b, …);` block (HEAD line ~62004,
it closes at ~62008) and before the `uses_puts_array` block. Gate it on
`g.uses_md_values_at`. It emits the two exception classes Crystal does not ship
(`TypeError`, `RangeError`; `IndexError` and `ArgumentError` DO exist in
Crystal 1.19.1, and a duplicate declaration of a class is legal in Crystal —
existing gates do this at ~58666 and ~61493) plus the `Regex::MatchData` reopen.
Only a method OF THE TYPE can read `regex.name_table`, which is why this cannot
be a top-level helper.

Proven-compiling text (standalone probe; byte-identical to the four `.expected`
files except the two residuals below). Drop the `mark`/`p` lines — those are the
probe's driver, not the prelude.

    class TypeError < Exception
    end

    class RangeError < Exception
    end

    def sp_rng_txt(r) : String
      b = r.begin
      e = r.end
      "#{b.nil? ? "" : b}#{r.excludes_end? ? "..." : ".."}#{e.nil? ? "" : e}"
    end

    struct Regex::MatchData
      private def sp_va_index(v) : Int64
        case v
        when Int, Float then v.to_i64
        when Nil
          raise TypeError.new("no implicit conversion from nil to integer")
        else
          raise TypeError.new("no implicit conversion of #{v.class} into Integer")
        end
      end

      private def sp_va_at(i : Int) : String?
        tbl = regex.name_table
        if tbl.empty?
          self[i]?
        elsif i == 0
          self[0]?
        else
          g = tbl.keys[i - 1]?
          g.nil? ? nil : self[g]?
        end
      end

      def sp_rb_values_at(keys : Array) : Array(String | Nil)
        out = [] of String | Nil
        tbl = regex.name_table
        caps = named_captures
        n = 1 + (tbl.empty? ? size - 1 : tbl.size)
        keys.each do |k|
          case k
          when Nil
            raise TypeError.new("no implicit conversion from nil to integer")
          when Int, Float
            i = k.to_i64
            i += n if i < 0
            out << (i >= 0 && i < n ? sp_va_at(i) : nil)
          when Range
            lo = k.begin.nil? ? 0_i64 : sp_va_index(k.not_nil!.begin)
            if !k.begin.nil? && lo < 0
              lo += n
              if lo < 0
                raise RangeError.new("#{sp_rng_txt(k)} out of range")
              end
            end
            last = k.end.nil? ? (n - 1).to_i64 : sp_va_index(k.not_nil!.end)
            if !k.end.nil?
              last += n if last < 0
              last -= 1 if k.excludes_end?
            end
            lo.upto(last) { |i| out << (i >= 0 && i < n ? sp_va_at(i) : nil) }
          when String, Symbol
            s = k.to_s
            unless caps.has_key?(s)
              raise IndexError.new("undefined group name reference: #{s}")
            end
            out << caps[s]?
          else
            raise TypeError.new("no implicit conversion of #{k.class} into Integer")
          end
        end
        out
      end
    end

## Two residuals the next turn must close (both measured, neither is the helper's logic)

1. `#<RangeError: -6..2 out of range>` — the oracle prints a SPACE after the
   colon (`test/matchdata_values_at_open_range.rb.expected` lines 14–15,
   `test/matchdata_values_at_arg_order.rb.expected` line 2) where Crystal's
   default `Exception#inspect` renders `#<RangeError:-6..2 out of range>`.
   Give the EMITTED classes an `inspect(io : IO)` override; the existing idiom
   `def inspect(io : IO) : Nil` appears at ~56518, ~57215, ~61818, ~62204,
   ~64699, ~66084, ~67294.
2. The probe's own concatenation artifacts — it carried a trailing `mark 1` that
   is not in `matchdata_values_at_open_range.rb` and omitted the two `[k]` lines
   of `poly_va` (those go through the existing `[]` arm, not this one). Diff
   against each program's OWN `.expected`, never a concatenation.

## Verification checklist for the re-application

    make -j"$(nproc)" bin/spinel          # one build at a time
    for t in range named open_range arg_order; do
      bin/spinel --target crystal test/matchdata_values_at_$t.rb -S > ~/.cache/n143/$t.cr
      crystal build --release -o ~/.cache/n143/$t.bin ~/.cache/n143/$t.cr
      ~/.cache/n143/$t.bin > ~/.cache/n143/$t.out; diff -u test/matchdata_values_at_$t.rb.expected ~/.cache/n143/$t.out
    done
    bash scripts/crystal_emission_manifest.sh generate   # expect EXACTLY 4 new rows
    cp src/codegen_crystal.c ~/.cache/spinel-n143/codegen-backup.c   # immediately
    bash scripts/crystal_agent_gate.sh                 # setsid nohup, log under ~/.cache

Targets (4 programs, all refusing on this one reason at every site):
`test_matchdata_values_at_range`, `test_matchdata_values_at_named`,
`test_matchdata_values_at_open_range`, `test_matchdata_values_at_arg_order`.
Expected HEAD after landing: PASS 2,338 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 /
REFUSED 6,696, 2,463 emitted.
