# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

# Generate valid Workflow RPC blocks and JSON wrapper names

Fix the RPC producers identified under **Fixing Code Generation** in `<VlppParser2 repo>/doc/planning/ToString_Simple/README.md`. Limit the changes to statement bodies and the JSON wrapper's local variable name. Keep the numeric spellings produced by `CreateInt` and `CreateDefaultValue`. The printer handles compiler-built literals.

## 1. Put RPC statements in the blocks required by the grammar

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

### DETAILS

`CreateTryCatch` delegates to `CreateTry`. Apply the block rule once there. Both type-ID predicates assign case bodies directly, and all six switch defaults bypass `AddSwitchCase`. The method and event case builders already return blocks. Preserve their statements and order.

All four calls to `BuildDispatchChain` and `BuildDispatchChainJson` supply `unknownId`. The default sets the flag inside the protected block. Keep the raise after the entire `try` statement so an invalid ID cannot become a transported exception. Check the builders' unused empty-name path by inspection. It raises immediately.

### VERIFICATION

In `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestRpcCompile.cpp`, `LinkRpcSample` passes the original wrapper trees to the analyzer. A successful link can therefore miss malformed printed Workflow.

- [ ] Check both trees against the table before linking. Use `PrimitiveTypes` to check both Boolean assignment branches and the enum and struct switches without defaults.
- [ ] For each entry in `<Workflow repo>/Test/Resources/IndexRpc.txt`, inspect `Wrapper_<case>.txt` and `Wrapper_<case>_Json.txt` in `<Workflow repo>/Test/Generated/RpcMetadata{32,64}`. Both wrappers currently print `try` followed directly by `switch` in all 130 cases per target. Expect a single block around each protected switch. Leave synthetic names such as `Value<Cached>` and signed spellings such as `-100` intact.
- [ ] After `Rebuild`, check that switch expansion preserves each case block in the resulting `if` chain. In `GenerateAssembly`, check that `insBeforeCodegen` preserves available input positions and `insAfterCodegen` maps instructions to the emitted text. Synthetic nodes can lack input positions.
- [ ] Compare `Event`, `Inheritance_MethodException` and `Inheritance_EventException` with their indexed results. Check that method exceptions travel as `RpcException` and event exceptions as maps keyed by receiver ID.
- [ ] Check unknown IDs separately in normal and JSON dispatch. Expect a local raise and, for events, a reset of the suppression flag in `finally` before the raise. In `RequestService`, which declares no events, `InvokeEvent` should still raise directly.
- [ ] Include the Debug Win32 runs specified in `<Workflow repo>/Project.md` alongside Debug x64. Use `-Platform Win32` for the matching stdio pair. The final build runs stdio in Release x64.

## 2. Remove the JSON wrapper's keyword collision

The lexer reserves `object` as `TYPE_OBJECT`. A variable declaration requires `NAME` after `var`, so `var object = ...;` cannot be parsed.

- [ ] In `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc_JsonSerialization.cpp` rename the generated local variable `object` to `jsonObject` in both serialization and deserialization. Check lines 663–678, 690–715, 767–773, 824, 831, 844 and 879–894.
- [ ] Update every reference to that local, including names passed as strings to helpers such as `AddRpcJsonStructFields`. For example, `rpcjson_Deserialize` should declare `var jsonObject = (node as (system::JsonObject^));`, test `jsonObject is not null` and iterate over `jsonObject.fields`.
- [ ] Preserve `object` in type positions, including the return type of `rpcjson_Deserialize`. Keep JSON keys such as `$` and `values`, serialized field names and protocol values unchanged.

### DETAILS

The generator currently has six local declarations and 17 uses spelled `L"object"`. The list and map helpers at lines 686–716 and 827–856 have no callers. Audit their names in the source too. Keep the existing delegation to `JsonSerializePredefinedTypes` and `JsonDeserializePredefinedTypes`. Leave C++ parameter names and the `JSON object field not found` diagnostic alone.

### VERIFICATION

- [ ] Check each regenerated JSON wrapper against its previous output. The current index produces 142 `var object` declarations per target, four in `PrimitiveTypes`, ten in `StructTraversal` and one in each remaining case. Expect a one-for-one rename and no stale local references. Confirm that field accesses, returns and arguments resolve to the corresponding `jsonObject` after linking.
- [ ] In `RequestService`, check the weak cast, optional `$` lookup and fallback to predefined deserialization. In `StructTraversal`, check the typed struct casts, required field checks and tagged struct calls. Preserve the indexed results `Hello` and `28`, respectively. Compare `Metadata_<case>.txt` and `Serialization_<case>.d.ts` for both targets. Neither change should alter IDs or schemas.

