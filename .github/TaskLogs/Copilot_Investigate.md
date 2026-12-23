# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

# Fix unary minus and let bindings in the Workflow compiler

Reproduce each issue separately on the current checkout and add a regression at the failing layer. Keep the original input, record the diagnostic or incorrect behavior, then verify the corrected behavior and the controls below. Both issues are listed under **Known Issues** in `<Workflow repo>/TODO.md`.

Keep this task in Workflow. **Do not modify or regenerate the Workflow parser in VlppParser2**, including its grammar, generated files and test fixtures under `<VlppParser2 repo>/Test/Source/BuiltIn-Workflow`. The separate trace execution bug is tracked in `<VlppParser2 repo>/TODO_TASK.md`.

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

This issue occurs in parsed source. In `(-7) of Int8`, the expected type applies to the whole unary expression. In `-7 of Int8`, it applies to `7` before negation. Preserve both parse trees. Compiler-built literals may already store `"-7"` in a single token. Leave those producers unchanged.

### DETAILS

- Limit contextual handling to unary minus directly over a numeric literal. An intervening `of` or cast resolves its own operand. In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ValidateSemantic.cpp`, `GetExpressionType` can return the requested type even after reporting an error. Check the diagnostics and the unary node's actual `expressionResolvings` entry. Keep the operand and unary resolutions consistent without resolving either node twice.
- Preserve integer `-0`. The signed deserializer in `<Workflow repo>/Import/VlppReflection.h` uses `wtoi64_test` in `<Workflow repo>/Import/Vlpp.cpp`, which converts zero back to `"0"` and rejects the spelling `"-0"`.
- Trace both emitters for signed minima. `<Workflow repo>/Source/Emitter/WfEmitter_Expression.cpp` deserializes the positive token before negating it. For a minimum, load the checked signed value directly. In `<Workflow repo>/Source/Cpp/WfCpp_Expression.cpp`, keep the result in the resolved type after C++ integer promotion and use a representable expression such as `(-9223372036854775807LL - 1)` for the `Int64` minimum.

### VERIFICATION

- [ ] Check unconstrained `-7` (`Int32` on x86, `Int64` on x64) and `-7.0` (`Double` on both). Check `-0` and `127` as `Int8` and both `-7` and `-7.0` as `Single`.
- [ ] Check the minimum of each signed width from `Int8` through `Int64`. Include `var n : int = -2147483648;` to exercise a minimum on x86 and an ordinary value on x64. Verify the two C++ outputs still merge.
- [ ] Box the expression directly with `var boxed : object = (-7) of Int8;`. Check `boxed is Int8` and the unboxed value. An intermediate `Int8` variable could hide a promoted result. Repeat for `(-128) of Int8` and keep `OpNegative=-1, -2, -4, -8` passing.
- [ ] Isolate each failure and check the offending expression. `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestAnalyzer.cpp` checks only the first error code against the filename prefix.
  - A13 for `-129` and `128` in an `Int8` context, `-9223372036854775809` in an `Int64` context and the positive operand of `-128 of Int8`.
  - A16 for `-(7 of UInt8)`, A12 for `-7 as Int8` and A10 when assigning the negation of an `Int32` variable to `Int8`.

## 2. Keep a let-bound name in scope in a property binding

The reported property value `let X = Y in (F(X.a.b.c))` produces `X does not exist in the current scope`. The historical comparison `F((let X = Y.a.b).c)` omits the `in (...)` required by the current grammar. Use legal controls to separate syntax, scope resolution and binding expansion.

- [ ] Construct observable objects for the `Y.a.b.c` chain, a function `F` accepting the leaf type and a destination property of the result type. There must be no surrounding symbol named `X`. Exercise the original property binding and its Workflow form `bind(let X = Y in (F(X.a.b.c)))`.
- [ ] Compare plain `let X = Y in (F(X.a.b.c))`, `bind(F(Y.a.b.c))` and `bind(F((let X = Y.a.b in (X)).c))`. If the standalone Workflow case passes, trace the expression generated for the actual property binding before deciding which layer needs a fix.
- [ ] Locate the first stage that loses the reference. Check the original lexical scope, dependency collection, renaming and replacement of cached expressions in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandBindExpression.cpp`. Verify that each copied use still resolves to its intended declaration or cached value. A reference to `X` outside the let body must still fail.
- [ ] Check both the initial value and updates. Change `c`, replace an intermediate object and then change the new leaf. The bound result must follow the new chain. Changes to the detached object or after closing the subscription must produce no further updates.
- [ ] Use `<Workflow repo>/Test/Resources/Codegen/BindLet.txt` and `<Workflow repo>/Test/Resources/Codegen/BindChainedObserve.txt` as examples. Preserve their indexed results. Add a focused regression for the failing shape and compare the observed values and callbacks in the VM and generated C++.

