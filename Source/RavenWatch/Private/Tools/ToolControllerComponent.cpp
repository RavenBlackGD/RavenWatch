// Fill out your copyright notice in the Description page of Project Settings.


#include "Tools/ToolControllerComponent.h"
#include "AttributeEffectTypes.h"
#include "AttributeSystem.h"
#include "AttributeEffectDefinitions.h"
#include "AttributeEffectComponent.h"
#include "BasePlayer.h"
#include "PlayerAttributeSet.h"

// Sets default values for this component's properties
UToolControllerComponent::UToolControllerComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;


}

bool UToolControllerComponent::AddTool(APlayerToolBase* NewTool)
{
	if (!IsValid(NewTool))
	{
		return false;
	}

	if (StoredTools.Contains(NewTool))
	{
		return true;
	}

	if (IsValid(OwningPlayer))
	{
		NewTool->SetOwner(OwningPlayer);
	}

	NewTool->InitializeUpgradeTree();
	StoredTools.Add(NewTool);

	return true;
}

bool UToolControllerComponent::TryEquipToolInSlot(int32 ToolSlotIndex, APlayerToolBase* NewTool)
{
	if ((ToolSlotIndex != 1 && ToolSlotIndex != 2) ||
		!IsValid(NewTool))
	{
		return false;
	}

	if ((ToolSlotIndex == 1 && EquippedToolTwo == NewTool) ||
		(ToolSlotIndex == 2 && EquippedToolOne == NewTool))
	{
		return false;
	}

	APlayerToolBase* ExistingTool =
		ToolSlotIndex == 1
		? EquippedToolOne.Get()
		: EquippedToolTwo.Get();

	if (ExistingTool == NewTool)
	{
		return true;
	}

	if (!AddTool(NewTool))
	{
		return false;
	}

	if (IsValid(ExistingTool))
	{
		StopHeldAbilityForSlot(ToolSlotIndex);
		ExistingTool->SetToolEquipped(false);
	}

	if (ToolSlotIndex == 1)
	{
		EquippedToolOne = NewTool;
	}
	else
	{
		EquippedToolTwo = NewTool;
	}

	NewTool->SetToolEquipped(true);
	return true;
}

void UToolControllerComponent::EquipToolOne(APlayerToolBase* NewTool)
{
	if (!TryEquipToolInSlot(1, NewTool))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Failed to equip tool in slot one."));
	}
}

void UToolControllerComponent::EquipToolTwo(
	APlayerToolBase* NewTool)
{
	if (!TryEquipToolInSlot(2, NewTool))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Failed to equip tool in slot two."));
	}
}

bool UToolControllerComponent::UnequipToolOne()
{
	if (!IsValid(EquippedToolOne))
	{
		return false;
	}

	StopHeldAbilityForSlot(1);
	EquippedToolOne->SetToolEquipped(false);
	EquippedToolOne = nullptr;
	return true;
}

bool UToolControllerComponent::UnequipToolTwo()
{
	if (!IsValid(EquippedToolTwo))
	{
		return false;
	}

	StopHeldAbilityForSlot(2);
	EquippedToolTwo->SetToolEquipped(false);
	EquippedToolTwo = nullptr;
	return true;
}

bool UToolControllerComponent::UseToolOneAbility(
	int32 AbilityIndex)
{
	return UseToolAbility(
		EquippedToolOne,
		1,
		AbilityIndex);
}

bool UToolControllerComponent::UseToolTwoAbility(
	int32 AbilityIndex)
{
	return UseToolAbility(
		EquippedToolTwo,
		2,
		AbilityIndex);
}

bool UToolControllerComponent::StartToolOneAbility(int32 AbilityIndex)
{
	return StartToolAbility(EquippedToolOne, 1, AbilityIndex);
}

bool UToolControllerComponent::StartToolTwoAbility(int32 AbilityIndex)
{
	return StartToolAbility(EquippedToolTwo, 2, AbilityIndex);
}

void UToolControllerComponent::StopToolOneAbility(int32 AbilityIndex)
{
	if (HeldToolOneAbilityIndex == AbilityIndex)
	{
		StopHeldAbilityForSlot(1);
	}
}

void UToolControllerComponent::StopToolTwoAbility(int32 AbilityIndex)
{
	if (HeldToolTwoAbilityIndex == AbilityIndex)
	{
		StopHeldAbilityForSlot(2);
	}
}

