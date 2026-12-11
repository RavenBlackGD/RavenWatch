// Fill out your copyright notice in the Description page of Project Settings.

#include "HazardZone.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"

// Sets default values
AHazardZone::AHazardZone()
{
    PrimaryActorTick.bCanEverTick = true;

    MaxStrength = 100.0f;
    AreaExtent = FVector(150.0f, 150.0f, 120.0f);
    bBlocksPawns = false;
    bCountsForObjective = true;
    CounterStrength = 20.0f;
    bConsumeCounters = true;
    CounterCheckInterval = 0.1f;
    RegrowDelay = 4.0f;
    RegrowRate = 5.0f;
    DamagePerSecond = 10.0f;
    DamageInterval = 0.5f;
    MinVisualScale = 0.3f;
    GlowIntensity = 5000.0f;
    GlowFlicker = 0.25f;
    FlickerSpeed = 8.0f;
    ClearedEffect = nullptr;
    ClearedSound = nullptr;
    SoundFadeTime = 1.0f;
    ClearedLifeSpan = 6.0f;

    Strength = MaxStrength;
    bCleared = false;
    LastCounterTime = 0.0f;
    FlickerSeed = 0.0f;
    EffectBaseScale = FVector::OneVector;
    SoundBaseVolume = 1.0f;

    // Only pawns overlap the area. Counters are found with a query instead, so bullets fly straight through.
    Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
    SetRootComponent(Area);
    Area->SetBoxExtent(AreaExtent);
    Area->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Area->SetCollisionObjectType(ECC_WorldDynamic);
    Area->SetCollisionResponseToAllChannels(ECR_Ignore);
    Area->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Area->SetGenerateOverlapEvents(true);
    Area->SetCanEverAffectNavigation(false);

    // Off until Begin Play, and only turned on when Blocks Pawns is set
    Wall = CreateDefaultSubobject<UBoxComponent>(TEXT("Wall"));
    Wall->SetupAttachment(Area);
    Wall->SetBoxExtent(AreaExtent);
    Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wall->SetCollisionObjectType(ECC_WorldDynamic);
    Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
    Wall->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    Wall->SetGenerateOverlapEvents(false);
    Wall->bDynamicObstacle = true;
    Wall->SetCanEverAffectNavigation(false);

    Effect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Effect"));
    Effect->SetupAttachment(Area);
    Effect->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    Sound = CreateDefaultSubobject<UAudioComponent>(TEXT("Sound"));
    Sound->SetupAttachment(Area);

    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(Area);
    Glow->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
    Glow->SetLightColor(FLinearColor(1.0f, 0.55f, 0.25f));
    Glow->SetAttenuationRadius(800.0f);
    Glow->SetCastShadows(false);
}

void AHazardZone::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Keeps the boxes matching Area Extent while it is edited
    Area->SetBoxExtent(AreaExtent);
    Wall->SetBoxExtent(AreaExtent);
}

// Called when the game starts or when spawned
void AHazardZone::BeginPlay()
{
    Super::BeginPlay();

    Strength = MaxStrength;
    LastCounterTime = GetWorld()->GetTimeSeconds();
    FlickerSeed = FMath::FRandRange(0.0f, 100.0f);
    EffectBaseScale = Effect->GetRelativeScale3D();
    SoundBaseVolume = Sound->VolumeMultiplier;

    if (bBlocksPawns)
    {
        Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Wall->SetCanEverAffectNavigation(true);
    }

    if (CounteredBy.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("HazardZone: %s has nothing in Countered By, so it can never be cleared."), *GetName());
    }

    FTimerManager& Timers = GetWorldTimerManager();
    Timers.SetTimer(DamageTimerHandle, this, &AHazardZone::DamageInside, DamageInterval, true);
    Timers.SetTimer(CounterTimerHandle, this, &AHazardZone::CheckCounters, CounterCheckInterval, true);

    UpdateVisuals();
}

float AHazardZone::GetStrengthRatio() const
{
    return MaxStrength > 0.0f ? Strength / MaxStrength : 0.0f;
}

void AHazardZone::Weaken(float Amount)
{
    if (bCleared || Amount <= 0.0f)
    {
        return;
    }

    LastCounterTime = GetWorld()->GetTimeSeconds();
    SetStrength(Strength - Amount);
}

