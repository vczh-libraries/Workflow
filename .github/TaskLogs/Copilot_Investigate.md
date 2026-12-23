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

- No.1 Give membership two primitive operands and print complete groups

## No.1 Give membership two primitive operands and print complete groups

The old production in `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` returns a primitive but accepts a full expression as its collection. A following operator can then extend the collection or act on the whole test. Move the production one level up to `_Exp0` and require `_ExpPrimitive` on both sides. This gives postfix operations to the operands and gives the enclosing expression any following binary operator. A prefix can still consume the test. The existing grouping rule admits explicit nesting and conditional collections.

Wrap each complete membership and conditional inside the location hooks of the two visitors in `<Workflow repo>/Source/Parser/WfExpression.cpp`. Grouping both expressions keeps the conditional on its original side of the operator and preserves the receiver in a call. Leave tokenization, the AST, public entry points, other uses of `in`, semantic checks and execution unchanged.

### Compatibility and manual follow-up

The authored cases in `<Workflow repo>/Test/Resources` use names, ranges, calls or already grouped expressions as operands. The other occurrences include let and loop delimiters, variant extraction and prose. The compiler constructs membership in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandNewCoroutineExpression.cpp` from a state reference and an inclusive range. Both fit the new rule. Compare both targets' generated logs for the coroutine and state machine cases as well as the direct samples.

For the separate update to `<WebsiteSource repo>/packages/website-doc2/src/articles/workflow/lang/expr_precedences.xml`, remove the two precedence-1 entries and the paragraph that describes the collection as a full expression. Insert non-associative membership between postfix and prefix, with both operands at precedence 1. Show `x in xs and ready`, `x in (ok ? xs : ys)`, `(a in b) in flags` and `a in (b not in c)`. Parenthesize the result before applying a postfix operation to it. This investigation stays in Workflow.

### CODE CHANGE
