// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExitZone.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class AExitZone;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FExitZoneReached, AExitZone*, Zone);

// The place the player must reach on a Reach the Exit mission, or lead survivors to on an Escort mission. A mission's spawn rule places it on a marker.
// It stands on the floor with the marker at its middle. Make a Blueprint child to give it a mesh.
UCLASS()
class RAVENWATCH_API AExitZone : public AActor
{
    GENERATED_BODY()

public:

    AExitZone();

    // Fires each time the player steps into the zone
    UPROPERTY(BlueprintAssignable, Category = Exit)
    FExitZoneReached OnPlayerReached;

    // True while the player is standing in the zone
    UFUNCTION(BlueprintPure, Category = Exit)
    bool IsPlayerInside() const;

    // True while this actor is standing in the zone
    UFUNCTION(BlueprintPure, Category = Exit)
    bool IsActorInside(const AActor* Actor) const;

protected:

    virtual void BeginPlay() override;

    virtual void OnConstruction(const FTransform& Transform) override;

    // Notices the player. Sized from Zone Size.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Exit)
    TObjectPtr<UBoxComponent> Trigger;

    // What the player sees. Pick the mesh and material in the Blueprint child. It has no collision.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Exit)
    TObjectPtr<UStaticMeshComponent> ZoneMesh;

    // Width, depth and height of the zone in cm
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Exit, meta = (ClampMin = "50.0"))
    FVector ZoneSize = FVector(1000.0f, 1000.0f, 400.0f);

    // On: the mesh is stretched to fill the zone exactly, whatever size it was made at. Off: it keeps the scale set in the Blueprint.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Exit)
    bool bStretchMeshToZone = true;

private:

    UFUNCTION()
    void OnTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    // Sizes the trigger and the mesh to Zone Size, standing on the floor
    void FitToSize();
};
