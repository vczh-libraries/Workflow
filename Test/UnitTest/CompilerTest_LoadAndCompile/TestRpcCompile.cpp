#include "../../Source/Helper.h"

extern WfCpuArchitecture testCpuArchitecture;

static bool DecodeRpcName(const WString& rpcLine, WString& itemName, WString& itemResult)
{
	const wchar_t* reading = rpcLine.Buffer();
	auto eq = wcschr(reading, L'=');
	if (!eq) return false;
	vint index = eq - reading;
	itemName = rpcLine.Sub(0, index);
	itemResult = rpcLine.Sub(index + 1, rpcLine.Length() - index - 1);
	return true;
}

static WString MakeRpcCppAssemblyName(const WString& itemName)
{
	return L"Rpc_" + itemName;
}

struct RpcEventBridgeInfo : Object
{
	WString				interfaceFullName;
	WString				eventName;
	WString				eventIdName;
	WString				handlerType;
	List<WString>		argumentTypes;
	List<WString>		argumentValueTypes;
};

static Ptr<List<Ptr<RpcEventBridgeInfo>>> CollectRpcEventBridgeInfos(WfLexicalScopeManager& manager, const WString& itemName)
{
	auto eventInfos = Ptr(new List<Ptr<RpcEventBridgeInfo>>());
	WfCppConfig cppConfig(&manager, MakeRpcCppAssemblyName(itemName), L"vl_workflow_global");

	for (auto eventFullName : manager.rpcMetadata->eventFullNames)
	{
		vint delimiter = -1;
		for (vint i = 0; i < eventFullName.Length(); i++)
		{
			if (eventFullName[i] == L'.')
			{
				delimiter = i;
			}
		}
		CHECK_ERROR(delimiter != -1 && delimiter < eventFullName.Length() - 1, L"CollectRpcEventBridgeInfos: Invalid RPC event full name.");

		auto bridgeInfo = Ptr(new RpcEventBridgeInfo);
		bridgeInfo->interfaceFullName = eventFullName.Sub(0, delimiter);
		bridgeInfo->eventName = eventFullName.Sub(delimiter + 1, eventFullName.Length() - delimiter - 1);
		bridgeInfo->eventIdName = rpc_generating::MangleRpcFullName(eventFullName);

		auto td = rpc_generating::FindRpcTypeDescriptor(&manager, bridgeInfo->interfaceFullName);
		CHECK_ERROR(td, L"CollectRpcEventBridgeInfos: Failed to find RPC interface type descriptor.");
		auto eventInfo = td->GetEventByName(bridgeInfo->eventName, false);
		CHECK_ERROR(eventInfo, L"CollectRpcEventBridgeInfos: Failed to find event metadata.");

		auto handlerType = eventInfo->GetHandlerType();
		bridgeInfo->handlerType = cppConfig.ConvertType(handlerType);
		auto functionType = handlerType->GetElementType();
		for (vint i = 1; i < functionType->GetGenericArgumentCount(); i++)
		{
			auto argumentType = functionType->GetGenericArgument(i);
			bridgeInfo->argumentTypes.Add(cppConfig.ConvertArgumentType(argumentType));
			bridgeInfo->argumentValueTypes.Add(cppConfig.ConvertType(argumentType));
		}
		eventInfos->Add(bridgeInfo);
	}

	return eventInfos;
}

static Ptr<List<WString>> CollectRpcServiceNames(WfLexicalScopeManager& manager)
{
	auto serviceNames = Ptr(new List<WString>);
	auto ctorAttribute = GetTypeDescriptor<vl::__vwsn::att_rpc_Ctor>();
	for (auto typeFullName : manager.rpcMetadata->typeFullNames)
	{
		auto td = rpc_generating::FindRpcTypeDescriptor(&manager, typeFullName);
		CHECK_ERROR(td, L"CollectRpcServiceNames: Failed to find RPC interface type descriptor.");
		bool hasCtorAttribute = false;
		for (vint i = 0; i < td->GetAttributeCount(); i++)
		{
			if (td->GetAttribute(i)->GetAttributeType() == ctorAttribute)
			{
				hasCtorAttribute = true;
				break;
			}
		}
		if (hasCtorAttribute)
		{
			serviceNames->Add(typeFullName);
		}
	}
	return serviceNames;
}

