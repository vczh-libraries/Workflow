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

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh metadata with `CompilerTest_GenerateMetadata` for Win32 and x64 after parser regeneration. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.
