# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

# Make Workflow membership tests non-associative

Give `in` and `not in` one place in the expression ladder. In `x in xs and ready` the final `and` belongs to the caller. To test membership in the result of a conditional, write `x in (ok ? xs : ys)`. The grammar should express both decisions so a printer can derive them from the operand rules.

Keep this task in Workflow. **Do not edit or regenerate the Workflow parser, grammar or fixtures under `<VlppParser2 repo>/Test/Source/BuiltIn-Workflow`.** That copy preserves the reproducers for the separate parser failure tracked in `<VlppParser2 repo>/TODO_TASK.md`.

## 1. Move the production and restrict both operands

- [ ] In `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` remove this clause from `_ExpPrimitive`.

```text
    ::= _ExpPrimitive : element _SetTestingOperator _Expression : collection as SetTestingExpression
```

- [ ] Insert the new clause immediately after `!_ExpPrimitive` in `_Exp0`. Keep all existing prefix alternatives.

```text
_Exp0
    ::= !_ExpPrimitive
    ::= _ExpPrimitive : element _SetTestingOperator _ExpPrimitive : collection as SetTestingExpression
    ::= "+" _Exp0 : operand as UnaryExpression {op = Positive}
    ...
```

- [ ] Preserve `_SetTestingOperator`, the `In` and `NotIn` enum assignments, `element` and `collection`, the public `_Expression` entry and the AST schema. Keep the grouping clause `"(" !_Expression ")"` in `_ExpPrimitive`. The two operand slots accept the same syntactic forms. The analyzer still determines which types support membership.
- [ ] Regenerate the Workflow parser using `<Tools repo>/Tools/GlrParserGen.exe` with the resolved absolute path to `<Workflow repo>/Source/Parser/Syntax/Parser.xml`. Follow `<Workflow repo>/Project.md`. Review the generated changes and leave imported libraries untouched.

Both changes matter. Restricting `collection` stops it from taking a following binary operator. Moving the result out of `_ExpPrimitive` prevents a second bare membership test or postfix call from taking the result as its receiver. In `x in f(y)` the call belongs to the collection. A call on the test itself requires `(x in f)(y)`.

### DETAILS

Postfix operators bind more tightly than membership. Membership binds more tightly than prefix operators because each prefix consumes another `_Exp0`. Parentheses admit a full expression in either operand without adding a node to the tree.

### VERIFICATION

- [ ] Check that `in` and `not in` share a single production for `SetTestingExpression`. Expect the parser tables in `<Workflow repo>/Source/Parser/Generated/WorkflowParser.cpp` to change. The lexer, public parser signatures and AST fields should stay unchanged.
- [ ] Check that the final Workflow build regenerates the same parser from the edited grammar. Leave dependency refresh to the build script. Verify that the separate built-in Workflow fixtures retain their original grammar.

## 2. Check the parse tree and diagnostics