static void VerifyRpcSample(Ptr<WfModule> definitionModule, Ptr<WfModule> clientModule, Ptr<WfModule> serviceModule)
{
	TEST_ASSERT(serviceModule->declarations.Count() == 1);
	auto serviceMain = serviceModule->declarations[0].Cast<WfFunctionDeclaration>();
	TEST_ASSERT(serviceMain);
	TEST_ASSERT(serviceMain->name.value == L"serviceMain");

	bool clientMainExists = false;
	for (auto declaration : clientModule->declarations)
	{
		if (auto function = declaration.Cast<WfFunctionDeclaration>())
		{
			if (function->name.value == L"clientMain")
			{
				clientMainExists = true;
				break;
			}
		}
	}
	TEST_ASSERT(clientMainExists);

	for (auto declaration : definitionModule->declarations)
	{
		TEST_ASSERT(!declaration.Cast<WfVariableDeclaration>());
	}
}

static void CompileRpcSample(
	WfLexicalScopeManager& manager,
	const WString& itemName,
	const WString& definitionSample,
	const WString& clientSample,
	const WString& serviceSample,
	Ptr<WfModule>& wrapperModule,
	Ptr<WfModule>& wrapperJsonModule
)
{
	manager.Clear(true, true);

	auto definitionModule = ParseModule(definitionSample, GetWorkflowParser());
	TEST_ASSERT(definitionModule);
	TEST_ASSERT(manager.errors.Count() == 0);

	auto clientModule = ParseModule(clientSample, GetWorkflowParser());
	TEST_ASSERT(clientModule);
	TEST_ASSERT(manager.errors.Count() == 0);

	auto serviceModule = ParseModule(serviceSample, GetWorkflowParser());
	TEST_ASSERT(serviceModule);
	TEST_ASSERT(manager.errors.Count() == 0);
	VerifyRpcSample(definitionModule, clientModule, serviceModule);

	manager.AddModule(definitionModule);
	manager.Rebuild(true);
	TEST_ASSERT(manager.errors.Count() == 0);
	TEST_ASSERT(manager.rpcMetadata);
	TEST_ASSERT(manager.rpcMetadata->metadataModule);

	wrapperModule = GenerateModuleRpc(&manager, MakeRpcCppAssemblyName(itemName));
	TEST_ASSERT(wrapperModule);
	TEST_ASSERT(manager.errors.Count() == 0);

	wrapperJsonModule = GenerateModuleRpcJson(&manager, MakeRpcCppAssemblyName(itemName));
	TEST_ASSERT(wrapperJsonModule);
	TEST_ASSERT(manager.errors.Count() == 0);
}

static WString PrintModule(Ptr<WfModule> module)
{
	return GenerateToStream([&](StreamWriter& writer)
	{
		WfPrint(module, L"", writer);
	});
}

static void VerifyRpcMetadata(WfLexicalScopeManager& manager)
{
	auto metadataModule = manager.rpcMetadata->metadataModule;
	auto expectedMetadata = PrintModule(metadataModule);

	manager.Clear(true, true);
	auto copiedModule = CopyAndClearRpcMetadata(metadataModule);
	TEST_ASSERT(copiedModule);

	manager.AddModule(copiedModule);
	manager.Rebuild(true);
	TEST_ASSERT(manager.errors.Count() == 0);
	TEST_ASSERT(manager.rpcMetadata);
	TEST_ASSERT(manager.rpcMetadata->metadataModule);

	auto actualMetadata = PrintModule(manager.rpcMetadata->metadataModule);
	TEST_ASSERT(expectedMetadata == actualMetadata);
}

static Ptr<WfModule> MergeRpcSampleModulesForLog(Ptr<WfModule> definitionModule, Ptr<WfModule> clientModule, Ptr<WfModule> serviceModule)
{
	auto module = Ptr(new WfModule);
	module->moduleType = definitionModule->moduleType;
	module->name = definitionModule->name;
	for (auto path : definitionModule->paths)
	{
		module->paths.Add(path);
	}
	for (auto declaration : definitionModule->declarations)
	{
		module->declarations.Add(declaration);
	}
	for (auto declaration : serviceModule->declarations)
	{
		module->declarations.Add(declaration);
	}
	for (auto declaration : clientModule->declarations)
	{
		module->declarations.Add(declaration);
	}
	return module;
}

