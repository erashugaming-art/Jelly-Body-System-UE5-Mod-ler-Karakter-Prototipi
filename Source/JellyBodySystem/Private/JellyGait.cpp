#include "JellyGait.h"

#include "BodyParts.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
constexpr E_BodyPart Parts[] = {
    E_BodyPart::LeftArm, E_BodyPart::RightArm, E_BodyPart::LeftLeg, E_BodyPart::RightLeg
};
constexpr float UpperLeg = 24.f;
constexpr float LowerLeg = 22.f;
constexpr float ElbowDepth = 17.f;
constexpr float EquipDuration = .25f;

FTransform Segment(FVector RestPivot, FVector PosedPivot, FQuat Rotation)
{
    return FTransform(Rotation, PosedPivot - Rotation.RotateVector(RestPivot));
}

FQuat DownTo(FVector Direction)
{
    return FQuat::FindBetweenNormals(-FVector::UpVector, Direction.GetSafeNormal());
}

float Ease(float Alpha)
{
    Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
    return Alpha * Alpha * (3.f - 2.f * Alpha);
}
}

UJellyGait::UJellyGait()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UJellyGait::Initialize(UBodyPartManager* InManager, ACharacter* InCharacter, USceneComponent* InRig)
{
    Manager = InManager;
    Character = InCharacter;
    Rig = InRig;
    StandingHalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    LastLocation = Character->GetActorLocation();
    TravelDirection = Character->GetActorForwardVector();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
    {
        InitializeLimb(Limbs[Index], Manager->GetPartMesh(Parts[Index]), Index >= 2, Manager->IsAttached(Parts[Index]));
    }
    Manager->OnPartsChanged.AddUniqueDynamic(this, &UJellyGait::SynchronizeLimbs);
    AddTickPrerequisiteComponent(Character->GetCharacterMovement());
}

USceneComponent* UJellyGait::MakePivot(USceneComponent* Parent, const TCHAR* Name, FVector Location)
{
    const FName InstanceName = MakeUniqueObjectName(Character, USceneComponent::StaticClass(), FName(Name));
    auto* Pivot = NewObject<USceneComponent>(Character, InstanceName);
    Character->AddInstanceComponent(Pivot);
    Pivot->SetupAttachment(Parent);
    Pivot->SetRelativeLocation(Location);
    Pivot->RegisterComponent();
    return Pivot;
}

void UJellyGait::InitializeLimb(FLimb& Limb, UStaticMeshComponent* Source, bool bLeg, bool bInitiallyAttached)
{
    Limb.Source = Source;
    Limb.bAttached = bInitiallyAttached;
    UStaticMesh* Mesh = Source ? Source->GetStaticMesh() : nullptr;
    if (!Mesh || Mesh->GetNumLODs() == 0)
    {
        return;
    }
#if !WITH_EDITOR
    if (!Mesh->bAllowCPUAccess)
    {
        return;
    }
#endif
    const int32 Count = Mesh->GetNumSections(0);
    if (Count == 0)
    {
        return;
    }
    auto* Surface = NewObject<UProceduralMeshComponent>(Character,
        MakeUniqueObjectName(Character, UProceduralMeshComponent::StaticClass(), TEXT("JellyLimbSurface")));
    Character->AddInstanceComponent(Surface);
    Surface->SetupAttachment(Source);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetGenerateOverlapEvents(false);
    TArray<FColor> Colors;
    Limb.Sections.SetNum(Count);
    bool bAnyGeometry = false;
    for (int32 SectionIndex = 0; SectionIndex < Count; ++SectionIndex)
    {
        FSurface& Data = Limb.Sections[SectionIndex];
        TArray<int32> Triangles;
        UKismetProceduralMeshLibrary::GetSectionFromStaticMesh(Mesh, 0, SectionIndex, Data.Rest,
            Triangles, Data.Normals, Data.UV, Data.Tangents);
        if (Data.Rest.IsEmpty() || Triangles.IsEmpty())
        {
            continue;
        }
        for (const FVector& Vertex : Data.Rest)
        {
            const float Depth = -Vertex.Z;
            const float Lower = Ease((Depth - (bLeg ? UpperLeg : ElbowDepth) + 6.f) / 12.f);
            const float Foot = bLeg ? Ease((Depth - UpperLeg - LowerLeg + 5.f) / 10.f) : 0.f;
            Data.Weights.Emplace((1.f - Lower) * (1.f - Foot), Lower * (1.f - Foot), Foot);
        }
        Data.Deformed = Data.Rest;
        Data.DeformedNormals = Data.Normals;
        Data.DeformedTangents = Data.Tangents;
        Surface->CreateMeshSection(SectionIndex, Data.Rest, Triangles, Data.Normals, Data.UV,
            Colors, Data.Tangents, false);
        const int32 MaterialSlot = Mesh->GetSectionInfoMap().Get(0, SectionIndex).MaterialIndex;
        Surface->SetMaterial(SectionIndex, Source->GetMaterial(MaterialSlot));
        bAnyGeometry = true;
    }
    if (!bAnyGeometry)
    {
        Surface->DestroyComponent();
        return;
    }

    Surface->SetVisibility(bInitiallyAttached);
    Surface->RegisterComponent();
    Source->SetRenderInMainPass(false);
    Source->SetRenderInDepthPass(false);
    Source->SetCastShadow(false);
    Limb.Surface = Surface;
    Limb.UpperPivot = MakePivot(Source, bLeg ? TEXT("Hip") : TEXT("Shoulder"), FVector::ZeroVector);
    Limb.Hinge = MakePivot(Limb.UpperPivot, bLeg ? TEXT("Knee") : TEXT("Elbow"),
        FVector(0, 0, bLeg ? -UpperLeg : -ElbowDepth));
    if (bLeg)
    {
        Limb.Ankle = MakePivot(Limb.Hinge, TEXT("Ankle"), FVector(0, 0, -LowerLeg));
    }
}

