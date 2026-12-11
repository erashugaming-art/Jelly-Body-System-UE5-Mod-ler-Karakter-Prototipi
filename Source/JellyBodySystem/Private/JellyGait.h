#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ProceduralMeshComponent.h"
#include "JellyGait.generated.h"

class ACharacter;
class UBodyPartManager;
class UStaticMeshComponent;

UCLASS()
class UJellyGait : public UActorComponent
{
    GENERATED_BODY()

public:
    UJellyGait();
    void Initialize(UBodyPartManager* InManager, ACharacter* InCharacter, USceneComponent* InRig);
    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

private:
    struct FSurface
    {
        TArray<FVector> Rest;
        TArray<FVector> Normals;
        TArray<FVector2D> UV;
        TArray<FProcMeshTangent> Tangents;
        TArray<FVector> Deformed;
        TArray<FVector> DeformedNormals;
        TArray<FProcMeshTangent> DeformedTangents;
        TArray<FVector3f> Weights;
    };

    struct FLimb
    {
        UStaticMeshComponent* Source = nullptr;
        UProceduralMeshComponent* Surface = nullptr;
        USceneComponent* UpperPivot = nullptr;
        USceneComponent* Hinge = nullptr;
        USceneComponent* Ankle = nullptr;
        TArray<FSurface> Sections;
        FVector FootWorld = FVector::ZeroVector;
        FVector StepFrom = FVector::ZeroVector;
        FVector StepTo = FVector::ZeroVector;
        FVector GroundNormal = FVector::UpVector;
        float JoinTime = .25f;
        bool bAttached = false;
        bool bPlanted = false;
    };

    void InitializeLimb(FLimb& Limb, UStaticMeshComponent* Source, bool bLeg, bool bInitiallyAttached);
    USceneComponent* MakePivot(USceneComponent* Parent, const TCHAR* Name, FVector Location);
    void AdjustCapsule(float Goal, float Delta);
    FVector TraceFloor(FVector Position, FVector& Normal) const;
    void UpdateLeg(FLimb& Limb, float Phase, float Duty, float Stride, float Blend, bool bAir);
    void UpdateArm(FLimb& Limb, float Swing, float Blend, float Delta);
    void BendSurface(FLimb& Limb, const FTransform& Upper, const FTransform& Lower,
        const FTransform& Foot, float JoinScale, FVector JoinOffset);
    UFUNCTION() void SynchronizeLimbs();

    UPROPERTY() TObjectPtr<UBodyPartManager> Manager;
    UPROPERTY() TObjectPtr<ACharacter> Character;
    UPROPERTY() TObjectPtr<USceneComponent> Rig;
    FLimb Limbs[4];
    FVector LastLocation = FVector::ZeroVector;
    FVector TravelDirection = FVector::ForwardVector;
    float StandingHalfHeight = 0.f;
    float Cycle = 0.f;
    float WalkBlend = 0.f;
    float TimeInPose = 0.f;
    float SmoothedBodyHeight = 27.f;
    int32 PreviousLegs = 0;
};
