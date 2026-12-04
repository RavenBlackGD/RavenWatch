// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ChainGate.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FChainGateEntered);

// Closes the way from a mission's area into the chained mission's area. The level generator places one wherever two areas meet, facing into the later one.
// Opens when the mission before it is complete. Make a Blueprint child to give it a mesh and an opening effect.
UCLASS()
class RAVENWATCH_API AChainGate : public AActor
{
    GENERATED_BODY()

public:

    AChainGate();

    // Sizes the blocker and the entry trigger to one cell. The generator calls this after placing the gate.
    void FitToCell(float CellSize);

    // Lets the player through. Only works once.
    UFUNCTION(BlueprintCallable, Category = Gate)
    void Open();

    UFUNCTION(BlueprintPure, Category = Gate)
    bool IsOpen() const { return bOpen; }

    // Fires once, the first time the player steps into the next area's start cell after the gate opens
    UPROPERTY(BlueprintAssignable, Category = Gate)
    FChainGateEntered OnPlayerEnteredArea;

protected:

    virtual void BeginPlay() override;

    // For the Blueprint child: play the opening animation, sound or effect
    UFUNCTION(BlueprintImplementableEvent, Category = Gate)
    void OnGateOpened();

    // Stops the player. Spans the whole cell edge, so it works with any street width.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UBoxComponent> Blocker;

    // Covers the next area's start cell. Reaching it starts the next mission.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UBoxComponent> EntryTrigger;

    // What the player sees. Pick the mesh and material in the Blueprint child. It has no collision; the Blocker does that.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> GateMesh;

    // On: the mesh is stretched to cover the Blocker exactly, whatever size it was made at. Off: it keeps the scale set in the Blueprint.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Gate)
    bool bStretchMeshToBlocker = true;

    // How thick the blocker is, in cm
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Gate, meta = (ClampMin = "1.0"))
    float BlockerThickness = 50.0f;

    // How tall the blocker and the trigger are, in cm
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Gate, meta = (ClampMin = "100.0"))
    float Height = 1000.0f;

    // Hide the whole gate when it opens. Turn off if the Blueprint plays its own opening.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Gate)
    bool bHideWhenOpen = true;

private:

    UFUNCTION()
    void OnEntryOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    bool bOpen = false;
    bool bEntered = false;
};