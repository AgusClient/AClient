/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_CHAT_H
#define GAME_CLIENT_COMPONENTS_CHAT_H

#include <base/str.h>

#include <engine/console.h>
#include <engine/shared/config.h>
#include <engine/shared/protocol.h>
#include <engine/shared/ringbuffer.h>

#include <generated/protocol7.h>

#include <game/client/component.h>
#include <game/client/lineinput.h>
#include <game/client/render.h>
#include <game/client/ui.h>

#include <optional>
#include <vector>

class CTranslateResponse
{
public:
	bool m_Error = false;
	bool m_Pending = false;
	char m_Text[1024] = "";
	char m_Language[16] = "";
	char m_aTarget[16] = "";
};

constexpr auto SAVES_FILE = "ddnet-saves.txt";

class CChat : public CComponent
{
	static constexpr float CHAT_HEIGHT_FULL = 200.0f;
	static constexpr float CHAT_HEIGHT_MIN = 50.0f;
	static constexpr float CHAT_FONTSIZE_WIDTH_RATIO = 2.5f;

	enum
	{
		MAX_LINES = 512,
	};

	CLineInputBuffered<MAX_CHAT_LENGTH> m_Input;
	class CLine
	{
	public:
		CLine();
		void Reset(CChat &This);

		bool m_Initialized;
		int64_t m_Time;
		float m_aYOffset[2];
		int m_ClientId;
		int m_TeamNumber;
		bool m_Team;
		bool m_Whisper;
		int m_NameColor;
		char m_aName[64];
		char m_aText[MAX_CHAT_LENGTH];
		bool m_Friend;
		bool m_Highlighted;
		std::optional<ColorRGBA> m_CustomColor;

		STextContainerIndex m_TextContainerIndex;
		int m_QuadContainerIndex;

		std::shared_ptr<CManagedTeeRenderInfo> m_pManagedTeeRenderInfo;

		float m_TextYOffset;
		float m_aBoxWidth[2];
		float m_aInviteBtnOffsetX[2];
		float m_aInviteBtnOffsetY[2];
		float m_aInviteBtnH[2];
		int m_PreparedOffsetType;

		int m_TimesRepeated;
		int m_InviteTeam;
		bool m_InviteIgnored;
		bool m_TranslateHidden;

		std::shared_ptr<CTranslateResponse> m_pTranslateResponse;
	};

	bool m_PrevScoreBoardShowed;
	bool m_PrevShowChat;

	CLine m_aLines[MAX_LINES];
	int m_CurrentLine;
	int m_ChatHistoryScroll = 0;

	int ActiveMaxLines() const { return std::clamp(g_Config.m_AcChatMaxLines, 64, (int)MAX_LINES); }
	int CountInitializedLines() const;
	void ClampChatHistoryScroll();

	enum
	{
		// client IDs for special messages
		CLIENT_MSG = -2,
		SERVER_MSG = -1,
	};

	enum
	{
		MODE_NONE = 0,
		MODE_ALL,
		MODE_TEAM,
	};

	enum
	{
		CHAT_SERVER = 0,
		CHAT_HIGHLIGHT,
		CHAT_CLIENT,
		CHAT_NUM,
	};

	int m_Mode;
	bool m_Show;
	bool m_CompletionUsed;
	int m_CompletionChosen;
	char m_aCompletionBuffer[MAX_CHAT_LENGTH];
	int m_PlaceholderOffset;
	int m_PlaceholderLength;
	static char ms_aDisplayText[MAX_CHAT_LENGTH];
	class CRateablePlayer
	{
	public:
		int m_ClientId;
		int m_Score;
	};
	CRateablePlayer m_aPlayerCompletionList[MAX_CLIENTS];
	int m_PlayerCompletionListLength;

	struct CCommand
	{
		char m_aName[IConsole::TEMPCMD_NAME_LENGTH];
		char m_aParams[IConsole::TEMPCMD_PARAMS_LENGTH];
		char m_aHelpText[IConsole::TEMPCMD_HELP_LENGTH];

		CCommand() = default;
		CCommand(const char *pName, const char *pParams, const char *pHelpText)
		{
			str_copy(m_aName, pName);
			str_copy(m_aParams, pParams);
			str_copy(m_aHelpText, pHelpText);
		}

