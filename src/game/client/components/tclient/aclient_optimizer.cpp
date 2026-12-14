#include "aclient_optimizer.h"

#include <base/thread.h>
#include <base/time.h>

#include <engine/shared/config.h>
#include <game/aclient_fog.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <atomic>
#include <vector>

#if defined(CONF_FAMILY_WINDOWS)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>

static std::atomic<bool> gs_DiscordScanRunning{false};

static void NormalizeProcessPriority(DWORD Pid, bool &Alive)
{
	Alive = false;
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_INFORMATION, FALSE, Pid);
	if(hProcess == nullptr)
		return;

	DWORD ExitCode = 0;
	if(GetExitCodeProcess(hProcess, &ExitCode) && ExitCode == STILL_ACTIVE)
	{
		Alive = true;
		const DWORD Priority = GetPriorityClass(hProcess);
		if(Priority != 0 && Priority != NORMAL_PRIORITY_CLASS)
			SetPriorityClass(hProcess, NORMAL_PRIORITY_CLASS);
	}
	CloseHandle(hProcess);
}

static void EnforceDiscordNormalPriority(int64_t Now)
{
	static std::vector<DWORD> s_vDiscordPids;
	static int64_t s_LastFullScan = 0;
	static bool s_InitialScanDone = false;

	const int64_t RescanInterval = 60 * time_freq();
	if(!s_InitialScanDone || Now - s_LastFullScan >= RescanInterval)
	{
		s_InitialScanDone = true;
		s_LastFullScan = Now;
		s_vDiscordPids.clear();

		HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if(hSnapshot == INVALID_HANDLE_VALUE)
			return;

		PROCESSENTRY32W Entry{};
		Entry.dwSize = sizeof(Entry);
		if(Process32FirstW(hSnapshot, &Entry))
		{
			do
			{
				if(_wcsicmp(Entry.szExeFile, L"Discord.exe") != 0 &&
					_wcsicmp(Entry.szExeFile, L"DiscordPTB.exe") != 0 &&
					_wcsicmp(Entry.szExeFile, L"DiscordCanary.exe") != 0)
				{
					continue;
				}

				bool Alive = false;
				NormalizeProcessPriority(Entry.th32ProcessID, Alive);
				if(Alive)
					s_vDiscordPids.push_back(Entry.th32ProcessID);
			} while(Process32NextW(hSnapshot, &Entry));
		}

		CloseHandle(hSnapshot);
		return;
	}

	size_t WriteIdx = 0;
	for(size_t i = 0; i < s_vDiscordPids.size(); ++i)
	{
		bool Alive = false;
		NormalizeProcessPriority(s_vDiscordPids[i], Alive);
		if(Alive)
			s_vDiscordPids[WriteIdx++] = s_vDiscordPids[i];
	}
	s_vDiscordPids.resize(WriteIdx);
}

static void DiscordPriorityWorker(void *pUser)
{
	EnforceDiscordNormalPriority(time_get());
	gs_DiscordScanRunning.store(false, std::memory_order_release);
}

using FNtQueryTimerResolution = LONG(WINAPI *)(ULONG *MinimumResolution, ULONG *MaximumResolution, ULONG *CurrentResolution);
using FNtSetTimerResolution = LONG(WINAPI *)(ULONG DesiredResolution, BOOLEAN SetResolution, ULONG *CurrentResolution);
using FSetProcessInformation = BOOL(WINAPI *)(HANDLE hProcess, INT ProcessInformationClass, LPVOID ProcessInformation, DWORD ProcessInformationSize);

struct SAcPowerThrottlingState
{
	ULONG Version;
	ULONG ControlMask;
	ULONG StateMask;
};

constexpr ULONG AC_POWER_THROTTLING_CURRENT_VERSION = 1;
constexpr ULONG AC_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION = 0x4;
constexpr INT AC_PROCESS_POWER_THROTTLING_CLASS = 4;

static FNtQueryTimerResolution gs_pNtQueryTimerResolution = nullptr;
static FNtSetTimerResolution gs_pNtSetTimerResolution = nullptr;
static FSetProcessInformation gs_pSetProcessInformation = nullptr;

static void SetProcessIgnoreTimerThrottling(bool DisableThrottling)
{
	if(gs_pSetProcessInformation == nullptr)
		return;

	SAcPowerThrottlingState State{};
	State.Version = AC_POWER_THROTTLING_CURRENT_VERSION;
	if(DisableThrottling)
	{
		// Explicitly opt out of Windows 11 timer resolution throttling while active.
		State.ControlMask = AC_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
		State.StateMask = 0;
	}
	else
	{
		// Restore OS default power throttling management.
		State.ControlMask = 0;
		State.StateMask = 0;
	}
	gs_pSetProcessInformation(GetCurrentProcess(), AC_PROCESS_POWER_THROTTLING_CLASS, &State, sizeof(State));
}

