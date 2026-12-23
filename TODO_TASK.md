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
