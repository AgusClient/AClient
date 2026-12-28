/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */

#include "chat.h"

#include <base/color.h>
#include <base/io.h>
#include <base/log.h>
#include <base/log_color.h>
#include <base/time.h>

#include <engine/editor.h>
#include <engine/external/regex.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/shared/csv.h>
#include <engine/textrender.h>

#include <generated/protocol.h>
#include <generated/protocol7.h>

#include <game/client/animstate.h>
#include <game/client/components/censor.h>
#include <game/client/components/scoreboard.h>
#include <game/client/components/skins.h>
#include <game/client/components/sounds.h>
#include <game/client/components/tclient/colored_parts.h>
#include <game/client/components/tclient/hud_layout.h>
#include <game/client/components/tclient/translate.h>
#include <game/client/gameclient.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>

char CChat::ms_aDisplayText[MAX_CHAT_LENGTH] = "";

CChat::CLine::CLine()
{
	m_TextContainerIndex.Reset();
	m_QuadContainerIndex = -1;
	m_aBoxWidth[0] = 0.0f;
	m_aBoxWidth[1] = 0.0f;
	m_aInviteBtnOffsetX[0] = 0.0f;
	m_aInviteBtnOffsetX[1] = 0.0f;
	m_aInviteBtnOffsetY[0] = 0.0f;
	m_aInviteBtnOffsetY[1] = 0.0f;
	m_aInviteBtnH[0] = 0.0f;
	m_aInviteBtnH[1] = 0.0f;
	m_PreparedOffsetType = -1;
	m_InviteTeam = 0;
	m_InviteIgnored = false;
	m_TranslateHidden = false;
}

void CChat::CLine::Reset(CChat &This)
{
	This.TextRender()->DeleteTextContainer(m_TextContainerIndex);
	This.Graphics()->DeleteQuadContainer(m_QuadContainerIndex);
	m_Initialized = false;
	m_Time = 0;
	m_aText[0] = '\0';
	m_aName[0] = '\0';
	m_Friend = false;
	m_aBoxWidth[0] = 0.0f;
	m_aBoxWidth[1] = 0.0f;
	m_aInviteBtnOffsetX[0] = 0.0f;
	m_aInviteBtnOffsetX[1] = 0.0f;
	m_aInviteBtnOffsetY[0] = 0.0f;
	m_aInviteBtnOffsetY[1] = 0.0f;
	m_aInviteBtnH[0] = 0.0f;
	m_aInviteBtnH[1] = 0.0f;
	m_PreparedOffsetType = -1;
	m_TimesRepeated = 0;
	m_InviteTeam = 0;
	m_InviteIgnored = false;
	m_TranslateHidden = false;
	m_pManagedTeeRenderInfo = nullptr;
	m_pTranslateResponse = nullptr;
}

CChat::CChat()
{
	m_Mode = MODE_NONE;
	m_LastInviteTeam = 0;
	m_aLastInviteSender[0] = '\0';
	m_aLastTaggedPlayer[0] = '\0';
	m_LastTaggedClientId = -1;
	m_LastTaggedTeam = 0;
	m_LastTaggedTime = 0;
	m_PrevWindowActive = true;
	m_TaggedWhileTabbed = false;
	m_TaggedWhileTabbedCount = 0;
	for(int i = 0; i < MAX_CLIENTS; i++)
		m_aLastAfkReplyTime[i] = 0;

	m_Input.SetCalculateOffsetCallback([this]() { return m_IsInputCensored; });
	m_Input.SetDisplayTextCallback([this](char *pStr, size_t NumChars) {
		m_IsInputCensored = false;
		if(
			g_Config.m_ClStreamerMode &&
			(str_startswith(pStr, "/login ") ||
				str_startswith(pStr, "/register ") ||
				str_startswith(pStr, "/code ") ||
				str_startswith(pStr, "/timeout ") ||
				str_startswith(pStr, "/save ") ||
				str_startswith(pStr, "/load ")))
		{
			bool Censor = false;
			const size_t NumLetters = std::min(NumChars, sizeof(ms_aDisplayText) - 1);
			for(size_t i = 0; i < NumLetters; ++i)
			{
				if(Censor)
					ms_aDisplayText[i] = '*';
				else
					ms_aDisplayText[i] = pStr[i];
				if(pStr[i] == ' ')
				{
					Censor = true;
					m_IsInputCensored = true;
				}
			}
			ms_aDisplayText[NumLetters] = '\0';
			return ms_aDisplayText;
		}
		return pStr;
	});
}

void CChat::RegisterCommand(const char *pName, const char *pParams, const char *pHelpText)
{
	// Don't allow duplicate commands.
	for(const auto &Command : m_vServerCommands)
		if(str_comp(Command.m_aName, pName) == 0)
			return;

	m_vServerCommands.emplace_back(pName, pParams, pHelpText);
	m_ServerCommandsNeedSorting = true;
}

void CChat::UnregisterCommand(const char *pName)
{
	m_vServerCommands.erase(std::remove_if(m_vServerCommands.begin(), m_vServerCommands.end(), [pName](const CCommand &Command) { return str_comp(Command.m_aName, pName) == 0; }), m_vServerCommands.end());
}

void CChat::RebuildLine(CLine &Line)
{
	if(!Line.m_Initialized)
		return;
	TextRender()->DeleteTextContainer(Line.m_TextContainerIndex);
	Graphics()->DeleteQuadContainer(Line.m_QuadContainerIndex);
	Line.m_aYOffset[0] = -1.0f;
	Line.m_aYOffset[1] = -1.0f;
	Line.m_aBoxWidth[0] = 0.0f;
	Line.m_aBoxWidth[1] = 0.0f;
	Line.m_aInviteBtnOffsetX[0] = 0.0f;
	Line.m_aInviteBtnOffsetX[1] = 0.0f;
	Line.m_aInviteBtnOffsetY[0] = 0.0f;
	Line.m_aInviteBtnOffsetY[1] = 0.0f;
	Line.m_aInviteBtnH[0] = 0.0f;
	Line.m_aInviteBtnH[1] = 0.0f;
	Line.m_PreparedOffsetType = -1;
}

void CChat::RebuildChat()
{
	TextRender()->DeleteTextContainer(m_AcceptTextContainer);
	TextRender()->DeleteTextContainer(m_IgnoreTextContainer);
	m_InviteBtnCachedFontSize = -1.0f;
	m_InviteBtnCachedScreenH = -1;
	for(auto &Line : m_aLines)
	{
		RebuildLine(Line);
	}
}

int CChat::CountInitializedLines() const
{
	const int Limit = ActiveMaxLines();
	int Count = 0;
	for(int i = 0; i < Limit; i++)
	{
		const CLine &Line = m_aLines[((m_CurrentLine - i) + MAX_LINES) % MAX_LINES];
		if(!Line.m_Initialized)
			break;
		Count++;
	}
	return Count;
}

void CChat::ClampChatHistoryScroll()
{
	const int MaxScroll = std::max(0, CountInitializedLines() - 1);
	m_ChatHistoryScroll = std::clamp(m_ChatHistoryScroll, 0, MaxScroll);
}

void CChat::ClearLines()
{
	for(auto &Line : m_aLines)
		Line.Reset(*this);
	m_PrevScoreBoardShowed = false;
	m_PrevShowChat = false;
	m_ChatHistoryScroll = 0;
}

void CChat::OnWindowResize()
{
	RebuildChat();
}

void CChat::Reset()
{
	ClearLines();

	m_Show = false;
	m_CompletionUsed = false;
	m_CompletionChosen = -1;
	m_aCompletionBuffer[0] = 0;
	m_PlaceholderOffset = 0;
	m_PlaceholderLength = 0;
	m_pHistoryEntry = nullptr;
	m_PendingChatCounter = 0;
	m_LastChatSend = 0;
	m_CurrentLine = 0;
	m_ChatHistoryScroll = 0;
	m_IsInputCensored = false;
	m_EditingNewLine = true;
	m_ServerSupportsCommandInfo = false;
	m_vPendingInviteCommands.clear();
	m_LastInviteTeam = 0;
	m_aLastInviteSender[0] = '\0';
	m_aLastTaggedPlayer[0] = '\0';
	m_LastTaggedClientId = -1;
	m_LastTaggedTeam = 0;
	m_LastTaggedTime = 0;
	m_TaggedWhileTabbed = false;
	m_TaggedWhileTabbedCount = 0;
	for(int i = 0; i < MAX_CLIENTS; i++)
		m_aLastAfkReplyTime[i] = 0;
	m_ServerCommandsNeedSorting = false;
	m_aCurrentInputText[0] = '\0';
	m_NumVisibleHits = 0;
	m_PressedAcceptLineIdx = -1;
	m_PressedIgnoreLineIdx = -1;
	m_PressedTranslateLineIdx = -1;
	TextRender()->DeleteTextContainer(m_AcceptTextContainer);
	TextRender()->DeleteTextContainer(m_IgnoreTextContainer);
	m_InviteBtnCachedFontSize = -1.0f;
	m_InviteBtnCachedScreenH = -1;
	DisableMode();
	m_vServerCommands.clear();
	m_vPendingInviteCommands.clear();

	for(int64_t &LastSoundPlayed : m_aLastSoundPlayed)
		LastSoundPlayed = 0;
}

void CChat::OnRelease()
{
	m_Show = false;
}

void CChat::OnStateChange(int NewState, int OldState)
{
	if(OldState <= IClient::STATE_CONNECTING)
		Reset();
}

void CChat::ConSay(IConsole::IResult *pResult, void *pUserData)
{
	((CChat *)pUserData)->SendChat(0, pResult->GetString(0));
}

void CChat::ConSayTeam(IConsole::IResult *pResult, void *pUserData)
{
	((CChat *)pUserData)->SendChat(1, pResult->GetString(0));
}

void CChat::ConChat(IConsole::IResult *pResult, void *pUserData)
{
	const char *pMode = pResult->GetString(0);
	if(str_comp(pMode, "all") == 0)
		((CChat *)pUserData)->EnableMode(0);
	else if(str_comp(pMode, "team") == 0)
		((CChat *)pUserData)->EnableMode(1);
	else
		log_error("chat", "expected all or team as mode");

	if(pResult->GetString(1)[0] || g_Config.m_ClChatReset)
		((CChat *)pUserData)->m_Input.Set(pResult->GetString(1));
}

void CChat::ConShowChat(IConsole::IResult *pResult, void *pUserData)
{
	((CChat *)pUserData)->m_Show = pResult->GetInteger(0) != 0;
}

void CChat::ConEcho(IConsole::IResult *pResult, void *pUserData)
{
	((CChat *)pUserData)->Echo(pResult->GetString(0));
}

void CChat::ConClearChat(IConsole::IResult *pResult, void *pUserData)
{
	((CChat *)pUserData)->ClearLines();
}

void CChat::ConchainChatOld(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	((CChat *)pUserData)->RebuildChat();
}

void CChat::ConchainChatFontSize(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	CChat *pChat = (CChat *)pUserData;
	pChat->EnsureCoherentWidth();
	pChat->RebuildChat();
}

void CChat::ConchainChatWidth(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	CChat *pChat = (CChat *)pUserData;
	pChat->EnsureCoherentFontSize();
	pChat->RebuildChat();
}

void CChat::ConTcShowChatClient(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	if(pResult->NumArguments())
		g_Config.m_AcShowChatClient = pResult->GetInteger(0);
	else
	{
		char aBuf[32];
		str_format(aBuf, sizeof(aBuf), "Value: %d", g_Config.m_AcShowChatClient);
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "chat", aBuf);
	}
}

void CChat::ConTcSilentTyping(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	if(pResult->NumArguments())
	{
		int Val = pResult->GetInteger(0);
		g_Config.m_AcSilentTyping = Val;
		g_Config.m_AcHideChatBubbles = Val;
	}
	else
	{
		char aBuf[32];
		str_format(aBuf, sizeof(aBuf), "Value: %d", g_Config.m_AcSilentTyping);
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "chat", aBuf);
	}
}

void CChat::ConchainSilentTyping(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	if(pResult->NumArguments())
	{
		int Val = pResult->GetInteger(0);
		g_Config.m_AcSilentTyping = Val;
		g_Config.m_AcHideChatBubbles = Val;
	}
}

void CChat::ConchainChatMaxLines(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	CChat *pSelf = (CChat *)pUserData;
	const int Limit = pSelf->ActiveMaxLines();
	for(int i = Limit; i < MAX_LINES; i++)
	{
		CLine &Line = pSelf->m_aLines[((pSelf->m_CurrentLine - i) + MAX_LINES) % MAX_LINES];
		if(Line.m_Initialized)
			Line.Reset(*pSelf);
	}
	pSelf->ClampChatHistoryScroll();
}

void CChat::Echo(const char *pString)
{
	AddLine(CLIENT_MSG, 0, pString);
}

void CChat::OnConsoleInit()
{
	Console()->Register("say", "r[message]", CFGFLAG_CLIENT, ConSay, this, "Say in chat");
	Console()->Register("say_team", "r[message]", CFGFLAG_CLIENT, ConSayTeam, this, "Say in team chat");
	Console()->Register("chat", "s['team'|'all'] ?r[message]", CFGFLAG_CLIENT, ConChat, this, "Enable chat with all/team mode");
	Console()->Register("+show_chat", "", CFGFLAG_CLIENT, ConShowChat, this, "Show chat");
	Console()->Register("echo", "r[message]", CFGFLAG_CLIENT | CFGFLAG_STORE, ConEcho, this, "Echo the text in chat window");
	Console()->Register("clear_chat", "", CFGFLAG_CLIENT | CFGFLAG_STORE, ConClearChat, this, "Clear chat messages");
	Console()->Register("tc_show_chat_client", "?i[val]", CFGFLAG_CLIENT, ConTcShowChatClient, this, "Alias for ac_show_chat_client");
	Console()->Register("cl_show_chat_client", "?i[val]", CFGFLAG_CLIENT, ConTcShowChatClient, this, "Alias for ac_show_chat_client");
	Console()->Register("tc_silent_typing", "?i[val]", CFGFLAG_CLIENT, ConTcSilentTyping, this, "Alias for ac_silent_typing");
	Console()->Register("cl_silent_typing", "?i[val]", CFGFLAG_CLIENT, ConTcSilentTyping, this, "Alias for ac_silent_typing");
	Console()->Register("tc_hide_chat_bubbles", "?i[val]", CFGFLAG_CLIENT, ConTcSilentTyping, this, "Alias for ac_silent_typing");
	Console()->Register("team_invite", "", CFGFLAG_CLIENT, ConJoinInvite, this, "Unirse al ultimo equipo al que fuiste invitado");
	Console()->Register("join_invite", "", CFGFLAG_CLIENT, ConJoinInvite, this, "Unirse al ultimo equipo al que fuiste invitado");
	Console()->Register("team_last", "", CFGFLAG_CLIENT, ConJoinInvite, this, "Unirse al ultimo equipo al que fuiste invitado");
	Console()->Register("greet_last", "?r[custom_message]", CFGFLAG_CLIENT, ConGreetLast, this, "Saludar a la ultima persona que te taggeo o susurro");
	Console()->Register("say_greet", "?r[custom_message]", CFGFLAG_CLIENT, ConGreetLast, this, "Saludar a la ultima persona que te taggeo o susurro");
	Console()->Register("greet", "?r[custom_message]", CFGFLAG_CLIENT, ConGreetLast, this, "Saludar a la ultima persona que te taggeo o susurro");
	Console()->Register("greet_friends", "?r[custom_message]", CFGFLAG_CLIENT, ConGreetFriends, this, "Saludar a todos tus amigos agregados conectados en el servidor");
	Console()->Register("greet_team", "i[team] ?r[custom_message]", CFGFLAG_CLIENT, ConGreetTeam, this, "Saludar a todos los integrantes de un equipo (1-127)");
}

void CChat::OnInit()
{
	Reset();
	Console()->Chain("cl_chat_old", ConchainChatOld, this);
	Console()->Chain("cl_chat_size", ConchainChatFontSize, this);
	Console()->Chain("cl_chat_width", ConchainChatWidth, this);
	Console()->Chain("ac_silent_typing", ConchainSilentTyping, this);
	Console()->Chain("ac_hide_chat_bubbles", ConchainSilentTyping, this);
	Console()->Chain("ac_chat_max_lines", ConchainChatMaxLines, this);
}

static constexpr int MAX_INVITE_TEAM = 9999;

static bool IsValidInviteTeam(int Team)
{
	return Team > TEAM_FLOCK && Team <= MAX_INVITE_TEAM;
}

static bool RectContains(const CUIRect &Rect, vec2 Pos)
{
	return Pos.x >= Rect.x && Pos.x <= Rect.x + Rect.w &&
	       Pos.y >= Rect.y && Pos.y <= Rect.y + Rect.h;
}

