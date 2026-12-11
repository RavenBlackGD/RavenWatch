// Fill out your copyright notice in the Description page of Project Settings.


#include "InventoryComponent.h"
#include "Equipment/EquipmentComponent.h"
#include "AttributeSystem.h"
#include "CombatAttributeSet.h"
#include "PlayerAttributeSet.h"

// Sets default values for this component's properties
UInventoryComponent::UInventoryComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}

bool UInventoryComponent::AddItem(const FEquipmentInstance& Item)
{
	if (IsFull() || Item.ItemName.IsNone())
	{
		return false;
	}

	InventoryItems.Add(Item);
	OnInventoryChanged.Broadcast();

	return true;
}

bool UInventoryComponent::RemoveItem(int32 Index)
{
	if (!InventoryItems.IsValidIndex(Index))
	{
		return false;
	}

	InventoryItems.RemoveAt(Index);
	OnInventoryChanged.Broadcast();

	return true;
}

bool UInventoryComponent::EquipItemAtIndex(int32 Index)
{
	if (!InventoryItems.IsValidIndex(Index))
	{
		return false;
	}

	UEquipmentComponent* Equipment = GetOwner()->FindComponentByClass<UEquipmentComponent>();

	if (!Equipment)
	{
		return false;
	}

	const FEquipmentInstance ItemToEquip = InventoryItems[Index];

	FEquipmentInstance PreviousItem;

	const bool bReplacingItem = Equipment->GetEquippedItem(ItemToEquip.Slot, PreviousItem);

	if (!Equipment->EquipItem(ItemToEquip))
	{
		return false;
	}

	if (bReplacingItem)
	{
		InventoryItems[Index] = PreviousItem;
	}
	else
	{
		InventoryItems.RemoveAt(Index);
	}

	OnInventoryChanged.Broadcast();

	return true;
}

bool UInventoryComponent::UnequipItemToInventory(EEquipmentSlot Slot)
{
	if (IsFull())
	{
		return false;
	}

	AActor* Owner = GetOwner();

	if (!Owner)
	{
		return false;
	}

	UEquipmentComponent* Equipment = Owner->FindComponentByClass<UEquipmentComponent>();

	if (!Equipment)
	{
		return false;
	}

	FEquipmentInstance EquippedItem;

	if (!Equipment->GetEquippedItem(Slot, EquippedItem))
	{
		return false;
	}

	if (!Equipment->UnequipItem(Slot))
	{
		return false;
	}

	InventoryItems.Add(EquippedItem);
	OnInventoryChanged.Broadcast();

	return true;
}

TArray<FEquipmentInstance> UInventoryComponent::GetItems() const
{
	return InventoryItems;
}

bool UInventoryComponent::SetItems(const TArray<FEquipmentInstance>& NewItems)
{
	if (NewItems.Num() > MaxInventorySize)
	{
		return false;
	}
	InventoryItems = NewItems;
	OnInventoryChanged.Broadcast();
	return true;
}

int32 UInventoryComponent::GetItemCount() const
{
	return InventoryItems.Num();
}

bool UInventoryComponent::IsFull() const
{
	return InventoryItems.Num() >= MaxInventorySize;
}


