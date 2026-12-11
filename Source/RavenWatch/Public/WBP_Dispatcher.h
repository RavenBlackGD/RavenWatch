// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "WBP_Dispatcher.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UWBP_ButtonWithText;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDispatcherClosed);

// The Raven Watch dispatcher's call at the start of a mission: what happened to the city, and what to do about it.
// The layout is built in code from the settings below, so the widget Blueprint only sets class defaults.
UCLASS()
class RAVENWATCH_API UWBP_Dispatcher : public UUserWidget
{
    GENERATED_BODY()

public:
    UWBP_Dispatcher(const FObjectInitializer& ObjectInitializer);

    // Fills in the call. The body types itself out once it's on screen.
    void ShowCall(const FText& Title, const FText& Briefing, const FText& Orders);

    // Fires once, when the player closes the call
    UPROPERTY(BlueprintAssignable, Category = Dispatcher)
    FDispatcherClosed OnClosed;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // The dispatcher, on the screen to the left
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    TObjectPtr<UTexture2D> PortraitTexture;

    // Laid over the portrait for the static. Empty shows no static.
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    TObjectPtr<UMaterialInterface> StaticMaterial;

    // Scalar parameter on Static Material changed on every flicker, so the noise jumps
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FName StaticSeedParameter;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FVector2D PortraitSize;

    // Width of the text beside the portrait. The body wraps inside it.
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look", meta = (ClampMin = "0.0"))
    float TextWidth;

    // Space inside the panel and between the portrait and the text
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look", meta = (ClampMin = "0.0"))
    float PanelPadding;

    // Laid over the whole screen behind the panel
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FLinearColor BackdropColour;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FLinearColor PanelColour;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FSlateFontInfo TitleFont;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FLinearColor TitleColour;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FSlateFontInfo BodyFont;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FLinearColor BodyColour;

    // The button that closes the call, like WBP_ButtonWithText
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    TSubclassOf<UWBP_ButtonWithText> ButtonClass;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FSlateFontInfo ButtonFont;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Look")
    FLinearColor ButtonColour;

    UPROPERTY(EditAnywhere, Category = "Dispatcher|Text")
    FText ContinuePrompt;

    // Shown on the button while the call is still typing
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Text")
    FText SkipPrompt;

    // How the briefing and orders are joined in the body. {Briefing} is what happened, {Orders} what to do.
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Text", meta = (MultiLine = true))
    FText BodyFormat;

    // Letters typed each second. 0 shows the whole call at once.
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Text", meta = (ClampMin = "0.0"))
    float LettersPerSecond;

    // How bright the portrait flickers between on a good signal
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal")
    FFloatInterval PortraitOpacity;

    // How bright the portrait is while the signal drops out
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DropoutPortraitOpacity;

    // Seconds between flickers
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal")
    FFloatInterval FlickerInterval;

    // Chance on each flicker that the signal drops out
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DropoutChance;

    // How long a dropout lasts, in seconds
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal")
    FFloatInterval DropoutTime;

    // How strong the static is on a good signal
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float StaticOpacity;

    // How strong the static is while the signal drops out
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DropoutStaticOpacity;

    // How far in pixels the picture jumps sideways while the signal drops out
    UPROPERTY(EditAnywhere, Category = "Dispatcher|Signal", meta = (ClampMin = "0.0"))
    float DropoutShake;

private:
    UFUNCTION()
    void HandleContinue();

    UPROPERTY()
    TObjectPtr<UImage> Portrait;

    UPROPERTY()
    TObjectPtr<UImage> Static;

    UPROPERTY()
    TObjectPtr<UTextBlock> TitleText;

    UPROPERTY()
    TObjectPtr<UTextBlock> BodyText;

    UPROPERTY()
    TObjectPtr<UWBP_ButtonWithText> ContinueButton;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> StaticInstance;

    bool bLayoutBuilt = false;
    FText CallTitle;
    FString FullBody;
    float Typed = 0.0f;
    float NextFlicker = 0.0f;
    float DropoutLeft = 0.0f;
    FRandomStream Stream;
};
