#include "aclient_mutes.h"

#include <base/io.h>
#include <base/mem.h>
#include <base/str.h>
#include <cstdlib>
#include <engine/storage.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <cctype>

static constexpr const char *AC_MUTED_PLAYERS_FILE = "ac_muted_players.txt";

std::string CAClientMutes::NormalizeNameKey(const char *pName)
{
	if(!pName || pName[0] == '\0')
		return {};

	std::string Out;
	Out.reserve(MAX_NAME_LENGTH);
	for(const unsigned char *p = reinterpret_cast<const unsigned char *>(pName); *p != '\0'; ++p)
	{
		if(*p == '\r' || *p == '\n')
			continue;
		Out.push_back(static_cast<char>(std::tolower(*p)));
	}
	while(!Out.empty() && std::isspace(static_cast<unsigned char>(Out.back())))
		Out.pop_back();
	size_t Start = 0;
	while(Start < Out.size() && std::isspace(static_cast<unsigned char>(Out[Start])))
		++Start;
	if(Start > 0)
		Out.erase(0, Start);
	return Out;
}

bool CAClientMutes::IsGenericPlaceholderName(const char *pName)
{
	const std::string Key = NormalizeNameKey(pName);
	if(Key.empty())
		return true;
	if(Key == "nameless tee" || Key == "brainless tee" || Key == "(connecting)")
		return true;
	if(Key.size() > 3 && Key[0] == '(')
	{
		const size_t ClosePos = Key.find(')');
		if(ClosePos != std::string::npos && ClosePos > 1)
		{
			bool AllDigits = true;
			for(size_t i = 1; i < ClosePos; ++i)
			{
				if(!std::isdigit(static_cast<unsigned char>(Key[i])))
				{
					AllDigits = false;
					break;
				}
			}
			if(AllDigits)
			{
				const std::string Rest = Key.substr(ClosePos + 1);
				if(Rest == "nameless tee" || Rest == "brainless tee")
					return true;
			}
		}
	}
	return false;
}

void CAClientMutes::OnInit()
{
	ResetSlotCache();
	Load();
}

void CAClientMutes::OnConsoleInit()
{
	Console()->Register("ac_mute", "r[name]", CFGFLAG_CLIENT, ConMute, this, "Silenciar permanentemente a un jugador en el chat (local)");
	Console()->Register("ac_unmute", "r[name]", CFGFLAG_CLIENT, ConUnmute, this, "Quitar silencio permanente de chat a un jugador (local)");
	Console()->Register("ac_mutes_list", "", CFGFLAG_CLIENT, ConListMutes, this, "Listar jugadores silenciados guardados localmente");
}

void CAClientMutes::ResetSlotCache()
{
	mem_zero(m_aaLastSlotName, sizeof(m_aaLastSlotName));
	mem_zero(m_aLastSlotRevision, sizeof(m_aLastSlotRevision));
}

bool CAClientMutes::CanPersistName(const char *pName) const
{
	return !IsGenericPlaceholderName(pName);
}

bool CAClientMutes::Load()
{
	m_MutedKeys.clear();
	m_vDisplayNames.clear();

	char *pData = Storage()->ReadFileStr(AC_MUTED_PLAYERS_FILE, IStorage::TYPE_SAVE);
	if(!pData)
	{
		++m_Revision;
		if(m_Revision == 0)
			m_Revision = 1;
		return false;
	}

	const char *pCur = pData;
	while(*pCur != '\0')
	{
		const char *pLineEnd = pCur;
		while(*pLineEnd != '\0' && *pLineEnd != '\n' && *pLineEnd != '\r')
			++pLineEnd;

		const size_t Len = static_cast<size_t>(pLineEnd - pCur);
		if(Len > 0)
		{
			char aName[MAX_NAME_LENGTH];
			const size_t CopyLen = std::min(Len, sizeof(aName) - 1);
			mem_copy(aName, pCur, CopyLen);
			aName[CopyLen] = '\0';

			if(CanPersistName(aName))
			{
				const std::string Key = NormalizeNameKey(aName);
				if(!Key.empty() && m_MutedKeys.insert(Key).second)
					m_vDisplayNames.emplace_back(aName);
			}
		}

		pCur = pLineEnd;
		while(*pCur == '\n' || *pCur == '\r')
			++pCur;
	}

	free(pData);
	++m_Revision;
	if(m_Revision == 0)
		m_Revision = 1;
	return true;
}

