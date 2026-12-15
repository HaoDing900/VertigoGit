#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DeveloperSettings.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NarrativeCondition.h"
#include "NarrativeEvent.h"
#include "Dialogue.h"
#include "VTGEdition.generated.h"

class UButton;
class UFont;
class UImage;
class USoundBase;
class UTextBlock;
class UTexture2D;

/**
 * Project Settings > Game > VTG Edition (Demo / Full).
 *
 * One content base, two sequences: the demo and the full game are the same levels, Blueprints and
 * dialogues. "Is Demo" is the only thing that tells them apart. It is a fact about the build, not
 * about the player's progress, so it is never saved and never lives on the GameInstance.
 *
 * Who wins, first to last:  -VTGDemo / -VTGFull on the command line  >  console VTG.Demo 0/1
 * (the Play toolbar sets this)  >  the tick box below.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "VTG Edition (Demo / Full)"))
class VERTIGO_API UVTGEditionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 这个工程打出来的包是 Demo 还是正式版。编辑器里用 Play 旁边的下拉临时切，不用改这里。 */
	UPROPERTY(Config, EditAnywhere, Category = "Edition", meta = (DisplayName = "这是 Demo / Is Demo"))
	bool bDemo = false;

	/** 画面切黑之后，隔多久出 Logo（秒）。0 = 和切黑同一帧。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "切黑到 Logo 的间隔 / Logo Delay", ClampMin = "0"))
	float LogoDelay = 0.6f;

	/** Logo 淡入用多久（秒）。0 = 直接硬切出来。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "Logo 淡入 / Logo Fade In", ClampMin = "0"))
	float LogoFade = 0.f;

	/** Logo 出现后，隔多久出愿望单按钮（秒）。这之前玩家什么都按不了。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "Logo 到按钮的间隔 / Buttons Delay", ClampMin = "0"))
	float ButtonsDelay = 3.f;

	/** 按钮淡入用多久（秒）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "按钮淡入 / Buttons Fade In", ClampMin = "0"))
	float ButtonsFade = 0.6f;

	/** 切黑时暂停游戏：画面、演出、游戏里的声音同一帧全部停住。关掉 = 黑屏后面游戏继续跑。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "切黑时暂停游戏 / Pause On Cut"))
	bool bPauseOnCut = true;

	/** Logo 图。留空 = 用文字 VERTIGO 顶着。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "Logo 图 / Logo"))
	TSoftObjectPtr<UTexture2D> Logo;

	/** Logo 在 1920×1080 画面上的宽度（像素），高度按图的比例算。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "Logo 宽度 / Logo Width", ClampMin = "100"))
	float LogoWidth = 900.f;

	/** 切黑那一帧播的声音（比如一声闷响）。可空。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "切黑声音 / Cut Sound"))
	TSoftObjectPtr<USoundBase> CutSound;

	/** Logo 出现时播的声音。可空。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "Logo 声音 / Logo Sound"))
	TSoftObjectPtr<USoundBase> LogoSound;

	/** 愿望单按钮打开的地址，比如 steam://store/你的AppID 或 https://store.steampowered.com/app/你的AppID 。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "愿望单地址 / Wishlist URL"))
	FString WishlistURL;

	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending|Text", meta = (DisplayName = "愿望单按钮（英文）"))
	FString WishlistEnglish = TEXT("WISHLIST ON STEAM");
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending|Text", meta = (DisplayName = "愿望单按钮（中文）"))
	FString WishlistChinese = TEXT("加入 Steam 愿望单");
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending|Text", meta = (DisplayName = "回主菜单按钮（英文）"))
	FString MainMenuEnglish = TEXT("Main Menu");
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending|Text", meta = (DisplayName = "回主菜单按钮（中文）"))
	FString MainMenuChinese = TEXT("回到主菜单");

	/** 回主菜单开哪张图。 */
	UPROPERTY(Config, EditAnywhere, Category = "Demo Ending", meta = (DisplayName = "主菜单地图 / Main Menu Map"))
	FName MainMenuMap = TEXT("M_MainMenu");
};

