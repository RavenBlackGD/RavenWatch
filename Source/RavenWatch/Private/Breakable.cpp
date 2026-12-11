// Fill out your copyright notice in the Description page of Project Settings.

#include "Breakable.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"

// Sets default values
ABreakable::ABreakable()
{
    PrimaryActorTick.bCanEverTick = false;

    ScaleRange = FFloatInterval(0.9f, 1.1f);
    MaxYawJitter = 0.0f;
    bFitBlockerToMesh = true;
    BlockerExtent = FVector(100.0f, 100.0f, 100.0f);
    MaxHealth = 100.0f;
    ForceHoldTime = 0.0f;
    ForcePrompt = NSLOCTEXT("Breakable", "ForcePrompt", "Force open");
    HintPrompt = NSLOCTEXT("Breakable", "HintPrompt", "Blocked");
    BreakEffect = nullptr;
    BreakSound = nullptr;
    BrokenLifeSpan = 0.0f;
    bBrokenBlocks = false;
    BrokenCollisionProfile.Name = UCollisionProfile::BlockAllDynamic_ProfileName;

    Health = MaxHealth;
    bBroken = false;
    LookIndex = INDEX_NONE;

    // The actor sits on the ground at the middle of its base
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

    // Blocks like a wall and cuts the navmesh. Shots and the shockwave overlap it, so they still land.
    Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
    Blocker->SetupAttachment(GetRootComponent());
    Blocker->SetBoxExtent(BlockerExtent);
    Blocker->SetRelativeLocation(FVector(0.0f, 0.0f, BlockerExtent.Z));
    Blocker->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Blocker->SetGenerateOverlapEvents(true);
    Blocker->bDynamicObstacle = true;
    Blocker->SetCanEverAffectNavigation(true);

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
}

// Called when the game starts or when spawned
void ABreakable::BeginPlay()
{
    Super::BeginPlay();

    Health = MaxHealth;
    PickLook();

    InteractionData.InteractionName = ForceHoldTime > 0.0f ? ForcePrompt : HintPrompt;
    InteractionData.InteractionDuration = ForceHoldTime;

    Blocker->OnComponentBeginOverlap.AddDynamic(this, &ABreakable::HandleTouch);
}

void ABreakable::UseLook(const FBreakableLook& Look, const FVector& Scale)
{
    Looks = { Look };
    LookScale = Scale;
    ScaleRange = FFloatInterval(1.0f, 1.0f);
    MaxYawJitter = 0.0f;
}

void ABreakable::PickLook()
{
    if (Looks.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("Breakable: %s has no Looks, so nothing shows."), *GetName());
        return;
    }

    FRandomStream Stream(GetTypeHash(GetActorLocation().GridSnap(1.0f)));
    LookIndex = Stream.RandRange(0, Looks.Num() - 1);
    const FBreakableLook& Look = Looks[LookIndex];

    const float Scale = Stream.FRandRange(ScaleRange.Min, ScaleRange.Max);
    AddActorWorldRotation(FRotator(0.0f, Stream.FRandRange(-MaxYawJitter, MaxYawJitter), 0.0f));

    Mesh->SetStaticMesh(Look.Intact);
    Mesh->SetRelativeScale3D(LookScale * Scale);

    FVector Extent = BlockerExtent;
    if (Look.Intact)
    {
        // Centres the mesh over the actor and stands its base on the ground
        const FBox Bounds = Look.Intact->GetBoundingBox();
        Mesh->SetRelativeLocation(FVector(-Bounds.GetCenter().X, -Bounds.GetCenter().Y, -Bounds.Min.Z) * LookScale * Scale);
        if (bFitBlockerToMesh)
        {
            Extent = Bounds.GetExtent() * LookScale * Scale;
        }
    }

    Blocker->SetBoxExtent(Extent);
    Blocker->SetRelativeLocation(FVector(0.0f, 0.0f, Extent.Z));
}

float ABreakable::GetHealthRatio() const
{
    return MaxHealth > 0.0f ? Health / MaxHealth : 0.0f;
}

float ABreakable::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (bBroken)
    {
        return 0.0f;
    }

    Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

    float Scale = 1.0f;
    if (BrokenBy.Num() > 0)
    {
        const FBreakableHit* Hit = FindHit(DamageCauser);
        Scale = Hit ? Hit->DamageScale : 0.0f;
    }

    const float Taken = DamageAmount * Scale;
    if (Taken > 0.0f)
    {
        Hurt(Taken);
    }
    return Taken;
}

void ABreakable::HandleTouch(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
    int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    if (bBroken || !OtherActor || Touched.Contains(OtherActor))
    {
        return;
    }

    const FBreakableHit* Hit = FindHit(OtherActor);
    if (!Hit || Hit->TouchDamage <= 0.0f)
    {
        return;
    }

    Touched.Add(OtherActor);
    Hurt(Hit->TouchDamage);
}

const FBreakableHit* ABreakable::FindHit(const AActor* Actor) const
{
    if (!Actor)
    {
        return nullptr;
    }
    for (const FBreakableHit& Hit : BrokenBy)
    {
        if (Hit.Class && Actor->IsA(Hit.Class))
        {
            return &Hit;
        }
    }
    return nullptr;
}

void ABreakable::Hurt(float Amount)
{
    Health = FMath::Max(0.0f, Health - Amount);
    if (Health <= 0.0f)
    {
        Break();
    }
}

void ABreakable::Break()
{
    if (bBroken)
    {
        return;
    }
    bBroken = true;
    Health = 0.0f;

    // Frees the way for the player, survivors and the navmesh
    Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Blocker->SetCanEverAffectNavigation(false);
    EndFocus();

    const FBreakableLook* Look = Looks.IsValidIndex(LookIndex) ? &Looks[LookIndex] : nullptr;
    if (Look && Look->Broken)
    {
        Mesh->SetStaticMesh(Look->Broken);
        Mesh->AddRelativeLocation(Look->BrokenOffset);
        Mesh->AddRelativeRotation(Look->BrokenRotation);

        // What is left blocks with its own shape and the navmesh is cut around it
        if (bBrokenBlocks)
        {
            Mesh->SetCollisionProfileName(BrokenCollisionProfile.Name);
            Mesh->SetCanEverAffectNavigation(true);
        }
    }
    else
    {
        Mesh->SetVisibility(false);
    }

    const FVector Centre = Blocker->GetComponentLocation();
    if (BreakEffect)
    {
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BreakEffect, Centre, GetActorRotation());
    }
    if (BreakSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, BreakSound, Centre);
    }

    OnBroken.Broadcast(this);

    if (BrokenLifeSpan > 0.0f)
    {
        SetLifeSpan(BrokenLifeSpan);
    }
}

void ABreakable::BeginFocus()
{
    if (!bBroken)
    {
        Mesh->SetRenderCustomDepth(true);
    }
}

void ABreakable::EndFocus()
{
    Mesh->SetRenderCustomDepth(false);
}

void ABreakable::BeginInteract()
{
}

void ABreakable::EndInteract()
{
    // The player let go of the key. BasePlayer already cancels the hold timer.
}

void ABreakable::Interact()
{
    // Hold finished. Does nothing on blockers that can't be forced, which only show the hint.
    if (bBroken || ForceHoldTime <= 0.0f)
    {
        return;
    }
    Break();
}
