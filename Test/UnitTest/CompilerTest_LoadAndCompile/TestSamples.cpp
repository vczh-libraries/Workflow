#include "../../Source/Helper.h"
#include "../../../Source/Parser/Generated/WorkflowAst_Builder.h"
#include "../../../Source/Parser/Generated/WorkflowAst_Json.h"

template<typename TParse>
static auto ParseSyntaxSample(const WString& input, TParse parse, bool valid = true)
{
	auto&& parser = GetWorkflowParser();
	List<glr::ParsingError> errors;
	auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
	auto node = parse(input, parser, -1);
	parser.OnError.Remove(handler);
	if (valid)
	{
		TEST_ASSERT(errors.Count() == 0 && node);
	}
	else
	{
		TEST_ASSERT(errors.Count() > 0);
		auto&& message = errors[0].message;
		TEST_PRINT(message);
		auto invalid = WString::Unmanaged(L"Parser stops at incorrect input:");
		TEST_ASSERT(message == L"Input is incomplete." || (message.Length() >= invalid.Length() && message.Left(invalid.Length()) == invalid));
	}
	return node;
}

static WString PrintSyntaxSample(auto node)
{
	return stream::GenerateToStream([&](TextWriter& writer)
	{
		WfPrint(node, L"", writer);
	});
}

static WString CompactAst(auto node)
{
	return GenerateToStream([&](StreamWriter& writer)
	{
		json_visitor::AstVisitor visitor(writer);
		visitor.printAstType = true;
		visitor.printAstCodeRange = false;
		visitor.printTokenCodeRange = false;
		visitor.Print(node.Obj());
	});
}

