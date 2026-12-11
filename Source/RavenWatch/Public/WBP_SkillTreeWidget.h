// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "WBP_SkillTreeWidget.generated.h"


class UWBP_ButtonWithText;
class UCanvasPanel;
class UImage;
class UTextBlock;
class APlayerToolBase;
class UAttributeSetBase;

USTRUCT(BlueprintType)
struct FRavenSkillNodeData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill")
	FName SkillID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill")
   int32 GoldCost = 1;

	// Angle in degrees around the radial center (0 = right, -90 = up)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	float AngleDegrees = 0.f;

	// Distance in widget units from the center hub
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	float Radius = 150.f;

	// Soft texture reference for the node icon
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UTexture2D> IconTexture;

	// Prerequisite skill IDs (empty = connected to center hub)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Graph")
	TArray<FName> PrerequisiteSkillIDs;
};

USTRUCT()
struct FRavenSpawnedSkillNode
{
	GENERATED_BODY()

	UPROPERTY()
	FRavenSkillNodeData Data;

	UPROPERTY()
	TObjectPtr<UUserWidget> Widget = nullptr;

	FVector2D LocalCenterOffset = FVector2D::ZeroVector;
	bool bUnlocked = false;
	bool bIsActive = false;
};

/**
 *
 */
UCLASS()
class RAVENWATCH_API UWBP_SkillTreeWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWBP_ButtonWithText> ResumeButton;

	// Bind a CanvasPanel named "NodeCanvas" in your Widget Blueprint
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> NodeCanvas;

	// center hub Image 
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> HubIconImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> SelectedSkillIconImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedSkillNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedSkillDescriptionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedSkillCostText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GoldBalanceText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedToolNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWBP_ButtonWithText> UnlockButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWBP_ButtonWithText> ToggleButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWBP_ButtonWithText> ToolOneButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWBP_ButtonWithText> ToolTwoButton;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill Tree")
	TObjectPtr<UDataTable> SkillDataTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill Tree")
	TSubclassOf<UUserWidget> SkillNodeWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill Tree")
	TSoftObjectPtr<UTexture2D> HubIconTexture;

	UPROPERTY(BlueprintReadOnly, Category = "Skill Tree")
	int32 AvailableSP = 5;

	UPROPERTY(EditAnywhere, Category = "Connector Lines")
	FLinearColor LockedLineColor = FLinearColor(0.25f, 0.45f, 0.75f, 0.65f);

	UPROPERTY(EditAnywhere, Category = "Connector Lines")
	FLinearColor UnlockedLineColor = FLinearColor(0.45f, 0.85f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Connector Lines")
	float LineThickness = 2.5f;

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void RebuildTree();

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	bool TryUnlockSkill(FName SkillID);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	bool TryToggleSkill(FName SkillID);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void ResetTree(int32 RefundedSP = 5);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void ApplyToolSkillTree(UDataTable* NewSkillDataTable, TSoftObjectPtr<UTexture2D> NewHubIcon);

	// Reads DataTable & HubIcon from the equipped tool
	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void OpenForEquippedTool(UObject* EquippedTool);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void SelectSkill(FName SkillID);

	UFUNCTION(BlueprintCallable, Category = "Skill Tree")
	void OpenEquippedToolSlot(int32 ToolSlotIndex);

	// Implement in Blueprint to apply IconTexture, name, cost, and unlocked state to each spawned node
	UFUNCTION(BlueprintImplementableEvent, Category = "Skill Tree")
	void OnSkillNodeInitialized(UUserWidget* NodeWidget, const FRavenSkillNodeData& NodeData, bool bIsUnlocked);

	UFUNCTION(BlueprintImplementableEvent, Category = "Skill Tree")
	void OnSkillNodeStateChanged(UUserWidget* NodeWidget, FName SkillID, bool bIsUnlocked);

	UFUNCTION(BlueprintImplementableEvent, Category = "Skill Tree")
	void OnSkillNodeActivationChanged(UUserWidget* NodeWidget, FName SkillID, bool bIsActive);

	UFUNCTION(BlueprintImplementableEvent, Category = "Skill Tree")
	void OnSkillNodeSelectionChanged(UUserWidget* NodeWidget, FName SkillID, bool bIsSelected);

protected:
	void RefreshHubIcon();
	void RefreshInfoPanel();
	void RefreshGoldBalance();

private:
	UPROPERTY()
	TMap<FName, FRavenSpawnedSkillNode> SpawnedNodes;

	// Connector line images spawned inside NodeCanvas
	UPROPERTY()
	TArray<TObjectPtr<UImage>> LineImages;

	TWeakObjectPtr<APlayerToolBase> CurrentTool;
	FName SelectedSkillID = NAME_None;

	FVector2D PolarToCartesian(float Radius, float AngleDegrees) const;
	bool ArePrerequisitesMet(const FRavenSkillNodeData& Data) const;
	void RefreshLines();

	UFUNCTION()
	void OnResumeClicked();

	UFUNCTION()
	void OnUnlockButtonClicked();

	UFUNCTION()
	void OnToggleButtonClicked();

	UFUNCTION()
	void OnToolOneButtonClicked();

	UFUNCTION()
	void OnToolTwoButtonClicked();

	UFUNCTION()
	void HandleAttributeChanged(
		UAttributeSetBase* ChangedSet,
		FName AttributeName,
		float OldValue,
		float NewValue);
};