void UJellyGait::SynchronizeLimbs()
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Parts); ++Index)
    {
        FLimb& Limb = Limbs[Index];
        if (Manager->GetFreeBody())
        {
            UStaticMeshComponent* Current = Manager->GetPartMesh(Parts[Index]);
            if (Current != Limb.Source)
            {
                if (IsValid(Limb.Source))
                {
                    Limb.Source->SetRenderInMainPass(true);
                    Limb.Source->SetRenderInDepthPass(true);
                    Limb.Source->SetCastShadow(true);
                }
                for (USceneComponent* Child : {static_cast<USceneComponent*>(Limb.Surface), Limb.Ankle, Limb.Hinge, Limb.UpperPivot})
                {
                    if (IsValid(Child))
                    {
                        Child->DestroyComponent();
                    }
                }
                Limb = FLimb();
                InitializeLimb(Limb, Current, Index >= 2, Manager->IsAttached(Parts[Index]));
                Limb.JoinTime = 0.f;
            }
        }

        const bool bAttached = Manager->IsAttached(Parts[Index]);
        if (Limb.bAttached == bAttached)
        {
            continue;
        }
        Limb.bAttached = bAttached;
        Limb.bPlanted = false;
        Limb.FootWorld = FVector::ZeroVector;
        Limb.JoinTime = bAttached ? 0.f : EquipDuration;
        if (Limb.Surface)
        {
            Limb.Surface->SetVisibility(bAttached);
        }
    }
}

void UJellyGait::AdjustCapsule(float Goal, float Delta)
{
    UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
    const float Radius = Capsule->GetUnscaledCapsuleRadius();
    const float OldHeight = Capsule->GetUnscaledCapsuleHalfHeight();
    const float NewHeight = FMath::FInterpConstantTo(OldHeight, FMath::Max(Goal, Radius), Delta, 145.f);
    if (FMath::IsNearlyEqual(OldHeight, NewHeight, .01f))
    {
        return;
    }

    const float Scale = Capsule->GetShapeScale();
    const FVector Offset = FVector::UpVector * (NewHeight - OldHeight) * Scale;
    const FVector Center = Character->GetActorLocation();
    if (NewHeight > OldHeight + .01f)
    {
        FCollisionQueryParams Parameters(SCENE_QUERY_STAT(JellyCapsuleGrowth), false, Character);
        const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius * Scale, NewHeight * Scale - .3f);
        if (GetWorld()->OverlapBlockingTestByProfile(Center + Offset, FQuat::Identity,
                Capsule->GetCollisionProfileName(), Shape, Parameters))
        {
            return;
        }
        Character->SetActorLocation(Center + Offset, false, nullptr, ETeleportType::TeleportPhysics);
        Capsule->SetCapsuleHalfHeight(NewHeight, true);
    }
    else
    {
        Capsule->SetCapsuleHalfHeight(NewHeight, false);
        Character->SetActorLocation(Center + Offset, false, nullptr, ETeleportType::TeleportPhysics);
        Capsule->UpdateOverlaps();
    }
}