- [ ] Add focused tests in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`. Follow the variant extraction tests for `ParseExpression`, `glr::InstallDefaultErrorMessageGenerator` and handler removal. Compare concrete node kinds, operator enums, child order and names. Require no diagnostics on accepted input. Exercise representative cases inside a module initializer as well.
- [ ] Check the following shapes. `In` and `NotIn` below denote `WfSetTestingExpression` with the corresponding `test`. These are syntax tests. A call on a Boolean or arithmetic on a membership result need not type-check.

| Input | Expected parse |
| --- | --- |
| `a in b and c`, `(a in b and c)` | `And(In(a,b),c)` |
| `a not in b or c` | `Or(NotIn(a,b),c)` |
| `a in (b and c) and d` | `And(In(a,And(b,c)),d)` |
| `a in b * c + d * e` | `Add(Mul(In(a,b),c),Mul(d,e))` |
| `a + b in c`, `(a + b) in c` | `Add(a,In(b,c))` and `In(Add(a,b),c)` respectively |
| `a in f(b).items[i]` | The call, member access and index all belong to `collection`. |
| `(a in f)(b)` | The call has `In(a,f)` as its function. |
| `not a in b`, `-a in b`, `(-a) in b` | `Not(In(a,b))`, `Negative(In(a,b))` and `In(Negative(a),b)` |
| `x in ok ? xs : ys`, `x in (ok ? xs : ys)` | The test is the condition in the first tree. The conditional is the collection in the second. |
| `x in (cast int[] v)` | The collection is a strong cast. |
| `(a in b) in flags`, `a in (b not in c)` | Explicit left and right nesting both parse. |
| `x not in range [lo, hi)`, `x in {1 2 3} of int[]` | Preserve the mixed range boundaries and the typed constructor respectively. |

- [ ] Require a normal syntax diagnostic and no escaping exception for `a in b in c`, all combinations of `in` and `not in` in that chain, `a in (b in c in d) * e`, `x in cast int[] v` and missing operands. A recovered tree with errors does not count as a successful parse.
- [ ] Keep controls for `variant in value` (`VariantExtract`), `let x = a in (x)` and `for (x in xs) {}`. They have their own uses of `in`. This change resolves the infix chain and leaves delimiter conflicts in other productions for separate analysis.

### DETAILS

The loop over indexed legal samples in `TestSamples.cpp` checks only for a non-null node. In the focused tests use `GetWorkflowParser()`, a fresh diagnostic list for each parse and the public helpers in `<Workflow repo>/Source/Parser/WfExpression.cpp`. Remove the handler before checking the result. Let internal parser exceptions fail the test.

### VERIFICATION

- [ ] Run both inputs from `<VlppParser2 repo>/TODO_TASK.md` through `ParseExpression` and through `ParseModule` in `module M; var x = ...;`. For `a in b * c + d * e` check the tree in the table both directly and in the variable's initializer (`WfVariableDeclaration::expression`). For `a in (b in c in d) * e` require a syntax diagnostic from both entry points. As a control, `a in (b in (c in d)) * e` must parse as `Mul(In(a,In(b,In(c,d))),e)`.
- [ ] Test missing operands separately with `in xs`, `not in xs`, `x in` and `x not in`. Reject `x in -y` and accept `x in (-y)`. For each rejection check that the parser reports invalid or incomplete input.
- [ ] Check `variant in x in xs` as `VariantExtract(In(x,xs))` and `(variant in x) in xs` as `In(VariantExtract(x),xs)`. Verify the let variable and body separately. Use `ParseStatement` for the loop and check a forward `WfForEachStatement` over `xs` with an empty block.
- [ ] Assert `And(And(ready,In(x,xs)),enabled)` directly. The Boolean result alone cannot distinguish the two groupings of `and`.

## 3. Preserve existing programs and printed trees

- [ ] Audit membership uses in Workflow sources, samples and generated inputs. When an existing program needs a non-primitive operand, group that operand at its source. Check the intended binding before changing a baseline. Record the precedence update for the manual maintained in `<WebsiteSource repo>/packages/website-doc2/src/articles/workflow/lang/expr_precedences.xml`.
- [ ] Exercise `<Workflow repo>/Test/Resources/Expression/SetIn.txt` and `<Workflow repo>/Test/Resources/Expression/SetNotIn.txt`, plus `<Workflow repo>/Test/Resources/Codegen/ElementInSet.txt` and `<Workflow repo>/Test/Resources/Codegen/VariantSetMembership.txt`. Verify collection, range and variant behavior, including evaluation counts, in the VM and generated C++. Include a Boolean expression such as `ready and x in xs and enabled` and a conditional collection with both branch values. Retain the analyzer's negative tests for invalid operand types.
- [ ] In `<Workflow repo>/Source/Parser/WfExpression.cpp` make `Visit(WfSetTestingExpression*)` and `Visit(WfIfExpression*)` each write one pair of parentheses around the entire expression, inside the existing `BeforePrint` and `AfterPrint` calls. Use the same fixed policy as unary and non-index binary expressions. No precedence analysis is needed in the handwritten printer. Wrapping just the membership test would still turn `x in (ok ? xs : ys)` into `(x in ok ? xs : ys)`, where the test becomes the condition.
- [ ] Parse, copy, print and reparse the cases below through both `WfPrint` writer overloads. Check the fixed spellings and compare trees independently of source ranges. Review the expected output changes even for standalone tests and conditionals.

| Input | Handwritten `WfPrint` output |
| --- | --- |
| `x in xs`, `x not in xs` | `(x in xs)`, `(x not in xs)` |
| `ok ? xs : ys` | `(ok ? xs : ys)` |
| `x in (ok ? xs : ys)` | `(x in (ok ? xs : ys))` |
| `x in ok ? xs : ys` | `((x in ok) ? xs : ys)` |
| `(a in b) in flags` | `((a in b) in flags)` |
| `a in (b not in c)` | `(a in (b not in c))` |
| `(a in f)(b)` | `(a in f)(b)` |

### DETAILS

The manual still lists both membership operators at precedence 1 and describes the collection as a full expression. In a separate WebsiteSource update, place non-associative membership between postfix and prefix operators. Both operands require precedence 1. Show explicit grouping for nested tests.

Keep the printing checks scoped to the table above. Two existing behaviors in `WfExpression.cpp` affect other syntax examples. The unary visitor emits `!` for `not`, and the range visitor chooses the closing delimiter from `beginBoundary`. Check unary negation and mixed boundaries directly on the parsed nodes.

### VERIFICATION

- [ ] Load `SetIn` and `SetNotIn` as syntax fixtures and check the operator and both names. For each printer case compare the original, `CopyExpression(expression, false)` and both diagnostic-free reparses. Use the compact JSON visitor in `TestSamples.cpp` with node types enabled and both range flags disabled. Require the exact spelling again on a second print.
- [ ] Give `glr::ParsingWriter` a `glr::ParsingGeneratedLocationRecorder` as in `<Workflow repo>/Source/Emitter/WfEmitter_Assembly.cpp`. In `(x in (ok ? xs : ys))` the inclusive membership span must cover the full output and the conditional span exactly `(ok ? xs : ys)`. In `(a in f)(b)` the membership span ends before the argument list.
- [ ] Add a focused Codegen sample and register it in `<Workflow repo>/Test/Resources/IndexCodegen.txt` following `<Workflow repo>/.github/Rules/new-sample.md`. Check a hit, a miss and each disabled guard with side-effect-free Boolean operands. The VM evaluates both sides of `and` while generated C++ uses `&&`. For `lo < hi`, verify that `range [lo, hi)` includes `lo` and excludes `hi`.
- [ ] Test `NextElement() in (ok ? HitList() : MissList())` separately. Return the same element each time and include it only in `HitList()`. For both values of `ok`, the result must equal `ok`. Check one element evaluation, one call to the selected function and zero calls to the other function per test.
- [ ] Preserve the indexed results for `ElementInSet` and `VariantSetMembership`. The latter has 61 checks and both evaluation counters reach 1 then 2. For the `A14_SetTesting*`, `A18_SetTesting*`, `A14_VariantSet*`, `A18_VariantSet*`, `J1_VariantSetMembership` and `J1_VariantNotInRange` cases in `<Workflow repo>/Test/Resources/IndexAnalyzerError.txt`, require successful parsing followed by the indexed semantic error code.
- [ ] Inspect `Parsing.Codegen.*.txt` and `Assembly.Codegen.*.txt` under `<Workflow repo>/Test/Generated/Workflow{32,64}`. Include the range test built by `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandNewCoroutineExpression.cpp` in `CoRawCoroutine` and the standalone conditional in `NamedLambda`. Expect grouping changes in printed text and instruction comments. Check instructions and runtime results separately.

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh metadata with `CompilerTest_GenerateMetadata` for Win32 and x64 after parser regeneration. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.

## REVIEW COMMENTS

# UPDATES

# TEST [CONFIRMED]

- Exercise the two ambiguity reproducers through both public entry points, including the variable initializer in `module M; var x = ...;`. Record the old behavior. Require the specified arithmetic tree, a syntax diagnostic for the nested bare chain and a successful explicitly grouped control. Remove the diagnostic handler after each parse. A recovered node does not excuse a diagnostic on valid input.
- Compare node types, operators, identifiers and ordered children across the precedence table, fixtures, variant, let and loop controls. Check invalid tokens and incomplete input separately, with no internal exceptions.
- For the eight printing cases, compare compact typed JSON without ranges across originals, copies and both reparses. Require exact text twice from both writers and inclusive generated ranges for the conditional, membership and call.
- Run the indexed analyzer failures and executable samples, including a new guard, half-open range and conditional evaluation regression. Check both targets' printed logs and instruction listings independently, then the VM and three generated C++ configurations, matching stdio pairs and TypeScript.
- Require both Debug verification and the full Workflow build. Compare the regenerated parser with the Debug input, inspect generated and release differences, and confirm the separate fixture remains intact.

### Reproduction on `63b1027a7`

From `<Workflow repo>/Test/UnitTest` with `$s` resolved to `<Workflow repo>/.github/Scripts`, ran `& "$s/copilotBuild.ps1" -Configuration Debug -Platform x64` and `& "$s/copilotExecute.ps1" -Mode UnitTest -Configuration Debug -Platform x64 -Executable $name` for LibraryTest and CompilerTest_LoadAndCompile. LibraryTest passed 21/21. A temporary probe in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp` recorded the exceptions separately so that one failure could not hide another. Both target passes reported 888/888 including the probe. Each of these calls escaped the parser with zero reported diagnostics.