## Acceptance

Run both stages for this task, in order, on the final implementation. Record the commands, configurations and results. If a fix changes the implementation, repeat the affected tests and the final build.

1. **Pass the full Debug x64 unit tests.** Follow `<Workflow repo>/Project.md` and the repository build and execution wrappers for `<Workflow repo>/Test/UnitTest/UnitTest.sln`.
   - Build and run `LibraryTest`. Refresh `CompilerTest_GenerateMetadata` when required by the project instructions, including the Win32 metadata needed for the 32-bit target. Run `CompilerTest_LoadAndCompile` on x64 and check both target outputs. Rebuild after generated C++ changes.
   - Run `RuntimeTest`, `CppTest`, `CppTest_Metaonly` and `CppTest_Reflection`. Run the Debug x64 `RpcStdioTest_Driver` with its matching `RpcStdioTest_Service` through `<Workflow repo>/Test/StartRpcStdio.ps1` using `<Workflow repo>/Test/StartRpcStdio_SharedMemspSkipList.txt`. Run `<Workflow repo>/Test/TypeScript/prepare.ps1` followed by `npm run build` in `<Workflow repo>/Test/TypeScript`.
   - Inspect failures, diagnostics and generated differences. Regenerate artifacts through the owning tools and verify the reason for each baseline change.
2. **Then pass `<Tools repo>/Tools/Build.ps1 -Project Workflow`** without `-Fast`. Invoke the script with `&` and its resolved absolute path. Verify the complete run succeeds, including dependency import, parser regeneration, tests and release. A passing Debug run alone leaves the task open.

## REVIEW COMMENTS

# UPDATES

# TEST [CONFIRMED]

- Traverse both generated modules for every indexed case before linking. Check each required block, allow an absent optional branch and a direct `else if`, and reject the reserved local name. Recheck case bodies in the lowered chain and resolve JSON local references after linking. Check instruction maps against a parsed service literal and emitted wrapper text.
- Compare every emitted wrapper with its previous version. Account for each new block and each renamed occurrence, preserving existing blocks, names, literals and dispatch order. Check the Boolean assignments and default-free switches in `PrimitiveTypes`, the weak cast and fallback in `RequestService`, and the typed and tagged paths in `StructTraversal`. Require identical metadata and TypeScript schemas.
- Run the indexed VM, generated C++ and stdio cases and inspect exception payloads. Invoke both versions of the callee operations directly with invalid IDs for `Event` and `RequestService`. Expect local exceptions and a clear suppression flag on return to the caller.
- Run the Debug solution and tests on Win32 and x64, including both metadata generators and the x64 compiler, followed by TypeScript verification and the full Workflow build.

The original 130 cases on each target contain 284 unblocked `try` / `switch` pairs across all 260 wrappers. The 142 reserved declarations per target include four in `PrimitiveTypes`, ten in `StructTraversal` and one in each other JSON wrapper. The count comes from scanning the indexed files before regeneration.

Debug Win32 and x64 built with zero errors and warnings. Both passed LibraryTest (21/21) and CompilerTest_GenerateMetadata (2/2). On Debug x64, CompilerTest_LoadAndCompile exited with code 3 at the first 32-bit RPC sample, `Collection_Default`. The pre-link assertion on `node->trueBranch.Cast<WfBlockStatement>()` failed. The first interface type check had a bare `return true`. The JSON wrapper also declared `var object`, but `<Workflow repo>/Source/Parser/Syntax/Lexer.txt` reserves that token and `<Workflow repo>/Source/Parser/Syntax/Syntax/Decls.txt` requires a name. The interrupted generator clears output directories at startup, so its temporary deletions are excluded from the reproduction checkpoint and will be regenerated by the compiler.

# PROPOSALS

- No.1 Construct grammar-valid RPC bodies and name the JSON local `jsonObject` [CONFIRMED]

## No.1 Construct grammar-valid RPC bodies and name the JSON local `jsonObject`

