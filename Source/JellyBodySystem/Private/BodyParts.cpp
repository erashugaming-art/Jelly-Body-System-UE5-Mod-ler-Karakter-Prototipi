#include "BodyParts.h"
#include "JellyGait.h"
#include "FreeBody.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/TextRenderComponent.h"
#include "Components/VerticalBox.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr E_BodyPart Parts[] = {
    E_BodyPart::LeftArm, E_BodyPart::RightArm, E_BodyPart::LeftLeg, E_BodyPart::RightLeg
};
constexpr float Reach = 200.f;

const TCHAR* PartLabel(E_BodyPart Part)
{
    const TCHAR* Labels[] = { TEXT("Sol kol"), TEXT("Sa\u011f kol"), TEXT("Sol bacak"), TEXT("Sa\u011f bacak") };
    return Labels[static_cast<uint8>(Part)];
}

bool IsArm(E_BodyPart Part)
{
    return Part == E_BodyPart::LeftArm || Part == E_BodyPart::RightArm;
}

FLinearColor PartColor(E_BodyPart Part)
{
    static const FLinearColor Colors[] = {
        {1.f, .14f, .29f}, {1.f, .46f, .09f}, {.2f, .8f, .26f}, {.08f, .56f, 1.f}
    };
    return Colors[static_cast<uint8>(Part)];
}

void Tint(UStaticMeshComponent* Mesh, FLinearColor Color)
{
    if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Jelly/M_JellyColor.M_JellyColor")))
    {
        if (UMaterialInstanceDynamic* Instance = Mesh->CreateDynamicMaterialInstance(0, Material))
        {
            Instance->SetVectorParameterValue(TEXT("Color"), Color);
        }
    }
}

FBodyPartVisual Visual(UStaticMesh* Mesh, FVector Position, FVector Scale, FLinearColor Color)
{
    FBodyPartVisual Result;
    Result.Mesh = Mesh;
    Result.RelativeTransform = FTransform(FRotator::ZeroRotator, Position, Scale);
    Result.Color = Color;
    return Result;
}
}

ABodyPartPickup::ABodyPartPickup()
{
    PrimaryActorTick.bCanEverTick = true;
    StaticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticMesh"));
    SetRootComponent(StaticMesh);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    StaticMesh->SetStaticMesh(Shape.Object);
    StaticMesh->SetRelativeScale3D(FVector(.28, .28, .46));
    StaticMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
    StaticMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

    SphereCollision = CreateDefaultSubobject<USphereComponent>(TEXT("SphereCollision"));
    SphereCollision->SetupAttachment(StaticMesh);
    SphereCollision->SetAbsolute(false, false, true);
    SphereCollision->InitSphereRadius(35.f);
    SphereCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    SphereCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
    SphereCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("PartLabel"));
    Label->SetupAttachment(StaticMesh);
    Label->SetAbsolute(false, true, true);
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetWorldSize(17.f);
    Label->SetTextRenderColor(FColor::White);
    Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABodyPartPickup::SetVisual(const FBodyPartVisual& PartVisual)
{
    if (PartVisual.Mesh)
    {
        StaticMesh->SetStaticMesh(PartVisual.Mesh);
    }
    StaticMesh->SetWorldScale3D(PartVisual.RelativeTransform.GetScale3D());
    if (!PartVisual.Mesh || !PartVisual.Mesh->GetName().StartsWith(TEXT("SM_Jelly_")))
    {
        Tint(StaticMesh, PartVisual.Color);
    }
}

void ABodyPartPickup::BeginPlay()
{
    Super::BeginPlay();
    if (UStaticMesh* Mesh = StaticMesh->GetStaticMesh(); Mesh && !Mesh->GetName().StartsWith(TEXT("SM_Jelly_")))
    {
        Tint(StaticMesh, PartColor(PartType));
    }
    Label->SetText(FText::FromString(PartLabel(PartType)));
    StaticMesh->SetSimulatePhysics(true);
}

void ABodyPartPickup::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (Controller && Controller->PlayerCameraManager)
    {
        const FVector Above = GetActorLocation() + FVector(0, 0, 39);
        Label->SetWorldLocationAndRotation(Above,
            (Controller->PlayerCameraManager->GetCameraLocation() - Above).Rotation());
    }
}

