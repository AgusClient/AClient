#include "aclient_inputs.h"
#include "ax30/ax30.h"

#include <base/math.h>
#include <engine/shared/config.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	float FastModeOffsetTicks(bool ForOthers)
	{
		if(ForOthers)
		{
			const int Amount = g_Config.m_AcFastInputOthersAmount > 0 ? g_Config.m_AcFastInputOthersAmount : g_Config.m_TcFastInputOthersAmount;
			return Amount <= 0 ? 0.0f : Amount / 20.0f;
		}
		const int Amount = g_Config.m_AcFastInputAmount > 0 ? g_Config.m_AcFastInputAmount : g_Config.m_TcFastInputAmount;
		return Amount <= 0 ? 0.0f : Amount / 20.0f;
	}

	float BestModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcBestInputOthersAmount : g_Config.m_AcBestInputAmount;
		if(RawAmount <= 0)
			return 0.0f;

		float Offset = RawAmount / 100.0f;

		if(g_Config.m_AcBestInputSmoothing > 0)
			Offset *= 1.0f - (g_Config.m_AcBestInputSmoothing / 200.0f);

		if(g_Config.m_AcBestInputLatencyComp > 0)
			Offset *= 1.0f + (g_Config.m_AcBestInputLatencyComp / 100.0f);

		return Offset;
	}

	float SaikoModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcSaikoInputOthersAmount : g_Config.m_AcSaikoInputAmount;
		if(RawAmount <= 0)
			return 0.0f;
		return RawAmount / 100.0f;
	}

	float DeltaModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcDeltaInputOthersAmount : g_Config.m_AcDeltaInputAmount;
		if(RawAmount <= 0)
			return 0.0f;
		return RawAmount / 100.0f;
	}

	float FModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcFInputOthersAmount : g_Config.m_AcFInputAmount;
		if(RawAmount <= 0)
			return 0.0f;
		return RawAmount / 1000.0f;
	}

	float CloudModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcCloudInputOthersAmount : g_Config.m_AcCloudInputAmount;
		if(RawAmount <= 0)
			return 0.0f;
		return RawAmount / 100.0f;
	}

	float AClientModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcAClientInputOthersAmount : g_Config.m_AcAClientInputAmount;
		if(RawAmount <= 0)
			return 0.0f;

		float Offset = RawAmount / 100.0f;

		if(g_Config.m_AcAClientInputLatencyComp > 0)
			Offset *= 1.0f + (g_Config.m_AcAClientInputLatencyComp / 100.0f);

		return Offset;
	}

	float AX30ModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcAX30OthersAmount : g_Config.m_AcAX30InputAmount;
		if(RawAmount <= 0)
			return 0.0f;

		float Offset = RawAmount / 100.0f;

		if(g_Config.m_AcAX30AdaptiveJitter)
			Offset += AcInputs::AX30_GetAdaptiveLatencyOffset();

		if(std::isnan(Offset) || std::isinf(Offset) || Offset <= 0.0f)
			return 0.0f;

		return Offset;
	}

	float AXv2ModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcAXv2OthersAmount : g_Config.m_AcAXv2InputAmount;
		if(RawAmount <= 0)
			return 0.0f;

		float Offset = RawAmount / 100.0f;

		if(g_Config.m_AcAXv2AdaptiveJitter)
			Offset += AcInputs::AXv2_GetAdaptiveLatencyOffset();

		if(std::isnan(Offset) || std::isinf(Offset) || Offset <= 0.0f)
			return 0.0f;

		return Offset;
	}

	float AXv3ModeOffsetTicks(bool ForOthers)
	{
		const int RawAmount = ForOthers ? g_Config.m_AcAXv3OthersAmount : g_Config.m_AcAXv3InputAmount;
		if(RawAmount <= 0)
			return 0.0f;

		float Offset = RawAmount / 100.0f;

		if(g_Config.m_AcAXv3AdaptiveJitter)
			Offset += AcInputs::AXv3_GetAdaptiveLatencyOffset(ForOthers);

		if(std::isnan(Offset) || std::isinf(Offset) || Offset <= 0.0f)
			return 0.0f;

		return Offset;
	}

	bool IsFreezeTileAt(const ::CCollision *pCollision, vec2 Pos)
	{
		const int MapIndex = pCollision->GetPureMapIndex(Pos);
		const int Tile = pCollision->GetTileIndex(MapIndex);
		const int FrontTile = pCollision->GetFrontTileIndex(MapIndex);
		return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE ||
		       FrontTile == TILE_FREEZE || FrontTile == TILE_DFREEZE || FrontTile == TILE_LFREEZE;
	}
	static bool s_PracticeActive = false;

	static inline bool TryGetPracticeOverrideOffset(bool ForOthers, float &OutOffset)
	{
		if(s_PracticeActive && g_Config.m_AcFastPracticeFastInputOverride)
		{
			OutOffset = ForOthers ? 0.0f : (g_Config.m_AcFastPracticeFastInputAmount <= 0 ? 0.0f : g_Config.m_AcFastPracticeFastInputAmount / 20.0f);
			return true;
		}
		return false;
	}

	static inline float CalculateBaseOffset(bool ForOthers)
	{
		switch(g_Config.m_AcInputs)
		{
		case AC_INPUTS_FAST: return FastModeOffsetTicks(ForOthers);
		case AC_INPUTS_BEST: return BestModeOffsetTicks(ForOthers);
		case AC_INPUTS_SAIKO: return SaikoModeOffsetTicks(ForOthers);
		case AC_INPUTS_DELTA: return DeltaModeOffsetTicks(ForOthers);
		case AC_INPUTS_F: return FModeOffsetTicks(ForOthers);
		case AC_INPUTS_CLOUD: return CloudModeOffsetTicks(ForOthers);
		case AC_INPUTS_ACLIENT: return AClientModeOffsetTicks(ForOthers);
		case AC_INPUTS_AX30: return AX30ModeOffsetTicks(ForOthers);
		case AC_INPUTS_AXV2: return AXv2ModeOffsetTicks(ForOthers);
		case AC_INPUTS_AXV3: return AXv3ModeOffsetTicks(ForOthers);
		case AC_INPUTS_OFF:
		default:
			return (g_Config.m_TcFastInput != 0) ? FastModeOffsetTicks(ForOthers) : 0.0f;
		}
	}

	// Returns split hook offset in ticks, 0.0f when inputs are disabled, or -1.0f to fall back to MoveOffset
	static inline float CalculateSplitHookOffset()
	{
		if(g_Config.m_AcInputs == AC_INPUTS_FAST || (g_Config.m_AcInputs == AC_INPUTS_OFF && g_Config.m_TcFastInput != 0))
		{
			const int Amount = g_Config.m_AcFastInputHookAmount > 0 ? g_Config.m_AcFastInputHookAmount : (g_Config.m_AcFastInputAmount > 0 ? g_Config.m_AcFastInputAmount : g_Config.m_TcFastInputAmount);
			return Amount <= 0 ? 0.0f : Amount / 20.0f;
		}

		if(g_Config.m_AcInputs == AC_INPUTS_OFF)
			return 0.0f;

		if(g_Config.m_AcTickInputHookAmount > 0)
			return g_Config.m_AcTickInputHookAmount / 100.0f;

		return -1.0f;
	}
} // namespace

