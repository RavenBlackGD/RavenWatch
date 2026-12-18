// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableObjectInterface.h"
#include "YardGate.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class USoundBase;

// A compound gate the player opens and shuts with the interact key. Two leaves slide apart behind the fence and two barrier arms lift.
// Place it on the fence line in the middle of the opening with +X facing the street. Make a Blueprint and set its meshes and timing there.
UCLASS()
class RAVENWATCH_API AYardGate : public AActor, public IInteractableObjectInterface
{
    GENERATED_BODY()

public:
    AYardGate();

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    virtual void BeginFocus() override;
    virtual void EndFocus() override;
    virtual void BeginInteract() override;
    virtual void EndInteract() override;

    // Opens a shut gate and shuts an open one. Pressing again while it moves sends it back the other way.
    virtual void Interact() override;

    // True when it is open or opening
    UFUNCTION(BlueprintPure, Category = Gate)
    bool IsOpen() const { return bTargetOpen; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<USceneComponent> Root;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> LeafLeft;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> LeafRight;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> BarrierBaseLeft;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> BarrierBaseRight;

    // Its pivot sits on the hinge
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> BarrierArmLeft;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UStaticMeshComponent> BarrierArmRight;

    // Catches the interact trace across the whole opening, open or shut. Blocks nothing else.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<UBoxComponent> InteractZone;

    // How high the interact zone reaches
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate, meta = (ClampMin = "0.0"))
    float InteractHeight;

    // Width of the gap between the gate posts that the leaves close
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate, meta = (ClampMin = "0.0"))
    float OpeningWidth;

    // How far in from the fence line the leaves run, so they slide behind the fence
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    float LeafInset;

    // How far past the opening's edge an open leaf comes to rest
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    float LeafParkGap;

    // How far in from the fence line the barriers stand
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    float BarrierInset;

    // How far out from the opening's edge each barrier's housing stands
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    float BarrierSideGap;

    // Where the arm's hinge sits on the housing
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    FVector BarrierHinge;

    // How far the arms lift, in degrees
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier, meta = (ClampMin = "0.0", ClampMax = "90.0"))
    float BarrierLiftAngle;

    // Seconds to open or shut
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate, meta = (ClampMin = "0.01"))
    float MoveTime;

    // Shown after the key on the HUD
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    FText OpenPrompt;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    FText ClosePrompt;

    // Starts the level open instead of shut
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    bool bStartOpen;

    // Plays each time it starts to move. Can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Gate)
    TObjectPtr<USoundBase> MoveSound;

private:
    bool bTargetOpen;

    // 0 shut, 1 open
    float Progress;

    // Puts the leaves and arms where they belong at this much open
    void PlaceParts(float Alpha);

    // Sizes the interact zone to the opening
    void FitInteractZone();
};
