// Author the cooked local water-leech locator and its ground spotlight.
#include "LeechAuthor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Components/SpotLightComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_MakeArray.h"
#include "K2Node_Self.h"
#include "K2Node_SpawnActorFromClass.h"
#include "K2Node_VariableGet.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
using K2 = UEdGraphSchema_K2;
using Gameplay = UGameplayStatics;
using System = UKismetSystemLibrary;

// Keep all runtime assets in a unique mount namespace.
constexpr TCHAR InitPath[] = TEXT("/Game/LeechUnderlight/InitCave");
constexpr TCHAR LightPath[] = TEXT("/Game/LeechUnderlight/BP_LeechGroundLight");
// Each valid water-leech instance owns one local spot during a mission.
constexpr TCHAR SpotMapName[] = TEXT("GroundSpots");
// Sample slowly because the leech's base is stationary. Retrace after terrain carving.
constexpr TCHAR RefreshSeconds[] = TEXT("0.25");
// Only trace near the player. Squared horizontal distance uses centimeters.
constexpr TCHAR RadiusSquared[] = TEXT("9000000.0");
// Start just below the ceiling attachment and look down through tall rooms.
constexpr TCHAR TraceStartOffset[] = TEXT("0,0,-45");
constexpr TCHAR TraceEndOffset[] = TEXT("0,0,-9500");
// A constant height and cone keep the horizontal footprint independent of ceiling height.
constexpr TCHAR LampElevation[] = TEXT("0,0,125");
constexpr TCHAR DownRotation[] = TEXT("-90,0,0");
// Reject cliff faces or an initial overlap. A normal Z of one is a level floor.
constexpr TCHAR MinFloorNormal[] = TEXT("0.45");

#include "LeechGraph.inl"

// Generate an actor-only asset with no dependency on the editor module at runtime.
UBlueprint* Blueprint(const TCHAR* Path)
{
    return FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), CreatePackage(Path),
        FName(*FPackageName::GetLongPackageAssetName(Path)), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("LeechUnderlight"));
}

// Compile an authored asset and write the source package when complete.
void Compile(UBlueprint* Asset, bool bSave = false)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Asset);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Asset, EBlueprintCompileOptions::None, &Log);
    checkf(!Log.NumErrors && Asset->Status != BS_Error, TEXT("Could not compile %s"), *Asset->GetPathName());
    if (bSave)
    {
        auto* Package = Asset->GetOutermost();
        FAssetRegistryModule::AssetCreated(Asset);
        Package->MarkPackageDirty();
        check(UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone,
            *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
    }
}

// Create a low, soft halo without introducing text, particles, or collision.
UClass* MakeLight()
{
    auto* Asset = Blueprint(LightPath);
    auto* Construction = Asset->SimpleConstructionScript;
    auto* Spot = Construction->CreateNode(USpotLightComponent::StaticClass(), TEXT("GroundLight"));
    auto* Light = CastChecked<USpotLightComponent>(Spot->ComponentTemplate);
    Light->SetMobility(EComponentMobility::Movable);
    // Lift the secondary channels so the spot reads as a pale rose on cave rock.
    Light->SetLightColor(FLinearColor(1.0f, 0.23f, 0.26f));
    Light->SetIntensityUnits(ELightUnits::Lumens);
    // Spread the light over a 4.9 m footprint with a small core and a broad falloff.
    Light->SetIntensity(395.0f);
    Light->SetInnerConeAngle(7.0f);
    Light->SetOuterConeAngle(63.0f);
    Light->SetAttenuationRadius(355.0f);
    Light->SetCastShadows(false);
    Light->SetSpecularScale(0.0f);
    Light->VolumetricScatteringIntensity = 0.0f;
    Light->bAffectGlobalIllumination = false;
    Construction->AddNode(Spot);
    Compile(Asset, true);
    return Asset->GeneratedClass;
}