FText UInventoryComponent::GetCharacterStatsSummary() const
{
	const AActor* Owner = GetOwner();

	if (!Owner)
	{
		return FText::GetEmpty();
	}

	const UAttributeSystem* Attributes = Owner->FindComponentByClass<UAttributeSystem>();

	if (!Attributes)
	{
		return FText::FromString(TEXT("Attributes unavailable"));
	}

	FString Summary = TEXT("CHARACTER STATS:\n");

	auto AddStat = [&](const TCHAR* Label, TSubclassOf<UAttributeSetBase> SetClass, FName AttributeName, bool bPercent = false)
		{
			float Value = 0.0f;

			if (Attributes->GetAttributeValue(SetClass, AttributeName, Value))
			{
				FString StatText = bPercent
					? FString::Printf(TEXT("%s: %.0f%%"), Label, Value)
					: FString::Printf(TEXT("%s: %.0f"), Label, Value);

				Summary += FString::Printf(TEXT("%-40s"), *StatText);
			}
		};

	const auto Combat = UCombatAttributeSet::StaticClass();
	const auto Player = UPlayerAttributeSet::StaticClass();

	AddStat(TEXT("Max Health"), Combat, TEXT("MaxHealth"));
	AddStat(TEXT("Armor"), Combat, TEXT("Armor"));
	Summary += TEXT("\n");
	AddStat(TEXT("Damage"), Combat, TEXT("DamageAmount"));
	AddStat(TEXT("Attack Speed"), Combat, TEXT("AttackSpeed"), true);
	Summary += TEXT("\n");
	AddStat(TEXT("Crit Chance"), Combat, TEXT("CriticalChance"), true);
	AddStat(TEXT("Crit Damage"), Combat, TEXT("CriticalDamage"), true);
	Summary += TEXT("\n");
	AddStat(TEXT("Movement Speed"), Combat, TEXT("MovementSpeed"), true);
	AddStat(TEXT("Evade Chance"), Combat, TEXT("EvadeChance"), true);
	Summary += TEXT("\n");
	AddStat(TEXT("Strength"), Player, TEXT("Strength"));
	AddStat(TEXT("Dexterity"), Player, TEXT("Dexterity"));
	Summary += TEXT("\n");
	AddStat(TEXT("Intelligence"), Player, TEXT("Intelligence"));
	AddStat(TEXT("Max Mana"), Player, TEXT("MaxMana"));

	return FText::FromString(Summary);
}


