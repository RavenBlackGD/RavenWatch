// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableObjectInterface.h"
#include "InteriorDoor.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class USoundBase;

// A hinged door the player opens and shuts with the interact key. The leaf always swings away from whoever opens it.
// Place it in the middle of the doorway on the floor; either side can face +X. Make a Blueprint and set the leaf mesh and timing there.
UCLASS()
class RAVENWATCH_API AInteriorDoor : public AActor, public IInteractableObjectInterface
{
    GENERATED_BODY()

public:
    AInteriorDoor();

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    virtual void BeginFocus() override;
    virtual void EndFocus() override;
    virtual void BeginInteract() override;
    virtual void EndInteract() override;

    // Opens a shut door and shuts an open one. Pressing again while it moves sends it back the other way.
    virtual void Interact() override;

    // True when it is open or opening
    UFUNCTION(BlueprintPure, Category = Door)
    bool IsOpen() const { return bTargetOpen; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Door)
    TObjectPtr<USceneComponent> Root;

    // Its pivot sits on the hinge edge and it reaches along Y, either way, when shut
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Door)
    TObjectPtr<UStaticMeshComponent> Leaf;

    // Catches the interact trace across the doorway, open or shut. Blocks nothing else.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Door)
    TObjectPtr<UBoxComponent> InteractZone;

    // Where the hinge sits, measured from the middle of the doorway
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    FVector HingeOffset;

    // How far the leaf swings, in degrees
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door, meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float OpenAngle;

    // Seconds to open or shut
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door, meta = (ClampMin = "0.01"))
    float MoveTime;

    // Shuts itself this many seconds after it finishes opening. Zero leaves it open.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door, meta = (ClampMin = "0.0"))
    float AutoCloseDelay;

    // How far out from the doorway on each side the interact zone reaches
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door, meta = (ClampMin = "0.0"))
    float InteractDepth;

    // Shown after the key on the HUD
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    FText OpenPrompt;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    FText ClosePrompt;

    // Starts the level open instead of shut
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    bool bStartOpen;

    // Play as it starts to open and to shut. Either can be empty.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    TObjectPtr<USoundBase> OpenSound;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Door)
    TObjectPtr<USoundBase> CloseSound;

private:
    bool bTargetOpen;

    // 0 shut, 1 open
    float Progress;

    // Which way the leaf swings this time: +1 toward -X, -1 toward +X
    float SwingSign;

    FTimerHandle AutoCloseTimer;

    // Sends the door open or shut and starts it moving
    void MoveTo(bool bOpen);

    void AutoClose();

    // Turns the leaf about its hinge for this much open
    void PlaceLeaf(float Alpha);

    // Sizes the interact zone to the shut leaf
    void FitInteractZone();
};
