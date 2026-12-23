# Generate Workflow ASTs that match the source grammar

Fix the Workflow producers identified under **Fixing Code Generation** in `<VlppParser2 repo>/doc/planning/ToString_Simple/README.md`. A consumer must be able to inspect the intended literal, branch or declaration directly in the generated AST. Use the existing Workflow parser and `WfPrint` for regression tests. This task requires no new printer DSL.

## 1. Generate numeric literals with the right token kind

Use `<Workflow repo>/Source/Parser/Syntax/Lexer.txt` and `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` as the contract. `INTEGER` contains digits, `FLOAT` has digits on both sides of the decimal point, and a leading minus belongs to a unary expression.

- [ ] In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandBindExpression.cpp`, change the floating-point branch of `CreateDefaultValue` near lines 795–803. For both `float` and `double`, keep the outer `WfInferExpression` and its requested type. Store `0.0` in the `WfFloatingExpression`. An integral default must remain a `WfIntegerExpression` containing `0`.
- [ ] Exercise the shared default helper with both floating types and an integral control. Check representative uses in binding expansion, state machines and coroutines. GacUI also consumes this helper. Keep the correction in the shared producer.
- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_RpcAstHelpers.cpp`, fix `CreateInt` near lines 245–249. Keep zero and positive values as integer nodes. For `-7` produce `WfUnaryExpression(Negative, WfIntegerExpression("7"))`. Form the digits without overflowing on the minimum `vint`.
- [ ] Check collection bounds and the unknown-type return in `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc.cpp` near lines 836–837 and 1745. Exercise both ends of the collection range (`-7` and `-1`) and the unknown-type sentinel (`-100`) defined in `<Workflow repo>/Source/Library/Rpc/WfLibraryRpc.h`. Preserve the IDs, target types and lookup results.

For each representative value inspect the AST, print the expression and parse it back. Compare node classes, operators, literal spellings and the inferred type. Compile and evaluate the result. A signed token and a unary node can print the same digits. Coordinate narrow signed cases with the unary-minus fix in `<Workflow repo>/TODO_TASK2.md` if they expose the expected-type bug.

## 2. Put RPC statements in the blocks required by the grammar

Check `_If`, `_ElseStat`, `_SwitchCase`, `switch` and `try` in `<Workflow repo>/Source/Parser/Syntax/Syntax/Statements.txt`. Apply these rules while constructing both normal and JSON RPC modules.

| Destination | Required tree |
| --- | --- |
| `WfIfStatement::trueBranch` | A `WfBlockStatement` even for a single return, raise or assignment. |
| `WfIfStatement::falseBranch` | Absent, a block, or a direct `WfIfStatement` for an existing `else if` chain. |
| `WfSwitchCase::statement` and a present `defaultBranch` | A block for each body. Keep absent defaults absent. |
| `WfTryStatement::protectedStatement`, `catchStatement` and `finallyStatement` | A block for the protected body and each present handler. Preserve missing handlers and the catch name. |

- [ ] Audit `CreateIf`, `CreateTry`, `CreateTryCatch` and `AddSwitchCase` in `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_RpcAstHelpers.cpp` near lines 440–463 and 561–566. Reuse an existing block. Wrap a bare statement once. Check direct field assignments that bypass these helpers.
- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc.cpp` check method and event dispatch, interface and type tests, listener attachment, disconnected-wrapper guards and wrapper creation. Start at lines 794–801, 839–848, 867–878, 1245–1251, 1284, 1616–1617, 1710 and 1739–1741. At 904 and 963 put the dispatch switch inside the protected block.
- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc_JsonSerialization.cpp` check assignments, raises and returns near lines 295–298, 338–344, 797–825 and 1121–1124. Check the protected dispatch switches at 1170 and 1229.
- [ ] Exercise success and failure paths. Preserve the distinction between raising an unknown-ID error and setting `unknownId` for later handling. Verify early returns, exception propagation and cleanup still execute in the intended order.

## 3. Remove the JSON wrapper's keyword collision

- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc_JsonSerialization.cpp` replace generated local names spelled `object` with a fresh name that lexes as `NAME`. The lexer reserves `object` as `TYPE_OBJECT`. Check lines 663–678, 690–715, 767–773, 824, 831, 844 and 879–894.
- [ ] Update declarations, references and names passed as strings to helpers such as `AddRpcJsonStructFields` together. Verify name resolution in both serialization and deserialization. Preserve type uses of `object`, JSON keys such as `$` and `values`, serialized field names and protocol values.

## 4. Prove the generated trees work before and after analysis

- [ ] In `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestRpcCompile.cpp` inspect both results of `GenerateModuleRpc` and `GenerateModuleRpcJson` in `CompileRpcSample` before the wrapper trees are rebuilt. Cover direct field writes and helper-generated nodes. Include an existing block, an absent optional branch and a legal `else if` as controls.
- [ ] Use samples from `<Workflow repo>/Test/Resources/IndexRpc.txt` such as `Collection_Default` and `PropCached`. Print and reparse representative valid modules or isolated statements and expressions. Compare the affected grammar fields and order, ignoring source positions. Verify lookup, dispatch, JSON round trips and the indexed runtime results through the normal compiler and generated C++ tests.
- [ ] Keep the separate policy for internal names such as `Value<Cached>` and `Value<Available>` out of scope. Where those names prevent a whole-module reparse, still inspect the original AST and round-trip the legal parts independently. Do not disable lexer checks or rename synthetic members to make a test pass.
- [ ] Inspect the normal and JSON wrapper outputs in `<Workflow repo>/Test/Generated/RpcMetadata32` and `<Workflow repo>/Test/Generated/RpcMetadata64`. Check the generated text, metadata and code for unintended changes. Keep fixes in the producers and tests.

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh `CompilerTest_GenerateMetadata` when required by the project instructions, including the Win32 metadata needed for the 32-bit target. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.