static bool ShouldSkipClickTranslate(const char *pText)
{
	if(!pText || pText[0] == '\0')
		return true;
	if(str_find(pText, "[AC-CHESS]"))
		return true;
	if(str_startswith_nocase(pText, "http://") || str_startswith_nocase(pText, "https://"))
		return true;
	for(const unsigned char *p = (const unsigned char *)pText; *p; ++p)
	{
		if((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p >= 0x80)
			return false;
	}
	return true;
}

void CChat::EnsureInviteButtonCache(float FontSize)
{
	const float BtnFontSize = FontSize;
	const int ScreenH = Graphics()->ScreenHeight();
	if(m_AcceptTextContainer.Valid() && m_IgnoreTextContainer.Valid() &&
		std::abs(m_InviteBtnCachedFontSize - BtnFontSize) < 0.001f &&
		m_InviteBtnCachedScreenH == ScreenH)
		return;

	const unsigned PrevFlags = TextRender()->GetRenderFlags();
	const ColorRGBA PrevColor = TextRender()->GetTextColor();
	const ColorRGBA PrevOutline = TextRender()->GetTextOutlineColor();

	TextRender()->SetRenderFlags(0);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
	TextRender()->TextOutlineColor(TextRender()->DefaultTextOutlineColor());

	TextRender()->DeleteTextContainer(m_AcceptTextContainer);
	TextRender()->DeleteTextContainer(m_IgnoreTextContainer);

	char aAcceptLabel[64];
	str_format(aAcceptLabel, sizeof(aAcceptLabel), "[%s]", TCLocalize("Aceptar"));
	CTextCursor AcceptCursor;
	AcceptCursor.SetPosition(vec2(0.0f, 0.0f));
	AcceptCursor.m_FontSize = BtnFontSize;
	TextRender()->CreateTextContainer(m_AcceptTextContainer, &AcceptCursor, aAcceptLabel);
	m_AcceptTextW = AcceptCursor.m_LongestLineWidth;
	m_AcceptTextH = AcceptCursor.Height();
	m_AcceptMaxCharH = AcceptCursor.m_MaxCharacterHeight;

	char aIgnoreLabel[64];
	str_format(aIgnoreLabel, sizeof(aIgnoreLabel), "[%s]", TCLocalize("Ignorar"));
	CTextCursor IgnoreCursor;
	IgnoreCursor.SetPosition(vec2(0.0f, 0.0f));
	IgnoreCursor.m_FontSize = BtnFontSize;
	TextRender()->CreateTextContainer(m_IgnoreTextContainer, &IgnoreCursor, aIgnoreLabel);
	m_IgnoreTextW = IgnoreCursor.m_LongestLineWidth;
	m_IgnoreTextH = IgnoreCursor.Height();
	m_IgnoreMaxCharH = IgnoreCursor.m_MaxCharacterHeight;

	m_InviteBtnCachedFontSize = BtnFontSize;
	m_InviteBtnCachedScreenH = ScreenH;

	TextRender()->SetRenderFlags(PrevFlags);
	TextRender()->TextColor(PrevColor);
	TextRender()->TextOutlineColor(PrevOutline);
}

float CChat::InviteAcceptButtonWidth(float FontSize) const
{
	const float BtnPadX = FontSize * 0.25f;
	return m_AcceptTextW + BtnPadX * 2.0f;
}

float CChat::InviteIgnoreButtonWidth(float FontSize) const
{
	const float BtnPadX = FontSize * 0.25f;
	return m_IgnoreTextW + BtnPadX * 2.0f;
}

float CChat::InviteButtonHeight(float FontSize) const
{
	return std::max({m_AcceptTextH, m_IgnoreTextH, FontSize});
}

int CChat::FindVisibleChatHit(vec2 MousePos) const
{
	if(m_NumVisibleHits <= 0)
		return -1;
	int Lo = 0;
	int Hi = m_NumVisibleHits;
	while(Lo < Hi)
	{
		const int Mid = Lo + (Hi - Lo) / 2;
		if(m_aVisibleHits[Mid].m_LineRect.y > MousePos.y)
			Lo = Mid + 1;
		else
			Hi = Mid;
	}
	if(Lo >= m_NumVisibleHits)
		return -1;
	const CUIRect &Rect = m_aVisibleHits[Lo].m_LineRect;
	if(MousePos.y <= Rect.y + Rect.h)
		return Lo;
	return -1;
}

void CChat::JoinInviteTeam(CLine &Line)
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] Debes estar conectado a un servidor."));
		return;
	}
	if(Line.m_InviteIgnored || !IsValidInviteTeam(Line.m_InviteTeam))
		return;

	const int LocalId = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	const int LocalTeam = (LocalId >= 0 && LocalId < MAX_CLIENTS) ? GameClient()->m_Teams.Team(LocalId) : TEAM_FLOCK;
	if(LocalTeam != Line.m_InviteTeam)
	{
		char aBuf[32];
		str_format(aBuf, sizeof(aBuf), "/team %d", Line.m_InviteTeam);
		SendChatRaw(0, aBuf);
	}

	DisableMode();
	GameClient()->OnRelease();
}

void CChat::IgnoreInviteLine(CLine &Line)
{
	if(Line.m_InviteIgnored || !IsValidInviteTeam(Line.m_InviteTeam))
		return;
	if(m_LastInviteTeam == Line.m_InviteTeam)
	{
		m_LastInviteTeam = 0;
		m_aLastInviteSender[0] = '\0';
	}
	Line.m_InviteIgnored = true;
	RebuildLine(Line);
	if(m_Input.GetString()[0] == '\0')
	{
		DisableMode();
		GameClient()->OnRelease();
	}
}

void CChat::HandleClickTranslateLine(CLine &Line)
{
	if(!g_Config.m_AcChatClickTranslate || Line.m_ClientId < 0 || Line.m_InviteTeam > 0 || Line.m_aText[0] == '\0')
		return;

	if(Line.m_pTranslateResponse != nullptr)
	{
		if(Line.m_pTranslateResponse->m_Pending)
			return;
		if(!Line.m_pTranslateResponse->m_Error && str_comp_nocase(Line.m_pTranslateResponse->m_aTarget, g_Config.m_TcTranslateTarget) == 0)
		{
			if(Line.m_pTranslateResponse->m_Text[0] != '\0')
			{
				Line.m_TranslateHidden = !Line.m_TranslateHidden;
				RebuildLine(Line);
			}
			return;
		}
	}

	if(ShouldSkipClickTranslate(Line.m_aText))
		return;

	Line.m_TranslateHidden = false;
	GameClient()->m_Translate.Translate(Line, true);
}

vec2 CChat::ChatMousePos() const
{
	const float Height = 300.0f;
	const float Width = Height * Graphics()->ScreenAspect();
	const vec2 WindowSize(std::max(1.0f, (float)Graphics()->WindowWidth()), std::max(1.0f, (float)Graphics()->WindowHeight()));
	const vec2 UiMousePos = Ui()->UpdatedMousePos() * vec2(Ui()->Screen()->w, Ui()->Screen()->h) / WindowSize;
	return UiMousePos * vec2(Width / Ui()->Screen()->w, Height / Ui()->Screen()->h);
}

static bool TranslateBackendNeedsEndpoint(int BackendIndex)
{
	if(BackendIndex < 0 || BackendIndex >= (int)g_aTranslateBackends.size())
		return false;
	return g_aTranslateBackends[BackendIndex].m_NeedsEndpointConfig;
}

static int TranslateBackendIndex()
{
	static char s_aCachedBackend[sizeof(g_Config.m_TcTranslateBackend)] = "";
	static int s_CachedIndex = -1;
	if(s_CachedIndex >= 0 && str_comp_nocase(g_Config.m_TcTranslateBackend, s_aCachedBackend) == 0)
		return s_CachedIndex;
	str_copy(s_aCachedBackend, g_Config.m_TcTranslateBackend);
	for(size_t i = 0; i < g_aTranslateBackends.size(); ++i)
	{
		if(str_comp_nocase(g_Config.m_TcTranslateBackend, g_aTranslateBackends[i].m_pValue) == 0)
		{
			s_CachedIndex = (int)i;
			return s_CachedIndex;
		}
	}
	s_CachedIndex = 0;
	return 0;
}

static float TranslateSettingsPopupHeight(bool NeedsEndpointConfig)
{
	constexpr float RowHeight = 20.0f;
	constexpr float Gap = 3.0f;
	constexpr float BottomPadding = 12.0f;
	constexpr float RowsWithGap = RowHeight + Gap;
	float Height = RowsWithGap * 5 + Gap + RowHeight;
	if(NeedsEndpointConfig)
		Height += RowHeight + Gap + RowHeight;
	return Height + BottomPadding;
}

void CChat::OpenTranslateSettingsPopup()
{
	const float PopupWidth = 280.0f;
	const float PopupHeight = TranslateSettingsPopupHeight(TranslateBackendNeedsEndpoint(TranslateBackendIndex()));
	const float PopupX = std::clamp(m_TranslateButtonUiRect.x + m_TranslateButtonUiRect.w / 2.0f - PopupWidth / 2.0f, 0.0f, Ui()->Screen()->w - PopupWidth);
	const float PopupY = std::max(0.0f, m_TranslateButtonUiRect.y - PopupHeight - 4.0f);
	Ui()->DoPopupMenu(&m_TranslateSettingsPopupId, PopupX, PopupY, PopupWidth, PopupHeight, this, PopupTranslateSettings);
}

CUi::EPopupMenuFunctionResult CChat::PopupTranslateSettings(void *pContext, CUIRect View, bool Active)
{
	CChat *pChat = static_cast<CChat *>(pContext);
	(void)Active;

	static CUi::SDropDownState s_IncomingTargetState;
	static CUi::SDropDownState s_OutgoingTargetState;
	static CUi::SDropDownState s_BackendState;
	static CScrollRegion s_IncomingTargetScroll;
	static CScrollRegion s_OutgoingTargetScroll;
	static CScrollRegion s_BackendScroll;
	s_IncomingTargetState.m_SelectionPopupContext.m_pScrollRegion = &s_IncomingTargetScroll;
	s_OutgoingTargetState.m_SelectionPopupContext.m_pScrollRegion = &s_OutgoingTargetScroll;
	s_BackendState.m_SelectionPopupContext.m_pScrollRegion = &s_BackendScroll;

	static std::vector<const char *> s_vBackendNames = []() {
		std::vector<const char *> vNames;
		vNames.reserve(g_aTranslateBackends.size());
		for(const STranslateBackendInfo &Backend : g_aTranslateBackends)
			vNames.push_back(Backend.m_pName);
		return vNames;
	}();
	const int BackendIndex = TranslateBackendIndex();

	const STranslateBackendInfo &Backend = g_aTranslateBackends[BackendIndex];
	static int s_CachedTargetBackend = -1;
	static std::vector<const char *> s_vTargetNames;
	if(s_CachedTargetBackend != BackendIndex)
	{
		s_CachedTargetBackend = BackendIndex;
		s_vTargetNames.clear();
		s_vTargetNames.reserve(Backend.m_vLanguages.size());
		for(const STranslateLanguage &Language : Backend.m_vLanguages)
			s_vTargetNames.push_back(Language.m_pName);
	}

	const float RowHeight = 20.0f;
	const float Gap = 3.0f;
	const float FontSize = 11.0f;
	CUIRect Row, Label;

	View.HSplitTop(RowHeight, &Row, &View);
	if(pChat->GameClient()->m_Menus.DoButton_CheckBox(&pChat->m_TranslateSettingsIncomingButton, Localize("Others (incoming)"), g_Config.m_TcTranslateAuto, &Row))
		g_Config.m_TcTranslateAuto ^= 1;
	View.HSplitTop(Gap, nullptr, &View);

	View.HSplitTop(RowHeight, &Row, &View);
	Row.VSplitLeft(90.0f, &Label, &Row);
	pChat->Ui()->DoLabel(&Label, Localize("Target"), FontSize, TEXTALIGN_ML);
	const int IncomingTargetIndex = TranslateLanguageIndex(Backend.m_vLanguages, g_Config.m_TcTranslateTarget);
	const int NewIncomingTargetIndex = pChat->Ui()->DoDropDown(&Row, IncomingTargetIndex, s_vTargetNames.data(), s_vTargetNames.size(), s_IncomingTargetState);
	if(NewIncomingTargetIndex != IncomingTargetIndex)
		str_copy(g_Config.m_TcTranslateTarget, Backend.m_vLanguages[NewIncomingTargetIndex].m_pCode, sizeof(g_Config.m_TcTranslateTarget));
	View.HSplitTop(Gap, nullptr, &View);

	View.HSplitTop(RowHeight, &Row, &View);
	if(pChat->GameClient()->m_Menus.DoButton_CheckBox(&pChat->m_TranslateSettingsClickButton, TCLocalize("Click message to translate"), g_Config.m_AcChatClickTranslate, &Row))
		g_Config.m_AcChatClickTranslate ^= 1;
	View.HSplitTop(Gap, nullptr, &View);

	View.HSplitTop(RowHeight, &Row, &View);
	if(pChat->GameClient()->m_Menus.DoButton_CheckBox(&pChat->m_TranslateSettingsOutgoingButton, Localize("Yours (outgoing)"), g_Config.m_TcTranslateOutgoing, &Row))
		g_Config.m_TcTranslateOutgoing ^= 1;
	View.HSplitTop(Gap, nullptr, &View);

	View.HSplitTop(RowHeight, &Row, &View);
	Row.VSplitLeft(90.0f, &Label, &Row);
	pChat->Ui()->DoLabel(&Label, Localize("Target"), FontSize, TEXTALIGN_ML);
	const int OutgoingTargetIndex = TranslateLanguageIndex(Backend.m_vLanguages, g_Config.m_TcTranslateOutgoingTarget);
	const int NewOutgoingTargetIndex = pChat->Ui()->DoDropDown(&Row, OutgoingTargetIndex, s_vTargetNames.data(), s_vTargetNames.size(), s_OutgoingTargetState);
	if(NewOutgoingTargetIndex != OutgoingTargetIndex)
		str_copy(g_Config.m_TcTranslateOutgoingTarget, Backend.m_vLanguages[NewOutgoingTargetIndex].m_pCode, sizeof(g_Config.m_TcTranslateOutgoingTarget));
	View.HSplitTop(Gap, nullptr, &View);

	const STranslateBackendInfo &BackendConfig = g_aTranslateBackends[BackendIndex];
	if(BackendConfig.m_NeedsEndpointConfig)
	{
		static CLineInput s_TranslateEndpoint(g_Config.m_TcTranslateEndpoint, sizeof(g_Config.m_TcTranslateEndpoint));
		static CLineInput s_TranslateKey(g_Config.m_TcTranslateKey, sizeof(g_Config.m_TcTranslateKey));
		s_TranslateEndpoint.SetEmptyText("http://localhost:5000/translate");
		s_TranslateKey.SetEmptyText("optional API key");
		View.HSplitTop(RowHeight, &Row, &View);
		Row.VSplitLeft(90.0f, &Label, &Row);
		pChat->Ui()->DoLabel(&Label, Localize("Endpoint"), FontSize, TEXTALIGN_ML);
		pChat->Ui()->DoEditBox(&s_TranslateEndpoint, &Row, FontSize);
		View.HSplitTop(Gap, nullptr, &View);
		View.HSplitTop(RowHeight, &Row, &View);
		Row.VSplitLeft(90.0f, &Label, &Row);
		pChat->Ui()->DoLabel(&Label, Localize("API key"), FontSize, TEXTALIGN_ML);
		pChat->Ui()->DoEditBox(&s_TranslateKey, &Row, FontSize);
		View.HSplitTop(Gap, nullptr, &View);
		pChat->m_TranslateSettingsInputActive = s_TranslateEndpoint.IsActive() || s_TranslateKey.IsActive() ||
			pChat->Ui()->ActiveItem() == &s_TranslateEndpoint || pChat->Ui()->ActiveItem() == &s_TranslateKey;
	}
	else
		pChat->m_TranslateSettingsInputActive = false;

	View.HSplitTop(RowHeight, &Row, &View);
	Row.VSplitLeft(90.0f, &Label, &Row);
	pChat->Ui()->DoLabel(&Label, Localize("Backend"), FontSize, TEXTALIGN_ML);
	const int NewBackendIndex = pChat->Ui()->DoDropDown(&Row, BackendIndex, s_vBackendNames.data(), s_vBackendNames.size(), s_BackendState);
	if(NewBackendIndex != BackendIndex)
	{
		str_copy(g_Config.m_TcTranslateBackend, g_aTranslateBackends[NewBackendIndex].m_pValue);
		if(TranslateBackendNeedsEndpoint(NewBackendIndex) != TranslateBackendNeedsEndpoint(BackendIndex))
			pChat->OpenTranslateSettingsPopup();
	}

	return CUi::POPUP_KEEP_OPEN;
}

void CChat::RenderTranslateSettingsButton(const CUIRect &ButtonRect)
{
	const bool Hovered = Ui()->MouseHovered(&ButtonRect);
	const bool Active = g_Config.m_TcTranslateOutgoing;
	const bool Open = Ui()->IsPopupOpen(&m_TranslateSettingsPopupId);
	const ColorRGBA IconColor = Open ? ColorRGBA(0.5f, 0.65f, 1.0f, 1.0f) :
		(Active ? ColorRGBA(0.35f, 0.85f, 0.45f, 1.0f) : ColorRGBA(1.0f, 1.0f, 1.0f, Hovered ? 1.0f : 0.8f));
	const float IconSize = ButtonRect.h * 1.65f;
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH |
		ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING |
		ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING |
		ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT |
		ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
	TextRender()->TextColor(IconColor);
	Ui()->DoLabel(&ButtonRect, FontIcon::EARTH_AMERICAS, IconSize, TEXTALIGN_MC);
	TextRender()->SetRenderFlags(0);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
	if(Hovered)
		Ui()->SetHotItem(&m_TranslateSettingsButton);
	GameClient()->m_Tooltips.DoToolTip(&m_TranslateSettingsButton, &ButtonRect, Localize("Chat translate settings"));
}