UBodyPartManager::UBodyPartManager()
{
    PrimaryComponentTick.bCanEverTick = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Torso = Visual(Body.Object, FVector(0, 0, 15), FVector(.60, .63, 1.04), FLinearColor(.61f, .22f, .97f));
    Visuals.Add(E_BodyPart::LeftArm, Visual(Shape.Object, FVector(0, -43, 9), FVector(.25, .25, .47), PartColor(E_BodyPart::LeftArm)));
    Visuals.Add(E_BodyPart::RightArm, Visual(Shape.Object, FVector(0, 43, 9), FVector(.25, .25, .47), PartColor(E_BodyPart::RightArm)));
    Visuals.Add(E_BodyPart::LeftLeg, Visual(Shape.Object, FVector(0, -16, -56), FVector(.28, .28, .54), PartColor(E_BodyPart::LeftLeg)));
    Visuals.Add(E_BodyPart::RightLeg, Visual(Shape.Object, FVector(0, 16, -56), FVector(.28, .28, .54), PartColor(E_BodyPart::RightLeg)));
}

void UBodyPartManager::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ACharacter>(GetOwner());
    if (!Character)
    {
        SetComponentTickEnabled(false);
        return;
    }
    InitialJumpCount = Character->JumpMaxCount;
    Character->GetMesh()->SetVisibility(false, true);

    VisualRoot = NewObject<USceneComponent>(Character, TEXT("JellyVisualRoot"));
    Character->AddInstanceComponent(VisualRoot);
    VisualRoot->SetupAttachment(Character->GetCapsuleComponent());
    VisualRoot->RegisterComponent();

    FreeBody = Character->FindComponentByClass<UFreeBodyInventory>();
    const auto AddMesh = [this](const TCHAR* Name, const FBodyPartVisual& PartVisual)
    {
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Character, Name);
        Character->AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(VisualRoot);
        Mesh->SetRelativeTransform(PartVisual.RelativeTransform);
        Mesh->SetStaticMesh(PartVisual.Mesh);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->RegisterComponent();
        if (!PartVisual.Mesh || !PartVisual.Mesh->GetName().StartsWith(TEXT("SM_Jelly_")))
        {
            Tint(Mesh, PartVisual.Color);
        }
        return Mesh;
    };
    AddMesh(TEXT("JellyTorso"), Torso);
    if (!FreeBody && Head.Mesh)
    {
        AddMesh(TEXT("JellyHead"), Head);
    }
    if (!FreeBody && Eyes.Mesh)
    {
        AddMesh(TEXT("JellyEyes"), Eyes);
    }
    for (E_BodyPart Part : Parts)
    {
        if (const FBodyPartVisual* PartVisual = Visuals.Find(Part))
        {
            UStaticMeshComponent* Mesh = AddMesh(*StaticEnum<E_BodyPart>()->GetNameStringByValue(static_cast<int64>(Part)), *PartVisual);
            PartMeshes.Add(Part, Mesh);
            if (!bStartWithLimbs)
            {
                Missing.Add(Part);
                Mesh->SetVisibility(false);
            }
        }
    }
    if (FreeBody)
    {
        FreeBody->Initialize(this, Character, VisualRoot);
    }

    UJellyGait* Gait = NewObject<UJellyGait>(Character, TEXT("JellyGait"));
    Character->AddInstanceComponent(Gait);
    Gait->Initialize(this, Character, VisualRoot);
    Gait->RegisterComponent();

    if (!FreeBody)
    {
        RefreshMovement();
    }
}

void UBodyPartManager::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta, Type, Tick);
    APlayerController* Controller = Cast<APlayerController>(Character->GetController());
    if (!Controller || !Controller->IsLocalController())
    {
        return;
    }
    if (BoundController.Get() != Controller)
    {
        if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Character->InputComponent))
        {
            BindInput(Controller, Input);
        }
    }
    HintElapsed += Delta;
    if (HintElapsed >= .1f)
    {
        HintElapsed = 0.f;
        const bool bNewNearby = CanCollectNearby();
        if (bNewNearby != bNearby)
        {
            bNearby = bNewNearby;
            OnPartsChanged.Broadcast();
        }
    }
}