FVector UJellyGait::TraceFloor(FVector Position, FVector& Normal) const
{
    const auto* Capsule = Character->GetCapsuleComponent();
    const double CenterZ = Capsule->GetComponentLocation().Z;
    FHitResult Hit;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Parameters(SCENE_QUERY_STAT(JellyFootFloor), false, Character);
    if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(Position.X, Position.Y, CenterZ + 22),
        FVector(Position.X, Position.Y, CenterZ - 155), Objects, Parameters) && Hit.ImpactNormal.Z > .5)
    {
        Normal = Hit.ImpactNormal;
        return Hit.ImpactPoint;
    }
    Normal = FVector::UpVector;
    Position.Z = CenterZ - Capsule->GetScaledCapsuleHalfHeight();
    return Position;
}

void UJellyGait::UpdateLeg(FLimb& Limb, float Phase, float Duty, float Stride, float Blend, bool bAir)
{
    if (!Limb.Surface || !Limb.bAttached)
    {
        return;
    }
    const FTransform SourceTransform = Limb.Source->GetComponentTransform();
    const float SoleDepth = FMath::Max(1.f, -float(Limb.Source->GetStaticMesh()->GetBoundingBox().Min.Z)
        - UpperLeg - LowerLeg);
    const FVector Hip = SourceTransform.GetLocation();
    FVector NeutralNormal;
    const FVector Neutral = TraceFloor(Hip, NeutralNormal) + NeutralNormal * SoleDepth;
    const bool bStance = Phase < Duty;
    FVector FootNormal = NeutralNormal;

    if (bAir)
    {
        Limb.bPlanted = false;
        Limb.FootWorld = SourceTransform.TransformPosition(FVector(9, 0, -35));
    }
    else if (Blend < .025f)
    {
        Limb.bPlanted = false;
        Limb.FootWorld = Neutral;
    }
    else if (bStance)
    {
        if (!Limb.bPlanted)
        {
            const bool bCompletedSwing = !Limb.StepTo.IsNearlyZero();
            const FVector Guess = bCompletedSwing ? Limb.StepTo : Hip + TravelDirection * (Stride * Duty * .43f);
            const FVector Ground = TraceFloor(Guess, Limb.GroundNormal);
            Limb.FootWorld = Ground + Limb.GroundNormal * SoleDepth;
            Limb.bPlanted = true;
            Limb.StepFrom = Limb.FootWorld;
            Limb.StepTo = FVector::ZeroVector;
        }
        FootNormal = Limb.GroundNormal;
    }
    else
    {
        if (Limb.bPlanted || Limb.StepTo.IsNearlyZero())
        {
            Limb.StepFrom = Limb.FootWorld.IsNearlyZero() ? Neutral : Limb.FootWorld;
            const float Remaining = 1.f - Phase;
            Limb.StepTo = TraceFloor(Hip + TravelDirection * Stride * (Remaining + Duty * .47f), Limb.GroundNormal);
            Limb.StepTo += Limb.GroundNormal * SoleDepth;
            Limb.bPlanted = false;
        }
        const float Swing = (Phase - Duty) / (1.f - Duty);
        Limb.FootWorld = FMath::Lerp(Limb.StepFrom, Limb.StepTo, Ease(Swing));
        Limb.FootWorld.Z += FMath::Sin(PI * Swing) * (12.f + Stride * .09f);
        FootNormal = Limb.GroundNormal;
    }

    const FVector Target = SourceTransform.InverseTransformPosition(
        bAir || (bStance && Blend >= .95f) ? Limb.FootWorld : FMath::Lerp(Neutral, Limb.FootWorld, Blend));
    const FVector Direction = Target.GetSafeNormal(SMALL_NUMBER, -FVector::UpVector);
    const float Distance = FMath::Clamp(float(Target.Length()), 3.f, UpperLeg + LowerLeg - .1f);
    const FVector Ankle = Direction * Distance;
    FVector Bend = SourceTransform.InverseTransformVectorNoScale(TravelDirection);
    Bend = (Bend - FVector::DotProduct(Bend, Direction) * Direction).GetSafeNormal();
    const float Along = (UpperLeg * UpperLeg - LowerLeg * LowerLeg + Distance * Distance) / (2.f * Distance);
    const FVector Knee = Direction * Along + Bend * FMath::Sqrt(FMath::Max(0.f, UpperLeg * UpperLeg - Along * Along));
    const FQuat HipRotation = DownTo(Knee);
    const FQuat KneeRotation = DownTo(Ankle - Knee);
    const FQuat FootRotation = SourceTransform.GetRotation().Inverse()
        * FRotationMatrix::MakeFromXZ(TravelDirection, FootNormal).ToQuat();

    Limb.UpperPivot->SetRelativeRotation(HipRotation);
    Limb.Hinge->SetRelativeRotation(HipRotation.Inverse() * KneeRotation);
    Limb.Ankle->SetRelativeRotation(KneeRotation.Inverse() * FootRotation);

    const float Join = Ease(Limb.JoinTime / EquipDuration);
    BendSurface(Limb, Segment(FVector::ZeroVector, FVector::ZeroVector, HipRotation),
        Segment(FVector(0, 0, -UpperLeg), Knee, KneeRotation),
        Segment(FVector(0, 0, -UpperLeg - LowerLeg), Ankle, FootRotation), FMath::Lerp(.7f, 1.f, Join),
        FVector(0, 0, -6.f * (1.f - Join)));
}