bool CChat::OnInput(const IInput::CEvent &Event)
{
	if(m_Mode == MODE_NONE)
		return false;

	if((Event.m_Flags & IInput::FLAG_PRESS) && Event.m_Key == KEY_ESCAPE && Ui()->IsPopupOpen())
	{
		Ui()->ClosePopupMenus();
		return true;
	}
	if(Ui()->IsPopupOpen(&m_TranslateSettingsPopupId) && Ui()->OnInput(Event))
		return true;
	if(Event.m_Key == KEY_MOUSE_1 && m_TranslateButtonRectValid)
	{
		const vec2 MousePos = ChatMousePos();
		const bool InsideButton = RectContains(m_TranslateButtonRect, MousePos);
		if(Event.m_Flags & IInput::FLAG_PRESS)
		{
			m_TranslateButtonPressed = InsideButton;
			if(InsideButton)
			{
				m_PressedAcceptLineIdx = -1;
				m_PressedIgnoreLineIdx = -1;
				m_PressedTranslateLineIdx = -1;
				return true;
			}
		}
		else if(Event.m_Flags & IInput::FLAG_RELEASE)
		{
			const bool Activate = m_TranslateButtonPressed && InsideButton;
			m_TranslateButtonPressed = false;
			if(Activate)
			{
				m_PressedAcceptLineIdx = -1;
				m_PressedIgnoreLineIdx = -1;
				m_PressedTranslateLineIdx = -1;
				if(Input()->ShiftIsPressed())
					g_Config.m_TcTranslateOutgoing ^= 1;
				else if(Ui()->IsPopupOpen(&m_TranslateSettingsPopupId))
					Ui()->ClosePopupMenu(&m_TranslateSettingsPopupId, true);
				else
					OpenTranslateSettingsPopup();
				return true;
			}
		}
	}

	if(Event.m_Key == KEY_MOUSE_1 && !Ui()->IsPopupOpen(&m_TranslateSettingsPopupId) && !GameClient()->m_Menus.IsActive())
	{
		const vec2 MousePos = ChatMousePos();
		const int HitIdx = FindVisibleChatHit(MousePos);
		if(Event.m_Flags & IInput::FLAG_PRESS)
		{
			m_PressedAcceptLineIdx = -1;
			m_PressedIgnoreLineIdx = -1;
			m_PressedTranslateLineIdx = -1;
			if(HitIdx >= 0)
			{
				const SVisibleChatHit &Hit = m_aVisibleHits[HitIdx];
				if(Hit.m_HasInviteBtns && RectContains(Hit.m_AcceptRect, MousePos))
				{
					m_PressedAcceptLineIdx = Hit.m_LineIdx;
					return true;
				}
				if(Hit.m_HasInviteBtns && RectContains(Hit.m_IgnoreRect, MousePos))
				{
					m_PressedIgnoreLineIdx = Hit.m_LineIdx;
					return true;
				}
				if(g_Config.m_AcChatClickTranslate && Hit.m_CanTranslate && RectContains(Hit.m_LineRect, MousePos))
				{
					m_PressedTranslateLineIdx = Hit.m_LineIdx;
					return true;
				}
			}
		}
		else if(Event.m_Flags & IInput::FLAG_RELEASE)
		{
			const int PressedAccept = m_PressedAcceptLineIdx;
			const int PressedIgnore = m_PressedIgnoreLineIdx;
			const int PressedTranslate = m_PressedTranslateLineIdx;
			m_PressedAcceptLineIdx = -1;
			m_PressedIgnoreLineIdx = -1;
			m_PressedTranslateLineIdx = -1;

			if(PressedAccept >= 0)
			{
				if(HitIdx >= 0)
				{
					const SVisibleChatHit &Hit = m_aVisibleHits[HitIdx];
					if(Hit.m_LineIdx == PressedAccept && Hit.m_HasInviteBtns && RectContains(Hit.m_AcceptRect, MousePos))
					{
						CLine &Line = m_aLines[Hit.m_LineIdx];
						if(Line.m_Initialized && !Line.m_InviteIgnored && Line.m_InviteTeam == Hit.m_InviteTeam)
							JoinInviteTeam(Line);
					}
				}
				return true;
			}
			if(PressedIgnore >= 0)
			{
				if(HitIdx >= 0)
				{
					const SVisibleChatHit &Hit = m_aVisibleHits[HitIdx];
					if(Hit.m_LineIdx == PressedIgnore && Hit.m_HasInviteBtns && RectContains(Hit.m_IgnoreRect, MousePos))
					{
						CLine &Line = m_aLines[Hit.m_LineIdx];
						if(Line.m_Initialized && !Line.m_InviteIgnored && Line.m_InviteTeam == Hit.m_InviteTeam)
							IgnoreInviteLine(Line);
					}
				}
				return true;
			}
			if(PressedTranslate >= 0)
			{
				if(HitIdx >= 0 && g_Config.m_AcChatClickTranslate)
				{
					const SVisibleChatHit &Hit = m_aVisibleHits[HitIdx];
					if(Hit.m_LineIdx == PressedTranslate && Hit.m_CanTranslate && RectContains(Hit.m_LineRect, MousePos))
					{
						CLine &Line = m_aLines[Hit.m_LineIdx];
						if(Line.m_Initialized && Line.m_ClientId >= 0 && Line.m_InviteTeam == 0 && Line.m_aText[0] != '\0')
							HandleClickTranslateLine(Line);
					}
				}
				return true;
			}
		}
	}

	if(Event.m_Key == KEY_MOUSE_WHEEL_UP || Event.m_Key == KEY_MOUSE_WHEEL_DOWN)
	{
		if(Event.m_Flags & IInput::FLAG_PRESS)
		{
			m_PressedAcceptLineIdx = -1;
			m_PressedIgnoreLineIdx = -1;
			m_PressedTranslateLineIdx = -1;
			const int Step = Input()->ShiftIsPressed() ? 1 : 3;
			m_ChatHistoryScroll += (Event.m_Key == KEY_MOUSE_WHEEL_UP) ? Step : -Step;
			ClampChatHistoryScroll();
		}
		return true;
	}
	if(Event.m_Flags & IInput::FLAG_PRESS && (Event.m_Key == KEY_PAGEUP || Event.m_Key == KEY_PAGEDOWN))
	{
		m_PressedAcceptLineIdx = -1;
		m_PressedIgnoreLineIdx = -1;
		m_PressedTranslateLineIdx = -1;
		m_ChatHistoryScroll += (Event.m_Key == KEY_PAGEUP) ? 8 : -8;
		ClampChatHistoryScroll();
		return true;
	}
	if(Event.m_Flags & IInput::FLAG_PRESS && Input()->ModifierIsPressed() && (Event.m_Key == KEY_HOME || Event.m_Key == KEY_END))
	{
		m_PressedAcceptLineIdx = -1;
		m_PressedIgnoreLineIdx = -1;
		m_PressedTranslateLineIdx = -1;
		m_ChatHistoryScroll = (Event.m_Key == KEY_HOME) ? std::max(0, CountInitializedLines() - 1) : 0;
		return true;
	}

	if(Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key == KEY_ESCAPE)
	{
		DisableMode();
		GameClient()->OnRelease();
		if(g_Config.m_ClChatReset)
		{
			m_Input.Clear();
			m_pHistoryEntry = nullptr;
		}
	}
	else if(Event.m_Flags & IInput::FLAG_PRESS && (Event.m_Key == KEY_RETURN || Event.m_Key == KEY_KP_ENTER))
	{
		if(m_ServerCommandsNeedSorting)
		{
			std::sort(m_vServerCommands.begin(), m_vServerCommands.end());
			m_ServerCommandsNeedSorting = false;
		}

		if(GameClient()->m_BindChat.ChatDoBinds(m_Input.GetString()))
			; // Do nothing as bindchat was executed
		else if(GameClient()->m_TClient.ChatDoSpecId(m_Input.GetString()))
			; // Do nothing as specid was executed
		else if(GameClient()->m_Translate.ChatDoTranslateOutgoing(m_Mode == MODE_TEAM ? 1 : 0, m_Input.GetString()))
			; // Do nothing as outgoing translate was queued
		else
			SendChatQueued(m_Input.GetString());
		m_pHistoryEntry = nullptr;
		DisableMode();
		GameClient()->OnRelease();
		m_Input.Clear();
	}
	if(Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key == KEY_TAB)
	{
		const bool ShiftPressed = Input()->ShiftIsPressed();

		// AClient: Autocompletado directo para /notifications o /notif
		if((str_startswith_nocase("/notifications", m_Input.GetString()) && str_length(m_Input.GetString()) >= 3) ||
			(str_startswith_nocase("/notif", m_Input.GetString()) && str_length(m_Input.GetString()) >= 3))
		{
			m_Input.Set("/notifications ");
			m_Input.SetCursorOffset(str_length("/notifications "));
			m_CompletionUsed = true;
			return true;
		}

		// AClient: Autocompletado directo para /stealskin
		if(str_startswith_nocase("/stealskin", m_Input.GetString()) && str_length(m_Input.GetString()) >= 3)
		{
			m_Input.Set("/stealskin ");
			m_Input.SetCursorOffset(str_length("/stealskin "));
			m_CompletionUsed = true;
			return true;
		}

		// AClient: Autocompletado directo para /greet o /saludar
		const char *pInputGreet = m_Input.GetString();
		if(str_comp_nocase(pInputGreet, "/gr") == 0 || str_comp_nocase(pInputGreet, "/gree") == 0)
		{
			m_Input.Set("/greet");
			m_Input.SetCursorOffset(str_length("/greet"));
			m_CompletionUsed = true;
			return true;
		}
		if(str_comp_nocase(pInputGreet, "/sal") == 0 || str_comp_nocase(pInputGreet, "/salu") == 0)
		{
			m_Input.Set("/saludar");
			m_Input.SetCursorOffset(str_length("/saludar"));
			m_CompletionUsed = true;
			return true;
		}
		if(str_length(pInputGreet) >= 3 && str_startswith_nocase("/friends", pInputGreet) && str_comp_nocase(pInputGreet, "/friends") != 0)
		{
			m_Input.Set("/friends");
			m_Input.SetCursorOffset(str_length("/friends"));
			m_CompletionUsed = true;
			return true;
		}

		// AClient: Autocompletado directo para /team last
		const char *pInputStr = m_Input.GetString();
		if(str_startswith_nocase(pInputStr, "/team"))
		{
			const char *pArg = pInputStr + 5;
			while(*pArg == ' ')
				pArg++;

			if(str_comp_nocase(pInputStr, "/team") == 0 || (pInputStr[5] == ' ' && (*pArg == '\0' || str_startswith_nocase("last", pArg))))
			{
				m_Input.Set("/team last");
				m_Input.SetCursorOffset(str_length("/team last"));
				m_CompletionUsed = true;
				return true;
			}
		}

		// AClient: Autocompletado directo para /invite friends
		if(str_startswith_nocase(pInputStr, "/invite"))
		{
			const char *pArg = pInputStr + 7;
			while(*pArg == ' ')
				pArg++;

			const char *pTarget = nullptr;
			if(str_comp_nocase(pInputStr, "/invite") == 0 || (pInputStr[7] == ' ' && *pArg == '\0') || str_startswith_nocase("friends", pArg))
			{
				pTarget = "/invite friends";
			}

			if(pTarget)
			{
				m_Input.Set(pTarget);
				m_Input.SetCursorOffset(str_length(pTarget));
				m_CompletionUsed = true;
				return true;
			}
		}

		// fill the completion buffer
		if(!m_CompletionUsed)
		{
			const char *pCursor = m_Input.GetString() + m_Input.GetCursorOffset();
			for(size_t Count = 0; Count < m_Input.GetCursorOffset() && *(pCursor - 1) != ' '; --pCursor, ++Count)
				;
			m_PlaceholderOffset = pCursor - m_Input.GetString();

			for(m_PlaceholderLength = 0; *pCursor && *pCursor != ' '; ++pCursor)
				++m_PlaceholderLength;

			str_truncate(m_aCompletionBuffer, sizeof(m_aCompletionBuffer), m_Input.GetString() + m_PlaceholderOffset, m_PlaceholderLength);
		}

		if(!m_CompletionUsed && m_aCompletionBuffer[0] != '/')
		{
			// Create the completion list of player names through which the player can iterate
			const char *PlayerName, *FoundInput;
			m_PlayerCompletionListLength = 0;
			for(auto &PlayerInfo : GameClient()->m_Snap.m_apInfoByName)
			{
				if(PlayerInfo)
				{
					PlayerName = GameClient()->m_aClients[PlayerInfo->m_ClientId].m_aName;
					FoundInput = str_utf8_find_nocase(PlayerName, m_aCompletionBuffer);
					if(FoundInput != nullptr)
					{
						m_aPlayerCompletionList[m_PlayerCompletionListLength].m_ClientId = PlayerInfo->m_ClientId;
						// The score for suggesting a player name is determined by the distance of the search input to the beginning of the player name
						m_aPlayerCompletionList[m_PlayerCompletionListLength].m_Score = (int)(FoundInput - PlayerName);
						m_PlayerCompletionListLength++;
					}
				}
			}
			std::stable_sort(m_aPlayerCompletionList, m_aPlayerCompletionList + m_PlayerCompletionListLength,
				[](const CRateablePlayer &Player1, const CRateablePlayer &Player2) -> bool {
					return Player1.m_Score < Player2.m_Score;
				});
		}

		if(GameClient()->m_BindChat.ChatDoAutocomplete(ShiftPressed))
		{
		}
		else if(false)
		{
			const char *pArg = m_aCompletionBuffer + 8;
			const char *pCompleted = str_startswith_nocase("friends", pArg) ? "/invite friends" : "/invite all";
			m_Input.Set(pCompleted);
			m_Input.SetCursorOffset(str_length(pCompleted));
			m_CompletionUsed = true;
		}
		else if(m_aCompletionBuffer[0] == '/' && !m_vServerCommands.empty())
		{
			CCommand *pCompletionCommand = nullptr;

			const size_t NumCommands = m_vServerCommands.size();

			if(ShiftPressed && m_CompletionUsed)
				m_CompletionChosen--;
			else if(!ShiftPressed)
				m_CompletionChosen++;
			m_CompletionChosen = (m_CompletionChosen + 2 * NumCommands) % (2 * NumCommands);

			m_CompletionUsed = true;

			const char *pCommandStart = m_aCompletionBuffer + 1;
			for(size_t i = 0; i < 2 * NumCommands; ++i)
			{
				int SearchType;
				int Index;

				if(ShiftPressed)
				{
					SearchType = ((m_CompletionChosen - i + 2 * NumCommands) % (2 * NumCommands)) / NumCommands;
					Index = (m_CompletionChosen - i + NumCommands) % NumCommands;
				}
				else
				{
					SearchType = ((m_CompletionChosen + i) % (2 * NumCommands)) / NumCommands;
					Index = (m_CompletionChosen + i) % NumCommands;
				}

				auto &Command = m_vServerCommands[Index];

				if(str_startswith_nocase(Command.m_aName, pCommandStart))
				{
					pCompletionCommand = &Command;
					m_CompletionChosen = Index + SearchType * NumCommands;
					break;
				}
			}

			// insert the command
			if(pCompletionCommand)
			{
				char aBuf[MAX_CHAT_LENGTH];
				// add part before the name
				str_truncate(aBuf, sizeof(aBuf), m_Input.GetString(), m_PlaceholderOffset);

				// add the command
				str_append(aBuf, "/");
				str_append(aBuf, pCompletionCommand->m_aName);

				// add separator
				const char *pSeparator = pCompletionCommand->m_aParams[0] == '\0' ? "" : " ";
				str_append(aBuf, pSeparator);

				// add part after the name
				str_append(aBuf, m_Input.GetString() + m_PlaceholderOffset + m_PlaceholderLength);

				m_PlaceholderLength = str_length(pSeparator) + str_length(pCompletionCommand->m_aName) + 1;
				m_Input.Set(aBuf);
				m_Input.SetCursorOffset(m_PlaceholderOffset + m_PlaceholderLength);
			}
		}
		else
		{
			// find next possible name
			const char *pCompletionString = nullptr;
			if(m_PlayerCompletionListLength > 0)
			{
				// We do this in a loop, if a player left the game during the repeated pressing of Tab, they are skipped
				CGameClient::CClientData *pCompletionClientData;
				for(int i = 0; i < m_PlayerCompletionListLength; ++i)
				{
					if(ShiftPressed && m_CompletionUsed)
					{
						m_CompletionChosen--;
					}
					else if(!ShiftPressed)
					{
						m_CompletionChosen++;
					}
					if(m_CompletionChosen < 0)
					{
						m_CompletionChosen += m_PlayerCompletionListLength;
					}
					m_CompletionChosen %= m_PlayerCompletionListLength;
					m_CompletionUsed = true;

					pCompletionClientData = &GameClient()->m_aClients[m_aPlayerCompletionList[m_CompletionChosen].m_ClientId];
					if(!pCompletionClientData->m_Active)
					{
						continue;
					}

					pCompletionString = pCompletionClientData->m_aName;
					break;
				}
			}

			// insert the name
			if(pCompletionString)
			{
				char aBuf[MAX_CHAT_LENGTH];
				// add part before the name
				str_truncate(aBuf, sizeof(aBuf), m_Input.GetString(), m_PlaceholderOffset);

				// quote the name
				char aQuoted[128];
				if((m_Input.GetString()[0] == '/' || GameClient()->m_BindChat.CheckBindChat(m_Input.GetString())) && (str_find(pCompletionString, " ") || str_find(pCompletionString, "\"")))
				{
					// escape the name
					str_copy(aQuoted, "\"");
					char *pDst = aQuoted + str_length(aQuoted);
					str_escape(&pDst, pCompletionString, aQuoted + sizeof(aQuoted));
					str_append(aQuoted, "\"");

					pCompletionString = aQuoted;
				}

				// add the name
				str_append(aBuf, pCompletionString);

				// add separator
				const char *pSeparator = "";
				if(*(m_Input.GetString() + m_PlaceholderOffset + m_PlaceholderLength) != ' ')
					pSeparator = m_PlaceholderOffset == 0 ? ": " : " ";
				else if(m_PlaceholderOffset == 0)
					pSeparator = ":";
				if(*pSeparator)
					str_append(aBuf, pSeparator);

				// add part after the name
				str_append(aBuf, m_Input.GetString() + m_PlaceholderOffset + m_PlaceholderLength);

				m_PlaceholderLength = str_length(pSeparator) + str_length(pCompletionString);
				m_Input.Set(aBuf);
				m_Input.SetCursorOffset(m_PlaceholderOffset + m_PlaceholderLength);
			}
		}
	}
	else
	{
		// reset name completion process
		if(Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key != KEY_TAB && Event.m_Key != KEY_LSHIFT && Event.m_Key != KEY_RSHIFT)
		{
			m_CompletionChosen = -1;
			m_CompletionUsed = false;
		}

		m_Input.ProcessInput(Event);
	}

	if(Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key == KEY_UP)
	{
		if(m_EditingNewLine)
		{
			str_copy(m_aCurrentInputText, m_Input.GetString());
			m_EditingNewLine = false;
		}

		if(m_pHistoryEntry)
		{
			CHistoryEntry *pTest = m_History.Prev(m_pHistoryEntry);

			if(pTest)
				m_pHistoryEntry = pTest;
		}
		else
		{
			m_pHistoryEntry = m_History.Last();
		}

		if(m_pHistoryEntry)
			m_Input.Set(m_pHistoryEntry->m_aText);
	}
	else if(Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key == KEY_DOWN)
	{
		if(m_pHistoryEntry)
			m_pHistoryEntry = m_History.Next(m_pHistoryEntry);

		if(m_pHistoryEntry)
		{
			m_Input.Set(m_pHistoryEntry->m_aText);
		}
		else if(!m_EditingNewLine)
		{
			m_Input.Set(m_aCurrentInputText);
			m_EditingNewLine = true;
		}
	}

	return true;
}

void CChat::EnableMode(int Team)
{
	if(Client()->State() == IClient::STATE_DEMOPLAYBACK)
		return;

	if(m_Mode == MODE_NONE)
	{
		if(Team)
			m_Mode = MODE_TEAM;
		else
			m_Mode = MODE_ALL;

		m_CompletionChosen = -1;
		m_CompletionUsed = false;
		m_ChatHistoryScroll = 0;
		m_Input.Activate(EInputPriority::CHAT);
		const vec2 WindowSize(std::max(1.0f, (float)Graphics()->WindowWidth()), std::max(1.0f, (float)Graphics()->WindowHeight()));
		m_LastMousePos = Ui()->UpdatedMousePos() * vec2(Ui()->Screen()->w, Ui()->Screen()->h) / WindowSize;
		const vec2 CenterPos = Ui()->Screen()->Center() / vec2(Ui()->Screen()->w, Ui()->Screen()->h) * WindowSize;
		Ui()->OnCursorMove(CenterPos.x - Ui()->UpdatedMousePos().x, CenterPos.y - Ui()->UpdatedMousePos().y);
	}
}

