#include "JellyGraphsCommandlet.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_SwitchInteger.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, JellyBodySystemGraphTools)

namespace
{
template <typename NodeType>
NodeType* NewNode(UEdGraph* Graph, int32 X, int32 Y)
{
    NodeType* Node = NewObject<NodeType>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    return Node;
}

bool Connect(UEdGraphPin* From, UEdGraphPin* To)
{
    if (!From || !To || !GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To))
    {
        UE_LOG(LogTemp, Error, TEXT("Cannot connect the Jelly graph pins"));
        return false;
    }
    return true;
}

UK2Node_Event* AddOverride(UEdGraph* Graph, UClass* ParentClass, FName Name, int32 Y)
{
    UK2Node_Event* Event = NewNode<UK2Node_Event>(Graph, 0, Y);
    Event->EventReference.SetExternalMember(Name, ParentClass);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    return Event;
}

UK2Node_CallFunction* AddCall(UEdGraph* Graph, UClass* ParentClass, FName Name, int32 X, int32 Y)
{
    UK2Node_CallFunction* Call = NewNode<UK2Node_CallFunction>(Graph, X, Y);
    Call->SetFromFunction(ParentClass->FindFunctionByName(Name));
    Call->AllocateDefaultPins();
    return Call;
}

bool AddInteraction(UEdGraph* Graph, UClass* ParentClass)
{
    const auto* Event = AddOverride(Graph, ParentClass, TEXT("HandleInteract"), 0);
    const auto* Socket = AddCall(Graph, ParentClass, TEXT("TryNearbyArmSocket"), 270, 0);
    auto* Branch = NewNode<UK2Node_IfThenElse>(Graph, 580, 0);
    Branch->AllocateDefaultPins();
    const auto* Collect = AddCall(Graph, ParentClass, TEXT("CollectNearest"), 850, 90);
    return Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Socket->GetExecPin())
        && Connect(Socket->GetThenPin(), Branch->GetExecPin())
        && Connect(Socket->FindPin(UEdGraphSchema_K2::PN_ReturnValue), Branch->GetConditionPin())
        && Connect(Branch->GetElsePin(), Collect->GetExecPin());
}

bool AddDetach(UEdGraph* Graph, UClass* ParentClass)
{
    const auto* Event = AddOverride(Graph, ParentClass, TEXT("HandleDetachInput"), 360);
    const auto* Call = AddCall(Graph, ParentClass, TEXT("Detach"), 300, 360);
    return Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Call->GetExecPin())
        && Connect(Event->FindPin(TEXT("Part")), Call->FindPin(TEXT("Part")));
}

bool AddMovement(UEdGraph* Graph, UClass* ParentClass)
{
    const auto* Event = AddOverride(Graph, ParentClass, TEXT("ApplyLegState"), 690);
    auto* Switch = NewNode<UK2Node_SwitchInteger>(Graph, 300, 690);
    Switch->AllocateDefaultPins();

    if (!Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Switch->FindPin(UEdGraphSchema_K2::PN_Execute))
        || !Connect(Event->FindPin(TEXT("LegCount")), Switch->GetSelectionPin()))
    {
        return false;
    }

    const TCHAR* WalkSpeed[] = { TEXT("120.0"), TEXT("300.0"), TEXT("500.0") };
    const TCHAR* JumpSpeed[] = { TEXT("0.0"), TEXT("250.0"), TEXT("420.0") };
    for (int32 Count = 0; Count < 3; ++Count)
    {
        Switch->AddPinToSwitchNode();
        auto* Call = AddCall(Graph, ParentClass, TEXT("SetLocomotion"), 620, 670 + 200 * Count);
        Call->FindPinChecked(TEXT("WalkSpeed"))->DefaultValue = WalkSpeed[Count];
        Call->FindPinChecked(TEXT("JumpSpeed"))->DefaultValue = JumpSpeed[Count];
        Call->FindPinChecked(TEXT("bAllowJump"))->DefaultValue = Count == 0 ? TEXT("false") : TEXT("true");
        if (!Connect(Switch->FindPin(*FString::FromInt(Count)), Call->GetExecPin()))
        {
            return false;
        }
    }
    return true;
}
}

UJellyGraphsCommandlet::UJellyGraphsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UJellyGraphsCommandlet::Main(const FString& Params)
{
    UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Jelly/BP_BodyPartManager.BP_BodyPartManager"));
    if (!Blueprint || !Blueprint->ParentClass)
    {
        UE_LOG(LogTemp, Error, TEXT("BP_BodyPartManager could not be loaded"));
        return 1;
    }

    const FName PageName(TEXT("JellyGameplay"));
    if (Blueprint->UbergraphPages.ContainsByPredicate([PageName](const UEdGraph* Page)
        { return Page && Page->GetFName() == PageName; }))
    {
        UE_LOG(LogTemp, Display, TEXT("JELLY_GRAPHS_ALREADY_PRESENT"));
        return 0;
    }

    UEdGraph* Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, PageName,
        UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddUbergraphPage(Blueprint, Graph);
    if (!AddInteraction(Graph, Blueprint->ParentClass) || !AddDetach(Graph, Blueprint->ParentClass)
        || !AddMovement(Graph, Blueprint->ParentClass))
    {
        return 1;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    if (Blueprint->Status != BS_UpToDate)
    {
        UE_LOG(LogTemp, Error, TEXT("The Jelly Blueprint graph did not compile"));
        return 1;
    }

    for (const FName Name : { FName(TEXT("HandleInteract")), FName(TEXT("HandleDetachInput")), FName(TEXT("ApplyLegState")) })
    {
        const UFunction* Override = Blueprint->GeneratedClass->FindFunctionByName(Name);
        if (!Override || Override->GetOuter() != Blueprint->GeneratedClass)
        {
            UE_LOG(LogTemp, Error, TEXT("Missing compiled Blueprint override: %s"), *Name.ToString());
            return 1;
        }
    }

    UPackage* Package = Blueprint->GetOutermost();
    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(),
        FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Blueprint, *Filename, SaveArgs))
    {
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("JELLY_GRAPHS_SAVED"));
    return 0;
}

