// tests/test_ir.cpp
// The front-end stages on a small branching program, every expected value
// worked out by hand, and both readers on trimmed inputs.

#include "test_harness.h"
#include "ir/blocks.h"
#include "ir/liveness.h"
#include "ir/read_ll.h"
#include "ir/read_three_address.h"

#include <set>
#include <utility>

using std::vector;

namespace {

// s = 0; for (i = 0; i < 10; i++) s += i;
// r = s < 0 ? -s : s;  s = r;  t = s + i;
const char *kProgram =
    "Start:\n"                // 0
    "assign, i, 0,\n"         // 1
    "assign, s, 0,\n"         // 2
    "Loop:\n"                 // 3
    "brgeq, i, 10, Done,\n"   // 4
    "add, s, s, i,\n"         // 5
    "add, i, i, 1,\n"         // 6
    "goto, Loop, ,\n"         // 7
    "Done:\n"                 // 8
    "brneg, s, 0, Neg,\n"     // 9
    "assign, r, s,\n"         // 10
    "goto, End, ,\n"          // 11
    "Neg:\n"                  // 12
    "sub, r, 0, s,\n"         // 13
    "End:\n"                  // 14
    "assign, s, r,\n"         // 15
    "add, t, s, i,\n"         // 16
    "return, , ,\n";          // 17

using Sets = vector<std::set<string>>;

} // namespace

// basic_blocks / control_flow_graph

TEST(ir, basic_blocks_start_at_labels_and_after_branches)
{
    const ir::Function f = ir::read_three_address(kProgram);
    CHECK_VEC(ir::basic_blocks(f), {0, 1, 1, 0, 2, 3, 3, 3, 0, 4, 5, 5, 0, 6, 0, 7, 7, 7});  // labels belong to no block
}

TEST(ir, cfg_follows_branches_gotos_and_fall_through)
{
    const ir::Function f = ir::read_three_address(kProgram);
    const vector<std::pair<int, int>> cfg = ir::control_flow_graph(f, ir::basic_blocks(f));

    // B3 -> B2 is the loop's back edge; B6 falls through the End label into B7.
    CHECK(cfg == (vector<std::pair<int, int>>{{1, 2}, {2, 4}, {2, 3}, {3, 2}, {4, 6}, {4, 5}, {5, 7}, {6, 7}}));
}

// liveness

TEST(ir, live_out_reaches_a_fixed_point_around_the_loop)
{
    const ir::Function f = ir::read_three_address(kProgram);
    const Sets expected = {
        {}, {"i"}, {"i", "s"}, {}, {"i", "s"}, {"i", "s"}, {"i", "s"}, {"i", "s"}, {},
        {"i", "s"}, {"i", "r"}, {"i", "r"}, {}, {"i", "r"}, {}, {"i", "s"}, {}, {}};
    CHECK(ir::liveness(f).live_out == expected);  // t is never read, so line 16 has nothing live after it
}

TEST(ir, live_in_adds_uses_to_what_survives_the_definition)
{
    const ir::Function f = ir::read_three_address(kProgram);
    const Sets expected = {
        {}, {}, {"i"}, {}, {"i", "s"}, {"i", "s"}, {"i", "s"}, {"i", "s"}, {},
        {"i", "s"}, {"i", "s"}, {"i", "r"}, {}, {"i", "s"}, {}, {"i", "r"}, {"i", "s"}, {}};
    CHECK(ir::liveness(f).live_in == expected);
}

// webs / interference_graph

TEST(ir, webs_join_definitions_that_share_a_use)
{
    const ir::Function f = ir::read_three_address(kProgram);
    const vector<ir::Web> ws = ir::webs(f, ir::liveness(f));

    // Both definitions of i reach the loop test, and both of r reach line 15,
    // so each is one web. s is defined again at 15 with no path back, which
    // starts s2. t is never read, so its definition starts no web.
    const std::pair<const char *, vector<int>> expected[] = {
        {"i1", {1, 2, 4, 5, 6, 7, 9, 10, 11, 13, 15, 16}},
        {"s1", {2, 4, 5, 6, 7, 9, 10, 13}},
        {"s2", {15, 16}},
        {"r1", {10, 11, 13, 15}},
    };
    CHECK_EQ(ws.size(), (size_t)4);
    for (size_t k = 0; k < ws.size() && k < 4; ++k)
    {
        CHECK(ws[k].name == expected[k].first);
        CHECK_VEC(ws[k].lines, expected[k].second);
    }
}

TEST(ir, interference_joins_webs_live_at_the_same_line)
{
    const ir::Function f = ir::read_three_address(kProgram);
    const ir::Liveness lv = ir::liveness(f);
    const auto ig = ir::interference_graph(f, lv, ir::webs(f, lv));

    // i stays live to the end and meets every other web. s1 and r1 never share
    // a live set: at line 10, s is live on entry and r only on exit.
    CHECK(ig == (vector<std::pair<string, string>>{{"i1", "r1"}, {"i1", "s1"}, {"i1", "s2"}}));
}

// read_three_address / read_ll