The grammar in `<Workflow repo>/Source/Parser/Syntax/Syntax/Statements.txt` requires blocks in the tested positions. The AST fields accept general statements, and linking the tree never asks the lexer or parser to validate the printed code. Normalize bodies at the shared construction points, leaving a direct nested `if` intact only on the false side. Route the two type predicates through the existing case helper and cover defaults explicitly. Both dispatch builders must keep their existing distinction between immediate errors and a deferred raise after cleanup.

Rename the six generated locals and their 17 uses, including names passed to field helpers and the unused collection paths. Keep the predefined serialization calls, type syntax, field names, diagnostics and numeric constructors unchanged. Compare regenerated files with the original revision and verify both test configurations before the full build.

### CODE CHANGE

- Add `EnsureBlock` in `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_RpcAstHelpers.h` and its implementation file. Pass through null and existing blocks, otherwise add exactly one statement to a new block. Apply it in `CreateIf`, `CreateTry` and `AddSwitchCase`. The delegated `CreateTryCatch` path needs no additional wrapper.
- Apply the same helper to all six explicit defaults in `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc.cpp` and `<Workflow repo>/Source/Analyzer/Rpc/WfAnalyzer_GenerateRpc_JsonSerialization.cpp`. Use `AddSwitchCase` for the two type predicates. Preserve method, event, listener and factory case blocks. Change the local name in the JSON producer only.

During review, a struct member named `jsonObject` was identified as a legal input. Its constructor key is a reference-shaped syntax node with no expression resolution. Limit the post-link binding check to resolved expressions and require a real local use in every JSON wrapper. Check the matching module index for the service literal in addition to its source text.