bool CAClientMutes::Save() const
{
	IOHANDLE File = Storage()->OpenFile(AC_MUTED_PLAYERS_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return false;

	for(const std::string &Name : m_vDisplayNames)
	{
		io_write(File, Name.c_str(), static_cast<unsigned>(Name.size()));
		io_write(File, "\n", 1);
	}
	io_close(File);
	return true;
}

bool CAClientMutes::IsMuted(const char *pName) const
{
	if(!CanPersistName(pName))
		return false;
	const std::string Key = NormalizeNameKey(pName);
	return !Key.empty() && m_MutedKeys.find(Key) != m_MutedKeys.end();
}

bool CAClientMutes::SetMuted(const char *pName, bool Muted)
{
	if(!CanPersistName(pName))
		return false;

	const std::string Key = NormalizeNameKey(pName);
	if(Key.empty())
		return false;

	bool Changed = false;
	if(Muted)
	{
		if(m_MutedKeys.insert(Key).second)
		{
			char aClean[MAX_NAME_LENGTH];
			str_copy(aClean, pName, sizeof(aClean));
			for(char *p = aClean; *p != '\0'; ++p)
			{
				if(*p == '\r' || *p == '\n')
					*p = ' ';
			}
			m_vDisplayNames.emplace_back(aClean);
			Changed = true;
		}
	}
	else
	{
		if(m_MutedKeys.erase(Key) > 0)
		{
			m_vDisplayNames.erase(
				std::remove_if(m_vDisplayNames.begin(), m_vDisplayNames.end(),
					[&Key](const std::string &Entry) {
						return NormalizeNameKey(Entry.c_str()) == Key;
					}),
				m_vDisplayNames.end());
			Changed = true;
		}
	}

	if(Changed)
	{
		++m_Revision;
		if(m_Revision == 0)
			m_Revision = 1;
		Save();
	}
	return Changed;
}

bool CAClientMutes::ToggleMuted(const char *pName)
{
	if(!CanPersistName(pName))
		return false;

	const std::string Key = NormalizeNameKey(pName);
	if(Key.empty())
		return false;

	bool NextState = false;
	if(m_MutedKeys.erase(Key) > 0)
	{
		m_vDisplayNames.erase(
			std::remove_if(m_vDisplayNames.begin(), m_vDisplayNames.end(),
				[&Key](const std::string &Entry) {
					return NormalizeNameKey(Entry.c_str()) == Key;
				}),
			m_vDisplayNames.end());
		NextState = false;
	}
	else
	{
		m_MutedKeys.insert(Key);
		char aClean[MAX_NAME_LENGTH];
		str_copy(aClean, pName, sizeof(aClean));
		for(char *p = aClean; *p != '\0'; ++p)
		{
			if(*p == '\r' || *p == '\n')
				*p = ' ';
		}
		m_vDisplayNames.emplace_back(aClean);
		NextState = true;
	}

	++m_Revision;
	if(m_Revision == 0)
		m_Revision = 1;
	Save();
	return NextState;
}

bool CAClientMutes::RemoveAt(size_t Index)
{
	if(Index >= m_vDisplayNames.size())
		return false;

	const std::string Key = NormalizeNameKey(m_vDisplayNames[Index].c_str());
	m_vDisplayNames.erase(m_vDisplayNames.begin() + static_cast<ptrdiff_t>(Index));
	m_MutedKeys.erase(Key);

	++m_Revision;
	if(m_Revision == 0)
		m_Revision = 1;
	Save();
	return true;
}

void CAClientMutes::ClearAll()
{
	if(m_vDisplayNames.empty() && m_MutedKeys.empty())
		return;

	m_MutedKeys.clear();
	m_vDisplayNames.clear();
	++m_Revision;
	if(m_Revision == 0)
		m_Revision = 1;
	Save();
}

void CAClientMutes::SyncSlot(int ClientId, const char *pName, bool &OutChatIgnore)
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return;

	if(!pName || pName[0] == '\0')
	{
		if(m_aaLastSlotName[ClientId][0] != '\0')
			m_aaLastSlotName[ClientId][0] = '\0';
		m_aLastSlotRevision[ClientId] = m_Revision;
		return;
	}

	// Fast O(1) steady-state check: skip all string work when mute list is empty and revision matches.
	if(m_aLastSlotRevision[ClientId] == m_Revision)
	{
		if(m_MutedKeys.empty())
			return;
		if(m_aaLastSlotName[ClientId][0] == pName[0] && str_comp(m_aaLastSlotName[ClientId], pName) == 0)
			return;
	}

	str_copy(m_aaLastSlotName[ClientId], pName, sizeof(m_aaLastSlotName[ClientId]));
	m_aLastSlotRevision[ClientId] = m_Revision;

	if(CanPersistName(pName))
	{
		OutChatIgnore = IsMuted(pName);
	}
}

void CAClientMutes::ConMute(IConsole::IResult *pResult, void *pUserData)
{
	CAClientMutes *pSelf = static_cast<CAClientMutes *>(pUserData);
	const char *pName = pResult->GetString(0);
	if(!pSelf->CanPersistName(pName))
	{
		pSelf->GameClient()->Echo("[AClient] Nombre invalido o generico para mute persistente.");
		return;
	}
	pSelf->SetMuted(pName, true);
	char aBuf[128];
	str_format(aBuf, sizeof(aBuf), "[AClient] Mute persistente activado para '%s'.", pName);
	pSelf->GameClient()->Echo(aBuf);
}

void CAClientMutes::ConUnmute(IConsole::IResult *pResult, void *pUserData)
{
	CAClientMutes *pSelf = static_cast<CAClientMutes *>(pUserData);
	const char *pName = pResult->GetString(0);
	char aBuf[128];
	if(pSelf->SetMuted(pName, false))
		str_format(aBuf, sizeof(aBuf), "[AClient] Mute persistente quitado para '%s'.", pName);
	else
		str_format(aBuf, sizeof(aBuf), "[AClient] '%s' no estaba en la lista de muteados.", pName);
	pSelf->GameClient()->Echo(aBuf);
}

void CAClientMutes::ConListMutes(IConsole::IResult *pResult, void *pUserData)
{
	CAClientMutes *pSelf = static_cast<CAClientMutes *>(pUserData);
	if(pSelf->m_vDisplayNames.empty())
	{
		pSelf->GameClient()->Echo("[AClient] No hay jugadores muteados guardados.");
		return;
	}
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "[AClient] Jugadores muteados guardados (%d):", static_cast<int>(pSelf->m_vDisplayNames.size()));
	pSelf->GameClient()->Echo(aBuf);
	for(const std::string &Name : pSelf->m_vDisplayNames)
	{
		str_format(aBuf, sizeof(aBuf), " - %s", Name.c_str());
		pSelf->GameClient()->Echo(aBuf);
	}
}
