
#include "EquipmentStatMetadata.h"

FEquipmentStatMetadata UEquipmentStatMetadataLibrary::GetStatMetadata(EEquipmentStat Stat)
{
    switch (Stat)
    {
    case EEquipmentStat::Strength: return { TEXT("Strength"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::Dexterity: return { TEXT("Dexterity"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::Intelligence: return { TEXT("Intelligence"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::MaxHealth: return { TEXT("Max Health"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::MaxMana: return { TEXT("Max Mana"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::Armor: return { TEXT("Armor"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::MovementSpeed: return { TEXT("Movement Speed"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::AttackDamage: return { TEXT("Physical Damage"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::AttackSpeed: return { TEXT("Attack Speed"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::CriticalChance: return { TEXT("Critical Chance"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::CriticalDamage: return { TEXT("Critical Damage"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::FlatFireDamage: return { TEXT("Fire Damage"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::FlatColdDamage: return { TEXT("Cold Damage"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::FlatLightningDamage: return { TEXT("Lightning Damage"), EEquipmentValueFormat::Flat };
    case EEquipmentStat::IncreasedPhysicalDamage: return { TEXT("Increased Physical Damage"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::IncreasedFireDamage: return { TEXT("Increased Fire Damage"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::IncreasedColdDamage: return { TEXT("Increased Cold Damage"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::IncreasedLightningDamage: return { TEXT("Increased Lightning Damage"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::FireResistance: return { TEXT("Fire Resistance"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::ColdResistance: return { TEXT("Cold Resistance"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::LightningResistance: return { TEXT("Lightning Resistance"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::PhysicalPenetration: return { TEXT("Physical Penetration"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::FirePenetration: return { TEXT("Fire Penetration"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::ColdPenetration: return { TEXT("Cold Penetration"), EEquipmentValueFormat::Percentage };
    case EEquipmentStat::LightningPenetration: return { TEXT("Lightning Penetration"), EEquipmentValueFormat::Percentage };
    default: return { TEXT("Unknown Stat"), EEquipmentValueFormat::Flat };
    }
}

FText UEquipmentStatMetadataLibrary::FormatEquipmentModifier(const FEquipmentModifier& Modifier)
{
    const FEquipmentStatMetadata Metadata = GetStatMetadata(Modifier.Stat);
    const FString Sign = Modifier.Value >= 0.0f ? TEXT("+") : TEXT("");
    const FString Value = FString::Printf(TEXT("%.0f"), Modifier.Value);
    const TCHAR* Suffix = Metadata.Format == EEquipmentValueFormat::Percentage ? TEXT("%") : TEXT("");
    return FText::FromString(FString::Printf(TEXT("%s%s%s %s"), *Sign, *Value, Suffix, Metadata.DisplayName));
}