UCLASS()
class VERTIGO_API UVTGEditionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** True in the demo, false in the full game. Use it at the few places the two versions differ. */
	UFUNCTION(BlueprintPure, Category = "VTG|Edition", meta = (DisplayName = "Is Demo", Keywords = "demo edition full version"))
	static bool IsDemo();

	/**
	 * The demo's last beat: cut to black on this frame, VERTIGO logo, wishlist button, back to the main
	 * menu. Nothing after this node runs in any way the player can see. Timings, logo, sounds and the
	 * wishlist address are in Project Settings > Game > VTG Edition.
	 */
	UFUNCTION(BlueprintCallable, Category = "VTG|Edition", meta = (WorldContext = "WorldContextObject", DisplayName = "Play Demo Ending"))
	static void PlayDemoEnding(const UObject* WorldContextObject);

	/**
	 * Smart actors carry two tick boxes, "Gone In Demo" and "Demo Only" (Blueprint bools found by name);
	 * any other actor can carry the actor tags GoneInDemo / DemoOnly instead. Called by the level manager
	 * on every way into a level, before Hard Initiate. Removes the ones that do not belong to this
	 * edition without the save recording it. Returns how many.
	 */
	static int32 RemoveActorsNotInEdition(UWorld* World);

	static const FName GoneInDemoName;
	static const FName DemoOnlyName;
};

/** Dialogue condition: passes in the demo. Tick Not for "full game only". */
UCLASS(EditInlineNew, meta = (DisplayName = "Is Demo"))
class VERTIGO_API UVTGIsDemoCondition : public UNarrativeCondition
{
	GENERATED_BODY()

public:
	virtual bool CheckCondition_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};

/**
 * Dialogue event: Play Demo Ending. Does nothing in the full game unless Demo Only is unticked, so it
 * is safe on a node both editions reach. Set Event Runtime to End to cut when the line (or the level
 * sequence that ends the line) finishes.
 */
UCLASS(meta = (DisplayName = "VTG Play Demo Ending"))
class VERTIGO_API UVTGDemoEndingEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Demo Ending")
	bool bDemoOnly = true;

	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};

/**
 * Dialogue event: start a freemove (walk-and-talk) conversation, by default only in the demo. Put it on
 * the last line of a conversation: the freemove one waits its turn and starts
 * once that conversation is over. This is how the demo moves a conversation earlier than the full game
 * plays it, without the level manager knowing.
 */
UCLASS(meta = (DisplayName = "VTG Play Freemove Dialogue (Demo)"))
class VERTIGO_API UVTGDemoFreemoveEvent : public UNarrativeEvent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Freemove")
	TSubclassOf<UDialogue> Dialogue;

	UPROPERTY(EditAnywhere, Category = "Freemove")
	FName StartFromID;

	/** Untick to play it in the full game as well. */
	UPROPERTY(EditAnywhere, Category = "Freemove")
	bool bDemoOnly = true;

	/**
	 * 可选：关卡管理器（BPLM）上一个 actor 变量的名字。这段对白播完（或被作废）之前，那个 actor 没有碰撞，
	 * 所以不出互动提示、也点不了；之后自动恢复。用来保证玩家先听完这段，再去碰下一个剧情点。
	 */
	UPROPERTY(EditAnywhere, Category = "Freemove", meta = (DisplayName = "Hold Back Actor (BPLM variable)"))
	FName HoldBackActorVariable;

	virtual void ExecuteEvent_Implementation(APawn* Pawn, APlayerController* Controller, UNarrativeComponent* NarrativeComponent) override;
	virtual FString GetGraphDisplayText_Implementation() override;
};

/** The ending screen itself. Built in C++; made only by Play Demo Ending. */
UCLASS()
class VERTIGO_API UVTGDemoEndingScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	UVTGDemoEndingScreen(const FObjectInitializer& ObjectInitializer);
	void Begin();

	/** The screen currently up in World, or null. */
	static UVTGDemoEndingScreen* FindIn(const UWorld* World);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void Build();
	UFUNCTION() void OpenWishlist();
	UFUNCTION() void ReturnToMainMenu();

	UPROPERTY(Transient) TObjectPtr<UWidget> LogoWidget;
	UPROPERTY(Transient) TObjectPtr<UWidget> ButtonsPanel;
	UPROPERTY(Transient) TObjectPtr<UButton> WishlistButton;
	UPROPERTY(Transient) TObjectPtr<UButton> MainMenuButton;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> LogoTexture;
	// Native default references keep the fonts in a cooked build.
	UPROPERTY() TArray<TObjectPtr<UFont>> FontAssets;

	double StartSeconds = 0.;
	bool bLogoShown = false;
	bool bButtonsShown = false;
	bool bLeaving = false;
};
