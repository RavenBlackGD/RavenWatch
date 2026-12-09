// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AttributeEffectDefinitions.h"
#include "AttributeEffectTypes.h"
#include "ToolUpgradeTreeComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_ThreeParams(
	FOnUpgradeNodeStateChanged,
	FName NodeID,
	bool bIsUnlocked,
	bool bIsActive);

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
    FName UpgradeID;
	FName UpgradeName;
	FText UpgradeDescription;
	TObjectPtr<UTexture2D> UpgradeIcon = nullptr;

	EToolUpgradeType UpgradeType = EToolUpgradeType::Minor;
	EToolUpgradeGroup UpgradeGroup = EToolUpgradeGroup::None;

	int32 UpgradeCost = 0;
 TArray<FName> ParentUpgradeIDs;
	TArray<FName> IncompatibleUpgradeIDs;
	TArray<FAttributeModifier> UpgradeModifiers;

	bool bIsToggleable = false;
};

USTRUCT(BlueprintType)
struct FToolUpgradeState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FName UpgradeID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsUnlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsActive = false;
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
    FName UpgradeID;

	// Upgrade Tree Relationships to draw the tree in the UI and to determine if an upgrade can be unlocked
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tool Upgrade Node")
 TArray<FName> ParentUpgradeIDs;

	// Incompatible Upgrades, used to determine if an upgrade can be activated
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Node")
   TArray<FName> IncompatibleUpgradeIDs;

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
		, bIsToggleable(IsToggleable)
		, UpgradeModifiers(InUpgradeModifiers)
	{
		if (bIsToggleable)
		{
			bCanBeToggled = true;
		}
	}

	// Add a parent upgrade ID to the node
    void AddParentUpgrade(FName ParentUpgradeID)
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

class UTexture2D;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RAVENWATCH_API UToolUpgradeTreeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UToolUpgradeTreeComponent();
	
	// Returns the array of upgrade nodes in the upgrade tree
	const TArray<FToolUpgradeNode>& GetUpgradeNodes() const;

	// Returns a pointer to the upgrade node with the specified UpgradeID, or nullptr if not found
  FToolUpgradeNode* GetUpgradeNode(FName UpgradeID);
	const FToolUpgradeNode* GetUpgradeNode(FName UpgradeID) const;

	// State checking functions for upgrades, used to determine if an upgrade can be unlocked, activated, or deactivated
   bool CanUnlockUpgrade(FName UpgradeID) const;
	bool CanActivateUpgrade(FName UpgradeID) const;
	bool CanDeactivateUpgrade(FName UpgradeID) const;

	// State changing functions for upgrades, used to unlock, activate, or deactivate an upgrade
    bool UnlockUpgrade(FName UpgradeID);
	bool ActivateUpgrade(FName UpgradeID);
	bool DeactivateUpgrade(FName UpgradeID);
	bool ToggleUpgrade(FName UpgradeID);

	// State checking functions for upgrades, used to determine if an upgrade is unlocked or active, or if it is blocked by an active incompatible upgrade
  bool IsUpgradeUnlocked(FName UpgradeID) const;
	bool IsUpgradeActive(FName UpgradeID) const;
	bool IsBlockedByActiveIncompatibleUpgrade(FName UpgradeID) const;
	bool IsUpgradeGroupAvailable(FName UpgradeID) const;

	// Functions to add relationships between upgrades, used to build the upgrade tree and set up parent-child relationships and incompatible upgrades
	bool AddParentRelationship(
       FName ChildUpgradeID,
		FName ParentUpgradeID);
	bool AddIncompatibleRelationship(
        FName UpgradeID,
		FName IncompatibleUpgradeID);

	// Function to create a new upgrade node in the upgrade tree
	bool CreateUpgradeNode(
		const FToolUpgradeNodeConstructorData& NodeData);

	// Function to clear the upgrade tree and reset the state of all upgrades
	void ClearUpgradeTree();
	void ResetUpgradeState();

	// Function to validate the upgrade tree, checking for cycles, missing parent nodes, and other issues
	bool ValidateUpgradeTree(
		TArray<FText>& OutErrors) const;

	FOnUpgradeNodeStateChanged OnUpgradeNodeStateChanged;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	// Upgrade Tree Node Array
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tool Upgrade Tree")
	TArray<FToolUpgradeNode> UpgradeTreeNodes;

private:
	void RefreshToggleAvailability();

};
