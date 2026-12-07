#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "InputCoreTypes.h"
#include "KeyUISet.generated.h"

class UTexture2D;

// One shared list of which picture to show for each key
UCLASS(BlueprintType)
class RAVENWATCH_API UKeyUISet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Icons")
	TMap<FKey, TObjectPtr<UTexture2D>> Icons;
};