TEST(ir, three_address_reader_assigns_operand_roles)
{
    const ir::Function f = ir::read_three_address("add, c, a, b,\nbrgt, b, 4, L,\ngoto, L, ,\n");

    CHECK(f.code[0].defs == vector<string>{"c"});
    CHECK(f.code[0].uses == (vector<string>{"a", "b"}));
    CHECK(f.code[1].uses == vector<string>{"b"});  // 4 is a constant
    CHECK(f.code[1].ends_block && f.code[1].falls_through);
    CHECK(f.code[2].ends_block && !f.code[2].falls_through);
}

TEST(ir, ll_reader_keeps_only_stack_accesses_and_control_flow)
{
    // Trimmed clang -O0 output for: if (a > 0) c = a + b;
    const char *ll =
        "define dso_local void @f(i32 noundef %a, i32 noundef %b) #0 {\n"
        "entry:\n"
        "  %a.addr = alloca i32, align 4\n"
        "  %b.addr = alloca i32, align 4\n"
        "  %c = alloca i32, align 4\n"
        "  store i32 %a, ptr %a.addr, align 4\n"
        "  store i32 %b, ptr %b.addr, align 4\n"
        "  %0 = load i32, ptr %a.addr, align 4\n"
        "  %cmp = icmp sgt i32 %0, 0\n"
        "  br i1 %cmp, label %if.then, label %if.end\n"
        "\n"
        "if.then:                                          ; preds = %entry\n"
        "  %1 = load i32, ptr %a.addr, align 4\n"
        "  %2 = load i32, ptr %b.addr, align 4\n"
        "  %add = add nsw i32 %1, %2\n"
        "  store i32 %add, ptr %c, align 4\n"
        "  br label %if.end\n"
        "\n"
        "if.end:                                           ; preds = %if.then, %entry\n"
        "  ret void\n"
        "}\n";

    const vector<ir::Function> fns = ir::read_ll(ll);
    CHECK_EQ(fns.size(), (size_t)1);
    CHECK(fns[0].name == "f");

    vector<string> trace;
    for (const ir::Instr &ins : fns[0].code) trace.push_back(ins.is_label ? ins.label + ":" : ins.text);
    const vector<string> expected = {
        "entry:", "store a", "store b", "load a", "br i1 %cmp, label %if.then, label %if.end",
        "if.then:", "load a", "load b", "store c", "br label %if.end",
        "if.end:", "ret void"};
    CHECK(trace == expected);

    const vector<std::pair<int, int>> cfg = ir::control_flow_graph(fns[0], ir::basic_blocks(fns[0]));
    CHECK(cfg == (vector<std::pair<int, int>>{{1, 2}, {1, 3}, {2, 3}}));
}

TEST(ir, three_address_reader_marks_variable_assigns_as_copies)
{
    const ir::Function f = ir::read_three_address("assign, d, b,\nassign, a, 1.0,\nadd, c, a, b,\n");

    CHECK_EQ(f.code[0].copy_src, 0);   // d = b, read on the same line
    CHECK_EQ(f.code[1].copy_src, -1);  // a constant is not a copy
    CHECK_EQ(f.code[2].copy_src, -1);
}

TEST(ir, ll_reader_marks_a_stored_load_as_a_copy)
{
    // clang 17 -O0 for: void f(int a) { int b, c; int arr[2]; b = a; arr[0] = a; c = arr[1]; }
    const char *ll =
        "define dso_local void @f(i32 noundef %a) #0 {\n"
        "entry:\n"
        "  %a.addr = alloca i32, align 4\n"
        "  %b = alloca i32, align 4\n"
        "  %c = alloca i32, align 4\n"
        "  %arr = alloca [2 x i32], align 4\n"
        "  store i32 %a, ptr %a.addr, align 4\n"
        "  %0 = load i32, ptr %a.addr, align 4\n"
        "  store i32 %0, ptr %b, align 4\n"
        "  %1 = load i32, ptr %a.addr, align 4\n"
        "  %arrayidx = getelementptr inbounds [2 x i32], ptr %arr, i64 0, i64 0\n"
        "  store i32 %1, ptr %arrayidx, align 4\n"
        "  %arrayidx1 = getelementptr inbounds [2 x i32], ptr %arr, i64 0, i64 1\n"
        "  %2 = load i32, ptr %arrayidx1, align 4\n"
        "  store i32 %2, ptr %c, align 4\n"
        "  ret void\n"
        "}\n";

    const vector<ir::Instr> &code = ir::read_ll(ll)[0].code;

    vector<string> trace;
    for (const ir::Instr &ins : code) trace.push_back(ins.is_label ? ins.label + ":" : ins.text);
    CHECK(trace == (vector<string>{"entry:", "store a", "load a", "store b", "load a", "store arr", "load arr", "store c", "ret void"}));

    CHECK_EQ(code[1].copy_src, -1);  // the parameter arrives in a register, not from a load
    CHECK_EQ(code[3].copy_src, 2);   // b = a
    CHECK_EQ(code[5].copy_src, -1);  // writing one element does not copy into the whole array
    CHECK_EQ(code[7].copy_src, -1);  // reading one element does not copy the whole array
}