// Remove one local light and release its map entry.
void BuildRemove(UK2Node_FunctionEntry* Entry)
{
    auto* Graph = Entry->GetGraph();
    auto* Source = Pin(Entry, TEXT("Source"));
    auto* Light = Pin(Map(Graph, TEXT("Map_Find"), nullptr, Source), TEXT("Value"));
    auto* Exists = Branch(Graph, Then(Entry), Valid(Graph, Light));
    auto* Destroy = Call(Graph, AActor::StaticClass(), TEXT("K2_DestroyActor"), Then(Exists), Light);
    Map(Graph, TEXT("Map_Remove"), Then(Destroy), Source);
    Map(Graph, TEXT("Map_Remove"), Pin(Exists, TEXT("else")), Source);
}

// Stop carrying a lamp as soon as the stock target or ground is no longer eligible.
void Remove(UBlueprint* BP, UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Source)
{
    auto* Remove = Call(Graph, BP->SkeletonGeneratedClass, TEXT("RemoveSpot"), Exec, nullptr, true);
    Wire(Source, Remove, TEXT("Source"));
}

// Use Visibility because both generated terrain and the sandbox floor block that trace.
UK2Node_CallFunction* GroundTrace(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Source, UEdGraphPin* Viewer)
{
    auto* Base = Out(Call(Graph, AActor::StaticClass(), TEXT("K2_GetActorLocation"), nullptr, Source));
    auto* Trace = Call(Graph, System::StaticClass(), TEXT("LineTraceSingle"), Exec);
    Wire(Math(Graph, TEXT("Add_VectorVector"), Base, nullptr, TraceStartOffset), Trace, TEXT("Start"));
    Wire(Math(Graph, TEXT("Add_VectorVector"), Base, nullptr, TraceEndOffset), Trace, TEXT("End"));
    const auto TraceChannel = UEngineTypes::ConvertToTraceType(ECC_Visibility);
    Pin(Trace, TEXT("TraceChannel"))->DefaultValue = StaticEnum<ETraceTypeQuery>()->GetNameStringByValue(TraceChannel);
    auto* Ignore = Node<UK2Node_MakeArray>(Graph);
    Ignore->AllocateDefaultPins();
    Ignore->AddInputPin();
    Wire(Ignore->GetOutputPin(), Trace, TEXT("ActorsToIgnore"));
    Wire(Source, Ignore, TEXT("[0]"));
    Wire(Viewer, Ignore, TEXT("[1]"));
    return Trace;
}

// Reposition the existing light or make it locally at the first valid floor hit.
void PlaceLight(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Source, UEdGraphPin* Location, UClass* LightClass)
{
    auto* Light = Pin(Map(Graph, TEXT("Map_Find"), nullptr, Source), TEXT("Value"));
    auto* Exists = Branch(Graph, Exec, Valid(Graph, Light));
    auto* Move = Call(Graph, AActor::StaticClass(), TEXT("K2_SetActorLocation"), Then(Exists), Light);
    Wire(Location, Move, TEXT("NewLocation"));
    Pin(Move, TEXT("bTeleport"))->DefaultValue = TEXT("true");

    auto* Transform = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
    Wire(Location, Transform, TEXT("Location"));
    Pin(Transform, TEXT("Rotation"))->DefaultValue = DownRotation;
    auto* Spawn = Node<UK2Node_SpawnActorFromClass>(Graph);
    Spawn->AllocateDefaultPins();
    ClassPin(Spawn->GetClassPin(), LightClass);
    Wire(Pin(Exists, TEXT("else")), Spawn, TEXT("execute"));
    Wire(Out(Transform), Spawn, TEXT("SpawnTransform"));
    Wire(Source, Spawn, TEXT("Owner"));
    Map(Graph, TEXT("Map_Add"), Then(Spawn), Source, Out(Spawn));
}