void AcInputs::SetPracticeActive(bool Active)
{
	s_PracticeActive = Active;
}

bool AcInputs::IsPracticeActive()
{
	return s_PracticeActive;
}

float AcInputs::EffectiveOffsetTicks(bool ForOthers)
{
	float Override = 0.0f;
	if(TryGetPracticeOverrideOffset(ForOthers, Override))
		return Override;

	const float MoveOffset = CalculateBaseOffset(ForOthers);
	if(!ForOthers && g_Config.m_AcInputSplitHookMove)
	{
		const float HookOffset = CalculateSplitHookOffset();
		return (HookOffset > MoveOffset) ? HookOffset : MoveOffset;
	}

	return MoveOffset;
}

float AcInputs::EffectiveOffsetTicksMove(bool ForOthers)
{
	float Override = 0.0f;
	if(TryGetPracticeOverrideOffset(ForOthers, Override))
		return Override;

	// Movimiento A/D siempre toma el slider general de prediccion de arriba
	return CalculateBaseOffset(ForOthers);
}

float AcInputs::EffectiveOffsetTicksHook(bool ForOthers)
{
	float Override = 0.0f;
	if(TryGetPracticeOverrideOffset(ForOthers, Override))
		return Override;

	if(!ForOthers && g_Config.m_AcInputSplitHookMove)
	{
		const float HookOffset = CalculateSplitHookOffset();
		if(HookOffset >= 0.0f)
			return HookOffset;
	}

	return CalculateBaseOffset(ForOthers);
}