		bool operator<(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) < 0; }
		bool operator<=(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) <= 0; }
		bool operator==(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) == 0; }
	};

	std::vector<CCommand> m_vServerCommands;
	bool m_ServerCommandsNeedSorting;

	struct CHistoryEntry
	{
		int m_Team;
		char m_aText[1];
	};
	CHistoryEntry *m_pHistoryEntry;
	CStaticRingBuffer<CHistoryEntry, 64 * 1024, CRingBufferBase::FLAG_RECYCLE> m_History;
	int m_PendingChatCounter;
	int64_t m_LastChatSend;
	int64_t m_aLastSoundPlayed[CHAT_NUM];
	bool m_IsInputCensored;
	char m_aCurrentInputText[MAX_CHAT_LENGTH];
	bool m_EditingNewLine;

	bool m_ServerSupportsCommandInfo;
	std::vector<std::string> m_vPendingInviteCommands;
	int m_LastInviteTeam;
	char m_aLastInviteSender[64];
	char m_aLastTaggedPlayer[64];
	int m_LastTaggedClientId;
	int m_LastTaggedTeam;
	int64_t m_LastTaggedTime;

	bool m_PrevWindowActive;
	bool m_TaggedWhileTabbed;
	int m_TaggedWhileTabbedCount;
	int64_t m_aLastAfkReplyTime[MAX_CLIENTS];

	std::optional<vec2> m_LastMousePos;
	CButtonContainer m_TranslateSettingsButton;
	CButtonContainer m_TranslateSettingsIncomingButton;
	CButtonContainer m_TranslateSettingsOutgoingButton;
	CButtonContainer m_TranslateSettingsClickButton;
	SPopupMenuId m_TranslateSettingsPopupId;
	bool m_TranslateSettingsInputActive = false;
	bool m_TranslateButtonPressed = false;
	bool m_TranslateButtonRectValid = false;
	CUIRect m_TranslateButtonRect;
	CUIRect m_TranslateButtonUiRect;

	static constexpr int MAX_VISIBLE_CHAT_HITS = 48;
	struct SVisibleChatHit
	{
		int m_LineIdx = -1;
		CUIRect m_LineRect = {};
		CUIRect m_AcceptRect = {};
		CUIRect m_IgnoreRect = {};
		int m_InviteTeam = 0;
		bool m_HasInviteBtns = false;
		bool m_CanTranslate = false;
	};
	SVisibleChatHit m_aVisibleHits[MAX_VISIBLE_CHAT_HITS];
	int m_NumVisibleHits = 0;
	int m_PressedAcceptLineIdx = -1;
	int m_PressedIgnoreLineIdx = -1;
	int m_PressedTranslateLineIdx = -1;

	STextContainerIndex m_AcceptTextContainer;
	STextContainerIndex m_IgnoreTextContainer;
	float m_InviteBtnCachedFontSize = -1.0f;
	int m_InviteBtnCachedScreenH = -1;
	float m_AcceptTextW = 0.0f;
	float m_AcceptTextH = 0.0f;
	float m_AcceptMaxCharH = 0.0f;
	float m_IgnoreTextW = 0.0f;
	float m_IgnoreTextH = 0.0f;
	float m_IgnoreMaxCharH = 0.0f;

	vec2 ChatMousePos() const;
	void EnsureInviteButtonCache(float FontSize);
	float InviteAcceptButtonWidth(float FontSize) const;
	float InviteIgnoreButtonWidth(float FontSize) const;
	float InviteButtonHeight(float FontSize) const;
	int FindVisibleChatHit(vec2 MousePos) const;
	void JoinInviteTeam(CLine &Line);
	void IgnoreInviteLine(CLine &Line);
	void HandleClickTranslateLine(CLine &Line);
	void OpenTranslateSettingsPopup();
	void RenderTranslateSettingsButton(const CUIRect &ButtonRect);
	static CUi::EPopupMenuFunctionResult PopupTranslateSettings(void *pContext, CUIRect View, bool Active);

	bool TryHandleBulkInviteCommand(const char *pLine);
	bool TryHandleStealSkinCommand(const char *pLine);
	bool TryHandleProfileCommand(const char *pLine);
	bool TryHandleJoinInviteCommand(const char *pLine);
	bool TryHandleGreetCommand(const char *pLine);
	bool TryHandleGreetFriendsCommand(int Team, const char *pLine);
	bool TryHandleNotificationsCommand(const char *pLine);
	void SendChatRaw(int Team, const char *pLine);

	static void ConJoinInvite(IConsole::IResult *pResult, void *pUserData);
	static void ConGreetLast(IConsole::IResult *pResult, void *pUserData);
	static void ConGreetFriends(IConsole::IResult *pResult, void *pUserData);
	static void ConGreetTeam(IConsole::IResult *pResult, void *pUserData);

	static void ConSay(IConsole::IResult *pResult, void *pUserData);
	static void ConSayTeam(IConsole::IResult *pResult, void *pUserData);
	static void ConChat(IConsole::IResult *pResult, void *pUserData);
	static void ConShowChat(IConsole::IResult *pResult, void *pUserData);
	static void ConEcho(IConsole::IResult *pResult, void *pUserData);
	static void ConClearChat(IConsole::IResult *pResult, void *pUserData);

	static void ConchainChatOld(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainChatFontSize(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainChatWidth(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConTcShowChatClient(IConsole::IResult *pResult, void *pUserData);
	static void ConTcSilentTyping(IConsole::IResult *pResult, void *pUserData);
	static void ConchainSilentTyping(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainChatMaxLines(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);

	bool LineShouldHighlight(const char *pLine, const char *pName);
	void StoreSave(const char *pText);

	friend class CBindChat;
	friend class CTranslate;
	friend class CTClient;

public:
	CChat();
	int Sizeof() const override { return sizeof(*this); }

	static constexpr float MESSAGE_TEE_PADDING_RIGHT = 0.5f;

	bool IsActive() const { return m_Mode != MODE_NONE; }
	int LastInviteTeam() const { return m_LastInviteTeam; }
	const char *LastInviteSender() const { return m_aLastInviteSender; }
	void JoinLastInvite();

	const char *LastTaggedPlayer() const { return m_aLastTaggedPlayer; }
	void GreetLast(const char *pCustomMessage = nullptr);
	void GreetFriends(const char *pCustomMessage = nullptr, int Team = 0);
	void GreetTeam(int TargetTeam, const char *pCustomMessage = nullptr, int ChatTeam = 0);

	void AddLine(int ClientId, int Team, const char *pLine);
	void EnableMode(int Team);
	void DisableMode();
	void RegisterCommand(const char *pName, const char *pParams, const char *pHelpText);
	void UnregisterCommand(const char *pName);
	void Echo(const char *pString);

	void OnWindowResize() override;
	void OnConsoleInit() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnRender() override;
	void OnPrepareLines(float y);
	void Reset();
	void OnRelease() override;
	void OnMessage(int MsgType, void *pRawMsg) override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
	void OnInit() override;

	void RebuildChat();
	void RebuildLine(CLine &Line);
	void ClearLines();

	void EnsureCoherentFontSize() const;
	void EnsureCoherentWidth() const;

	float m_HudScale = 1.0f;

	float FontSize() const { return (g_Config.m_ClChatFontSize / 10.0f) * m_HudScale; }
	float MessagePaddingX() const { return FontSize() * (5 / 6.f); }
	float MessagePaddingY() const { return FontSize() * (1 / 6.f); }
	float MessageTeeSize() const { return FontSize() * (7 / 6.f); }
	float MessageRounding() const { return FontSize() * (1 / 2.f); }

	// ----- send functions -----

	// Sends a chat message to the server.
	//
	// @param Team MODE_ALL=0 MODE_TEAM=1
	// @param pLine the chat message
	void SendChat(int Team, const char *pLine);

	// Sends a chat message to the server.
	//
	// It uses a queue with a maximum of 3 entries
	// that ensures there is a minimum delay of one second
	// between sent messages.
	//
	// It uses team or public chat depending on m_Mode.
	void SendChatQueued(const char *pLine);
};
#endif
