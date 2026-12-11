// Fill out your copyright notice in the Description page of Project Settings.

#include "WBP_Dispatcher.h"
#include "WBP_ButtonWithText.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/CoreStyle.h"

UWBP_Dispatcher::UWBP_Dispatcher(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    StaticSeedParameter = TEXT("Seed");
    PortraitSize = FVector2D(320.0f, 320.0f);
    TextWidth = 640.0f;
    PanelPadding = 24.0f;
    BackdropColour = FLinearColor(0.0f, 0.0f, 0.0f, 0.6f);
    PanelColour = FLinearColor(0.02f, 0.03f, 0.04f, 0.92f);
    TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 26);
    TitleColour = FLinearColor(0.95f, 0.75f, 0.3f);
    BodyFont = FCoreStyle::GetDefaultFontStyle("Regular", 18);
    BodyColour = FLinearColor(0.9f, 0.9f, 0.9f);
    ButtonFont = FCoreStyle::GetDefaultFontStyle("Bold", 20);
    ButtonColour = FLinearColor::White;
    ContinuePrompt = NSLOCTEXT("Dispatcher", "Continue", "On it");
    SkipPrompt = NSLOCTEXT("Dispatcher", "Skip", "Skip");
    BodyFormat = NSLOCTEXT("Dispatcher", "Body", "{Briefing}\n\n{Orders}");
    LettersPerSecond = 60.0f;
    PortraitOpacity = FFloatInterval(0.75f, 1.0f);
    DropoutPortraitOpacity = 0.15f;
    FlickerInterval = FFloatInterval(0.03f, 0.12f);
    DropoutChance = 0.06f;
    DropoutTime = FFloatInterval(0.05f, 0.25f);
    StaticOpacity = 0.25f;
    DropoutStaticOpacity = 0.9f;
    DropoutShake = 6.0f;
}

void UWBP_Dispatcher::ShowCall(const FText& Title, const FText& Briefing, const FText& Orders)
{
    FFormatNamedArguments Args;
    Args.Add(TEXT("Briefing"), Briefing);
    Args.Add(TEXT("Orders"), Orders);
    FullBody = FText::Format(BodyFormat, Args).ToString().TrimStartAndEnd();
    CallTitle = Title;
    Typed = 0.0f;
}

TSharedRef<SWidget> UWBP_Dispatcher::RebuildWidget()
{
    // A dimmed screen, and on it a panel with the portrait's screen on the left and the call on the right.
    // Built once per call, over any layout the Blueprint compiled with, so it always uses the current settings.
    if (WidgetTree && !bLayoutBuilt)
    {
        bLayoutBuilt = true;
        UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
        WidgetTree->RootWidget = Root;

        UImage* Backdrop = WidgetTree->ConstructWidget<UImage>();
        Backdrop->SetColorAndOpacity(BackdropColour);
        UOverlaySlot* BackdropSlot = Root->AddChildToOverlay(Backdrop);
        BackdropSlot->SetHorizontalAlignment(HAlign_Fill);
        BackdropSlot->SetVerticalAlignment(VAlign_Fill);

        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
        Panel->SetBrushColor(PanelColour);
        Panel->SetPadding(FMargin(PanelPadding));
        UOverlaySlot* PanelSlot = Root->AddChildToOverlay(Panel);
        PanelSlot->SetHorizontalAlignment(HAlign_Center);
        PanelSlot->SetVerticalAlignment(VAlign_Center);

        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        Panel->SetContent(Row);

        USizeBox* Screen = WidgetTree->ConstructWidget<USizeBox>();
        Screen->SetWidthOverride(PortraitSize.X);
        Screen->SetHeightOverride(PortraitSize.Y);
        Row->AddChildToHorizontalBox(Screen)->SetVerticalAlignment(VAlign_Top);

        UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>();
        Screen->SetContent(Layers);
        Portrait = WidgetTree->ConstructWidget<UImage>();
        if (PortraitTexture)
        {
            Portrait->SetBrushFromTexture(PortraitTexture);
        }
        Static = WidgetTree->ConstructWidget<UImage>();
        for (UImage* Layer : { Portrait.Get(), Static.Get() })
        {
            UOverlaySlot* LayerSlot = Layers->AddChildToOverlay(Layer);
            LayerSlot->SetHorizontalAlignment(HAlign_Fill);
            LayerSlot->SetVerticalAlignment(VAlign_Fill);
        }

        USizeBox* TextArea = WidgetTree->ConstructWidget<USizeBox>();
        TextArea->SetWidthOverride(TextWidth);
        Row->AddChildToHorizontalBox(TextArea)->SetPadding(FMargin(PanelPadding, 0.0f, 0.0f, 0.0f));

        UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
        TextArea->SetContent(Column);

        TitleText = WidgetTree->ConstructWidget<UTextBlock>();
        TitleText->SetFont(TitleFont);
        TitleText->SetColorAndOpacity(TitleColour);
        TitleText->SetAutoWrapText(true);
        Column->AddChildToVerticalBox(TitleText);

        BodyText = WidgetTree->ConstructWidget<UTextBlock>();
        BodyText->SetFont(BodyFont);
        BodyText->SetColorAndOpacity(BodyColour);
        BodyText->SetAutoWrapText(true);
        UVerticalBoxSlot* BodySlot = Column->AddChildToVerticalBox(BodyText);
        BodySlot->SetPadding(FMargin(0.0f, PanelPadding * 0.5f));
        BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

        if (ButtonClass)
        {
            ContinueButton = WidgetTree->ConstructWidget<UWBP_ButtonWithText>(ButtonClass);
            ContinueButton->Info = SkipPrompt;
            ContinueButton->InfoFont = ButtonFont;
            ContinueButton->InfoColor = FSlateColor(ButtonColour);
            Column->AddChildToVerticalBox(ContinueButton)->SetHorizontalAlignment(HAlign_Right);
        }
    }
    return Super::RebuildWidget();
}