int AcInputs::PredictionTicks(float OffsetTicks)
{
	if(OffsetTicks <= 0.0f)
		return 0;
	return (int)std::ceil(OffsetTicks);
}

int AcInputs::PredictionTicksOthers(float OffsetTicks)
{
	return PredictionTicks(OffsetTicks);
}

void AcInputs::ApplyOffset(float OffsetTicks, int &Tick, float &Intra)
{
	if(OffsetTicks <= 0.0f || std::isnan(OffsetTicks) || std::isinf(OffsetTicks) || std::isnan(Intra) || std::isinf(Intra))
		return;

	Intra = std::clamp(Intra, 0.0f, 0.9999f);

	const int WholeTicks = (int)OffsetTicks;
	const float OffsetIntra = OffsetTicks - WholeTicks;

	const float CombinedIntra = Intra + OffsetIntra;
	const int CarryOverTicks = (int)CombinedIntra;

	Tick += WholeTicks + CarryOverTicks;
	Intra = CombinedIntra - CarryOverTicks;
}

float AcInputs::BestInterpolationAmount(float Fraction, float DeltaLength, bool Enable)
{
	if(!Enable)
		return Fraction;

	const float T = std::clamp(Fraction, 0.0f, 1.0f);
	const float T2 = T * T;
	const float CubicT = 3.0f * T2 - 2.0f * T2 * T;
	const int InterpMode = (g_Config.m_AcInputs == AC_INPUTS_ACLIENT) ? g_Config.m_AcAClientInputInterpolation : g_Config.m_AcBestInputInterpolation;
	switch(std::clamp(InterpMode, 1, 3))
	{
	case 2:
		return CubicT;
	case 3:
		return mix(T, CubicT, std::clamp(DeltaLength / 1000.0f, 0.0f, 1.0f));
	default:
		return T;
	}
}

vec2 AcInputs::BestInterpolate(vec2 PrevPos, vec2 CurPos, float Fraction, bool Enable)
{
	return mix(PrevPos, CurPos, BestInterpolationAmount(Fraction, length(CurPos - PrevPos), Enable));
}

float AcInputs::BestInterpolate(float PrevPos, float CurPos, float Fraction, bool Enable)
{
	return mix(PrevPos, CurPos, BestInterpolationAmount(Fraction, absolute(CurPos - PrevPos), Enable));
}

bool AcInputs::FastOthers()
{
	return (g_Config.m_AcInputs == AC_INPUTS_FAST && (g_Config.m_AcFastInputOthers != 0 || g_Config.m_TcFastInputOthers != 0)) ||
	       (g_Config.m_AcInputs == AC_INPUTS_OFF && g_Config.m_TcFastInput != 0 && g_Config.m_TcFastInputOthers != 0);
}

bool AcInputs::BestOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_BEST && g_Config.m_AcBestInputOthers != 0;
}

bool AcInputs::SaikoOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_SAIKO && g_Config.m_AcSaikoInputOthers != 0;
}

bool AcInputs::DeltaOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_DELTA && g_Config.m_AcDeltaInputOthers != 0;
}

bool AcInputs::FOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_F && g_Config.m_AcFInputOthers != 0;
}

bool AcInputs::CloudOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_CLOUD && g_Config.m_AcCloudInputOthers != 0;
}

bool AcInputs::AClientOthers()
{
	return g_Config.m_AcInputs == AC_INPUTS_ACLIENT && g_Config.m_AcAClientInputOthers != 0;
}

bool AcInputs::AX30Others()
{
	return g_Config.m_AcInputs == AC_INPUTS_AX30 && g_Config.m_AcAX30Others != 0;
}

bool AcInputs::AXv2Others()
{
	return g_Config.m_AcInputs == AC_INPUTS_AXV2 && g_Config.m_AcAXv2Others != 0;
}

bool AcInputs::AXv3Others()
{
	return g_Config.m_AcInputs == AC_INPUTS_AXV3 && g_Config.m_AcAXv3Others != 0;
}