void CChat::DisableMode()
{
	if(m_Mode != MODE_NONE)
	{
		Ui()->ClosePopupMenu(&m_TranslateSettingsPopupId, true);
		m_TranslateButtonPressed = false;
		m_PressedAcceptLineIdx = -1;
		m_PressedIgnoreLineIdx = -1;
		m_PressedTranslateLineIdx = -1;
		m_NumVisibleHits = 0;
		m_Mode = MODE_NONE;
		m_ChatHistoryScroll = 0;
		m_Input.Deactivate();
		if(m_LastMousePos.has_value())
		{
			const vec2 WindowSize(std::max(1.0f, (float)Graphics()->WindowWidth()), std::max(1.0f, (float)Graphics()->WindowHeight()));
			const vec2 RestorePos = m_LastMousePos.value() / vec2(Ui()->Screen()->w, Ui()->Screen()->h) * WindowSize;
			Ui()->OnCursorMove(RestorePos.x - Ui()->UpdatedMousePos().x, RestorePos.y - Ui()->UpdatedMousePos().y);
		}
		m_LastMousePos = std::nullopt;
	}
}

bool CChat::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(m_Mode == MODE_NONE)
		return false;
	Ui()->ConvertMouseMove(&x, &y, CursorType);
	Ui()->OnCursorMove(x, y);
	return true;
}

void CChat::OnMessage(int MsgType, void *pRawMsg)
{
	if(GameClient()->m_SuppressEvents)
		return;

	if(MsgType == NETMSGTYPE_SV_CHAT)
	{
		CNetMsg_Sv_Chat *pMsg = (CNetMsg_Sv_Chat *)pRawMsg;

		/*
		if(g_Config.m_ClCensorChat)
		{
			char aMessage[MAX_CHAT_LENGTH];
			str_copy(aMessage, pMsg->m_pMessage);
			GameClient()->m_Censor.CensorMessage(aMessage);
			AddLine(pMsg->m_ClientId, pMsg->m_Team, aMessage);
		}
		else
			AddLine(pMsg->m_ClientId, pMsg->m_Team, pMsg->m_pMessage);
		*/

		AddLine(pMsg->m_ClientId, pMsg->m_Team, pMsg->m_pMessage);

		if(Client()->State() != IClient::STATE_DEMOPLAYBACK &&
			pMsg->m_ClientId == SERVER_MSG)
		{
			StoreSave(pMsg->m_pMessage);
		}
	}
	else if(MsgType == NETMSGTYPE_SV_COMMANDINFO)
	{
		CNetMsg_Sv_CommandInfo *pMsg = (CNetMsg_Sv_CommandInfo *)pRawMsg;
		if(!m_ServerSupportsCommandInfo)
		{
			m_vServerCommands.clear();
	m_vPendingInviteCommands.clear();
			m_ServerSupportsCommandInfo = true;
		}
		RegisterCommand(pMsg->m_pName, pMsg->m_pArgsFormat, pMsg->m_pHelpText);
	}
	else if(MsgType == NETMSGTYPE_SV_COMMANDINFOREMOVE)
	{
		CNetMsg_Sv_CommandInfoRemove *pMsg = (CNetMsg_Sv_CommandInfoRemove *)pRawMsg;
		UnregisterCommand(pMsg->m_pName);
	}
}

bool CChat::LineShouldHighlight(const char *pLine, const char *pName)
{
	const char *pHit = str_utf8_find_nocase(pLine, pName);

	while(pHit)
	{
		int Length = str_length(pName);

		if(Length > 0 && (pLine == pHit || pHit[-1] == ' ') && (pHit[Length] == 0 || pHit[Length] == ' ' || pHit[Length] == '.' || pHit[Length] == '!' || pHit[Length] == ',' || pHit[Length] == '?' || pHit[Length] == ':'))
			return true;

		pHit = str_utf8_find_nocase(pHit + 1, pName);
	}

	return false;
}

static constexpr const char *SAVES_HEADER[] = {
	"Time",
	"Player",
	"Map",
	"Code",
};

// TODO: remove this in a few releases (in 2027 or later)
//       it got deprecated by CGameClient::StoreSave
void CChat::StoreSave(const char *pText)
{
	const char *pStart = str_find(pText, "Team successfully saved by ");
	const char *pMid = str_find(pText, ". Use '/load ");
	const char *pOn = str_find(pText, "' on ");
	const char *pEnd = str_find(pText, pOn ? " to continue" : "' to continue");

	if(!pStart || !pMid || !pEnd || pMid < pStart || pEnd < pMid || (pOn && (pOn < pMid || pEnd < pOn)))
		return;

	char aName[16];
	str_truncate(aName, sizeof(aName), pStart + 27, pMid - pStart - 27);

	char aSaveCode[64];

	str_truncate(aSaveCode, sizeof(aSaveCode), pMid + 13, (pOn ? pOn : pEnd) - pMid - 13);

	char aTimestamp[20];
	str_timestamp_format(aTimestamp, sizeof(aTimestamp), TimestampFormat::SPACE);

	const bool SavesFileExists = Storage()->FileExists(SAVES_FILE, IStorage::TYPE_SAVE);
	IOHANDLE File = Storage()->OpenFile(SAVES_FILE, IOFLAG_APPEND, IStorage::TYPE_SAVE);
	if(!File)
		return;

	const char *apColumns[4] = {
		aTimestamp,
		aName,
		GameClient()->Map()->BaseName(),
		aSaveCode,
	};

	if(!SavesFileExists)
	{
		CsvWrite(File, 4, SAVES_HEADER);
	}
	CsvWrite(File, 4, apColumns);
	io_close(File);
}

void CChat::AddLine(int ClientId, int Team, const char *pLine)
{
	if(*pLine == 0)
		return;

	if((Team >= 2 || ClientId == SERVER_MSG || pLine[0] == '[') && str_find(pLine, "[AC-CHESS]"))
	{
		if(GameClient()->m_Menus.OnChessNetworkMessage(ClientId, Team, pLine))
			return;
	}

	if((Team >= 2 || ClientId == SERVER_MSG || pLine[0] == '[') && str_find(pLine, "[AC-VOICE]"))
	{
		if(GameClient()->m_AClientVoice.OnVoiceWhisperInvite(ClientId, Team, pLine))
			return;
	}

	if((Team >= 2 || ClientId == SERVER_MSG || pLine[0] == '[') && str_find(pLine, "[AC-MUSIC]"))
	{
		if(GameClient()->m_AClientMusicShare.OnMusicWhisperInvite(ClientId, Team, pLine))
			return;
	}

	// AClient: Detect incoming team invite before chat filters so binds/commands always work
	bool EmitInviteHint = false;
	if((ClientId == SERVER_MSG || Team == TEAM_WHISPER_RECV) && (str_find_nocase(pLine, "invit") || str_find_nocase(pLine, "convid")))
	{
		static constexpr const char *s_apTeamPrefixes[] = {
			"/team ",
			"to team ",
			"join team ",
			"team ",
			"al equipo ",
			"equipo ",
			"time ",
		};
		int InviteTeam = -1;
		for(const char *pPrefix : s_apTeamPrefixes)
		{
			if(const char *pMatch = str_find_nocase(pLine, pPrefix))
			{
				const char *pNum = pMatch + str_length(pPrefix);
				while(*pNum == ' ' || *pNum == '#')
					++pNum;
				if(*pNum >= '0' && *pNum <= '9')
				{
					InviteTeam = str_toint(pNum);
					break;
				}
			}
		}

		if(IsValidInviteTeam(InviteTeam))
		{
			m_LastInviteTeam = InviteTeam;
			m_aLastInviteSender[0] = '\0';
			const char *pQuoteStart = str_find(pLine, "'");
			if(!pQuoteStart)
				pQuoteStart = str_find(pLine, "\"");

			if(pQuoteStart)
			{
				const char QuoteChar = *pQuoteStart;
				const char *pQuoteEnd = str_find(pQuoteStart + 1, QuoteChar == '\'' ? "'" : "\"");
				if(pQuoteEnd && pQuoteEnd > pQuoteStart + 1)
				{
					const int NameLen = (int)(pQuoteEnd - (pQuoteStart + 1));
					str_truncate(m_aLastInviteSender, sizeof(m_aLastInviteSender), pQuoteStart + 1, NameLen);
					if(m_aLastInviteSender[0] == '/')
						m_aLastInviteSender[0] = '\0';
				}
			}
			EmitInviteHint = true;
		}
	}

	if(ClientId == SERVER_MSG)
	{
		GameClient()->m_AClientLocalLogins.OnServerChatMessage(pLine);
	}

	if((ClientId == SERVER_MSG && !g_Config.m_ClShowChatSystem) ||
		(ClientId >= 0 && (GameClient()->m_aClients[ClientId].m_aName[0] == '\0' || // unknown client
					  GameClient()->m_aClients[ClientId].m_ChatIgnore ||
					  (GameClient()->m_Snap.m_LocalClientId != ClientId && g_Config.m_ClShowChatFriends && !GameClient()->m_aClients[ClientId].m_Friend) ||
					  (GameClient()->m_Snap.m_LocalClientId != ClientId && GameClient()->m_aClients[ClientId].m_Foe) ||
					  (GameClient()->m_Snap.m_LocalClientId != ClientId && g_Config.m_ClShowChatTeamMembersOnly && GameClient()->IsOtherTeam(ClientId) && GameClient()->m_Teams.Team(GameClient()->m_Snap.m_LocalClientId) != TEAM_FLOCK))))
		return;

	// TClient
	if(ClientId == CLIENT_MSG && !g_Config.m_AcShowChatClient)
		return;

	// AClient: Filter start line messages
	if(g_Config.m_AcHideStartMessages && ClientId == SERVER_MSG)
	{
		if((str_find(pLine, "Your team has fewer than") && str_find(pLine, "team rank won't count")) ||
			(str_find(pLine, "Team ") && str_find(pLine, "started with")) ||
			str_find(pLine, "You have to be in a team with other tees to start") ||
			str_find(pLine, "Please join a team before you start") ||
			str_find(pLine, "You can't start while loading/saving of team is in progress") ||
			str_find(pLine, "has finished and didn't go through start yet") ||
			str_find(pLine, "wants to start a new round, kill or walk to start"))
		{
			return;
		}
	}

	// TClient
	if(([&]() {
		   if(ClientId == CLIENT_MSG || ClientId == SERVER_MSG)
			   return false;
		   for(const auto LocalClientId : GameClient()->m_aLocalIds)
			   if(LocalClientId == ClientId)
				   return false;
		   auto &Re = GameClient()->m_TClient.m_RegexChatIgnore;
		   return Re.error().empty() && Re.test(pLine);
	   })())
		return;

	// trim right and set maximum length to 256 utf8-characters
	int Length = 0;
	const char *pStr = pLine;
	const char *pEnd = nullptr;
	while(*pStr)
	{
		const char *pStrOld = pStr;
		int Code = str_utf8_decode(&pStr);

		// check if unicode is not empty
		if(!str_utf8_isspace(Code))
		{
			pEnd = nullptr;
		}
		else if(pEnd == nullptr)
		{
			pEnd = pStrOld;
		}

		if(++Length >= MAX_CHAT_LENGTH)
		{
			*(const_cast<char *>(pStr)) = '\0';
			break;
		}
	}
	if(pEnd != nullptr)
		*(const_cast<char *>(pEnd)) = '\0';

	if(*pLine == 0)
		return;

	bool Highlighted = false;

	auto &&FChatMsgCheckAndPrint = [](const CLine &Line) {
		ColorRGBA ChatLogColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
		if(Line.m_Highlighted)
		{
			ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageHighlightColor));
		}
		else
		{
			if(Line.m_Friend && g_Config.m_ClMessageFriend)
				ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageFriendColor));
			else if(Line.m_Team)
				ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageTeamColor));
			else if(Line.m_ClientId == SERVER_MSG)
				ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageSystemColor));
			else if(Line.m_ClientId == CLIENT_MSG)
				ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageClientColor));
			else // regular message
				ChatLogColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageColor));
		}

		const char *pFrom;
		if(Line.m_Whisper)
			pFrom = "chat/whisper";
		else if(Line.m_Team)
			pFrom = "chat/team";
		else if(Line.m_ClientId == SERVER_MSG)
			pFrom = "chat/server";
		else if(Line.m_ClientId == CLIENT_MSG)
			pFrom = "chat/client";
		else
			pFrom = "chat/all";

		log_info_color(color_cast<LOG_COLOR>(ChatLogColor), pFrom, "%s%s%s", Line.m_aName, Line.m_ClientId >= 0 ? ": " : "", Line.m_aText);
	};

	// Custom color for new line
	std::optional<ColorRGBA> CustomColor = std::nullopt;
	if(ClientId == CLIENT_MSG)
		CustomColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageClientColor));

	CLine &PreviousLine = m_aLines[m_CurrentLine];

	auto &&FEmitInviteHint = [&]() {
		if(!EmitInviteHint || !g_Config.m_AcShowChatClient)
			return;
		char aHint[160];
		if(m_aLastInviteSender[0] != '\0')
			str_format(aHint, sizeof(aHint), TCLocalize("[AClient] '%s' te invito al Equipo %d"), m_aLastInviteSender, m_LastInviteTeam);
		else
			str_format(aHint, sizeof(aHint), TCLocalize("[AClient] Invitacion al Equipo %d"), m_LastInviteTeam);
		Echo(aHint);
		CLine &EchoLine = m_aLines[m_CurrentLine];
		if(EchoLine.m_Initialized && EchoLine.m_ClientId == CLIENT_MSG)
		{
			EchoLine.m_InviteTeam = m_LastInviteTeam;
			EchoLine.m_InviteIgnored = false;
			RebuildLine(EchoLine);
		}
	};

	// Team Number:
	// 0 = global; 1 = team; 2 = sending whisper; 3 = receiving whisper

	// If it's a client message, m_aText will have ": " prepended so we have to work around it.
	if(PreviousLine.m_Initialized &&
		PreviousLine.m_TeamNumber == Team &&
		PreviousLine.m_ClientId == ClientId &&
		str_comp(PreviousLine.m_aText, pLine) == 0 &&
		PreviousLine.m_CustomColor == CustomColor)
	{
		PreviousLine.m_TimesRepeated++;
		TextRender()->DeleteTextContainer(PreviousLine.m_TextContainerIndex);
		Graphics()->DeleteQuadContainer(PreviousLine.m_QuadContainerIndex);
		PreviousLine.m_Time = time();
		PreviousLine.m_aYOffset[0] = -1.0f;
		PreviousLine.m_aYOffset[1] = -1.0f;
		PreviousLine.m_PreparedOffsetType = -1;

		FChatMsgCheckAndPrint(PreviousLine);
		FEmitInviteHint();
		return;
	}

	m_CurrentLine = (m_CurrentLine + 1) % MAX_LINES;

	const int Limit = ActiveMaxLines();
	if(Limit < MAX_LINES)
	{
		const int EvictIdx = ((m_CurrentLine - Limit) + MAX_LINES) % MAX_LINES;
		if(m_aLines[EvictIdx].m_Initialized)
			m_aLines[EvictIdx].Reset(*this);
	}
	if(m_Mode != MODE_NONE && m_ChatHistoryScroll > 0)
	{
		m_ChatHistoryScroll = std::min(m_ChatHistoryScroll + 1, std::max(0, Limit - 1));
	}

	CLine &CurrentLine = m_aLines[m_CurrentLine];
	CurrentLine.Reset(*this);
	CurrentLine.m_Initialized = true;
	CurrentLine.m_Time = time();
	CurrentLine.m_aYOffset[0] = -1.0f;
	CurrentLine.m_aYOffset[1] = -1.0f;
	CurrentLine.m_ClientId = ClientId;
	CurrentLine.m_TeamNumber = Team;
	CurrentLine.m_Team = Team == 1;
	CurrentLine.m_Whisper = Team >= 2;
	CurrentLine.m_NameColor = -2;
	CurrentLine.m_CustomColor = CustomColor;

	// check for highlighted name
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		if(ClientId >= 0 && ClientId != GameClient()->m_aLocalIds[0] && ClientId != GameClient()->m_aLocalIds[1])
		{
			for(int LocalId : GameClient()->m_aLocalIds)
			{
				Highlighted |= LocalId >= 0 && LineShouldHighlight(pLine, GameClient()->m_aClients[LocalId].m_aName);
			}
		}
	}
	else
	{
		// on demo playback use local id from snap directly,
		// since m_aLocalIds isn't valid there
		Highlighted |= GameClient()->m_Snap.m_LocalClientId >= 0 && LineShouldHighlight(pLine, GameClient()->m_aClients[GameClient()->m_Snap.m_LocalClientId].m_aName);
	}
	CurrentLine.m_Highlighted = Highlighted;

	// AClient: Detect mentions (Highlighted) and incoming whispers to track last tag & AFK auto-reply
	if((Highlighted || Team == TEAM_WHISPER_RECV) && ClientId >= 0 && ClientId < MAX_CLIENTS && ClientId != GameClient()->m_aLocalIds[0] && (!GameClient()->Client()->DummyConnected() || ClientId != GameClient()->m_aLocalIds[1]))
	{
		const char *pSender = GameClient()->m_aClients[ClientId].m_aName;
		if(pSender && pSender[0] != '\0')
		{
			str_copy(m_aLastTaggedPlayer, pSender, sizeof(m_aLastTaggedPlayer));
			m_LastTaggedClientId = ClientId;
			m_LastTaggedTime = time();
			m_LastTaggedTeam = Team;

			bool WindowActive = GameClient()->EngineGraphics() && GameClient()->EngineGraphics()->WindowActive();
			if(!WindowActive)
			{
				m_TaggedWhileTabbed = true;
				m_TaggedWhileTabbedCount++;

				if(g_Config.m_AcAfkAutoReply && g_Config.m_AcAfkAutoReplyMsg[0] != '\0')
				{
					int64_t NowTime = time();
					int64_t CooldownTicks = time_freq() * (int64_t)g_Config.m_AcAfkAutoReplyCooldown;
					if(NowTime - m_aLastAfkReplyTime[ClientId] >= CooldownTicks)
					{
						char aAfkMsg[256];
						if(Team == TEAM_WHISPER_RECV)
						{
							str_format(aAfkMsg, sizeof(aAfkMsg), "/w %s %s", m_aLastTaggedPlayer, g_Config.m_AcAfkAutoReplyMsg);
							SendChat(0, aAfkMsg);
						}
						else
						{
							str_format(aAfkMsg, sizeof(aAfkMsg), "%s: %s", m_aLastTaggedPlayer, g_Config.m_AcAfkAutoReplyMsg);
							SendChat(Team == 1 ? 1 : 0, aAfkMsg);
						}
						m_aLastAfkReplyTime[ClientId] = NowTime;
					}
				}
			}
		}
	}

	str_copy(CurrentLine.m_aText, pLine);

	if(CurrentLine.m_ClientId == SERVER_MSG)
	{
		str_copy(CurrentLine.m_aName, "*** ");
	}
	else if(CurrentLine.m_ClientId == CLIENT_MSG)
	{
		str_copy(CurrentLine.m_aName, "— ");
	}
	else
	{
		const auto &LineAuthor = GameClient()->m_aClients[CurrentLine.m_ClientId];

		if(LineAuthor.m_Active)
		{
			if(LineAuthor.m_Team == TEAM_SPECTATORS)
				CurrentLine.m_NameColor = TEAM_SPECTATORS;

			if(GameClient()->IsTeamPlay())
			{
				if(LineAuthor.m_Team == TEAM_RED)
					CurrentLine.m_NameColor = TEAM_RED;
				else if(LineAuthor.m_Team == TEAM_BLUE)
					CurrentLine.m_NameColor = TEAM_BLUE;
			}
		}

		if(Team == TEAM_WHISPER_SEND)
		{
			str_copy(CurrentLine.m_aName, "→");
			if(LineAuthor.m_Active)
			{
				str_append(CurrentLine.m_aName, " ");
				str_append(CurrentLine.m_aName, LineAuthor.m_aName);
			}
			CurrentLine.m_NameColor = TEAM_BLUE;
			CurrentLine.m_Highlighted = false;
			Highlighted = false;
		}
		else if(Team == TEAM_WHISPER_RECV)
		{
			str_copy(CurrentLine.m_aName, "←");
			if(LineAuthor.m_Active)
			{
				str_append(CurrentLine.m_aName, " ");
				str_append(CurrentLine.m_aName, LineAuthor.m_aName);
			}
			CurrentLine.m_NameColor = TEAM_RED;
			CurrentLine.m_Highlighted = true;
			Highlighted = true;
		}
		else
		{
			str_copy(CurrentLine.m_aName, LineAuthor.m_aName);
		}

		if(LineAuthor.m_Active)
		{
			CurrentLine.m_Friend = LineAuthor.m_Friend;
			CurrentLine.m_pManagedTeeRenderInfo = GameClient()->CreateManagedTeeRenderInfo(LineAuthor);
		}
	}

	FChatMsgCheckAndPrint(CurrentLine);

	// play sound
	int64_t Now = time();
	if(ClientId == SERVER_MSG)
	{
		if(Now - m_aLastSoundPlayed[CHAT_SERVER] >= time_freq() * 3 / 10)
		{
			if(g_Config.m_SndServerMessage)
			{
				GameClient()->m_Sounds.Play(CSounds::CHN_GUI, SOUND_CHAT_SERVER, 1.0f);
				m_aLastSoundPlayed[CHAT_SERVER] = Now;
			}
		}
	}
	else if(ClientId == CLIENT_MSG)
	{
		// No sound yet
	}
	else if(Highlighted && Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		if(Now - m_aLastSoundPlayed[CHAT_HIGHLIGHT] >= time_freq() * 3 / 10)
		{
			char aBuf[1024];
			str_format(aBuf, sizeof(aBuf), "%s: %s", CurrentLine.m_aName, CurrentLine.m_aText);
			Client()->Notify("AClient Chat", aBuf);
			if(g_Config.m_SndHighlight)
			{
				GameClient()->m_Sounds.Play(CSounds::CHN_GUI, SOUND_CHAT_HIGHLIGHT, 1.0f);
				m_aLastSoundPlayed[CHAT_HIGHLIGHT] = Now;
			}

			if(g_Config.m_ClEditor)
			{
				GameClient()->Editor()->UpdateMentions();
			}
		}
	}
	else if(Team != TEAM_WHISPER_SEND)
	{
		if(Now - m_aLastSoundPlayed[CHAT_CLIENT] >= time_freq() * 3 / 10)
		{
			bool PlaySound = CurrentLine.m_Team ? g_Config.m_SndTeamChat : g_Config.m_SndChat;
#if defined(CONF_VIDEORECORDER)
			if(IVideo::Current())
			{
				PlaySound &= (bool)g_Config.m_ClVideoShowChat;
			}
#endif
			if(PlaySound)
			{
				GameClient()->m_Sounds.Play(CSounds::CHN_GUI, SOUND_CHAT_CLIENT, 1.0f);
				m_aLastSoundPlayed[CHAT_CLIENT] = Now;
			}
		}
	}

	// TClient
	GameClient()->m_Translate.AutoTranslate(CurrentLine);

	FEmitInviteHint();
}