static Ptr<WfModule> CreateRpcDefinitionModuleForLink(Ptr<WfModule> definitionModule)
{
	auto module = Ptr(new WfModule);
	module->moduleType = definitionModule->moduleType;
	module->name = definitionModule->name;
	for (auto path : definitionModule->paths)
	{
		module->paths.Add(path);
	}
	for (auto declaration : definitionModule->declarations)
	{
		if (!declaration.Cast<WfFunctionDeclaration>())
		{
			module->declarations.Add(declaration);
		}
	}
	return module;
}

static Ptr<WfModule> CreateRpcTestModuleForLink(Ptr<WfModule> definitionModule, Ptr<WfModule> clientModule, Ptr<WfModule> serviceModule)
{
	auto module = Ptr(new WfModule);
	module->moduleType = serviceModule->moduleType;
	module->name = serviceModule->name;
	for (auto path : serviceModule->paths)
	{
		module->paths.Add(path);
	}
	for (auto declaration : definitionModule->declarations)
	{
		if (declaration.Cast<WfFunctionDeclaration>())
		{
			module->declarations.Add(declaration);
		}
	}
	for (auto declaration : serviceModule->declarations)
	{
		module->declarations.Add(declaration);
	}
	for (auto declaration : clientModule->declarations)
	{
		module->declarations.Add(declaration);
	}
	return module;
}

class RpcWrapperVisitor : public traverse_visitor::AstVisitor
{
public:
	List<WfSwitchStatement*>			switches;
	List<WfReferenceExpression*>		jsonObjectReferences;

	void Traverse(WfIfStatement* node)override
	{
		TEST_ASSERT(node->trueBranch.Cast<WfBlockStatement>());
		TEST_ASSERT(!node->falseBranch || node->falseBranch.Cast<WfBlockStatement>() || node->falseBranch.Cast<WfIfStatement>());
	}

	void Traverse(WfSwitchStatement* node)override
	{
		for (auto switchCase : node->caseBranches)
		{
			TEST_ASSERT(switchCase->statement.Cast<WfBlockStatement>());
		}
		TEST_ASSERT(!node->defaultBranch || node->defaultBranch.Cast<WfBlockStatement>());
		switches.Add(node);
	}

	void Traverse(WfTryStatement* node)override
	{
		TEST_ASSERT(node->protectedStatement.Cast<WfBlockStatement>());
		TEST_ASSERT(!node->catchStatement || node->catchStatement.Cast<WfBlockStatement>());
		TEST_ASSERT(!node->finallyStatement || node->finallyStatement.Cast<WfBlockStatement>());
	}

	void Traverse(WfVariableDeclaration* node)override
	{
		TEST_ASSERT(node->name.value != L"object");
	}

	void Traverse(WfReferenceExpression* node)override
	{
		TEST_ASSERT(node->name.value != L"object");
		if (node->name.value == L"jsonObject")
		{
			jsonObjectReferences.Add(node);
		}
	}
};