bool AcInputs::AnyOthers()
{
	return FastOthers() || BestOthers() || SaikoOthers() || DeltaOthers() || FOthers() || CloudOthers() || AClientOthers() || AX30Others() || AXv2Others() || AXv3Others();
}

bool AcInputs::ImmediateOthers()
{
	return BestOthers() || SaikoOthers() || DeltaOthers() || AClientOthers() || AX30Others() || AXv2Others() || AXv3Others();
}

// =========================================================================
// aX30 Engine (Formula Original)
// =========================================================================
vec2 AcInputs::AX30_EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, float Fraction, int Mode)
{
	const float t = std::clamp(Fraction, 0.0f, 1.0f);
	if(Mode == 2)
		return mix(P0, P1, t);
	if(Mode == 3)
		return BestInterpolate(P0, P1, t, true);

	return aX30::EvaluateTrajectory(P_prev, P0, P1, P_next, Fraction);
}

float AcInputs::AX30_GetAdaptiveLatencyOffset()
{
	return aX30::GetAdaptiveLatencyOffset();
}

vec2 AcInputs::AX30_FilterBoundary(vec2 P0, vec2 TargetPos, const ::CCollision *pCollision)
{
	if(!pCollision)
		return TargetPos;

	if(std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(TargetPos.x) || std::isnan(TargetPos.y) ||
	   std::isinf(P0.x) || std::isinf(P0.y) || std::isinf(TargetPos.x) || std::isinf(TargetPos.y))
		return P0;

	const float Dist = distance(P0, TargetPos);
	if(Dist < 1.0f || Dist > 300.0f)
		return TargetPos;

	vec2 OutCollision, OutBefore;
	if(pCollision->IntersectLine(P0, TargetPos, &OutCollision, &OutBefore))
	{
		TargetPos = OutBefore;
	}

	const int Tile = pCollision->GetCollisionAt(TargetPos.x, TargetPos.y);
	const int FrontTile = pCollision->GetFrontCollisionAt(TargetPos.x, TargetPos.y);
	if(Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE ||
	   FrontTile == TILE_FREEZE || FrontTile == TILE_DFREEZE || FrontTile == TILE_LFREEZE)
	{
		return P0;
	}

	return TargetPos;
}

// =========================================================================
// aXv2 Engine (aX30 2.0)
// =========================================================================
void AcInputs::AXv2_Reset()
{
	aX30v2::Reset();
}

vec2 AcInputs::AXv2_EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, vec2 Vel0, vec2 Vel1, bool HasVel, float Fraction, int Mode)
{
	const float t = std::clamp(Fraction, 0.0f, 1.0f);
	if(distance(P0, P1) > 320.0f)
		return P1;
	if(Mode == 2)
		return mix(P0, P1, t);
	if(Mode == 3)
	{
		const float SmoothT = t * t * (3.0f - 2.0f * t);
		return mix(P0, P1, SmoothT);
	}

	return aX30v2::EvaluateTrajectory(P_prev, P0, P1, P_next, Vel0, Vel1, HasVel, Fraction);
}

vec2 AcInputs::AXv2_EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, float Fraction, int Mode)
{
	return AXv2_EvaluateTrajectory(P_prev, P0, P1, P_next, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f), false, Fraction, Mode);
}

void AcInputs::AXv2_UpdateNetworkTiming(float RttMs, float InputMarginMs)
{
	aX30v2::UpdateNetworkTiming(RttMs, InputMarginMs);
}

void AcInputs::AXv2_UpdateSnapshotArrival(int64_t NowTicks, int64_t Freq, int TickDelta, int TickSpeed)
{
	aX30v2::UpdateSnapshotArrival(NowTicks, Freq, TickDelta, TickSpeed);
}

void AcInputs::AXv2_AdvanceFrame(float FrameDeltaSeconds)
{
	aX30v2::AdvanceFrame(FrameDeltaSeconds);
}

float AcInputs::AXv2_GetAdaptiveLatencyOffset()
{
	return aX30v2::GetAdaptiveLatencyOffset();
}