| Input | ParseExpression | ParseModule with the same initializer |
| --- | --- | --- |
| `a in b * c + d * e` | Execution range starts past its end, traces 107 and 48 | Same failure, traces 114 and 55 |
| `a in (b in c in d) * e` | Missing ambiguity branches, `1@0..141@-0` | Same failure, `8@0..148@-1` |

The original parser accepted `x in -y` through both entry points. The printer emitted `x in xs`, `ok ? xs : ys` and `x in ok ? xs : ys` for the simple test, standalone conditional and conditional collection respectively. It lost the grouping of the last input.

Replaced the probe with assertions and rebuilt with zero warnings and errors. The two indexed syntax controls passed. On the first target the permanent regression stopped the compiler with exit 3 on `a in b and c` and the message `Unable to resolve ambiguity type from BinaryExpression and SetTestingExpression.` This run stopped before the compiler could repopulate its output folders. The checkpoint includes the tests and inputs and omits those temporary deletions.

# PROPOSALS

- No.1 Give membership two primitive operands and print complete groups [CONFIRMED]

## No.1 Give membership two primitive operands and print complete groups

The old production in `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` returns a primitive but accepts a full expression as its collection. A following operator can then extend the collection or act on the whole test. Move the production one level up to `_Exp0` and require `_ExpPrimitive` on both sides. This gives postfix operations to the operands and gives the enclosing expression any following binary operator. A prefix can still consume the test. The existing grouping rule admits explicit nesting and conditional collections.

