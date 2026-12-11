#include "FreeBody.h"

#include "Blueprint/UserWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
const FName Roles[] = { TEXT("Left Shoulder"), TEXT("Right Shoulder"), TEXT("Left Hip"), TEXT("Right Hip") };

FST_BodySlotData Anchor(FName Name, FVector Location, FVector2D Preview)
{
    FST_BodySlotData Result;
    Result.Name = Name;
    Result.Anchor = FTransform(Location);
    Result.PreviewPosition = Preview;
    return Result;
}

void DefaultAbilities(FST_BodyPartData& Part)
{
    Part.Vision = Part.Type == EFreeBodyPartType::Head ? 1.f : 0.f;
    Part.Grip = Part.Type == EFreeBodyPartType::Arm ? 1.f : 0.f;
    Part.Locomotion = Part.Type == EFreeBodyPartType::Leg ? 1.f : 0.f;
}
}

void AFreeBodyPart::BeginPlay()
{
    if (!Data.Id.IsValid())
    {
        Data.Id = FGuid::NewGuid();
    }
    if (Data.Mesh)
    {
        StaticMesh->SetStaticMesh(Data.Mesh);
    }
    if (Data.Material)
    {
        StaticMesh->SetMaterial(0, Data.Material);
    }
    if (Data.Mesh && (!Data.Mesh->GetBodySetup() || Data.Mesh->GetBodySetup()->AggGeom.GetElementCount() == 0))
    {
        if (UStaticMesh* Proxy = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
        {
            StaticMesh->SetStaticMesh(Proxy);
            StaticMesh->SetWorldScale3D(FVector(.46));
            StaticMesh->SetRenderInMainPass(false);
            StaticMesh->SetRenderInDepthPass(false);
            StaticMesh->SetCastShadow(false);
            auto* Visual = NewObject<UStaticMeshComponent>(this);
            AddInstanceComponent(Visual);
            Visual->SetupAttachment(StaticMesh);
            Visual->SetAbsolute(false, false, true);
            Visual->SetWorldScale3D(FVector::OneVector);
            Visual->SetStaticMesh(Data.Mesh);
            Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if (Data.Material)
            {
                Visual->SetMaterial(0, Data.Material);
            }
            Visual->RegisterComponent();
        }
    }

    Super::BeginPlay();
    Label->SetText(Data.Name);
}

FST_BodyPartData AFreeBodyPart::Read(ABodyPartPickup* Pickup)
{
    if (const AFreeBodyPart* FreePart = Cast<AFreeBodyPart>(Pickup))
    {
        return FreePart->Data;
    }
    FST_BodyPartData Result;
    Result.Id = FGuid::NewGuid();
    Result.Mesh = Pickup->StaticMesh->GetStaticMesh();
    Result.Material = Pickup->StaticMesh->GetMaterial(0);
    Result.Name = Pickup->Label->Text;
    Result.Type = (Pickup->PartType == E_BodyPart::LeftArm || Pickup->PartType == E_BodyPart::RightArm)
        ? EFreeBodyPartType::Arm : EFreeBodyPartType::Leg;
    DefaultAbilities(Result);
    return Result;
}

FTransform UFreeBodySlot::DisplayTransform() const
{
    return Part.MountPivot * FTransform(Rotation);
}

UFreeBodyInventory::UFreeBodyInventory()
{
    PrimaryComponentTick.bCanEverTick = true;
    Layout = {
        Anchor(TEXT("Head Slot"), FVector(1, 0, 42), FVector2D(.5, .15)),
        Anchor(Roles[0], FVector(0, -22, 12), FVector2D(.22, .39)),
        Anchor(Roles[1], FVector(0, 22, 12), FVector2D(.78, .39)),
        Anchor(Roles[2], FVector(0, -11, -23), FVector2D(.26, .71)),
        Anchor(Roles[3], FVector(0, 11, -23), FVector2D(.74, .71)),
        Anchor(TEXT("Back Slot"), FVector(-23, 0, 5), FVector2D(.5, .83)),
        Anchor(TEXT("Chest Slot"), FVector(23, 0, 5), FVector2D(.5, .50))
    };
}

void UFreeBodyInventory::Initialize(UBodyPartManager* InManager, ACharacter* InCharacter, USceneComponent* InRig)
{
    Manager = InManager;
    Character = InCharacter;
    Rig = InRig;
    const auto Class = SlotClass.Get() ? SlotClass.Get() : UFreeBodySlot::StaticClass();
    for (const FST_BodySlotData& Definition : Layout)
    {
        if (Definition.Name.IsNone() || FindSlot(Definition.Name))
        {
            continue;
        }
        auto* Slot = NewObject<UFreeBodySlot>(Character, Class);
        Slot->Definition = Definition;
        Character->AddInstanceComponent(Slot);
        Slot->SetupAttachment(Rig);
        Slot->SetRelativeTransform(Definition.Anchor);
        Slot->RegisterComponent();
        Slots.Add(Slot);
    }
    RefreshAbilities();
}

const FST_BodyPartData* UFreeBodyInventory::FindPart(FGuid Id) const
{
    return Inventory.FindByPredicate([Id](const FST_BodyPartData& Part) { return Part.Id == Id; });
}

UFreeBodySlot* UFreeBodyInventory::FindSlot(FName Name) const
{
    for (UFreeBodySlot* Slot : Slots)
    {
        if (Slot->Definition.Name == Name)
        {
            return Slot;
        }
    }
    return nullptr;
}

bool UFreeBodyInventory::Contains(FGuid Id) const
{
    return FindPart(Id) || Slots.ContainsByPredicate([Id](const UFreeBodySlot* Slot) { return Slot->Part.Id == Id; });
}

ABodyPartPickup* UFreeBodyInventory::FindPickup() const
{
    if (!Character)
    {
        return nullptr;
    }
    ABodyPartPickup* Nearest = nullptr;
    float Best = FMath::Square(200.f);
    for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
    {
        ABodyPartPickup* Part = *It;
        const auto* FreePart = Cast<AFreeBodyPart>(Part);
        const float Distance = FVector::DistSquared(Character->GetActorLocation(), Part->GetActorLocation());
        if (!Part->bClaimed && Part->StaticMesh->GetStaticMesh() && Distance <= Best &&
            (!FreePart || !Contains(FreePart->Data.Id)))
        {
            Best = Distance;
            Nearest = Part;
        }
    }
    return Nearest;
}

bool UFreeBodyInventory::HasPickup() const
{
    return FindPickup() != nullptr;
}

bool UFreeBodyInventory::Collect()
{
    ABodyPartPickup* Pickup = FindPickup();
    if (!Pickup)
    {
        return false;
    }
    const FST_BodyPartData Part = AFreeBodyPart::Read(Pickup);
    if (!Part.Id.IsValid() || !Part.Mesh)
    {
        return false;
    }
    Pickup->bClaimed = true;
    if (!Pickup->Destroy())
    {
        Pickup->bClaimed = false;
        return false;
    }
    Inventory.Add(Part);
    OnChanged.Broadcast();
    Manager->OnPartsChanged.Broadcast();
    return true;
}

bool UFreeBodyInventory::CanAttach(FGuid Id, FName Name) const
{
    const FST_BodyPartData* Part = FindPart(Id);
    const UFreeBodySlot* Slot = FindSlot(Name);
    return Id.IsValid() && Part && IsValid(Part->Mesh) && Slot && Slot->Definition.bEnabled;
}

bool UFreeBodyInventory::AttachPart(FGuid Id, FName Name)
{
    if (!CanAttach(Id, Name))
    {
        return false;
    }
    const int32 Index = Inventory.IndexOfByPredicate([Id](const FST_BodyPartData& Part) { return Part.Id == Id; });
    const FST_BodyPartData Part = Inventory[Index];
    Inventory.RemoveAt(Index);
    UFreeBodySlot* Slot = FindSlot(Name);
    if (Slot->Part.Id.IsValid())
    {
        Inventory.Add(Slot->Part);
    }
    Slot->Part = Part;
    Slot->Rotation = FRotator::ZeroRotator;
    RefreshSlots();
    return true;
}

bool UFreeBodyInventory::Unequip(FName Name)
{
    UFreeBodySlot* Slot = FindSlot(Name);
    if (!Slot || !Slot->Part.Id.IsValid())
    {
        return false;
    }
    Inventory.Add(Slot->Part);
    Slot->Part = {};
    Slot->Rotation = FRotator::ZeroRotator;
    RefreshSlots();
    return true;
}

bool UFreeBodyInventory::SwapSlots(FName First, FName Second)
{
    UFreeBodySlot* A = FindSlot(First);
    UFreeBodySlot* B = FindSlot(Second);
    if (!A || !B || A == B || !A->Definition.bEnabled || !B->Definition.bEnabled || !A->Part.Id.IsValid())
    {
        return false;
    }
    Swap(A->Part, B->Part);
    Swap(A->Rotation, B->Rotation);
    RefreshSlots();
    return true;
}

bool UFreeBodyInventory::RotatePart(FName Name, float Degrees)
{
    UFreeBodySlot* Slot = FindSlot(Name);
    if (!Slot || !Slot->Definition.bEnabled || !Slot->Part.Id.IsValid() || !FMath::IsFinite(Degrees))
    {
        return false;
    }
    Slot->Rotation.Yaw = FRotator::NormalizeAxis(Slot->Rotation.Yaw + Degrees);
    RefreshSlots();
    return true;
}

bool UFreeBodyInventory::DropSlot(FName Name)
{
    UFreeBodySlot* Slot = FindSlot(Name);
    if (!Slot || !Slot->Part.Id.IsValid() || !Slot->Part.Mesh)
    {
        return false;
    }

    const float Radius = Slot->Part.Mesh->GetBounds().SphereRadius + Slot->Part.Mesh->GetBounds().Origin.Size();
    const float Reach = FMath::Clamp(Radius + 53.f, 95.f, 148.f);
    const FVector Facing = Character->GetActorForwardVector();
    const FVector Right = Character->GetActorRightVector();
    FCollisionQueryParams Parameters(SCENE_QUERY_STAT(FreePartDrop), false, Character);
    const auto Class = DropClass.Get() ? DropClass.Get() : AFreeBodyPart::StaticClass();
    for (const FVector Offset : {Facing, Right, -Right, -Facing})
    {
        const FVector Location = Character->GetActorLocation() + Offset * Reach + FVector(0, 0, 18);
        if (GetWorld()->OverlapBlockingTestByChannel(Location, FQuat::Identity, ECC_WorldStatic,
            FCollisionShape::MakeSphere(Radius), Parameters))
        {
            continue;
        }
        const FTransform Placement(FRotator::ZeroRotator, Location);
        auto* Pickup = GetWorld()->SpawnActorDeferred<AFreeBodyPart>(Class, Placement, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding, ESpawnActorScaleMethod::OverrideRootScale);
        if (!Pickup)
        {
            continue;
        }
        Pickup->Data = Slot->Part;
        Pickup->FinishSpawning(Placement);
        if (!IsValid(Pickup))
        {
            continue;
        }
        Slot->Part = {};
        Slot->Rotation = FRotator::ZeroRotator;
        RefreshSlots();
        return true;
    }
    return false;
}

bool UFreeBodyInventory::HasOccupiedSlot(E_BodyPart Role) const
{
    const UFreeBodySlot* Slot = FindSlot(Roles[static_cast<uint8>(Role)]);
    return Slot && Slot->Part.Id.IsValid();
}

UStaticMeshComponent* UFreeBodyInventory::GetGaitMesh(E_BodyPart Role) const
{
    const UFreeBodySlot* Slot = FindSlot(Roles[static_cast<uint8>(Role)]);
    const bool bHip = Role == E_BodyPart::LeftLeg || Role == E_BodyPart::RightLeg;
    return Slot && Slot->Part.Type == (bHip ? EFreeBodyPartType::Leg : EFreeBodyPartType::Arm)
        && Slot->Rotation.IsNearlyZero() ? Slot->Display.Get() : nullptr;
}

void UFreeBodyInventory::RefreshSlots()
{
    for (UFreeBodySlot* Slot : Slots)
    {
        if (Slot->Display && Slot->Display->GetStaticMesh() != Slot->Part.Mesh)
        {
            if (Slot->Face)
            {
                Slot->Face->DestroyComponent();
                Slot->Face = nullptr;
            }
            Slot->Display->DestroyComponent();
            Slot->Display = nullptr;
        }
        if (!Slot->Part.Mesh)
        {
            continue;
        }
        if (!Slot->Display)
        {
            Slot->Display = NewObject<UStaticMeshComponent>(Character);
            Character->AddInstanceComponent(Slot->Display);
            Slot->Display->SetupAttachment(Slot);
            Slot->Display->SetStaticMesh(Slot->Part.Mesh);
            Slot->Display->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Slot->Display->RegisterComponent();
            if (Slot->Part.Type == EFreeBodyPartType::Head && Manager->Eyes.Mesh)
            {
                Slot->Face = NewObject<UStaticMeshComponent>(Character);
                Character->AddInstanceComponent(Slot->Face);
                Slot->Face->SetupAttachment(Slot->Display);
                Slot->Face->SetStaticMesh(Manager->Eyes.Mesh);
                Slot->Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Slot->Face->RegisterComponent();
            }
        }
        Slot->Display->SetMaterial(0, Slot->Part.Material);
        Slot->Display->SetRelativeTransform(Slot->DisplayTransform());
    }
    RefreshAbilities();
    OnChanged.Broadcast();
    Manager->OnPartsChanged.Broadcast();
}

FVector UFreeBodyInventory::GetAbilityTotals() const
{
    FVector Abilities = FVector::ZeroVector;
    for (const UFreeBodySlot* Slot : Slots)
    {
        if (Slot->Part.Id.IsValid())
        {
            Abilities += FVector(Slot->Part.Vision, Slot->Part.Grip, Slot->Part.Locomotion);
        }
    }
    return Abilities;
}

void UFreeBodyInventory::RefreshAbilities()
{
    const int32 Supports = int32(HasOccupiedSlot(E_BodyPart::LeftLeg)) + int32(HasOccupiedSlot(E_BodyPart::RightLeg));
    const FVector Totals = GetAbilityTotals();
    const float Base[] = { 120.f, 270.f, 440.f };
    Manager->SetLocomotion(Base[Supports] + (Supports ? FMath::Min(100.f, float(Totals.Z) * 30.f) : 0.f),
        420.f, Supports == 2);


    if (Supports == 2)
    {
        for (TActorIterator<ABodyPartCourse> It(GetWorld()); It; ++It)
        {
            It->Bridge->SetVisibility(true);
            It->Bridge->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            It->Gate->SetVisibility(false);
            It->Gate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
}

void UFreeBodyInventory::Interact()
{
    if (Screen)
    {
        return;
    }
    if (Collect())
    {
        const FGuid Collected = Inventory.Last().Id;
        ToggleScreen();
        if (Screen)
        {
            Screen->PromptPlacement(Collected);
        }
        return;
    }
    const double Grip = GetAbilityTotals().Y;
    if (Carried)
    {
        Carried->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        Carried->Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Carried->Mesh->SetSimulatePhysics(true);
        Carried = nullptr;
        return;
    }
    for (TActorIterator<AJellyProp> It(GetWorld()); It; ++It)
    {
        if (Grip < 1 || It->GetAttachParentActor() ||
            FVector::DistSquared(It->GetActorLocation(), Character->GetActorLocation()) > FMath::Square(150.f))
        {
            continue;
        }
        if (Grip < 2)
        {
            It->Toggle();
        }
        else
        {
            It->Mesh->SetSimulatePhysics(false);
            It->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if (It->AttachToComponent(Rig, FAttachmentTransformRules::KeepWorldTransform))
            {
                It->SetActorRelativeLocation(FVector(65, 0, 8));
                Carried = *It;
            }
            else
            {
                It->Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                It->Mesh->SetSimulatePhysics(true);
            }
        }
        break;
    }
}

void UFreeBodyInventory::ToggleScreen()
{
    auto* PC = Cast<APlayerController>(Character->GetController());
    if (!PC || !PC->IsLocalController())
    {
        return;
    }
    if (Screen)
    {
        Screen->RemoveFromParent();
        Screen = nullptr;
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        return;
    }
    const auto Class = CustomizationClass.Get() ? CustomizationClass.Get() : UFreeBodyCustomization::StaticClass();
    Screen = CreateWidget<UFreeBodyCustomization>(PC, Class);
    if (Screen)
    {
        Screen->Configure(this);
        Screen->AddToPlayerScreen(100);
        FInputModeGameAndUI Mode;
        Mode.SetWidgetToFocus(Screen->TakeWidget());
        Mode.SetHideCursorDuringCapture(false);
        PC->SetInputMode(Mode);
        PC->SetIgnoreMoveInput(true);
        PC->SetIgnoreLookInput(true);
        PC->bShowMouseCursor = true;
    }
}

void UFreeBodyInventory::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta, Type, Tick);
    if (!Character)
    {
        return;
    }
    const float Speed = Character->GetVelocity().Size2D();
    Phase += Delta * FMath::Clamp(Speed / 70.f, 0.f, 7.f);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        UFreeBodySlot* Slot = FindSlot(Roles[Index]);
        if (!Slot || !Slot->Display)
        {
            continue;
        }
        FTransform Pose = Slot->Definition.Anchor;
        if (!GetGaitMesh(static_cast<E_BodyPart>(Index)) && Slot->Part.Type != EFreeBodyPartType::Head)
        {
            const float Alpha = FMath::Clamp(Speed / 240.f, 0.f, 1.f);
            const float Swing = FMath::Sin(Phase * 2.f * PI + (Index % 2 ? PI : 0.f)) * Alpha;
            Pose.ConcatenateRotation(FRotator((Index >= 2 ? 19.f : -24.f) * Swing, 0, 0).Quaternion());
            if (Index >= 2)
            {
                Pose.AddToTranslation(FVector(0, 0, 7.f * FMath::Max(0.f, Swing)));
                if (Slot->Part.Type == EFreeBodyPartType::Arm)
                {
                    Pose.SetScale3D(FVector(1, 1, 1.24));
                }
            }
        }
        Slot->SetRelativeTransform(Pose);
    }
    VisionElapsed += Delta;
    if (VisionElapsed >= .2f)
    {
        VisionElapsed = 0.f;
        const double Range = 320.0 + FMath::Clamp(GetAbilityTotals().X, 0.0, 4.0) * 185.0;
        for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
        {
            It->Label->SetVisibility(FVector::DistSquared(Character->GetActorLocation(),
                It->GetActorLocation()) <= FMath::Square(Range));
        }
    }

    if (!FParse::Param(FCommandLine::Get(), TEXT("JellyFreeChecks")))
    {
        return;
    }
    if (!bChecked && Character->GetController())
    {
        bChecked = true;
        StartChecks();
    }
    if (bCheckingFollow)
    {
        ProbeElapsed += Delta;
        Character->AddMovementInput(FVector::ForwardVector);
        if (ProbeElapsed > .55f)
        {
            UFreeBodySlot* Slot = FindSlot(ProbeSlot);
            Check(FVector::Dist2D(Character->GetActorLocation(), ProbeLocation) > 10.f &&
                Slot && Slot->Display && Slot->Display->GetAttachParent() == Slot &&
                FVector::Dist(Slot->Display->GetRelativeLocation(), ProbeOffset) < .1f,
                TEXT("part follows avatar during real CharacterMovement"));
            TArray<FGuid> Heads;
            for (const FST_BodyPartData& Part : Inventory)
            {
                if (Part.Type == EFreeBodyPartType::Head)
                {
                    Heads.Add(Part.Id);
                }
            }
            bool bAllHeads = Heads.Num() >= Slots.Num();
            if (bAllHeads)
            {
                for (int32 Index = 0; Index < Slots.Num(); ++Index)
                {
                    bAllHeads &= AttachPart(Heads[Index], Slots[Index]->Definition.Name);
                }
            }
            Check(bAllHeads && GetAbilityTotals().X == Slots.Num(), TEXT("all seven slots accept the same part type"));

            UE_LOG(LogTemp, Display, TEXT("JELLY_FREE COMPLETE failures=%d"), Failures);
            bCheckingFollow = false;
        }
    }
}

