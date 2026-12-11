// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HazardZone.generated.h"

class UBoxComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UAudioComponent;
class UPointLightComponent;
class USoundBase;
class AHazardZone;

// Fires once when the hazard is cleared
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHazardCleared, AHazardZone*, Hazard);

// Fires whenever strength goes up or down. Ratio is 0 to 1.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHazardStrengthChanged, AHazardZone*, Hazard, float, Ratio);

// Something in the level that hurts whoever stands in it until the right tool clears it, like a fire that Dysfoam puts out.
// Make a Blueprint for each kind and size and set its effect, sound and numbers there.
UCLASS()
class RAVENWATCH_API AHazardZone : public AActor
{
    GENERATED_BODY()

public:
    // Sets default values for this actor's properties
    AHazardZone();

    // The game mode listens to this to count cleared hazards
    UPROPERTY(BlueprintAssignable, Category = Hazard)
    FHazardCleared OnHazardCleared;

    // Fires when it weakens or grows back
    UPROPERTY(BlueprintAssignable, Category = Hazard)
    FHazardStrengthChanged OnStrengthChanged;

    // True until it is cleared
    UFUNCTION(BlueprintPure, Category = Hazard)
    bool IsActive() const { return !bCleared; }

    // True when Clear Hazards missions need this one cleared
    bool CountsForObjective() const { return bCountsForObjective; }

    // Current strength divided by Max Strength
    UFUNCTION(BlueprintPure, Category = Hazard)
    float GetStrengthRatio() const;

    // Takes Amount off its strength, the same as a counter landing in it. Clears it at 0.
    UFUNCTION(BlueprintCallable, Category = Hazard)
    void Weaken(float Amount);

    virtual void OnConstruction(const FTransform& Transform) override;

    virtual void Tick(float DeltaSeconds) override;

protected:
    // Called when the game starts or when spawned
    virtual void BeginPlay() override;

    // Anyone standing inside is hurt, and counters that land inside weaken it
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Hazard)
    UBoxComponent* Area;

    // Stops the player and survivors walking through while it is active. Only used when Blocks Pawns is on.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Hazard)
    UBoxComponent* Wall;

    // The looping effect, like flames. The asset is set on the Blueprint.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Visuals)
    UNiagaraComponent* Effect;

    // The looping sound, like a crackling fire. The asset is set on the Blueprint.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Visuals)
    UAudioComponent* Sound;

    // Light cast on its surroundings, like firelight
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Visuals)
    UPointLightComponent* Glow;

    // Strength at the start. Each counter that lands takes Counter Strength off.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hazard, meta = (ClampMin = "1.0"))
    float MaxStrength;

    // Half the size of the area in cm. The wall uses the same size.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hazard)
    FVector AreaExtent;

    // Blocks the player and survivors while active, so it has to be cleared to get past
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hazard)
    bool bBlocksPawns;

    // Clear Hazards missions need this one cleared. Off for set dressing, like a burning car that can be left alone.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hazard)
    bool bCountsForObjective;

    // What clears it, like the Dysfoam projectile. Anything of these classes inside the area weakens it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter)
    TArray<TSubclassOf<AActor>> CounteredBy;

    // Strength each counter takes off
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter, meta = (ClampMin = "0.0"))
    float CounterStrength;

    // Removes each counter once it has counted, so foam doesn't hang in the air after the fire is out
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter)
    bool bConsumeCounters;

    // Seconds between checks for counters inside the area
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter, meta = (ClampMin = "0.02"))
    float CounterCheckInterval;

    // Seconds with no counter landing before it starts growing back. 0 never grows back.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter, meta = (ClampMin = "0.0"))
    float RegrowDelay;

    // Strength it gains back per second
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Counter, meta = (ClampMin = "0.0"))
    float RegrowRate;

    // Damage per second to anyone inside at full strength. Less as it weakens.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float DamagePerSecond;

    // Seconds between each bit of damage
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.05"))
    float DamageInterval;

    // Only these pawns are hurt, like the player and survivors. Empty hurts every pawn.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<TSubclassOf<AActor>> DamagedClasses;

    // Size of the effect and light when nearly cleared. They grow to full size at full strength.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Visuals, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float MinVisualScale;

    // Light brightness at full strength
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Visuals, meta = (ClampMin = "0.0"))
    float GlowIntensity;

    // How much the light flickers, from 0 for steady to 1 for dropping right out
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Visuals, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float GlowFlicker;

    // How fast the light flickers
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Visuals, meta = (ClampMin = "0.0"))
    float FlickerSpeed;

    // Plays once when it is cleared, like smoke or steam. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Cleared)
    UNiagaraSystem* ClearedEffect;

    // Plays once when it is cleared, like a hiss. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Cleared)
    USoundBase* ClearedSound;

    // Seconds for the looping sound to fade out once cleared
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Cleared, meta = (ClampMin = "0.0"))
    float SoundFadeTime;

    // Seconds it stays once cleared, so the effect and sound can finish. 0 keeps it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Cleared, meta = (ClampMin = "0.0"))
    float ClearedLifeSpan;

private:

    // Current strength, from 0 to Max Strength
    UPROPERTY(VisibleInstanceOnly, Category = Hazard)
    float Strength;

    // True once cleared
    bool bCleared;

    // World time a counter last landed
    float LastCounterTime;

    // Random start for the flicker so hazards next to each other don't pulse together
    float FlickerSeed;

    // Effect scale and sound volume set on the Blueprint, which strength scales down from
    FVector EffectBaseScale;
    float SoundBaseVolume;

    // Counters already taken off, for when Consume Counters is off
    TSet<TWeakObjectPtr<AActor>> CountedCounters;

    FTimerHandle DamageTimerHandle;

    FTimerHandle CounterTimerHandle;

    // Hurts everyone inside
    void DamageInside();

    // Weakens it for each new counter inside the area
    void CheckCounters();

    // Sets strength, refreshes the effect, sound and light, and clears it at 0
    void SetStrength(float NewStrength);

    // Scales the effect and light to the current strength
    void UpdateVisuals();

    // Puts it out, frees the way and tells the game mode
    void Clear();

    // True if this actor is one of the Countered By classes
    bool IsCounter(const AActor* Actor) const;

    // True if this actor is one of the Damaged Classes, or any pawn when that list is empty
    bool IsDamaged(const AActor* Actor) const;
};
