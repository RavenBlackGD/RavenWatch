// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSetBase.h"
#include "CombatAttributeSet.generated.h"

/**
 * 
 */
UCLASS()
class RAVENWATCH_API UCombatAttributeSet : public UAttributeSetBase
{
	GENERATED_BODY()
	
public:
	UCombatAttributeSet();

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Health")
	FAttribute CurrentHealth;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Health")
	FAttribute MaxHealth;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Defense")
	FAttribute Armor;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Defense")
	FAttribute EvadeChance;

	// Elemental resistances
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Defense|Resistance")
	FAttribute FireResistance;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Defense|Resistance")
	FAttribute ColdResistance;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Defense|Resistance")
	FAttribute LightningResistance;

	// Damage penetration
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense|Penetration")
	FAttribute PhysicalPenetration;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense|Penetration")
	FAttribute FirePenetration;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense|Penetration")
	FAttribute ColdPenetration;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense|Penetration")
	FAttribute LightningPenetration;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute DamageAmount;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute IncreasedPhysicalDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute AttackSpeed;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute CriticalChance;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute CriticalDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Movement")
	FAttribute MovementSpeed;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute FlatFireDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute FlatColdDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute FlatLightningDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute IncreasedFireDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute IncreasedColdDamage;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Offense")
	FAttribute IncreasedLightningDamage;
};
