#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "BodyParts.generated.h"

class ACharacter;
class APlayerController;
class UEnhancedInputComponent;
class UInputAction;
class UInputMappingContext;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextBlock;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class E_BodyPart : uint8
{
    LeftArm, RightArm, LeftLeg, RightLeg
};

USTRUCT(BlueprintType)
struct FBodyPartVisual
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform RelativeTransform;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor Color = FLinearColor::White;
};

UCLASS(Blueprintable)
class ABodyPartPickup : public AActor
{
    GENERATED_BODY()
public:
    ABodyPartPickup();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Jelly") E_BodyPart PartType = E_BodyPart::LeftArm;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UStaticMeshComponent> StaticMesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<USphereComponent> SphereCollision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UTextRenderComponent> Label;
    void SetVisual(const FBodyPartVisual& Visual);
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    bool bClaimed = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBodyPartChanged);

UCLASS(Blueprintable, ClassGroup=(Jelly), meta=(BlueprintSpawnableComponent))
class UBodyPartManager : public UActorComponent
{
    GENERATED_BODY()
public:
    UBodyPartManager();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") TMap<E_BodyPart, FBodyPartVisual> Visuals;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") FBodyPartVisual Torso;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") FBodyPartVisual Head;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") FBodyPartVisual Eyes;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") bool bStartWithLimbs = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") TSubclassOf<ABodyPartPickup> PickupClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Jelly") TSubclassOf<class UBodyPartStatus> StatusClass;
    UPROPERTY(BlueprintAssignable, Category="Jelly") FBodyPartChanged OnPartsChanged;

    UFUNCTION(BlueprintPure, Category="Jelly") bool CanCollectNearby() const;
    UFUNCTION(BlueprintPure, Category="Jelly") bool IsAttached(E_BodyPart Part) const;
    UFUNCTION(BlueprintPure, Category="Jelly") UStaticMeshComponent* GetPartMesh(E_BodyPart Part) const;
    UFUNCTION(BlueprintCallable, Category="Jelly") bool Detach(E_BodyPart Part);
    UFUNCTION(BlueprintCallable, Category="Jelly") bool CollectNearest();
    UFUNCTION(BlueprintCallable, Category="Jelly") void Interact();
    UFUNCTION(BlueprintNativeEvent, Category="Jelly") void HandleInteract();
    UFUNCTION(BlueprintNativeEvent, Category="Jelly") void HandleDetachInput(E_BodyPart Part);
    UFUNCTION(BlueprintNativeEvent, Category="Jelly") void ApplyLegState(int32 LegCount);
    UFUNCTION(BlueprintCallable, Category="Jelly") bool TryNearbyArmSocket();
    UFUNCTION(BlueprintCallable, Category="Jelly") void SetLocomotion(float WalkSpeed, float JumpSpeed, bool bAllowJump);
    bool DepositArm(FVector Socket, float Radius);
    class UFreeBodyInventory* GetFreeBody() const { return FreeBody.Get(); }
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;

private:
    void RefreshMovement();

    ABodyPartPickup* FindNearestPickup() const;
    void UseWorldProp();
    void ReleaseProp();
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY() TObjectPtr<class UFreeBodyInventory> FreeBody;
    UPROPERTY() TObjectPtr<class AJellyProp> CarriedProp;

    float HintElapsed = 0.f;
    bool bNearby = false;
    bool bInteractionHandled = false;
    void RemovePickupAlternatives(E_BodyPart Part);
    void BindInput(APlayerController* Controller, UEnhancedInputComponent* Input);
    void ToggleCustomization();
    void DetachLeftArm();
    void DetachRightArm();
    void DetachLeftLeg();
    void DetachRightLeg();
    UPROPERTY() TObjectPtr<ACharacter> Character;
    UPROPERTY() TMap<E_BodyPart, TObjectPtr<UStaticMeshComponent>> PartMeshes;
    UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
    UPROPERTY() TObjectPtr<UBodyPartStatus> Widget;
    TWeakObjectPtr<APlayerController> BoundController;
    TMap<E_BodyPart, TWeakObjectPtr<ABodyPartPickup>> Loose;
    TSet<E_BodyPart> Missing;
    TSet<E_BodyPart> Deposited;
    int32 InitialJumpCount = 1;
};

UCLASS(Blueprintable)
class UBodyPartStatus : public UUserWidget
{
    GENERATED_BODY()
public:
    void Observe(UBodyPartManager* InManager);
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UFUNCTION() void Refresh();
    UPROPERTY() TObjectPtr<UBodyPartManager> Manager;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> Rows;
    UPROPERTY() TObjectPtr<UTextBlock> Hint;
};

UCLASS(Blueprintable)
class ABodyPartCourse : public AActor
{
    GENERATED_BODY()
public:
    ABodyPartCourse();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UStaticMeshComponent> Gate;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UStaticMeshComponent> Bridge;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UStaticMeshComponent> SocketMarker;
    UFUNCTION(BlueprintCallable, Category="Jelly") bool TrySocket(UBodyPartManager* Manager);
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    UFUNCTION() void CheckGate();
    void RunChecks();
    UPROPERTY() TObjectPtr<UBodyPartManager> ObservedManager;
    bool bBridged = false;
};

UCLASS(Blueprintable)
class ARandomPartSpawner : public AActor
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Jelly") TArray<FVector> LocalPoints;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Jelly") bool bUseSeed = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Jelly") int32 Seed = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Jelly") TSubclassOf<ABodyPartPickup> PickupClass;
    virtual void BeginPlay() override;
};





UCLASS(Blueprintable)
class AJellyProp : public AActor
{
    GENERATED_BODY()
public:
    AJellyProp();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Jelly") TObjectPtr<UTextRenderComponent> Label;
    void Toggle();
    virtual void BeginPlay() override;
    bool bActivated = false;
};