void UJellyGait::UpdateArm(FLimb& Limb, float Swing, float Blend, float Delta)
{
    if (!Limb.Surface || !Limb.bAttached)
    {
        return;
    }
    const FQuat Shoulder(FVector::RightVector, FMath::DegreesToRadians(-28.f * Blend * Swing));
    const FQuat Elbow = Shoulder * FQuat(FVector::RightVector,
        FMath::DegreesToRadians(-Blend * (8.f + 19.f * FMath::Max(0.f, Swing))));
    const FVector RestElbow(0, 0, -ElbowDepth);
    Limb.UpperPivot->SetRelativeRotation(Shoulder);
    Limb.Hinge->SetRelativeRotation(Shoulder.Inverse() * Elbow);
    const float Join = Ease(Limb.JoinTime / EquipDuration);
    const FVector Offset(0, FMath::Sign(Limb.Source->GetRelativeLocation().Y) * 7.f * (1.f - Join), 0);
    BendSurface(Limb, Segment(FVector::ZeroVector, FVector::ZeroVector, Shoulder),
        Segment(RestElbow, Shoulder.RotateVector(RestElbow), Elbow), FTransform::Identity,
        FMath::Lerp(.72f, 1.f, Join), Offset);
}

void UJellyGait::BendSurface(FLimb& Limb, const FTransform& Upper, const FTransform& Lower,
    const FTransform& Foot, float JoinScale, FVector JoinOffset)
{
    TArray<FColor> Colors;
    for (int32 SectionIndex = 0; SectionIndex < Limb.Sections.Num(); ++SectionIndex)
    {
        FSurface& Data = Limb.Sections[SectionIndex];
        if (Data.Rest.IsEmpty())
        {
            continue;
        }
        const auto Vector = [&Upper, &Lower, &Foot](FVector Value, FVector3f W)
        {
            return (Upper.TransformVectorNoScale(Value) * W.X + Lower.TransformVectorNoScale(Value) * W.Y
                + Foot.TransformVectorNoScale(Value) * W.Z).GetSafeNormal();
        };
        for (int32 Vertex = 0; Vertex < Data.Rest.Num(); ++Vertex)
        {
            const FVector Original = Data.Rest[Vertex];
            const FVector3f W = Data.Weights[Vertex];
            Data.Deformed[Vertex] = JoinOffset + JoinScale * (Upper.TransformPosition(Original) * W.X
                + Lower.TransformPosition(Original) * W.Y + Foot.TransformPosition(Original) * W.Z);
            Data.DeformedNormals[Vertex] = Vector(Data.Normals[Vertex], W);
            Data.DeformedTangents[Vertex].TangentX = Vector(Data.Tangents[Vertex].TangentX, W);
        }
        Limb.Surface->UpdateMeshSection(SectionIndex, Data.Deformed, Data.DeformedNormals, Data.UV,
            Colors, Data.DeformedTangents);
    }
}

