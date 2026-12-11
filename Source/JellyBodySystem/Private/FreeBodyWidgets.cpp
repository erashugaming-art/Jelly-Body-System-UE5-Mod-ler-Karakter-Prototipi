#include "FreeBody.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Input/Reply.h"

namespace
{
FText Label(const TCHAR* Text) { return FText::FromString(Text); }

UTextBlock* TextBlock(UWidgetTree* Tree, FText Text, int32 Size = 15)
{
    auto* Block = Tree->ConstructWidget<UTextBlock>();
    Block->SetText(Text);
    FSlateFontInfo Font = Block->GetFont();
    Font.Size = Size;
    Block->SetFont(Font);
    Block->SetColorAndOpacity(FSlateColor(FLinearColor(.91f, .95f, .93f)));
    return Block;
}

UBorder* Panel(UWidgetTree* Tree, UWidget* Child, FLinearColor Color, float Padding)
{
    auto* Border = Tree->ConstructWidget<UBorder>();
    Border->SetPadding(FMargin(Padding));
    Border->SetBrushColor(Color);
    Border->SetContent(Child);
    return Border;
}
}

void UFreeBodyPartItem::Configure(UFreeBodyCustomization* InScreen, FText InLabel, FGuid InId, FName InSlot)
{
    Screen = InScreen;
    Label = InLabel;
    Id = InId;
    MountName = InSlot;
}

TSharedRef<SWidget> UFreeBodyPartItem::RebuildWidget()
{
    if (!WidgetTree)
    {
        WidgetTree = NewObject<UWidgetTree>(this);
    }
    if (!WidgetTree->RootWidget)
    {
        WidgetTree->RootWidget = Panel(WidgetTree, TextBlock(WidgetTree, Label, MountName.IsNone() ? 15 : 12),
            Id.IsValid() ? FLinearColor(.09f, .23f, .17f) : FLinearColor(.12f, .16f, .20f), 8.f);
        SetVisibility(ESlateVisibility::Visible);
    }
    return Super::RebuildWidget();
}

FReply UFreeBodyPartItem::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Screen && Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        Screen->Select(Id, MountName);
        if (Id.IsValid())
        {
            return UWidgetBlueprintLibrary::DetectDragIfPressed(Event, this, EKeys::LeftMouseButton).NativeReply;
        }
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void UFreeBodyPartItem::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event,
    UDragDropOperation*& Operation)
{
    if (!Id.IsValid())
    {
        return;
    }
    auto* Drag = NewObject<UFreeBodyDrag>(this);
    Drag->PartId = Id;
    Drag->SourceSlot = MountName;
    Drag->Pivot = EDragPivot::MouseDown;
    auto* Visual = CreateWidget<UFreeBodyPartItem>(GetOwningPlayer());
    Visual->Configure(nullptr, Label, {}, {});
    Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
    Drag->DefaultDragVisual = Visual;
    Operation = Drag;
}

bool UFreeBodyPartItem::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    auto* Drag = Cast<UFreeBodyDrag>(Operation);
    return Drag && Screen && !MountName.IsNone() && Screen->DropOn(Drag->PartId, Drag->SourceSlot, MountName);
}

void UFreeBodyCustomization::Configure(UFreeBodyInventory* InBody)
{
    Body = InBody;
    Body->OnChanged.AddUniqueDynamic(this, &UFreeBodyCustomization::Refresh);
    SetIsFocusable(true);
}