void CChat::OnPrepareLines(float y)
{
	float x = 5.0f;
	float FontSize = this->FontSize();
	EnsureInviteButtonCache(FontSize);

	const bool IsScoreBoardOpen = GameClient()->m_Scoreboard.IsActive() && (Graphics()->ScreenAspect() > 1.7f); // only assume scoreboard when screen ratio is widescreen(something around 16:9)
	const bool HudEditorActive = GameClient()->m_HudEditor.IsActive();
	const bool ShowLargeArea = m_Show || HudEditorActive || (m_Mode != MODE_NONE && g_Config.m_ClShowChat == 1) || g_Config.m_ClShowChat == 2;
	m_PrevScoreBoardShowed = IsScoreBoardOpen;
	m_PrevShowChat = ShowLargeArea;

	const int TeeSize = MessageTeeSize();
	float RealMsgPaddingX = MessagePaddingX();
	float RealMsgPaddingY = MessagePaddingY();
	float RealMsgPaddingTee = TeeSize + MESSAGE_TEE_PADDING_RIGHT;

	if(g_Config.m_ClChatOld)
	{
		RealMsgPaddingX = 0;
		RealMsgPaddingY = 0;
		RealMsgPaddingTee = 0;
	}

	int64_t Now = time();
	float LineWidth = (IsScoreBoardOpen ? std::max(85.0f, FontSize * 85.0f / 6.0f) : g_Config.m_ClChatWidth * m_HudScale) - (RealMsgPaddingX * 1.5f) - RealMsgPaddingTee;

	float HeightLimit = HudLayout::HasPositionOverride(HudLayout::MODULE_CHAT) ? 0.0f : (IsScoreBoardOpen ? 180.0f : (m_PrevShowChat ? 50.0f : 200.0f));
	float Begin = x;
	float TextBegin = Begin + RealMsgPaddingX / 2.0f;
	int OffsetType = IsScoreBoardOpen ? 1 : 0;

	ClampChatHistoryScroll();
	const int Limit = ActiveMaxLines();
	const int StartLine = (m_Mode != MODE_NONE) ? m_ChatHistoryScroll : 0;

	for(int i = StartLine; i < Limit; i++)
	{
		CLine &Line = m_aLines[((m_CurrentLine - i) + MAX_LINES) % MAX_LINES];
		if(!Line.m_Initialized)
			break;
		if(Now > Line.m_Time + 16 * time_freq() && !m_PrevShowChat)
			break;

		if(Line.m_TextContainerIndex.Valid() && Line.m_PreparedOffsetType == OffsetType && Line.m_aYOffset[OffsetType] >= 0.0f)
		{
			y -= Line.m_aYOffset[OffsetType];
			if(y < HeightLimit)
				break;
			continue;
		}

		TextRender()->DeleteTextContainer(Line.m_TextContainerIndex);
		Graphics()->DeleteQuadContainer(Line.m_QuadContainerIndex);

		char aClientId[16] = "";
		if(g_Config.m_ClShowIds && Line.m_ClientId >= 0 && Line.m_aName[0] != '\0')
		{
			GameClient()->FormatClientId(Line.m_ClientId, aClientId, EClientIdFormat::INDENT_AUTO);
		}

		char aCount[12];
		if(Line.m_ClientId < 0)
			str_format(aCount, sizeof(aCount), "[%d] ", Line.m_TimesRepeated + 1);
		else
			str_format(aCount, sizeof(aCount), " [%d]", Line.m_TimesRepeated + 1);

		const char *pText = Line.m_aText;
		if(Config()->m_ClStreamerMode && Line.m_ClientId == SERVER_MSG)
		{
			if(str_startswith(Line.m_aText, "Team save in progress. You'll be able to load with '/load ") && str_endswith(Line.m_aText, "'"))
			{
				pText = "Team save in progress. You'll be able to load with '/load *** *** ***'";
			}
			else if(str_startswith(Line.m_aText, "Team save in progress. You'll be able to load with '/load") && str_endswith(Line.m_aText, "if it fails"))
			{
				pText = "Team save in progress. You'll be able to load with '/load *** *** ***' if save is successful or with '/load *** *** ***' if it fails";
			}
			else if(str_startswith(Line.m_aText, "Team successfully saved by ") && str_endswith(Line.m_aText, " to continue"))
			{
				pText = "Team successfully saved by ***. Use '/load *** *** ***' to continue";
			}
		}

		const CColoredParts ColoredParts(pText, Line.m_ClientId == CLIENT_MSG);
		if(!ColoredParts.Colors().empty() && ColoredParts.Colors()[0].m_Index == 0)
			Line.m_CustomColor = ColoredParts.Colors()[0].m_Color;
		pText = ColoredParts.Text();

		const char *pTranslatedError = nullptr;
		const char *pTranslatedText = nullptr;
		const char *pTranslatedLanguage = nullptr;
		if(!Line.m_TranslateHidden && Line.m_pTranslateResponse != nullptr && Line.m_pTranslateResponse->m_Text[0])
		{
			// If hidden and there is translated text
			if(pText != Line.m_aText)
			{
				pTranslatedError = TCLocalize("Translated text hidden due to streamer mode");
			}
			else if(Line.m_pTranslateResponse->m_Error)
			{
				pTranslatedError = Line.m_pTranslateResponse->m_Text;
			}
			else
			{
				pTranslatedText = Line.m_pTranslateResponse->m_Text;
				if(Line.m_pTranslateResponse->m_Language[0] != '\0')
					pTranslatedLanguage = Line.m_pTranslateResponse->m_Language;
			}
		}

		const bool HasInviteBtn = !Line.m_InviteIgnored && IsValidInviteTeam(Line.m_InviteTeam);
		const float LeftPad = RealMsgPaddingX * 0.5f;
		const float RightPad = g_Config.m_ClChatOld ? 1.0f : std::max(RealMsgPaddingX * 0.6f, MessageRounding() * 0.75f);
		const float InviteBtnGap = FontSize * 0.45f;
		const float InviteBtnBetweenGap = FontSize * 0.25f;
		const float AcceptBtnW = HasInviteBtn ? InviteAcceptButtonWidth(FontSize) : 0.0f;
		const float IgnoreBtnW = HasInviteBtn ? InviteIgnoreButtonWidth(FontSize) : 0.0f;
		const float InviteTotalBtnsW = HasInviteBtn ? (AcceptBtnW + InviteBtnBetweenGap + IgnoreBtnW) : 0.0f;
		const float InviteBtnH = HasInviteBtn ? InviteButtonHeight(FontSize) : 0.0f;
		const float InviteBtnRowH = InviteBtnH + RealMsgPaddingY;
		const float InviteBtnGapY = std::max(FontSize * 0.15f, RealMsgPaddingY * 0.35f);
		const float MaxBubbleWidth = IsScoreBoardOpen ? std::max(85.0f, FontSize * 85.0f / 6.0f) : g_Config.m_ClChatWidth * m_HudScale;
		const float InlineAvailTextW = MaxBubbleWidth - LeftPad - InviteBtnGap - InviteTotalBtnsW - RightPad;
		const bool InviteBtnBelow = HasInviteBtn && (InlineAvailTextW < FontSize * 8.0f);
		const float EffectiveLineWidth = !HasInviteBtn ? LineWidth :
			(InviteBtnBelow ? std::max(FontSize * 6.0f, MaxBubbleWidth - LeftPad - RightPad) : InlineAvailTextW);

		// get the y offset (calculate it if we haven't done that yet)
		if(Line.m_aYOffset[OffsetType] < 0.0f)
		{
			CTextCursor MeasureCursor;
			MeasureCursor.SetPosition(vec2(TextBegin, 0.0f));
			MeasureCursor.m_FontSize = FontSize;
			MeasureCursor.m_Flags = 0;
			MeasureCursor.m_LineWidth = EffectiveLineWidth;

			if(Line.m_ClientId >= 0 && Line.m_aName[0] != '\0')
			{
				MeasureCursor.m_X += RealMsgPaddingTee;

				if(Line.m_Friend && g_Config.m_ClMessageFriend)
				{
					TextRender()->TextEx(&MeasureCursor, "♥ ");
				}
			}

			TextRender()->TextEx(&MeasureCursor, aClientId);
			TextRender()->TextEx(&MeasureCursor, Line.m_aName);
			if(Line.m_TimesRepeated > 0)
				TextRender()->TextEx(&MeasureCursor, aCount);

			if(Line.m_ClientId >= 0 && Line.m_aName[0] != '\0')
			{
				TextRender()->TextEx(&MeasureCursor, ": ");
			}

			CTextCursor AppendCursor = MeasureCursor;
			AppendCursor.m_LongestLineWidth = 0.0f;
			if(!IsScoreBoardOpen && !g_Config.m_ClChatOld)
			{
				AppendCursor.m_StartX = MeasureCursor.m_X;
				AppendCursor.m_LineWidth -= MeasureCursor.m_LongestLineWidth;
			}

			if(pTranslatedText)
			{
				TextRender()->TextEx(&AppendCursor, pTranslatedText);
				if(pTranslatedLanguage)
				{
					TextRender()->TextEx(&AppendCursor, " [");
					TextRender()->TextEx(&AppendCursor, pTranslatedLanguage);
					TextRender()->TextEx(&AppendCursor, "]");
				}
				TextRender()->TextEx(&AppendCursor, "\n");
				AppendCursor.m_FontSize *= 0.8f;
				TextRender()->TextEx(&AppendCursor, pText);
				AppendCursor.m_FontSize /= 0.8f;
			}
			else if(pTranslatedError)
			{
				TextRender()->TextEx(&AppendCursor, pText);
				TextRender()->TextEx(&AppendCursor, "\n");
				AppendCursor.m_FontSize *= 0.8f;
				TextRender()->TextEx(&AppendCursor, pTranslatedError);
				AppendCursor.m_FontSize /= 0.8f;
			}
			else
			{
				TextRender()->TextEx(&AppendCursor, pText);
			}

			float LineHeight = AppendCursor.Height() + RealMsgPaddingY;
			if(HasInviteBtn && InviteBtnBelow)
				LineHeight = RealMsgPaddingY * 0.5f + AppendCursor.Height() + InviteBtnGapY + InviteBtnRowH;
			Line.m_aYOffset[OffsetType] = LineHeight;
		}

		y -= Line.m_aYOffset[OffsetType];

		// cut off if msgs waste too much space
		if(y < HeightLimit)
			break;

		// the position the text was created
		Line.m_TextYOffset = y + RealMsgPaddingY / 2.0f;

		int CurRenderFlags = TextRender()->GetRenderFlags();
		TextRender()->SetRenderFlags(CurRenderFlags | ETextRenderFlags::TEXT_RENDER_FLAG_NO_AUTOMATIC_QUAD_UPLOAD);

		// reset the cursor
		CTextCursor LineCursor;
		LineCursor.SetPosition(vec2(TextBegin, Line.m_TextYOffset));
		LineCursor.m_FontSize = FontSize;
		LineCursor.m_LineWidth = EffectiveLineWidth;

		// Message is from valid player
		if(Line.m_ClientId >= 0 && Line.m_aName[0] != '\0')
		{
			LineCursor.m_X += RealMsgPaddingTee;

			if(Line.m_Friend && g_Config.m_ClMessageFriend)
			{
				TextRender()->TextColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageFriendColor)).WithAlpha(1.0f));
				TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &LineCursor, "♥ ");
			}
		}

		// render name
		ColorRGBA NameColor;
		if(Line.m_CustomColor)
			NameColor = *Line.m_CustomColor;
		else if(Line.m_ClientId == SERVER_MSG)
			NameColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageSystemColor));
		else if(Line.m_ClientId == CLIENT_MSG)
			NameColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageClientColor));
		else if(Line.m_ClientId >= 0 && g_Config.m_TcWarList && g_Config.m_TcWarListChat && GameClient()->m_WarList.GetAnyWar(Line.m_ClientId)) // TClient
			NameColor = GameClient()->m_WarList.GetPriorityColor(Line.m_ClientId);
		else if(Line.m_Team)
			NameColor = CalculateNameColor(ColorHSLA(g_Config.m_ClMessageTeamColor));
		else if(Line.m_NameColor == TEAM_RED)
			NameColor = ColorRGBA(1.0f, 0.5f, 0.5f, 1.0f);
		else if(Line.m_NameColor == TEAM_BLUE)
			NameColor = ColorRGBA(0.7f, 0.7f, 1.0f, 1.0f);
		else if(Line.m_NameColor == TEAM_SPECTATORS)
			NameColor = ColorRGBA(0.75f, 0.5f, 0.75f, 1.0f);
		else if(Line.m_ClientId >= 0 && g_Config.m_ClChatTeamColors && GameClient()->m_Teams.Team(Line.m_ClientId))
			NameColor = GameClient()->GetDDTeamColor(GameClient()->m_Teams.Team(Line.m_ClientId), 0.75f);
		else
			NameColor = ColorRGBA(0.8f, 0.8f, 0.8f, 1.0f);

		TextRender()->TextColor(NameColor);
		TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &LineCursor, aClientId);
		TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &LineCursor, Line.m_aName);

		if(Line.m_TimesRepeated > 0)
		{
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.3f);
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &LineCursor, aCount);
		}

		if(Line.m_ClientId >= 0 && Line.m_aName[0] != '\0')
		{
			TextRender()->TextColor(NameColor);
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &LineCursor, ": ");
		}

		ColorRGBA Color;
		if(Line.m_CustomColor)
			Color = *Line.m_CustomColor;
		else if(Line.m_ClientId == SERVER_MSG)
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageSystemColor));
		else if(Line.m_ClientId == CLIENT_MSG)
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageClientColor));
		else if(Line.m_Highlighted)
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageHighlightColor));
		else if(Line.m_Team)
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageTeamColor));
		else // regular message
			Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageColor));
		TextRender()->TextColor(Color);

		CTextCursor AppendCursor = LineCursor;
		AppendCursor.m_LongestLineWidth = 0.0f;
		if(!IsScoreBoardOpen && !g_Config.m_ClChatOld)
		{
			AppendCursor.m_StartX = LineCursor.m_X;
			AppendCursor.m_LineWidth -= LineCursor.m_LongestLineWidth;
		}

		if(pTranslatedText)
		{
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pTranslatedText);
			if(pTranslatedLanguage)
			{
				ColorRGBA ColorLang = Color;
				ColorLang.r *= 0.8f;
				ColorLang.g *= 0.8f;
				ColorLang.b *= 0.8f;
				TextRender()->TextColor(ColorLang);
				TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, " [");
				TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pTranslatedLanguage);
				TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, "]");
			}
			ColorRGBA ColorSub = Color;
			ColorSub.r *= 0.7f;
			ColorSub.g *= 0.7f;
			ColorSub.b *= 0.7f;
			TextRender()->TextColor(ColorSub);
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, "\n");
			AppendCursor.m_FontSize *= 0.8f;
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pText);
			AppendCursor.m_FontSize /= 0.8f;
			TextRender()->TextColor(Color);
		}
		else if(pTranslatedError)
		{
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pText);
			ColorRGBA ColorSub = Color;
			ColorSub.r = 0.7f;
			ColorSub.g = 0.6f;
			ColorSub.b = 0.6f;
			TextRender()->TextColor(ColorSub);
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, "\n");
			AppendCursor.m_FontSize *= 0.8f;
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pTranslatedError);
			AppendCursor.m_FontSize /= 0.8f;
			TextRender()->TextColor(Color);
		}
		else
		{
			ColoredParts.AddSplitsToCursor(AppendCursor);
			TextRender()->CreateOrAppendTextContainer(Line.m_TextContainerIndex, &AppendCursor, pText);
			AppendCursor.m_vColorSplits.clear();
		}

		float TextContentWidth = 0.0f;
		if(Line.m_aText[0] != '\0' || Line.m_aName[0] != '\0')
		{
			if(!IsScoreBoardOpen && !g_Config.m_ClChatOld)
				TextContentWidth = LineCursor.m_LongestLineWidth + AppendCursor.m_LongestLineWidth;
			else
				TextContentWidth = std::max(LineCursor.m_LongestLineWidth, AppendCursor.m_LongestLineWidth);
		}
		float FullWidth = RealMsgPaddingX * 1.5f + TextContentWidth;
		if(HasInviteBtn)
		{
			if(InviteBtnBelow)
			{
				const float TextHeight = AppendCursor.Height();
				Line.m_aInviteBtnOffsetX[OffsetType] = LeftPad;
				Line.m_aInviteBtnOffsetY[OffsetType] = RealMsgPaddingY * 0.5f + TextHeight + InviteBtnGapY;
				Line.m_aInviteBtnH[OffsetType] = InviteBtnRowH;
				FullWidth = std::max(LeftPad + TextContentWidth + RightPad, LeftPad + InviteTotalBtnsW + RightPad);
			}
			else
			{
				Line.m_aInviteBtnOffsetX[OffsetType] = LeftPad + TextContentWidth + InviteBtnGap;
				Line.m_aInviteBtnOffsetY[OffsetType] = std::max(0.0f, (Line.m_aYOffset[OffsetType] - InviteBtnRowH) * 0.5f);
				Line.m_aInviteBtnH[OffsetType] = InviteBtnRowH;
				FullWidth = Line.m_aInviteBtnOffsetX[OffsetType] + InviteTotalBtnsW + RightPad;
			}
		}
		else
		{
			Line.m_aInviteBtnOffsetX[OffsetType] = 0.0f;
			Line.m_aInviteBtnOffsetY[OffsetType] = 0.0f;
			Line.m_aInviteBtnH[OffsetType] = 0.0f;
		}
		Line.m_aBoxWidth[OffsetType] = FullWidth;

		if(!g_Config.m_ClChatOld && (Line.m_aText[0] != '\0' || Line.m_aName[0] != '\0'))
		{
			Graphics()->SetColor(1, 1, 1, 1);
			Line.m_QuadContainerIndex = Graphics()->CreateRectQuadContainer(Begin, y, FullWidth, Line.m_aYOffset[OffsetType], MessageRounding(), IGraphics::CORNER_ALL);
		}

		TextRender()->SetRenderFlags(CurRenderFlags);
		if(Line.m_TextContainerIndex.Valid())
		{
			TextRender()->UploadTextContainer(Line.m_TextContainerIndex);
			Line.m_PreparedOffsetType = OffsetType;
		}
	}

	TextRender()->TextColor(TextRender()->DefaultTextColor());
}