bool UToolControllerComponent::StartToolAbility(
	APlayerToolBase* Tool,
	int32 ToolSlotIndex,
	int32 AbilityIndex)
{
	if (!IsValid(Tool) || (AbilityIndex != 1 && AbilityIndex != 2))
	{
		return false;
	}

	const FToolAbility Ability = Tool->GetAbilityData(AbilityIndex);
	if (!Ability.bIsHeldAbility)
	{
		StopHeldAbilityForSlot(ToolSlotIndex);
		return UseToolAbility(Tool, ToolSlotIndex, AbilityIndex);
	}

	if (ToolSlotIndex == 1 && HeldToolOneAbilityIndex == AbilityIndex)
	{
		return true;
	}

	if (ToolSlotIndex == 2 && HeldToolTwoAbilityIndex == AbilityIndex)
	{
		return true;
	}

	if (Tool->GetAbilityAttributes(AbilityIndex) == nullptr || GetWorld() == nullptr)
	{
		return false;
	}

	StopHeldAbilityForSlot(ToolSlotIndex);

	if (ToolSlotIndex == 1)
	{
		HeldToolOneAbilityIndex = AbilityIndex;
	}
	else
	{
		HeldToolTwoAbilityIndex = AbilityIndex;
	}

	const bool bActivated =
		UseToolAbility(Tool, ToolSlotIndex, AbilityIndex);

	const float Cooldown = FMath::Max(
		0.01f,
		Tool->GetAbilityAttributes(AbilityIndex)->CooldownTime.GetCurrentValue());

	const float RetryDelay =
		bActivated ? Cooldown : FMath::Max(0.1f, Cooldown);

	const float NextActivationTime = GetWorld()->GetTimeSeconds() + RetryDelay;

	if (ToolSlotIndex == 1)
	{
		HeldToolOneNextActivationTime = NextActivationTime;
	}
	else
	{
		HeldToolTwoNextActivationTime = NextActivationTime;
	}

	SetComponentTickEnabled(true);
	return true;
}

void UToolControllerComponent::StopHeldAbilityForSlot(int32 ToolSlotIndex)
{
	if (ToolSlotIndex == 1)
	{
		HeldToolOneAbilityIndex = 0;
	}
	else if (ToolSlotIndex == 2)
	{
		HeldToolTwoAbilityIndex = 0;
	}

	if (HeldToolOneAbilityIndex == 0 && HeldToolTwoAbilityIndex == 0)
	{
		SetComponentTickEnabled(false);
	}
}

void UToolControllerComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	const float CurrentTime = World->GetTimeSeconds();

	auto ProcessHeldAbility = [this, CurrentTime](
		int32 ToolSlotIndex,
		int32& AbilityIndex,
		float& NextActivationTime)
		{
			if (AbilityIndex == 0 || CurrentTime < NextActivationTime)
			{
				return;
			}

			APlayerToolBase* Tool =
				ToolSlotIndex == 1 ? EquippedToolOne.Get() : EquippedToolTwo.Get();

			if (!IsValid(Tool) ||
				!Tool->GetAbilityData(AbilityIndex).bIsHeldAbility)
			{
				AbilityIndex = 0;
				return;
			}

			UToolAttributeSet* Attributes =
				Tool->GetAbilityAttributes(AbilityIndex);

			if (Attributes == nullptr)
			{
				AbilityIndex = 0;
				return;
			}

			const bool bActivated =
				UseToolAbility(Tool, ToolSlotIndex, AbilityIndex);

			const float Cooldown =
				FMath::Max(0.01f, Attributes->CooldownTime.GetCurrentValue());

			const float RetryDelay =
				bActivated ? Cooldown : FMath::Max(0.1f, Cooldown);

			NextActivationTime = CurrentTime + RetryDelay;
		};

	ProcessHeldAbility(
		1,
		HeldToolOneAbilityIndex,
		HeldToolOneNextActivationTime);

	ProcessHeldAbility(
		2,
		HeldToolTwoAbilityIndex,
		HeldToolTwoNextActivationTime);

	if (HeldToolOneAbilityIndex == 0 && HeldToolTwoAbilityIndex == 0)
	{
		SetComponentTickEnabled(false);
	}
}

int32 UToolControllerComponent::MakeAbilityCooldownKey(
	int32 ToolSlotIndex,
	int32 AbilityIndex)
{
	return ((ToolSlotIndex - 1) * 2) + AbilityIndex;
}