void UBodyPartManager::BindInput(APlayerController* Controller, UEnhancedInputComponent* Input)
{
    Mapping = NewObject<UInputMappingContext>(this);
    const auto Bind = [this, Input](const FKey& Key, void (UBodyPartManager::*Handler)())
    {
        UInputAction* Action = NewObject<UInputAction>(this);
        Action->bConsumeInput = true;
        Mapping->MapKey(Action, Key);
        Input->BindAction(Action, ETriggerEvent::Started, this, Handler);
    };
    Bind(EKeys::E, &UBodyPartManager::Interact);
    if (FreeBody)
    {
        Bind(EKeys::Tab, &UBodyPartManager::ToggleCustomization);
    }
    Bind(EKeys::One, &UBodyPartManager::DetachLeftArm);
    Bind(EKeys::Two, &UBodyPartManager::DetachRightArm);
    Bind(EKeys::Three, &UBodyPartManager::DetachLeftLeg);
    Bind(EKeys::Four, &UBodyPartManager::DetachRightLeg);

    BoundController = Controller;
    if (auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
    {
        Subsystem->AddMappingContext(Mapping, 1);
    }
    Widget = CreateWidget<UBodyPartStatus>(Controller, StatusClass.Get() ? StatusClass.Get() : UBodyPartStatus::StaticClass());
    if (Widget)
    {
        Widget->Observe(this);
        Widget->AddToViewport(20);
    }
}

void UBodyPartManager::EndPlay(const EEndPlayReason::Type Reason)
{
    if (APlayerController* Controller = BoundController.Get())
    {
        if (auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
        {
            Subsystem->RemoveMappingContext(Mapping);
        }
    }
    if (Widget)
    {
        Widget->RemoveFromParent();
    }
    Super::EndPlay(Reason);
}

bool UBodyPartManager::IsAttached(E_BodyPart Part) const
{
    return FreeBody ? FreeBody->HasOccupiedSlot(Part) : !Missing.Contains(Part);
}

UStaticMeshComponent* UBodyPartManager::GetPartMesh(E_BodyPart Part) const
{
    return FreeBody ? FreeBody->GetGaitMesh(Part) : PartMeshes.FindRef(Part).Get();
}

bool UBodyPartManager::Detach(E_BodyPart Part)
{
    if (FreeBody)
    {
        const FName HotkeySlots[] = { TEXT("Left Shoulder"), TEXT("Right Shoulder"), TEXT("Left Hip"), TEXT("Right Hip") };
        return FreeBody->DropSlot(HotkeySlots[static_cast<uint8>(Part)]);
    }
    UStaticMeshComponent* Mesh = GetPartMesh(Part);
    const FBodyPartVisual* PartVisual = Visuals.Find(Part);
    if (!Character || !Mesh || !PartVisual || !PartVisual->Mesh || !IsAttached(Part))
    {
        return false;
    }

    const float Radius = PartVisual->Mesh->GetBounds().SphereRadius * Mesh->GetComponentScale().GetAbsMax();
    FCollisionObjectQueryParams Objects;
    for (ECollisionChannel Channel : { ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody })
    {
        Objects.AddObjectTypesToQuery(Channel);
    }
    const FVector Origin = Character->GetActorLocation();
    const float Offset = Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + Radius + 18.f;
    const FVector Right = Character->GetActorRightVector() * Offset;
    const FVector Forward = Character->GetActorForwardVector() * Offset;
    for (const FVector& Direction : { Forward, Right, -Right, -Forward })
    {
        const FVector Position = Origin + Direction;
        if (GetWorld()->OverlapAnyTestByObjectType(Position, FQuat::Identity, Objects,
            FCollisionShape::MakeSphere(Radius + 2.f)))
        {
            continue;
        }

        const FTransform SpawnAt(FRotator::ZeroRotator, Position, Mesh->GetComponentScale());
        const auto SpawnClass = PickupClass.Get() ? PickupClass.Get() : ABodyPartPickup::StaticClass();
        ABodyPartPickup* Pickup = GetWorld()->SpawnActorDeferred<ABodyPartPickup>(SpawnClass, SpawnAt,
            Character, Character, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding, ESpawnActorScaleMethod::OverrideRootScale);
        if (!IsValid(Pickup))
        {
            continue;
        }
        Pickup->PartType = Part;
        Pickup->SetVisual(*PartVisual);
        Pickup->FinishSpawning(SpawnAt);
        if (!IsValid(Pickup))
        {
            continue;
        }
        Loose.Add(Part, Pickup);
        Missing.Add(Part);
        Mesh->SetVisibility(false);
        if (IsArm(Part))
        {
            ReleaseProp();
        }
        RefreshMovement();
        OnPartsChanged.Broadcast();
        return true;
    }
    return false;
}

ABodyPartPickup* UBodyPartManager::FindNearestPickup() const
{
    if (!Character)
    {
        return nullptr;
    }
    ABodyPartPickup* Nearest = nullptr;
    float Best = FMath::Square(Reach);
    for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
    {
        ABodyPartPickup* Pickup = *It;
        const E_BodyPart Part = Pickup->PartType;
        if (Pickup->bClaimed || IsAttached(Part) || Deposited.Contains(Part) || !GetPartMesh(Part) ||
            (Pickup->GetOwner() && Pickup->GetOwner() != Character))
        {
            continue;
        }
        const float Distance = FVector::DistSquared(Character->GetActorLocation(), Pickup->GetActorLocation());
        if (Distance <= Best)
        {
            Nearest = Pickup;
            Best = Distance;
        }
    }
    return Nearest;
}

bool UBodyPartManager::CanCollectNearby() const
{
    return FreeBody ? FreeBody->HasPickup() : FindNearestPickup() != nullptr;
}

bool UBodyPartManager::CollectNearest()
{
    if (FreeBody)
    {
        return FreeBody->Collect();
    }
    ABodyPartPickup* Nearest = FindNearestPickup();
    if (!Nearest)
    {
        return false;
    }

    Nearest->bClaimed = true;
    const E_BodyPart Part = Nearest->PartType;
    if (!Nearest->Destroy())
    {
        Nearest->bClaimed = false;
        return false;
    }
    RemovePickupAlternatives(Part);
    Loose.Remove(Part);
    Missing.Remove(Part);
    bInteractionHandled = true;
    GetPartMesh(Part)->SetVisibility(true);
    RefreshMovement();
    OnPartsChanged.Broadcast();
    return true;
}

bool UBodyPartManager::DepositArm(FVector Socket, float Radius)
{
    if (!Character || FVector::DistSquared(Character->GetActorLocation(), Socket) > FMath::Square(Reach))
    {
        return false;
    }

    for (E_BodyPart Part : Parts)
    {
        ABodyPartPickup* Pickup = Loose.FindRef(Part).Get();
        if (!IsArm(Part) || IsAttached(Part) || !IsValid(Pickup) || Pickup->bClaimed ||
            Pickup->PartType != Part || FVector::DistSquared(Pickup->GetActorLocation(), Socket) > FMath::Square(Radius))
        {
            continue;
        }
        Pickup->bClaimed = true;
        if (!Pickup->Destroy())
        {
            Pickup->bClaimed = false;
            return false;
        }
        Deposited.Add(Part);
        RemovePickupAlternatives(Part);
        Loose.Remove(Part);
        OnPartsChanged.Broadcast();
        return true;
    }
    return false;
}

void UBodyPartManager::RemovePickupAlternatives(E_BodyPart Part)
{
    for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
    {
        ABodyPartPickup* Pickup = *It;
        if (Pickup->PartType == Part && (!Pickup->GetOwner() || Pickup->GetOwner() == Character))
        {
            Pickup->bClaimed = true;
            Pickup->Destroy();
        }
    }
}
void UBodyPartManager::Interact()
{
    if (FreeBody)
    {
        FreeBody->Interact();
        return;
    }
    bInteractionHandled = false;
    HandleInteract();
    if (!bInteractionHandled)
    {
        UseWorldProp();
    }
}

void UBodyPartManager::HandleInteract_Implementation()
{
    if (!TryNearbyArmSocket())
    {
        CollectNearest();
    }
}

bool UBodyPartManager::TryNearbyArmSocket()
{
    for (TActorIterator<ABodyPartCourse> It(GetWorld()); It; ++It)
    {
        if (It->TrySocket(this))
        {
            bInteractionHandled = true;
            return true;
        }
    }
    return false;
}

void UBodyPartManager::RefreshMovement()
{
    ApplyLegState(int32(IsAttached(E_BodyPart::LeftLeg)) + int32(IsAttached(E_BodyPart::RightLeg)));
}

void UBodyPartManager::ApplyLegState_Implementation(int32 LegCount)
{
    constexpr float Speed[] = {120.f, 300.f, 500.f};
    constexpr float Jump[] = {0.f, 250.f, 420.f};
    const int32 Count = FMath::Clamp(LegCount, 0, 2);
    SetLocomotion(Speed[Count], Jump[Count], Count > 0);
}

void UBodyPartManager::SetLocomotion(float WalkSpeed, float JumpSpeed, bool bAllowJump)
{
    if (!Character)
    {
        return;
    }
    Character->GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
    bAllowJump = bAllowJump && IsAttached(E_BodyPart::LeftLeg) && IsAttached(E_BodyPart::RightLeg);
    Character->GetCharacterMovement()->JumpZVelocity = bAllowJump ? JumpSpeed : 0.f;
    Character->JumpMaxCount = bAllowJump ? InitialJumpCount : 0;
    if (!bAllowJump)
    {
        Character->StopJumping();
    }
}

void UBodyPartManager::HandleDetachInput_Implementation(E_BodyPart Part)
{
    Detach(Part);
}

void UBodyPartManager::ToggleCustomization()
{
    if (FreeBody)
    {
        FreeBody->ToggleScreen();
    }
}

void UBodyPartManager::DetachLeftArm() { HandleDetachInput(E_BodyPart::LeftArm); }
void UBodyPartManager::DetachRightArm() { HandleDetachInput(E_BodyPart::RightArm); }
void UBodyPartManager::DetachLeftLeg() { HandleDetachInput(E_BodyPart::LeftLeg); }
void UBodyPartManager::DetachRightLeg() { HandleDetachInput(E_BodyPart::RightLeg); }

void UBodyPartStatus::Observe(UBodyPartManager* InManager)
{
    if (Manager)
    {
        Manager->OnPartsChanged.RemoveDynamic(this, &UBodyPartStatus::Refresh);
    }
    Manager = InManager;
    Manager->OnPartsChanged.AddUniqueDynamic(this, &UBodyPartStatus::Refresh);
    Refresh();
}

TSharedRef<SWidget> UBodyPartStatus::RebuildWidget()
{
    if (!WidgetTree)
    {
        WidgetTree = NewObject<UWidgetTree>(this, TEXT("JellyWidgetTree"));
    }
    if (!WidgetTree->RootWidget)
    {
        UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
        WidgetTree->RootWidget = Canvas;
        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
        Panel->SetBrushColor(FLinearColor(.025f, .036f, .065f, .93f));
        Panel->SetPadding(FMargin(15.f, 10.f));
        UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel);
        PanelSlot->SetAnchors(FAnchors(0.f, 1.f));
        PanelSlot->SetAlignment(FVector2D(0.f, 1.f));
        PanelSlot->SetPosition(FVector2D(24.f, -26.f));
        PanelSlot->SetAutoSize(true);
        UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LimbList"));
        Panel->SetContent(List);
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
        {
            UTextBlock* Row = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
                *FString::Printf(TEXT("LimbRow%d"), Index));
            Rows.Add(Row);
            List->AddChildToVerticalBox(Row);
        }
        Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PickupHint"));
        Hint->SetText(FText::FromString(TEXT("E \u2013 Par\u00e7ay\u0131 Topla")));
        Hint->SetColorAndOpacity(FSlateColor(FLinearColor::White));
        List->AddChildToVerticalBox(Hint);
        SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    Refresh();
    return Super::RebuildWidget();
}

void UBodyPartStatus::Refresh()
{
    if (!Manager || !Hint || Rows.Num() != UE_ARRAY_COUNT(Parts))
    {
        return;
    }
    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        const bool bAttached = Manager->IsAttached(Parts[Index]);
        Rows[Index]->SetText(FText::FromString(FString::Printf(TEXT("%d   %s"), Index + 1, PartLabel(Parts[Index]))));
        Rows[Index]->SetColorAndOpacity(FSlateColor(bAttached
            ? FLinearColor(.42f, 1.f, .55f) : FLinearColor(.57f, .62f, .66f)));
    }
    Hint->SetVisibility(Manager->CanCollectNearby() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

AJellyProp::AJellyProp()
{
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropMesh"));
    SetRootComponent(Mesh);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Mesh->SetStaticMesh(Cube.Object);
    Mesh->SetRelativeScale3D(FVector(.42));
    Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));

    Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("InteractionLabel"));
    Label->SetupAttachment(Mesh);
    Label->SetAbsolute(false, true, true);
    Label->SetRelativeLocation(FVector(0, 0, 120));
    Label->SetRelativeRotation(FRotator(0, 180, 0));
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetWorldSize(17.f);
    Label->SetText(FText::FromString(TEXT("E  |  Nesne")));
}

