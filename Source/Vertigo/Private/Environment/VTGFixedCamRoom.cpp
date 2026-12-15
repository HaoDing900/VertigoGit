#include "Environment/VTGFixedCamRoom.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogVTGFixedCamRoom, Log, All);

namespace VTGFixedCamRoomNames
{
	// Blueprint names on PC_Game_VTG and BP_0FixedCamera. Renaming any of them in the blueprints breaks the switch;
	// the subsystem then logs an error once instead of failing silently.
	static const FName ChangeCamera(TEXT("ChangeCamera"));
	static const FName ChangeToThirdPerson(TEXT("ChangeToThirdPerson"));
	static const FName NewCamera(TEXT("NewCamera"));
	static const FName BlendTime(TEXT("BlendTime"));
	static const FName CameraBlueprint(TEXT("CameraBlueprint"));
	static const FName Sa(TEXT("Sa"));
	static const FName Enable(TEXT("Enable"));
}

AVTGFixedCamRoom::AVTGFixedCamRoom()
{
	PrimaryActorTick.bCanEverTick = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(200.f, 200.f, 150.f));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCanEverAffectNavigation(false);
	Box->ShapeColor = FColor(0, 200, 255);
	Box->SetLineThickness(2.f);
	SetRootComponent(Box);
}

bool AVTGFixedCamRoom::ContainsPoint(const FVector& WorldPoint) const
{
	if (!Box)
	{
		return false;
	}
	const FVector Local = Box->GetComponentTransform().InverseTransformPosition(WorldPoint);
	const FVector Extent = Box->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

void AVTGFixedCamRoom::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		if (UVTGFixedCamRoomSubsystem* Subsystem = World->GetSubsystem<UVTGFixedCamRoomSubsystem>())
		{
			Subsystem->RegisterRoom(this);
		}
	}
}

void AVTGFixedCamRoom::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UVTGFixedCamRoomSubsystem* Subsystem = World->GetSubsystem<UVTGFixedCamRoomSubsystem>())
		{
			Subsystem->UnregisterRoom(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool UVTGFixedCamRoomSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UVTGFixedCamRoomSubsystem::RegisterRoom(AVTGFixedCamRoom* Room)
{
	if (Room)
	{
		Rooms.AddUnique(Room);
	}
}

void UVTGFixedCamRoomSubsystem::UnregisterRoom(AVTGFixedCamRoom* Room)
{
	Rooms.Remove(Room);
	if (CurrentRoom.Get() == Room)
	{
		CurrentRoom.Reset();
	}
}

AVTGFixedCamRoom* UVTGFixedCamRoomSubsystem::PickRoom(const TArray<TWeakObjectPtr<AVTGFixedCamRoom>>& InRooms, AVTGFixedCamRoom* Current, const FVector& Point)
{
	// Hysteresis: while still inside the current room, nothing else is even considered.
	if (Current && Current->bRoomEnabled && Current->ContainsPoint(Point))
	{
		return Current;
	}

	AVTGFixedCamRoom* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<AVTGFixedCamRoom>& Weak : InRooms)
	{
		AVTGFixedCamRoom* Room = Weak.Get();
		if (!Room || !Room->bRoomEnabled || !Room->ContainsPoint(Point))
		{
			continue;
		}
		const double DistSq = FVector::DistSquared(Room->GetActorLocation(), Point);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Room;
		}
	}
	return Best;
}

void UVTGFixedCamRoomSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	AVTGFixedCamRoom* Wanted = PickRoom(Rooms, CurrentRoom.Get(), Pawn->GetActorLocation());
	if (Wanted == CurrentRoom.Get())
	{
		return;
	}

	// Outside every room: forget the room and leave the camera to whoever set it (corridor, cutscene).
	if (!Wanted)
	{
		CurrentRoom.Reset();
		return;
	}

	if (ApplyRoom(Wanted, /*bForce*/ false))
	{
		CurrentRoom = Wanted;
	}
}