bool UToolControllerComponent::SpawnAndEquipStartingTool(TSubclassOf<APlayerToolBase> ToolClass, int32 ToolSlotIndex)
{
	if (!ToolClass)
	{
		return true;
	}

	if (!IsValid(OwningPlayer))
	{
		return false;
	}

	UWorld* World = GetWorld();

	if (World == nullptr)
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwningPlayer;
	SpawnParams.Instigator = OwningPlayer;

	APlayerToolBase* NewTool =
		World->SpawnActor<APlayerToolBase>(
			ToolClass,
			OwningPlayer->GetActorTransform(),
			SpawnParams);

	if (!IsValid(NewTool))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("ToolControllerComponent: Failed to spawn starting tool for slot %d."),
			ToolSlotIndex);
		return false;
	}

	if (!TryEquipToolInSlot(ToolSlotIndex, NewTool))
	{
		NewTool->Destroy();
		return false;
	}

	return true;
}

bool UToolControllerComponent::UseToolAbility(
	APlayerToolBase* Tool,
	int32 ToolSlotIndex,
	int32 AbilityIndex)
{
	if (!IsValid(Tool) ||
		(AbilityIndex != 1 && AbilityIndex != 2))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Invalid tool or ability index."));
		return false;
	}

	if (!IsValid(PlayerAttributeSystem) ||
		!IsValid(PlayerEffectComponent))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Player attribute/effect systems are invalid."));
		return false;
	}

	UToolAttributeSet* ToolAttributes =
		Tool->GetAbilityAttributes(AbilityIndex);

	if (ToolAttributes == nullptr)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Tool attributes not found for slot %d, ability %d."),
			ToolSlotIndex,
			AbilityIndex);
		return false;
	}

	UWorld* World = GetWorld();

	if (World == nullptr)
	{
		return false;
	}

	const int32 CooldownKey =
		MakeAbilityCooldownKey(ToolSlotIndex, AbilityIndex);

	const float CurrentTime = World->GetTimeSeconds();
	const float* CooldownEndTime =
		AbilityCooldownEndTimes.Find(CooldownKey);

	if (CooldownEndTime != nullptr &&
		CurrentTime < *CooldownEndTime)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("Tool slot %d ability %d is on cooldown."),
			ToolSlotIndex,
			AbilityIndex);
		return false;
	}

	const float ManaCost =
		FMath::Max(
			0.0f,
			ToolAttributes->ManaCost.GetCurrentValue());

	float CurrentMana = 0.0f;

	if (!PlayerAttributeSystem->GetAttributeValue(
		UPlayerAttributeSet::StaticClass(),
		GET_MEMBER_NAME_CHECKED(
			UPlayerAttributeSet,
			CurrentMana),
		CurrentMana))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Failed to retrieve current mana."));
		return false;
	}

	if (CurrentMana < ManaCost)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("Not enough mana for tool slot %d ability %d."),
			ToolSlotIndex,
			AbilityIndex);
		return false;
	}

	FAttributeModifier ManaModifier;
	ManaModifier.AttributeSetClass =
		UPlayerAttributeSet::StaticClass();
	ManaModifier.AttributeName =
		GET_MEMBER_NAME_CHECKED(
			UPlayerAttributeSet,
			CurrentMana);
	ManaModifier.Operation =
		EAttributeModifierOperation::Add;
	ManaModifier.Magnitude = -ManaCost;

	if (!PlayerEffectComponent->ApplyInstantModifier(ManaModifier))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("ToolControllerComponent: Failed to apply mana cost."));
		return false;
	}

	Tool->ActivateAbility(AbilityIndex);

	const float Cooldown =
		FMath::Max(
			0.0f,
			ToolAttributes->CooldownTime.GetCurrentValue());

	AbilityCooldownEndTimes.Add(
		CooldownKey,
		CurrentTime + Cooldown);

	return true;
}

void UToolControllerComponent::BeginPlay()
{
	Super::BeginPlay();

	OwningPlayer = Cast<ABasePlayer>(GetOwner());

	if (!IsValid(OwningPlayer))
	{
		UE_LOG(LogTemp, Error, TEXT("ToolControllerComponent: Owning player is not valid."));
		return;
	}

	PlayerAttributeSystem = OwningPlayer->GetAttributeSystem();
	
	if (!IsValid(PlayerAttributeSystem))
	{
		UE_LOG(LogTemp, Error, TEXT("ToolControllerComponent: PlayerAttributeSystem is not valid."));
	}

	PlayerEffectComponent = OwningPlayer->GetAttributeEffectComponent();

	if (!IsValid(PlayerEffectComponent))
	{
		UE_LOG(LogTemp, Error, TEXT("ToolControllerComponent: PlayerEffectComponent is not valid."));
	}

	SpawnAndEquipStartingTool(StartingToolOneClass, 1);
	SpawnAndEquipStartingTool(StartingToolTwoClass, 2);
}


