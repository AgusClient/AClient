/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "broadcast.h"

#include <base/color.h>
#include <base/log.h>
#include <base/log_color.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <generated/protocol.h>

#include <game/client/components/important_alert.h>
#include <game/client/components/motd.h>
#include <game/client/components/scoreboard.h>
#include <game/client/components/tclient/hud_layout.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>

void CBroadcast::OnReset()
{
	m_BroadcastTick = 0;
	m_BroadcastRenderOffset = -1.0f;
	TextRender()->DeleteTextContainer(m_TextContainerIndex);
}

void CBroadcast::OnWindowResize()
{
	m_BroadcastRenderOffset = -1.0f;
	TextRender()->DeleteTextContainer(m_TextContainerIndex);
}

void CBroadcast::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	RenderServerBroadcast();
}

void CBroadcast::RenderServerBroadcast()
{
	const bool HudEditorActive = GameClient()->m_HudEditor.IsActive();
	if(!HudEditorActive && (GameClient()->m_Scoreboard.IsActive() ||
		GameClient()->m_Motd.IsActive() ||
		GameClient()->m_ImportantAlert.IsActive() ||
		!g_Config.m_ClShowBroadcasts ||
		!HudLayout::IsEnabled(HudLayout::MODULE_BROADCAST) ||
		(g_Config.m_ClFocusMode && (g_Config.m_ClFocusModeHideHud || g_Config.m_ClFocusModeHideUI))))
	{
		return;
	}

	const HudLayout::SModuleLayout Layout = HudLayout::Get(HudLayout::MODULE_BROADCAST, 300.0f * Graphics()->ScreenAspect(), 300.0f);
	const bool PosOverride = HudLayout::HasPositionOverride(HudLayout::MODULE_BROADCAST);
	const float Scale = std::clamp(Layout.m_Scale / 100.0f, 0.5f, 2.0f);
	const float AlphaMult = HudLayout::AlphaFactor(HudLayout::MODULE_BROADCAST);

	const float SecondsRemaining = (m_BroadcastTick - Client()->GameTick(g_Config.m_ClDummy)) / (float)Client()->GameTickSpeed();
	const bool HasLiveBroadcast = SecondsRemaining > 0.0f;
	if(!HasLiveBroadcast)
	{
		TextRender()->DeleteTextContainer(m_TextContainerIndex);
		if(!HudEditorActive)
			return;
	}

	const float Height = 300.0f;
	const float Width = Height * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(Width, Height);

	const float FontSize = 12.0f * Scale;
	const float BoxW = 140.0f * Scale;
	const float BoxH = 16.0f * Scale;
	const float DrawY = PosOverride ? std::clamp(Layout.m_Y, 0.0f, std::max(0.0f, Height - BoxH)) : 40.0f;

	if(!HasLiveBroadcast)
	{
		const char *pPreview = "Server Broadcast";
		const float TextW = TextRender()->TextWidth(FontSize, pPreview, -1, Width);
		const float DrawX = PosOverride ? (std::clamp(Layout.m_X, 0.0f, std::max(0.0f, Width - BoxW)) + (BoxW - TextW) * 0.5f) : (Width / 2.0f - TextW / 2.0f);
		TextRender()->TextColor(TextRender()->DefaultTextColor().WithMultipliedAlpha(AlphaMult));
		TextRender()->Text(DrawX, DrawY, FontSize, pPreview, -1.0f);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		return;
	}

	if(m_BroadcastRenderOffset < 0.0f ||
		std::abs(Scale - m_LastBroadcastScale) > 0.001f ||
		std::abs(Layout.m_X - m_LastBroadcastX) > 0.01f ||
		std::abs(DrawY - m_LastBroadcastY) > 0.01f)
	{
		const float TextW = TextRender()->TextWidth(FontSize, m_aBroadcastText, -1, Width);
		m_BroadcastRenderOffset = PosOverride ? (std::clamp(Layout.m_X, 0.0f, std::max(0.0f, Width - BoxW)) + (BoxW - TextW) * 0.5f) : (Width / 2.0f - TextW / 2.0f);
		m_LastBroadcastScale = Scale;
		m_LastBroadcastX = Layout.m_X;
		m_LastBroadcastY = DrawY;
		TextRender()->DeleteTextContainer(m_TextContainerIndex);
	}

	if(!m_TextContainerIndex.Valid())
	{
		CTextCursor Cursor;
		Cursor.SetPosition(vec2(m_BroadcastRenderOffset, DrawY));
		Cursor.m_FontSize = FontSize;
		Cursor.m_LineWidth = Width;
		TextRender()->CreateTextContainer(m_TextContainerIndex, &Cursor, m_aBroadcastText);
	}
	if(m_TextContainerIndex.Valid())
	{
		const float Alpha = (SecondsRemaining >= 1.0f ? 1.0f : SecondsRemaining) * AlphaMult;
		ColorRGBA TextColor = TextRender()->DefaultTextColor();
		TextColor.a *= Alpha;
		ColorRGBA OutlineColor = TextRender()->DefaultTextOutlineColor();
		OutlineColor.a *= Alpha;
		TextRender()->RenderTextContainer(m_TextContainerIndex, TextColor, OutlineColor);
	}
}

void CBroadcast::OnMessage(int MsgType, void *pRawMsg)
{
	if(MsgType == NETMSGTYPE_SV_BROADCAST)
	{
		const CNetMsg_Sv_Broadcast *pMsg = (CNetMsg_Sv_Broadcast *)pRawMsg;
		DoBroadcast(pMsg->m_pMessage);
	}
}

void CBroadcast::DoBroadcast(const char *pText)
{
	str_copy(m_aBroadcastText, pText);
	m_BroadcastTick = Client()->GameTick(g_Config.m_ClDummy) + Client()->GameTickSpeed() * 10;
	m_BroadcastRenderOffset = -1.0f;
	TextRender()->DeleteTextContainer(m_TextContainerIndex);

	if(g_Config.m_ClPrintBroadcasts)
	{
		const LOG_COLOR LogColor = color_cast<LOG_COLOR>(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageHighlightColor)));
		char aLine[sizeof(m_aBroadcastText)];
		while((pText = str_next_token(pText, "\n", aLine, sizeof(aLine))))
		{
			if(aLine[0] != '\0')
			{
				log_info_color(LogColor, "broadcast", "%s", aLine);
			}
		}
	}
}
