// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Tools/ToolUpgradeTreeComponent.h"
#include "WBP_SkillTreeNodes.generated.h"

class UButton;
class UImage;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FOnSkillTreeNodeClicked,
	FName,
	SkillID);

UCLASS(BlueprintType, Blueprintable)
class RAVENWATCH_API UWBP_SkillTreeNodes : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintCallable, Category = "Skill Tree Node")
	void InitializeNode(
		FName InSkillID,
		UTexture2D* InUpgradeIcon,
		EToolUpgradeType InUpgradeType,
		bool bInUnlocked,
		bool bInToggleable,
		bool bInActive);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree Node")
	void SetNodeState(bool bInUnlocked, bool bInActive);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree Node")
	void SetSelected(bool bInSelected);

	UPROPERTY(BlueprintAssignable, Category = "Skill Tree Node")
	FOnSkillTreeNodeClicked OnSkillTreeNodeClicked;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> MinorTierBorderTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> MinorTierHighlightTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> MajorTierBorderTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> MajorTierHighlightTexture = nullptr;	

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> CapstoneTierBorderTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals")
	TObjectPtr<UTexture2D> CapstoneTierHighlightTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals", meta = (ClampMin = "0.1"))
	float MinorNodeScale = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals", meta = (ClampMin = "0.1"))
	float MajorNodeScale = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill Tree Node|Visuals", meta = (ClampMin = "0.1"))
	float CapstoneNodeScale = 0.85f;

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> NodeButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> TierBorderImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> UpgradeIconImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> SelectionHighlightImage;

private:
	FName SkillID = NAME_None;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> UpgradeIcon = nullptr;

	EToolUpgradeType UpgradeType = EToolUpgradeType::Minor;
	bool bIsUnlocked = false;
	bool bIsToggleable = false;
	bool bIsActive = false;
	bool bIsSelected = false;

	FLinearColor SelectionHighlightBaseTint = FLinearColor::White;
	bool bHasCachedSelectionHighlightTint = false;

	void RefreshVisuals();

	UFUNCTION()
	void HandleNodeButtonClicked();
};