void CChat::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	bool CurrentWindowActive = GameClient()->EngineGraphics() && GameClient()->EngineGraphics()->WindowActive();
	if(CurrentWindowActive && !m_PrevWindowActive)
	{
		if(m_TaggedWhileTabbed && g_Config.m_AcAfkNotifyOnReturn && m_aLastTaggedPlayer[0] != '\0')
		{
			char aNotice[160];
			if(m_TaggedWhileTabbedCount > 1)
				str_format(aNotice, sizeof(aNotice), TCLocalize("[AClient] Mientras estabas tabulado recibiste %d menciones (ultimo: '%s'). Usa tu bind de saludo para responderle."), m_TaggedWhileTabbedCount, m_aLastTaggedPlayer);
			else
				str_format(aNotice, sizeof(aNotice), TCLocalize("[AClient] Mientras estabas tabulado te taggeo '%s'. Usa tu bind de saludo para responderle."), m_aLastTaggedPlayer);
			Echo(aNotice);
		}
		m_TaggedWhileTabbed = false;
		m_TaggedWhileTabbedCount = 0;
	}
	m_PrevWindowActive = CurrentWindowActive;

	// send pending chat messages
	// send pending chat messages
	if(!m_vPendingInviteCommands.empty())
	{
		const int LocalId = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
		const int LocalTeam = (LocalId >= 0 && LocalId < MAX_CLIENTS) ? GameClient()->m_Teams.Team(LocalId) : TEAM_FLOCK;
		if(Client()->State() != IClient::STATE_ONLINE || LocalTeam <= TEAM_FLOCK || LocalTeam >= TEAM_SUPER)
		{
			m_vPendingInviteCommands.clear();
		}
		else if(m_LastChatSend + (time_freq() * 5) / 2 < time())
		{
			std::string NextCmd = m_vPendingInviteCommands.front();
			m_vPendingInviteCommands.erase(m_vPendingInviteCommands.begin());
			SendChat(0, NextCmd.c_str());
		}
	}
	else if(m_PendingChatCounter > 0 && m_LastChatSend + time_freq() < time())
	{
		CHistoryEntry *pEntry = m_History.Last();
		for(int i = m_PendingChatCounter - 1; pEntry; --i, pEntry = m_History.Prev(pEntry))
		{
			if(i == 0)
			{
				SendChat(pEntry->m_Team, pEntry->m_aText);
				break;
			}
		}
		--m_PendingChatCounter;
	}

	const float Height = 300.0f;
	const float Width = Height * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(Width, Height);
	m_TranslateButtonRectValid = false;
	m_NumVisibleHits = 0;

	const bool HudEditorActive = GameClient()->m_HudEditor.IsActive();
	if(!HudEditorActive && !HudLayout::IsEnabled(HudLayout::MODULE_CHAT))
		return;

	const HudLayout::SModuleLayout ChatLayout = HudLayout::Get(HudLayout::MODULE_CHAT, Width, Height);
	const bool PosOverride = HudLayout::HasPositionOverride(HudLayout::MODULE_CHAT);
	const float AlphaMult = HudLayout::AlphaFactor(HudLayout::MODULE_CHAT);
	const float NewHudScale = std::clamp(ChatLayout.m_Scale / 100.0f, 0.4f, 2.0f);
	if(std::abs(NewHudScale - m_HudScale) > 0.001f)
	{
		static int64_t s_LastScaleRebuildTime = 0;
		const int64_t NowTick = time_get();
		if(!HudEditorActive || !Input()->KeyIsPressed(KEY_MOUSE_1) || NowTick - s_LastScaleRebuildTime >= time_freq() / 20)
		{
			m_HudScale = NewHudScale;
			s_LastScaleRebuildTime = NowTick;
			RebuildChat();
		}
	}

	float x = 5.0f;
	const float ChatBoxW = std::clamp((float)g_Config.m_ClChatWidth, 80.0f, Width) * m_HudScale;
	const float ChatBoxH = 58.0f * m_HudScale;

	// TClient
	float y = 300.0f - (20.0f * FontSize() / 6.0f + (g_Config.m_TcStatusBar ? g_Config.m_TcStatusBarHeight : 0.0f));
	// float y = 300.0f - 20.0f * FontSize() / 6.0f;
	float ScaledFontSize = FontSize() * (8.0f / 6.0f);
	if(PosOverride)
	{
		x = std::clamp(ChatLayout.m_X, 0.0f, std::max(0.0f, Width - ChatBoxW));
		const float BoxTop = std::clamp(ChatLayout.m_Y, 0.0f, std::max(0.0f, Height - ChatBoxH));
		const float BoxBottom = BoxTop + ChatBoxH;
		y = (m_Mode != MODE_NONE) ? (BoxBottom - ScaledFontSize * 1.15f) : BoxBottom;
	}
	const float PreviewBaseY = y;

	if(m_Mode != MODE_NONE)
	{
		// render chat input
		CTextCursor InputCursor;
		InputCursor.SetPosition(vec2(x, y));
		InputCursor.m_FontSize = ScaledFontSize;
		InputCursor.m_LineWidth = PosOverride ? std::max(ChatBoxW - 10.0f, 80.0f) : std::max(Width - 190.0f, 190.0f);

		if(m_Mode == MODE_ALL)
			TextRender()->TextEx(&InputCursor, Localize("All"));
		else if(m_Mode == MODE_TEAM)
			TextRender()->TextEx(&InputCursor, Localize("Team"));
		else
			TextRender()->TextEx(&InputCursor, Localize("Chat"));

		TextRender()->TextEx(&InputCursor, ": ");

		const float MessageMaxWidth = InputCursor.m_LineWidth - (InputCursor.m_X - InputCursor.m_StartX);
		const CUIRect ClippingRect = {InputCursor.m_X, InputCursor.m_Y, MessageMaxWidth, 2.25f * InputCursor.m_FontSize};
		const float XScale = Graphics()->ScreenWidth() / Width;
		const float YScale = Graphics()->ScreenHeight() / Height;
		Graphics()->ClipEnable((int)(ClippingRect.x * XScale), (int)(ClippingRect.y * YScale), (int)(ClippingRect.w * XScale), (int)(ClippingRect.h * YScale));

		float ScrollOffset = m_Input.GetScrollOffset();
		float ScrollOffsetChange = m_Input.GetScrollOffsetChange();

		if(m_TranslateSettingsInputActive && Ui()->IsPopupOpen(&m_TranslateSettingsPopupId))
			m_Input.Deactivate();
		else
		{
			m_TranslateSettingsInputActive = false;
			m_Input.Activate(EInputPriority::CHAT); // Ensure that the input is active
		}
		const CUIRect InputCursorRect = {InputCursor.m_X, InputCursor.m_Y - ScrollOffset, 0.0f, 0.0f};
		const bool WasChanged = m_Input.WasChanged();
		const bool WasCursorChanged = m_Input.WasCursorChanged();
		const bool Changed = WasChanged || WasCursorChanged;
		const STextBoundingBox BoundingBox = m_Input.Render(&InputCursorRect, InputCursor.m_FontSize, TEXTALIGN_TL, Changed, MessageMaxWidth, 0.0f);

		Graphics()->ClipDisable();

		// Scroll up or down to keep the caret inside the clipping rect
		const float CaretPositionY = m_Input.GetCaretPosition().y - ScrollOffsetChange;
		if(CaretPositionY < ClippingRect.y)
			ScrollOffsetChange -= ClippingRect.y - CaretPositionY;
		else if(CaretPositionY + InputCursor.m_FontSize > ClippingRect.y + ClippingRect.h)
			ScrollOffsetChange += CaretPositionY + InputCursor.m_FontSize - (ClippingRect.y + ClippingRect.h);

		Ui()->DoSmoothScrollLogic(&ScrollOffset, &ScrollOffsetChange, ClippingRect.h, BoundingBox.m_H);

		m_Input.SetScrollOffset(ScrollOffset);
		m_Input.SetScrollOffsetChange(ScrollOffsetChange);

		// Autocompletion hint
		// Autocompletion hint
		if(str_startswith_nocase(m_Input.GetString(), "/invite ") && m_Input.GetString()[8] != '\0')
		{
			const char *pArg = m_Input.GetString() + 8;
			const char *apInviteSubCmds[2] = {"all", "friends"};
			for(const char *pSubCmd : apInviteSubCmds)
			{
				if(str_startswith_nocase(pSubCmd, pArg) && str_comp_nocase(pSubCmd, pArg) != 0)
				{
					InputCursor.m_X = InputCursor.m_X + TextRender()->TextWidth(InputCursor.m_FontSize, m_Input.GetString(), -1, InputCursor.m_LineWidth);
					InputCursor.m_Y = m_Input.GetCaretPosition().y;
					TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.5f);
					TextRender()->TextEx(&InputCursor, pSubCmd + str_length(pArg));
					TextRender()->TextColor(TextRender()->DefaultTextColor());
					break;
				}
			}
		}
		else if(m_Input.GetString()[0] == '/' && m_Input.GetString()[1] != '\0' && !m_vServerCommands.empty())
		{
			for(const auto &Command : m_vServerCommands)
			{
				if(str_startswith_nocase(Command.m_aName, m_Input.GetString() + 1))
				{
					InputCursor.m_X = InputCursor.m_X + TextRender()->TextWidth(InputCursor.m_FontSize, m_Input.GetString(), -1, InputCursor.m_LineWidth);
					InputCursor.m_Y = m_Input.GetCaretPosition().y;
					TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.5f);
					TextRender()->TextEx(&InputCursor, Command.m_aName + str_length(m_Input.GetString() + 1));
					TextRender()->TextColor(TextRender()->DefaultTextColor());
					break;
				}
			}
		}

		const float TranslateButtonSize = std::max(18.0f, InputCursor.m_FontSize * 1.75f);
		const float TranslateButtonGap = 4.0f;
		const float ChatBoxRight = std::min(ClippingRect.x + ClippingRect.w, x + ChatBoxW);
		const float TranslateButtonX = (ChatBoxRight + TranslateButtonGap + TranslateButtonSize > Width) ?
						       std::max(0.0f, x - TranslateButtonGap - TranslateButtonSize) :
						       (ChatBoxRight + TranslateButtonGap);
		const float UiScale = Ui()->Screen()->h / Height;
		m_TranslateButtonRect = {
			TranslateButtonX,
			y,
			TranslateButtonSize,
			InputCursor.m_FontSize};
		m_TranslateButtonUiRect = {
			m_TranslateButtonRect.x * UiScale,
			m_TranslateButtonRect.y * UiScale,
			m_TranslateButtonRect.w * UiScale,
			m_TranslateButtonRect.h * UiScale};
		m_TranslateButtonRectValid = true;
		Ui()->MapScreen();
		RenderTranslateSettingsButton(m_TranslateButtonUiRect);
		Graphics()->MapScreenToSize(Width, Height);
	}

	bool ShowChat = true;
#if defined(CONF_VIDEORECORDER)
	if(!((g_Config.m_ClShowChat && !IVideo::Current()) || (g_Config.m_ClVideoShowChat && IVideo::Current())))
#else
	if(!g_Config.m_ClShowChat)