void CAcOptimizer::InitTimerResolution()
{
	m_LastTimerMode = 0;
	m_TimerApiLoaded = false;
	m_TimerActive = false;
	m_TimerMin100ns = 0;
	m_TimerMax100ns = 0;
	m_TimerCur100ns = 0;
	m_AppliedTimer100ns = 0;
	m_LastTimerQueryTime = 0;

	HMODULE hNtDll = GetModuleHandleW(L"ntdll.dll");
	if(hNtDll != nullptr)
	{
		gs_pNtQueryTimerResolution = reinterpret_cast<FNtQueryTimerResolution>(GetProcAddress(hNtDll, "NtQueryTimerResolution"));
		gs_pNtSetTimerResolution = reinterpret_cast<FNtSetTimerResolution>(GetProcAddress(hNtDll, "NtSetTimerResolution"));
	}

	HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
	if(hKernel32 != nullptr)
	{
		gs_pSetProcessInformation = reinterpret_cast<FSetProcessInformation>(GetProcAddress(hKernel32, "SetProcessInformation"));
	}

	if(gs_pNtQueryTimerResolution != nullptr && gs_pNtSetTimerResolution != nullptr)
	{
		m_TimerApiLoaded = true;
		ULONG MinRes = 0;
		ULONG MaxRes = 0;
		ULONG CurRes = 0;
		if(gs_pNtQueryTimerResolution(&MinRes, &MaxRes, &CurRes) >= 0)
		{
			m_TimerMin100ns = MinRes;
			m_TimerMax100ns = MaxRes;
			m_TimerCur100ns = CurRes;
			m_LastTimerQueryTime = time_get();
		}
	}
}

void CAcOptimizer::ApplyTimerResolution(int Mode)
{
	Mode = std::clamp(Mode, 0, 2);
	m_LastTimerMode = Mode;

	if(!m_TimerApiLoaded)
		return;

	if(Mode == 0)
	{
		if(m_TimerActive)
		{
			ULONG CurRes = 0;
			gs_pNtSetTimerResolution(m_AppliedTimer100ns, FALSE, &CurRes);
			SetProcessIgnoreTimerThrottling(false);
			m_TimerActive = false;
			m_AppliedTimer100ns = 0;
		}
		ULONG MinRes = 0;
		ULONG MaxRes = 0;
		ULONG CurRes = 0;
		if(gs_pNtQueryTimerResolution(&MinRes, &MaxRes, &CurRes) >= 0)
		{
			m_TimerMin100ns = MinRes;
			m_TimerMax100ns = MaxRes;
			m_TimerCur100ns = CurRes;
		}
		m_LastTimerQueryTime = time_get();
		return;
	}

	ULONG Desired100ns = 5000UL;
	if(Mode == 1)
	{
		Desired100ns = 10000UL;
		if(m_TimerMax100ns > 0 && m_TimerMin100ns >= m_TimerMax100ns)
			Desired100ns = std::clamp(Desired100ns, static_cast<ULONG>(m_TimerMax100ns), static_cast<ULONG>(m_TimerMin100ns));
	}
	else
	{
		Desired100ns = (m_TimerMax100ns > 0) ? m_TimerMax100ns : 5000UL;
	}

	SetProcessIgnoreTimerThrottling(true);
	ULONG CurRes = 0;
	if(gs_pNtSetTimerResolution(Desired100ns, TRUE, &CurRes) >= 0)
	{
		m_TimerActive = true;
		m_AppliedTimer100ns = Desired100ns;
		m_TimerCur100ns = CurRes;
		m_LastTimerQueryTime = time_get();
	}
}

void CAcOptimizer::ShutdownTimerResolution()
{
	if(m_TimerActive && m_TimerApiLoaded && gs_pNtSetTimerResolution != nullptr)
	{
		ULONG CurRes = 0;
		gs_pNtSetTimerResolution(m_AppliedTimer100ns, FALSE, &CurRes);
		SetProcessIgnoreTimerThrottling(false);
	}
	m_TimerActive = false;
	m_AppliedTimer100ns = 0;
	m_LastTimerMode = 0;
}

void CAcOptimizer::RefreshTimerStatusIfNeeded()
{
	if(!m_TimerApiLoaded || gs_pNtQueryTimerResolution == nullptr)
		return;

	const int64_t Now = time_get();
	if(Now - m_LastTimerQueryTime < time_freq())
		return;

	m_LastTimerQueryTime = Now;
	ULONG MinRes = 0;
	ULONG MaxRes = 0;
	ULONG CurRes = 0;
	if(gs_pNtQueryTimerResolution(&MinRes, &MaxRes, &CurRes) >= 0)
	{
		m_TimerMin100ns = MinRes;
		m_TimerMax100ns = MaxRes;
		m_TimerCur100ns = CurRes;
	}
}
#else
void CAcOptimizer::InitTimerResolution() {}
void CAcOptimizer::ApplyTimerResolution(int Mode)
{
	(void)Mode;
}
void CAcOptimizer::ShutdownTimerResolution() {}
void CAcOptimizer::RefreshTimerStatusIfNeeded() {}
#endif