// Read the live enemy and reproject its independent red spot.
void BuildUpdate(UBlueprint* BP, UK2Node_FunctionEntry* Entry, UClass* LightClass)
{
    auto* Graph = Entry->GetGraph();
    auto* Source = Pin(Entry, TEXT("Source"));
    auto* Pawn = Out(Call(Graph, Gameplay::StaticClass(), TEXT("GetPlayerPawn")));
    auto* FoundViewer = Branch(Graph, Then(Entry), Valid(Graph, Pawn));
    Remove(BP, Graph, Pin(FoundViewer, TEXT("else")), Source);

    auto* Distance = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("Vector_Distance2DSquared"));
    Wire(Out(Call(Graph, AActor::StaticClass(), TEXT("K2_GetActorLocation"), nullptr, Source)), Distance, TEXT("V1"));
    Wire(Out(Call(Graph, AActor::StaticClass(), TEXT("K2_GetActorLocation"), nullptr, Pawn)), Distance, TEXT("V2"));
    auto* Nearby = Branch(Graph, Then(FoundViewer), Math(Graph, TEXT("Less_FloatFloat"), Out(Distance), nullptr, RadiusSquared));
    Remove(BP, Graph, Pin(Nearby, TEXT("else")), Source);

    auto* GetHealth = Call(Graph, AActor::StaticClass(), TEXT("GetComponentByClass"), nullptr, Source);
    ClassPin(Pin(GetHealth, TEXT("ComponentClass")), UHealthComponentBase::StaticClass());
    auto* Health = Node<UK2Node_DynamicCast>(Graph);
    Health->TargetType = UHealthComponentBase::StaticClass();
    Health->SetPurity(true);
    Health->AllocateDefaultPins();
    Wire(Out(GetHealth), Health->GetCastSourcePin());
    auto* HasHealth = Branch(Graph, Then(Nearby), Valid(Graph, Health->GetCastResultPin()));
    Remove(BP, Graph, Pin(HasHealth, TEXT("else")), Source);
    auto* IsAlive = Call(Graph, UHealthComponentBase::StaticClass(), TEXT("IsAlive"), nullptr, Health->GetCastResultPin());
    auto* Alive = Branch(Graph, Then(HasHealth), Out(IsAlive));
    Remove(BP, Graph, Pin(Alive, TEXT("else")), Source);

    auto* Trace = GroundTrace(Graph, Then(Alive), Source, Pawn);
    auto* Hit = Branch(Graph, Then(Trace), Out(Trace));
    Remove(BP, Graph, Pin(Hit, TEXT("else")), Source);
    auto* Break = Call(Graph, Gameplay::StaticClass(), TEXT("BreakHitResult"));
    Wire(Pin(Trace, TEXT("OutHit")), Break, TEXT("Hit"));
    auto* Normal = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
    Wire(Pin(Break, TEXT("ImpactNormal")), Normal, TEXT("InVec"));
    auto* Floor = Branch(Graph, Then(Hit), Math(Graph, TEXT("Greater_FloatFloat"), Pin(Normal, TEXT("Z")), nullptr, MinFloorNormal));
    Remove(BP, Graph, Pin(Floor, TEXT("else")), Source);
    auto* Position = Math(Graph, TEXT("Add_VectorVector"), Pin(Break, TEXT("ImpactPoint")), nullptr, LampElevation);
    PlaceLight(Graph, Then(Floor), Source, Position, LightClass);
}

