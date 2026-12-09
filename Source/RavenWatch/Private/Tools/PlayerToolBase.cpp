// Fill out your copyright notice in the Description page of Project Settings.


#include "Tools/PlayerToolBase.h"
#include "AttributeEffectComponent.h"
#include "AttributeEffectDefinitions.h"
#include "AttributeSystemInterface.h"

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

void APlayerToolBase::SetToolEquipped(bool bIsEquipped)
{
	if (bIsToolEquipped == bIsEquipped)
	{
		return;
	}

	bIsToolEquipped = bIsEquipped;

	if (!IsValid(UpgradeTreeComponent))
	{
		return;
	}

	for (const FToolUpgradeNode& Node :
		UpgradeTreeComponent->GetUpgradeNodes())
	{
		if (Node.UpgradeModifiers.Num() == 0)
		{
			continue;
		}

		if (bIsToolEquipped && Node.bIsUnlocked && Node.bIsActive)
		{
			ApplyUpgradeModifiers(Node);
		}
		else
		{
			RemoveUpgradeModifiers(Node.UpgradeID);
		}
	}
}

// Called when the game starts or when spawned
void APlayerToolBase::BeginPlay()
{
	Super::BeginPlay();

	EnsureAbilityAttributes();
	InitializeUpgradeTree();

	if (IsValid(UpgradeTreeComponent))
	{
		UpgradeTreeComponent->OnUpgradeNodeStateChanged.AddUObject(
			this,
			&APlayerToolBase::HandleUpgradeNodeStateChanged);
	}
}

void APlayerToolBase::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(UpgradeTreeComponent))
	{
		UpgradeTreeComponent->OnUpgradeNodeStateChanged.RemoveAll(this);
	}

	TArray<FName> UpgradeIDs;
	AppliedUpgradeEffectHandles.GetKeys(UpgradeIDs);

	for (const FName& UpgradeID : UpgradeIDs)
	{
		RemoveUpgradeModifiers(UpgradeID);
	}

	Super::EndPlay(EndPlayReason);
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

EToolUpgradeOperationResult APlayerToolBase::TryUnlockUpgrade(FName UpgradeID)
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

EToolUpgradeOperationResult APlayerToolBase::TryToggleUpgrade(FName UpgradeID)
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

bool APlayerToolBase::AddUpgradeNode(const FToolUpgradeNodeConstructorData& NodeData)
{
	if (!IsValid(UpgradeTreeComponent))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("%s: Cannot add upgrade '%s'; upgrade tree component is invalid."),
			*GetName(),
			*NodeData.UpgradeName.ToString());

		return false;
	}

	if (!UpgradeTreeComponent->CreateUpgradeNode(NodeData))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("%s: Failed to add upgrade '%s' with ID %s."),
			*GetName(),
			*NodeData.UpgradeName.ToString(),
			*NodeData.UpgradeID.ToString());

		return false;
	}

	return true;
}

void APlayerToolBase::HandleUpgradeNodeStateChanged(
	FName UpgradeID,
	bool bIsUnlocked,
	bool bIsActive)
{
	if (!IsValid(UpgradeTreeComponent))
	{
		return;
	}

	const FToolUpgradeNode* Node =
		UpgradeTreeComponent->GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return;
	}

	if (Node->UpgradeModifiers.Num() > 0)
	{
		if (bIsToolEquipped && bIsUnlocked && bIsActive)
		{
			ApplyUpgradeModifiers(*Node);
		}
		else
		{
			RemoveUpgradeModifiers(UpgradeID);
		}
	}

	OnUpgradeStateChanged(*Node, bIsUnlocked, bIsActive);
}

bool APlayerToolBase::ApplyUpgradeModifiers(
	const FToolUpgradeNode& Node)
{
	if (AppliedUpgradeEffectHandles.Contains(Node.UpgradeID))
	{
		return true;
	}

	IAttributeSystemInterface* AttributeOwner =
		Cast<IAttributeSystemInterface>(GetOwner());

	UAttributeEffectComponent* EffectComponent =
		AttributeOwner != nullptr
			? AttributeOwner->GetAttributeEffectComponent()
			: nullptr;

	if (EffectComponent == nullptr)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s: Cannot apply modifiers for upgrade %s; owner has no attribute effect component."),
			*GetName(),
			*Node.UpgradeID.ToString());
		return false;
	}

	UAttributeEffectDefinitions* EffectDefinition =
		NewObject<UAttributeEffectDefinitions>(this);

	if (EffectDefinition == nullptr ||
		!Node.BuildUpgradeEffect(*EffectDefinition))
	{
		return false;
	}

	FGuid EffectHandle;
	if (!EffectComponent->ApplyEffect(
		EffectDefinition,
		EffectHandle))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("%s: Failed to apply modifiers for upgrade %s."),
			*GetName(),
			*Node.UpgradeID.ToString());
		return false;
	}

	AppliedUpgradeEffectHandles.Add(Node.UpgradeID, EffectHandle);
	return true;
}

void APlayerToolBase::RemoveUpgradeModifiers(FName UpgradeID)
{
	FGuid* EffectHandle =
		AppliedUpgradeEffectHandles.Find(UpgradeID);

	if (EffectHandle == nullptr)
	{
		return;
	}

	IAttributeSystemInterface* AttributeOwner =
		Cast<IAttributeSystemInterface>(GetOwner());

	UAttributeEffectComponent* EffectComponent =
		AttributeOwner != nullptr
			? AttributeOwner->GetAttributeEffectComponent()
			: nullptr;

	if (EffectComponent != nullptr)
	{
		EffectComponent->RemoveEffect(*EffectHandle);
	}

	AppliedUpgradeEffectHandles.Remove(UpgradeID);
}

void APlayerToolBase::OnUpgradeStateChanged(
	const FToolUpgradeNode& Node,
	bool bIsUnlocked,
	bool bIsActive)
{
}
