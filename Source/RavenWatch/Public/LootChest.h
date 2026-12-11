// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableObjectInterface.h"
#include "BaseEnemy.h"
#include "LootChest.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class AEquipmentPickup;
class APotionPickup;
class USoundBase;

// A chest the player holds the key to open. The lid swings up, then it drops its loot.
// Make a Blueprint and set its meshes, drop table and timing there.
UCLASS()
class RAVENWATCH_API ALootChest : public AActor, public IInteractableObjectInterface
{
    GENERATED_BODY()

public:
    ALootChest();

    virtual void Tick(float DeltaTime) override;

    virtual void BeginFocus() override;
    virtual void EndFocus() override;
    virtual void BeginInteract() override;
    virtual void EndInteract() override;

    // Holding the key long enough opens it
    virtual void Interact() override;

    // True once opened
    UFUNCTION(BlueprintPure, Category = Chest)
    bool IsOpen() const { return bOpened; }

protected:
    virtual void BeginPlay() override;

    // Blocks the player and is what the interact trace hits
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Chest)
    UBoxComponent* Collision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Chest)
    UStaticMeshComponent* Body;

    // Its pivot sits on the hinge
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Chest)
    UStaticMeshComponent* Lid;

    // Seconds the player holds the key to open it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chest, meta = (ClampMin = "0.0"))
    float OpenHoldTime;

    // Shown after the key on the HUD, like Open
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chest)
    FText OpenPrompt;

    // How far the lid turns from shut to open
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chest)
    FRotator LidOpenRotation;

    // Seconds the lid takes to swing open
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chest, meta = (ClampMin = "0.01"))
    float LidOpenTime;

    // Plays once when the lid starts to open. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chest)
    USoundBase* OpenSound;

    // How many items it drops
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loot)
    FInt32Interval DropCount;

    // What it can drop. Each row has its own Drop Weight. Same rows as enemy drops.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loot)
    TArray<FGearDropEntry> DropTable;

    // Pickup spawned for a gear row. Set this to BP_EquipmentPickup.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Loot)
    TSubclassOf<AEquipmentPickup> DropClass;

    // Pickup spawned for a potion row. Set this to BP_PotionPickup.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Loot)
    TSubclassOf<APotionPickup> PotionClass;

    // Where drops land, from the chest's front
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loot)
    FVector DropOffset;

    // How far drops scatter around Drop Offset in cm
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loot, meta = (ClampMin = "0.0"))
    float DropSpread;

private:
    bool bOpened;

    // Seconds since the lid started to open
    float LidTime;

    FRotator LidShut;

    const FGearDropEntry* ChooseDrop() const;
    void DropLoot();
};