// Prune unloaded actors, then update the leeches available in this game world.
void BuildRefresh(UBlueprint* BP, UK2Node_FunctionEntry* Entry)
{
    auto* Graph = Entry->GetGraph();
    auto* Keys = Map(Graph, TEXT("Map_Keys"), Then(Entry));
    auto* Sweep = Each(Graph, Then(Keys), Pin(Keys, TEXT("Keys")));
    auto* Key = Pin(Sweep, TEXT("Array Element"));
    auto* KeyExists = Branch(Graph, Pin(Sweep, TEXT("LoopBody")), Valid(Graph, Key));
    Remove(BP, Graph, Pin(KeyExists, TEXT("else")), Key);

    auto* Get = Call(Graph, Gameplay::StaticClass(), TEXT("GetAllActorsOfClass"), Pin(Sweep, TEXT("Completed")));
    ClassPin(Pin(Get, TEXT("ActorClass")), ACaveLeech::StaticClass());
    auto* Loop = Each(Graph, Then(Get), Pin(Get, TEXT("OutActors")));
    auto* Update = Call(Graph, BP->SkeletonGeneratedClass, TEXT("UpdateLeech"), Pin(Loop, TEXT("LoopBody")), nullptr, true);
    Wire(Pin(Loop, TEXT("Array Element")), Update, TEXT("Source"));
}

// The normal mission initializer arms one local scan timer.
void MakeController(UClass* LightClass)
{
    auto* BP = Blueprint(InitPath);
    FEdGraphPinType MapType;
    MapType.PinCategory = K2::PC_Object;
    MapType.PinSubCategoryObject = AActor::StaticClass();
    MapType.ContainerType = EPinContainerType::Map;
    MapType.PinValueType.TerminalCategory = K2::PC_Object;
    MapType.PinValueType.TerminalSubCategoryObject = AActor::StaticClass();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SpotMapName, MapType));
    auto* RemoveEntry = Function(BP, TEXT("RemoveSpot"), TEXT("Source"));
    auto* UpdateEntry = Function(BP, TEXT("UpdateLeech"), TEXT("Source"));
    auto* RefreshEntry = Function(BP, TEXT("RefreshSpots"));
    Compile(BP);
    BuildRemove(RemoveEntry);
    BuildUpdate(BP, UpdateEntry, LightClass);
    BuildRefresh(BP, RefreshEntry);

    auto* Graph = BP->UbergraphPages[0];
    TArray<UK2Node_Event*> Events;
    Graph->GetNodesOfClass(Events);
    auto** Found = Events.FindByPredicate([](const UK2Node_Event* Event) {
        return Event->EventReference.GetMemberName() == TEXT("ReceiveBeginPlay");
    });
    check(Found);
    auto* Self = Node<UK2Node_Self>(Graph);
    Self->AllocateDefaultPins();
    auto* Timer = Call(Graph, System::StaticClass(), TEXT("K2_SetTimer"), Then(*Found));
    Wire(Pin(Self, TEXT("self")), Timer, TEXT("Object"));
    Pin(Timer, TEXT("FunctionName"))->DefaultValue = TEXT("RefreshSpots");
    Pin(Timer, TEXT("Time"))->DefaultValue = RefreshSeconds;
    Pin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
    Compile(BP, true);
}

// Ship just the registry entries owned by the two mod Blueprints.
bool WriteRegistry(const FString& InputPath, const FString& OutputPath)
{
    TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*InputPath));
    FAssetRegistryState State;
    if (!Input || !State.Load(*Input))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not read cooked registry %s"), *InputPath);
        return false;
    }
    const TSet<FName> Packages{FName(InitPath), FName(LightPath)};
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto Package : Packages)
    {
        if (State.GetAssetsByPackageName(Package).Num()) continue;
        UE_LOG(LogTemp, Error, TEXT("Cooked registry lost %s"), *Package.ToString());
        return false;
    }
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*OutputPath));
    return Output && State.Save(*Output, Options) && !Output->IsError();
}
}

// Execute only the requested editor authoring or registry operation.
int32 ULeechAuthorCommandlet::Main(const FString& Params)
{
    FString Input;
    FString Output;
    if (FParse::Value(*Params, TEXT("RegistryInput="), Input))
    {
        return FParse::Value(*Params, TEXT("RegistryOutput="), Output) && WriteRegistry(Input, Output) ? 0 : 1;
    }
    MakeController(MakeLight());
    UE_LOG(LogTemp, Display, TEXT("LEECH_UNDERLIGHT_GENERATED"));
    return 0;
}