TEST_FILE
{
	TEST_CASE(L"Printing updates Workflow string spellings in place")
	{
		auto&& parser = GetWorkflowParser();
		auto verify = [&]<typename T>(Ptr<T> node, const WString& spelling, const WString& decoded, WorkflowTokens token, const WString& expected)
		{
			TEST_ASSERT(node && node->valueRaw.value == spelling && node->value.value == decoded);
			for (auto value : { &node->valueRaw, &node->value })
			{
				TEST_ASSERT(value->codeRange.start.index == 0 && value->codeRange.end.index == spelling.Length() - 1);
				TEST_ASSERT(value->codeRange.codeIndex == 17 && value->index == 0 && value->token == (vint)token);
			}
			auto print = [&]()
			{
				return GenerateToStream([&](TextWriter& writer)
				{
					WfPrint(node, L"", writer);
				});
			};
			auto compact = CompactAst(node);
			glr::json::Parser jsonParser;
			auto json = glr::json::JsonParse(compact, jsonParser).template Cast<glr::json::JsonObject>();
			auto restored = json_reader::AstVisitor().ReadJson(json.Obj()).template Cast<WfExpression>();
			TEST_ASSERT(restored);
			auto restoredString = restored.template Cast<T>();
			TEST_ASSERT(restoredString && restoredString->valueRaw.value == spelling && restoredString->value.value == decoded);

			auto clone = CopyExpression(node, false).template Cast<T>();
			TEST_ASSERT(print() == expected);
			TEST_ASSERT(node->valueRaw.value == expected && node->value.value == decoded);
			node->value.value = L"";
			auto empty = token == WorkflowTokens::STRING ? L"\"\"" : L"$\"\"";
			TEST_ASSERT(print() == empty);
			TEST_ASSERT(node->valueRaw.value == empty && node->value.value == L"");
			TEST_ASSERT(node->valueRaw.codeRange == node->value.codeRange && node->valueRaw.codeRange.codeIndex == 17);
			TEST_ASSERT(clone && clone->valueRaw.value == spelling && clone->value.value == decoded);
		};
		verify(ParseExpression(L"'a\\nb'", parser, 17).Cast<WfStringExpression>(), L"'a\\nb'", L"a\nb", WorkflowTokens::STRING, L"\"a\\nb\"");
		verify(ParseExpression(L"$\"x\\ty\"", parser, 17).Cast<WfFormatExpression>(), L"$\"x\\ty\"", L"x\ty", WorkflowTokens::FORMATSTRING, L"$\"x\\ty\"");
	});

	TEST_CASE(L"Indexed variant syntax survives copying and printed round trips")
	{
		auto&& parser = GetWorkflowParser();
		List<glr::ParsingError> errors;
		auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
		auto declaration = ParseDeclaration(LoadSample(L"Declaration", L"VariantTypes"), parser);
		auto copiedDeclaration = CopyDeclaration(declaration, false);
		auto declarationText = PrintSyntaxSample(copiedDeclaration);
		TEST_ASSERT(declarationText == PrintSyntaxSample(declaration));
		TEST_ASSERT(declarationText == PrintSyntaxSample(ParseDeclaration(declarationText, parser)));

		auto expression = ParseExpression(LoadSample(L"Expression", L"VariantType"), parser);
		auto copiedExpression = CopyExpression(expression, false);
		auto expressionText = PrintSyntaxSample(copiedExpression);
		TEST_ASSERT(expressionText == PrintSyntaxSample(expression));
		TEST_ASSERT(expressionText == PrintSyntaxSample(ParseExpression(expressionText, parser)));
		parser.OnError.Remove(handler);
		TEST_ASSERT(errors.Count() == 0);
	});

	TEST_CASE(L"Variant extraction shares unary precedence and survives copying and printing")
	{
		auto&& parser = GetWorkflowParser();
		List<glr::ParsingError> errors;
		auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
		auto expression = ParseExpression(LoadSample(L"Expression", L"VariantExtract"), parser);
		auto verify = [](Ptr<WfExpression> node)
		{
			auto sum = node.Cast<WfBinaryExpression>();
			TEST_ASSERT(sum && sum->op == WfBinaryOperator::Add);
			auto cast = sum->first.Cast<WfTypeCastingExpression>();
			TEST_ASSERT(cast);
			auto extract = cast->expression.Cast<WfUnaryExpression>();
			TEST_ASSERT(extract && extract->op == WfUnaryOperator::VariantExtract);
			auto call = extract->operand.Cast<WfCallExpression>();
			TEST_ASSERT(call);
			auto member = call->function.Cast<WfMemberExpression>();
			TEST_ASSERT(member && member->name.value == L"Get");
			auto index = member->parent.Cast<WfBinaryExpression>();
			TEST_ASSERT(index && index->op == WfBinaryOperator::Index);
			auto negative = sum->second.Cast<WfUnaryExpression>();
			TEST_ASSERT(negative && negative->op == WfUnaryOperator::Negative);
			cast = negative->operand.Cast<WfTypeCastingExpression>();
			TEST_ASSERT(cast);
			extract = cast->expression.Cast<WfUnaryExpression>();
			TEST_ASSERT(extract && extract->op == WfUnaryOperator::VariantExtract);
		};
		verify(expression);
		auto copied = CopyExpression(expression, false);
		verify(copied);
		auto printed = PrintSyntaxSample(copied);
		verify(ParseExpression(printed, parser));
		auto chain = ParseExpression(LoadSample(L"Expression", L"VariantExtractChain"), parser).Cast<WfUnaryExpression>();
		TEST_ASSERT(chain && chain->op == WfUnaryOperator::VariantExtract);
		auto inner = chain->operand.Cast<WfUnaryExpression>();
		TEST_ASSERT(inner && inner->op == WfUnaryOperator::VariantExtract);
		TEST_ASSERT(inner->operand.Cast<WfTypeCastingExpression>());
		parser.OnError.Remove(handler);
		TEST_ASSERT(errors.Count() == 0);
	});

	TEST_CASE(L"Membership groups between postfix and prefix operators")
	{
		using namespace vl::workflow::builder;
		using Expr = Ptr<WfExpression>;
		using Binary = WfBinaryOperator;
		auto reference = [](const WString& name) -> Expr
		{
			return MakeReferenceExpression().name(name);
		};
		auto membership = [](Expr element, Expr collection, WfSetTesting test = WfSetTesting::In) -> Expr
		{
			return MakeSetTestingExpression().element(element).test(test).collection(collection);
		};
		auto binary = [](Binary op, Expr first, Expr second) -> Expr
		{
			return MakeBinaryExpression().first(first).op(op).second(second);
		};
		auto check = [](const WString& input, Expr expected)
		{
			TEST_PRINT(input);
			auto tree = CompactAst(expected);
			auto expression = ParseSyntaxSample(input, ParseExpression);
			TEST_ASSERT(CompactAst(expression) == tree);

			auto module = ParseSyntaxSample(L"module M; var x = " + input + L";", ParseModule);
			TEST_ASSERT(module->declarations.Count() == 1);
			auto variable = module->declarations[0].Cast<WfVariableDeclaration>();
			TEST_ASSERT(variable && variable->name.value == L"x");
			TEST_ASSERT(CompactAst(variable->expression) == tree);
		};

		auto a = reference(L"a");
		auto b = reference(L"b");
		auto c = reference(L"c");
		auto d = reference(L"d");
		auto e = reference(L"e");
		auto f = reference(L"f");
		auto x = reference(L"x");
		auto xs = reference(L"xs");
		auto ys = reference(L"ys");
		auto ok = reference(L"ok");
		auto ab = membership(a, b);
		auto xInXs = membership(x, xs);
		check(LoadSample(L"Expression", L"SetIn"), ab);
		check(LoadSample(L"Expression", L"SetNotIn"), membership(a, b, WfSetTesting::NotIn));
		check(L"a in b and c", binary(Binary::And, ab, c));
		check(L"(a in b and c)", binary(Binary::And, ab, c));
		check(L"a not in b or c", binary(Binary::Or, membership(a, b, WfSetTesting::NotIn), c));
		check(L"a in (b and c) and d", binary(Binary::And, membership(a, binary(Binary::And, b, c)), d));
		check(L"ready and x in xs and enabled", binary(Binary::And, binary(Binary::And, reference(L"ready"), xInXs), reference(L"enabled")));
		check(L"a in b * c + d * e", binary(Binary::Add, binary(Binary::Mul, ab, c), binary(Binary::Mul, d, e)));
		check(L"a + b in c", binary(Binary::Add, a, membership(b, c)));
		check(L"(a + b) in c", membership(binary(Binary::Add, a, b), c));
		check(L"(a in b) in flags", membership(ab, reference(L"flags")));
		check(L"a in (b not in c)", membership(a, membership(b, c, WfSetTesting::NotIn)));
		check(L"a in (b in (c in d)) * e", binary(Binary::Mul, membership(a, membership(b, membership(c, d))), e));

		Expr items = MakeMemberExpression().parent(MakeCallExpression().function(f).arguments(b)).name(L"items");
		check(L"a in f(b).items[i]", membership(a, binary(Binary::Index, items, reference(L"i"))));
		check(L"(a in f)(b)", MakeCallExpression().function(membership(a, f)).arguments(b));
		check(L"not a in b", MakeUnaryExpression().op(WfUnaryOperator::Not).operand(ab));
		check(L"-a in b", MakeUnaryExpression().op(WfUnaryOperator::Negative).operand(ab));
		check(L"(-a) in b", membership(MakeUnaryExpression().op(WfUnaryOperator::Negative).operand(a), b));
		check(L"x in (-y)", membership(x, MakeUnaryExpression().op(WfUnaryOperator::Negative).operand(reference(L"y"))));
		check(L"x in ok ? xs : ys", MakeIfExpression().condition(membership(x, ok)).trueBranch(xs).falseBranch(ys));
		check(L"x in (ok ? xs : ys)", membership(x, MakeIfExpression().condition(ok).trueBranch(xs).falseBranch(ys)));

		Ptr<WfType> intList = MakeMapType().writability(WfMapWritability::Writable).value(MakePredefinedType().name(WfPredefinedTypeName::Int));
		check(L"x in (cast int[] v)", membership(x, MakeTypeCastingExpression().strategy(WfTypeCastingStrategy::Strong).type(intList).expression(reference(L"v"))));
		check(L"x not in range [lo, hi)", membership(x, MakeRangeExpression()
			.beginBoundary(WfRangeBoundary::Inclusive).begin(reference(L"lo"))
			.endBoundary(WfRangeBoundary::Exclusive).end(reference(L"hi")), WfSetTesting::NotIn));
		MakeConstructorExpression list;
		for (auto number : { L"1", L"2", L"3" })
		{
			list.arguments(MakeConstructorArgument().key(MakeIntegerExpression().value(number)));
		}
		check(L"x in {1 2 3} of int[]", membership(x, MakeInferExpression().expression(list).type(intList)));

		check(L"variant in value", MakeUnaryExpression().op(WfUnaryOperator::VariantExtract).operand(reference(L"value")));
		check(L"variant in x in xs", MakeUnaryExpression().op(WfUnaryOperator::VariantExtract).operand(xInXs));
		check(L"(variant in x) in xs", membership(MakeUnaryExpression().op(WfUnaryOperator::VariantExtract).operand(x), xs));
	});

	TEST_CASE(L"Let and foreach keep their in delimiters")
	{
		auto let = ParseSyntaxSample(L"let x = a in (x)", ParseExpression).Cast<WfLetExpression>();
		TEST_ASSERT(let && let->variables.Count() == 1 && let->variables[0]->name.value == L"x");
		auto initializer = let->variables[0]->value.Cast<WfReferenceExpression>();
		TEST_ASSERT(initializer && initializer->name.value == L"a");
		auto body = let->expression.Cast<WfReferenceExpression>();
		TEST_ASSERT(body && body->name.value == L"x");

		auto loop = ParseSyntaxSample(L"for (x in xs) {}", ParseStatement).Cast<WfForEachStatement>();
		TEST_ASSERT(loop && loop->direction == WfForEachDirection::Normal && loop->name.value == L"x");
		auto collection = loop->collection.Cast<WfReferenceExpression>();
		TEST_ASSERT(collection && collection->name.value == L"xs");
		auto block = loop->statement.Cast<WfBlockStatement>();
		TEST_ASSERT(block && block->statements.Count() == 0);
	});

	TEST_CATEGORY(L"Reject bare membership chains and invalid operands")
	{
		const wchar_t* samples[] =
		{
			L"a in b in c", L"a in b not in c", L"a not in b in c", L"a not in b not in c",
			L"a in (b in c in d) * e", L"x in cast int[] v", L"x in -y",
			L"in xs", L"not in xs", L"x in", L"x not in",
		};
		for (WString input : samples)
		{
			TEST_CASE(input)
			{
				ParseSyntaxSample(input, ParseExpression, false);
				ParseSyntaxSample(L"module M; var x = " + input + L";", ParseModule, false);
			});
		}
	});

	TEST_CATEGORY(L"Expression printing preserves grouping and spans")
	{
		Pair<WString, WString> cases[] =
		{
			{ L"not a", L"(not a)" },
			{ L"not not a", L"(not (not a))" },
			{ L"not a in b", L"(not (a in b))" },
			{ L"a not in b", L"(a not in b)" },
			{ L"x in xs", L"(x in xs)" },
			{ L"x not in xs", L"(x not in xs)" },
			{ L"ok ? xs : ys", L"(ok ? xs : ys)" },
			{ L"x in (ok ? xs : ys)", L"(x in (ok ? xs : ys))" },
			{ L"x in ok ? xs : ys", L"((x in ok) ? xs : ys)" },
			{ L"(a in b) in flags", L"((a in b) in flags)" },
			{ L"a in (b not in c)", L"(a in (b not in c))" },
			{ L"(a in f)(b)", L"(a in f)(b)" },
		};
		for (auto [input, expected] : cases)
		{
			TEST_CASE(input)
			{
				auto expression = ParseSyntaxSample(input, ParseExpression);
				auto tree = CompactAst(expression);
				auto copy = CopyExpression(expression, false);
				TEST_ASSERT(CompactAst(copy) == tree);

				Dictionary<glr::ParsingAstBase*, glr::ParsingTextRange> ranges;
				auto print = [&](Ptr<WfExpression> node, bool record)
				{
					return GenerateToStream([&](TextWriter& writer)
					{
						if (record)
						{
							ranges.Clear();
							auto recorder = Ptr(new glr::ParsingGeneratedLocationRecorder(ranges));
							glr::ParsingWriter parsingWriter(writer, recorder, 0);
							WfPrint(node, L"", parsingWriter);
						}
						else
						{
							WfPrint(node, L"", writer);
						}
					});
				};
				for (auto record : { false, true })
				{
					auto text = print(copy, record);
					TEST_ASSERT(text == expected);
					auto reparsed = ParseSyntaxSample(text, ParseExpression);
					TEST_ASSERT(CompactAst(reparsed) == tree);
					TEST_ASSERT(print(reparsed, record) == expected);
					if (record)
					{
						auto span = [&](Ptr<WfExpression> node)
						{
							auto range = ranges[node.Obj()];
							return text.Sub(range.start.index, range.end.index - range.start.index + 1);
						};
						TEST_ASSERT(span(reparsed) == expected);
						if (input == L"not a")
						{
							auto unary = reparsed.Cast<WfUnaryExpression>();
							TEST_ASSERT(unary && unary->op == WfUnaryOperator::Not && span(unary->operand) == L"a");
						}
						if (input == L"x in (ok ? xs : ys)")
						{
							auto test = reparsed.Cast<WfSetTestingExpression>();
							TEST_ASSERT(test && span(test->collection) == L"(ok ? xs : ys)");
						}
						if (input == L"(a in f)(b)")
						{
							auto call = reparsed.Cast<WfCallExpression>();
							TEST_ASSERT(call && span(call->function) == L"(a in f)");
						}
					}
				}
			});
		}
	});

	TEST_CATEGORY(L"Base types and constructor initializers")
	{
		auto checkLists = [](const WString& prefix, const WString& first, const WString& second, auto verify)
		{
			Pair<WString, vint> cases[] =
			{
				{ L"{}", 0 },
				{ L": " + first + L" {}", 1 },
				{ L": " + first + L", " + second + L" {}", 2 },
				{ L": {}", -1 },
				{ L": , " + first + L" {}", -1 },
				{ L": " + first + L", {}", -1 },
				{ L": " + first + L",, " + second + L" {}", -1 },
				{ L": " + first + L"; " + second + L" {}", -1 },
			};
			for (auto [suffix, count] : cases)
			{
				auto input = prefix + L" " + suffix;
				TEST_CASE(input)
				{
					auto moduleInput = L"module M; " + input;
					if (count == -1)
					{
						ParseSyntaxSample(input, ParseDeclaration, false);
						ParseSyntaxSample(moduleInput, ParseModule, false);
						return;
					}

					auto declaration = ParseSyntaxSample(input, ParseDeclaration);
					verify(declaration, count);
					auto module = ParseSyntaxSample(moduleInput, ParseModule);
					TEST_ASSERT(module->declarations.Count() == 1);
					auto tree = CompactAst(declaration);
					TEST_ASSERT(CompactAst(module->declarations[0]) == tree);
					auto moduleTree = CompactAst(module);
					auto printedDeclaration = PrintSyntaxSample(declaration);
					auto printedModule = PrintSyntaxSample(module);
					TEST_ASSERT(CompactAst(ParseSyntaxSample(printedDeclaration, ParseDeclaration)) == tree);
					TEST_ASSERT(CompactAst(ParseSyntaxSample(printedModule, ParseModule)) == moduleTree);
				});
			}
		};
		auto checkBase = [](Ptr<WfType> type, vint index)
		{
			auto reference = type.Cast<WfReferenceType>();
			TEST_ASSERT(reference && reference->name.value == (index == 0 ? L"B" : L"C"));
		};
		for (auto prefix : { L"class A", L"interface A", L"interface A*" })
		{
			checkLists(prefix, L"B", L"C", [&](Ptr<WfDeclaration> declaration, vint count)
			{
				auto classDecl = declaration.Cast<WfClassDeclaration>();
				TEST_ASSERT(classDecl && classDecl->name.value == L"A" && classDecl->baseTypes.Count() == count);
				for (auto [base, index] : indexed(classDecl->baseTypes))
				{
					checkBase(base, index);
				}
			});
		}
		Pair<WString, WfConstructorType> constructors[] =
		{
			{ L"new ()", WfConstructorType::SharedPtr },
			{ L"new* ()", WfConstructorType::RawPtr },
		};
		for (auto [prefix, kind] : constructors)
		{
			checkLists(prefix, L"B()", L"C()", [&](Ptr<WfDeclaration> declaration, vint count)
			{
				auto ctor = declaration.Cast<WfConstructorDeclaration>();
				TEST_ASSERT(ctor && ctor->constructorType == kind && ctor->baseConstructorCalls.Count() == count);
				for (auto [call, index] : indexed(ctor->baseConstructorCalls))
				{
					TEST_ASSERT(call->arguments.Count() == 0);
					checkBase(call->type, index);
				}
			});
		}
	});

	TEST_CATEGORY(L"Test malformed variant extraction syntax")
	{
		const wchar_t* samples[] = { L"variant", L"variant in", L"variant value", L"variant in +" };
		for (auto sample : samples)
		{
			TEST_CASE(sample)
			{
				auto&& parser = GetWorkflowParser();
				List<glr::ParsingError> errors;
				auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
				ParseExpression(sample, parser);
				parser.OnError.Remove(handler);
				TEST_ASSERT(errors.Count() > 0);
			});
		}
	});

	TEST_CATEGORY(L"Test malformed variant type syntax")
	{
		auto&& parser = GetWorkflowParser();
		List<WString> itemNames;
		LoadSampleIndex(L"InvalidType", itemNames);
		for (auto itemName : itemNames)
		{
			TEST_CASE(itemName)
			{
				List<glr::ParsingError> errors;
				auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
				ParseType(LoadSample(L"InvalidType", itemName), parser);
				parser.OnError.Remove(handler);
				TEST_ASSERT(errors.Count() > 0);
			});
		}
	});

	const wchar_t* categories[] =
	{
		L"Expression",
		L"Statement",
		L"Declaration",
		L"Module"
	};

	for (vint i = 0; i < 4; i++)
	{
		auto category = categories[i];
		TEST_CATEGORY(L"Test against legal script: " + WString(category))
		{
			auto&& parser = GetWorkflowParser();
			List<WString> itemNames;
			LoadSampleIndex(category, itemNames);
			for (auto itemName : itemNames)
			{
				TEST_CASE(itemName)
				{
					TEST_PRINT(itemName);
					WString sample = LoadSample(category, itemName);

					List<glr::ParsingError> errors;
					auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
					Ptr<glr::ParsingAstBase> node;
					switch (i)
					{
					case 0:
						node = ParseExpression(sample, parser);
						break;
					case 1:
						node = ParseStatement(sample, parser);
						break;
					case 2:
						node = ParseDeclaration(sample, parser);
						break;
					case 3:
						node = ParseModule(sample, parser);
						break;
					}
					parser.OnError.Remove(handler);
					TEST_ASSERT(node);

					LogSampleParseResult(category, itemName, sample, node);
				});
			}
		});
	}
}
