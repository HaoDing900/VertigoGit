#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTGFixedCamRoom.generated.h"

class UBoxComponent;

/**
 * 固定镜头的“房间”。一个房间一个盒子，盒子盖住整个房间，Camera 填这个房间用的 BP_0FixedCamera。
 *
 * 规则（由 UVTGFixedCamRoomSubsystem 每帧判）：
 *  - 只看 Sa 胶囊体的中心点在哪个盒子里。手、武器、血条都不算。
 *  - 还在当前房间的盒子里，就不换镜头。离开当前盒子、并且进了另一个盒子，才换。
 *  - 相邻两个盒子在门口互相叠一点（50 左右），叠的那一段就是防抖：在门口来回不会来回切。
 *  - 勾了 Third Person 的房间不用固定镜头，进来就回到跟随镜头。
 *  - 哪个盒子都不在（走廊、过场位置）：什么都不做，镜头留给关卡脚本管。
 *  - 传送、读档、sub-stage 出生点直接落进房间：也算“进了盒子”，会切到那个房间的镜头。
 *
 * 不用碰撞、不用 overlap 事件，纯算位置。不进存档。
 * 取代门口的 BP_0Collision_FixCamTrigger 绊线。见 Docs/FixedCamRooms.zh-CN.md。
 */
UCLASS(meta = (DisplayName = "VTG Fixed Cam Room"))
class VERTIGO_API AVTGFixedCamRoom : public AActor
{
	GENERATED_BODY()

public:
	AVTGFixedCamRoom();

	/** 这个房间用的固定镜头（BP_0FixedCamera）。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Fixed Cam Room")
	TObjectPtr<AActor> Camera;

	/** 勾上 = 这个房间不用固定镜头，进来就回到跟在 Sa 身后的第三人称镜头。勾上后 Camera 不用填。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fixed Cam Room")
	bool bThirdPerson = false;

	/** 切到这个房间镜头时的过渡时间。0 = 硬切。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fixed Cam Room", meta = (ClampMin = "0"))
	float BlendTime = 0.f;

	/** 关掉后这个房间不参与判定（比如某个阶段这间房要用别的镜头）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fixed Cam Room")
	bool bRoomEnabled = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fixed Cam Room")
	TObjectPtr<UBoxComponent> Box;

	/** 这个世界坐标点在不在房间盒子里。 */
	UFUNCTION(BlueprintPure, Category = "Fixed Cam Room")
	bool ContainsPoint(const FVector& WorldPoint) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};

/** 每帧判 Sa 在哪个房间，房间变了就切镜头。关卡里没有 VTG Fixed Cam Room 时什么都不做。 */
UCLASS()
class VERTIGO_API UVTGFixedCamRoomSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * 立刻把镜头切回 Sa 当前所在房间的镜头。
	 * 关卡脚本临时换过镜头（看信、特写）之后想还原时调。Sa 不在任何房间里则返回 false、什么都不做。
	 */
	UFUNCTION(BlueprintCallable, Category = "Fixed Cam Room",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Apply Fixed Cam Of Current Room"))
	static bool ApplyFixedCamOfCurrentRoom(const UObject* WorldContextObject);

	/** Sa 现在所在的房间。不在任何房间里返回空。 */
	UFUNCTION(BlueprintPure, Category = "Fixed Cam Room", meta = (WorldContext = "WorldContextObject"))
	static AVTGFixedCamRoom* GetCurrentFixedCamRoom(const UObject* WorldContextObject);

	void RegisterRoom(AVTGFixedCamRoom* Room);
	void UnregisterRoom(AVTGFixedCamRoom* Room);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return Rooms.Num() > 0; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UVTGFixedCamRoomSubsystem, STATGROUP_Tickables); }

	/**
	 * 纯判定，不碰镜头：给定当前房间和 Sa 的位置，返回应该在的房间。
	 * 还在 Current 里就返回 Current；否则返回包含该点的房间（多个时取中心最近的）；都不在返回空。
	 */
	static AVTGFixedCamRoom* PickRoom(const TArray<TWeakObjectPtr<AVTGFixedCamRoom>>& InRooms, AVTGFixedCamRoom* Current, const FVector& Point);

private:
	/** 返回 false = 现在还切不了（控制器/Sa 还没准备好），下一帧再试。 */
	bool ApplyRoom(AVTGFixedCamRoom* Room, bool bForce);

	TArray<TWeakObjectPtr<AVTGFixedCamRoom>> Rooms;
	TWeakObjectPtr<AVTGFixedCamRoom> CurrentRoom;
	bool bWarnedMissingFunction = false;
};
