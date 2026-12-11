
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Equipment/EquipmentTypes.h"
#include "EquipmentStatMetadata.generated.h"

UENUM(BlueprintType)
enum class EEquipmentValueFormat : uint8
{
    Flat,
    Percentage
};

struct FEquipmentStatMetadata
{
    const TCHAR* DisplayName;
    EEquipmentValueFormat Format;
};

UCLASS()
class RAVENWATCH_API UEquipmentStatMetadataLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    static FEquipmentStatMetadata GetStatMetadata(EEquipmentStat Stat);

    UFUNCTION(BlueprintPure, Category = "Equipment|Formatting")
    static FText FormatEquipmentModifier(const FEquipmentModifier& Modifier);
};