Register executable cases in `<Workflow repo>/Test/Resources/IndexCodegen.txt` and expected semantic failures in `<Workflow repo>/Test/Resources/IndexAnalyzerError.txt` following `<Workflow repo>/.github/Rules/new-sample.md`.

### DETAILS

- Reproduce the property wrapper inside Workflow. For an `int` destination, `<GacUI repo>/Source/Compiler/GuiInstanceLoader_PredefinedInstanceBinders.cpp` applies the getter type to the entire parsed value before binding. Test `bind((let X = Y in (F(X.a.b.c))) of int)` alongside the bare binding.
- Keep the fully observable chain and try the same input with a stable `a` declared `{not observe}` and no `aChanged` event. Keep `b` and `c` observable. With observable `a`, the first receiver `X` can resolve through the rename to cached `Y`. Otherwise the first receiver cached for `b` is `X.a`. Check whether `CreateBindCacheAssignStatement` copies a free `X` into `Open()` when `Y` has no cache entry.
- Confirm that parsing succeeds and the original `X` resolves to the let declaration before inspecting the expanded subscription. Check cache assignments, callbacks and the activator when the analyzer rebuilds their scopes. Preserve symbol identity and dependency order. If all forms already pass, record the controls and retain the regression without a speculative compiler change.

### VERIFICATION

- [ ] Use `F(n) = n + 10`, initial `c = 1` and a destination initialized to `0`. The plain let must evaluate to `11`. Attach `ValueChanged` before opening each subscription. Record every callback, cast the value to `int` and assign it only if the destination differs.
- [ ] Follow the `Open()`, `Update()` sequence in `<GacUI repo>/Source/Application/Controls/GuiInstanceRootObject.cpp`. Run the steps below for each binding on both chains. Require exactly `[11][12][13][14]` with no further manual updates.

| Step | New callback | Destination |
| --- | --- | --- |
| Call `Open()`. | None | 0 |
| Call `Update()` once. | 11 | 11 |
| Set `c` to 2. | 12 | 12 |
| Replace `Y.a.b` with an object whose `c` is already 3. | 13 | 13 |
| Set the detached object's `c` to 9. | None | 13 |
| Set the new object's `c` to 4. | 14 | 14 |
| Call `Close()` and set the new object's `c` to 5. | None | 14 |

- [ ] In a separate `F2_...` sample, use `X` in a statement after a valid let and verify that only the out-of-scope use fails.
- [ ] For both issues keep the new Codegen entries enabled in the VM and all three C++ suites. The x64 compiler generates both target datasets. Confirm actual Win32 and x64 execution in the full build below.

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

- Compile each declaration in its own module with the requested prefix. Record diagnostics and actual literal and unary resolutions for both target widths. Check the original signs, magnitude tokens, precedence and bounds. Require one diagnostic at the offending expression in each invalid sample.
- Parse the plain let, direct chain, inner let, bare binding and getter-typed property binding independently for each form of `a`. Check the owner of the original `X`, then inspect generated caches, handler changes and the activator. Verify the scope error after the valid let independently.
- Require the indexed numeric values and direct box types, plain result 11, exact callback traces and destination after each step. Run both VM and generated C++ on Win32 and x64, compare the two target outputs and their merge, preserve existing controls, then verify stdio, TypeScript and the complete Workflow build.

### Reproduction at `6aa60a4ba`