void AJellyProp::BeginPlay()
{
    Super::BeginPlay();
    Tint(Mesh, FLinearColor(.88f, .34f, .06f));
}

void AJellyProp::Toggle()
{
    bActivated = !bActivated;
    Tint(Mesh, bActivated ? FLinearColor(.08f, .84f, .46f) : FLinearColor(.88f, .34f, .06f));
}

void UBodyPartManager::UseWorldProp()
{
    if (!Character)
    {
        return;
    }
    if (CarriedProp)
    {
        ReleaseProp();
        return;
    }
    const int32 Arms = int32(IsAttached(E_BodyPart::LeftArm)) + int32(IsAttached(E_BodyPart::RightArm));
    if (Arms == 0)
    {
        return;
    }

    AJellyProp* Nearest = nullptr;
    float Best = FMath::Square(155.f);
    for (TActorIterator<AJellyProp> It(GetWorld()); It; ++It)
    {
        const float Distance = FVector::DistSquared(Character->GetActorLocation(), It->GetActorLocation());
        if (!It->GetAttachParentActor() && Distance <= Best)
        {
            Best = Distance;
            Nearest = *It;
        }
    }
    if (!Nearest)
    {
        return;
    }
    if (Arms == 1)
    {
        Nearest->Toggle();
        return;
    }

    Nearest->Mesh->SetSimulatePhysics(false);
    Nearest->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Nearest->AttachToComponent(VisualRoot, FAttachmentTransformRules::KeepWorldTransform))
    {
        Nearest->SetActorRelativeLocation(FVector(67, 0, 8));
        Nearest->SetActorRelativeRotation(FRotator::ZeroRotator);
        CarriedProp = Nearest;
    }
    else
    {
        Nearest->Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Nearest->Mesh->SetSimulatePhysics(true);
    }
}