void AHazardZone::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (bCleared)
    {
        return;
    }

    // Grows back once nothing has landed in it for a while
    const float Now = GetWorld()->GetTimeSeconds();
    if (RegrowDelay > 0.0f && RegrowRate > 0.0f && Strength < MaxStrength && Now - LastCounterTime >= RegrowDelay)
    {
        SetStrength(Strength + RegrowRate * DeltaSeconds);
    }

    // Smooth random flicker on top of the brightness for the current strength
    if (GlowFlicker > 0.0f)
    {
        const float Noise = FMath::PerlinNoise1D((Now + FlickerSeed) * FlickerSpeed);
        const float Scale = FMath::Lerp(MinVisualScale, 1.0f, GetStrengthRatio());
        Glow->SetIntensity(GlowIntensity * Scale * (1.0f - GlowFlicker * (0.5f + 0.5f * Noise)));
    }
}

void AHazardZone::DamageInside()
{
    if (bCleared || DamagePerSecond <= 0.0f)
    {
        return;
    }

    const float Amount = DamagePerSecond * DamageInterval * GetStrengthRatio();
    if (Amount <= 0.0f)
    {
        return;
    }

    TArray<AActor*> Inside;
    Area->GetOverlappingActors(Inside, APawn::StaticClass());
    for (AActor* Actor : Inside)
    {
        if (IsDamaged(Actor))
        {
            UGameplayStatics::ApplyDamage(Actor, Amount, nullptr, this, nullptr);
        }
    }
}

void AHazardZone::CheckCounters()
{
    if (bCleared || CounteredBy.Num() == 0)
    {
        return;
    }

    // Anything moving inside the box, whatever it is set to collide with
    TArray<FOverlapResult> Hits;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HazardCounters), false, this);
    GetWorld()->OverlapMultiByObjectType(Hits, Area->GetComponentLocation(), Area->GetComponentQuat(),
        FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), Area->GetCollisionShape(), Params);

    TSet<AActor*> Seen;
    int32 Landed = 0;
    for (const FOverlapResult& Hit : Hits)
    {
        AActor* Actor = Hit.GetActor();
        if (!Actor || Seen.Contains(Actor) || !IsCounter(Actor))
        {
            continue;
        }
        Seen.Add(Actor);

        if (bConsumeCounters)
        {
            Actor->Destroy();
        }
        else if (CountedCounters.Contains(Actor))
        {
            continue;
        }
        else
        {
            CountedCounters.Add(Actor);
        }
        ++Landed;
    }

    if (Landed > 0)
    {
        Weaken(Landed * CounterStrength);
    }
}

void AHazardZone::SetStrength(float NewStrength)
{
    NewStrength = FMath::Clamp(NewStrength, 0.0f, MaxStrength);
    if (FMath::IsNearlyEqual(NewStrength, Strength))
    {
        return;
    }

    Strength = NewStrength;
    UpdateVisuals();
    OnStrengthChanged.Broadcast(this, GetStrengthRatio());

    if (Strength <= 0.0f)
    {
        Clear();
    }
}

void AHazardZone::UpdateVisuals()
{
    const float Scale = FMath::Lerp(MinVisualScale, 1.0f, GetStrengthRatio());
    Effect->SetRelativeScale3D(EffectBaseScale * Scale);
    Sound->SetVolumeMultiplier(SoundBaseVolume * Scale);
    Glow->SetIntensity(GlowIntensity * Scale);
}

void AHazardZone::Clear()
{
    if (bCleared)
    {
        return;
    }
    bCleared = true;
    Strength = 0.0f;

    GetWorldTimerManager().ClearTimer(DamageTimerHandle);
    GetWorldTimerManager().ClearTimer(CounterTimerHandle);
    SetActorTickEnabled(false);

    // Frees the way for the player, survivors and the navmesh
    Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wall->SetCanEverAffectNavigation(false);

    // Lets the flames die out instead of vanishing
    Effect->Deactivate();
    Sound->FadeOut(SoundFadeTime, 0.0f);
    Glow->SetVisibility(false);

    if (ClearedEffect)
    {
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ClearedEffect, GetActorLocation(), GetActorRotation());
    }
    if (ClearedSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, ClearedSound, GetActorLocation());
    }

    OnHazardCleared.Broadcast(this);

    if (ClearedLifeSpan > 0.0f)
    {
        SetLifeSpan(ClearedLifeSpan);
    }
}

bool AHazardZone::IsCounter(const AActor* Actor) const
{
    for (const TSubclassOf<AActor>& Class : CounteredBy)
    {
        if (Class && Actor->IsA(Class))
        {
            return true;
        }
    }
    return false;
}

bool AHazardZone::IsDamaged(const AActor* Actor) const
{
    if (DamagedClasses.Num() == 0)
    {
        return true;
    }
    for (const TSubclassOf<AActor>& Class : DamagedClasses)
    {
        if (Class && Actor->IsA(Class))
        {
            return true;
        }
    }
    return false;
}