TSharedRef<SWidget> UFreeBodyCustomization::RebuildWidget()
{
    if (!WidgetTree)
    {
        WidgetTree = NewObject<UWidgetTree>(this);
    }
    if (!WidgetTree->RootWidget)
    {
        auto* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
        WidgetTree->RootWidget = Panel(WidgetTree, Layout, FLinearColor(.022f, .032f, .040f, .98f), 22.f);

        Layout->AddChildToVerticalBox(TextBlock(WidgetTree, Label(TEXT("V\u00fccut d\u00fczenleme")), 28));
        Layout->AddChildToVerticalBox(TextBlock(WidgetTree,
            Label(TEXT("Par\u00e7ay\u0131 bir ba\u011flant\u0131 noktas\u0131na s\u00fcr\u00fckle. Tak\u0131l\u0131 iki par\u00e7ay\u0131 s\u00fcr\u00fckleyerek de\u011fi\u015ftir.")), 14));
        auto* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* ColumnsSlot = Layout->AddChildToVerticalBox(Columns);
        ColumnsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        ColumnsSlot->SetPadding(FMargin(0, 15, 0, 0));

        auto* Left = WidgetTree->ConstructWidget<UVerticalBox>();
        Left->AddChildToVerticalBox(TextBlock(WidgetTree, Label(TEXT("Envanter")), 19));
        auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
        Left->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Items = WidgetTree->ConstructWidget<UVerticalBox>();
        Scroll->AddChild(Items);
        auto* LeftSize = WidgetTree->ConstructWidget<USizeBox>();
        LeftSize->SetWidthOverride(250);
        LeftSize->SetContent(Panel(WidgetTree, Left, FLinearColor(.043f, .064f, .071f), 12.f));
        Columns->AddChildToHorizontalBox(LeftSize);

        auto* Preview = WidgetTree->ConstructWidget<UOverlay>();
        PreviewImage = WidgetTree->ConstructWidget<UImage>();
        auto* ImageSlot = Preview->AddChildToOverlay(PreviewImage);
        ImageSlot->SetHorizontalAlignment(HAlign_Fill);
        ImageSlot->SetVerticalAlignment(VAlign_Fill);
        PreviewImage->SetVisibility(ESlateVisibility::HitTestInvisible);
        PreviewSlots = WidgetTree->ConstructWidget<UCanvasPanel>();
        auto* OverlaySlot = Preview->AddChildToOverlay(PreviewSlots);
        OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
        OverlaySlot->SetVerticalAlignment(VAlign_Fill);
        PreviewSlots->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        auto* Center = Columns->AddChildToHorizontalBox(Preview);
        Center->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Center->SetPadding(FMargin(14, 0));

        auto* Right = WidgetTree->ConstructWidget<UVerticalBox>();
        Right->AddChildToVerticalBox(TextBlock(WidgetTree, Label(TEXT("Se\u00e7im")), 19));
        Details = TextBlock(WidgetTree, FText::GetEmpty());
        Details->SetAutoWrapText(true);
        Right->AddChildToVerticalBox(Details)->SetPadding(FMargin(0, 8, 0, 12));
        const auto Button = [this, Right](const TCHAR* Caption, void (UFreeBodyCustomization::*Handler)())
        {
            auto* Control = WidgetTree->ConstructWidget<UButton>();
            Control->SetContent(TextBlock(WidgetTree, Label(Caption)));
            Control->OnClicked.__Internal_AddDynamic(this, Handler,
                Handler == &UFreeBodyCustomization::ClickAttach ? FName(TEXT("ClickAttach")) :
                Handler == &UFreeBodyCustomization::ClickRotate ? FName(TEXT("ClickRotate")) :
                Handler == &UFreeBodyCustomization::ClickUnequip ? FName(TEXT("ClickUnequip")) :
                Handler == &UFreeBodyCustomization::ClickDrop ? FName(TEXT("ClickDrop")) : FName(TEXT("ClickClose")));
            Right->AddChildToVerticalBox(Control)->SetPadding(FMargin(0, 3));
        };
        Button(TEXT("Tak / Yer de\u011fi\u015ftir"), &UFreeBodyCustomization::ClickAttach);
        Button(TEXT("15\u00b0 D\u00f6nd\u00fcr"), &UFreeBodyCustomization::ClickRotate);
        Button(TEXT("Envantere \u00c7\u0131kar"), &UFreeBodyCustomization::ClickUnequip);
        Button(TEXT("Yere B\u0131rak"), &UFreeBodyCustomization::ClickDrop);
        Button(TEXT("Kapat  [TAB]"), &UFreeBodyCustomization::ClickClose);
        auto* RightSize = WidgetTree->ConstructWidget<USizeBox>();
        RightSize->SetWidthOverride(250);
        RightSize->SetContent(Panel(WidgetTree, Right, FLinearColor(.043f, .064f, .071f), 12.f));
        Columns->AddChildToHorizontalBox(RightSize);
    }
    MakePreview();
    Refresh();
    return Super::RebuildWidget();
}