bool UVTGFixedCamRoomSubsystem::ApplyRoom(AVTGFixedCamRoom* Room, bool bForce)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !Room)
	{
		return false;
	}

	UClass* PCClass = PC->GetClass();
	const FObjectPropertyBase* CurrentCameraProp = FindFProperty<FObjectPropertyBase>(PCClass, VTGFixedCamRoomNames::CameraBlueprint);

	// A third person room: hand the view back to Sa, the way a BP_0Collision_FixCamTrigger with no New Camera did.
	if (Room->bThirdPerson)
	{
		if (!bForce && CurrentCameraProp && !CurrentCameraProp->GetObjectPropertyValue_InContainer(PC))
		{
			return true; // no fixed camera is active, so it is third person already
		}
		UFunction* ToThirdPerson = PCClass->FindFunctionByName(VTGFixedCamRoomNames::ChangeToThirdPerson);
		if (!ToThirdPerson)
		{
			if (!bWarnedMissingFunction)
			{
				bWarnedMissingFunction = true;
				UE_LOG(LogVTGFixedCamRoom, Error, TEXT("Fixed cam rooms cannot switch: %s has no ChangeToThirdPerson(BlendTime)."), *PCClass->GetName());
			}
			return true;
		}
		FStructOnScope Args(ToThirdPerson);
		if (const FProperty* BlendParam = ToThirdPerson->FindPropertyByName(VTGFixedCamRoomNames::BlendTime))
		{
			if (const FDoubleProperty* AsDouble = CastField<FDoubleProperty>(BlendParam))
			{
				AsDouble->SetPropertyValue_InContainer(Args.GetStructMemory(), Room->BlendTime);
			}
			else if (const FFloatProperty* AsFloat = CastField<FFloatProperty>(BlendParam))
			{
				AsFloat->SetPropertyValue_InContainer(Args.GetStructMemory(), Room->BlendTime);
			}
		}
		PC->ProcessEvent(ToThirdPerson, Args.GetStructMemory());
		UE_LOG(LogVTGFixedCamRoom, Log, TEXT("Fixed cam -> %s (third person)"), *Room->GetActorNameOrLabel());
		return true;
	}

	AActor* Camera = Room->Camera;
	if (!Camera)
	{
		UE_LOG(LogVTGFixedCamRoom, Warning, TEXT("%s has no Camera set and Third Person is not ticked; room ignored."), *Room->GetActorNameOrLabel());
		return true; // adopt the room anyway so this does not repeat every frame
	}

	// PC_Game_VTG.ChangeCamera falls back to third person while its Sa reference is still empty. Wait for it.
	if (const FObjectPropertyBase* SaProp = FindFProperty<FObjectPropertyBase>(PCClass, VTGFixedCamRoomNames::Sa))
	{
		if (!SaProp->GetObjectPropertyValue_InContainer(PC))
		{
			return false;
		}
	}

	// Already on this room's camera: nothing to do (avoids restarting its shake and snap).
	if (!bForce)
	{
		if (CurrentCameraProp && CurrentCameraProp->GetObjectPropertyValue_InContainer(PC) == Camera)
		{
			return true;
		}
	}

	UFunction* ChangeCamera = PCClass->FindFunctionByName(VTGFixedCamRoomNames::ChangeCamera);
	UFunction* Enable = Camera->FindFunction(VTGFixedCamRoomNames::Enable);
	const FObjectPropertyBase* NewCameraParam = ChangeCamera ? FindFProperty<FObjectPropertyBase>(ChangeCamera, VTGFixedCamRoomNames::NewCamera) : nullptr;
	if (!ChangeCamera || !Enable || !NewCameraParam || !Camera->IsA(NewCameraParam->PropertyClass))
	{
		if (!bWarnedMissingFunction)
		{
			bWarnedMissingFunction = true;
			UE_LOG(LogVTGFixedCamRoom, Error,
				TEXT("Fixed cam rooms cannot switch: need %s.ChangeCamera(NewCamera, BlendTime) and %s.Enable, and Camera must be a BP_0FixedCamera. (ChangeCamera=%d Enable=%d NewCamera=%d)"),
				*PCClass->GetName(), *Camera->GetClass()->GetName(), ChangeCamera != nullptr, Enable != nullptr, NewCameraParam != nullptr);
		}
		return true;
	}

	// Same two calls, same order, as BP_0Collision_FixCamTrigger's ChangeCamera event.
	Camera->ProcessEvent(Enable, nullptr);

	FStructOnScope Args(ChangeCamera);
	NewCameraParam->SetObjectPropertyValue_InContainer(Args.GetStructMemory(), Camera);
	if (const FProperty* BlendParam = ChangeCamera->FindPropertyByName(VTGFixedCamRoomNames::BlendTime))
	{
		if (const FDoubleProperty* AsDouble = CastField<FDoubleProperty>(BlendParam))
		{
			AsDouble->SetPropertyValue_InContainer(Args.GetStructMemory(), Room->BlendTime);
		}
		else if (const FFloatProperty* AsFloat = CastField<FFloatProperty>(BlendParam))
		{
			AsFloat->SetPropertyValue_InContainer(Args.GetStructMemory(), Room->BlendTime);
		}
	}
	PC->ProcessEvent(ChangeCamera, Args.GetStructMemory());

	UE_LOG(LogVTGFixedCamRoom, Log, TEXT("Fixed cam -> %s (%s)"), *Room->GetActorNameOrLabel(), *Camera->GetActorNameOrLabel());
	return true;
}

bool UVTGFixedCamRoomSubsystem::ApplyFixedCamOfCurrentRoom(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	UVTGFixedCamRoomSubsystem* Subsystem = World ? World->GetSubsystem<UVTGFixedCamRoomSubsystem>() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Subsystem || !Pawn)
	{
		return false;
	}

	AVTGFixedCamRoom* Room = PickRoom(Subsystem->Rooms, Subsystem->CurrentRoom.Get(), Pawn->GetActorLocation());
	if (!Room || !Subsystem->ApplyRoom(Room, /*bForce*/ true))
	{
		return false;
	}
	Subsystem->CurrentRoom = Room;
	return true;
}

AVTGFixedCamRoom* UVTGFixedCamRoomSubsystem::GetCurrentFixedCamRoom(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UVTGFixedCamRoomSubsystem* Subsystem = World ? World->GetSubsystem<UVTGFixedCamRoomSubsystem>() : nullptr;
	return Subsystem ? Subsystem->CurrentRoom.Get() : nullptr;
}
