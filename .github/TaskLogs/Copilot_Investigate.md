# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

Fix 2 bugs
- Workflow printer emits "!" instead of "not" for not operator.
- Require a first item after `:` in both base lists and constructor initializers. Reject `class A : {}` and `new () : {}`.

## DETAILS

1. In `<Workflow repo>/Source/Parser/WfExpression.cpp`, have the `WfUnaryOperator::Not` branch of the Workflow printer write `L"not "` before the operand. The space keeps the keyword separate from identifiers. Keep the surrounding parentheses and location recording. The existing `not a` sample currently prints as `(!a)`. Leave C++ emission of `!` for booleans and `~` for integers unchanged.
2. In `<Workflow repo>/Source/Parser/Syntax/Syntax/Decls.txt`, use `[":" _Type : baseTypes {"," _Type : baseTypes}]` in `_ClassBody`. The current separated repetition allows zero items. Requiring the first type inside the optional clause rejects a bare colon while still allowing declarations without bases. The unquoted `;` in the original grammar introduces the separator. A quoted `";"` would change the language. Keep the comma used by the printer and the existing `class Super : Base, Derived {}` and `interface ISuper* : IBase, IDerived {}` samples.

   In `_Constructor`, use `[":" _BaseConstructorCall : baseConstructorCalls {"," _BaseConstructorCall : baseConstructorCalls}]`.

Regenerate the parser with `<Tools repo>/Tools/GlrParserGen.exe` using the resolved path to `<Workflow repo>/Source/Parser/Syntax/Parser.xml`.

## VERIFICATION

Add focused regressions in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`.

- Extend the existing expression round trips for both writer overloads. Expect `not a` to print as `(not a)`, `not not a` as `(not (not a))`, and `not a in b` as `(not (a in b))`. Keep `a not in b` distinct as `(a not in b)`. Reparse without diagnostics, compare the compact ASTs, and check that the recorded operand span for `(not a)` covers only `a`.
- Test `class A`, `interface A`, and `interface A*` as standalone declarations with `ParseDeclaration` and after `module M;` with `ParseModule`. For each form, accept `{}`, `: B {}`, and `: B, C {}`. Check the base count and order and preserve them through printing and reparsing. Require a parser diagnostic for each of `: {}`, `: , B {}`, `: B, {}`, `: B,, C {}`, and `: B; C {}` before semantic analysis.
- Repeat these checks for `new ()` and `new* ()` with `B()` and `C()` as initializers. Keep constructors without initializers valid.

Follow the Windows verification order in `<Workflow repo>/Project.md`, including metadata regeneration on Win32 and x64, the x64 compiler suite, runtime and generated C++ suites, native RPC stdio tests, the TypeScript build, and the full `<Tools repo>/Tools/Build.ps1 Workflow` run before the implementation push. Check the `Printed` section of `<Workflow repo>/Test/Generated/Workflow{32,64}/Parsing.Expression.Not.txt` for `(not a)`. Verify that `MembershipPrecedence` still returns `14` in the VM and generated C++.

## REVIEW COMMENTS

No unresolved review comments.

# UPDATES

## UPDATE

The revised task in `bc59401d0` includes constructor initializers in the same investigation.

- Require a first item after `:` in both base lists and constructor initializers. Reject `class A : {}` and `new () : {}`.
- In `_Constructor`, use `[":" _BaseConstructorCall : baseConstructorCalls {"," _BaseConstructorCall : baseConstructorCalls}]`.
- Repeat these checks for `new ()` and `new* ()` with `B()` and `C()` as initializers. Keep constructors without initializers valid.

# TEST [CONFIRMED]

- Extend the expression table in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`. Compare the original, copy and both reparsed trees as typed JSON without ranges. Both writers must reproduce the four exact spellings above twice. The recorded unary span includes the parentheses, and the operand of `(not a)` occupies only index 5.
- Parse all three declaration forms at both entry points. For each of the nine valid declarations, check the name, ordered base names and count, compare the standalone tree with the one in the module, and reparse both printed forms without diagnostics. For the 15 invalid declarations, require a syntax diagnostic from each entry point, even if a tree is returned. These tests run without an analyzer.
- Repeat the same matrix with both constructor forms. Check the constructor kind, the number and order of calls and the empty argument lists in `B()` and `C()`. Accept the omitted clause. Require all ten malformed constructors to report parser diagnostics at both entry points.
- Reproduce the old spelling and bare-colon acceptance before editing the printer or grammar. After regeneration, run the Windows sequence in `<Workflow repo>/Project.md`. Inspect the two target logs, check the VM and all three C++ test configurations against the indexed result of 14, and verify the full Workflow build including release packaging.

