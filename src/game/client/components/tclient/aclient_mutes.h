#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_MUTES_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_MUTES_H

#include <engine/console.h>
#include <engine/shared/protocol.h>
#include <game/client/component.h>

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

class CAClientMutes : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnConsoleInit() override;
	void OnReset() override { ResetSlotCache(); }

	bool Load();
	bool Save() const;

	bool IsMuted(const char *pName) const;
	bool CanPersistName(const char *pName) const;
	bool SetMuted(const char *pName, bool Muted);
	bool ToggleMuted(const char *pName);
	bool RemoveAt(size_t Index);
	void ClearAll();

	// O(1) steady-state per-slot sync: only hashes/looks up when slot name or revision changes.
	void SyncSlot(int ClientId, const char *pName, bool &OutChatIgnore);
	void ClearSlotCache(int ClientId)
	{
		if(ClientId >= 0 && ClientId < MAX_CLIENTS)
			m_aaLastSlotName[ClientId][0] = '\0';
	}
	void ResetSlotCache();

	const std::vector<std::string> &GetDisplayNames() const { return m_vDisplayNames; }
	size_t Count() const { return m_vDisplayNames.size(); }

private:
	static std::string NormalizeNameKey(const char *pName);
	static bool IsGenericPlaceholderName(const char *pName);

	static void ConMute(IConsole::IResult *pResult, void *pUserData);
	static void ConUnmute(IConsole::IResult *pResult, void *pUserData);
	static void ConListMutes(IConsole::IResult *pResult, void *pUserData);

	std::unordered_set<std::string> m_MutedKeys;
	std::vector<std::string> m_vDisplayNames;
	uint32_t m_Revision = 1;

	char m_aaLastSlotName[MAX_CLIENTS][MAX_NAME_LENGTH] = {};
	uint32_t m_aLastSlotRevision[MAX_CLIENTS] = {};
};

#endif