void UBodyPartManager::ReleaseProp()
{
    if (IsValid(CarriedProp))
    {
        CarriedProp->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        CarriedProp->Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        CarriedProp->Mesh->SetSimulatePhysics(true);
    }
    CarriedProp = nullptr;
}

ABodyPartCourse::ABodyPartCourse()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CourseOrigin")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    const auto AddBlock = [this](const TCHAR* Name, UStaticMesh* Mesh, FVector Position, FVector Scale)
    {
        UStaticMeshComponent* Block = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Block->SetupAttachment(GetRootComponent());
        Block->SetStaticMesh(Mesh);
        Block->SetRelativeLocation(Position);
        Block->SetRelativeScale3D(Scale);
        Block->SetCollisionProfileName(TEXT("BlockAll"));
        return Block;
    };
    Gate = AddBlock(TEXT("NarrowGate"), Cube.Object, FVector(500, 0, 100), FVector(.28, 1.75, 2));
    Bridge = AddBlock(TEXT("BridgePlatform"), Cube.Object, FVector(1430, 0, -10), FVector(4.7, 2.4, .2));
    SocketMarker = AddBlock(TEXT("ArmSocket"), Cube.Object, FVector(1095, -63, 30), FVector(.87, .87, .60));
}

void ABodyPartCourse::BeginPlay()
{
    Super::BeginPlay();
    Gate->SetMobility(EComponentMobility::Movable);
    Bridge->SetMobility(EComponentMobility::Movable);
    Bridge->SetVisibility(false);
    Bridge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tint(Gate, FLinearColor(.8f, .15f, .12f));
    Tint(Bridge, FLinearColor(.2f, .75f, .5f));
    Tint(SocketMarker, FLinearColor(1, .52f, .11f));
}