void UFreeBodyCustomization::Refresh()
{
    if (!Body || !Items || !PreviewSlots)
    {
        return;
    }
    Items->ClearChildren();
    PreviewSlots->ClearChildren();
    const auto Item = ItemClass.Get() ? ItemClass.Get() : UFreeBodyPartItem::StaticClass();
    const auto Marker = SlotItemClass.Get() ? SlotItemClass.Get() : UFreeBodySlotItem::StaticClass();
    for (const FST_BodyPartData& Part : Body->Inventory)
    {
        auto* Row = CreateWidget<UFreeBodyPartItem>(GetOwningPlayer(), Item);
        Row->Configure(this, Part.Name, Part.Id, NAME_None);
        Items->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
    }
    if (Body->Inventory.IsEmpty())
    {
        Items->AddChildToVerticalBox(TextBlock(WidgetTree, Label(TEXT("Envanter bo\u015f"))));
    }
    for (const UFreeBodySlot* MountName : Body->Slots)
    {
        const FName Name = MountName->Definition.Name;
        auto* Row = CreateWidget<UFreeBodySlotItem>(GetOwningPlayer(), Marker);
        const FString Caption = MountName->Part.Id.IsValid()
            ? FString::Printf(TEXT("%s\n%s"), *Name.ToString(), *MountName->Part.Name.ToString()) : Name.ToString();
        Row->Configure(this, FText::FromString(Caption), MountName->Part.Id, Name);
        auto* Position = PreviewSlots->AddChildToCanvas(Row);
        Position->SetAnchors(FAnchors(MountName->Definition.PreviewPosition.X, MountName->Definition.PreviewPosition.Y));
        Position->SetAlignment(FVector2D(.5, .5));
        Position->SetAutoSize(true);
    }
    UpdateDetails();
    RenderPreview();
}

void UFreeBodyCustomization::PromptPlacement(FGuid Id)
{
    SelectedId = Id;
    SelectedSlot = NAME_None;
    SwapFrom = NAME_None;
    bPromptPlacement = true;
    UpdateDetails();
}

void UFreeBodyCustomization::Select(FGuid Id, FName MountName)
{
    if (bPromptPlacement && !MountName.IsNone())
    {
        const UFreeBodySlot* Target = Body->FindSlot(MountName);
        if (Target && !Target->Part.Id.IsValid() && Body->CanAttach(SelectedId, MountName))
        {
            DropOn(SelectedId, NAME_None, MountName);
            return;
        }
    }

    if (MountName.IsNone())
    {
        SelectedId = Id;
        SwapFrom = NAME_None;
    }
    else
    {
        if (SelectedSlot != MountName && SelectedId.IsValid() && SwapFrom.IsNone() && !Body->FindPart(SelectedId))
        {
            SwapFrom = SelectedSlot;
        }
        else if (!SelectedId.IsValid() || !Body->FindPart(SelectedId))
        {
            SelectedId = Id;
            SwapFrom = NAME_None;
        }
        SelectedSlot = MountName;
    }
    UpdateDetails();
}

bool UFreeBodyCustomization::DropOn(FGuid Id, FName From, FName To)
{
    SelectedId = Id;
    SelectedSlot = To;
    SwapFrom = NAME_None;
    const bool bApplied = From.IsNone() ? Body->AttachPart(Id, To) : Body->SwapSlots(From, To);
    if (bApplied)
    {
        bPromptPlacement = false;
    }
    UpdateDetails();
    return bApplied;
}

void UFreeBodyCustomization::UpdateDetails()
{
    if (!Details || !Body)
    {
        return;
    }
    const UFreeBodySlot* MountName = Body->FindSlot(SelectedSlot);
    const FST_BodyPartData* Part = Body->FindPart(SelectedId);
    if (!Part && MountName && MountName->Part.Id.IsValid())
    {
        Part = &MountName->Part;
    }
    const FVector Abilities = Body->GetAbilityTotals();
    FString Description = FString::Printf(TEXT("%s\n\nToplam: G\u00f6r\u00fc\u015f %.0f  Tutma %.0f  Hareket %.0f"),
        MountName ? *MountName->Definition.Name.ToString() : TEXT("Bir ba\u011flant\u0131 noktas\u0131 se\u00e7"), Abilities.X, Abilities.Y, Abilities.Z);
    if (Part)
    {
        Description += FString::Printf(TEXT("\n\n%s\nT\u00fcr: %s\nG\u00f6r\u00fc\u015f %.0f  Tutma %.0f  Hareket %.0f\nID: %s"),
            *Part->Name.ToString(), *StaticEnum<EFreeBodyPartType>()->GetNameStringByValue(static_cast<int64>(Part->Type)),
            Part->Vision, Part->Grip, Part->Locomotion, *Part->Id.ToString(EGuidFormats::Short));
    }
    if (bPromptPlacement && Body->FindPart(SelectedId))
    {
        Description = FString(TEXT("Nereye takmak istersin? Bo\u015f bir yuvaya t\u0131kla.\n\n")) + Description;
    }
    Details->SetText(FText::FromString(Description));
}

