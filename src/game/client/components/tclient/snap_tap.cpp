/* Copyright © 2026 BestProject Team */
#include "snap_tap.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/serverbrowser.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>

void CSnapTap::OnReset()
{
	Reset(0);
	Reset(1);
	m_HasBlockCache = false;
	m_CachedBlocked = false;
	m_LastBlockCheckTime = 0;
}

void CSnapTap::OnStateChange(int NewState, int OldState)
{
	(void)NewState;
	(void)OldState;
	m_HasBlockCache = false;
	m_LastBlockCheckTime = 0;
}

void CSnapTap::Reset(int Dummy)
{
	m_aAppliedDirection[Dummy] = 0;
	m_aLastPressedDirection[Dummy] = 0;
	m_aLastPressedTime[Dummy] = 0;
	m_aPrevLeft[Dummy] = 0;
	m_aPrevRight[Dummy] = 0;
}

bool CSnapTap::IsActive() const
{
	return g_Config.m_BcSnapTap != 0 && !IsBlockedByCommunity();
}

void CSnapTap::UpdateState(int Dummy, bool LeftPressed, bool RightPressed)
{
	const bool LeftRising = LeftPressed && !m_aPrevLeft[Dummy];
	const bool RightRising = RightPressed && !m_aPrevRight[Dummy];
	if(LeftRising || RightRising)
	{
		const int64_t Now = (g_Config.m_BcSnapTapDelay > 0) ? time_get() : 0;
		if(LeftRising)
		{
			m_aLastPressedDirection[Dummy] = -1;
			m_aLastPressedTime[Dummy] = Now;
		}
		if(RightRising)
		{
			m_aLastPressedDirection[Dummy] = 1;
			m_aLastPressedTime[Dummy] = Now;
		}
	}

	m_aPrevLeft[Dummy] = LeftPressed ? 1 : 0;
	m_aPrevRight[Dummy] = RightPressed ? 1 : 0;
}

int CSnapTap::ResolveMovementDirection(int Dummy, bool LeftPressed, bool RightPressed, bool ShouldUpdateState)
{
	if(!g_Config.m_BcSnapTap)
	{
		const int Dir = (RightPressed ? 1 : 0) - (LeftPressed ? 1 : 0);
		m_aAppliedDirection[Dummy] = Dir;
		if(ShouldUpdateState)
		{
			m_aPrevLeft[Dummy] = LeftPressed ? 1 : 0;
			m_aPrevRight[Dummy] = RightPressed ? 1 : 0;
		}
		return Dir;
	}

	if(ShouldUpdateState)
		UpdateState(Dummy, LeftPressed, RightPressed);

	return ResolveDirection(Dummy, LeftPressed, RightPressed);
}

int CSnapTap::ResolveDirection(int Dummy, bool LeftPressed, bool RightPressed)
{
	if(LeftPressed == RightPressed)
	{
		if(!LeftPressed)
		{
			m_aAppliedDirection[Dummy] = 0;
			return 0;
		}

		if(!IsActive())
			return 0;

		int CandidateDirection = m_aLastPressedDirection[Dummy];
		if(CandidateDirection != -1 && CandidateDirection != 1)
			CandidateDirection = m_aAppliedDirection[Dummy] != 0 ? m_aAppliedDirection[Dummy] : -1;

		if(m_aAppliedDirection[Dummy] == 0)
		{
			m_aAppliedDirection[Dummy] = CandidateDirection;
		}
		else if(m_aAppliedDirection[Dummy] != CandidateDirection)
		{
			if(g_Config.m_BcSnapTapDelay <= 0)
			{
				m_aAppliedDirection[Dummy] = CandidateDirection;
			}
			else
			{
				const int64_t Delay = (time_freq() * (int64_t)g_Config.m_BcSnapTapDelay) / 1000;
				if(time_get() - m_aLastPressedTime[Dummy] >= Delay)
					m_aAppliedDirection[Dummy] = CandidateDirection;
			}
		}

		return m_aAppliedDirection[Dummy];
	}

	m_aAppliedDirection[Dummy] = LeftPressed ? -1 : 1;
	return m_aAppliedDirection[Dummy];
}

bool CSnapTap::IsBlockedByCommunity() const
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;

	const int64_t Now = time_get();
	if(m_HasBlockCache && Now - m_LastBlockCheckTime < time_freq())
		return m_CachedBlocked;

	m_CachedBlocked = ComputeBlockedByCommunity();
	m_HasBlockCache = true;
	m_LastBlockCheckTime = Now;
	return m_CachedBlocked;
}

bool CSnapTap::ComputeBlockedByCommunity() const
{
	auto IsBlockedGameType = [](const char *pGameType) -> bool {
		return pGameType != nullptr && pGameType[0] != '\0' &&
		       (str_find_nocase(pGameType, "ddracenet") != nullptr ||
			       str_find_nocase(pGameType, "0xf") != nullptr);
	};

	const auto State = Client()->State();
	auto IsFoxNet = [State](const CServerInfo &Info) {
		if(State == IClient::STATE_OFFLINE || State == IClient::STATE_DEMOPLAYBACK)
			return false;
		return str_comp_nocase(Info.m_aCommunityId, "foxnet") == 0 ||
		       (str_endswith_nocase(Info.m_aName, " [foxnet.tw]") != nullptr &&
			       (str_comp_nocase(Info.m_aGameType, "FoxNet Gores") == 0 ||
				       str_comp_nocase(Info.m_aGameType, "FoxNetwork") == 0));
	};

	const CServerInfo &ServerInfo = Client()->ServerInfo();
	if(IsBlockedGameType(ServerInfo.m_aGameType) || IsFoxNet(ServerInfo) || IsBlockedGameType(GameClient()->m_GameInfo.m_aGameType))
		return true;
	if(GameClient()->m_ConnectServerInfo.has_value() &&
		(IsBlockedGameType(GameClient()->m_ConnectServerInfo->m_aGameType) || IsFoxNet(*GameClient()->m_ConnectServerInfo)))
		return true;

	const char *pCommunityId = nullptr;
	if(ServerInfo.m_aCommunityId[0] != '\0')
		pCommunityId = ServerInfo.m_aCommunityId;
	else if(GameClient()->m_ConnectServerInfo.has_value() && GameClient()->m_ConnectServerInfo->m_aCommunityId[0] != '\0')
		pCommunityId = GameClient()->m_ConnectServerInfo->m_aCommunityId;

	if(pCommunityId != nullptr)
	{
		if(str_comp_nocase(pCommunityId, IServerBrowser::COMMUNITY_DDNET) == 0)
			return true;
	}

	// Only query ServerBrowser as fallback when community/gametype wasn't already resolved as blocked
	const auto *pEntry = ServerBrowser()->Find(Client()->ServerAddress());
	if(pEntry)
	{
		if(pCommunityId == nullptr && pEntry->m_Info.m_aCommunityId[0] != '\0' &&
			str_comp_nocase(pEntry->m_Info.m_aCommunityId, IServerBrowser::COMMUNITY_DDNET) == 0)
			return true;
		if(IsBlockedGameType(pEntry->m_Info.m_aGameType) || IsFoxNet(pEntry->m_Info))
			return true;
	}

	return false;
}