Built Debug Win32 and x64. LibraryTest passed 21/21 and CompilerTest_GenerateMetadata passed 2/2 on each. A temporary diagnostic pass in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestAnalyzer.cpp` used the shared parser, separate modules and a cleared scope manager for each input. Debug x64 CompilerTest_LoadAndCompile completed both target passes (876/876 including the probe). The probe recorded failures without stopping at the first one. Replacing the probe with assertions and rebuilding produced exit 3 on the first x86 `Int8 = -7` check. The compiler cleans output folders before this check. Only inputs and the investigation are included in this checkpoint.

| Original declaration after `module M; using system::*;` | x86 | x64 |
| --- | --- | --- |
| `var x : Int8 = 7;`, `var x : Int8 = 127;` | Int8 | Int8 |
| `var x : Int8 = -7;`, `var x = (-7) of Int8;` | A10 Int32 to Int8 | A10 Int64 to Int8 |
| `var x : Int8 = -0;`, `var x : Int8 = -128;`, `var x = (-128) of Int8;`, `var x : Int8 = -129;` | A10 Int32 to Int8 | A10 Int64 to Int8 |
| `var x : Single = -7;` | A10 Int32 to Single | A10 Int64 to Single |
| `var x : Single = -7.0;` | A10 Double to Single | A10 Double to Single |
| `var x = -7;`, `var x = -7.0;` | Int32, Double | Int64, Double |
| `var x : Int16 = -32768;` | A10 Int32 to Int16 | A10 Int64 to Int16 |
| `var x : Int32 = -2147483648;` | A13 on 2147483648 | A10 Int64 to Int32 |
| `var n : int = -2147483648;` | A13 on 2147483648 | Int64 |
| `var x : Int64 = -9223372036854775808;`, `var x : Int64 = -9223372036854775809;` | A13 on magnitude | A13 on magnitude |
| `var x = -7 of Int8;` | Int8 | Int8 |
| `var x = -128 of Int8;`, `var x : Int8 = 128;` | A13 on 128 | A13 on 128 |
| `var x = -7 as Int8;`, `var x = -(7 of UInt8);` | A12, A16 | A12, A16 |
| `var y : Int32 = 7; var x : Int8 = -y;` | A10 Int32 to Int8 | A10 Int32 to Int8 |

In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ValidateSemantic.cpp`, conversion filtering drops the rejected unary resolution, although the returned type can still be the requested one. The operand entry shows the default numeric type. The inference wrapper in `<Workflow repo>/Source/Analyzer/WfAnalyzer_ValidateSemantic_Expression.cpp` forwards its own target, then the unary visitor discards it.

All ten binding inputs parsed on both targets. The five forms with observable `a` and the plain, direct and inner-let controls with stable `a` compiled. Both `bind(let X = Y in (F(X.a.b.c)))` and `bind((let X = Y in (F(X.a.b.c))) of int)` with stable `a` produced `F2: Symbol "X" does not exist in the current scope.` The original reference's symbol had a let creator in every case. The printed subscription assigned `<bind-cache>0 = (X.a ?? null of (::Parent^))` in `Open()`. Because only `b` and `c` have events, the first cached parent was `X.a`. No cache for `Y` existed to replace `X`. The next cache correctly read `<bind-cache>0.b`.

The wrapper and opening order match `<GacUI repo>/Source/Compiler/GuiInstanceLoader_PredefinedInstanceBinders.cpp` and `<GacUI repo>/Source/Application/Controls/GuiInstanceRootObject.cpp`. No change outside Workflow is needed.

# PROPOSALS

- No.1 Resolve signed literals before emission and preserve let scope during binding expansion [CONFIRMED]

## No.1 Resolve signed literals before emission and preserve let scope during binding expansion

Resolve a direct numeric operand in the signed or floating context of unary minus. Validate a signed integer using its signed decimal spelling, including the asymmetric endpoint, and normalize integer zero only for deserialization. Keep the parsed magnitude unchanged. Record the actual operand type once and let the ordinary expression resolver record the unary type. Keep the ordinary path for nonliteral operands, casts, inner inference expressions and unsigned operands. For minima, emit the signed value without first converting its magnitude to the resolved signed type. Generate compatible source on both targets and restore the result type after C++ promotion.

During dependency collection associate references with initializers by resolved symbol, limited to lets inside the binding. Preserve existing cache hits and observation order. When copying a receiver outside its declaring let, follow an uncached alias to the initializer. Preserve references to variables retained in the copied let body and ordinary captures from outside the binding. Validate the generated scopes and subscriptions through both backends.

### CODE CHANGE

