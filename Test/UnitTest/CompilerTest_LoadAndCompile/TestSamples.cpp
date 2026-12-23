#include "../../Source/Helper.h"
#include "../../../Source/Parser/Generated/WorkflowAst_Json.h"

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
			auto compact = GenerateToStream([&](StreamWriter& writer)
			{
				json_visitor::AstVisitor visitor(writer);
				visitor.printAstCodeRange = false;
				visitor.printTokenCodeRange = false;
				visitor.Print(node.Obj());
			});
			glr::json::Parser jsonParser;
			auto json = glr::json::JsonParse(compact, jsonParser).Cast<glr::json::JsonObject>();
			auto restored = json_reader::AstVisitor().ReadJson(json.Obj()).Cast<WfExpression>();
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
		auto print = [](auto node)
		{
			return stream::GenerateToStream([&](TextWriter& writer)
			{
				WfPrint(node, L"", writer);
			});
		};
		List<glr::ParsingError> errors;
		auto handler = glr::InstallDefaultErrorMessageGenerator(parser, errors);
		auto declaration = ParseDeclaration(LoadSample(L"Declaration", L"VariantTypes"), parser);
		auto copiedDeclaration = CopyDeclaration(declaration, false);
		auto declarationText = print(copiedDeclaration);
		TEST_ASSERT(declarationText == print(declaration));
		TEST_ASSERT(declarationText == print(ParseDeclaration(declarationText, parser)));

		auto expression = ParseExpression(LoadSample(L"Expression", L"VariantType"), parser);
		auto copiedExpression = CopyExpression(expression, false);
		auto expressionText = print(copiedExpression);
		TEST_ASSERT(expressionText == print(expression));
		TEST_ASSERT(expressionText == print(ParseExpression(expressionText, parser)));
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
		auto printed = stream::GenerateToStream([&](TextWriter& writer) { WfPrint(copied, L"", writer); });
		verify(ParseExpression(printed, parser));
		auto chain = ParseExpression(LoadSample(L"Expression", L"VariantExtractChain"), parser).Cast<WfUnaryExpression>();
		TEST_ASSERT(chain && chain->op == WfUnaryOperator::VariantExtract);
		auto inner = chain->operand.Cast<WfUnaryExpression>();
		TEST_ASSERT(inner && inner->op == WfUnaryOperator::VariantExtract);
		TEST_ASSERT(inner->operand.Cast<WfTypeCastingExpression>());
		parser.OnError.Remove(handler);
		TEST_ASSERT(errors.Count() == 0);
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