static void LinkRpcSample(
	WfLexicalScopeManager& manager,
	const WString& itemName,
	const WString& definitionSample,
	const WString& clientSample,
	const WString& serviceSample,
	Ptr<WfModule> wrapperModule,
	Ptr<WfModule> wrapperJsonModule
)
{
	manager.Clear(true, true);

	auto definitionModule = ParseModule(definitionSample, GetWorkflowParser());
	TEST_ASSERT(definitionModule);
	TEST_ASSERT(manager.errors.Count() == 0);

	auto clientModule = ParseModule(clientSample, GetWorkflowParser());
	TEST_ASSERT(clientModule);
	TEST_ASSERT(manager.errors.Count() == 0);

	auto serviceModule = ParseModule(serviceSample, GetWorkflowParser());
	TEST_ASSERT(serviceModule);
	TEST_ASSERT(manager.errors.Count() == 0);
	TEST_ASSERT(wrapperModule);
	TEST_ASSERT(wrapperJsonModule);

	// Linking consumes the trees directly and cannot detect invalid printed statement bodies.
	RpcWrapperVisitor visitor;
	visitor.InspectInto(wrapperModule.Obj());
	visitor.InspectInto(wrapperJsonModule.Obj());

	manager.AddModule(CreateRpcDefinitionModuleForLink(definitionModule));
	manager.AddModule(CreateRpcTestModuleForLink(definitionModule, clientModule, serviceModule));
	manager.AddModule(wrapperModule);
	manager.AddModule(wrapperJsonModule);
	manager.Rebuild(true, nullptr, false);
	LogSampleParseResult(
		L"Rpc",
		itemName,
		definitionSample + L"\r\n" + serviceSample + L"\r\n" + clientSample,
		MergeRpcSampleModulesForLog(definitionModule, clientModule, serviceModule),
		&manager
	);
	TEST_ASSERT(manager.errors.Count() == 0);

	for (auto node : visitor.switches)
	{
		auto expanded = node->expandedStatement.Cast<WfBlockStatement>();
		TEST_ASSERT(expanded);
		// An empty switch only evaluates the selector.
		auto branch = expanded->statements.Count() == 2 ? expanded->statements[1] : nullptr;
		for (auto switchCase : node->caseBranches)
		{
			auto ifStat = branch.Cast<WfIfStatement>();
			TEST_ASSERT(ifStat);
			auto body = ifStat->trueBranch.Cast<WfBlockStatement>();
			TEST_ASSERT(body);
			TEST_ASSERT(body->statements.Count() == switchCase->statement.Cast<WfBlockStatement>()->statements.Count());
			branch = ifStat->falseBranch;
		}
		TEST_ASSERT(node->defaultBranch ? branch.Cast<WfBlockStatement>() != nullptr : !branch);
	}

	bool foundJsonLocal = false;
	for (auto reference : visitor.jsonObjectReferences)
	{
		// Struct constructor keys are field names, not resolved expressions.
		auto index = manager.expressionResolvings.Keys().IndexOf(reference);
		if (index == -1) continue;
		auto symbol = manager.expressionResolvings.Values()[index].symbol;
		TEST_ASSERT(symbol);
		auto variable = symbol->creatorNode.Cast<WfVariableDeclaration>();
		TEST_ASSERT(variable && variable->name.value == L"jsonObject");
		foundJsonLocal = true;
	}
	TEST_ASSERT(foundJsonLocal);
}