void UFreeBodyInventory::Check(bool bPass, const TCHAR* Text)
{
    Failures += int32(!bPass);
    UE_LOG(LogTemp, Display, TEXT("JELLY_FREE %s %s"), bPass ? TEXT("PASS") : TEXT("FAIL"), Text);
}

void UFreeBodyInventory::StartChecks()
{
    const FVector Start = Character->GetActorLocation();
    const FRotator Rotation = Character->GetActorRotation();
    Interact();
    Check(Screen && !Inventory.IsEmpty(), TEXT("E collection opens placement prompt"));
    if (Screen && !Inventory.IsEmpty())
    {
        const FGuid JustCollected = Inventory.Last().Id;
        const FName TrialSlot(TEXT("Head Slot"));
        Screen->Select({}, TrialSlot);
        Check(FindSlot(TrialSlot)->Part.Id == JustCollected && !FindPart(JustCollected),
            TEXT("clicking an empty slot places the collected part"));
        Unequip(TrialSlot);
        ToggleScreen();
    }

    TArray<TWeakObjectPtr<ABodyPartPickup>> Pickups;
    for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
    {
        Pickups.Add(*It);
    }
    for (const auto& Entry : Pickups)
    {
        if (ABodyPartPickup* Pickup = Entry.Get())
        {
            FVector Near = Pickup->GetActorLocation();
            Near.Z = Start.Z;
            Character->TeleportTo(Near, Rotation);
            Collect();
        }
    }
    Character->TeleportTo(Start, Rotation);
    const auto FindType = [this](EFreeBodyPartType Type, FGuid Other = {})
    {
        auto* Part = Inventory.FindByPredicate([Type, Other](const FST_BodyPartData& Part)
            { return Part.Type == Type && Part.Id != Other; });
        return Part ? Part->Id : FGuid();
    };
    const FGuid HeadA = FindType(EFreeBodyPartType::Head);
    const FGuid HeadB = FindType(EFreeBodyPartType::Head, HeadA);
    const FGuid Arm = FindType(EFreeBodyPartType::Arm);
    const FGuid Leg = FindType(EFreeBodyPartType::Leg);
    const FName LeftShoulder = Roles[0], RightShoulder = Roles[1], LeftHip = Roles[2], RightHip = Roles[3];
    const FName Head(TEXT("Head Slot"));
    Check(HeadA.IsValid() && HeadB.IsValid() && HeadA != HeadB, TEXT("two identical types collected with distinct IDs"));
    Check(AttachPart(HeadA, LeftShoulder), TEXT("head equips in a shoulder"));
    Check(AttachPart(Arm, LeftHip), TEXT("arm equips in a hip"));
    Check(AttachPart(Leg, Head), TEXT("leg equips in head slot"));
    Check(AttachPart(HeadB, RightShoulder) && GetAbilityTotals().X == 2, TEXT("both shoulders carry heads"));
    Check(GetAbilityTotals().Y > 0 && GetAbilityTotals().Z > 0, TEXT("abilities include parts in nonmatching positions"));
    Check(SwapSlots(LeftShoulder, Head) && FindSlot(Head)->Part.Id == HeadA &&
        FindSlot(LeftShoulder)->Part.Id == Leg, TEXT("occupied slots swap without losing IDs"));
    Check(RotatePart(LeftShoulder, 15.f) && FindSlot(LeftShoulder)->Rotation.Yaw == 15.f, TEXT("mounted part rotates"));
    const FGuid Replacement = FindType(EFreeBodyPartType::Arm);
    Check(AttachPart(Replacement, LeftShoulder) && FindPart(Leg), TEXT("replacement returns previous part to inventory"));
    Check(DropSlot(Head) && !FindSlot(Head)->Part.Id.IsValid() && Collect() && FindPart(HeadA),
        TEXT("drop and collect preserves the same ID"));
    Check(Unequip(RightShoulder) && FindPart(HeadB), TEXT("remove sends a part back to inventory"));
    Check(AttachPart(Leg, RightHip), TEXT("second occupied hip enables two-support gait"));
    ToggleScreen();
    Check(Screen && Screen->IsInViewport(), TEXT("customization widget opens"));
    if (Screen)
    {
        ToggleScreen();
    }
    const UFreeBodySlot* Follow = FindSlot(LeftHip);
    ProbeSlot = LeftHip;
    ProbeOffset = Follow && Follow->Display ? Follow->Display->GetRelativeLocation() : FVector::ZeroVector;
    ProbeLocation = Character->GetActorLocation();
    bCheckingFollow = true;
}




