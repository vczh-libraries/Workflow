Fix 2 bugs
- Workflow printer emits "!" instead of "not" for not operator.
- `_ClassBody ::= [":" {_Type:baseTypes ; ","}] ...` makes `class A : {}` valid, need to change.
for the second one I suggest [":" _Type:baseTypes {";" _Type:baseTypes}].