CAcOptimizer::~CAcOptimizer()
{
	ShutdownTimerResolution();
}

void CAcOptimizer::OnInit()
{
	m_LastHighPriority = false;
	m_LastDiscordNormalPriority = false;
	m_LastDiscordPriorityCheck = 0;
	InitTimerResolution();
	ApplyTimerResolution(g_Config.m_AcTimerResolution);
}

void CAcOptimizer::OnShutdown()
{
	ShutdownTimerResolution();
}

void CAcOptimizer::OnConsoleInit()
{
	Console()->Register("ac_optimizer_toggle", "", CFGFLAG_CLIENT, ConToggleOptimizer, this, "Toggle AClient FPS Booster / Optimizer mode");
}

void CAcOptimizer::ConToggleOptimizer(IConsole::IResult *pResult, void *pUserData)
{
	g_Config.m_AcOptimizer ^= 1;
}

void CAcOptimizer::OnRender()
{
#if defined(CONF_FAMILY_WINDOWS)
	const int TimerMode = g_Config.m_AcTimerResolution;
	if(TimerMode != m_LastTimerMode)
		ApplyTimerResolution(TimerMode);

	const bool HighPrio = (g_Config.m_AcOptimizer && g_Config.m_AcOptimizerHighPriority);
	if(HighPrio != m_LastHighPriority)
	{
		m_LastHighPriority = HighPrio;
		SetPriorityClass(GetCurrentProcess(), HighPrio ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
	}

	const bool DiscordNormalPrio = (g_Config.m_AcOptimizer && g_Config.m_AcOptimizerDiscordNormalPriority);
	if(DiscordNormalPrio)
	{
		const int64_t Now = time_get();
		if(!m_LastDiscordNormalPriority || Now - m_LastDiscordPriorityCheck >= 5 * time_freq())
		{
			if(!gs_DiscordScanRunning.exchange(true, std::memory_order_acq_rel))
			{
				m_LastDiscordPriorityCheck = Now;
				thread_init_and_detach(DiscordPriorityWorker, nullptr, "discord_prio");
			}
		}
	}
	m_LastDiscordNormalPriority = DiscordNormalPrio;
#endif

	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;
	if(GameClient()->m_Menus.IsActive())
		return;

	if(IsAcFpsFogActive() && g_Config.m_AcOptimizerFpsFogRenderRect)
	{
		const CScreenRect PrevScreen = Graphics()->GetScreen();
		const vec2 Center = GameClient()->m_Camera.m_Center;
		const CScreenRect WorldScreen = Graphics()->MapScreenToWorld(
			Center.x, Center.y,
			100.0f, 100.0f, 100.0f,
			0.0f, 0.0f,
			Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom);
		const CScreenRect FogRect = ComputeAcFogScreenRect(WorldScreen, 0.0f);

		Graphics()->MapScreen(WorldScreen);

		const float X0 = FogRect.m_TopLeft.x;
		const float Y0 = FogRect.m_TopLeft.y;
		const float W = FogRect.Width();
		const float H = FogRect.Height();
		const vec2 ViewportSize = Graphics()->ActiveViewportSize();
		const float ViewportW = std::max(1.0f, ViewportSize.x);
		const float ViewportH = std::max(1.0f, ViewportSize.y);
		const float ThicknessX = std::min(2.0f * (WorldScreen.Width() / ViewportW), W * 0.5f);
		const float ThicknessY = std::min(2.0f * (WorldScreen.Height() / ViewportH), H * 0.5f);

		if(W > 0.0f && H > 0.0f && ThicknessX > 0.0f && ThicknessY > 0.0f)
		{
			const float InnerH = std::max(0.0f, H - 2.0f * ThicknessY);
			const IGraphics::CQuadItem aBorderQuads[4] = {
				IGraphics::CQuadItem(X0, Y0, W, ThicknessY),
				IGraphics::CQuadItem(X0, Y0 + H - ThicknessY, W, ThicknessY),
				IGraphics::CQuadItem(X0, Y0 + ThicknessY, ThicknessX, InnerH),
				IGraphics::CQuadItem(X0 + W - ThicknessX, Y0 + ThicknessY, ThicknessX, InnerH),
			};

			Graphics()->TextureClear();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(0.2f, 0.8f, 1.0f, 0.75f);
			Graphics()->QuadsDrawTL(aBorderQuads, 4);
			Graphics()->QuadsEnd();
		}

		Graphics()->MapScreen(PrevScreen);
	}
}
