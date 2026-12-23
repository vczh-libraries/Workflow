#include "../../Source/Helper.h"
#include "../../Source/CppTypes.h"
#include "../../../Source/Runtime/WfRuntimeTypeDescriptor.h"

extern WfCpuArchitecture testCpuArchitecture;

namespace vl::workflow::analyzer::rpc_compiling
{
	bool IsSerializableType(ITypeInfo* type, ITypeDescriptor* rpcInterfaceAttrTd, const SortedList<ITypeDescriptor*>& rpcInterfaceTds);
}

void LoadMultipleSamples(WfLexicalScopeManager* manager, const WString& sampleName)
{
	List<WString> itemNames;
	LoadSampleIndex(sampleName, itemNames);
	for (auto itemName : itemNames)
	{
		WString sample = LoadSample(sampleName, itemName);
		auto module = ParseModule(sample, GetWorkflowParser());
		manager->AddModule(module);

		auto sampleModule = GenerateToStream([&](StreamWriter& writer)
		{
			WfPrint(module, L"", writer);
		});
		LogSampleParseResult(sampleName, itemName, sampleModule, module);
	}
}

TEST_FILE
{
	TEST_CASE(L"Negative literal types and syntax")
	{
		WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);
		auto check = [&](const WString& declaration, ITypeDescriptor* expected, const WString& magnitude, bool typedOperand = false)
		{
			TEST_PRINT(declaration);
			manager.Clear(true, true);
			auto module = ParseModule(L"module M; using system::*; " + declaration, GetWorkflowParser());
			TEST_ASSERT(module);
			manager.AddModule(module);
			manager.Rebuild(true);
			for (auto&& error : manager.errors)
			{
				TEST_PRINT(error.message);
			}
			TEST_ASSERT(manager.errors.Count() == 0);
			auto expression = module->declarations[0].Cast<WfVariableDeclaration>()->expression;
			auto checkType = [&](Ptr<WfExpression> expr)
			{
				TEST_ASSERT(manager.expressionResolvings[expr.Obj()].type->GetTypeDescriptor() == expected);
			};
			checkType(expression);
			if (auto infer = expression.Cast<WfInferExpression>())
			{
				expression = infer->expression;
				checkType(expression);
			}
			auto unary = expression.Cast<WfUnaryExpression>();
			TEST_ASSERT(unary && unary->op == WfUnaryOperator::Negative);
			auto operand = unary->operand;
			checkType(operand);
			TEST_ASSERT((operand.Cast<WfInferExpression>() != nullptr) == typedOperand);
			if (auto infer = operand.Cast<WfInferExpression>())
			{
				operand = infer->expression;
				checkType(operand);
			}
			if (magnitude.IndexOf(L'.') == -1)
			{
				TEST_ASSERT(operand.Cast<WfIntegerExpression>()->value.value == magnitude);
			}
			else
			{
				TEST_ASSERT(operand.Cast<WfFloatingExpression>()->value.value == magnitude);
			}
		};
		auto int8 = GetTypeDescriptor<vint8_t>();
		check(L"var x : Int8 = -7;", int8, L"7");
		check(L"var x = (-7) of Int8;", int8, L"7");
		check(L"var x = -7 of Int8;", int8, L"7", true);
		check(L"var x : Int8 = -0;", int8, L"0");
		check(L"var x : Int8 = -128;", int8, L"128");
		check(L"var x = (-128) of Int8;", int8, L"128");
		check(L"var x : Int16 = -32768;", GetTypeDescriptor<vint16_t>(), L"32768");
		check(L"var x : Int32 = -2147483648;", GetTypeDescriptor<vint32_t>(), L"2147483648");
		check(L"var x : Int64 = -9223372036854775808;", GetTypeDescriptor<vint64_t>(), L"9223372036854775808");
		check(L"var n : int = -2147483648;", manager.cputdSInt, L"2147483648");
		check(L"var x : object = -2147483648;", manager.cputdSInt, L"2147483648");
		check(L"var x : Single = -7;", GetTypeDescriptor<float>(), L"7");
		check(L"var x : Single = -7.0;", GetTypeDescriptor<float>(), L"7.0");
		check(L"var x = -7;", manager.cputdSInt, L"7");
		check(L"var x = -7.0;", GetTypeDescriptor<double>(), L"7.0");
	});

	TEST_CATEGORY(L"Rebuilding retained virtual expansions")
	{
		for (auto sampleName : { L"ForEach", L"VariantIteration", L"VariantIterationCopied", L"BindLet", L"BindLetProperty", L"CoEnum2", L"VariantStateMachine" })
		{
			TEST_CASE(sampleName)
			{
				WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);
				auto module = ParseModule(LoadSample(L"Codegen", sampleName), GetWorkflowParser());
				TEST_ASSERT(module);
				manager.AddModule(module);
				bool variantIteration = WString(sampleName) == L"VariantIteration" || WString(sampleName) == L"VariantIterationCopied";
				List<Ptr<WfCallExpression>> previousCalls; // Ptr<T> keeps the lifecycle of these nodes, preventing the next compiling creating new nodes accidentally at the same address
				for (vint i = 0; i < 3; i++)
				{
					manager.Rebuild(i != 0);
					for (auto&& error : manager.errors)
					{
						TEST_PRINT(error.message);
					}
					TEST_ASSERT(manager.errors.Count() == 0);
					TEST_ASSERT((manager.callExpressionTypedResults.Count() > 0) == variantIteration);
					for (auto [call, index] : indexed(manager.callExpressionTypedResults.Keys()))
					{
						TEST_ASSERT(!previousCalls.Contains(call));
						auto type = manager.callExpressionTypedResults.Values()[index];
						TEST_ASSERT(type->GetDecorator() == ITypeInfo::Variant);
						TEST_ASSERT(manager.expressionResolvings[call].type == type);
						TEST_ASSERT(manager.expressionResolvings[call->function.Obj()].methodInfo->GetName() == L"GetCurrent");
					}
					TEST_ASSERT(GenerateAssembly(&manager));
					CopyFrom(previousCalls, From(manager.callExpressionTypedResults.Keys()).Select([](WfCallExpression* call) { return Ptr(call); }));
					if (i == 1)
					{
						manager.Clear(true, false);
						TEST_ASSERT(manager.callExpressionTypedResults.Count() == 0);
					}
				}

				auto copied = CopyModule(module, false);
				manager.Clear(true, true);
				TEST_ASSERT(manager.callExpressionTypedResults.Count() == 0);
				manager.AddModule(copied);
				manager.Rebuild(true);
				TEST_ASSERT(manager.errors.Count() == 0);
				TEST_ASSERT((manager.callExpressionTypedResults.Count() > 0) == variantIteration);

				manager.Clear(true, true);
				TEST_ASSERT(manager.callExpressionTypedResults.Count() == 0);
				manager.AddModule(LoadSample(L"Codegen", L"ForEach"));
				manager.Rebuild(true);
				TEST_ASSERT(manager.errors.Count() == 0);
				TEST_ASSERT(manager.callExpressionTypedResults.Count() == 0);
			});
		}
	});

	TEST_CASE(L"Copy generated call types only within the supplied manager")
	{
		WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);
		manager.AddModule(LoadSample(L"Codegen", L"VariantIteration"));
		manager.Rebuild(true);
		TEST_ASSERT(manager.errors.Count() == 0);
		TEST_ASSERT(manager.callExpressionTypedResults.Count() > 0);
		auto call = manager.callExpressionTypedResults.Keys()[0];
		auto type = manager.callExpressionTypedResults.Values()[0];
		auto plainCopy = CopyExpression(call, true).Cast<WfCallExpression>();
		TEST_ASSERT(!manager.callExpressionTypedResults.Keys().Contains(plainCopy.Obj()));
		auto analyzedCopy = CopyExpression(static_cast<WfExpression*>(call), true, &manager).Cast<WfCallExpression>();
		TEST_ASSERT(analyzedCopy != call);
		TEST_ASSERT(manager.callExpressionTypedResults[analyzedCopy.Obj()] == type);
		auto copiedAgain = CopyExpression(analyzedCopy.Obj(), false, &manager).Cast<WfCallExpression>();
		TEST_ASSERT(manager.callExpressionTypedResults[copiedAgain.Obj()] == type);

		auto ordinaryCall = ParseExpression(L"Render(1)", GetWorkflowParser());
		auto ordinaryCopy = CopyExpression(ordinaryCall, true, &manager).Cast<WfCallExpression>();
		TEST_ASSERT(ordinaryCopy);
		TEST_ASSERT(!manager.callExpressionTypedResults.Keys().Contains(ordinaryCopy.Obj()));
		manager.Clear(false, true);
		TEST_ASSERT(manager.callExpressionTypedResults.Count() == 0);
	});

	TEST_CASE(L"Test building global name")
	{
		WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);
		LoadMultipleSamples(&manager, L"AnalyzerScope");
		manager.Rebuild(false);

		{
			auto parent = manager.globalName;
			auto name = parent->children[L"system"];
			TEST_ASSERT(name->typeDescriptor == 0);
			TEST_ASSERT(name->declarations.Count() == 0);
			TEST_ASSERT(name->parent == parent.Obj());
		}
		{
			auto parent = manager.globalName->children[L"system"];
			auto name = parent->children[L"Object"];
			TEST_ASSERT(name->typeDescriptor == GetTypeDescriptor<Value>());
			TEST_ASSERT(name->declarations.Count() == 0);
			TEST_ASSERT(name->parent == parent.Obj());
		}
		{
			auto parent = manager.globalName->children[L"system"]->children[L"reflection"];
			auto name = parent->children[L"TypeDescriptor"];
			TEST_ASSERT(name->typeDescriptor == GetTypeDescriptor<ITypeDescriptor>());
			TEST_ASSERT(name->declarations.Count() == 0);
			TEST_ASSERT(name->parent == parent.Obj());
		}
		{
			auto parent = manager.globalName;
			auto name = parent->children[L"test"];
			TEST_ASSERT(name->typeDescriptor == 0);
			TEST_ASSERT(name->declarations.Count() == 2);
			TEST_ASSERT(manager.namespaceNames[name->declarations[0].Cast<WfNamespaceDeclaration>().Obj()] == name);
			TEST_ASSERT(manager.namespaceNames[name->declarations[1].Cast<WfNamespaceDeclaration>().Obj()] == name);
			TEST_ASSERT(name->parent == parent.Obj());
		}
		{
			auto parent = manager.globalName->children[L"test"];
			auto name = parent->children[L"itoa"];
			TEST_ASSERT(name->typeDescriptor == 0);
			TEST_ASSERT(name->declarations.Count() == 1);
			TEST_ASSERT(name->parent == parent.Obj());

			auto function = name->declarations[0].Cast<WfFunctionDeclaration>();
			TEST_ASSERT(function->name.value == L"itoa");
		}
		{
			auto parent = manager.globalName;
			auto name = parent->children[L"main"];
			TEST_ASSERT(name->typeDescriptor == 0);
			TEST_ASSERT(name->declarations.Count() == 1);
			TEST_ASSERT(name->parent == parent.Obj());

			auto function = name->declarations[0].Cast<WfFunctionDeclaration>();
			TEST_ASSERT(function->name.value == L"main");
		}
	});

	TEST_CASE(L"RPC variant validation terminates on repeated and cyclic struct metadata")
	{
		using namespace vl::workflow::typeimpl;
		auto leaf = Ptr(new WfStruct(L"test::RpcMetadataLeaf"));
		auto node = Ptr(new WfStruct(L"test::RpcMetadataNode"));
		auto leafType = Ptr(new TypeDescriptorTypeInfo(leaf.Obj(), TypeInfoHint::Normal));
		auto nodeType = Ptr(new TypeDescriptorTypeInfo(node.Obj(), TypeInfoHint::Normal));
		auto childrenType = Ptr(new GenericTypeInfo(Ptr(new TypeDescriptorTypeInfo(GetTypeDescriptor<IValueList>(), TypeInfoHint::Normal))));
		childrenType->AddGenericArgument(nodeType);
		auto children = Ptr(new WfStructField(node.Obj(), L"children"));
		children->SetReturn(Ptr(new SharedPtrTypeInfo(childrenType)));
		node->AddMember(children);
		for (auto name : { L"first", L"second" })
		{
			auto field = Ptr(new WfStructField(node.Obj(), name));
			field->SetReturn(leafType);
			node->AddMember(field);
		}

		SortedList<ITypeDescriptor*> rpcInterfaces;
		auto rpcAttribute = GetTypeDescriptor<vl::__vwsn::att_rpc_Interface>();
		TEST_ASSERT(rpc_compiling::IsSerializableType(nodeType.Obj(), rpcAttribute, rpcInterfaces));

		auto payload = Ptr(new WfStructField(leaf.Obj(), L"payload"));
		payload->SetReturn(TypeInfoRetriver<Variant<vint, WString>>::CreateTypeInfo());
		leaf->AddMember(payload);
		TEST_ASSERT(!rpc_compiling::IsSerializableType(nodeType.Obj(), rpcAttribute, rpcInterfaces));
	});

	TEST_CATEGORY(L"Test against illegal scripts")
	{
		List<WString> itemNames;
		LoadSampleIndex(L"AnalyzerError", itemNames);

		Dictionary<WString, WString> offendingExpressions;
		offendingExpressions.Add(L"A10_NegativeVariableNarrowing", L"-y");
		offendingExpressions.Add(L"A12_NegativeWeakCast", L"7");
		offendingExpressions.Add(L"A13_Int8NegativeOverflow", L"-129");
		offendingExpressions.Add(L"A13_Int8PositiveOverflow", L"128");
		offendingExpressions.Add(L"A13_Int64NegativeOverflow", L"-9223372036854775809");
		offendingExpressions.Add(L"A13_NegativeTypedOperand", L"128");
		offendingExpressions.Add(L"A16_NegativeUnsigned", L"-(7 of UInt8)");
		offendingExpressions.Add(L"F2_LetOutOfScope", L"X");

		WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);

		for (auto itemName : itemNames)
		{
			TEST_CASE(itemName)
			{
				manager.Clear(true, true);
				WString sample = LoadSample(L"AnalyzerError", itemName);
				auto module = ParseModule(sample, GetWorkflowParser());
				TEST_ASSERT(module);
				manager.AddModule(sample);
				manager.Rebuild(true);

				if (manager.errors.Count() == 0 && manager.rpcMetadata)
				{
					GenerateModuleRpc(&manager, L"Assembly");
				}

				if (manager.errors.Count() == 0)
				{
					WfCppConfig(&manager, L"Assembly", L"Namespace");
				}

				auto sampleModule = GenerateToStream([&](StreamWriter& writer)
				{
					WfPrint(module, L"", writer);
				});
				LogSampleParseResult(L"AnalyzerError", itemName, sampleModule, module, &manager);

				const wchar_t* reading = itemName.Buffer();
				vint index = wcschr(reading, L'_') - reading;
				WString errorCode = itemName.Left(index);
				TEST_ASSERT(manager.errors.Count() > 0);
				TEST_ASSERT(manager.errors[0].message.Left(index + 1) == errorCode + L":");
				if (offendingExpressions.Keys().Contains(itemName))
				{
					TEST_ASSERT(manager.errors.Count() == 1);
					auto range = manager.errors[0].codeRange;
					auto text = sample.Sub(range.start.index, range.end.index - range.start.index + 1);
					TEST_PRINT(text);
					TEST_ASSERT(text == offendingExpressions[itemName]);
					if (itemName == L"F2_LetOutOfScope")
					{
						TEST_ASSERT(sample.Sub(range.start.index - 7, 8) == L"return X");
					}
				}
			});
		}
	});
}