void UWBP_Dispatcher::NativeConstruct()
{
    Super::NativeConstruct();

    // The game mode gives this widget keyboard focus, which needs it to be focusable
    SetIsFocusable(true);
    Stream.GenerateNewSeed();

    if (TitleText)
    {
        TitleText->SetText(CallTitle);
    }
    if (BodyText)
    {
        BodyText->SetText(FText::GetEmpty());
    }
    if (Static)
    {
        StaticInstance = StaticMaterial ? UMaterialInstanceDynamic::Create(StaticMaterial, this) : nullptr;
        Static->SetBrushFromMaterial(StaticInstance);
        Static->SetVisibility(StaticInstance ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (ContinueButton)
    {
        ContinueButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_Dispatcher::HandleContinue);
        ContinueButton->FocusInnerButton();
    }
}

void UWBP_Dispatcher::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // The call types itself out
    if (BodyText && Typed < FullBody.Len())
    {
        Typed = LettersPerSecond > 0.0f ? FMath::Min(Typed + LettersPerSecond * InDeltaTime, static_cast<float>(FullBody.Len())) : FullBody.Len();
        BodyText->SetText(FText::FromString(FullBody.Left(FMath::FloorToInt(Typed))));
        if (Typed >= FullBody.Len() && ContinueButton)
        {
            ContinueButton->SetInfo(ContinuePrompt);
        }
    }

    // A weak signal: the picture flickers, and now and then drops out into static
    DropoutLeft -= InDeltaTime;
    NextFlicker -= InDeltaTime;
    if (NextFlicker > 0.0f)
    {
        return;
    }
    NextFlicker = Stream.FRandRange(FlickerInterval.Min, FlickerInterval.Max);
    if (DropoutLeft <= 0.0f && Stream.FRand() < DropoutChance)
    {
        DropoutLeft = Stream.FRandRange(DropoutTime.Min, DropoutTime.Max);
    }
    const bool bDropout = DropoutLeft > 0.0f;
    if (Portrait)
    {
        Portrait->SetOpacity(bDropout ? DropoutPortraitOpacity : Stream.FRandRange(PortraitOpacity.Min, PortraitOpacity.Max));
        Portrait->SetRenderTranslation(FVector2D(bDropout ? Stream.FRandRange(-DropoutShake, DropoutShake) : 0.0f, 0.0f));
    }
    if (Static)
    {
        Static->SetOpacity(bDropout ? DropoutStaticOpacity : StaticOpacity);
    }
    if (StaticInstance)
    {
        StaticInstance->SetScalarParameterValue(StaticSeedParameter, Stream.FRandRange(0.0f, 1000.0f));
    }
}

void UWBP_Dispatcher::HandleContinue()
{
    // The first press finishes the typing, the next closes the call
    if (Typed < FullBody.Len())
    {
        Typed = FullBody.Len();
        if (BodyText)
        {
            BodyText->SetText(FText::FromString(FullBody));
        }
        if (ContinueButton)
        {
            ContinueButton->SetInfo(ContinuePrompt);
        }
        return;
    }
    RemoveFromParent();
    OnClosed.Broadcast();
}
