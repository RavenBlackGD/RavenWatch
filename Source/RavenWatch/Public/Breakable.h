// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableObjectInterface.h"
#include "Engine/CollisionProfile.h"
#include "Breakable.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UNiagaraSystem;
class USoundBase;
class ABreakable;

// One way this blocker can look, before and after it breaks
USTRUCT(BlueprintType)
struct FBreakableLook
{
    GENERATED_BODY()

    // What stands in the way
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    TObjectPtr<UStaticMesh> Intact;

    // What is left once broken, like a flattened heap. Empty leaves nothing.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    TObjectPtr<UStaticMesh> Broken;

    // Moves the broken mesh, like a door falling inward
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    FVector BrokenOffset = FVector::ZeroVector;

    // Turns the broken mesh, like a door lying flat
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    FRotator BrokenRotation = FRotator::ZeroRotator;
};

// Something that can break this blocker, and how much it counts for
USTRUCT(BlueprintType)
struct FBreakableHit
{
    GENERATED_BODY()

    // Anything of this class, like bullets or the Dysfoam shockwave
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hit)
    TSubclassOf<AActor> Class;

    // Damage it deals is multiplied by this. 0 ignores its damage.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hit, meta = (ClampMin = "0.0"))
    float DamageScale = 1.0f;

    // Damage taken once each time it touches, for things that push instead of hurting, like the shockwave
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Hit, meta = (ClampMin = "0.0"))
    float TouchDamage = 0.0f;
};

// Fires once when it breaks
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBreakableBroken, ABreakable*, Breakable);

// Something blocking the way until it is broken, like a heap of rubble or a stuck door.
// Make a Blueprint for each kind and set its looks and what breaks it there.
UCLASS()
class RAVENWATCH_API ABreakable : public AActor, public IInteractableObjectInterface
{
    GENERATED_BODY()

public:
    // Sets default values for this actor's properties
    ABreakable();

    // The game mode and anything trapped behind it listen to this
    UPROPERTY(BlueprintAssignable, Category = Breakable)
    FBreakableBroken OnBroken;

    // True once broken
    UFUNCTION(BlueprintPure, Category = Breakable)
    bool IsBroken() const { return bBroken; }

    // Current health divided by Max Health
    UFUNCTION(BlueprintPure, Category = Breakable)
    float GetHealthRatio() const;

    // Breaks it right away
    UFUNCTION(BlueprintCallable, Category = Breakable)
    void Break();

    // Uses this look, stretched by Scale, instead of picking one. Call before the actor finishes spawning.
    void UseLook(const FBreakableLook& Look, const FVector& Scale);

    // Only counts damage from the Broken By classes
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    virtual void BeginFocus() override;

    virtual void EndFocus() override;

    virtual void BeginInteract() override;

    virtual void EndInteract() override;

    // Holding the key long enough forces it open, when Force Hold Time is above 0
    virtual void Interact() override;

protected:
    // Called when the game starts or when spawned
    virtual void BeginPlay() override;

    // Blocks the player, survivors and the navmesh until broken. Shots and the shockwave land on it.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Breakable)
    UBoxComponent* Blocker;

    // What it looks like. Has no collision of its own.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Breakable)
    UStaticMeshComponent* Mesh;

    // One is picked for each blocker, so neighbours don't match
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    TArray<FBreakableLook> Looks;

    // Each blocker is scaled by a value picked between these
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look)
    FFloatInterval ScaleRange;

    // Turns each blocker a random amount up to this many degrees either way
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Look, meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float MaxYawJitter;

    // Sizes the blocker box to the picked mesh. Off uses Blocker Extent.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Breakable)
    bool bFitBlockerToMesh;

    // Half the size of the blocker box in cm, when Fit Blocker To Mesh is off
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Breakable, meta = (EditCondition = "!bFitBlockerToMesh"))
    FVector BlockerExtent;

    // Damage it takes before breaking
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Breakable, meta = (ClampMin = "1.0"))
    float MaxHealth;

    // What can break it. Empty lets any damage count.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Breakable)
    TArray<FBreakableHit> BrokenBy;

    // Seconds the player holds the key to force it. 0 means it can't be forced.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Force, meta = (ClampMin = "0.0"))
    float ForceHoldTime;

    // Shown after the key on the HUD when it can be forced, like Force the door
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Force)
    FText ForcePrompt;

    // Shown on the HUD when it can't be forced, as a hint, like Break it with the shockwave
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Force)
    FText HintPrompt;

    // Plays once where it breaks, like dust. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Broken)
    UNiagaraSystem* BreakEffect;

    // Plays once when it breaks, like a crash. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Broken)
    USoundBase* BreakSound;

    // Seconds what is left stays once broken. 0 keeps it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Broken, meta = (ClampMin = "0.0"))
    float BrokenLifeSpan;

    // The broken mesh blocks with its own shape, so what is left, like the wall around a doorway, stays solid
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Broken)
    bool bBrokenBlocks;

    // What the broken mesh blocks when Broken Blocks is on
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Broken, meta = (EditCondition = "bBrokenBlocks"))
    FCollisionProfileName BrokenCollisionProfile;

private:

    // Current health, from 0 to Max Health
    UPROPERTY(VisibleInstanceOnly, Category = Breakable)
    float Health;

    // True once broken
    bool bBroken;

    // The look picked for this blocker
    int32 LookIndex;

    // Stretch on each axis on top of the picked scale, from Use Look
    FVector LookScale = FVector::OneVector;

    // Touchers already counted, so one shockwave only counts once
    TSet<TWeakObjectPtr<AActor>> Touched;

    // Picks a look, scale and turn from its position, so the same level always gets the same blockers
    void PickLook();

    // Takes Amount off and breaks it at 0
    void Hurt(float Amount);

    // The Broken By entry for this actor, or null when it can't break it
    const FBreakableHit* FindHit(const AActor* Actor) const;

    UFUNCTION()
    void HandleTouch(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
