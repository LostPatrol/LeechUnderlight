// Build typed K2 calls and control flow using stock Unreal nodes.

// Generate a graph node and give it a stable editing position.
template<class T> T* Node(UEdGraph* Graph)
{
    auto* Result = NewObject<T>(Graph);
    Graph->AddNode(Result, false, false);
    Result->CreateNewGuid();
    Result->NodePosX = (Graph->Nodes.Num() % 6) * 355;
    Result->NodePosY = (Graph->Nodes.Num() / 6) * 220;
    return Result;
}

// Fail authoring if the cooked graph would refer to an unknown pin.
UEdGraphPin* Pin(UEdGraphNode* Item, const TCHAR* Name)
{
    auto* Result = Item->FindPin(Name);
    checkf(Result, TEXT("Missing pin %s on %s"), Name, *Item->GetNodeTitle(ENodeTitleType::FullTitle).ToString());
    return Result;
}

// Apply Unreal's typed pin and wildcard connection rules.
void Wire(UEdGraphPin* From, UEdGraphPin* To)
{
    checkf(GetDefault<K2>()->TryCreateConnection(From, To), TEXT("Cannot connect %s to %s.%s"),
        *From->PinName.ToString(), *To->GetOwningNode()->GetName(), *To->PinName.ToString());
}

// Connect to a named pin.
void Wire(UEdGraphPin* From, UEdGraphNode* To, const TCHAR* Name)
{
    Wire(From, Pin(To, Name));
}

// Read the ordinary function result.
UEdGraphPin* Out(UEdGraphNode* Item) { return Pin(Item, TEXT("ReturnValue")); }

// Follow the ordinary execution continuation.
UEdGraphPin* Then(UEdGraphNode* Item) { return Pin(Item, TEXT("then")); }

// Create a stock or local Blueprint function call.
UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Class, const TCHAR* Name,
    UEdGraphPin* Exec = nullptr, UEdGraphPin* Target = nullptr, bool bLocal = false)
{
    auto* Function = Class->FindFunctionByName(Name);
    checkf(Function, TEXT("Missing %s.%s"), *Class->GetName(), Name);
    auto* Result = Node<UK2Node_CallFunction>(Graph);
    if (bLocal) Result->FunctionReference.SetSelfMember(Name);
    else Result->SetFromFunction(Function);
    Result->AllocateDefaultPins();
    if (Exec) Wire(Exec, Result, TEXT("execute"));
    if (Target) Wire(Target, Result, TEXT("self"));
    return Result;
}

// Resolve the controller's existing spot map.
UEdGraphPin* Spots(UEdGraph* Graph)
{
    auto* Get = Node<UK2Node_VariableGet>(Graph);
    Get->VariableReference.SetSelfMember(SpotMapName);
    Get->AllocateDefaultPins();
    return Pin(Get, SpotMapName);
}

// Wire a map operation after specializing its wildcard key and value types.
UK2Node_CallFunction* Map(UEdGraph* Graph, const TCHAR* Name, UEdGraphPin* Exec = nullptr,
    UEdGraphPin* Key = nullptr, UEdGraphPin* Value = nullptr)
{
    auto* Result = Call(Graph, UBlueprintMapLibrary::StaticClass(), Name, Exec);
    Wire(Spots(Graph), Result, TEXT("TargetMap"));
    if (Key) Wire(Key, Result, TEXT("Key"));
    if (Value) Wire(Value, Result, TEXT("Value"));
    return Result;
}

// Branch on a stock boolean condition.
UK2Node_IfThenElse* Branch(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Condition)
{
    auto* Result = Node<UK2Node_IfThenElse>(Graph);
    Result->AllocateDefaultPins();
    Wire(Exec, Result, TEXT("execute"));
    Wire(Condition, Result, TEXT("Condition"));
    return Result;
}

// Check a reference before using it as a stock call target.
UEdGraphPin* Valid(UEdGraph* Graph, UEdGraphPin* Object)
{
    auto* Check = Call(Graph, System::StaticClass(), TEXT("IsValid"));
    Wire(Object, Check, TEXT("Object"));
    return Out(Check);
}

// Call a unary or binary Kismet math function.
UEdGraphPin* Math(UEdGraph* Graph, const TCHAR* Name, UEdGraphPin* A,
    UEdGraphPin* B = nullptr, const TCHAR* LiteralB = nullptr)
{
    auto* Result = Call(Graph, UKismetMathLibrary::StaticClass(), Name);
    Wire(A, Result, TEXT("A"));
    if (B) Wire(B, Result, TEXT("B"));
    if (LiteralB) Pin(Result, TEXT("B"))->DefaultValue = LiteralB;
    return Out(Result);
}

// Declare one controller function with an optional actor parameter.
UK2Node_FunctionEntry* Function(UBlueprint* BP, const TCHAR* Name, const TCHAR* ActorParam = nullptr)
{
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, Name, UEdGraph::StaticClass(), K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph(BP, Graph, true, static_cast<UClass*>(nullptr));
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    check(Entries.Num() == 1);
    if (ActorParam)
    {
        FEdGraphPinType Type;
        Type.PinCategory = K2::PC_Object;
        Type.PinSubCategoryObject = AActor::StaticClass();
        Entries[0]->CreateUserDefinedPin(ActorParam, Type, EGPD_Output);
    }
    return Entries[0];
}

// Expand the engine's typed ForEachLoop macro at compile time.
UK2Node_MacroInstance* Each(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Array)
{
    auto* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    check(Macros);
    auto** Definition = Macros->MacroGraphs.FindByPredicate([](const UEdGraph* Item) {
        return Item->GetFName() == TEXT("ForEachLoop");
    });
    check(Definition);
    auto* Loop = Node<UK2Node_MacroInstance>(Graph);
    Loop->SetMacroGraph(*Definition);
    Loop->AllocateDefaultPins();
    Wire(Exec, Loop, TEXT("Exec"));
    Wire(Array, Loop, TEXT("Array"));
    return Loop;
}

// Set a class constant through the same schema used by the editor.
void ClassPin(UEdGraphPin* Destination, UClass* Class)
{
    GetDefault<K2>()->TrySetDefaultObject(*Destination, Class);
}