#endif
		ShowChat = false;
	if(!HudEditorActive && g_Config.m_ClFocusMode && g_Config.m_ClFocusModeHideChat)
		ShowChat = false;

	if(!ShowChat)
	{
		if(HudEditorActive)
		{
			const float BoxX = PosOverride ? std::clamp(ChatLayout.m_X, 0.0f, std::max(0.0f, Width - ChatBoxW)) : 5.0f;
			const float BoxY = PosOverride ? std::clamp(ChatLayout.m_Y, 0.0f, std::max(0.0f, Height - ChatBoxH)) : std::max(0.0f, PreviewBaseY - ChatBoxH);
			Graphics()->DrawRect(BoxX, BoxY, ChatBoxW, ChatBoxH, ColorRGBA(0.0f, 0.0f, 0.0f, 0.4f * AlphaMult), IGraphics::CORNER_ALL, 4.0f);
			TextRender()->TextColor(TextRender()->DefaultTextColor().WithMultipliedAlpha(AlphaMult));
			TextRender()->Text(BoxX + 6.0f, BoxY + 6.0f, 6.0f, "Chat", -1.0f);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
		}
		return;
	}

	if(!PosOverride)
		y -= ScaledFontSize;
	else if(m_Mode != MODE_NONE)
		y -= 2.0f;

	ClampChatHistoryScroll();
	if(m_Mode != MODE_NONE && m_ChatHistoryScroll > 0)
	{
		const float IndicatorFontSize = FontSize() * 0.95f;
		y -= IndicatorFontSize + 2.0f;
		char aScrollBuf[96];
		str_format(aScrollBuf, sizeof(aScrollBuf), "[Historial: +%d msgs | Rueda / RePag / AvPag]", m_ChatHistoryScroll);
		CTextCursor IndCursor;
		IndCursor.SetPosition(vec2(x, y));
		IndCursor.m_FontSize = IndicatorFontSize;
		TextRender()->TextColor(0.75f, 0.88f, 1.0f, 0.9f);
		TextRender()->TextEx(&IndCursor, aScrollBuf);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		y -= 2.0f;
	}

	OnPrepareLines(y);

	bool IsScoreBoardOpen = GameClient()->m_Scoreboard.IsActive() && (Graphics()->ScreenAspect() > 1.7f); // only assume scoreboard when screen ratio is widescreen(something around 16:9)

	int64_t Now = time();
	float HeightLimit = HudLayout::HasPositionOverride(HudLayout::MODULE_CHAT) ? 0.0f : (IsScoreBoardOpen ? 180.0f : (m_PrevShowChat ? 50.0f : 200.0f));
	int OffsetType = IsScoreBoardOpen ? 1 : 0;

	float RealMsgPaddingX = MessagePaddingX();
	float RealMsgPaddingY = MessagePaddingY();

	if(g_Config.m_ClChatOld)
	{
		RealMsgPaddingX = 0;
		RealMsgPaddingY = 0;
	}

	const int Limit = ActiveMaxLines();
	const int StartLine = (m_Mode != MODE_NONE) ? m_ChatHistoryScroll : 0;
	bool RenderedAny = false;

	const bool ChatInteractActive = (m_Mode != MODE_NONE) && !Ui()->IsPopupOpen(&m_TranslateSettingsPopupId) && !GameClient()->m_Menus.IsActive();
	const vec2 MousePos = ChatInteractActive ? ChatMousePos() : vec2(-1.0f, -1.0f);
	const bool MouseOnTranslateBtn = ChatInteractActive && m_TranslateButtonRectValid && RectContains(m_TranslateButtonRect, MousePos);
	const float CurrentFontSize = FontSize();
	const float CachedAcceptBtnW = InviteAcceptButtonWidth(CurrentFontSize);
	const float CachedIgnoreBtnW = InviteIgnoreButtonWidth(CurrentFontSize);
	const float InviteBtnBetweenGap = CurrentFontSize * 0.25f;

	for(int i = StartLine; i < Limit; i++)
	{
		const int LineIdx = ((m_CurrentLine - i) + MAX_LINES) % MAX_LINES;
		CLine &Line = m_aLines[LineIdx];
		if(!Line.m_Initialized)
			break;
		if(Now > Line.m_Time + 16 * time_freq() && !m_PrevShowChat)
			break;

		y -= Line.m_aYOffset[OffsetType];

		// cut off if msgs waste too much space
		if(y < HeightLimit)
			break;

		RenderedAny = true;
		float Blend = Now > Line.m_Time + 14 * time_freq() && !m_PrevShowChat ? 1.0f - (Now - Line.m_Time - 14 * time_freq()) / (2.0f * time_freq()) : 1.0f;
		Blend *= AlphaMult;

		const float OffsetX = x - 5.0f;
		const float LineH = Line.m_aYOffset[OffsetType];
		const float BoxW = Line.m_aBoxWidth[OffsetType];
		const CUIRect LineRect = {x, y, BoxW, LineH};
		const bool HasInviteEcho = !Line.m_InviteIgnored && IsValidInviteTeam(Line.m_InviteTeam);
		const bool HasClickableInvite = HasInviteEcho && Client()->State() == IClient::STATE_ONLINE;
		const bool CanClickTranslate = g_Config.m_AcChatClickTranslate && Line.m_ClientId >= 0 && !HasInviteEcho && Line.m_aText[0] != '\0' && BoxW > 0.0f;
		CUIRect AcceptRect = {};
		CUIRect IgnoreRect = {};
		if(HasInviteEcho)
		{
			AcceptRect = {
				x + Line.m_aInviteBtnOffsetX[OffsetType],
				y + Line.m_aInviteBtnOffsetY[OffsetType],
				CachedAcceptBtnW,
				Line.m_aInviteBtnH[OffsetType]};
			IgnoreRect = {
				AcceptRect.x + AcceptRect.w + InviteBtnBetweenGap,
				AcceptRect.y,
				CachedIgnoreBtnW,
				AcceptRect.h};
		}

		if(m_Mode != MODE_NONE && m_NumVisibleHits < MAX_VISIBLE_CHAT_HITS)
		{
			m_aVisibleHits[m_NumVisibleHits++] = {
				LineIdx,
				LineRect,
				AcceptRect,
				IgnoreRect,
				Line.m_InviteTeam,
				HasClickableInvite,
				CanClickTranslate};
		}

		// Draw backgrounds for messages in one batch
		if(!g_Config.m_ClChatOld)
		{
			Graphics()->TextureClear();
			if(Line.m_QuadContainerIndex != -1)
			{
				Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClChatBackgroundColor, true)).WithMultipliedAlpha(Blend));
				Graphics()->RenderQuadContainerEx(Line.m_QuadContainerIndex, 0, -1, OffsetX, ((y + RealMsgPaddingY / 2.0f) - Line.m_TextYOffset));
			}
		}

		if(ChatInteractActive && !MouseOnTranslateBtn && CanClickTranslate && RectContains(LineRect, MousePos))
		{
			const ColorRGBA HoverBg = (m_PressedTranslateLineIdx == LineIdx) ?
				ColorRGBA(0.30f, 0.65f, 1.0f, 0.24f * Blend) :
				ColorRGBA(0.45f, 0.78f, 1.0f, 0.14f * Blend);
			Graphics()->TextureClear();
			Graphics()->DrawRect(LineRect.x, LineRect.y, LineRect.w, LineRect.h, HoverBg, IGraphics::CORNER_ALL, g_Config.m_ClChatOld ? 2.0f : MessageRounding());
		}

		if(Line.m_TextContainerIndex.Valid())
		{
			if(!g_Config.m_ClChatOld && Line.m_pManagedTeeRenderInfo != nullptr)
			{
				CTeeRenderInfo &TeeRenderInfo = Line.m_pManagedTeeRenderInfo->TeeRenderInfo();
				const int TeeSize = MessageTeeSize();
				TeeRenderInfo.m_Size = TeeSize;

				float RowHeight = CurrentFontSize + RealMsgPaddingY;
				float OffsetTeeY = TeeSize / 2.0f;
				float FullHeightMinusTee = RowHeight - TeeSize;

				const CAnimState *pIdleState = CAnimState::GetIdle();
				vec2 OffsetToMid;
				CRenderTools::GetRenderTeeOffsetToRenderedTee(pIdleState, &TeeRenderInfo, OffsetToMid);
				vec2 TeeRenderPos(x + (RealMsgPaddingX + TeeSize) / 2.0f, y + OffsetTeeY + FullHeightMinusTee / 2.0f + OffsetToMid.y);
				RenderTools()->RenderTee(pIdleState, &TeeRenderInfo, EMOTE_NORMAL, vec2(1, 0.1f), TeeRenderPos, Blend);
			}

			const ColorRGBA TextColor = TextRender()->DefaultTextColor().WithMultipliedAlpha(Blend);
			const ColorRGBA TextOutlineColor = TextRender()->DefaultTextOutlineColor().WithMultipliedAlpha(Blend);
			TextRender()->RenderTextContainer(Line.m_TextContainerIndex, TextColor, TextOutlineColor, OffsetX, (y + RealMsgPaddingY / 2.0f) - Line.m_TextYOffset);
		}

		if(HasInviteEcho)
		{
			const float HoverRounding = g_Config.m_ClChatOld ? 2.0f : MessageRounding();
			const ColorRGBA ChatOutlineColor = TextRender()->DefaultTextOutlineColor().WithMultipliedAlpha(Blend);

			const bool AcceptHovered = ChatInteractActive && !MouseOnTranslateBtn && HasClickableInvite && RectContains(AcceptRect, MousePos);
			const bool AcceptPressed = AcceptHovered && m_PressedAcceptLineIdx == LineIdx;
			if(AcceptHovered || AcceptPressed)
			{
				const ColorRGBA AcceptBg = AcceptPressed ? ColorRGBA(0.14f, 0.58f, 0.24f, 0.38f * Blend) : ColorRGBA(0.18f, 0.72f, 0.30f, 0.26f * Blend);
				Graphics()->TextureClear();
				Graphics()->DrawRect(AcceptRect.x, AcceptRect.y, AcceptRect.w, AcceptRect.h, AcceptBg, IGraphics::CORNER_ALL, HoverRounding);
			}

			if(m_AcceptTextContainer.Valid())
			{
				const ColorRGBA AcceptTextColor = AcceptPressed ? ColorRGBA(0.24f, 0.80f, 0.36f, Blend) :
					(AcceptHovered ? ColorRGBA(0.58f, 1.0f, 0.68f, Blend) : ColorRGBA(0.32f, 0.94f, 0.45f, Blend));
				const float LabelX = AcceptRect.x + (AcceptRect.w - m_AcceptTextW) * 0.5f;
				const float LabelY = AcceptRect.y + RealMsgPaddingY * 0.5f;
				TextRender()->RenderTextContainer(m_AcceptTextContainer, AcceptTextColor, ChatOutlineColor, LabelX, LabelY);
			}

			const bool IgnoreHovered = ChatInteractActive && !MouseOnTranslateBtn && HasClickableInvite && RectContains(IgnoreRect, MousePos);
			const bool IgnorePressed = IgnoreHovered && m_PressedIgnoreLineIdx == LineIdx;
			if(IgnoreHovered || IgnorePressed)
			{
				const ColorRGBA IgnoreBg = IgnorePressed ? ColorRGBA(0.68f, 0.18f, 0.20f, 0.38f * Blend) : ColorRGBA(0.85f, 0.26f, 0.28f, 0.26f * Blend);
				Graphics()->TextureClear();
				Graphics()->DrawRect(IgnoreRect.x, IgnoreRect.y, IgnoreRect.w, IgnoreRect.h, IgnoreBg, IGraphics::CORNER_ALL, HoverRounding);
			}

			if(m_IgnoreTextContainer.Valid())
			{
				const ColorRGBA IgnoreTextColor = IgnorePressed ? ColorRGBA(0.82f, 0.28f, 0.28f, Blend) :
					(IgnoreHovered ? ColorRGBA(1.0f, 0.62f, 0.62f, Blend) : ColorRGBA(0.98f, 0.40f, 0.40f, Blend));
				const float LabelX = IgnoreRect.x + (IgnoreRect.w - m_IgnoreTextW) * 0.5f;
				const float LabelY = IgnoreRect.y + RealMsgPaddingY * 0.5f;
				TextRender()->RenderTextContainer(m_IgnoreTextContainer, IgnoreTextColor, ChatOutlineColor, LabelX, LabelY);
			}
		}
	}

	if(HudEditorActive && !RenderedAny)
	{
		const float BoxW = 180.0f;
		const float BoxH = 58.0f;
		const float BoxX = PosOverride ? std::clamp(ChatLayout.m_X, 0.0f, std::max(0.0f, Width - BoxW)) : 5.0f;
		const float BoxY = PosOverride ? std::clamp(ChatLayout.m_Y, 0.0f, std::max(0.0f, Height - BoxH)) : std::max(0.0f, PreviewBaseY - BoxH);
		Graphics()->DrawRect(BoxX, BoxY, BoxW, BoxH, ColorRGBA(0.0f, 0.0f, 0.0f, 0.4f * AlphaMult), IGraphics::CORNER_ALL, 4.0f);
		TextRender()->TextColor(TextRender()->DefaultTextColor().WithMultipliedAlpha(AlphaMult));
		TextRender()->Text(BoxX + 6.0f, BoxY + 6.0f, 6.0f, "Chat", -1.0f);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}

	if(Ui()->IsPopupOpen(&m_TranslateSettingsPopupId))
	{
		Ui()->MapScreen();
		const bool PrevUiEnabled = Ui()->Enabled();
		Ui()->SetEnabled(true);
		Ui()->Update();
		Ui()->RenderPopupMenus();
		Ui()->SetEnabled(PrevUiEnabled);
		Graphics()->MapScreenToSize(Width, Height);
	}

	if(m_Mode != MODE_NONE && !GameClient()->m_Menus.IsActive() && !GameClient()->m_Scoreboard.IsMouseUnlocked())
	{
		const CUIRect *pUiScreen = Ui()->Screen();
		const vec2 WindowSize(std::max(1.0f, (float)Graphics()->WindowWidth()), std::max(1.0f, (float)Graphics()->WindowHeight()));
		const vec2 UiMousePos = Ui()->UpdatedMousePos() * vec2(pUiScreen->w, pUiScreen->h) / WindowSize;
		Ui()->MapScreen();
		RenderTools()->RenderCursor(UiMousePos, 24.0f);
		Graphics()->MapScreenToSize(Width, Height);
	}
}

void CChat::EnsureCoherentFontSize() const
{
	// Adjust font size based on width
	if(g_Config.m_ClChatWidth / (float)g_Config.m_ClChatFontSize >= CHAT_FONTSIZE_WIDTH_RATIO)
		return;

	// We want to keep a ration between font size and font width so that we don't have a weird rendering
	g_Config.m_ClChatFontSize = g_Config.m_ClChatWidth / CHAT_FONTSIZE_WIDTH_RATIO;
}

void CChat::EnsureCoherentWidth() const
{
	// Adjust width based on font size
	if(g_Config.m_ClChatWidth / (float)g_Config.m_ClChatFontSize >= CHAT_FONTSIZE_WIDTH_RATIO)
		return;

	// We want to keep a ration between font size and font width so that we don't have a weird rendering
	g_Config.m_ClChatWidth = CHAT_FONTSIZE_WIDTH_RATIO * g_Config.m_ClChatFontSize;
}

// ----- send functions -----

void CChat::SendChat(int Team, const char *pLine)
{
	// don't send empty messages
	if(*str_utf8_skip_whitespaces(pLine) == '\0')
		return;

	if(GameClient()->m_FastPractice.ConsumePracticeChatCommand(Team, pLine))
		return;

	if(TryHandleBulkInviteCommand(pLine))
		return;

	if(TryHandleStealSkinCommand(pLine))
		return;
	if(TryHandleProfileCommand(pLine))
		return;
	if(TryHandleJoinInviteCommand(pLine))
		return;
	if(TryHandleGreetFriendsCommand(Team, pLine))
		return;
	if(TryHandleGreetCommand(pLine))
		return;
	if(TryHandleNotificationsCommand(pLine))
		return;

	SendChatRaw(Team, pLine);
}

void CChat::SendChatRaw(int Team, const char *pLine)
{
	if(!pLine || *str_utf8_skip_whitespaces(pLine) == '\0')
		return;

	m_LastChatSend = time();

	if(GameClient()->Client()->IsSixup())
	{
		protocol7::CNetMsg_Cl_Say Msg7;
		Msg7.m_Mode = Team == 1 ? protocol7::CHAT_TEAM : protocol7::CHAT_ALL;
		Msg7.m_Target = -1;
		Msg7.m_pMessage = pLine;
		Client()->SendPackMsgActive(&Msg7, MSGFLAG_VITAL, true);
		return;
	}

	// send chat message
	CNetMsg_Cl_Say Msg;
	Msg.m_Team = Team;
	Msg.m_pMessage = pLine;
	Client()->SendPackMsgActive(&Msg, MSGFLAG_VITAL);
}

void CChat::SendChatQueued(const char *pLine)
{
	if(!pLine || str_length(pLine) < 1)
		return;

	bool AddEntry = false;

	if(m_LastChatSend + time_freq() < time())
	{
		SendChat(m_Mode == MODE_ALL ? 0 : 1, pLine);
		AddEntry = true;
	}
	else if(m_PendingChatCounter < 3)
	{
		++m_PendingChatCounter;
		AddEntry = true;
	}

	if(AddEntry)
	{
		const int Length = str_length(pLine);
		CHistoryEntry *pEntry = m_History.Allocate(sizeof(CHistoryEntry) + Length);
		pEntry->m_Team = m_Mode == MODE_ALL ? 0 : 1;
		str_copy(pEntry->m_aText, pLine, Length + 1);
	}
}

bool CChat::TryHandleStealSkinCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	const char *pRest = str_startswith_nocase(pTrimmed, "/stealskin");
	if(!pRest)
		return false;

	if(*pRest != '\0' && *pRest != ' ')
		return false;

	const char *pArg = str_utf8_skip_whitespaces(pRest);
	if(*pArg == '\0')
		pArg = nullptr;

	int TargetId = GameClient()->FindStealTarget(pArg);
	if(TargetId >= 0)
	{
		GameClient()->StealSkin(TargetId);
	}
	else
	{
		Echo(TCLocalize("[AClient] No target player found to steal skin from."));
	}
	return true;
}

bool CChat::TryHandleBulkInviteCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	if(str_comp_nocase(pTrimmed, "/invite all") == 0)
	{
		Echo(TCLocalize("[AClient] /invite all has been disabled. Use /invite friends."));
		return true;
	}

	if(str_comp_nocase(pTrimmed, "/invite friends") != 0)
		return false;

	bool InviteFriends = true;

	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] You must be connected to a server to use /invite."));
		return true;
	}

	const int LocalId = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	const int LocalTeam = (LocalId >= 0 && LocalId < MAX_CLIENTS) ? GameClient()->m_Teams.Team(LocalId) : TEAM_FLOCK;
	if(LocalTeam <= TEAM_FLOCK || LocalTeam >= TEAM_SUPER)
	{
		Echo(TCLocalize("[AClient] Join a team first (e.g. /team 1) before using /invite."));
		return true;
	}

	m_vPendingInviteCommands.clear();
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(i == LocalId)
			continue;
		const auto &ClientData = GameClient()->m_aClients[i];
		if(!ClientData.m_Active || ClientData.m_aName[0] == '\0')
			continue;
		if(GameClient()->m_Teams.Team(i) == LocalTeam)
			continue;
		if(InviteFriends && !ClientData.m_Friend)
			continue;

		char aCmd[128];
		str_format(aCmd, sizeof(aCmd), "/invite %s", ClientData.m_aName);
		m_vPendingInviteCommands.emplace_back(aCmd);
	}

	if(m_vPendingInviteCommands.empty())
	{
		if(InviteFriends)
			Echo(TCLocalize("[AClient] No connected friends outside your team found to invite."));
		else
			Echo(TCLocalize("[AClient] No other players outside your team found to invite."));
		return true;
	}

	char aInfo[160];
	str_format(aInfo, sizeof(aInfo), TCLocalize("[AClient] Inviting %d %s to Team %d..."),
		(int)m_vPendingInviteCommands.size(),
		InviteFriends ? TCLocalize("friend(s)") : TCLocalize("player(s)"),
		LocalTeam);
	Echo(aInfo);

	if(m_LastChatSend + (time_freq() * 5) / 2 < time())
	{
		std::string FirstCmd = m_vPendingInviteCommands.front();
		m_vPendingInviteCommands.erase(m_vPendingInviteCommands.begin());
		SendChat(0, FirstCmd.c_str());
	}
	return true;
}

bool CChat::TryHandleProfileCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	const char *pRest = str_startswith_nocase(pTrimmed, "/profile");
	if(!pRest)
		return false;

	if(*pRest != '\0' && *pRest != ' ')
		return false;

	const char *pArg = str_utf8_skip_whitespaces(pRest);
	const char *pTargetName = (*pArg == '\0') ? Client()->PlayerName() : pArg;

	GameClient()->m_PlayerProfiles.FetchProfile(pTargetName);
	g_Config.m_UiPage = CMenus::PAGE_SETTINGS;
	g_Config.m_UiSettingsPage = CMenus::SETTINGS_ACLIENT;
	GameClient()->m_Menus.SetAClientTab(CMenus::ACLIENT_TAB_PROFILES);
	GameClient()->m_Menus.SetActive(true);
	return true;
}


void CChat::JoinLastInvite()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] Debes estar conectado a un servidor."));
		return;
	}

	if(!IsValidInviteTeam(m_LastInviteTeam))
	{
		Echo(TCLocalize("[AClient] No tienes invitaciones recientes a ningun equipo."));
		return;
	}

	const int LocalId = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	if(LocalId >= 0 && LocalId < MAX_CLIENTS && GameClient()->m_Teams.Team(LocalId) == m_LastInviteTeam)
	{
		char aEcho[96];
		str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Ya estas en el equipo %d."), m_LastInviteTeam);
		Echo(aEcho);
		return;
	}

	char aBuf[64];
	str_format(aBuf, sizeof(aBuf), "/team %d", m_LastInviteTeam);
	SendChat(0, aBuf);

	char aEcho[128];
	if(m_aLastInviteSender[0] != '\0')
		str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Uniendose al equipo %d (invitado por '%s')..."), m_LastInviteTeam, m_aLastInviteSender);
	else
		str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Uniendose al equipo %d..."), m_LastInviteTeam);
	Echo(aEcho);
}

