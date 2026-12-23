# Fix three Workflow compiler and parser regressions

Reproduce each issue separately on the current checkout and add a regression at the failing layer. Keep the original input, record the diagnostic or incorrect behavior, then verify the corrected behavior and the controls below. The three issues come from **Known Issues** in `<Workflow repo>/TODO.md`.

## 1. Preserve the expected numeric type under unary minus

In a module beginning with `module M; using system::*;` compile each of these initializers independently. A previous Debug x64 run produced the following results.

| Declaration | Observed | Required |
| --- | --- | --- |
| `var x : Int8 = 7;` | Compiles | Keep the positive control. |
| `var x : Int8 = -7;` | A10 converting `Int64` to `Int8` | Compile with type `Int8` and value `-7`. |
| `var x = (-7) of Int8;` | Same A10 | Apply the type to the complete negative literal. |
| `var x : Single = -7.0;` | A10 converting `Double` to `Single` | Compile with type `Single` and value `-7.0`. |
| `var x : Int8 = -128;` | A10 | Accept the minimum signed value. |
| `var x : Int8 = -129;` | A10 | Reject the out-of-range value. Also reject positive `128`. |
| `var x = -7 of Int8;` | Compiles | Preserve the parse `-(7 of Int8)`. |
| `var x = -128 of Int8;` | A13 on `128` | Preserve the range check on the explicitly typed positive operand. |
| `var x = -7 as Int8;` | A12 | Keep the weak-cast restriction. `as` requires a pointer or nullable value type. |

- [ ] Trace the unary visitor in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ValidateSemantic_Expression.cpp`. It currently calls `GetExpressionType(manager, node->operand, 0)`. Check how the assignment or `of` context reaches literal resolution, how the result is cached and where numeric ranges are checked.
- [ ] Resolve a negative literal in its expected signed or floating type. Check the signed value as a whole so the extra negative endpoint is representable. Avoid overflowing an intermediate positive value, including at the widest signed width. Keep the sign on the unary node and the magnitude in the appropriate integer or floating token.
- [ ] Preserve unconstrained literal inference, the existing rules for nonliteral operands, rejection of unary minus on unsigned operands and ordinary implicit-conversion checks. Adding a general narrowing conversion would mask genuine errors.
- [ ] Test the numeric limits, expression type and evaluated result in the VM and generated C++. Exercise both 32-bit and 64-bit target data. Include the explicit `(-128) of Int8` counterpart to `-128 of Int8`. Check the literal and unary emitters if either backend disagrees with analysis.

This fix supports the negative RPC nodes in `<Workflow repo>/TODO_TASK1.md` and the typed numeric expressions in `<GacUI repo>/TODO_TASK.md`.

## 2. Report ambiguous membership expressions through the parser's error channel

Run both inputs through `vl::workflow::ParseExpression` and through `vl::workflow::ParseModule` as the initializer in `module M; var x = ...;`. The public entry points live in `<Workflow repo>/Source/Parser/WfExpression.cpp`. Keep these as parsing tests so unresolved names do not obscure the failure.

| Input | Previous internal failure |
| --- | --- |
| `a in b * c + d * e` | `Execution range starts past its end.` |
| `a in (b in c in d) * e` | `Missing ambiguity branches.` |

- [ ] Start with a fresh parser for each of the four combinations. Attach `vl::glr::InstallDefaultErrorMessageGenerator` and observe `OnError`. At Workflow `e973db3cc` both Debug and Release x64 let `vl::glr::automaton::TraceException` escape before reporting an error. Establish the current behavior with the imported parser.
- [ ] Trace the competing derivations and execution ranges in `ResolveAmbiguity/BuildExecutionOrder` in `<VlppParser2 repo>/Source/TraceManager/TmRa_BuildExecutionOrder.cpp`. Investigate both failure paths. The membership production in `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` accepts a full expression as its collection.
- [ ] Require a useful parsing diagnostic through the normal error channel for each ambiguous input, with the input location and no successful parse. No internal exception may reach the caller. Preserve ambiguity detection. Avoid selecting an arbitrary alternative or catching unrelated parser errors.
- [ ] Parse `a in (b * c + d * e)` and `(a in b) * c + d * e` successfully and check the different roots, membership and addition respectively. Include a grouped nested case such as `a in ((b in (c in d)) * e)`. After a failure, parse valid input with the same parser to check state cleanup.
- [ ] Add caller-level regression tests near the parser checks in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`. If the defect is in VlppParser2, fix and test it there, follow its verification and release process, then refresh the Workflow dependency through the normal import pipeline. The final Workflow build reimports the release. Keep changes out of hand-edited import and generated files.

## 3. Keep a let-bound name in scope in a property binding

The reported property value `let X = Y in (F(X.a.b.c))` produces `X does not exist in the current scope`. The historical comparison `F((let X = Y.a.b).c)` omits the `in (...)` required by the current grammar. Use legal controls to separate syntax, scope resolution and binding expansion.

- [ ] Construct observable objects for the `Y.a.b.c` chain, a function `F` accepting the leaf type and a destination property of the result type. There must be no surrounding symbol named `X`. Exercise the original property binding and its Workflow form `bind(let X = Y in (F(X.a.b.c)))`.
- [ ] Compare plain `let X = Y in (F(X.a.b.c))`, `bind(F(Y.a.b.c))` and `bind(F((let X = Y.a.b in (X)).c))`. If the standalone Workflow case passes, trace the expression generated for the actual property binding before deciding which layer needs a fix.
- [ ] Locate the first stage that loses the reference. Check the original lexical scope, dependency collection, renaming and replacement of cached expressions in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandBindExpression.cpp`. Verify that each copied use still resolves to its intended declaration or cached value. A reference to `X` outside the let body must still fail.
- [ ] Check both the initial value and updates. Change `c`, replace an intermediate object and then change the new leaf. The bound result must follow the new chain. Changes to the detached object or after closing the subscription must produce no further updates.
- [ ] Use `<Workflow repo>/Test/Resources/Codegen/BindLet.txt` and `<Workflow repo>/Test/Resources/Codegen/BindChainedObserve.txt` as examples. Preserve their indexed results. Add a focused regression for the failing shape and compare the observed values and callbacks in the VM and generated C++.

Register executable cases in `<Workflow repo>/Test/Resources/IndexCodegen.txt` and expected semantic failures in `<Workflow repo>/Test/Resources/IndexAnalyzerError.txt` following `<Workflow repo>/.github/Rules/new-sample.md`. Keep parsing failures separate from semantic errors.

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh `CompilerTest_GenerateMetadata` when required by the project instructions, including the Win32 metadata needed for the 32-bit target. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.