vec2 AcInputs::AXv2_FilterBoundary(vec2 P0, vec2 TargetPos, const ::CCollision *pCollision)
{
	if(!pCollision || !pCollision->GameLayer() || pCollision->GetWidth() <= 0 || pCollision->GetHeight() <= 0)
		return TargetPos;

	if(std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(TargetPos.x) || std::isnan(TargetPos.y) ||
	   std::isinf(P0.x) || std::isinf(P0.y) || std::isinf(TargetPos.x) || std::isinf(TargetPos.y))
		return P0;

	const float Dist = distance(P0, TargetPos);
	if(Dist < 0.25f || Dist > 300.0f)
		return TargetPos;

	constexpr vec2 TeeBox(28.0f, 28.0f);
	const bool P0Solid = pCollision->TestBox(P0, TeeBox);
	const bool P0Frozen = IsFreezeTileAt(pCollision, P0);

	// Fast-path: check center-line wall crossing first
	vec2 Candidate = TargetPos;
	vec2 OutCollision, OutBefore;
	if(!P0Solid && pCollision->IntersectLine(P0, Candidate, &OutCollision, &OutBefore))
		Candidate = OutBefore;

	const auto IsUnsafe = [&](vec2 Pos) -> bool {
		if(!P0Solid && pCollision->TestBox(Pos, TeeBox))
			return true;
		if(!P0Frozen && IsFreezeTileAt(pCollision, Pos))
			return true;
		return false;
	};

	if(!IsUnsafe(Candidate))
		return Candidate;

	// Binary search along [P0, Candidate] for the furthest safe subtick position
	// instead of snapping abruptly all the way back to P0 on wall/freeze grazing.
	float Low = 0.0f;
	float High = 1.0f;
	vec2 SafePos = P0;
	for(int Step = 0; Step < 6; ++Step)
	{
		const float Mid = 0.5f * (Low + High);
		const vec2 Probe = mix(P0, Candidate, Mid);
		if(IsUnsafe(Probe))
		{
			High = Mid;
		}
		else
		{
			SafePos = Probe;
			Low = Mid;
		}
	}

	return SafePos;
}

// =========================================================================
// aXv3 Engine (aX30 3.0 - O(1) Harmonic PCHIP + RFC 6298 EWMA + Axis Slide)
// =========================================================================
void AcInputs::AXv3_Reset()
{
	aX30v3::Reset();
}

vec2 AcInputs::AXv3_EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, vec2 Vel0, vec2 Vel1, bool HasVel, float Fraction, int Mode)
{
	const float t = std::clamp(Fraction, 0.0f, 1.0f);
	if(distance(P0, P1) > 320.0f)
		return P1;
	if(Mode == 2)
		return mix(P0, P1, t);
	if(Mode == 3)
	{
		const float SmoothT = t * t * (3.0f - 2.0f * t);
		return mix(P0, P1, SmoothT);
	}

	return aX30v3::EvaluateTrajectory(P_prev, P0, P1, P_next, Vel0, Vel1, HasVel, Fraction);
}

void AcInputs::AXv3_UpdateNetworkTiming(float RttMs, float InputMarginMs)
{
	aX30v3::UpdateNetworkTiming(RttMs, InputMarginMs);
}

void AcInputs::AXv3_UpdateSnapshotArrival(int64_t NowTicks, int64_t Freq, int TickDelta, int TickSpeed, int Dummy)
{
	aX30v3::UpdateSnapshotArrival(NowTicks, Freq, TickDelta, TickSpeed, Dummy);
}

void AcInputs::AXv3_UpdatePacketLoss(float LossPercent)
{
	aX30v3::UpdatePacketLoss(LossPercent);
}

void AcInputs::AXv3_AdvanceFrame(float FrameDeltaSeconds)
{
	aX30v3::AdvanceFrame(FrameDeltaSeconds);
}

float AcInputs::AXv3_GetAdaptiveLatencyOffset(bool ForOthers)
{
	return aX30v3::GetAdaptiveLatencyOffset(ForOthers);
}

