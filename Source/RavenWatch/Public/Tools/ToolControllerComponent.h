// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Tools/PlayerToolBase.h"
#include "ToolControllerComponent.generated.h"

class ABasePlayer;
class UAttributeSystem;
class UAttributeEffectComponent;


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class RAVENWATCH_API UToolControllerComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UToolControllerComponent();

	// Registers a tool for retention by this controller.
	bool AddTool(APlayerToolBase* NewTool);

	// Assigns a registered or newly registered tool to a slot.
	bool TryEquipToolInSlot(int32 ToolSlotIndex, APlayerToolBase* NewTool);


	UFUNCTION(BlueprintCallable, Category = "Tools")
	void EquipToolOne(APlayerToolBase* NewTool);

	UFUNCTION(BlueprintCallable, Category = "Tools")
	void EquipToolTwo(APlayerToolBase* NewTool);

	UFUNCTION(BlueprintCallable, Category = "Tools")
	bool UnequipToolOne();

	UFUNCTION(BlueprintCallable, Category = "Tools")
	bool UnequipToolTwo();

	UFUNCTION(BlueprintCallable, Category = "Tools")
	bool UseToolOneAbility(int32 AbilityIndex);

	UFUNCTION(BlueprintCallable, Category = "Tools")
	bool UseToolTwoAbility(int32 AbilityIndex);

	bool StartToolOneAbility(int32 AbilityIndex);
	bool StartToolTwoAbility(int32 AbilityIndex);
	void StopToolOneAbility(int32 AbilityIndex);
	void StopToolTwoAbility(int32 AbilityIndex);


	UFUNCTION(BlueprintPure, Category = "Tools")
	APlayerToolBase* GetEquippedToolOne() const
	{
		return EquippedToolOne;
	}

	UFUNCTION(BlueprintPure, Category = "Tools")
	APlayerToolBase* GetEquippedToolTwo() const
	{
		return EquippedToolTwo;
	}

	UFUNCTION(BlueprintPure, Category = "Tools")
	APlayerToolBase* GetStoredTool(int32 Index) const
	{
		return StoredTools.IsValidIndex(Index)
			? StoredTools[Index]
			: nullptr;
	}

	UFUNCTION(BlueprintPure, Category = "Tools")
	int32 GetStoredToolCount() const
	{
		return StoredTools.Num();
	}

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tools|Starting Tools")
	TSubclassOf<APlayerToolBase> StartingToolOneClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tools|Starting Tools")
	TSubclassOf<APlayerToolBase> StartingToolTwoClass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tools")
	TArray<TObjectPtr<APlayerToolBase>> StoredTools;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tools")
	TObjectPtr<APlayerToolBase> EquippedToolOne = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tools")
	TObjectPtr<APlayerToolBase> EquippedToolTwo = nullptr;

private:
	bool SpawnAndEquipStartingTool(
		TSubclassOf<APlayerToolBase> ToolClass,
		int32 ToolSlotIndex);

	bool UseToolAbility(
		APlayerToolBase* Tool,
		int32 ToolSlotIndex,
		int32 AbilityIndex);

	static int32 MakeAbilityCooldownKey(
		int32 ToolSlotIndex,
		int32 AbilityIndex);

	bool StartToolAbility(
		APlayerToolBase* Tool,
		int32 ToolSlotIndex,
		int32 AbilityIndex);
	void StopHeldAbilityForSlot(int32 ToolSlotIndex);

	int32 HeldToolOneAbilityIndex = 0;
	int32 HeldToolTwoAbilityIndex = 0;
	float HeldToolOneNextActivationTime = 0.0f;
	float HeldToolTwoNextActivationTime = 0.0f;

	UPROPERTY()
	TMap<int32, float> AbilityCooldownEndTimes;

	// reference to owning player character to access attributes like mana
	UPROPERTY()
	TObjectPtr<ABasePlayer> OwningPlayer;

	UPROPERTY()
	TObjectPtr<UAttributeSystem> PlayerAttributeSystem;

	UPROPERTY()
	TObjectPtr<UAttributeEffectComponent> PlayerEffectComponent;
};