The tests in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestRpcCompile.cpp` use the generated traversal visitor before linking. For each saved switch, the post-link test walks the lowered chain after the selector temporary, compares case statement counts and checks the final default or its absence. The empty keyword switch in `RequestService` has just the selector. Both instruction maps need one entry per instruction. For the emitted `"Hello"` instruction, the input range must identify the same literal in the service source. For the generated `jsonObject` load, only the emitted range is required.

The VM test in `<Workflow repo>/Test/UnitTest/RuntimeTest/TestRuntime.cpp` loads callee operations directly for both transports. The test checks the exact nonfatal errors on invalid method and event IDs and reads the controller's event flag after the exception.

#### Output comparison

Compared all indexed files with `9b2113e0e` using the index in `<Workflow repo>/Test/Resources/IndexRpc.txt` and original blobs from `git cat-file --batch`. For each wrapper, insert one pair of braces at each formerly bare body in the expected lines. Compare the resulting lines in order, ignoring indentation and reversing only the JSON local rename. Check the identifier counts, dispatch order and JSON lookups separately.

| Check | 32-bit target | 64-bit target |
| --- | ---: | ---: |
| Matched normal and JSON wrappers | 260 | 260 |
| Protected switches with one enclosing block | 284 | 284 |
| Newly blocked if / else bodies | 889 / 6 | 889 / 6 |
| Newly blocked case / default bodies | 343 / 686 | 343 / 686 |
| Renamed declarations / references | 142 / 297 | 142 / 297 |
| Preserved `Value<Cached>` / `-100` spellings | 36 / 130 | 36 / 130 |
| Unchanged metadata / schemas | 130 / 130 | 130 / 130 |

The Boolean argument and result serializers in `PrimitiveTypes` assign true and false in separate blocks. Its enum and struct keyword switches retain no default. `RequestService` keeps the weak cast, optional `$` field and predefined fallback. `StructTraversal` keeps the three typed casts, five required-field checks and three tagged deserialization calls. The 260 assembly listings match after reversing the rename. The 390 target-specific and merged sample C++ sources and the ChatBot app source match after accounting for the new braces, indentation and rename.

Both dispatch builders still raise immediately when given an empty flag name, as verified by inspection. The four actual calls supply `unknownId`. Every protected default sets it and each raise follows the handlers. All 24 event switches per target reset suppression in `finally`. Event-free dispatchers raise directly.

#### Three-client check

From `<Workflow repo>/Test/UnitTest`, ran `& $execute -Mode CLI -Executable $app -Configuration Debug -Platform x64` with the resolved execution wrapper for ChatBotServer and three ChatBotClient sessions. Tom, Jerry and Spike joined in order. All four processes reported the same nine messages in three rounds and Jerry's departure. Stopping the server shut down Tom and Spike. All four exited with code 0.

#### Debug verification

The commands used resolved paths. From `<Workflow repo>`, set `$scripts = (Resolve-Path .github/Scripts).Path` and `$test = (Resolve-Path Test).Path`. The execution wrapper `$execute` is `"$scripts/copilotExecute.ps1"`. Run the following commands from `<Workflow repo>/Test/UnitTest` with `$platform` set to `Win32` and then `x64` for each step.

1. `& "$scripts/copilotBuild.ps1" -Configuration Debug -Platform $platform` built the solution. Both platforms also rebuilt successfully after C++ regeneration, with zero errors and warnings.
2. `& $execute -Mode UnitTest -Executable $name -Configuration Debug -Platform $platform` ran the projects in the table in order. CompilerTest_LoadAndCompile ran on the x64 host for both targets. Its second run, after the test refinement, produced identical merged sources. Both compiler summaries precede the merge log. All final Debug unit test invocations returned zero with no skipped test files or leak dumps.
3. `& "$test/StartRpcStdio.ps1" "$test/StartRpcStdio_SharedMemspSkipList.txt" -Configuration Debug -Platform $platform` passed all 127 cross-process cases on each matching driver and service pair. Only the three shared-memory fixtures were skipped.
4. From `<Workflow repo>/Test/TypeScript`, `& "$test/TypeScript/prepare.ps1"` followed by `npm run build` passed with no TypeScript diagnostics.

| Project | Win32 | x64 |
| --- | ---: | ---: |
| LibraryTest | 21/21 | 21/21 |
| CompilerTest_GenerateMetadata | 2/2 | 2/2 |
| CompilerTest_LoadAndCompile, by target | 875/875 | 875/875 |
| RuntimeTest | 287/287 | 287/287 |
| CppTest | 252/252 | 252/252 |
| CppTest_Metaonly | 252/252 | 252/252 |
| CppTest_Reflection | 252/252 | 252/252 |

`Event` produced `[clientMain:A][serviceMain:B]`. The two inheritance exception cases returned `[][DoNotSetOneValue][][DoNotSetTwoValue]` and `[][1:CrashedAtServer;][][2:CrashedAtClient;]`. The JSON values and request captures confirmed `system::RpcException` for both method failures and event maps keyed by receiver 1 or 2, with integer keys of the target width. `RequestService` returned `Hello`, `StructTraversal` returned `28` and `PrimitiveTypes` matched its complete indexed result including `false`. The invalid-ID tests passed in both VMs for normal and JSON operations, including event cleanup and the direct raise without events.

#### Full build and release

After Debug tests and TypeScript verification, ran `$build = (Resolve-Path ../Tools/Tools/Build.ps1).Path` and `& $build -Project Workflow` from `<Workflow repo>` without `-Fast`. The script exited 0.

- Imported Vlpp, VlppOS, VlppRegex, VlppReflection and VlppParser2 and regenerated the parser. Neither step changed tracked files.
- Rebuilt Release Win32 and x64 and passed all 14 unit test invocations, one for each of the seven projects on each platform. The TypeScript package prepared, installed and compiled successfully.
- Release x64 stdio passed 127 cases and skipped only the three shared-memory cases. CodePack released Workflow and the build completed the Release x86 CppMerge rebuild.
- Repeated the wrapper, schema, assembly, C++ and exception capture comparisons. The merged RPC and ChatBot source hashes matched the Debug build. No changes to sample inputs, baselines, schemas or protocol captures were needed.
- The generated `<Workflow repo>/Release/VlppWorkflowCompiler.cpp` and `<Workflow repo>/Release/VlppWorkflowCompiler.h` also package the previously committed string-printing work in `<Workflow repo>/Source/Parser/WfExpression.cpp` from `63daaeb21` and `2248c5da2`. The multiset of all 443 added and removed release lines exactly matched the source delta since the previous package at `7d0fd11ec`. The printer source itself is unchanged by this task.

### CONFIRMED

The generator now constructs the block shapes required by the grammar before linking. The normal and JSON modules passed the structural assertions for all 130 cases on both targets, including empty switches and absent defaults. Lowering preserved the case blocks and instruction maps, while the renamed local resolved successfully in field accesses, returns and arguments. Existing blocks were reused and the original control-flow order was preserved. Local invalid-ID errors remained separate from transported exceptions, and the event handler reset suppression before raising. The final Debug and Release checks above passed. This was the sole proposal, and its implementation was retained.
