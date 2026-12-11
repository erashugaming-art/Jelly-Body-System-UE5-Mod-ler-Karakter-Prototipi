#pragma once

#include "BodyParts.h"
#include "Blueprint/DragDropOperation.h"
#include "Components/SceneComponent.h"
#include "FreeBody.generated.h"

class UFreeBodyInventory;
class UFreeBodyCustomization;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UTextBlock;
class UBorder;

UENUM(BlueprintType)
enum class EFreeBodyPartType : uint8 { Head, Arm, Leg, Other };

USTRUCT(BlueprintType)
struct FST_BodyPartData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Name;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EFreeBodyPartType Type = EFreeBodyPartType::Other;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> Material;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform MountPivot;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Vision = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Grip = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Locomotion = 0.f;
};

USTRUCT(BlueprintType)
struct FST_BodySlotData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform Anchor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D PreviewPosition;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEnabled = true;
};

UCLASS(Blueprintable)
class AFreeBodyPart : public ABodyPartPickup
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Free Body") FST_BodyPartData Data;
    virtual void BeginPlay() override;
    static FST_BodyPartData Read(ABodyPartPickup* Pickup);
};

UCLASS(Blueprintable, ClassGroup=(Jelly), meta=(BlueprintSpawnableComponent))
class UFreeBodySlot : public USceneComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Free Body") FST_BodySlotData Definition;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Free Body") FST_BodyPartData Part;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Free Body") FRotator Rotation;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Display;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Face;
    FTransform DisplayTransform() const;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FFreeBodyStateChanged);

UCLASS(Blueprintable, ClassGroup=(Jelly), meta=(BlueprintSpawnableComponent))
class UFreeBodyInventory : public UActorComponent
{
    GENERATED_BODY()
public:
    UFreeBodyInventory();
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TArray<FST_BodySlotData> Layout;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TSubclassOf<UFreeBodySlot> SlotClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TSubclassOf<AFreeBodyPart> DropClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TSubclassOf<UFreeBodyCustomization> CustomizationClass;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Free Body") TArray<FST_BodyPartData> Inventory;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Free Body") TArray<TObjectPtr<UFreeBodySlot>> Slots;
    UPROPERTY(BlueprintAssignable, Category="Free Body") FFreeBodyStateChanged OnChanged;

    void Initialize(UBodyPartManager* InManager, ACharacter* InCharacter, USceneComponent* InRig);
    bool Collect();
    bool HasPickup() const;
    void Interact();
    void ToggleScreen();
    bool HasOccupiedSlot(E_BodyPart Role) const;
    UStaticMeshComponent* GetGaitMesh(E_BodyPart Role) const;
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;
    UFUNCTION(BlueprintPure, Category="Free Body") bool CanAttach(FGuid Id, FName Slot) const;
    UFUNCTION(BlueprintCallable, Category="Free Body") bool AttachPart(FGuid Id, FName Slot);
    UFUNCTION(BlueprintCallable, Category="Free Body") bool Unequip(FName Slot);
    UFUNCTION(BlueprintCallable, Category="Free Body") bool SwapSlots(FName First, FName Second);
    UFUNCTION(BlueprintCallable, Category="Free Body") bool RotatePart(FName Slot, float Degrees);
    UFUNCTION(BlueprintCallable, Category="Free Body") bool DropSlot(FName Slot);
    UFUNCTION(BlueprintPure, Category="Free Body") FVector GetAbilityTotals() const;
    const FST_BodyPartData* FindPart(FGuid Id) const;
    UFreeBodySlot* FindSlot(FName Name) const;
    USceneComponent* GetRig() const { return Rig; }
    UBodyPartManager* GetBodyManager() const { return Manager; }

private:
    ABodyPartPickup* FindPickup() const;
    bool Contains(FGuid Id) const;
    void RefreshSlots();
    void RefreshAbilities();
    void StartChecks();
    void Check(bool bPass, const TCHAR* Text);

    UPROPERTY() TObjectPtr<UBodyPartManager> Manager;
    UPROPERTY() TObjectPtr<ACharacter> Character;
    UPROPERTY() TObjectPtr<USceneComponent> Rig;
    UPROPERTY() TObjectPtr<UFreeBodyCustomization> Screen;
    UPROPERTY() TObjectPtr<AJellyProp> Carried;
    float Phase = 0.f;
    int32 Failures = 0;
    bool bChecked = false;
    bool bCheckingFollow = false;
    float VisionElapsed = 0.f;
    FName ProbeSlot;
    FVector ProbeLocation = FVector::ZeroVector;
    FVector ProbeOffset = FVector::ZeroVector;
    float ProbeElapsed = 0.f;
};

UCLASS()
class UFreeBodyDrag : public UDragDropOperation
{
    GENERATED_BODY()
public:
    FGuid PartId;
    FName SourceSlot;
};

UCLASS(Blueprintable)
class UFreeBodyPartItem : public UUserWidget
{
    GENERATED_BODY()
public:
    void Configure(UFreeBodyCustomization* InScreen, FText InLabel, FGuid InId, FName InSlot);
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event,
        UDragDropOperation*& Operation) override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event,
        UDragDropOperation* Operation) override;
protected:
    UPROPERTY() TObjectPtr<UFreeBodyCustomization> Screen;
    FText Label;
    FGuid Id;
    FName MountName;
};

UCLASS(Blueprintable)
class UFreeBodySlotItem : public UFreeBodyPartItem
{
    GENERATED_BODY()
};

UCLASS(Blueprintable)
class UFreeBodyCustomization : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TSubclassOf<UFreeBodyPartItem> ItemClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Free Body") TSubclassOf<UFreeBodySlotItem> SlotItemClass;
    void Configure(UFreeBodyInventory* InBody);
    void Select(FGuid Id, FName Slot);
    void PromptPlacement(FGuid Id);
    bool DropOn(FGuid Id, FName From, FName To);
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeDestruct() override;

private:
    UFUNCTION() void Refresh();
    UFUNCTION() void ClickAttach();
    UFUNCTION() void ClickRotate();
    UFUNCTION() void ClickUnequip();
    UFUNCTION() void ClickDrop();
    UFUNCTION() void ClickClose();
    void UpdateDetails();
    void MakePreview();
    void RenderPreview();

    UPROPERTY() TObjectPtr<UFreeBodyInventory> Body;
    UPROPERTY() TObjectPtr<class UVerticalBox> Items;
    UPROPERTY() TObjectPtr<class UCanvasPanel> PreviewSlots;
    UPROPERTY() TObjectPtr<class UImage> PreviewImage;
    UPROPERTY() TObjectPtr<UTextBlock> Details;
    UPROPERTY() TObjectPtr<AActor> PreviewActor;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Texture;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PreviewParts;
    FGuid SelectedId;
    FName SelectedSlot;
    FName SwapFrom;
    bool bPromptPlacement = false;
};