bool CChat::TryHandleJoinInviteCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	int Len = str_length(pTrimmed);
	while(Len > 0 && (pTrimmed[Len - 1] == ' ' || pTrimmed[Len - 1] == '\t'))
		--Len;

	auto EqualsTrimmed = [&](const char *pCmd) {
		const int CmdLen = str_length(pCmd);
		return Len == CmdLen && str_comp_nocase_num(pTrimmed, pCmd, CmdLen) == 0;
	};

	if(EqualsTrimmed("/team_last") ||
		EqualsTrimmed("/teamlast") ||
		EqualsTrimmed("/join_invite") ||
		EqualsTrimmed("/joininvite"))
	{
		JoinLastInvite();
		return true;
	}

	if(Len > 5 && str_comp_nocase_num(pTrimmed, "/team", 5) == 0 && (pTrimmed[5] == ' ' || pTrimmed[5] == '\t'))
	{
		const char *pArg = str_utf8_skip_whitespaces(pTrimmed + 5);
		const int ArgLen = Len - (int)(pArg - pTrimmed);
		if((ArgLen == 4 && str_comp_nocase_num(pArg, "last", 4) == 0) ||
			(ArgLen == 6 && str_comp_nocase_num(pArg, "invite", 6) == 0))
		{
			JoinLastInvite();
			return true;
		}
	}

	return false;
}

void CChat::ConJoinInvite(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	pSelf->JoinLastInvite();
}


bool CChat::TryHandleGreetCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	if(str_comp_nocase(pTrimmed, "/greet") == 0 || str_comp_nocase(pTrimmed, "/saludar") == 0 || str_comp_nocase(pTrimmed, "/saludo") == 0)
	{
		GreetLast();
		return true;
	}

	if(str_startswith_nocase(pTrimmed, "/greet "))
	{
		const char *pArg = str_utf8_skip_whitespaces(pTrimmed + 7);
		GreetLast(pArg);
		return true;
	}

	if(str_startswith_nocase(pTrimmed, "/saludar "))
	{
		const char *pArg = str_utf8_skip_whitespaces(pTrimmed + 9);
		GreetLast(pArg);
		return true;
	}

	if(str_startswith_nocase(pTrimmed, "/saludo "))
	{
		const char *pArg = str_utf8_skip_whitespaces(pTrimmed + 8);
		GreetLast(pArg);
		return true;
	}

	return false;
}

void CChat::GreetLast(const char *pCustomMessage)
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] Debes estar conectado a un servidor."));
		return;
	}

	if(m_aLastTaggedPlayer[0] == '\0')
	{
		Echo(TCLocalize("[AClient] Nadie te ha taggeado recientemente."));
		return;
	}

	const char *pGreeting = (pCustomMessage && *str_utf8_skip_whitespaces(pCustomMessage)) ? pCustomMessage : g_Config.m_AcGreetMessage;
	if(!pGreeting || *str_utf8_skip_whitespaces(pGreeting) == '\0')
		pGreeting = "wenas";

	char aOutMessage[256];
	const char *pNameHolder = str_find(pGreeting, "{name}");
	if(pNameHolder)
	{
		int PrefixLen = (int)(pNameHolder - pGreeting);
		char aPrefix[128];
		str_truncate(aPrefix, sizeof(aPrefix), pGreeting, PrefixLen);
		const char *pSuffix = pNameHolder + 6;
		str_format(aOutMessage, sizeof(aOutMessage), "%s%s%s", aPrefix, m_aLastTaggedPlayer, pSuffix);
	}
	else
	{
		str_format(aOutMessage, sizeof(aOutMessage), "%s %s", pGreeting, m_aLastTaggedPlayer);
	}

	if(m_LastTaggedTeam >= 2 && g_Config.m_AcGreetWhisperMode)
	{
		char aWhisper[300];
		str_format(aWhisper, sizeof(aWhisper), "/w %s %s", m_aLastTaggedPlayer, aOutMessage);
		SendChat(0, aWhisper);
	}
	else
	{
		SendChat(m_LastTaggedTeam == 1 ? 1 : 0, aOutMessage);
	}

	char aEcho[160];
	str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Saludaste a '%s'."), m_aLastTaggedPlayer);
	Echo(aEcho);
}

void CChat::ConGreetLast(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	const char *pMsg = pResult->NumArguments() > 0 ? pResult->GetString(0) : nullptr;
	pSelf->GreetLast(pMsg);
}

namespace
{
	bool IsGroupTokenEnd(char Ch)
	{
		return Ch == '\0' || Ch == ' ' || Ch == '\t' || Ch == '!' || Ch == '?' || Ch == '.' || Ch == ',' || Ch == ':' || Ch == ';' || Ch == ')';
	}

	// Finds inline or leading "/friends" or "/team<1..63>" token (never matches "/team 1" with space or URLs)
	struct SGroupMentionMatch
	{
		const char *m_pStart = nullptr;
		const char *m_pEnd = nullptr;
		bool m_IsFriends = false;
		int m_TargetTeam = -1;
	};

	bool FindGroupMentionToken(const char *pText, SGroupMentionMatch &Out)
	{
		if(!pText)
			return false;
		for(const char *p = pText; *p != '\0'; ++p)
		{
			if(*p != '/')
				continue;
			if(p > pText && *(p - 1) != ' ' && *(p - 1) != '\t')
				continue;

			if(str_startswith_nocase(p, "/friends") && IsGroupTokenEnd(p[8]))
			{
				Out.m_pStart = p;
				Out.m_pEnd = p + 8;
				Out.m_IsFriends = true;
				Out.m_TargetTeam = -1;
				return true;
			}

			if(str_startswith_nocase(p, "/saludot") && p[8] >= '0' && p[8] <= '9')
			{
				const char *pDigits = p + 8;
				int TeamNum = 0;
				int DigitCount = 0;
				while(*pDigits >= '0' && *pDigits <= '9' && DigitCount < 3)
				{
					TeamNum = TeamNum * 10 + (*pDigits - '0');
					++pDigits;
					++DigitCount;
				}
				if(TeamNum >= 1 && TeamNum < TEAM_SUPER && IsGroupTokenEnd(*pDigits))
				{
					Out.m_pStart = p;
					Out.m_pEnd = pDigits;
					Out.m_IsFriends = false;
					Out.m_TargetTeam = TeamNum;
					return true;
				}
			}
		}
		return false;
	}
}

bool CChat::TryHandleGreetFriendsCommand(int Team, const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	SGroupMentionMatch Match;
	if(!FindGroupMentionToken(pTrimmed, Match))
		return false;

	// Case 1: Token is at the very beginning ("/friends", "/friends hola", "/team1", "/team1 hola")
	if(Match.m_pStart == pTrimmed)
	{
		const char *pRest = str_utf8_skip_whitespaces(Match.m_pEnd);
		const char *pCustomMsg = (*pRest != '\0') ? pRest : nullptr;
		if(Match.m_IsFriends)
			GreetFriends(pCustomMsg, Team);
		else
			GreetTeam(Match.m_TargetTeam, pCustomMsg, Team);
		return true;
	}

	// Case 2: Token is inline after text (e.g. "hola /team1", "saludo /team1", "wenas /friends!", "/saludo /team1")
	char aBefore[MAX_CHAT_LENGTH];
	const int BeforeLen = (int)(Match.m_pStart - pTrimmed);
	str_truncate(aBefore, sizeof(aBefore), pTrimmed, BeforeLen);

	// Check if prefix is "/greet", "/saludar" or "/saludo" with nothing after token
	char aBeforeTrimmed[MAX_CHAT_LENGTH];
	str_copy(aBeforeTrimmed, aBefore);
	int TrimEnd = str_length(aBeforeTrimmed);
	while(TrimEnd > 0 && (aBeforeTrimmed[TrimEnd - 1] == ' ' || aBeforeTrimmed[TrimEnd - 1] == '\t'))
		aBeforeTrimmed[--TrimEnd] = '\0';

	const char *pAfter = Match.m_pEnd;
	if(*str_utf8_skip_whitespaces(pAfter) == '\0' &&
		(str_comp_nocase(aBeforeTrimmed, "/greet") == 0 ||
			str_comp_nocase(aBeforeTrimmed, "/saludar") == 0 ||
			str_comp_nocase(aBeforeTrimmed, "/saludo") == 0))
	{
		if(Match.m_IsFriends)
			GreetFriends(nullptr, Team);
		else
			GreetTeam(Match.m_TargetTeam, nullptr, Team);
		return true;
	}

	// Inline replacement: "<aBefore>{name}<pAfter>"
	char aTemplate[MAX_CHAT_LENGTH];
	str_format(aTemplate, sizeof(aTemplate), "%s{name}%s", aBefore, pAfter);
	if(Match.m_IsFriends)
		GreetFriends(aTemplate, Team);
	else
		GreetTeam(Match.m_TargetTeam, aTemplate, Team);
	return true;
}

void CChat::GreetFriends(const char *pCustomMessage, int Team)
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] Debes estar conectado a un servidor."));
		return;
	}

	const int Local0 = GameClient()->m_aLocalIds[0];
	const int Local1 = GameClient()->m_aLocalIds[1];
	const char *apFriendNames[MAX_CLIENTS];
	int FriendCount = 0;

	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(i == Local0 || i == Local1)
			continue;
		const auto &ClientData = GameClient()->m_aClients[i];
		if(!ClientData.m_Active || !ClientData.m_Friend || ClientData.m_aName[0] == '\0')
			continue;

		bool Duplicate = false;
		for(int j = 0; j < FriendCount; ++j)
		{
			if(str_comp(apFriendNames[j], ClientData.m_aName) == 0)
			{
				Duplicate = true;
				break;
			}
		}
		if(!Duplicate)
			apFriendNames[FriendCount++] = ClientData.m_aName;
	}

	if(FriendCount == 0)
	{
		Echo(TCLocalize("[AClient] No hay amigos agregados conectados en este servidor."));
		return;
	}

	const char *pGreeting = (pCustomMessage && *str_utf8_skip_whitespaces(pCustomMessage)) ? pCustomMessage : g_Config.m_AcGreetMessage;
	if(!pGreeting || *str_utf8_skip_whitespaces(pGreeting) == '\0')
		pGreeting = "wenas";

	char aPrefix[128];
	char aSuffix[128];
	const char *pNameHolder = str_find(pGreeting, "{name}");
	if(pNameHolder)
	{
		const int PrefixLen = (int)(pNameHolder - pGreeting);
		str_truncate(aPrefix, sizeof(aPrefix), pGreeting, PrefixLen);
		str_copy(aSuffix, pNameHolder + 6);
	}
	else
	{
		str_format(aPrefix, sizeof(aPrefix), "%s ", pGreeting);
		aSuffix[0] = '\0';
	}

	const int PrefixLen = str_length(aPrefix);
	const int SuffixLen = str_length(aSuffix);
	constexpr int MAX_GREET_LINE_BYTES = MAX_CHAT_LENGTH - 1;
	const int OutTeam = (Team == 1) ? 1 : 0;

	char aNamesChunk[MAX_CHAT_LENGTH] = {};
	int ChunkLen = 0;
	const int MaxNamesBudget = std::max(32, MAX_GREET_LINE_BYTES - PrefixLen - SuffixLen);
	int GreetedCount = 0;

	for(int i = 0; i < FriendCount; ++i)
	{
		const char *pName = apFriendNames[i];
		const int NameLen = str_length(pName);
		const int SepLen = (ChunkLen > 0) ? 2 : 0; // ", "
		if(ChunkLen > 0 && (ChunkLen + SepLen + NameLen) > MaxNamesBudget)
			break;

		if(SepLen > 0)
		{
			str_append(aNamesChunk, ", ");
			ChunkLen += 2;
		}
		str_append(aNamesChunk, pName);
		ChunkLen += NameLen;
		++GreetedCount;
	}

	char aOutMessage[MAX_CHAT_LENGTH];
	str_format(aOutMessage, sizeof(aOutMessage), "%s%s%s", aPrefix, aNamesChunk, aSuffix);
	SendChatRaw(OutTeam, aOutMessage);

	char aEcho[160];
	str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Saludaste a %d amigo(s) en el servidor."), GreetedCount);
	Echo(aEcho);
}

void CChat::GreetTeam(int TargetTeam, const char *pCustomMessage, int ChatTeam)
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		Echo(TCLocalize("[AClient] Debes estar conectado a un servidor."));
		return;
	}

	if(TargetTeam < 1 || TargetTeam >= TEAM_SUPER)
	{
		char aErr[96];
		str_format(aErr, sizeof(aErr), TCLocalize("[AClient] Numero de equipo invalido (usa 1 a %d)."), TEAM_SUPER - 1);
		Echo(aErr);
		return;
	}

	const int Local0 = GameClient()->m_aLocalIds[0];
	const int Local1 = GameClient()->m_aLocalIds[1];
	const char *apTeamNames[MAX_CLIENTS];
	int MemberCount = 0;

	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(i == Local0 || i == Local1)
			continue;
		const auto &ClientData = GameClient()->m_aClients[i];
		if(!ClientData.m_Active || ClientData.m_aName[0] == '\0')
			continue;
		if(GameClient()->m_Teams.Team(i) != TargetTeam)
			continue;

		bool Duplicate = false;
		for(int j = 0; j < MemberCount; ++j)
		{
			if(str_comp(apTeamNames[j], ClientData.m_aName) == 0)
			{
				Duplicate = true;
				break;
			}
		}
		if(!Duplicate)
			apTeamNames[MemberCount++] = ClientData.m_aName;
	}

	if(MemberCount == 0)
	{
		char aEcho[160];
		str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] No hay otros jugadores conectados en el equipo %d."), TargetTeam);
		Echo(aEcho);
		return;
	}

	const char *pGreeting = (pCustomMessage && *str_utf8_skip_whitespaces(pCustomMessage)) ? pCustomMessage : g_Config.m_AcGreetMessage;
	if(!pGreeting || *str_utf8_skip_whitespaces(pGreeting) == '\0')
		pGreeting = "wenas";

	char aPrefix[128];
	char aSuffix[128];
	const char *pNameHolder = str_find(pGreeting, "{name}");
	if(pNameHolder)
	{
		const int PrefixLen = (int)(pNameHolder - pGreeting);
		str_truncate(aPrefix, sizeof(aPrefix), pGreeting, PrefixLen);
		str_copy(aSuffix, pNameHolder + 6);
	}
	else
	{
		str_format(aPrefix, sizeof(aPrefix), "%s ", pGreeting);
		aSuffix[0] = '\0';
	}

	const int PrefixLen = str_length(aPrefix);
	const int SuffixLen = str_length(aSuffix);
	constexpr int MAX_GREET_LINE_BYTES = MAX_CHAT_LENGTH - 1;
	const int OutTeam = (ChatTeam == 1) ? 1 : 0;

	char aNamesChunk[MAX_CHAT_LENGTH] = {};
	int ChunkLen = 0;
	const int MaxNamesBudget = std::max(32, MAX_GREET_LINE_BYTES - PrefixLen - SuffixLen);
	int GreetedCount = 0;

	for(int i = 0; i < MemberCount; ++i)
	{
		const char *pName = apTeamNames[i];
		const int NameLen = str_length(pName);
		const int SepLen = (ChunkLen > 0) ? 2 : 0; // ", "
		if(ChunkLen > 0 && (ChunkLen + SepLen + NameLen) > MaxNamesBudget)
			break;

		if(SepLen > 0)
		{
			str_append(aNamesChunk, ", ");
			ChunkLen += 2;
		}
		str_append(aNamesChunk, pName);
		ChunkLen += NameLen;
		++GreetedCount;
	}

	char aOutMessage[MAX_CHAT_LENGTH];
	str_format(aOutMessage, sizeof(aOutMessage), "%s%s%s", aPrefix, aNamesChunk, aSuffix);
	SendChatRaw(OutTeam, aOutMessage);

	char aEcho[160];
	str_format(aEcho, sizeof(aEcho), TCLocalize("[AClient] Saludaste a %d integrante(s) del equipo %d."), GreetedCount, TargetTeam);
	Echo(aEcho);
}

void CChat::ConGreetFriends(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	const char *pMsg = pResult->NumArguments() > 0 ? pResult->GetString(0) : nullptr;
	pSelf->GreetFriends(pMsg, 0);
}

void CChat::ConGreetTeam(IConsole::IResult *pResult, void *pUserData)
{
	CChat *pSelf = (CChat *)pUserData;
	const int TargetTeam = pResult->GetInteger(0);
	const char *pMsg = pResult->NumArguments() > 1 ? pResult->GetString(1) : nullptr;
	pSelf->GreetTeam(TargetTeam, pMsg, 0);
}

bool CChat::TryHandleNotificationsCommand(const char *pLine)
{
	if(!pLine)
		return false;

	const char *pTrimmed = str_utf8_skip_whitespaces(pLine);
	if(str_comp_nocase(pTrimmed, "/notif") == 0 || str_comp_nocase(pTrimmed, "/notifications") == 0)
	{
		g_Config.m_ClShowNotifications ^= 1;
		char aBuf[128];
		str_format(aBuf, sizeof(aBuf), TCLocalize("[AClient] Notificaciones de escritorio: %s"), g_Config.m_ClShowNotifications ? "ACTIVADAS (ON)" : "DESACTIVADAS (OFF)");
		Echo(aBuf);
		return true;
	}
	if(str_startswith_nocase(pTrimmed, "/notif ") || str_startswith_nocase(pTrimmed, "/notifications "))
	{
		const char *pArg = str_utf8_skip_whitespaces(pTrimmed + (*(pTrimmed + 6) == ' ' ? 6 : 14));
		if(str_comp_nocase(pArg, "1") == 0 || str_comp_nocase(pArg, "on") == 0 || str_comp_nocase(pArg, "enable") == 0)
			g_Config.m_ClShowNotifications = 1;
		else if(str_comp_nocase(pArg, "0") == 0 || str_comp_nocase(pArg, "off") == 0 || str_comp_nocase(pArg, "disable") == 0)
			g_Config.m_ClShowNotifications = 0;
		else
			g_Config.m_ClShowNotifications ^= 1;

		char aBuf[128];
		str_format(aBuf, sizeof(aBuf), TCLocalize("[AClient] Notificaciones de escritorio: %s"), g_Config.m_ClShowNotifications ? "ACTIVADAS (ON)" : "DESACTIVADAS (OFF)");
		Echo(aBuf);
		return true;
	}
	return false;
}