Wrap each complete membership and conditional inside the location hooks of the two visitors in `<Workflow repo>/Source/Parser/WfExpression.cpp`. Grouping both expressions keeps the conditional on its original side of the operator and preserves the receiver in a call. Leave tokenization, the AST, public entry points, other uses of `in`, semantic checks and execution unchanged.

### Compatibility and manual follow-up

The authored cases in `<Workflow repo>/Test/Resources` use names, ranges, calls or already grouped expressions as operands. The other occurrences include let and loop delimiters, variant extraction and prose. The compiler constructs membership in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandNewCoroutineExpression.cpp` from a state reference and an inclusive range. Both fit the new rule. Compare both targets' generated logs for the coroutine and state machine cases as well as the direct samples.

For the separate update to `<WebsiteSource repo>/packages/website-doc2/src/articles/workflow/lang/expr_precedences.xml`, remove the two precedence-1 entries and the paragraph that describes the collection as a full expression. Insert non-associative membership between postfix and prefix, with both operands at precedence 1. Show `x in xs and ready`, `x in (ok ? xs : ys)`, `(a in b) in flags` and `a in (b not in c)`. Parenthesize the result before applying a postfix operation to it. This investigation stays in Workflow.

### CODE CHANGE

- In `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt`, move the shared membership clause directly after the primitive forwarding clause in `_Exp0` and change the collection to `_ExpPrimitive`. From `<Workflow repo>` run `& (Resolve-Path ../Tools/Tools/GlrParserGen.exe).Path (Resolve-Path Source/Parser/Syntax/Parser.xml).Path`.
- In `<Workflow repo>/Source/Parser/WfExpression.cpp`, write the opening and closing parentheses immediately inside the existing print hooks of the membership and conditional visitors.
- In `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`, use generated builders for independent expected trees, check each positive and negative expression in both contexts, and verify both writers and their recorded positions. Register `<Workflow repo>/Test/Resources/Codegen/MembershipPrecedence.txt` in the index and compiler project. Include the generated files in the corresponding shared projects and filters after generation.

The compiler produced a header and source pair for each target and merged them into `<Workflow repo>/Test/SourceCppGen`. The new sample declares no reflected type. Registered both merged files in `<Workflow repo>/Test/UnitTest/Generated_Cpp/Generated_Cpp.vcxitems` and its filters. Parsed both project files and both filters as XML and checked the six added references against existing files.

#### Verification commands

Resolve `$s = (Resolve-Path .github/Scripts).Path` and `$t = (Resolve-Path Test).Path` from `<Workflow repo>`. Run steps 1–4 from `<Workflow repo>/Test/UnitTest` with `$p` set to `Win32` and then `x64` for each build or project unless indicated.

1. Run `& "$s/copilotBuild.ps1" -Configuration Debug -Platform $p` for the solution.
2. Run `& "$s/copilotExecute.ps1" -Mode UnitTest -Executable $name -Configuration Debug -Platform $p` for LibraryTest, then CompilerTest_GenerateMetadata. Run the same command for CompilerTest_LoadAndCompile with `$p` set to `x64` only. Check both target passes and the C++ merge.
3. Repeat the solution build after generating and registering the C++ files. Use the same execution wrapper for RuntimeTest, CppTest, CppTest_Metaonly and CppTest_Reflection.
4. Run `& "$t/StartRpcStdio.ps1" "$t/StartRpcStdio_SharedMemspSkipList.txt" -Configuration Debug -Platform $p` for each matching pair.
5. In `<Workflow repo>/Test/TypeScript`, run `& "$t/TypeScript/prepare.ps1"`, then `npm run build`.
6. From `<Workflow repo>`, set `$build = (Resolve-Path ../Tools/Tools/Build.ps1).Path` and run `& $build -Project Workflow` without `-Fast`. Check the imported files, the generated parser and tests, and the release package.

#### Debug results

Both solution builds and both rebuilds finished with zero warnings and zero errors. Each unit test process exited 0 with no skipped files or memory leak reports. CompilerTest_LoadAndCompile ran on x64 and reported the two target suites separately.

| Project | Win32 | x64 |
| --- | ---: | ---: |
| LibraryTest | 21/21 | 21/21 |
| CompilerTest_GenerateMetadata | 2/2 | 2/2 |
| CompilerTest_LoadAndCompile by target | 909/909 | 909/909 |
| RuntimeTest | 290/290 | 290/290 |
| CppTest | 255/255 | 255/255 |
| CppTest_Metaonly | 255/255 | 255/255 |
| CppTest_Reflection | 255/255 | 255/255 |
| RpcStdioTest_Driver with matching service | 127/127 | 127/127 |

Each stdio run skipped only the three listed shared-memory fixtures. The expected and actual results matched in order. TypeScript preparation and `tsc --noEmit` exited 0.

#### Parser and printer review

- The new clause is the only complete `SetTestingExpression` production. The partial operator alternatives still assign `In` and `NotIn`. The grouping rule, prefix alternatives and public expression entry are intact. The generator updated the compressed tables and state labels in `<Workflow repo>/Source/Parser/Generated/WorkflowParser.cpp`. In `<Workflow repo>/Source/Parser/Generated/WorkflowParser.h`, only the internal starting state for `_Exp0` moved from 225 to 220. The signatures, lexer, assembler, AST and generated visitors did not change.
- The generated AST builders supply the expected node classes, enums, operand order and token values independently of the parser. The comparison retains node types and excludes both source range fields. All 27 expressions, including the two indexed fixtures, matched both directly and in the variable initializer. In particular the arithmetic case has two multiplications under addition, the left multiplication starts with the test, and the guard has a left-nested pair of `And` nodes. The explicitly grouped three-test control has multiplication at its root. The let declaration and body, forward loop and three variant extraction forms retain their own syntax.
- All eleven rejections gave syntax diagnostics through both entry points. The chains stop at the second operator's first token, including the inner `in` of the nested reproducer. Bare cast and minus stop at `cast` and `-`. Both missing-left forms stop at `in`. Both missing-right forms report incomplete expression input or the unexpected module semicolon. No internal exception escaped.
- Both writers matched all eight exact strings twice. Each original, unexpanded copy and pair of reparses had the same typed tree. The inclusive offsets of `(x in (ok ? xs : ys))` are 0–20 for the test and 6–19 for the conditional. In `(a in f)(b)`, the function covers 0–7 and the argument list starts at 8.

#### Compatibility and emitted code

- Each target retained the indexed semantic diagnostics for all 14 membership error cases. The first errors were A14 in seven cases, A18 in five and J1 in two. Each file had a membership node and reached analysis. Existing indexed executable results and the source samples did not need changes.
- Compared every changed line of the existing `Parsing.*.txt` and `Assembly.*.txt` files under `<Workflow repo>/Test/Generated/Workflow32` and `<Workflow repo>/Test/Generated/Workflow64` against `63b1027a7`. All differences were insertions of balanced parentheses. Per target, the changed parsing logs cover 28 Codegen, 16 AnalyzerError, two Expression and two RPC cases. The 625 changed lines in 28 Codegen and two RPC assembly listings are all instruction comments. No instruction or existing AST dump changed. The analyzer test logs also print their input before logging it, so both their Original and Printed sections reflect the new grouping.
- The generated state check in `CoRawCoroutine` now contains `(<co-state-before-pause> in range [3, 5])`. The recursive conditional in `NamedLambda` now has an outer pair around the entire conditional. Their instruction comments follow the new spelling. Their results stayed `[+0][-0][+1][-1][+2][-2][+3][-3][+4][-4][+Enough!][-5]` and `1, 1, 2, 3, 5`.
- All eight Debug executions across the two platforms and four backends matched `ElementInSet` with `true, false, true, false, true, false, false, true, true, false` and `VariantSetMembership` with 61 checks, including both counters at 1 and then 2. Existing generated C++ changed only to register the added sample in each test driver.
- All eight executions returned 14 for `MembershipPrecedence`. The four guard checks use pure operands. The VM uses two Boolean `OpAnd` instructions and C++ uses two `&&` operators. The range checks use `OpGE` and `OpLT` for both targets and equivalent comparisons in C++. The parsed upper boundary is exclusive and the upper endpoint misses. The existing range printer still closes this mixed interval with `]`, and the unary printer still writes `!` for `not`. Neither spelling is used to verify the parsed boundary or unary operator.
- Each conditional call reset the counters. The true branch found 7 with one element call, one hit-list call and no miss-list call. The false branch missed 7 with one element call, no hit-list call and one miss-list call. Both VM listings branch between the two list calls and C++ passes the conditional to `InSet`. The merged pair uses the native integer type.

#### Full Workflow build

After Debug and TypeScript verification, `& $build -Project Workflow` completed in 12 minutes 16 seconds with exit 0. It imported Vlpp, VlppOS, VlppRegex, VlppReflection and VlppParser2, regenerated the Workflow parser and rebuilt the Release solution for Win32 and x64. All 14 Release unit test invocations succeeded. The script prepared, installed and compiled the TypeScript package. The Release x64 stdio driver matched 127 expected results with only the three shared-memory exclusions. CodePack packaged Workflow and the Release x86 CppMerge rebuild succeeded.

- Compared SHA-256 hashes before and after the full build. All 19 generated parser files, 18 imported files and 169 new or changed generated test files matched the Debug inputs and outputs. Repeated the two target log checks after packaging. No reflection baseline, RPC metadata or TypeScript schema changed.
- The only package differences were in `<Workflow repo>/Release/VlppWorkflowCompiler.cpp` and `<Workflow repo>/Release/VlppWorkflowCompiler.h`. The 648 added and 652 removed lines matched the changes in the corresponding generated parser and handwritten printer files exactly.
- The separate `<VlppParser2 repo>/Test/Source/BuiltIn-Workflow` tree remained clean at tree ID `79ba8522e733456f22530e6868a90d8cfc68a816`. The 38 fixture files retained their content and modification times through the build. Its grammar still defines membership in `_ExpPrimitive` with `_Expression` as the collection.

### CONFIRMED

A membership expression can now receive a postfix operand on either side. It cannot serve as another bare operand or postfix receiver because only the grouping rule brings a complete test back into the primitive layer. Following arithmetic, Boolean and conditional operators therefore have a single place to attach in the tested inputs. Grouping the whole test and conditional during printing preserves both arrangements of the conditional as well as calls on a grouped test.

Both original failures are resolved in Workflow through both public entry points. The arithmetic input produces the requested tree and the inner ungrouped chain reports a syntax error. The review found no further implementation changes. Retained this proposal and its regressions. The independent trace failure in the old grammar and the manual edit remain separate work.