void UFreeBodyCustomization::ClickAttach()
{
    DropOn(SelectedId, SwapFrom, SelectedSlot);
}

void UFreeBodyCustomization::ClickRotate()
{
    Body->RotatePart(SelectedSlot, 15.f);
}

void UFreeBodyCustomization::ClickUnequip()
{
    Body->Unequip(SelectedSlot);
}

void UFreeBodyCustomization::ClickDrop()
{
    Body->DropSlot(SelectedSlot);
}

void UFreeBodyCustomization::ClickClose()
{
    Body->ToggleScreen();
}

FReply UFreeBodyCustomization::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Tab || Event.GetKey() == EKeys::Escape)
    {
        ClickClose();
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}

void UFreeBodyCustomization::MakePreview()
{
    if (PreviewActor || !Body || !PreviewImage || !GetWorld())
    {
        return;
    }
    PreviewActor = GetWorld()->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(PreviewActor);
    PreviewActor->SetRootComponent(Root);
    Root->RegisterComponent();
    PreviewActor->SetActorLocation(FVector(0, 0, 3600));
    Capture = NewObject<USceneCaptureComponent2D>(PreviewActor);
    Capture->SetupAttachment(Root);
    Capture->RegisterComponent();
    Capture->SetRelativeLocation(FVector(247, 140, 62));
    Capture->SetRelativeRotation((FVector(0, 0, 4) - Capture->GetRelativeLocation()).Rotation());
    Capture->FOVAngle = 36.f;
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetSkyLighting(true);
    Texture = NewObject<UTextureRenderTarget2D>(this);
    Texture->InitCustomFormat(640, 640, PF_B8G8R8A8, false);
    Texture->ClearColor = FLinearColor(.035f, .067f, .075f);
    Capture->TextureTarget = Texture;
    FSlateBrush Brush;
    Brush.SetResourceObject(Texture);
    PreviewImage->SetBrush(Brush);
}

void UFreeBodyCustomization::RenderPreview()
{
    if (!Capture || !PreviewActor)
    {
        return;
    }
    for (UStaticMeshComponent* Part : PreviewParts)
    {
        Part->DestroyComponent();
    }
    PreviewParts.Reset();
    Capture->ClearShowOnlyComponents();
    const auto Add = [this](UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Transform)
    {
        if (!Mesh)
        {
            return;
        }
        auto* Part = NewObject<UStaticMeshComponent>(PreviewActor);
        Part->SetupAttachment(PreviewActor->GetRootComponent());
        Part->SetStaticMesh(Mesh);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetRelativeTransform(Transform);
        if (Material)
        {
            Part->SetMaterial(0, Material);
        }
        Part->RegisterComponent();
        Capture->ShowOnlyComponent(Part);
        PreviewParts.Add(Part);
    };
    const UBodyPartManager* Manager = Body->GetBodyManager();
    Add(Manager->Torso.Mesh, nullptr, Manager->Torso.RelativeTransform);
    for (const UFreeBodySlot* MountName : Body->Slots)
    {
        if (!MountName->Display)
        {
            continue;
        }
        const FTransform Pose = MountName->DisplayTransform() * MountName->Definition.Anchor;
        Add(MountName->Part.Mesh, MountName->Part.Material, Pose);
        if (MountName->Part.Type == EFreeBodyPartType::Head)
        {
            Add(Manager->Eyes.Mesh, nullptr, Pose);
        }
    }
    Capture->CaptureScene();
}

void UFreeBodyCustomization::NativeDestruct()
{
    if (Body)
    {
        Body->OnChanged.RemoveDynamic(this, &UFreeBodyCustomization::Refresh);
    }
    if (PreviewActor)
    {
        PreviewActor->Destroy();
    }
    Super::NativeDestruct();
}


