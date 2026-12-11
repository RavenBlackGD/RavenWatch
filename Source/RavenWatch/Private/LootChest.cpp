// Fill out your copyright notice in the Description page of Project Settings.

#include "LootChest.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Equipment/EquipmentPickup.h"
#include "PotionPickup.h"
#include "Kismet/GameplayStatics.h"

ALootChest::ALootChest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    OpenHoldTime = 1.5f;
    OpenPrompt = NSLOCTEXT("LootChest", "Open", "Open");
    LidOpenRotation = FRotator(100.0f, 0.0f, 0.0f);
    LidOpenTime = 0.6f;
    OpenSound = nullptr;
    DropCount = FInt32Interval(1, 2);
    DropOffset = FVector(90.0f, 0.0f, 40.0f);
    DropSpread = 40.0f;
    bOpened = false;
    LidTime = 0.0f;

    Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->SetBoxExtent(FVector(50.0f, 35.0f, 35.0f));
    Collision->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);

    // Looks only. The box does the blocking.
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(Collision);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
    Lid->SetupAttachment(Body);
    Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ALootChest::BeginPlay()
{
    Super::BeginPlay();
    LidShut = Lid->GetRelativeRotation();
    InteractionData.InteractionName = OpenPrompt;
    InteractionData.InteractionDuration = OpenHoldTime;
}

void ALootChest::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Eases the lid up, then drops the loot once it's open
    LidTime += DeltaTime;
    const float Alpha = FMath::Clamp(LidTime / LidOpenTime, 0.0f, 1.0f);
    Lid->SetRelativeRotation(LidShut + LidOpenRotation * FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 2.0f));
    if (Alpha >= 1.0f)
    {
        SetActorTickEnabled(false);
        DropLoot();
    }
}

void ALootChest::BeginFocus()
{
    // An open chest has nothing left, so no outline
    if (!bOpened)
    {
        Body->SetRenderCustomDepth(true);
        Lid->SetRenderCustomDepth(true);
    }
}

void ALootChest::EndFocus()
{
    Body->SetRenderCustomDepth(false);
    Lid->SetRenderCustomDepth(false);
}

void ALootChest::BeginInteract()
{
}

void ALootChest::EndInteract()
{
    // The player let go of the key. BasePlayer already cancels the hold timer.
}

void ALootChest::Interact()
{
    if (bOpened)
    {
        return;
    }
    bOpened = true;
    EndFocus();

    // Nothing left to hold for
    InteractionData.InteractionName = FText::GetEmpty();
    InteractionData.InteractionDuration = 0.0f;

    if (OpenSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, OpenSound, GetActorLocation());
    }
    LidTime = 0.0f;
    SetActorTickEnabled(true);
}

const FGearDropEntry* ALootChest::ChooseDrop() const
{
    float TotalWeight = 0.0f;
    for (const FGearDropEntry& Entry : DropTable)
    {
        TotalWeight += (Entry.Mesh && Entry.DropWeight > 0.0f) ? Entry.DropWeight : 0.0f;
    }

    float Roll = FMath::FRandRange(0.0f, TotalWeight);
    for (const FGearDropEntry& Entry : DropTable)
    {
        if (!Entry.Mesh || Entry.DropWeight <= 0.0f)
        {
            continue;
        }
        Roll -= Entry.DropWeight;
        if (Roll <= 0.0f)
        {
            return &Entry;
        }
    }
    return nullptr;
}

void ALootChest::DropLoot()
{
    UWorld* World = GetWorld();
    const int32 Count = FMath::RandRange(DropCount.Min, FMath::Max(DropCount.Min, DropCount.Max));

    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FGearDropEntry* Chosen = ChooseDrop();
        if (Chosen == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("LootChest: %s has no weighted drop. Nothing dropped."), *GetName());
            return;
        }

        const FVector2D Scatter = FMath::RandPointInCircle(DropSpread);
        const FTransform SpawnTransform(GetActorRotation(), GetActorTransform().TransformPosition(DropOffset) + FVector(Scatter, 0.0f));

        if (Chosen->Kind == EEnemyDropKind::Potion)
        {
            if (PotionClass == nullptr)
            {
                UE_LOG(LogTemp, Warning, TEXT("LootChest: PotionClass is none. No potion dropped."));
                continue;
            }
            if (APotionPickup* Potion = World->SpawnActorDeferred<APotionPickup>(PotionClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
            {
                Potion->PrepareDrop(Chosen->Mesh, Chosen->Effect, Chosen->HealAmount, Chosen->SpeedMultiplier, Chosen->EffectDuration, Chosen->ManaAmount);
                Potion->FinishSpawning(SpawnTransform);
            }
            continue;
        }

        if (DropClass == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("LootChest: DropClass is none. No item dropped."));
            continue;
        }
        if (AEquipmentPickup* Gear = World->SpawnActorDeferred<AEquipmentPickup>(DropClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
        {
            Gear->PrepareDrop(Chosen->Mesh, Chosen->Slot, Chosen->ItemName, Chosen->Icon);
            Gear->FinishSpawning(SpawnTransform);
        }
    }
}
