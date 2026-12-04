// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WBP_MissionEntry.generated.h"

class UButton;
class UTextBlock;
class UImage;
class UMissionDefinition;

// Fires when the player clicks this mission. The list decides what to do with it.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMissionEntryClicked, UMissionDefinition*, Mission);

// One row in the mission list. Shows a Mission data asset's name, briefing and icon.
UCLASS()
class RAVENWATCH_API UWBP_MissionEntry : public UUserWidget
{
    GENERATED_BODY()

public:
    // Fills the row from this mission. Call it right after creating the widget.
    UFUNCTION(BlueprintCallable, Category = Mission)
    void SetMission(UMissionDefinition* InMission);

    UFUNCTION(BlueprintPure, Category = Mission)
    UMissionDefinition* GetMission() const { return Mission; }

    // Puts keyboard and gamepad focus on this row
    void FocusEntry();

    UPROPERTY(BlueprintAssignable, Category = Mission)
    FMissionEntryClicked OnMissionClicked;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // The whole row is one button. Name it exactly "EntryButton" in the Widget Designer.
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> EntryButton;

    // Shows the mission's Display Name. Name it exactly "NameText".
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> NameText;

    // Shows the mission type, with every chained mission's type after it. Name it exactly "TypeText". Can be left out.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> TypeText;

    // Goes between mission types on the type line when missions are chained
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Mission)
    FText ChainSeparator = FText::FromString(TEXT(" \u2192 "));

    // Shows the mission's Description. Leave it out for a name-only row.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> DescriptionText;

    // Shows the mission's Icon. Hidden when the mission has none.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> IconImage;

private:
    UFUNCTION()
    void HandleClicked();

    // Every mission type this mission plays, in chain order, joined by Chain Separator
    FText BuildTypeText() const;

    // The mission this row shows
    UPROPERTY(Transient)
    TObjectPtr<UMissionDefinition> Mission;
};