- In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ValidateSemantic_Expression.cpp` select a direct negative integer's type and validate the complete value with its serializer. Pass the floating context to the ordinary literal resolver. Report signed overflow on the whole unary expression through the A13 helper in `<Workflow repo>/Source/Analyzer/WfAnalyzer.h` and `<Workflow repo>/Source/Analyzer/WfAnalyzer_Errors.cpp`.
- In `<Workflow repo>/Source/Emitter/WfEmitter_Expression.cpp` load signed minima directly. In `<Workflow repo>/Source/Cpp/WfCpp_Expression.cpp` place the negative value within a cast to the resolved type for boundary literals and protect narrow results against integer promotion. Use identical signed arithmetic for the native 32-bit boundary on both targets.
- In `<Workflow repo>/Source/Analyzer/WfAnalyzer_ExpandBindExpression.cpp` use the original let symbols to find initializers, distinguish locals retained in each copy from free uses, and copy the defining expression on an uncached free use. Reuse the same visitor state during recursive copies.

The x64 compiler emits a C++ source and header for each new case and the reflection pair for `BindLetProperty`. Register the merged pairs in the matching `Generated_Cpp` and `Generated_Reflection` shared items and filters under `<Workflow repo>/Test/UnitTest`. Both samples remain enabled in all four execution paths.

#### Review refinements

The first Debug pass succeeded on both platforms. Two additional decimal controls exercise the newly accepted integer-to-Single context. C++ would read `010` as octal and `18446744073709551616` exceeds its ordinary integer literal range. Emit decimal floating syntax for these operands, matching the floating deserializer. Keep native signed inference in an object context and avoid caching a floating unary result if resolving its operand failed.

Check a nested let that binds a different `Y` inside the cached receiver. A textual substitution of the outer `Y` under the inner let risks name capture. If reproduced, retain the defining let around the copied receiver, outside its inner declarations, in dependency order. Verify the same callbacks and destination sequence.

The nested control reproduced F3 on the generated `Open()` for `bind(let X = Y in (F((let Y = Z in (X.a)).b.c)))`. The first copy substituted `Y` inside the second let's body, where the new declaration and the outer local both matched. Collect each missing initializer once, after recursively copying any prerequisites. Wrap the receiver in a new let with these declarations, leaving references bound to their original names. A cache hit still takes precedence. This also avoids duplicating a repeated initializer within the same receiver.

The let emitter in `<Workflow repo>/Source/Cpp/WfCpp_Expression.cpp` passes the variables of one let as sibling lambda arguments. To preserve the scope of dependent initializers, wrap the receiver once per missing declaration, starting with the last dependency discovered. Extend the nested control with another alias that reads the preceding one. This requires the outer reference, both aliases and the shadowing variable to retain distinct scopes through C++ generation.

#### Verification procedure

From `<Workflow repo>`, resolve the wrapper and test folders with `$s = (Resolve-Path .github/Scripts).Path` and `$t = (Resolve-Path Test).Path`. Run the Debug commands from `<Workflow repo>/Test/UnitTest`, with `$p` set to `Win32` then `x64` at each step.

1. Run `& "$s/copilotBuild.ps1" -Configuration Debug -Platform $p` for the solution.
2. Run `& "$s/copilotExecute.ps1" -Mode UnitTest -Executable $name -Configuration Debug -Platform $p` for LibraryTest then CompilerTest_GenerateMetadata. Use that same wrapper for CompilerTest_LoadAndCompile on the x64 host. Inspect both target summaries and the C++ merge.
3. Repeat the solution build for both platforms. Use the execution wrapper for RuntimeTest, CppTest, CppTest_Metaonly and CppTest_Reflection in that order. Check each completed execution log for skipped files, mismatches and leak dumps.
4. Run `& "$t/StartRpcStdio.ps1" "$t/StartRpcStdio_SharedMemspSkipList.txt" -Configuration Debug -Platform $p` with each matching pair.
5. From `<Workflow repo>/Test/TypeScript`, run `& "$t/TypeScript/prepare.ps1"` followed by `npm run build`.
6. From `<Workflow repo>`, resolve `$build = (Resolve-Path ../Tools/Tools/Build.ps1).Path` and run `& $build -Project Workflow` without `-Fast`. Compare the final outputs with the Debug generation and inspect release packaging.

#### Debug results on the final implementation

Both solution builds and both rebuilds completed with zero warnings and zero errors. The compiler ran on the x64 host and reported separate suites for its two targets. The other rows represent native execution on each platform. All unit test wrappers exited 0 with no skipped files or leak dumps.

| Debug project | Win32 | x64 |
| --- | ---: | ---: |
| LibraryTest | 21/21 | 21/21 |
| CompilerTest_GenerateMetadata | 2/2 | 2/2 |
| CompilerTest_LoadAndCompile by target | 887/887 | 887/887 |
| RuntimeTest | 289/289 | 289/289 |
| CppTest | 254/254 | 254/254 |
| CppTest_Metaonly | 254/254 | 254/254 |
| CppTest_Reflection | 254/254 | 254/254 |
| RpcStdioTest_Driver with matching service | 127/127 | 127/127 |

Both stdio runs exited 0 and skipped only the three listed shared-memory fixtures. TypeScript preparation and `tsc --noEmit` passed. The following checks also passed.

- On both targets, each successful direct negative literal retained a negative unary node, an unsigned magnitude token of the correct syntax kind and the intended type descriptor on both resolutions. The signed serializer checks the negative decimal text directly, avoiding the unrepresentable positive endpoint. Integer zero goes through the serializer as `0`. The operand of `-7 of Int8` remains an inference expression. The outer wrapper in `(-7) of Int8` still encloses the unary expression.
- Each isolated rejection reported a single error. A13 identified `-129`, positive `128`, `-9223372036854775809` and the positive `128` in `-128 of Int8`. A16 identified `-(7 of UInt8)`, A12 identified the operand `7` of the weak cast, and A10 identified `-y` for an Int32 variable. F2 identified only the `X` in `return X;` at line 8, column 10.
- Both VM listings have direct I1, I2, I4 and I8 loads for the four signed minima. The native `int` minimum on x86 uses the I4 load. On x64 it uses an I8 load of 2147483648 followed by negation. The merge produced `static_cast<::vl::vint>(-2147483648LL)` and retained the representable Int64 expression. The direct boxes contain Int8 casts. All eight executions of `OpNegativeLiteral` matched `-128, -32768, -2147483648, -9223372036854775808, -2147483648, -7, -128`. Both Single spellings, decimal `-010` and the large floating conversion passed.
- Each target contains nine generated subscriptions. The observable chain caches `Y` first. The stable bare and property forms now compute cache 0 with `let X = Y in (X.a)`, then cache 1 from `<bind-cache>0.b`. The additional nested control computes `let X = Y in (let alias = X in (let Y = Z in (alias.a)))`. The callback detaches the previous leaf, refreshes the receiver, attaches the new leaf and invokes the activator. The getter-typed activator retains `of int`. Rebuilding the retained module and a copy also succeeded.
- Both plain evaluations returned 11. Every trace was exactly `[11][12][13][14]` and the destination checks passed at 0, 11, 12, 13, 13, 14 and 14. Opening produced no callback. No additional update was needed, and neither the detached leaf nor a change after closing published a value. The nested control matched the property trace.
- Existing `OpNegative`, `BindLet` and `BindChainedObserve` matched `-1, -2, -4, -8`, `[1][2][22][42][42][342][642]` and `[1][2][4][-1][3][6]/[1][2][4][4][-1][3][6]` respectively. No baseline changes were needed. The only edits to existing generated test sources were the two registrations in each test driver and the narrow result casts in `OpNegative`.

#### Full build and release

After the final Debug and TypeScript runs, `& $build -Project Workflow` completed with exit 0. The full script imported Vlpp, VlppOS, VlppRegex, VlppReflection and VlppParser2 and regenerated the parser from `<Workflow repo>/Source/Parser/Syntax/Parser.xml`. Imports and parser files had no tracked differences. No command regenerated or modified the separate parser or fixtures in VlppParser2.

Both Release rebuilds succeeded. The script completed 14 unit test invocations, covering LibraryTest, CompilerTest_GenerateMetadata, CompilerTest_LoadAndCompile, CppTest, CppTest_Metaonly, CppTest_Reflection and RuntimeTest on Win32 and x64. TypeScript preparation, installation and compilation succeeded. The Release x64 stdio run returned 127 matching results and skipped the three shared-memory cases. CodePack packaged Workflow and the Release x86 CppMerge rebuild succeeded.

The 48 new or changed files in `<Workflow repo>/Test/Generated` and `<Workflow repo>/Test/SourceCppGen` matched their Debug SHA-256 hashes. Both target checks for error locations, signed instructions, binding expansions and the merged literals passed again. The 175 added and 46 removed release lines in `<Workflow repo>/Release/VlppWorkflowCompiler.cpp` and `<Workflow repo>/Release/VlppWorkflowCompiler.h` matched the complete source line changes. No reflection baselines, RPC metadata, TypeScript schemas or parser snapshots were modified.

### CONFIRMED

The rejected narrow initializers now resolve in their intended types and the emitters preserve those values through the signed endpoints and boxing. Conversion checks still run on the unary expression, so independent type annotations, weak casts, unsigned negation and nonliteral narrowing keep their original rules.

The F2 failure came from copying a receiver into a generated method without its let declaration. The copy now uses the original symbol to recover the necessary declarations in order. Existing cached receivers retain their subscriptions and the restored locals remain scoped to the copied expression. The out-of-scope control still reports F2. The two fixes and their regressions passed both acceptance stages and were retained. The corresponding entries in `<Workflow repo>/TODO.md` are marked resolved. The original request in `<Workflow repo>/TODO_TASK2.md` is unchanged.