TArray<FInventoryStatRow> UInventoryComponent::GetCharacterStatRows() const
{
	TArray<FInventoryStatRow> Rows;

	const AActor* Owner = GetOwner();

	if (!Owner)
	{
		return Rows;
	}

	const UAttributeSystem* Attributes = Owner->FindComponentByClass<UAttributeSystem>();

	if (!Attributes)
	{
		return Rows;
	}

	const auto Combat = UCombatAttributeSet::StaticClass();
	const auto Player = UPlayerAttributeSet::StaticClass();

	// Controls how a stat is displayed, not how modifiers are calculated.
	enum class EStatFormat : uint8
	{
		Flat,
		Percentage
	};

	struct FStatDefinition
	{
		const TCHAR* DisplayName;
		TSubclassOf<UAttributeSetBase> SetClass;
		FName AttributeName;
		EStatFormat Format;
		bool bAlwaysVisible;
		bool bPreferredRightColumn;
	};

	enum class EStatGroup : uint8
	{
		Resources,
		PrimaryAttributes,
		Movement,
		Damage,
		AttackSpeed,
		Critical,
		Defenses,
		Resistances,
		Penetration,
		Other,
		Count
	};

	struct FStatGroupBucket
	{
		TArray<FInventoryStatRow> Rows;
		bool bPreferredRightColumn = false;
		bool bHasPreference = false;
	};

	FStatGroupBucket Groups[static_cast<int32>(EStatGroup::Count)];


	auto GetStatGroup = [](FName AttributeName) -> EStatGroup
		{
			if (AttributeName == TEXT("MaxHealth") || AttributeName == TEXT("CurrentHealth") || AttributeName == TEXT("MaxMana") || AttributeName == TEXT("CurrentMana") || AttributeName == TEXT("ManaRegenRate"))
			{
				return EStatGroup::Resources;
			}

			if (AttributeName == TEXT("Strength") || AttributeName == TEXT("Dexterity") || AttributeName == TEXT("Intelligence"))
			{
				return EStatGroup::PrimaryAttributes;
			}

			if (AttributeName == TEXT("MovementSpeed"))
			{
				return EStatGroup::Movement;
			}

			if (AttributeName == TEXT("DamageAmount") || AttributeName == TEXT("FlatFireDamage") || AttributeName == TEXT("FlatColdDamage") || AttributeName == TEXT("FlatLightningDamage"))
			{
				return EStatGroup::Damage;
			}

			if (AttributeName == TEXT("AttackSpeed"))
			{
				return EStatGroup::AttackSpeed;
			}

			if (AttributeName == TEXT("CriticalChance") || AttributeName == TEXT("CriticalDamage"))
			{
				return EStatGroup::Critical;
			}

			if (AttributeName == TEXT("Armor") || AttributeName == TEXT("EvadeChance"))
			{
				return EStatGroup::Defenses;
			}

			if (AttributeName == TEXT("FireResistance") || AttributeName == TEXT("ColdResistance") || AttributeName == TEXT("LightningResistance"))
			{
				return EStatGroup::Resistances;
			}

			if (AttributeName == TEXT("PhysicalPenetration") || AttributeName == TEXT("FirePenetration") || AttributeName == TEXT("ColdPenetration") || AttributeName == TEXT("LightningPenetration"))
			{
				return EStatGroup::Penetration;
			}

			return EStatGroup::Other;
		};


	// Stat definitions also determine display order.
	// Essential stats remain visible at zero.
	// Optional stats are hidden when their value is <= 0.
	const TArray<FStatDefinition> Definitions =
	{
		// Essential resources and primary attributes
		{ TEXT("Max Health"), Combat, TEXT("MaxHealth"), EStatFormat::Flat, true, false },
		{ TEXT("Max Mana"), Player, TEXT("MaxMana"), EStatFormat::Flat, true, false },
		{ TEXT("Strength"), Player, TEXT("Strength"), EStatFormat::Flat, true, false },
		{ TEXT("Dexterity"), Player, TEXT("Dexterity"), EStatFormat::Flat, true, false },
		{ TEXT("Intelligence"), Player, TEXT("Intelligence"), EStatFormat::Flat, true, false },

		// Core combat stats
		{ TEXT("Physical Damage"), Combat, TEXT("DamageAmount"), EStatFormat::Flat, true, true },
		{ TEXT("Attack Speed"), Combat, TEXT("AttackSpeed"), EStatFormat::Percentage, true, true },
		{ TEXT("Critical Chance"), Combat, TEXT("CriticalChance"), EStatFormat::Percentage, false, true },
		{ TEXT("Critical Damage"), Combat, TEXT("CriticalDamage"), EStatFormat::Percentage, false, true },
		{ TEXT("Armor"), Combat, TEXT("Armor"), EStatFormat::Flat, false, true },
		{ TEXT("Evade Chance"), Combat, TEXT("EvadeChance"), EStatFormat::Percentage, false, true },
		{ TEXT("Movement Speed"), Combat, TEXT("MovementSpeed"), EStatFormat::Percentage, true, false },

		// Flat elemental damage
		{ TEXT("Fire Damage"), Combat, TEXT("FlatFireDamage"), EStatFormat::Flat, false, true },
		{ TEXT("Cold Damage"), Combat, TEXT("FlatColdDamage"), EStatFormat::Flat, false, true },
		{ TEXT("Lightning Damage"), Combat, TEXT("FlatLightningDamage"), EStatFormat::Flat, false, true },

		// Elemental resistances
		{ TEXT("Fire Resistance"), Combat, TEXT("FireResistance"), EStatFormat::Percentage, false, false },
		{ TEXT("Cold Resistance"), Combat, TEXT("ColdResistance"), EStatFormat::Percentage, false, false },
		{ TEXT("Lightning Resistance"), Combat, TEXT("LightningResistance"), EStatFormat::Percentage, false, false },

		// Physical and elemental penetration
		{ TEXT("Physical Penetration"), Combat, TEXT("PhysicalPenetration"), EStatFormat::Percentage, false, true },
		{ TEXT("Fire Penetration"), Combat, TEXT("FirePenetration"), EStatFormat::Percentage, false, true },
		{ TEXT("Cold Penetration"), Combat, TEXT("ColdPenetration"), EStatFormat::Percentage, false, true },
		{ TEXT("Lightning Penetration"), Combat, TEXT("LightningPenetration"), EStatFormat::Percentage, false, true }
	};

	for (const FStatDefinition& Definition : Definitions)
	{
		float Value = 0.0f;

		if (!Attributes->GetAttributeValue(Definition.SetClass, Definition.AttributeName, Value))
		{
			continue;
		}

		FText TooltipText = FText::GetEmpty();
		FName IncreasedAttribute = NAME_None;

		// Damage attributes have a corresponding increased-damage attribute.
		if (Definition.AttributeName == TEXT("DamageAmount"))
		{
			IncreasedAttribute = TEXT("IncreasedPhysicalDamage");
		}
		else if (Definition.AttributeName == TEXT("FlatFireDamage"))
		{
			IncreasedAttribute = TEXT("IncreasedFireDamage");
		}
		else if (Definition.AttributeName == TEXT("FlatColdDamage"))
		{
			IncreasedAttribute = TEXT("IncreasedColdDamage");
		}
		else if (Definition.AttributeName == TEXT("FlatLightningDamage"))
		{
			IncreasedAttribute = TEXT("IncreasedLightningDamage");
		}

		// Calculate total noncritical damage and prepare its breakdown.
		if (!IncreasedAttribute.IsNone())
		{
			const float FlatDamage = Value;
			float IncreasedDamage = 0.0f;
			Attributes->GetAttributeValue(Combat, IncreasedAttribute, IncreasedDamage);

			Value = FMath::Max(0.0f, FlatDamage * (1.0f + IncreasedDamage / 100.0f));

			const FString Breakdown = FString::Printf(TEXT("Base Damage: %.0f\nIncreased Damage: %.0f%%\nTotal Damage: %.0f"), FlatDamage, IncreasedDamage, Value);
			TooltipText = FText::FromString(Breakdown);
		}

		if (!Definition.bAlwaysVisible && Value <= 0.001f)
		{
			continue;
		}

		FInventoryStatRow Row;
		Row.StatName = FText::FromString(Definition.DisplayName);
		Row.StatValue = FText::FromString(Definition.Format == EStatFormat::Percentage ? FString::Printf(TEXT("%.0f%%"), Value) : FString::Printf(TEXT("%.0f"), Value));
		Row.TooltipText = TooltipText;
		Row.bRightColumn = Definition.bPreferredRightColumn;


		const int32 GroupIndex = static_cast<int32>(GetStatGroup(Definition.AttributeName));
		FStatGroupBucket& Group = Groups[GroupIndex];

		Group.Rows.Add(Row);

		if (!Group.bHasPreference)
		{
			Group.bPreferredRightColumn = Definition.bPreferredRightColumn;
			Group.bHasPreference = true;
		}

	}

	TArray<FInventoryStatRow> LeftRows;
	TArray<FInventoryStatRow> RightRows;

	int32 LeftCount = 0;
	int32 RightCount = 0;

	for (int32 GroupIndex = 0; GroupIndex < static_cast<int32>(EStatGroup::Count); ++GroupIndex)
	{
		FStatGroupBucket& Group = Groups[GroupIndex];

		if (Group.Rows.IsEmpty())
		{
			continue;
		}

		const int32 GroupSize = Group.Rows.Num();

		const int32 LeftDifference = FMath::Abs((LeftCount + GroupSize) - RightCount);
		const int32 RightDifference = FMath::Abs(LeftCount - (RightCount + GroupSize));

		const int32 LeftScore = LeftDifference + (Group.bPreferredRightColumn ? 2 : 0);
		const int32 RightScore = RightDifference + (Group.bPreferredRightColumn ? 0 : 2);

		const bool bPlaceRight = RightScore < LeftScore || (RightScore == LeftScore && Group.bPreferredRightColumn);

		TArray<FInventoryStatRow>& TargetColumn = bPlaceRight ? RightRows : LeftRows;

		for (FInventoryStatRow& Row : Group.Rows)
		{
			Row.bRightColumn = bPlaceRight;
			TargetColumn.Add(Row);
		}

		if (bPlaceRight)
		{
			RightCount += GroupSize;
		}
		else
		{
			LeftCount += GroupSize;
		}
	}

	Rows.Append(LeftRows);
	Rows.Append(RightRows);

	return Rows;
}

// Called when the game starts
void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...

}


// Called every frame
void UInventoryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

