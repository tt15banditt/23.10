#pragma once

// Fracture: interfaces moved out of their package headers to break Dumper-7 include cycles
// (e.g. FortniteGame ABuildingActor inherits FortniteAI IAthenaNavRelevantActorInterface).

SDK_NAMESPACE_START

// Class FortniteAI.AthenaNavRelevantActorInterface
// 0x0008 (0x0008 - 0x0000)
class IAthenaNavRelevantActorInterface
{
public:
	void*                                         VTable;                                            // 0x0000(0x0008)(NOT AUTO-GENERATED PROPERTY)

public:
	static class UClass* StaticClass()
	{
		STATIC_CLASS_IMPL("AthenaNavRelevantActorInterface")
	}
	static const class FName& StaticName()
	{
		STATIC_NAME_IMPL(L"AthenaNavRelevantActorInterface")
	}
	static class IAthenaNavRelevantActorInterface* GetDefaultObj()
	{
		return GetDefaultObjImpl<IAthenaNavRelevantActorInterface>();
	}

	class UObject* AsUObject()
	{
		return reinterpret_cast<UObject*>(this);
	}
	const class UObject* AsUObject() const
	{
		return reinterpret_cast<const UObject*>(this);
	}
};
DUMPER7_ASSERTS_IAthenaNavRelevantActorInterface;

// Class FortniteAI.FortAIEncounterInfoOwnerInterface
// 0x0008 (0x0008 - 0x0000)
class IFortAIEncounterInfoOwnerInterface
{
public:
	void*                                         VTable;                                            // 0x0000(0x0008)(NOT AUTO-GENERATED PROPERTY)

public:
	class UFortAIEncounterInfo* GetEncounterInfo() const;

public:
	static class UClass* StaticClass()
	{
		STATIC_CLASS_IMPL("FortAIEncounterInfoOwnerInterface")
	}
	static const class FName& StaticName()
	{
		STATIC_NAME_IMPL(L"FortAIEncounterInfoOwnerInterface")
	}
	static class IFortAIEncounterInfoOwnerInterface* GetDefaultObj()
	{
		return GetDefaultObjImpl<IFortAIEncounterInfoOwnerInterface>();
	}

	class UObject* AsUObject()
	{
		return reinterpret_cast<UObject*>(this);
	}
	const class UObject* AsUObject() const
	{
		return reinterpret_cast<const UObject*>(this);
	}
};
DUMPER7_ASSERTS_IFortAIEncounterInfoOwnerInterface;

SDK_NAMESPACE_END