void UJellyGait::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta, TickType, Tick);
    SynchronizeLimbs();
    const int32 Legs = int32(Limbs[2].bAttached) + int32(Limbs[3].bAttached);
    const FVector Location = Character->GetActorLocation();
    const FVector Velocity = Character->GetVelocity().GetSafeNormal2D();
    const float Speed = Character->GetVelocity().Size2D();
    const float Distance = FVector::Dist2D(Location, LastLocation);
    LastLocation = Location;
    const bool bAir = Character->GetCharacterMovement()->IsFalling();
    const bool bWalking = Speed > 12.f && !bAir;
    if (Legs != PreviousLegs || Distance > 130.f ||
        (bWalking && FVector::DotProduct(Velocity, TravelDirection) < .68))
    {
        for (int32 Index = 2; Index < 4; ++Index)
        {
            Limbs[Index].bPlanted = false;
            Limbs[Index].StepTo = FVector::ZeroVector;
            Limbs[Index].FootWorld = FVector::ZeroVector;
        }
        PreviousLegs = Legs;
    }
    if (bWalking && !Velocity.IsNearlyZero())
    {
        TravelDirection = Velocity;
    }
    else if (WalkBlend < .05f)
    {
        TravelDirection = Character->GetActorForwardVector();
    }

    AdjustCapsule(Legs == 0 ? 53.f : Legs == 1 ? 76.f : StandingHalfHeight, Delta);
    const float Stride = Legs == 1 ? 64.f : FMath::GetMappedRangeValueClamped(
        FVector2D(0, 500), FVector2D(62, 100), Speed);
    const float Duty = Legs == 1 ? .46f : FMath::GetMappedRangeValueClamped(
        FVector2D(180, 500), FVector2D(.61, .52), Speed);
    WalkBlend = FMath::FInterpTo(WalkBlend, bWalking ? 1.f : 0.f, Delta, 11.f);
    if (bWalking)
    {
        Cycle = FMath::Frac(Cycle + FMath::Min(Distance, 25.f) / Stride);
    }
    TimeInPose += Delta;
    const float Beat = FMath::Sin(2.f * PI * Cycle);
    const float CrawlWave = FMath::Sin(TimeInPose * (bWalking ? 10.f : 3.f));
    const float Squash = Legs == 0 ? .72f + CrawlWave * (bWalking ? .09f : .024f)
        : bAir ? 1.10f : 1.f + .018f * WalkBlend * FMath::Cos(4.f * PI * Cycle);
    const float GoalHeight = Legs == 0 ? 31.f * Squash + 2.5f
        : Legs == 1 ? 65.f + WalkBlend * 7.f * FMath::Square(Beat)
        : 66.f + WalkBlend * 3.f * FMath::Cos(4.f * PI * Cycle);
    SmoothedBodyHeight = FMath::FInterpTo(SmoothedBodyHeight, GoalHeight, Delta, 13.f);
    Rig->SetRelativeScale3D(FVector(1.f / FMath::Sqrt(Squash), 1.f / FMath::Sqrt(Squash), Squash));
    Rig->SetRelativeLocation(FVector(Legs == 0 ? WalkBlend * CrawlWave * 3.f : 0.f, 0,
        SmoothedBodyHeight - Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));

    for (FLimb& Limb : Limbs)
    {
        Limb.JoinTime = FMath::Min(EquipDuration, Limb.JoinTime + Delta);
    }
    const float LeftPhase = Cycle;
    const float RightPhase = Legs == 1 ? Cycle : FMath::Frac(Cycle + .5f);
    const float Swing = -FMath::Cos(2.f * PI * LeftPhase);
    UpdateLeg(Limbs[2], LeftPhase, Duty, Stride, WalkBlend, bAir);
    UpdateLeg(Limbs[3], RightPhase, Duty, Stride, WalkBlend, bAir);
    UpdateArm(Limbs[0], Swing, WalkBlend, Delta);
    UpdateArm(Limbs[1], -Swing, WalkBlend, Delta);
}