TEST_FILE
{
	WfLexicalScopeManager manager(GetWorkflowParser(), testCpuArchitecture);

	TEST_CATEGORY(L"RPC compilation")
	{
		List<WString> rpcNames, reflectableAssemblies;
		Dictionary<WString, WString> assemblyNames;
		Dictionary<WString, WString> assemblyEntries;
		Dictionary<WString, WString> assemblyCppEntries;
		Dictionary<WString, Ptr<List<Ptr<RpcEventBridgeInfo>>>> rpcEventBridgeInfosPerItem;
		Dictionary<WString, Ptr<List<WString>>> rpcServiceNamesPerItem;
		LoadSampleIndex(L"Rpc", rpcNames);

		for (auto rpcLine : rpcNames)
		{
			WString itemName, itemResult;
			if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

			TEST_CASE(itemName)
			{
				TEST_PRINT(itemName);
				auto definitionSample = LoadSample(L"Rpc", itemName);
				auto clientSample = LoadSample(L"Rpc", itemName + L"_Client");
				auto serviceSample = LoadSample(L"Rpc", itemName + L"_Service");
				Ptr<WfModule> wrapperModule;
				Ptr<WfModule> wrapperJsonModule;

				CompileRpcSample(
					manager,
					itemName,
					definitionSample,
					clientSample,
					serviceSample,
					wrapperModule,
					wrapperJsonModule
				);
				VerifyRpcMetadata(manager);
				{
					rpcEventBridgeInfosPerItem.Add(itemName, CollectRpcEventBridgeInfos(manager, itemName));
					rpcServiceNamesPerItem.Add(itemName, CollectRpcServiceNames(manager));

					auto wrapperString = GenerateToStream([&](StreamWriter& writer)
					{
						WfPrint(wrapperModule, L"", writer);
					});
					auto wrapperJsonString = GenerateToStream([&](StreamWriter& writer)
					{
						WfPrint(wrapperJsonModule, L"", writer);
					});
					auto metadataString = GenerateToStream([&](StreamWriter& writer)
					{
						WfPrint(manager.rpcMetadata->metadataModule, L"", writer);
					});
					auto dtsString = manager.rpcMetadata->dts;

					auto outputFolder = FilePath(GetRpcMetadataOutputPath());
					Folder folder(outputFolder);
					if (!folder.Exists())
					{
						folder.Create(false);
					}

					auto metadataPath = outputFolder / (L"Metadata_" + itemName + L".txt");
					{
						FileStream fileStream(metadataPath.GetFullPath(), FileStream::WriteOnly);
						BomEncoder encoder(BomEncoder::Utf8);
						EncoderStream encoderStream(fileStream, encoder);
						StreamWriter writer(encoderStream);
						writer.WriteString(metadataString);
					}

					auto dtsPath = outputFolder / (L"Serialization_" + itemName + L".d.ts");
					{
						FileStream fileStream(dtsPath.GetFullPath(), FileStream::WriteOnly);
						BomEncoder encoder(BomEncoder::Utf8);
						EncoderStream encoderStream(fileStream, encoder);
						StreamWriter writer(encoderStream);
						writer.WriteString(dtsString);
					}

					auto outputPath = outputFolder / (L"Wrapper_" + itemName + L".txt");
					FileStream fileStream(outputPath.GetFullPath(), FileStream::WriteOnly);
					BomEncoder encoder(BomEncoder::Utf8);
					EncoderStream encoderStream(fileStream, encoder);
					StreamWriter writer(encoderStream);
					writer.WriteString(wrapperString);

					auto outputJsonPath = outputFolder / (L"Wrapper_" + itemName + L"_Json.txt");
					FileStream fileJsonStream(outputJsonPath.GetFullPath(), FileStream::WriteOnly);
					BomEncoder jsonEncoder(BomEncoder::Utf8);
					EncoderStream jsonEncoderStream(fileJsonStream, jsonEncoder);
					StreamWriter jsonWriter(jsonEncoderStream);
					jsonWriter.WriteString(wrapperJsonString);
				}

				LinkRpcSample(
					manager,
					itemName,
					definitionSample,
					clientSample,
					serviceSample,
					wrapperModule,
					wrapperJsonModule
				);

				auto assembly = GenerateAssembly(&manager);
				TEST_ASSERT(assembly);
				auto&& before = assembly->insBeforeCodegen->instructionCodeMapping;
				auto&& after = assembly->insAfterCodegen->instructionCodeMapping;
				TEST_ASSERT(before.Count() == assembly->instructions.Count());
				TEST_ASSERT(after.Count() == assembly->instructions.Count());
				if (itemName == L"RequestService")
				{
					bool foundServiceLiteral = false;
					bool foundJsonLocal = false;
					for (auto&& [range, index] : indexed(after))
					{
						if (range.codeIndex == -1) continue;
						auto&& code = assembly->insAfterCodegen->moduleCodes[range.codeIndex];
						auto text = code.Sub(range.start.index, range.end.index - range.start.index + 1);
						if (text == L"\"Hello\"")
						{
							auto&& original = before[index];
							TEST_ASSERT(original.codeIndex == range.codeIndex);
							TEST_ASSERT(serviceSample.Sub(original.start.index, original.end.index - original.start.index + 1) == text);
							foundServiceLiteral = true;
						}
						if (text == L"jsonObject")
						{
							foundJsonLocal = true;
						}
					}
					TEST_ASSERT(foundServiceLiteral && foundJsonLocal);
				}

#ifdef VCZH_MSVC
				{
					auto input = Ptr(new WfCppInput(MakeRpcCppAssemblyName(itemName)));
					input->multiFile = WfCppFileSwitch::OnDemand;
					input->reflection = WfCppFileSwitch::OnDemand;
					input->comment =
						L"Source: ../Resources/Rpc/" + itemName +
						L".txt; ../Resources/Rpc/" + itemName +
						L"_Client.txt; ../Resources/Rpc/" + itemName + L"_Service.txt";
					input->includeFileName = L"Rpc" + itemName + L"Includes";
					input->reflectionFileName = L"Rpc" + itemName + L"Reflection";
					input->defaultFileName = L"Rpc" + itemName;
					input->normalIncludes.Add(L"../Source/CppTypes.h");
					input->normalIncludes.Add(L"../../Import/VlppGlrParser.h");

					auto output = GenerateCppFiles(input, &manager);
					TEST_ASSERT(manager.errors.Count() == 0);
					assemblyNames.Add(itemName, input->assemblyName);
					assemblyCppEntries.Add(itemName, output->entryFileName);
					if (output->containsReflectionInfo)
					{
						reflectableAssemblies.Add(input->assemblyName);
					}
					if (output->reflection)
					{
						assemblyEntries.Add(itemName, input->reflectionFileName);
					}
					else
					{
						assemblyEntries.Add(itemName, output->entryFileName);
					}

					for (auto [fileName, index] : indexed(output->cppFiles.Keys()))
					{
						WString code = output->cppFiles.Values()[index];
						File file(GetCppOutputPathRpc() + fileName);
						file.WriteAllText(code, false, BomEncoder::Mbcs);
					}
				}
#endif
				LogSampleCodegenResult(L"Rpc", itemName, assembly);
				LogSampleAssemblyBinary(L"Rpc", itemName, assembly);
			});
		}

#ifdef VCZH_MSVC
		TEST_CASE(L"TestCasesRpc.cpp")
		{
			FileStream fileStream(GetCppOutputPathRpc() + L"TestCasesRpc.cpp", FileStream::WriteOnly);
			Utf8Encoder encoder;
			EncoderStream encoderStream(fileStream, encoder);
			StreamWriter writer(encoderStream);

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteString(L"#include \"");
				writer.WriteString(assemblyEntries[itemName]);
				writer.WriteLine(L".h\"");
			}

			writer.WriteLine(L"#include \"../Source/RpcDualLifecycleMock.h\"");
			writer.WriteLine(L"#include \"../Source/TestCasesRpc.h\"");
			writer.WriteLine(L"");
			writer.WriteLine(L"using namespace vl;");
			writer.WriteLine(L"using namespace vl::collections;");
			writer.WriteLine(L"using namespace vl::console;");
			writer.WriteLine(L"using namespace vl::reflection;");
			writer.WriteLine(L"using namespace vl::reflection::description;");
			writer.WriteLine(L"using namespace vl::rpc_controller;");
			writer.WriteLine(L"using namespace vl::rpc_controller_test;");
			writer.WriteLine(L"");
			writer.WriteLine(L"void LoadTestCaseRpcTypes()");
			writer.WriteLine(L"{");
			for (auto name : reflectableAssemblies)
			{
				writer.WriteString(L"\t Load");
				writer.WriteString(name);
				writer.WriteLine(L"Types();");
			}
			writer.WriteLine(L"}");

			writer.WriteLine(L"");
			writer.WriteLine(L"TEST_FILE");
			writer.WriteLine(L"{");

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteLine(L"");

				writer.WriteString(L"TEST_CASE(L\"Rpc:");
				writer.WriteString(itemName);
				writer.WriteLine(L"\")");
				writer.WriteLine(L"{");

				writer.WriteString(L"\tRunRpcTestCase<::vl_workflow_global::");
				writer.WriteString(assemblyNames[itemName]);
				writer.WriteString(L", ");
				writer.WriteString(
					rpcEventBridgeInfosPerItem.Keys().Contains(itemName) && rpcEventBridgeInfosPerItem.Get(itemName)->Count() > 0
					? L"true"
					: L"false");
				writer.WriteString(L">(L\"");
				writer.WriteString(itemName);
				writer.WriteString(L"\", L\"");
				writer.WriteString(itemResult);
				writer.WriteLine(L"\");");

				writer.WriteLine(L"});");
			}
			writer.WriteLine(L"}");
		});

		TEST_CASE(L"TestCasesRpcStdio_Driver.cpp")
		{
			FileStream fileStream(GetCppOutputPathRpc() + L"TestCasesRpcStdio_Driver.cpp", FileStream::WriteOnly);
			Utf8Encoder encoder;
			EncoderStream encoderStream(fileStream, encoder);
			StreamWriter writer(encoderStream);

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteString(L"#include \"");
				writer.WriteString(assemblyCppEntries[itemName]);
				writer.WriteLine(L".h\"");
			}

			writer.WriteLine(L"#include \"../Source/TestCasesRpcStdio_Driver.h\"");
			writer.WriteLine(L"");
			writer.WriteLine(L"using namespace vl;");
			writer.WriteLine(L"using namespace vl::collections;");
			writer.WriteLine(L"using namespace vl::rpc_controller_test;");
			writer.WriteLine(L"");
			writer.WriteLine(L"void RunTestCasesRpcStdio_Driver(const WString& serviceCommand, const SortedList<WString>& skippedTestCases)");
			writer.WriteLine(L"{");

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteString(L"\tif (skippedTestCases.Contains(L\"");
				writer.WriteString(itemName);
				writer.WriteLine(L"\"))");
				writer.WriteLine(L"\t{");
				writer.WriteString(L"\t\tPrintRpcStdioSkippedTestCase(L\"");
				writer.WriteString(itemName);
				writer.WriteLine(L"\");");
				writer.WriteLine(L"\t}");
				writer.WriteLine(L"\telse");
				writer.WriteLine(L"\t{");
				writer.WriteLine(L"\t\tList<WString> waitingForServices;");
				auto serviceNames = rpcServiceNamesPerItem[itemName];
				for (auto serviceName : *serviceNames.Obj())
				{
					writer.WriteString(L"\t\twaitingForServices.Add(L\"");
					writer.WriteString(serviceName);
					writer.WriteLine(L"\");");
				}
				writer.WriteString(L"\t\tRunRpcStdioTestCase<::vl_workflow_global::");
				writer.WriteString(assemblyNames[itemName]);
				writer.WriteString(L", ");
				writer.WriteString(
					rpcEventBridgeInfosPerItem.Keys().Contains(itemName) && rpcEventBridgeInfosPerItem.Get(itemName)->Count() > 0
					? L"true"
					: L"false");
				writer.WriteString(L">(L\"");
				writer.WriteString(itemName);
				writer.WriteString(L"\", L\"");
				writer.WriteString(itemResult);
				writer.WriteLine(L"\", serviceCommand, waitingForServices);");
				writer.WriteLine(L"\t}");
			}
			writer.WriteLine(L"}");
		});

		TEST_CASE(L"TestCasesRpcStdio_Service.cpp")
		{
			FileStream fileStream(GetCppOutputPathRpc() + L"TestCasesRpcStdio_Service.cpp", FileStream::WriteOnly);
			Utf8Encoder encoder;
			EncoderStream encoderStream(fileStream, encoder);
			StreamWriter writer(encoderStream);

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteString(L"#include \"");
				writer.WriteString(assemblyCppEntries[itemName]);
				writer.WriteLine(L".h\"");
			}

			writer.WriteLine(L"#include \"../Source/TestCasesRpcStdio_Service.h\"");
			writer.WriteLine(L"");
			writer.WriteLine(L"using namespace vl;");
			writer.WriteLine(L"using namespace vl::rpc_controller_test;");
			writer.WriteLine(L"");
			writer.WriteLine(L"void RunTestCasesRpcStdio_Service(const WString& itemName)");
			writer.WriteLine(L"{");

			for (auto rpcLine : rpcNames)
			{
				WString itemName, itemResult;
				if (!DecodeRpcName(rpcLine, itemName, itemResult)) continue;

				writer.WriteString(L"\tif (itemName == L\"");
				writer.WriteString(itemName);
				writer.WriteLine(L"\")");
				writer.WriteLine(L"\t{");
				writer.WriteString(L"\t\tRunRpcStdioService<::vl_workflow_global::");
				writer.WriteString(assemblyNames[itemName]);
				writer.WriteString(L", ");
				writer.WriteString(
					rpcEventBridgeInfosPerItem.Keys().Contains(itemName) && rpcEventBridgeInfosPerItem.Get(itemName)->Count() > 0
					? L"true"
					: L"false");
				writer.WriteLine(L">();");
				writer.WriteLine(L"\t\treturn;");
				writer.WriteLine(L"\t}");
			}
			writer.WriteLine(L"\tCHECK_FAIL(L\"Unknown RPC stdio test case.\");");
			writer.WriteLine(L"}");
		});
#endif
	});
}