void ABodyPartCourse::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
    ObservedManager = Pawn ? Pawn->FindComponentByClass<UBodyPartManager>() : nullptr;
    if (ObservedManager)
    {
        ObservedManager->OnPartsChanged.AddUniqueDynamic(this, &ABodyPartCourse::CheckGate);
        SetActorTickEnabled(false);
        CheckGate();
        if (FParse::Param(FCommandLine::Get(), TEXT("JellyPIEChecks")))
        {
            RunChecks();
        }
    }
}

void ABodyPartCourse::CheckGate()
{
    if (ObservedManager->IsAttached(E_BodyPart::LeftArm) != ObservedManager->IsAttached(E_BodyPart::RightArm))
    {
        // Keep the passage open after the player first equips exactly one arm so it cannot close on the capsule.
        Gate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Gate->SetVisibility(false);
    }
}

bool ABodyPartCourse::TrySocket(UBodyPartManager* Manager)
{
    if (bBridged || !Manager->DepositArm(SocketMarker->GetComponentLocation(), 145.f))
    {
        return false;
    }
    bBridged = true;
    Bridge->SetVisibility(true);
    Bridge->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    return true;
}

void ABodyPartCourse::RunChecks()
{
    UBodyPartManager* Manager = ObservedManager;
    ACharacter* Player = CastChecked<ACharacter>(Manager->GetOwner());
    int32 Failures = 0;
    const auto Check = [&Failures](bool bOK, const TCHAR* Label)
    {
        Failures += int32(!bOK);
        UE_LOG(LogTemp, Display, TEXT("JELLY_PIE %s %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), Label);
    };
    if (GetWorld()->GetMapName().Contains(TEXT("L_JellyBodyTest")))
    {
        const AGameModeBase* Mode = GetWorld()->GetAuthGameMode();
        Check(Player->GetClass()->GetName() == TEXT("BP_JellyCharacter_C"), TEXT("Jelly Blueprint is the spawned pawn"));
        Check(Mode && Mode->GetClass()->GetName() == TEXT("BP_JellyGameMode_C"), TEXT("Jelly game mode loaded"));
        Check(Player->GetCharacterMovement()->MaxWalkSpeed == 120.f && !Player->CanJump(),
            TEXT("starts crawling with jumping disabled"));
        Check(!Player->GetMesh()->IsVisible(), TEXT("template mannequin stays hidden"));
        for (E_BodyPart Part : Parts)
        {
            UStaticMeshComponent* Limb = Manager->GetPartMesh(Part);
            const bool bConfigured = Limb && Limb->GetStaticMesh() &&
                Limb->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Jelly_")) &&
                Limb->GetAttachParent() && Limb->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
            Check(bConfigured, TEXT("custom limb mesh is attached and nonblocking"));
        }
    }

    const FVector StartPosition = Player->GetActorLocation();
    const FRotator StartRotation = Player->GetActorRotation();
    for (E_BodyPart Part : Parts)
    {
        if (Manager->IsAttached(Part))
        {
            continue;
        }
        TWeakObjectPtr<ABodyPartPickup> Placed;
        for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
        {
            if (It->PartType == Part && !It->GetOwner())
            {
                Placed = *It;
                break;
            }
        }
        const FString Name = StaticEnum<E_BodyPart>()->GetNameStringByValue(static_cast<int64>(Part));
        Check(Placed.IsValid() && !Manager->GetPartMesh(Part)->IsVisible(), *(Name + TEXT(" starts on ground")));
        if (!Placed.IsValid())
        {
            continue;
        }
        FVector Near = Placed->GetActorLocation();
        Near.Z = StartPosition.Z;
        const bool bReached = Player->TeleportTo(Near, StartRotation);
        Manager->Interact();
        Check(bReached && Manager->IsAttached(Part) && Manager->GetPartMesh(Part)->IsVisible() && !Placed.IsValid(),
            *(Name + TEXT(" attaches from the level and consumes pickup")));
    }
    Player->TeleportTo(StartPosition, StartRotation);

    for (E_BodyPart Part : Parts)
    {
        const FString Name = StaticEnum<E_BodyPart>()->GetNameStringByValue(static_cast<int64>(Part));
        Check(Manager->IsAttached(Part), *(Name + TEXT(" starts attached")));
        Check(Manager->Detach(Part) && !Manager->IsAttached(Part), *(Name + TEXT(" detaches")));
        Check(!Manager->Detach(Part), *(Name + TEXT(" duplicate detach rejected")));
        Check(Manager->CollectNearest() && Manager->IsAttached(Part), *(Name + TEXT(" collects")));
        Check(!Manager->CollectNearest(), *(Name + TEXT(" duplicate collection rejected")));
    }
    for (TActorIterator<AJellyProp> It(GetWorld()); It; ++It)
    {
        AJellyProp* Prop = *It;
        FVector NearProp = Prop->GetActorLocation() - FVector(88, 0, 0);
        NearProp.Z = StartPosition.Z;
        Check(Manager->Detach(E_BodyPart::LeftArm) && Player->TeleportTo(NearProp, StartRotation),
            TEXT("approach object with one arm"));
        Manager->Interact();
        Check(Prop->bActivated && !Prop->GetAttachParentActor(), TEXT("one arm toggles the object"));
        Player->TeleportTo(StartPosition, StartRotation);
        Check(Manager->CollectNearest(), TEXT("reattach arm for carrying"));
        Player->TeleportTo(NearProp, StartRotation);
        Manager->Interact();
        Check(Prop->GetAttachParentActor() == Player, TEXT("two arms attach object for carrying"));
        Manager->Interact();
        Check(!Prop->GetAttachParentActor() && Prop->Mesh->IsSimulatingPhysics(), TEXT("second interaction releases object"));
        Player->TeleportTo(StartPosition, StartRotation);
        break;
    }

    Check(!Gate->IsVisible() && Gate->GetCollisionEnabled() == ECollisionEnabled::NoCollision, TEXT("gate opens for missing arm"));
    auto* Move = Player->GetCharacterMovement();
    Check(Move->MaxWalkSpeed == 500.f && Move->JumpZVelocity == 420.f, TEXT("two legs movement settings"));
    Check(Manager->Detach(E_BodyPart::LeftLeg), TEXT("detach first leg"));
    Check(Move->MaxWalkSpeed == 300.f && Move->JumpZVelocity == 0.f, TEXT("one leg movement settings"));
    Check(Manager->Detach(E_BodyPart::RightLeg), TEXT("detach second leg"));
    Check(Move->MaxWalkSpeed == 120.f && Move->JumpZVelocity == 0.f && !Player->CanJump(), TEXT("zero legs settings and jump blocked"));
    Check(Manager->CollectNearest() && Manager->CollectNearest() && Move->MaxWalkSpeed == 500.f, TEXT("leg recovery"));
    const FVector Socket = SocketMarker->GetComponentLocation();
    const bool bTeleported = Player->TeleportTo(FVector(Socket.X - 103, Socket.Y + 60, 100), FRotator::ZeroRotator);
    Check(bTeleported && Manager->Detach(E_BodyPart::LeftArm), TEXT("detach arm at bridge socket"));
    Check(TrySocket(Manager) && Bridge->IsVisible() && Bridge->GetCollisionEnabled() != ECollisionEnabled::NoCollision,
        TEXT("socket consumes arm and enables bridge"));
    Check(!TrySocket(Manager) && !Manager->CollectNearest() && !Manager->IsAttached(E_BodyPart::LeftArm),
        TEXT("no duplicate socket use or collection"));
    UE_LOG(LogTemp, Display, TEXT("JELLY_PIE COMPLETE failures=%d"), Failures);
}

void ARandomPartSpawner::BeginPlay()
{
    Super::BeginPlay();
    FRandomStream Random(bUseSeed ? Seed : FMath::Rand());
    TArray<E_BodyPart> Pool;
    Pool.Append(Parts, UE_ARRAY_COUNT(Parts));
    const auto SpawnClass = PickupClass.Get() ? PickupClass.Get() : ABodyPartPickup::StaticClass();
    for (const FVector& Point : LocalPoints)
    {
        if (Pool.IsEmpty())
        {
            break;
        }
        const int32 Index = Random.RandRange(0, Pool.Num() - 1);
        const E_BodyPart Part = Pool[Index];
        bool bExists = false;
        for (TActorIterator<ABodyPartPickup> It(GetWorld()); It; ++It)
        {
            bExists |= It->PartType == Part;
        }
        if (!bExists)
        {
            const FTransform At(FRotator::ZeroRotator, GetActorTransform().TransformPosition(Point));
            if (auto* Pickup = GetWorld()->SpawnActorDeferred<ABodyPartPickup>(SpawnClass, At, nullptr, nullptr,
                ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding))
            {
                Pickup->PartType = Part;
                Pickup->FinishSpawning(At);
            }
        }
        Pool.RemoveAtSwap(Index);
    }
}