### Reproduction on `35f32ad9d`

From `<Workflow repo>/Test/UnitTest`, used the Debug x64 build and execution wrappers. The solution built with zero warnings and errors, and LibraryTest passed 21/21. A temporary check ran before the new printer assertions. For `class A : {}`, `interface A : {}` and `interface A* : {}`, both ParseDeclaration and ParseModule returned a class declaration with zero bases and no diagnostics. The first compiler target then printed `(!a)` for `not a`, failed the spelling assertion and exited with code 3. The compiler cleared output directories before reaching the failing test. The complete run repopulated them. Removed the temporary check and its logging and rebuilt the permanent tests with zero warnings and errors.

### Constructor reproduction after `bc59401d0`

The first verification passed 937/937 compiler tests for each target with the printer and class changes. The full Workflow build completed in 12 minutes 34 seconds. The revised request added constructor initializers while that build was running. With the original constructor grammar still in place, built Debug x64 and ran CompilerTest_LoadAndCompile again. A temporary check verified that both `new () : {}` and `new* () : {}` produced zero calls and no diagnostics through both entry points. The positive shared-pointer cases passed. The first bare-colon rejection then failed on `errors.Count() > 0` with exit 3. Removed the temporary check. The permanent tests apply the same eight cases to each of the five declaration forms.

# PROPOSALS

- No.1 Print the Workflow negation keyword and require an item after each base or initializer colon [CONFIRMED]

## No.1 Print the Workflow negation keyword and require an item after each base or initializer colon

The unary visitor in `<Workflow repo>/Source/Parser/WfExpression.cpp` writes a character that the Workflow expression grammar does not use for prefix negation. Emit the keyword and its following space before the existing operand visit. The outer print hooks then cover the group and the operand hooks cover only the operand. The independent C++ emitter in `<Workflow repo>/Source/Cpp/WfCpp_Expression.cpp` keeps its Boolean and integer operators.

In `<Workflow repo>/Source/Parser/Syntax/Syntax/Decls.txt`, the optional clause can currently consume a colon followed by zero types. Put the first type directly after the colon inside that clause, then repeat comma and type together. This leaves the whole clause optional, keeps each type in source order and requires a type after every comma. All three declaration forms share this rule. Constructor initializers have their own rule with the same zero-item repetition. Require the first complete base call there as well and repeat the comma with each additional call. Leave the lists inside parentheses unchanged so empty parameter and argument lists remain legal.

### CODE CHANGE

- Change the single `WfUnaryOperator::Not` output string to `L"not "` in the Workflow printer. Keep the surrounding calls and parentheses intact.
- Replace the base clause of `_ClassBody` with `[":" _Type : baseTypes {"," _Type : baseTypes}]`. In `_Constructor`, require `[":" _BaseConstructorCall : baseConstructorCalls {"," _BaseConstructorCall : baseConstructorCalls}]`. From `<Workflow repo>` regenerate with `& (Resolve-Path ../Tools/Tools/GlrParserGen.exe).Path (Resolve-Path Source/Parser/Syntax/Parser.xml).Path`. Review the generated parser and compare the regenerated logs and packaged output with the source changes.
- Keep the focused tests in `<Workflow repo>/Test/UnitTest/CompilerTest_LoadAndCompile/TestSamples.cpp`. Share the parser diagnostic checks, text printing and compact JSON comparison across node types.

#### Windows verification with both grammar changes

From `<Workflow repo>`, resolved `$s = (Resolve-Path .github/Scripts).Path` and `$t = (Resolve-Path Test).Path`. Ran steps 1–4 from `<Workflow repo>/Test/UnitTest` with `$p` set to Win32 and then x64 for each build or project, except for the compiler.

