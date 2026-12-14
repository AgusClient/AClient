#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_OPTIMIZER_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_OPTIMIZER_H

#include <cstdint>
#include <engine/console.h>
#include <game/client/component.h>

class CAcOptimizer : public CComponent
{
	bool m_LastHighPriority = false;
	bool m_LastDiscordNormalPriority = false;
	int64_t m_LastDiscordPriorityCheck = 0;

	int m_LastTimerMode = 0;
	bool m_TimerApiLoaded = false;
	bool m_TimerActive = false;
	uint32_t m_TimerMin100ns = 0;
	uint32_t m_TimerMax100ns = 0;
	uint32_t m_TimerCur100ns = 0;
	uint32_t m_AppliedTimer100ns = 0;
	int64_t m_LastTimerQueryTime = 0;

	void InitTimerResolution();
	void ApplyTimerResolution(int Mode);
	void ShutdownTimerResolution();

public:
	~CAcOptimizer() override;

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnShutdown() override;
	void OnRender() override;
	void OnConsoleInit() override;

	bool HasTimerResolutionApi() const { return m_TimerApiLoaded; }
	bool IsTimerResolutionActive() const { return m_TimerActive; }
	float TimerMinMs() const { return m_TimerMin100ns / 10000.0f; }
	float TimerMaxMs() const { return m_TimerMax100ns / 10000.0f; }
	float TimerCurrentMs() const { return m_TimerCur100ns / 10000.0f; }
	void RefreshTimerStatusIfNeeded();

	static void ConToggleOptimizer(IConsole::IResult *pResult, void *pUserData);
};

#endif // GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_OPTIMIZER_H
