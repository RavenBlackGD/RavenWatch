// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AttributeEffectDefinitions.h"
#include "AttributeEffectTypes.h"
#include "ToolUpgradeTreeComponent.generated.h"

UENUM(BlueprintType)
enum class EToolUpgradeType : uint8
{
	Minor,
	Major,
	Capstone
};

UENUM(BlueprintType)
enum class EToolUpgradeGroup : uint8
{
	None,
	AbilityOneCapstone,
	AbilityTwoCapstone
};

struct FToolUpgradeNodeConstructorData
{
	FName UpgradeName;
	FText UpgradeDescription;
	TObjectPtr<UTexture2D> UpgradeIcon = nullptr;
	FGuid UpgradeID;
	EToolUpgradeType UpgradeType = EToolUpgradeType::Minor;
	EToolUpgradeGroup UpgradeGroup = EToolUpgradeGroup::None;
	int32 UpgradeCost = 0;
	TArray<FAttributeModifier> UpgradeModifiers;
	bool bIsToggleable = false;
	FToolUpgradeNodeConstructorData()
		: UpgradeName(NAME_None)
		, UpgradeDescription(FText::GetEmpty())
		, UpgradeIcon(nullptr)
		, UpgradeID(FGuid::NewGuid())
		, UpgradeType(EToolUpgradeType::Minor)
		, UpgradeCost(0)
		, bIsToggleable(false)
	{
	}
};

USTRUCT(BlueprintType)
struct FToolUpgradeNode
{
	GENERATED_BODY()

	// Upgrade Node Data for UI
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	FName UpgradeName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	FText UpgradeDescription;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	TObjectPtr<UTexture2D> UpgradeIcon = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	FGuid UpgradeID;

	// Upgrade Tree Relationships to draw the tree in the UI and to determine if an upgrade can be unlocked
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tool Upgrade Node")
	TArray<FGuid> ParentUpgradeIDs;

	// Incompatible Upgrades, used to determine if an upgrade can be activated
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	TArray<FGuid> IncompatibleUpgradeIDs;

	// Upgrade type enum used to determine frame style in UI and to determine if the upgrade is a capstone upgrade
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	EToolUpgradeType UpgradeType = EToolUpgradeType::Minor;

	// Upgrade group enum used to determine if the upgrade is a capstone upgrade for a specific ability
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	EToolUpgradeGroup UpgradeGroup = EToolUpgradeGroup::None;

	// Unlock state and cost of the upgrade, used to determine if the upgrade can be unlocked
	// and to display the cost in the UI and consume the cost when the upgrade is unlocked
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	bool bIsUnlocked = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	int32 UpgradeCost = 0;

	// Active state of the upgrade, used to determine if the upgrade is currently active and to display 
	// the active state in the UI for upgrades that can be toggled on and off
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	bool bIsActive = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	bool bCanBeToggled = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	bool bIsToggleable = false;

	// Upgrade effect data, used to apply the upgrade effects to player attributes or tool attributes when the upgrade is unlocked
	// The effect data is applied to the player or tool attributes when the upgrade is unlocked, 
	// and is removed when the tool is unequipped or the player dies, and is reapplied when the tool is re-equipped or the player respawns
	// This is for specifically upgrades that modify attributes. All upgrades may have modifiers but for upgrades that 
	// change, add to, or modifiy an ability's functionality, the upgrade should be handled in the tool's code and not through attribute modifiers.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
	TArray<FAttributeModifier> UpgradeModifiers;

	// Default constructor
	FToolUpgradeNode()
		: UpgradeName(NAME_None)
		, UpgradeDescription(FText::GetEmpty())
		, UpgradeIcon(nullptr)
		, UpgradeType(EToolUpgradeType::Minor)
		, UpgradeCost(0)
		, bCanBeToggled(false)
	{
	}

	// Constructor with parameters
	FToolUpgradeNode(FName InUpgradeName, FText InUpgradeDescription, TObjectPtr<UTexture2D> InUpgradeIcon, EToolUpgradeType InUpgradeType, int32 InUpgradeCost, TArray<FAttributeModifier> InUpgradeModifiers, bool IsToggleable)
		: UpgradeName(InUpgradeName)
		, UpgradeDescription(InUpgradeDescription)
		, UpgradeIcon(InUpgradeIcon)
		, UpgradeType(InUpgradeType)
		, UpgradeCost(InUpgradeCost)
		, UpgradeModifiers(InUpgradeModifiers)
		, bIsToggleable(IsToggleable)
	{
		if (bIsToggleable)
		{
			bCanBeToggled = true;
		}
	}

