# Generate Workflow ASTs that match the source grammar

Fix the Workflow producers identified under **Fixing Code Generation** in `<VlppParser2 repo>/doc/planning/ToString_Simple/README.md`. Limit the changes to numeric literals, RPC statement bodies and the JSON wrapper's local variable name.

## 1. Generate numeric literals with the right token kind

Use `<Workflow repo>/Source/Parser/Syntax/Lexer.txt` and `<Workflow repo>/Source/Parser/Syntax/Syntax/Expressions.txt` as the contract. `INTEGER` contains digits, `FLOAT` has digits on both sides of the decimal point, and a leading minus belongs to a unary expression.

- [ ] In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandBindExpression.cpp`, change the floating-point branch of `CreateDefaultValue` near lines 795–803. For both `float` and `double`, keep the outer `WfInferExpression` and its requested type. Store `0.0` in the `WfFloatingExpression`. An integral default must remain a `WfIntegerExpression` containing `0`.
- [ ] Exercise the shared default helper with both floating types and an integral control. Check representative uses in binding expansion, state machines and coroutines. GacUI also consumes this helper. Keep the correction in the shared producer.
- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_RpcAstHelpers.cpp`, fix `CreateInt` near lines 245–249. Keep zero and positive values as integer nodes. For `-7` produce `WfUnaryExpression(Negative, WfIntegerExpression("7"))`. Form the digits without overflowing on the minimum `vint`.
- [ ] Check collection bounds and the unknown-type return in `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc.cpp` near lines 836–837 and 1745. Exercise both ends of the collection range (`-7` and `-1`) and the unknown-type sentinel (`-100`) defined in `<Workflow repo>/Source/Library/Rpc/WfLibraryRpc.h`. Preserve the IDs, target types and lookup results.

Check the node class, operator and token spelling directly. A signed token and a unary node can print the same digits. The expected-type issue for narrow signed literals is tracked in `<Workflow repo>/TODO_TASK2.md`.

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

The lexer reserves `object` as `TYPE_OBJECT`. A variable declaration requires `NAME` after `var`, so `var object = ...;` cannot be parsed.

- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc_JsonSerialization.cpp` rename the generated local variable `object` to `jsonObject` in both serialization and deserialization. Check lines 663–678, 690–715, 767–773, 824, 831, 844 and 879–894.
- [ ] Update every reference to that local, including names passed as strings to helpers such as `AddRpcJsonStructFields`. For example, `rpcjson_Deserialize` should declare `var jsonObject = (node as (system::JsonObject^));`, test `jsonObject is not null` and iterate over `jsonObject.fields`.
- [ ] Preserve `object` in type positions, including the return type of `rpcjson_Deserialize`. Keep JSON keys such as `$` and `values`, serialized field names and protocol values unchanged.

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh `CompilerTest_GenerateMetadata` when required by the project instructions, including the Win32 metadata needed for the 32-bit target. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.
