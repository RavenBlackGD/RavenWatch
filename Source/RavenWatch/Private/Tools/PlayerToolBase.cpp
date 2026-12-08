// Fill out your copyright notice in the Description page of Project Settings.


#include "Tools/PlayerToolBase.h"

// Sets default values
APlayerToolBase::APlayerToolBase()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;

	UpgradeTreeComponent =
		CreateDefaultSubobject<UToolUpgradeTreeComponent>(
			TEXT("UpgradeTreeComponent"));
}

void APlayerToolBase::InitializeTool()
{
}

// Called when the game starts or when spawned
void APlayerToolBase::BeginPlay()
{
	Super::BeginPlay();
	
	EnsureAbilityAttributes();
	InitializeUpgradeTree();
}

FToolAbility APlayerToolBase::GetAbilityData(int32 AbilityIndex) const
{
	const FToolAbility* Ability = ToolData.GetAbility(AbilityIndex);
	return Ability != nullptr ? *Ability : FToolAbility();
}

void APlayerToolBase::ActivateAbility(int32 AbilityIndex)
{
}

void APlayerToolBase::InitializeUpgradeTree()
{
	if (bUpgradeTreeInitialized)
	{
		return;
	}

	if (!IsValid(UpgradeTreeComponent))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("%s: UpgradeTreeComponent is invalid."),
			*GetName());
		return;
	}

	UpgradeTreeComponent->ClearUpgradeTree();
	BuildUpgradeTree();

	TArray<FText> ValidationErrors;
	if (!UpgradeTreeComponent->ValidateUpgradeTree(
		ValidationErrors))
	{
		for (const FText& Error : ValidationErrors)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("%s upgrade tree: %s"),
				*GetName(),
				*Error.ToString());
		}
	}

	bUpgradeTreeInitialized = true;
	OnUpgradeTreeChanged.Broadcast();
}

EToolUpgradeOperationResult APlayerToolBase::TryUnlockUpgrade(FGuid UpgradeID)
{
	if (!IsValid(UpgradeTreeComponent))
	{
		return EToolUpgradeOperationResult::NotFound;
	}

	const FToolUpgradeNode* Node =
		UpgradeTreeComponent->GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return EToolUpgradeOperationResult::NotFound;
	}

	if (Node->bIsUnlocked)
	{
		return EToolUpgradeOperationResult::AlreadyUnlocked;
	}

	if (!UpgradeTreeComponent->CanUnlockUpgrade(UpgradeID))
	{
		return EToolUpgradeOperationResult::PrerequisitesNotMet;
	}

	if (!UpgradeTreeComponent->UnlockUpgrade(UpgradeID))
	{
		return EToolUpgradeOperationResult::PrerequisitesNotMet;
	}

	OnUpgradeTreeChanged.Broadcast();
	return EToolUpgradeOperationResult::Success;
}

EToolUpgradeOperationResult APlayerToolBase::TryToggleUpgrade(FGuid UpgradeID)
{
	if (!IsValid(UpgradeTreeComponent))
	{
		return EToolUpgradeOperationResult::NotFound;
	}

	const FToolUpgradeNode* Node =
		UpgradeTreeComponent->GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return EToolUpgradeOperationResult::NotFound;
	}

	if (!Node->bIsUnlocked)
	{
		return EToolUpgradeOperationResult::NotUnlocked;
	}

	if (!Node->bIsToggleable)
	{
		return EToolUpgradeOperationResult::NotToggleable;
	}

	if (!Node->bIsActive)
	{
		if (UpgradeTreeComponent
			->IsBlockedByActiveIncompatibleUpgrade(UpgradeID) ||
			!UpgradeTreeComponent->IsUpgradeGroupAvailable(
				UpgradeID))
		{
			return EToolUpgradeOperationResult::
				ConflictsWithActiveUpgrade;
		}
	}

	if (!UpgradeTreeComponent->ToggleUpgrade(UpgradeID))
	{
		return EToolUpgradeOperationResult::NotToggleable;
	}

	OnUpgradeTreeChanged.Broadcast();
	return EToolUpgradeOperationResult::Success;
}

void APlayerToolBase::BuildUpgradeTree()
{
	// Create tool specific upgrade tree structure here. 
	// This is a virtual function that should be overridden in child classes to define the upgrade tree structure for each specific tool.
}

UToolAttributeSet* APlayerToolBase::GetAbilityAttributes(int32 AbilityIndex) const
{
	return ToolData.GetAbilityAttributes(AbilityIndex);
}

void APlayerToolBase::SetAbilityAttributes(
	int32 AbilityIndex,
	UToolAttributeSet* NewAttributes)
{
	FToolAbility* Ability = ToolData.GetAbility(AbilityIndex);

	if (Ability != nullptr)
	{
		Ability->AbilityAttributes = NewAttributes;
	}
}

void APlayerToolBase::EnsureAbilityAttributes()
{
	if (ToolData.Ability1.AbilityAttributes == nullptr)
	{
		ToolData.Ability1.AbilityAttributes =
			NewObject<UToolAttributeSet>(this);
	}

	if (ToolData.Ability2.AbilityAttributes == nullptr)
	{
		ToolData.Ability2.AbilityAttributes =
			NewObject<UToolAttributeSet>(this);
	}
}