	// Add a parent upgrade ID to the node
	void AddParentUpgrade(FGuid ParentUpgradeID)
	{
		if (!ParentUpgradeIDs.Contains(ParentUpgradeID))
		{
			ParentUpgradeIDs.Add(ParentUpgradeID);
		}
	}

	// Build an effect from the upgrade modifiers to apply to the player or tool attributes using provided UAttributeEffectDefinitions object.
	// Returns true if the effect was built successfully, false otherwise.
	bool BuildUpgradeEffect(UAttributeEffectDefinitions& OutEffect) const
	{
		if (!bIsUnlocked)
		{
			return false;
		}

		if (UpgradeModifiers.Num() == 0)
		{
			return false;
		}

		OutEffect.DurationPolicy = EEffectDurationPolicy::Infinite;
		OutEffect.Modifiers = UpgradeModifiers;

		return true;
	}

	// Function to toggle the active state of the upgrade node
	bool ToggleActive()
	{
		if (!bIsToggleable || !bCanBeToggled)
		{
			return false;
		}

		bIsActive = !bIsActive;
		return true;
	}

	// Function to check if the upgrade node is active
	bool IsActive() const
	{
		return bIsActive;
	}

	bool IsToggleableUpgrade() const
	{
		return bIsToggleable;
	}

};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RAVENWATCH_API UToolUpgradeTreeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UToolUpgradeTreeComponent();

	// Get an upgrade node by ID, returns nullptr if not found
	FToolUpgradeNode* GetUpgradeNode(FGuid UpgradeID);

	// Unlock an upgrade node by ID, returns true if successful, false if not found or cannot be unlocked
	bool UnlockUpgrade(FGuid UpgradeID);

	// Check if an upgrade can be toggled by ID, returns true if can be toggled, false if not found or cannot be toggled
	bool CanToggleUpgrade(FGuid UpgradeID);

	// Check if an upgrede can be activated by ID, returns true if can be activated, false if not found or cannot be activated
	bool CanActivateUpgrade(FGuid UpgradeID) const;

	// Check if an upgrade is blocked by any of its stored incompatible upgrades being active, returns true if blocked, false if not found or not blocked
	bool IsBlockedByActiveIncompatibleUpgrade(FGuid UpgradeID) const;

	// Toggle an upgrade node by ID, returns true if successful, false if not found or cannot be toggled
	bool ToggleUpgrade(FGuid UpgradeID);

	// Check if an upgrade node is active by ID, returns true if active, false if not found or not active
	bool IsUpgradeActive(FGuid UpgradeID);

	// Create an upgrade node and add to the upgrade tree. Built from provided parameters
	void CreateUpgradeNode(FGuid UpgradeID, FName UpgradeName, FText UpgradeDescription, TObjectPtr<UTexture2D> UpgradeIcon, EToolUpgradeType UpgradeType, int32 UpgradeCost, TArray<FAttributeModifier> UpgradeModifiers, bool bIsToggleable);

	// Create an upgrade node and add to the upgrade tree. Built from ToolUpgradeNodeConstructorData struct
	void CreateUpgradeNode(const FToolUpgradeNodeConstructorData& NodeData);
	
	// Create an upgrade node as a child of another upgrade node
	void CreateUpgradeNodeAsChild(FGuid UpgradeID, FName UpgradeName, FText UpgradeDescription, TObjectPtr<UTexture2D> UpgradeIcon, EToolUpgradeType UpgradeType, int32 UpgradeCost, TArray<FAttributeModifier> UpgradeModifiers, bool bIsToggleable, FGuid ParentUpgradeID);

	// Create an upgrade node as a child of another upgrade node. Built from ToolUpgradeNodeConstructorData struct
	void CreateUpgradeNodeAsChild(const FToolUpgradeNodeConstructorData& NodeData, FGuid ParentUpgradeID);

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	// Upgrade Tree Node Array
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Tree")
	TArray<FToolUpgradeNode> UpgradeTreeNodes;


};