1. Ran `& "$s/copilotBuild.ps1" -Configuration Debug -Platform $p`.
2. Ran `& "$s/copilotExecute.ps1" -Mode UnitTest -Executable $name -Configuration Debug -Platform $p` for LibraryTest and CompilerTest_GenerateMetadata, then CompilerTest_LoadAndCompile on x64. The compiler executed both target suites and merged their output.
3. Repeated the solution builds, then used the execution wrapper for RuntimeTest, CppTest, CppTest_Metaonly and CppTest_Reflection.
4. Ran `& "$t/StartRpcStdio.ps1" "$t/StartRpcStdio_SharedMemspSkipList.txt" -Configuration Debug -Platform $p`.
5. From `<Workflow repo>/Test/TypeScript` ran `& "$t/TypeScript/prepare.ps1"` followed by `npm run build`.

| Debug project | Win32 | x64 |
| --- | ---: | ---: |
| LibraryTest | 21/21 | 21/21 |
| CompilerTest_GenerateMetadata | 2/2 | 2/2 |
| CompilerTest_LoadAndCompile by target | 953/953 | 953/953 |
| RuntimeTest | 290/290 | 290/290 |
| CppTest | 255/255 | 255/255 |
| CppTest_Metaonly | 255/255 | 255/255 |
| CppTest_Reflection | 255/255 | 255/255 |
| RpcStdioTest_Driver and matching service | 127/127 | 127/127 |

All four Debug build invocations finished with zero warnings and zero errors. All unit test processes exited successfully with no skipped test files or memory leak reports. Each native RPC run matched all expected outputs in order and skipped exactly the three listed shared-memory fixtures. TypeScript preparation and `tsc --noEmit` succeeded.

Each of the five forms passed three valid cases through both entry points. The parser retained `B` before `C` and preserved shared and raw constructors, including both empty calls. The 25 invalid cases produced 50 syntax diagnostics per target. The first unexpected token was `{` after an empty clause or trailing comma, `,` for a leading or doubled comma, and `;` for a semicolon separator. There were 20, 20 and 10 of those diagnostics respectively.

#### Review of generated output

- Only `WorkflowParser.cpp` and `WorkflowParser.h` changed in `<Workflow repo>/Source/Parser/Generated`. The constructor rule adds one state and the three uses of `_ClassBody` add three more. The table data, state labels and subsequent start state numbers changed. The public entry points, AST and lexer are unchanged.
- Both `<Workflow repo>/Test/Generated/Workflow32/Parsing.Expression.Not.txt` and `<Workflow repo>/Test/Generated/Workflow64/Parsing.Expression.Not.txt` show `(not a)` under Printed. For each target, checked every changed line against `35f32ad9d`. The 148 changed lines across 46 parsing logs and 630 changed lines across 44 assembly listings differ only by the replacement of `(!` with `(not `. All changed assembly lines are comments. The declaration samples with multiple bases and the generated C++ files remained unchanged.
- The VM and the three C++ suites printed expected and actual values of 14 for `MembershipPrecedence` on both platforms. The C++ emitter still uses `!` for Boolean values and `~` for integers.

#### Full Workflow build

From `<Workflow repo>`, ran `& (Resolve-Path ../Tools/Tools/Build.ps1).Path -Project Workflow` without `-Fast` after the combined Debug verification. The build finished in 12 minutes 36 seconds with exit 0. It refreshed the five dependencies, regenerated the parser, rebuilt Win32 and x64 in Release and ran all seven test projects on both platforms. The TypeScript build passed and the Release x64 stdio driver matched 127 results with the same three exclusions. CodePack packaged the library and the Release x86 CppMerge rebuild succeeded.

Compared SHA-256 hashes before and after this run. The 19 generated parser files, 18 imports, 180 changed test logs and three handwritten source and test inputs all matched. Checked the added and removed lines in `<Workflow repo>/Release/VlppWorkflowCompiler.cpp` and `<Workflow repo>/Release/VlppWorkflowCompiler.h` against the generated parser and handwritten printer. All 806 additions and 800 removals matched their source changes. No other release file changed.

### CONFIRMED

Both writer overloads reproduced the requested strings twice. Reparsed trees matched the originals and copies with source locations excluded. The full span of `(not a)` includes the parentheses and the recorded operand spans only `a`. The space after `not` separates the keyword from the operand, and `not a in b` retains its outer unary node while `a not in b` remains a membership test.

Each optional clause can still be omitted. Once the parser consumes its colon, the first base type or constructor call is mandatory. Each subsequent comma requires another complete item. The tests confirm that both entry points reject empty and malformed lists before analysis, while valid lists retain their order and constructor calls still accept empty parentheses. Retained the printer and grammar changes, the permanent regressions and the regenerated outputs.