vec2 AcInputs::AXv3_FilterBoundary(vec2 P0, vec2 TargetPos, const ::CCollision *pCollision)
{
	if(!pCollision || !pCollision->GameLayer() || pCollision->GetWidth() <= 0 || pCollision->GetHeight() <= 0)
		return TargetPos;

	if(std::isnan(P0.x) || std::isnan(P0.y) || std::isnan(TargetPos.x) || std::isnan(TargetPos.y) ||
	   std::isinf(P0.x) || std::isinf(P0.y) || std::isinf(TargetPos.x) || std::isinf(TargetPos.y))
		return P0;

	const float Dist = distance(P0, TargetPos);
	if(Dist < 0.25f || Dist > 300.0f)
		return TargetPos;

	constexpr vec2 TeeBox(28.0f, 28.0f);
	const bool P0Solid = pCollision->TestBox(P0, TeeBox);
	const bool P0Frozen = IsFreezeTileAt(pCollision, P0);

	const auto IsUnsafe = [&](vec2 Pos) -> bool {
		if(!P0Solid && pCollision->TestBox(Pos, TeeBox))
			return true;
		if(!P0Frozen && IsFreezeTileAt(pCollision, Pos))
			return true;
		return false;
	};

	// O(1) fast path: unobstructed move (99% of frames)
	vec2 OutCollision, OutBefore;
	if(!IsUnsafe(TargetPos) && (P0Solid || !pCollision->IntersectLine(P0, TargetPos, &OutCollision, &OutBefore)))
		return TargetPos;

	// Axis-separated slide (matches DDNet MoveBox semantics: X slide doesn't stall Y and vice-versa)
	const auto ResolveSegment = [&](vec2 Start, vec2 End) -> vec2 {
		if(distance(Start, End) < 0.05f)
			return Start;

		vec2 Candidate = End;
		vec2 Coll, Before;
		if(!P0Solid && pCollision->IntersectLine(Start, Candidate, &Coll, &Before))
			Candidate = Before;

		if(!IsUnsafe(Candidate))
			return Candidate;

		float Low = 0.0f;
		float High = 1.0f;
		vec2 SafePos = Start;
		for(int Step = 0; Step < 6; ++Step)
		{
			const float Mid = 0.5f * (Low + High);
			const vec2 Probe = mix(Start, Candidate, Mid);
			if(IsUnsafe(Probe))
				High = Mid;
			else
			{
				SafePos = Probe;
				Low = Mid;
			}
		}
		return SafePos;
	};

	const vec2 AfterX = ResolveSegment(P0, vec2(TargetPos.x, P0.y));
	return ResolveSegment(AfterX, vec2(AfterX.x, TargetPos.y));
}

// =========================================================================
// Compatibility aliases / Common Forwarding
// =========================================================================
void AcInputs::AX30_Reset()
{
	aX30v2::Reset();
	aX30v3::Reset();
}

vec2 AcInputs::AX30_EvaluateTrajectory(vec2 P_prev, vec2 P0, vec2 P1, vec2 P_next, vec2 Vel0, vec2 Vel1, bool HasVel, float Fraction, int Mode)
{
	return AX30_EvaluateTrajectory(P_prev, P0, P1, P_next, Fraction, Mode);
}

void AcInputs::AX30_UpdateNetworkTiming(float RttMs, float InputMarginMs)
{
	aX30v2::UpdateNetworkTiming(RttMs, InputMarginMs);
	aX30v3::UpdateNetworkTiming(RttMs, InputMarginMs);
}

void AcInputs::AX30_UpdateSnapshotArrival(int64_t NowTicks, int64_t Freq, int TickDelta, int TickSpeed, int Dummy)
{
	aX30v2::UpdateSnapshotArrival(NowTicks, Freq, TickDelta, TickSpeed);
	aX30v3::UpdateSnapshotArrival(NowTicks, Freq, TickDelta, TickSpeed, Dummy);
}

void AcInputs::AX30_AdvanceFrame(float FrameDeltaSeconds)
{
	aX30v2::AdvanceFrame(FrameDeltaSeconds);
	aX30v3::AdvanceFrame(FrameDeltaSeconds);
}

void AcInputs::UpdatePingSample(int PingMs)
{
	aX30::UpdatePingSample(PingMs);
	aX30v2::UpdatePingSample(PingMs);
	aX30v3::UpdatePingSample(PingMs);
}

bool AcInputs::IsActive()
{
	if(s_PracticeActive && g_Config.m_AcFastPracticeFastInputOverride)
		return g_Config.m_AcFastPracticeFastInputAmount > 0;
	return g_Config.m_AcInputs != AC_INPUTS_OFF || g_Config.m_TcFastInput != 0;
}
